#!/usr/bin/env python3
"""Creates adapted copies of the few original files that assume Windows data
sizes or start parts of the program that are not ported yet.

The originals are never modified. Every substitution must match exactly once, so
a change in upstream OpenMPT that affects one of them stops the build.
Usage: adapt.py <repository root> <output directory>
"""
import pathlib
import sys

def between(first, end):
    """A part of a file that is too long to be repeated here: starts with one text and stops before another one"""
    return lambda text: text[text.index(first):text.index(end)] if text.count(first) == 1 and text.count(end) == 1 else None


SUBSTITUTIONS = {
    # long has 64 bits on Linux
    "mptrack/Moddoc.cpp": [
        ("static_assert(sizeof(long) == sizeof(m_bModified));", "static_assert(sizeof(LONG) == sizeof(m_bModified));"),
        ("InterlockedExchange(reinterpret_cast<long *>(&m_bModified)", "InterlockedExchange(reinterpret_cast<LONG *>(&m_bModified)"),
    ],
    # wchar_t has 32 bits on Linux. The native .ini functions read and write UTF-8 instead of UTF-16.
    "mptrack/SettingsIni.cpp": [("static_assert(sizeof(wchar_t) == 2);", "")],
    # File names are not wide strings on Linux
    "mptrack/MainFrm.cpp": [("mpt::winstring path = pathMPT.AsNative();", "mpt::winstring path = pathMPT.ToWide();"),
                             ("mpt::PathString::FromNative(fileName.data())", "mpt::PathString::FromWide(fileName.data())"),
                             # Not ported yet: start screen
                             ("const bool shouldLoad = !m_unloading &&", "const bool shouldLoad = false && !m_unloading &&")],
    "mptrack/View_smp.cpp": [("mpt::PathString::FromNative(fileName.data())", "mpt::PathString::FromWide(fileName.data())")],
    "mptrack/View_ins.cpp": [("mpt::PathString::FromNative(fileName.data())", "mpt::PathString::FromWide(fileName.data())")],
    "mptrack/ExternalSamples.cpp": [
        ('_T("Missing External Samples - ") + m_modDoc.GetPathNameMpt().GetFilename().AsNative()', '_T("Missing External Samples - ") + m_modDoc.GetPathNameMpt().GetFilename().ToWide()'),
        ('_T("Modified External Samples - ") + m_modDoc.GetPathNameMpt().GetFilename().AsNative()', '_T("Modified External Samples - ") + m_modDoc.GetPathNameMpt().GetFilename().ToWide()'),
        ('_T("Unable to load sample:\\n") + fileName.AsNative()', '_T("Unable to load sample:\\n") + fileName.ToWide()'),
    ],
    "mptrack/OPLExport.cpp": [('mpt::PathString::FromNative(MPT_TFORMAT(" ({})")', 'mpt::PathString::FromWide(MPT_TFORMAT(" ({})")')],
    # Not ported yet: windows of plugins
    "mptrack/mod2midi.cpp": [('mpt::PathString::FromNative(MPT_TFORMAT(" ({})")', 'mpt::PathString::FromWide(MPT_TFORMAT(" ({})")')],
    # Selecting the old pen again relies on HGDIOBJ being void *
    "mptrack/Ctrl_seq.cpp": [("HGDIOBJ oldPen = dc.SelectStockObject(DC_PEN);", "HGDIOBJ oldPen = dc.SelectObject(::GetStockObject(DC_PEN));")],
    "mptrack/TrackerSettings.cpp": [
        ("TCHAR dir[MAX_PATH] = {0};", "char dir[MAX_PATH] = {0};"),
        # Dark mode has its own set of pattern, sample and envelope colours
        ('conf.Read<uint32>(UL_("Display"), colorName,', 'conf.Read<uint32>(NativeDarkMode() ? UL_("Display Dark Mode") : UL_("Display"), colorName,'),
        ('conf.Write<uint32>(UL_("Display"), MPT_UFORMAT("Color{}")', 'conf.Write<uint32>(NativeDarkMode() ? UL_("Display Dark Mode") : UL_("Display"), MPT_UFORMAT("Color{}")'),
        ("	colours[MODCOLOR_SAMPLE_CUEPOINT] = RGB(0xFF, 0xCC, 0x30);\n", """	colours[MODCOLOR_SAMPLE_CUEPOINT] = RGB(0xFF, 0xCC, 0x30);
	if(!NativeDarkMode())
		return;
	colours[MODCOLOR_BACKNORMAL] = RGB(0x18, 0x18, 0x18);
	colours[MODCOLOR_TEXTNORMAL] = RGB(0xD0, 0xD0, 0xD0);
	colours[MODCOLOR_BACKCURROW] = RGB(0x48, 0x48, 0x48);
	colours[MODCOLOR_BACKRECORDROW] = RGB(0x48, 0x48, 0x48);
	colours[MODCOLOR_TEXTCURROW] = RGB(0xFF, 0xFF, 0xFF);
	colours[MODCOLOR_BACKSELECTED] = RGB(0xE0, 0xE0, 0xE0);
	colours[MODCOLOR_TEXTSELECTED] = RGB(0x00, 0x00, 0x00);
	colours[MODCOLOR_BACKPLAYCURSOR] = RGB(0x60, 0x58, 0x18);
	colours[MODCOLOR_TEXTPLAYCURSOR] = RGB(0xFF, 0xFF, 0xFF);
	colours[MODCOLOR_BACKHILIGHT] = RGB(0x26, 0x2E, 0x26);
	colours[MODCOLOR_NOTE] = RGB(0x90, 0xB8, 0xFF);
	colours[MODCOLOR_INSTRUMENT] = RGB(0x50, 0xD0, 0xD0);
	colours[MODCOLOR_VOLUME] = RGB(0x60, 0xD8, 0x60);
	colours[MODCOLOR_PANNING] = RGB(0x50, 0xD0, 0xD0);
	colours[MODCOLOR_PITCH] = RGB(0xE0, 0xD0, 0x50);
	colours[MODCOLOR_GLOBALS] = RGB(0xFF, 0x80, 0x80);
	colours[MODCOLOR_DODGY_COMMANDS] = RGB(0xFF, 0x50, 0x50);
"""),
        ("TrackerSettings::TrackerSettings(", "bool NativeDarkMode();  // native/app/main.cpp\n\nTrackerSettings::TrackerSettings("),
    ],
    "mptrack/Mptrack.cpp": [
        ("std::vector<TCHAR> curDir(", "std::vector<char> curDir("),
        ("mpt::PathString::FromNative(param)", "mpt::PathString::FromWide(param)"),
        ("TCHAR dir[MAX_PATH] = { 0 };", "char dir[MAX_PATH] = { 0 };"),
        ("mpt::PathString::FromNative(filenameExpanded.data())", "mpt::PathString::FromWide(filenameExpanded.data())"),
        # A saved SoundFont that has been removed must not hide the one of the system
        ("		else if(!filename.empty())\n			midiLibrary[prog] =", "		else if(!filename.empty() && (!midiLibrary[prog] || mpt::native_fs{}.is_file(theApp.PathInstallRelativeToAbsolute(filename))))\n			midiLibrary[prog] ="),
        # Not ported yet: splash screen, welcome dialog
        ("if(cmdInfo.m_bShowSplash && TrackerSettings::Instance().m_ShowSplashScreen)", "if(false)"),
        ("		new WelcomeDlg(m_pMainWnd);\n", ""),
        # Never compiled upstream
        ("IsComponentAvailable(m_PulseAudio)", "IsComponentAvailable(m_Pulseaudio)"),
        ("IsComponentAvailable(m_PulseAudioSimple)", "IsComponentAvailable(m_PulseaudioSimple)"),
        ("appInfo.SetHWND(*m_pMainWnd);", ""),
    ],
    "mptrack/View_tre.cpp": [
        # Version of Windows
        ('#if MPT_WINNT_AT_LEAST(MPT_WIN_7)', '#if 1'),
        # File names are not wide strings on Linux
        ('std::vector<TCHAR> curDir(', 'std::vector<char> curDir('),
        ('dlsBank.GetFileName().GetFilename().AsNative().c_str(), IMAGE_FOLDER', 'dlsBank.GetFileName().GetFilename().ToCString(), IMAGE_FOLDER'),
        ('Resolve(file.AsNative().c_str())', 'Resolve(file.ToWide().c_str())'),
        ('InsLibGetFullPath(hItem).AsNative() + _T(\'\\0\')', 'InsLibGetFullPath(hItem).ToWide() + _T(\'\\0\')'),
        ('_tcscmp(wfd.cFileName, _T(".."))', 'strcmp(wfd.cFileName, "..")'),
        ('_tcscmp(wfd.cFileName, _T("."))', 'strcmp(wfd.cFileName, ".")'),
        ('const auto nativePath = (m_InstrLibPath.AsNative() + wfd.cFileName);', 'const auto nativePath = m_InstrLibPath.ToWide() + mpt::PathString::FromNative(wfd.cFileName).ToWide();'),
        ('m_fileBrowserEntries.push_back({wfd.cFileName,', 'm_fileBrowserEntries.push_back({mpt::PathString::FromNative(wfd.cFileName).ToWide(),'),
        ('m_InstrLibPath.GetDirectoryWithDrive().AsNative();', 'm_InstrLibPath.GetDirectoryWithDrive().ToWide();'),
        ('mpt::PathString::FromNative(prevDir.substr(', 'mpt::PathString::FromWide(prevDir.substr('),
        ('mpt::PathString::FromNative(prevDir);', 'mpt::PathString::FromWide(prevDir);'),
        ('sndFile.GetSamplePath(smpID).AsNative());', 'sndFile.GetSamplePath(smpID).ToWide());'),
        ('SetMidiInstrument(m_itemDrag.val1, mpt::PathString::FromNative(', 'SetMidiInstrument(m_itemDrag.val1, mpt::PathString::FromWide('),
        ('SetMidiPercussion(m_itemDrag.val1, mpt::PathString::FromNative(', 'SetMidiPercussion(m_itemDrag.val1, mpt::PathString::FromWide('),
        ('mpt::PathString::FromNative(info->item.pszText)', 'mpt::PathString::FromWide(info->item.pszText)'),
        ('mpt::PathString file(mpt::PathString::FromNative(fileName.data()));', 'mpt::PathString file(mpt::PathString::FromWide(fileName.data()));'),
        # The instrument library lists mounted folders instead of drives. The original part is replaced from its first to its last line.
        (between('\t\t\tTCHAR s[] = _T("?:\\\\");\n', '\t\t// Enumerating Directories and samples/instruments'), """			for(const mpt::winstring &folder : GetMountedFolders())
			{
				const HICON icon = GetFolderIcon(folder.c_str());
				const int imageIndex = icon ? images.Add(icon) : IMAGE_FOLDER;
				m_fileBrowserEntries.push_back({folder, 0, 0, static_cast<uint32>(imageIndex < 0 ? IMAGE_FOLDER : imageIndex), false});
				DestroyIcon(icon);
			}
		}

"""),
    ],
    # The update check only offers versions for Windows
    "common/BuildSettings.h": [("#define MPT_ENABLE_UPDATE\n", "")],
    "mptrack/GeneralConfigDlg.cpp": [
        ("mpt::RawPathString fileW = file.AsNative();", "std::wstring fileW = file.ToWide();"),
        ("fileW = fileW.substr(basePath.Length());", "fileW = fileW.substr(basePath.ToWide().size());"),
        ("m_defaultTemplate.SetWindowText(file.AsNative().c_str());", "m_defaultTemplate.SetWindowText(file.ToWide().c_str());"),
        ('defaultFile.AsNative().find_first_of(_T("/\\\\")) == mpt::RawPathString::npos', 'defaultFile.ToWide().find_first_of(L"/") == std::wstring::npos'),
        ("m_defaultTemplate.SetWindowText(defaultFile.AsNative().c_str());", "m_defaultTemplate.SetWindowText(defaultFile.ToWide().c_str());"),
    ],
    "mptrack/PathConfigDlg.cpp": [
        ("GetDefaultDir().AsNative().c_str()", "GetDefaultDir().ToWide().c_str()"),
        ("dlg.GetDirectory().AsNative().c_str()", "dlg.GetDirectory().ToWide().c_str()"),
    ],
    "mptrack/AdvancedConfigDlg.cpp": [
        # Never compiled upstream since the type of the map has changed
        ("->second.IsDefault();", "->second.value().IsDefault();"),
    ],
    # Colour schemes only have the colours that differ from the original (light) ones
    "mptrack/ColorConfigDlg.cpp": [
        ("static constexpr struct ColorDescriptions\n", "void GetClassicColourScheme(std::array<COLORREF, MAX_MODCOLORS> &colours);  // native/app/AppNative.cpp\n\nstatic constexpr struct ColorDescriptions\n"),
        ("	if(scheme != nullptr)\n	{\n", "	if(scheme != nullptr)\n	{\n		GetClassicColourScheme(CustomColors);\n"),
        ("	TrackerSettings::GetDefaultColourScheme(CustomColors);\n	{\n", "	GetClassicColourScheme(CustomColors);\n	{\n"),
    ],
    "mptrack/dlg_misc.cpp": [
        ("bank.GetFileName().AsNative() + _T(", "bank.GetFileName().ToWide() + _T("),
    ],
    "mptrack/AutoSaver.cpp": [
        ("mpt::winstring path = fileName.AsNative() + _T('\\0');", "mpt::winstring path = fileName.ToWide() + _T('\\0');"),
        ("std::filesystem::create_directories(mpt::support_long_path(path.AsNative()), ec);", "std::filesystem::create_directories(path.AsNative().c_str(), ec);"),
        # Two songs whose names only differ in upper and lower case have separate files on Linux
        ("		foundfiles.push_back(std::move(fileName));\n", "		if(fileName.GetFilename().ToWide().starts_with(GetBaseName(modDoc).ToWide() + L\".AutoSave.\"))\n			foundfiles.push_back(std::move(fileName));\n"),
    ],
    "mptrack/FolderScanner.cpp": [
        ('_tcscmp(m_wfd.cFileName, _T("..")) && _tcscmp(m_wfd.cFileName, _T("."))', 'strcmp(m_wfd.cFileName, "..") && strcmp(m_wfd.cFileName, ".")'),
    ],
    # The branch for other systems has never been compiled upstream
    "src/mpt/textfile/textfile.hpp": [("result = encoding::locale;", "result = encoding{encoding::type::utf8, encoding::header::none};")],
}


