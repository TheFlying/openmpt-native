// The program for Windows that runs one plugin, see Protocol.h. Arguments: the file of the plugin.
//   x86_64-w64-mingw32-g++ -O2 -static -municode -std=c++20 -I. -Isrc -Imptrack/plugins native/bridge/Host.cpp -o PluginHost.exe -lole32

#include <algorithm>
#include <array>
#include <iterator>

#include "Protocol.h"

#include <windows.h>

#include <mutex>

#include <cstdio>
#include <xmmintrin.h>

using namespace Bridge;

namespace
{
HANDLE g_in, g_out;
DWORD g_mainThread;
Vst::AEffect *g_effect = nullptr;

std::mutex g_mutex;  // For the queue. Plugins also call from threads of their own.
Data g_queue;

Vst::VstTimeInfo g_time{};
bool g_hasTime = false;
char g_text[MaxText];

void Read(void *target, size_t size)
{
	for(auto bytes = static_cast<char *>(target); size > 0;)
	{
		DWORD done = 0;
		if(!ReadFile(g_in, bytes, static_cast<DWORD>(size), &done, nullptr) || done == 0)
			TerminateProcess(GetCurrentProcess(), 0);  // The tracker is gone
		bytes += done;
		size -= done;
	}
}
// Everything in one piece saves switches between the programs
void Send(Header header, const Data &data)
{
	static Data message;
	header.size = static_cast<int32_t>(data.size());
	message.clear();
	Append(message, &header, sizeof(header));
	Append(message, data.data(), data.size());
	const char *bytes = message.data();
	for(size_t size = message.size(); size > 0;)
	{
		DWORD done = 0;
		if(!WriteFile(g_out, bytes, static_cast<DWORD>(size), &done, nullptr) || done == 0)
			TerminateProcess(GetCurrentProcess(), 0);
		bytes += done;
		size -= done;
	}
}
Header Receive(Data &data)
{
	Header header;
	Read(&header, sizeof(header));
	if(header.size < 0 || header.size > MaxData)
		TerminateProcess(GetCurrentProcess(), 1);
	data.resize(header.size);
	Read(data.data(), data.size());
	return header;
}

void Queue(int opcode, int index, intptr_t value, float opt, const Data &data = {})
{
	Header header{Queued, opcode, index, opt, value, 0, static_cast<int32_t>(data.size())};
	std::lock_guard lock{g_mutex};
	if(g_queue.size() > 1 << 20)
		return;
	Append(g_queue, &header, sizeof(header));
	Append(g_queue, data.data(), data.size());
}

intptr_t VSTCALLBACK Master(Vst::AEffect *, Vst::VstOpcodeToHost opcode, int32_t index, intptr_t value, void *ptr, float opt)
{
	using namespace Vst;
	switch(opcode)
	{
	case audioMasterVersion: return kVstVersion;
	case audioMasterAutomate:
	case audioMasterBeginEdit:
	case audioMasterEndEdit:
	case audioMasterUpdateDisplay:
	case audioMasterNeedIdle:
	case audioMasterIOChanged:
		Queue(opcode, index, value, opt);
		return 1;
	case audioMasterProcessEvents:
		if(ptr)
		{
			Data data;
			Write(data, *static_cast<VstEvents *>(ptr));
			Queue(opcode, index, value, opt, data);
		}
		return 1;
	case audioMasterGetTime:
		if(g_hasTime)
			return reinterpret_cast<intptr_t>(&g_time);
		break;
	case audioMasterCurrentId:
	case audioMasterPinConnected:
	case audioMasterWantMidi:
	case audioMasterTempoAt:
	case audioMasterGetNumAutomatableParameters:
	case audioMasterGetSampleRate:
	case audioMasterGetBlockSize:
	case audioMasterGetInputLatency:
	case audioMasterGetOutputLatency:
	case audioMasterWillReplaceOrAccumulate:
	case audioMasterGetCurrentProcessLevel:
	case audioMasterGetAutomationState:
	case audioMasterGetVendorString:
	case audioMasterGetProductString:
	case audioMasterGetVendorVersion:
	case audioMasterCanDo:
	case audioMasterGetLanguage:
		break;
	default: return 0;  // Windows, files and other things that cannot be passed on
	}
	if(GetCurrentThreadId() != g_mainThread)
		return opcode == audioMasterGetTime ? reinterpret_cast<intptr_t>(&g_time) : 0;

	Data data;
	if(opcode == audioMasterCanDo && ptr)
		Append(data, ptr, std::strlen(static_cast<const char *>(ptr)) + 1);
	Send({Callback, opcode, index, opt, value}, data);
	const Header answer = Receive(data);
	if(opcode == audioMasterGetTime)
	{
		std::memcpy(&g_time, data.data(), std::min(sizeof(g_time), data.size()));
		return reinterpret_cast<intptr_t>(&g_time);
	}
	if((opcode == audioMasterGetVendorString || opcode == audioMasterGetProductString) && ptr && !data.empty())
		strcpy(static_cast<char *>(ptr), data.data());
	return static_cast<intptr_t>(answer.value);
}

void SendResult(intptr_t value, float opt, const Data &data = {})
{
	Values values;
	if(const Vst::AEffect *e = g_effect)
		values = {e->magic, e->numPrograms, static_cast<int32_t>(e->numParams), e->numInputs, e->numOutputs, e->flags, e->initialDelay, e->uniqueID, e->version};
	Data all;
	Append(all, &values, sizeof(values));
	Header header{Result, 0, 0, opt, value};
	{
		std::lock_guard lock{g_mutex};
		header.queued = static_cast<int32_t>(g_queue.size());
		Append(all, g_queue.data(), g_queue.size());
		g_queue.clear();
	}
	Append(all, data.data(), data.size());
	Send(header, all);
}

void DispatchRequest(const Header &request, Data &data)
{
	const auto opcode = static_cast<Vst::VstOpcodeToPlugin>(request.opcode);
	const auto call = [&](intptr_t value, void *ptr) { return g_effect->dispatcher(g_effect, opcode, request.index, value, ptr, request.opt); };
	const auto value = static_cast<intptr_t>(request.value);
	switch(const Shape shape = ShapeOf(opcode); shape.kind)
	{
	case Pointer::None: SendResult(call(value, nullptr), 0); break;
	case Pointer::StringIn:
		data.push_back(0);
		SendResult(call(value, data.data()), 0);
		break;
	case Pointer::StringOut:
	{
		static char text[4096];  // Some plugins write more than they may
		std::memset(text, 0, sizeof(text));
		const intptr_t result = call(value, text);
		text[MaxText - 1] = 0;
		SendResult(result, 0, Data(text, text + std::strlen(text) + 1));
		break;
	}
	case Pointer::Fixed:
	{
		data.resize(shape.size);
		const intptr_t result = call(value, data.data());
		SendResult(result, 0, data);
		break;
	}
	case Pointer::Chunk:
	{
		void *chunk = nullptr;
		const intptr_t size = call(value, &chunk);
		auto bytes = static_cast<const char *>(chunk);
		SendResult(chunk ? size : 0, 0, chunk && size > 0 && size < MaxData / 2 ? Data(bytes, bytes + size) : Data{});
		break;
	}
	case Pointer::SetChunk: SendResult(call(static_cast<intptr_t>(data.size()), data.data()), 0); break;
	case Pointer::Events:
	{
		// Plugins may use the events until the next call of the process function
		static std::vector<Events> events;
		if(events.size() > 16)
			events.clear();
		events.reserve(32);
		SendResult(call(value, events.emplace_back(data.data(), data.size()).Get()), 0);
		break;
	}
	case Pointer::Unsupported: SendResult(0, 0); break;
	}
}

void ProcessRequest(const Header &request, Data &data)
{
	const int frames = request.index, numInputs = g_effect->numInputs, numOutputs = g_effect->numOutputs;
	static std::vector<float> audio;
	static std::vector<float *> pointers;
	static Data result;
	audio.assign(static_cast<size_t>(frames) * (numInputs + numOutputs), 0.0f);
	pointers.resize(numInputs + numOutputs + 1);
	for(int i = 0; i < numInputs + numOutputs; i++)
		pointers[i] = audio.data() + static_cast<size_t>(frames) * i;
	if(data.size() >= sizeof(g_time))
	{
		std::memcpy(&g_time, data.data(), sizeof(g_time));
		std::memcpy(audio.data(), data.data() + sizeof(g_time), std::min(data.size() - sizeof(g_time), sizeof(float) * frames * numInputs));
	}
	g_hasTime = true;
	const auto process = (g_effect->flags & Vst::effFlagsCanReplacing) && g_effect->processReplacing ? g_effect->processReplacing : g_effect->process;
	if(process)
		process(g_effect, pointers.data(), pointers.data() + numInputs, frames);
	g_hasTime = false;
	auto outputs = reinterpret_cast<const char *>(audio.data() + static_cast<size_t>(frames) * numInputs);
	result.assign(outputs, outputs + sizeof(float) * frames * numOutputs);
	SendResult(0, 0, result);
}

void HandleMessages()
{
	MSG message;
	for(int i = 0; i < 100 && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE); i++)
	{
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
}

LONG WINAPI Crashed(EXCEPTION_POINTERS *e)
{
	std::fprintf(stderr, "The plugin crashed: %08lx at %p\n", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress);
	TerminateProcess(GetCurrentProcess(), 3);
	return EXCEPTION_EXECUTE_HANDLER;
}
}  // namespace

