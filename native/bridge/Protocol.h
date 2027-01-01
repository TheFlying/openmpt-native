// Windows plugins run in a program of their own for Windows (Host.cpp), which Wine starts. The tracker
// (app/WineBridge.cpp) talks to it through its standard input and output. One side always waits for the other:
// each request gets a result, and until then the plugin can ask the tracker for something (callbacks).
#pragma once

#include <VstDefinitions.h>

#include <cstdint>
#include <cstring>
#include <vector>

namespace Bridge
{
enum Type : int32_t
{
	Dispatch, SetParameter, GetParameter, Process,  // From the tracker. Process: VstTimeInfo, then the inputs one after another
	Idle,                                           // For timers and windows of the plugin
	Result,                                         // Of any request: Values, then Queued messages, then data
	Callback,                                       // From the plugin, and the answer to it
	Queued,                                         // Callbacks that need no answer, as part of Result
};

struct Header
{
	int32_t type = 0, opcode = 0, index = 0;
	float opt = 0;
	int64_t value = 0;
	int32_t queued = 0;  // Result: size of the queued messages
	int32_t size = 0;    // Of the data after this, with the queued messages
};
static_assert(sizeof(Header) == 32);

// What the plugin can change in its AEffect
struct Values
{
	int32_t magic = 0, numPrograms = 0, numParams = 0, numInputs = 0, numOutputs = 0, flags = 0, initialDelay = 0, uniqueID = 0, version = 0;
};

constexpr int MaxText = 256;      // More than the official limits, which many plugins ignore
constexpr int MaxData = 1 << 29;  // Anything above is a broken connection

using Data = std::vector<char>;
inline void Append(Data &data, const void *source, size_t size)
{
	const char *bytes = static_cast<const char *>(source);
	data.insert(data.end(), bytes, bytes + size);
}

inline void Write(Data &data, const Vst::VstEvents &events)
{
	for(int i = 0; i < events.numEvents; i++)
	{
		const Vst::VstEvent &event = *events.events[i];
		if(event.type == Vst::kVstSysExType)
		{
			const auto &sysex = static_cast<const Vst::VstMidiSysexEvent &>(event);
			Append(data, &sysex, sizeof(sysex));
			Append(data, sysex.sysexDump, sysex.dumpBytes);
		} else if(event.type == Vst::kVstMidiType)
		{
			Append(data, &static_cast<const Vst::VstMidiEvent &>(event), sizeof(Vst::VstMidiEvent));
		}
	}
}

// Events as plugins expect them, in memory of their own
class Events
{
public:
	Events(const char *data, size_t size)
	{
		for(const char *end = data + size; end - data >= static_cast<ptrdiff_t>(sizeof(Vst::VstEvent));)
		{
			Vst::VstEvent event;
			std::memcpy(&event, data, sizeof(event));
			size_t length = sizeof(Vst::VstMidiEvent);
			if(event.type == Vst::kVstSysExType)
			{
				Vst::VstMidiSysexEvent sysex;
				if(end - data < static_cast<ptrdiff_t>(sizeof(sysex)))
					break;
				std::memcpy(static_cast<void *>(&sysex), data, sizeof(sysex));
				if(sysex.dumpBytes < 0)
					break;
				length = sizeof(sysex) + sysex.dumpBytes;
			}
			if(end - data < static_cast<ptrdiff_t>(length))
				break;
			auto &copy = m_memory.emplace_back((length + 7) / 8);
			std::memcpy(copy.data(), data, length);
			if(event.type == Vst::kVstSysExType)
				reinterpret_cast<Vst::VstMidiSysexEvent *>(copy.data())->sysexDump = reinterpret_cast<const std::byte *>(copy.data()) + sizeof(Vst::VstMidiSysexEvent);
			data += length;
		}
		// The array in VstEvents has a fixed size
		m_events.numEvents = static_cast<int32_t>(std::min(m_memory.size(), Vst::VstEvents::MAX_EVENTS));
		for(int i = 0; i < m_events.numEvents; i++)
			m_events.events[i] = reinterpret_cast<Vst::VstEvent *>(m_memory[i].data());
	}
	Vst::VstEvents *Get() { return &m_events; }

private:
	std::vector<std::vector<int64_t>> m_memory;
	Vst::VstEvents m_events{};
};

// How much memory an opcode reads from and writes to its pointer. Texts are written as well.
enum class Pointer { None, StringIn, StringOut, Fixed, Chunk, SetChunk, Events, Unsupported };
struct Shape
{
	Pointer kind = Pointer::None;
	int size = 0;
};
inline Shape ShapeOf(int opcode)
{
	using namespace Vst;
	switch(opcode)
	{
	case effSetProgramName:
	case effString2Parameter:
	case effCanDo:
		return {Pointer::StringIn};
	case effGetProgramName:
	case effGetParamLabel:
	case effGetParamDisplay:
	case effGetParamName:
	case effGetProgramNameIndexed:
	case effGetEffectName:
	case effGetErrorText:
	case effGetVendorString:
	case effGetProductString:
	case effShellGetNextPlugin:
		return {Pointer::StringOut};
	case effGetInputProperties:
	case effGetOutputProperties: return {Pointer::Fixed, sizeof(VstPinProperties)};
	case effGetParameterProperties: return {Pointer::Fixed, sizeof(VstParameterProperties)};
	case effGetMidiProgramName:
	case effGetCurrentMidiProgram: return {Pointer::Fixed, sizeof(MidiProgramName)};
	case effGetMidiProgramCategory: return {Pointer::Fixed, sizeof(MidiProgramCategory)};
	case effGetMidiKeyName: return {Pointer::Fixed, sizeof(MidiKeyName)};
	case effBeginLoadBank:
	case effBeginLoadProgram: return {Pointer::Fixed, sizeof(VstPatchChunkInfo)};
	case effGetChunk: return {Pointer::Chunk};
	case effSetChunk: return {Pointer::SetChunk};
	case effProcessEvents: return {Pointer::Events};
	case effEditGetRect:
	case effEditOpen:
	case effEditClose:
	case effEditIdle:
	case effConnectInput:
	case effConnectOutput:
	case effOfflineNotify:
	case effOfflinePrepare:
	case effOfflineRun:
	case effProcessVarIo:
	case effSetSpeakerArrangement:
	case effGetSpeakerArrangement:
	case effVendorSpecific:
	case effGetDestinationBuffer:
	case effGetIcon:
		return {Pointer::Unsupported};
	default: return {};
	}
}
}  // namespace Bridge
