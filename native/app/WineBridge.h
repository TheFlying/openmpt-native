// Windows plugins without yabridge: runs each one in a program for Windows (native/bridge), which Wine starts.
#pragma once

#include "afxwin.h"
#include <VstDefinitions.h>

#include <string>
#include <vector>

#include <sys/types.h>

OPENMPT_NAMESPACE_BEGIN

struct WineFiles
{
	std::string loader, host;  // The program that starts Wine, and native/bridge/Host.cpp
	std::vector<std::string> environment;
};
// Android packages can contain Wine. On Linux this is only for tests, with the two files in $OPENMPT_WINE and
// $OPENMPT_PLUGINHOST.
bool HasWine();
WineFiles PrepareWine();
// Returns the process, or -1
pid_t StartWine(const WineFiles &wine, std::vector<std::string> arguments, int input, int output);
// 64 or 32 for the processor of a Windows plugin, 0 for other files
int WindowsPluginBits(const char *path);
// The next call of the returned function starts this plugin
Vst::MainProc WindowsPluginMain(const std::string &path);

OPENMPT_NAMESPACE_END