int wmain(int argc, wchar_t **argv)
{
	g_in = GetStdHandle(STD_INPUT_HANDLE);
	g_out = GetStdHandle(STD_OUTPUT_HANDLE);
	SetStdHandle(STD_INPUT_HANDLE, nullptr);
	SetStdHandle(STD_OUTPUT_HANDLE, GetStdHandle(STD_ERROR_HANDLE));  // Plugins that print something would break the connection
	g_mainThread = GetCurrentThreadId();
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
	SetUnhandledExceptionFilter(Crashed);
	OleInitialize(nullptr);
	_mm_setcsr(_mm_getcsr() | 0x8040);  // No slow calculations with tiny numbers

	const HMODULE library = argc > 1 ? LoadLibraryExW(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH) : nullptr;
	if(!library)
		std::fprintf(stderr, "The plugin cannot be loaded, error %lu\n", GetLastError());
	auto main = library ? reinterpret_cast<Vst::MainProc>(GetProcAddress(library, "VSTPluginMain")) : nullptr;
	if(library && !main)
		main = reinterpret_cast<Vst::MainProc>(GetProcAddress(library, "main"));
	if(main)
		g_effect = main(Master);
	if(g_effect && g_effect->magic != Vst::kEffectMagic)
		g_effect = nullptr;
	SendResult(g_effect != nullptr, 0);
	if(!g_effect)
		return 1;

	for(Data data;;)
	{
		const Header request = Receive(data);
		switch(request.type)
		{
		case Dispatch:
			if(request.opcode == Vst::effClose)
			{
				// The plugin deletes itself
				const intptr_t result = g_effect->dispatcher(g_effect, Vst::effClose, 0, 0, nullptr, 0);
				g_effect = nullptr;
				SendResult(result, 0);
				TerminateProcess(GetCurrentProcess(), 0);
			}
			DispatchRequest(request, data);
			break;
		case SetParameter:
			if(g_effect->setParameter)
				g_effect->setParameter(g_effect, request.index, request.opt);
			SendResult(0, 0);
			break;
		case GetParameter: SendResult(0, g_effect->getParameter ? g_effect->getParameter(g_effect, request.index) : 0); break;
		case Process: ProcessRequest(request, data); break;
		case Idle:
			HandleMessages();
			SendResult(0, 0);
			break;
		default: return 1;
		}
	}
}