# Plugins are shared libraries for Linux. yabridge turns Windows plugins into those.
BRIDGE = ('#include "../pluginBridge/BridgeWrapper.h"', '#include "NativeBridge.h"')
SUBSTITUTIONS["mptrack/Vstplug.cpp"] = [
    BRIDGE,
    ("#elif MPT_OS_GENERIC_UNIX", "#else"),
    ('#elif !defined(CPPCHECK)\n#error Platform-specific code missing\n', ""),
    ("		if(HasEditor())\n			return new COwnerVstEditor", "		if(HasEditor() && CanShowPluginWindow())\n			return new COwnerVstEditor"),
]
SUBSTITUTIONS["soundlib/plugins/PluginManager.cpp"] = [('#include "../../pluginBridge/BridgeWrapper.h"', BRIDGE[1])]
SUBSTITUTIONS["mptrack/VSTEditor.cpp"] = [
    ('#include "Vstplug.h"', '#include "Vstplug.h"\n#include "NativeBridge.h"'),
    ("0, 0, m_plugWindow.m_hWnd, 0);", "0, 0, PluginParentWindow(m_plugWindow.m_hWnd, vstPlug.GetDefaultEffectName()), 0);"),
    ("	m_height = contentHeight;\n", "	m_height = contentHeight;\n	const CSize area = PluginAreaSize(m_plugWindow.m_hWnd, contentWidth, contentHeight);\n	contentWidth = area.cx;\n	contentHeight = area.cy;\n"),
]
SUBSTITUTIONS["mptrack/AbstractVstEditor.cpp"] = [("mpt::PathString::FromNative(fileName.data())", "mpt::PathString::FromWide(fileName.data())")]
SUBSTITUTIONS["mptrack/SelectPluginDialog.cpp"] = [
    BRIDGE,
    ('.DefaultExtension(U_("dll"))', '.DefaultExtension(U_(PLUGIN_EXTENSION))'),
    ('U_("VST Plugins|*.dll;*.vst3||")', 'U_("VST Plugins|*." PLUGIN_EXTENSION "||")'),
    ('P_(".dll")', 'P_("." PLUGIN_EXTENSION)'),
    (".WorkingDirectory(TrackerSettings::Instance().PathPlugins.GetWorkingDir())", ".WorkingDirectory(PluginFolder(TrackerSettings::Instance().PathPlugins.GetWorkingDir()))"),
    ("BrowseForFolder dlg(TrackerSettings::Instance().PathPlugins.GetWorkingDir(),", "BrowseForFolder dlg(PluginFolder(TrackerSettings::Instance().PathPlugins.GetWorkingDir()),"),
]

