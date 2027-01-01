#include "stdafx.h"

#include "WineBridge.h"
#include "../bridge/Protocol.h"

#include <QCoreApplication>
#include <QFile>
#include <QTimer>

#include <chrono>
#include <mutex>

#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

OPENMPT_NAMESPACE_BEGIN

pid_t StartWine(const WineFiles &wine, std::vector<std::string> arguments, int input, int output)
{
	arguments.insert(arguments.begin(), wine.loader);
	std::vector<std::string> variables = wine.environment;
	for(char **entry = environ; *entry; entry++)
	{
		const std::string name{*entry, std::strcspn(*entry, "=") + 1};
		if(std::none_of(variables.begin(), variables.end(), [&](const std::string &v) { return v.starts_with(name); }))
			variables.push_back(*entry);
	}
	std::vector<char *> env;
	for(std::string &variable : variables)
		env.push_back(variable.data());
	env.push_back(nullptr);
	std::vector<char *> args;
	for(std::string &argument : arguments)
		args.push_back(argument.data());
	args.push_back(nullptr);

	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, input, 0);
	posix_spawn_file_actions_adddup2(&actions, output, 1);
	// Programs take over which signals are blocked or ignored, but Wine needs them
	signal(SIGPIPE, SIG_IGN);
	sigset_t none, ignored;
	sigemptyset(&none);
	sigemptyset(&ignored);
	for(int number : {SIGPIPE, SIGCHLD, SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGUSR1, SIGUSR2})
		sigaddset(&ignored, number);
	posix_spawnattr_t attributes;
	posix_spawnattr_init(&attributes);
	posix_spawnattr_setsigmask(&attributes, &none);
	posix_spawnattr_setsigdefault(&attributes, &ignored);
	posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
	pid_t process = -1;
	const int error = posix_spawn(&process, wine.loader.c_str(), &actions, &attributes, args.data(), env.data());
	posix_spawn_file_actions_destroy(&actions);
	posix_spawnattr_destroy(&attributes);
	if(error)
		std::fprintf(stderr, "Wine cannot start: %s\n", strerror(error));
	return error ? -1 : process;
}

namespace
{
using namespace Bridge;
constexpr int StartTime = 120000, AnswerTime = 60000, AudioTime = 10000;  // Milliseconds until a plugin counts as stuck

class Plugin
{
public:
	Plugin(Vst::AudioMasterCallbackFunc master) : m_master{master}
	{
		m_effect.object = this;
		m_effect.dispatcher = [](Vst::AEffect *effect, Vst::VstOpcodeToPlugin opcode, int32 index, intptr_t value, void *ptr, float opt) { return Of(effect).Dispatcher(opcode, index, value, ptr, opt); };
		m_effect.setParameter = [](Vst::AEffect *effect, int32 index, float value) { Of(effect).Request({SetParameter, 0, index, value}); };
		m_effect.getParameter = [](Vst::AEffect *effect, int32 index) { return Of(effect).Request({GetParameter, 0, index}).opt; };
		m_effect.process = m_effect.processReplacing = [](Vst::AEffect *effect, float **inputs, float **outputs, int32 frames) { Of(effect).Process(inputs, outputs, frames); };
	}
	~Plugin()
	{
		Stop();
		for(int fd : {m_in, m_out})
		{
			if(fd >= 0)
				close(fd);
		}
	}

