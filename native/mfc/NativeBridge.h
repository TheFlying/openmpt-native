// Takes the place of pluginBridge/BridgeWrapper.h: plugins always run inside the program on Linux.
// For Windows plugins, yabridge has the role of OpenMPT's own bridge. It makes them look like native ones.
#pragma once

#include "afxwin.h"
#include "mpt/exception/runtime_error.hpp"
#include "../common/ComponentManager.h"

#include <VstDefinitions.h>

OPENMPT_NAMESPACE_BEGIN

struct VSTPluginLib;

enum PluginArch : int
{
	PluginArch_unknown = 0,
	PluginArch_x86 = 32,
	PluginArch_amd64 = 64,
	PluginArch_arm = 128 + 32,
	PluginArch_arm64 = 128 + 64,
};

class ComponentPluginBridge : public ComponentBase
{
public:
	enum Availability { AvailabilityUnknown = 0, AvailabilityOK = 1, AvailabilityMissing = -1, AvailabilityWrongVersion = -2 };
	Availability GetAvailability() const { return AvailabilityMissing; }
	mpt::PathString GetFileName() const { return {}; }
protected:
	ComponentPluginBridge() : ComponentBase{ComponentTypeBundled} {}
	bool DoInitialize() override { return false; }
};
#define NATIVE_BRIDGE(name, id) class name : public ComponentPluginBridge { MPT_DECLARE_COMPONENT_MEMBERS(name, id) }
NATIVE_BRIDGE(ComponentPluginBridge_x86, "PluginBridge-x86");
NATIVE_BRIDGE(ComponentPluginBridgeLegacy_x86, "PluginBridgeLegacy-x86");
NATIVE_BRIDGE(ComponentPluginBridge_amd64, "PluginBridge-amd64");
NATIVE_BRIDGE(ComponentPluginBridgeLegacy_amd64, "PluginBridgeLegacy-amd64");
#undef NATIVE_BRIDGE

class BridgeWrapper
{
public:
	class BridgeException : public mpt::runtime_error
	{
	public:
		BridgeException() : mpt::runtime_error(U_("There is no plugin bridge")) { }
	};
	class BridgeNotFoundException : public BridgeException { };

	static Vst::AEffect *Create(const VSTPluginLib &, bool) { throw BridgeNotFoundException{}; }
	static PluginArch GetPluginBinaryType(const mpt::PathString &path);  // VstNative.cpp
};

// Crashes are left to the system
namespace Windows::SEH
{
struct Code { };
template <typename Tfn>
DWORD TryOrError(const Tfn &fn)
{
	fn();
	return 0;
}
}  // namespace Windows::SEH

// The kind of plugins that file dialogs and searches look for
#ifdef __ANDROID__
#define PLUGIN_EXTENSION "dll"
#else
#define PLUGIN_EXTENSION "so"
#endif
mpt::PathString PluginFolder(const mpt::PathString &last);  // ~/.vst if no folder was chosen before. File dialogs hide it.
bool CanShowPluginWindow();
void *PluginParentWindow(HWND hwnd, const CString &title);  // The window of the X server that a plugin puts its own one into
CSize PluginAreaSize(HWND hwnd, int width, int height);     // Space for the plugin in the editor window

OPENMPT_NAMESPACE_END