# The sound thread waited for the sound server while it held the lock of the song, and took it again right afterwards.
# Anything else that needs the song, such as playing or importing an instrument, could wait for seconds.
for device, name in (("PulseaudioSimple", "SoundDevicePulseSimple"), ("Pulseaudio", "SoundDevicePulseaudio")):
    write = between("	error = 0;\n	static_assert(sizeof(somefloat32) == 4);\n", "	m_StatisticLastLatencyFrames.store(latencyFrames);\n")
    SUBSTITUTIONS[f"src/openmpt/sounddevice/{name}.cpp"] = [
        (write, ""),
        ("	bool needsClose = false;\n", ""),
        ("	CallbackLockedAudioProcessDone();\n	if(needsClose)\n	{\n		RequestClose();\n		return;\n	}\n", "	CallbackLockedAudioProcessDone();\n"),
        ("	// We block in InternalFillAudioBuffer and thus have no need to wait further\n	return;\n", """	// Runs without the lock
	int error = 0;
	static_assert(sizeof(somefloat32) == 4);
	if(pa_simple_write(m_PA_SimpleOutput, m_OutputBuffer.data(), m_OutputBuffer.size() * sizeof(somefloat32), &error) < 0)
	{
		SendDeviceMessage(LogError, MPT_UFORMAT_MESSAGE("pa_simple_write failed: {}")(PulseErrorString(error)));
		RequestClose();
	}
"""),
    ]


def main():
    root, out = map(pathlib.Path, sys.argv[1:])
    for name, substitutions in SUBSTITUTIONS.items():
        text = (root / name).read_text(encoding="utf-8")
        for old, new in substitutions:
            if callable(old):
                old = old(text) or sys.exit(f"{name}: the start or end of a part was not found exactly once")
            if text.count(old) != 1:
                sys.exit(f"{name}: expected exactly one occurrence of {old!r}, found {text.count(old)}")
            text = text.replace(old, new)
        target = out / name.removeprefix("src/").removeprefix("common/")
        text = f'#line 1 "{root / name}"\n{text}'
        if not target.exists() or target.read_text(encoding="utf-8") != text:
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(text, encoding="utf-8")


main()