	Vst::AEffect *Start(const std::string &path)
	{
		std::string file = "Z:" + path;
		std::replace(file.begin(), file.end(), '/', '\\');
		const WineFiles wine = PrepareWine();
		if(wine.loader.empty())
			return nullptr;
		int input[2], output[2];
		if(pipe2(input, O_CLOEXEC))
			return nullptr;
		if(pipe2(output, O_CLOEXEC))
		{
			close(input[0]);
			close(input[1]);
			return nullptr;
		}
		m_process = StartWine(wine, {wine.host, file}, input[0], output[1]);
		close(input[0]);
		close(output[1]);
		m_out = input[1];
		m_in = output[0];
		if(m_process < 0)
			return nullptr;
		m_running = true;

		Data data;
		std::unique_lock lock{m_mutex};
		if(!Wait(data, StartTime).value || !m_running)
			return nullptr;
		SetChannels();
		lock.unlock();
		DeliverQueue();
		if(QCoreApplication *app = QCoreApplication::instance())
		{
			m_idle = new QTimer{app};
			QObject::connect(m_idle, &QTimer::timeout, m_idle, [this] { OnIdle(); });
			m_idle->start(50);
		}
		return &m_effect;
	}

private:
	static Plugin &Of(Vst::AEffect *effect) { return *static_cast<Plugin *>(effect->object); }

	void Stop()
	{
		delete m_idle;
		m_idle = nullptr;
		m_running = false;
		if(m_process > 0)
		{
			kill(m_process, SIGKILL);
			waitpid(m_process, nullptr, 0);
		}
		m_process = -1;
	}
	void Broken(const char *reason)
	{
		if(m_running)
			std::fprintf(stderr, "Connection to a Windows plugin lost: %s\n", reason);
		m_running = false;
	}

	bool Send(const Header &header, const void *data)
	{
		m_message.clear();
		Append(m_message, &header, sizeof(header));
		if(header.size)
			Append(m_message, data, header.size);
		for(size_t done = 0; done < m_message.size() && m_running;)
		{
			const ssize_t size = write(m_out, m_message.data() + done, m_message.size() - done);
			if(size > 0)
				done += size;
			else if(errno != EINTR)
				Broken(strerror(errno));
		}
		return m_running;
	}
	void Read(void *target, size_t size, std::chrono::steady_clock::time_point end)
	{
		for(auto bytes = static_cast<char *>(target); size > 0 && m_running;)
		{
			const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
			pollfd fd{m_in, POLLIN, 0};
			const int ready = poll(&fd, 1, static_cast<int>(std::max<int64_t>(left, 0)));
			if(ready == 0)
				return Broken("no answer");
			const ssize_t done = ready > 0 ? read(m_in, bytes, size) : -1;
			if(done == 0)
				return Broken("it has ended");
			if(done < 0)
			{
				if(errno != EINTR)
					Broken(strerror(errno));
				continue;
			}
			bytes += done;
			size -= done;
		}
	}

	// Until the result, the plugin can ask for something
	Header Wait(Data &data, int time)
	{
		const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds{time};
		for(;;)
		{
			Header header;
			Read(&header, sizeof(header), end);
			if(m_running && (header.size < 0 || header.size > MaxData || header.queued < 0))
				Broken("unexpected data");
			if(!m_running)
				break;
			data.resize(header.size);
			Read(data.data(), data.size(), end);
			if(!m_running)
				break;
			if(header.type == Callback)
			{
				Answer(header, data);
				continue;
			}
			if(data.size() < sizeof(Values) + header.queued)
			{
				Broken("unexpected data");
				break;
			}
			std::memcpy(&m_values, data.data(), sizeof(Values));
			SetValues();
			const auto queue = data.begin() + sizeof(Values);
			m_queue.insert(m_queue.end(), queue, queue + header.queued);
			data.erase(data.begin(), queue + header.queued);
			return header;
		}
		data.clear();
		return {};
	}
	void Answer(const Header &request, Data &data)
	{
		const auto opcode = static_cast<Vst::VstOpcodeToHost>(request.opcode);
		Header answer{Callback, request.opcode};
		char text[1024]{};
		void *ptr = nullptr;
		if(opcode == Vst::audioMasterCanDo)
		{
			data.push_back(0);
			ptr = data.data();
		} else if(opcode == Vst::audioMasterGetVendorString || opcode == Vst::audioMasterGetProductString)
		{
			ptr = text;
		}
		const intptr_t result = m_master(m_effect.magic ? &m_effect : nullptr, opcode, request.index, static_cast<intptr_t>(request.value), ptr, request.opt);
		answer.value = result;
		const void *out = nullptr;
		if(ptr == text)
		{
			text[63] = 0;
			out = text;
			answer.size = 64;
		} else if(opcode == Vst::audioMasterGetTime && result)
		{
			out = reinterpret_cast<const void *>(result);
			answer.size = sizeof(Vst::VstTimeInfo);
		}
		Send(answer, out);
	}

