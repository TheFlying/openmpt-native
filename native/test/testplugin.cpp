// A small VST 2 plugin for the checks. It can also be built for Windows to check yabridge:
//   x86_64-w64-mingw32-g++ -shared -static -std=c++20 -I. -Isrc -Imptrack/plugins native/test/testplugin.cpp -o TestPlugin.dll -lgdi32
// Gain with more parameters and presets than fit into one window or menu. The left half of its window sets the first
// parameter to 0.25, the right half to 0.75. NO_EDITOR leaves out the window.

#include <array>
#include <iterator>

#include <VstDefinitions.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#define EXPORT extern "C" __declspec(dllexport)
#else
#include <xcb/xcb.h>
#define EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace
{
constexpr int NumParams = 30, NumPresets = 200, Width = 320, Height = 120;

struct Plugin
{
	Vst::AEffect effect{};
	Vst::AudioMasterCallbackFunc host;
	float params[NumParams]{};
	int preset = 0;
	Vst::ERect rect{0, 0, Height, Width};
#ifdef _WIN32
	HWND window = nullptr;
#elif !defined(NO_EDITOR)
	xcb_connection_t *connection = nullptr;
	xcb_window_t window = 0;
#endif

	void Clicked(int x)
	{
		params[0] = x < Width / 2 ? 0.25f : 0.75f;
		params[2] = x / 1000.0f;
		host(&effect, Vst::audioMasterAutomate, 0, 0, nullptr, params[0]);
	}
};
Plugin &Of(Vst::AEffect *effect) { return *static_cast<Plugin *>(effect->object); }

#ifdef _WIN32
LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM w, LPARAM l)
{
	if(message == WM_LBUTTONDOWN)
		reinterpret_cast<Plugin *>(GetWindowLongPtrA(window, GWLP_USERDATA))->Clicked(static_cast<short>(LOWORD(l)));
	return DefWindowProcA(window, message, w, l);
}
void Open(Plugin &p, void *parent)
{
	WNDCLASSA type{};
	type.lpfnWndProc = Proc;
	type.hInstance = GetModuleHandleA(nullptr);
	type.hbrBackground = CreateSolidBrush(RGB(0x30, 0x60, 0xC0));
	type.lpszClassName = "OpenMPTTestPlugin";
	RegisterClassA(&type);
	p.window = CreateWindowA(type.lpszClassName, "", WS_CHILD | WS_VISIBLE, 0, 0, Width, Height, static_cast<HWND>(parent), nullptr, type.hInstance, nullptr);
	SetWindowLongPtrA(p.window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&p));
}
void Close(Plugin &p) { DestroyWindow(p.window); }
void Idle(Plugin &) {}
#elif !defined(NO_EDITOR)
void Open(Plugin &p, void *parent)
{
	p.connection = xcb_connect(nullptr, nullptr);
	const xcb_screen_t *screen = xcb_setup_roots_iterator(xcb_get_setup(p.connection)).data;
	p.window = xcb_generate_id(p.connection);
	const uint32_t values[] = {0x3060C0, XCB_EVENT_MASK_BUTTON_PRESS};
	xcb_create_window(p.connection, XCB_COPY_FROM_PARENT, p.window, static_cast<xcb_window_t>(reinterpret_cast<uintptr_t>(parent)), 0, 0, Width, Height, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, screen->root_visual, XCB_CW_BACK_PIXEL | XCB_CW_EVENT_MASK, values);
	xcb_map_window(p.connection, p.window);
	xcb_flush(p.connection);
}
void Close(Plugin &p)
{
	xcb_destroy_window(p.connection, p.window);
	xcb_disconnect(p.connection);
	p.connection = nullptr;
}
void Idle(Plugin &p)
{
	while(xcb_generic_event_t *event = p.connection ? xcb_poll_for_event(p.connection) : nullptr)
	{
		if((event->response_type & 0x7F) == XCB_BUTTON_PRESS)
			p.Clicked(reinterpret_cast<xcb_button_press_event_t *>(event)->event_x);
		std::free(event);
	}
}
#else
void Open(Plugin &, void *) {}
void Close(Plugin &) {}
void Idle(Plugin &) {}
#endif

intptr_t VSTCALLBACK Dispatch(Vst::AEffect *effect, Vst::VstOpcodeToPlugin opcode, Vst::int32 index, intptr_t value, void *ptr, float)
{
	Plugin &p = Of(effect);
	char *text = static_cast<char *>(ptr);
	switch(opcode)
	{
	case Vst::effClose: delete &p; return 1;
	case Vst::effSetProgram:
		p.preset = static_cast<int>(value);
		p.params[1] = p.preset / static_cast<float>(NumPresets);
		return 0;
	case Vst::effGetProgram: return p.preset;
	case Vst::effGetProgramName: std::snprintf(text, 24, "Preset %d", p.preset + 1); return 1;
	case Vst::effGetProgramNameIndexed: std::snprintf(text, 24, "Preset %d", index + 1); return 1;
	case Vst::effGetParamLabel: std::strcpy(text, index ? "" : "x"); return 1;
	case Vst::effGetParamDisplay: std::snprintf(text, 8, "%.3f", p.params[index]); return 1;
	case Vst::effGetParamName: std::snprintf(text, 8, index ? "P%d" : "Gain", index); return 1;
	case Vst::effCanBeAutomated: return 1;
	case Vst::effEditGetRect: *static_cast<Vst::ERect **>(ptr) = &p.rect; return 1;
	case Vst::effEditOpen: Open(p, ptr); return 1;
	case Vst::effEditClose: Close(p); return 1;
	case Vst::effEditIdle: Idle(p); return 1;
	case Vst::effGetEffectName: case Vst::effGetProductString: std::strcpy(text, "Test Gain"); return 1;
	case Vst::effGetVendorString: std::strcpy(text, "Test Vendor"); return 1;
	case Vst::effGetPlugCategory: return Vst::kPlugCategEffect;
	case Vst::effGetVstVersion: return Vst::kVstVersion;
	default: return 0;
	}
}
void VSTCALLBACK Process(Vst::AEffect *effect, float **in, float **out, Vst::int32 frames)
{
	for(int channel = 0; channel < 2; channel++)
	{
		for(int i = 0; i < frames; i++)
			out[channel][i] = in[channel][i] * Of(effect).params[0];
	}
}
void VSTCALLBACK SetParameter(Vst::AEffect *effect, Vst::int32 index, float value) { Of(effect).params[index] = value; }
float VSTCALLBACK GetParameter(Vst::AEffect *effect, Vst::int32 index) { return Of(effect).params[index]; }
}  // namespace

EXPORT Vst::AEffect *VSTPluginMain(Vst::AudioMasterCallbackFunc host)
{
	auto p = new Plugin;
	p->host = host;
	p->params[0] = 1.0f;
	Vst::AEffect &e = p->effect;
	e.magic = Vst::kEffectMagic;
	e.dispatcher = Dispatch;
	e.process = e.processReplacing = Process;
	e.setParameter = SetParameter;
	e.getParameter = GetParameter;
	e.numPrograms = NumPresets;
	e.numParams = NumParams;
	e.numInputs = e.numOutputs = 2;
#ifdef NO_EDITOR
	e.flags = Vst::effFlagsCanReplacing;
	e.uniqueID = Vst::FourCC("oTg1");
#else
	e.flags = static_cast<Vst::VstFlags>(Vst::effFlagsCanReplacing | Vst::effFlagsHasEditor);
	e.uniqueID = Vst::FourCC("oTg2");
#endif
	e.ioRatio = 1.0f;
	e.object = p;
	e.version = 1000;
	return &e;
}