	void SetValues()
	{
		m_effect.magic = m_values.magic;
		m_effect.numPrograms = m_values.numPrograms;
		m_effect.numParams = m_values.numParams;
		// Windows cannot be shown, so the tracker has sliders. Calculating with double numbers is never needed.
		m_effect.flags = static_cast<Vst::VstFlags>((m_values.flags | Vst::effFlagsCanReplacing) & ~(Vst::effFlagsHasEditor | Vst::effFlagsCanDoubleReplacing));
		m_effect.initialDelay = m_values.initialDelay;
		m_effect.uniqueID = m_values.uniqueID;
		m_effect.version = m_values.version;
	}
	// Only when the tracker is ready to make new buffers
	void SetChannels()
	{
		m_effect.numInputs = m_values.numInputs;
		m_effect.numOutputs = m_values.numOutputs;
	}

	// What plugins only tell is passed on without the lock, because the tracker can have locks of its own
	void DeliverQueue()
	{
		Data queue;
		{
			std::lock_guard lock{m_mutex};
			queue.swap(m_queue);
		}
		for(size_t pos = 0; pos + sizeof(Header) <= queue.size();)
		{
			Header header;
			std::memcpy(&header, queue.data() + pos, sizeof(header));
			pos += sizeof(header);
			if(header.size < 0 || header.size > static_cast<int64_t>(queue.size() - pos))
				break;
			const auto opcode = static_cast<Vst::VstOpcodeToHost>(header.opcode);
			if(opcode == Vst::audioMasterIOChanged)
				SetChannels();
			if(opcode == Vst::audioMasterProcessEvents)
			{
				Events events{queue.data() + pos, static_cast<size_t>(header.size)};
				m_master(&m_effect, opcode, header.index, static_cast<intptr_t>(header.value), events.Get(), header.opt);
			} else
			{
				m_master(&m_effect, opcode, header.index, static_cast<intptr_t>(header.value), nullptr, header.opt);
			}
			pos += header.size;
		}
	}

	Header Request(Header header, const void *data = nullptr, Data *answer = nullptr, int time = AnswerTime)
	{
		Data local;
		Header result;
		{
			std::lock_guard lock{m_mutex};
			if(!m_running || !Send(header, data))
				return {};
			result = Wait(answer ? *answer : local, time);
		}
		DeliverQueue();
		return result;
	}

	intptr_t Dispatcher(Vst::VstOpcodeToPlugin opcode, int32 index, intptr_t value, void *ptr, float opt)
	{
		Header header{Bridge::Dispatch, opcode, index, opt, value};
		if(opcode == Vst::effClose)
		{
			const intptr_t result = static_cast<intptr_t>(Request(header, nullptr, nullptr, AudioTime).value);
			delete this;
			return result;
		}
		const Shape shape = ShapeOf(opcode);
		Data in, out;
		if(shape.kind == Pointer::Unsupported || (!ptr && shape.kind != Pointer::None))
			return 0;
		switch(shape.kind)
		{
		case Pointer::StringIn: Append(in, ptr, std::strlen(static_cast<const char *>(ptr)) + 1); break;
		case Pointer::Fixed: Append(in, ptr, shape.size); break;
		case Pointer::SetChunk:
			if(value < 0 || value > MaxData / 2)
				return 0;
			Append(in, ptr, value);
			break;
		case Pointer::Events: Write(in, *static_cast<const Vst::VstEvents *>(ptr)); break;
		default: break;
		}
		header.size = static_cast<int32_t>(in.size());
		const Header result = Request(header, in.data(), &out);
		switch(shape.kind)
		{
		case Pointer::StringOut:
			if(!out.empty())
				std::memcpy(ptr, out.data(), std::min<size_t>(out.size(), MaxText));
			break;
		case Pointer::Fixed: std::memcpy(ptr, out.data(), std::min<size_t>(out.size(), shape.size)); break;
		case Pointer::Chunk:
			m_chunk = std::move(out);
			*static_cast<void **>(ptr) = m_chunk.data();
			return m_chunk.size();
		default: break;
		}
		return static_cast<intptr_t>(result.value);
	}

	void Process(float **inputs, float **outputs, int32 frames)
	{
		const size_t channel = sizeof(float) * frames;
		const intptr_t time = m_master(&m_effect, Vst::audioMasterGetTime, 0, Vst::kVstNanosValid | Vst::kVstPpqPosValid | Vst::kVstTempoValid | Vst::kVstBarsValid | Vst::kVstTimeSigValid, nullptr, 0);
		m_audio.clear();
		Vst::VstTimeInfo info{};
		if(time)
			info = *reinterpret_cast<const Vst::VstTimeInfo *>(time);
		Append(m_audio, &info, sizeof(info));
		for(int i = 0; i < m_effect.numInputs; i++)
			Append(m_audio, inputs[i], channel);
		Header header{Bridge::Process, 0, frames};
		header.size = static_cast<int32_t>(m_audio.size());
		const int numOutputs = m_effect.numOutputs;
		m_result.clear();  // Silence if the plugin has crashed
		Request(header, m_audio.data(), &m_result, AudioTime);
		for(int i = 0; i < numOutputs; i++)
		{
			if(m_result.size() >= channel * (i + 1))
				std::memcpy(outputs[i], m_result.data() + channel * i, channel);
			else
				std::memset(outputs[i], 0, channel);
		}
	}

	void OnIdle()
	{
		{
			// Never wait for the sound here
			std::unique_lock lock{m_mutex, std::try_to_lock};
			Data data;
			if(!lock || !m_running || !Send({Bridge::Idle}, nullptr))
				return;
			Wait(data, AnswerTime);
		}
		DeliverQueue();
	}

	Vst::AEffect m_effect{};
	const Vst::AudioMasterCallbackFunc m_master;
	std::mutex m_mutex;  // For everything about the connection
	std::atomic<bool> m_running = false;
	pid_t m_process = -1;
	int m_in = -1, m_out = -1;
	QTimer *m_idle = nullptr;
	Values m_values;
	Data m_message, m_queue, m_chunk, m_audio, m_result;
};

std::string g_path;
}  // namespace

#ifndef __ANDROID__
bool HasWine() { return qEnvironmentVariableIsSet("OPENMPT_WINE"); }
WineFiles PrepareWine() { return {qgetenv("OPENMPT_WINE").toStdString(), qgetenv("OPENMPT_PLUGINHOST").toStdString(), {}}; }
#endif

int WindowsPluginBits(const char *path)
{
	QFile file{QFile::decodeName(path)};
	if(!file.open(QFile::ReadOnly))
		return 0;
	const QByteArray start = file.read(4096);
	uint32_t pos = 0;
	if(!start.startsWith("MZ") || start.size() < 64)
		return 0;
	std::memcpy(&pos, start.constData() + 60, 4);
	if(pos > 4000 || start.size() < static_cast<int>(pos) + 6 || start.mid(pos, 4) != QByteArray("PE\0\0", 4))
		return 0;
	uint16_t machine = 0;
	std::memcpy(&machine, start.constData() + pos + 4, 2);
	return machine == 0x8664 ? 64 : machine == 0x14c ? 32 : 0;
}

Vst::MainProc WindowsPluginMain(const std::string &path)
{
	g_path = path;
	return [](Vst::AudioMasterCallbackFunc master) -> Vst::AEffect * {
		auto plugin = new Plugin{master};
		Vst::AEffect *effect = plugin->Start(g_path);
		if(!effect)
			delete plugin;
		return effect;
	};
}

OPENMPT_NAMESPACE_END
