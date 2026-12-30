#!/usr/bin/env python3
"""Creates adapted copies of the few original files that assume Windows data
sizes or start parts of the program that are not ported yet.

The originals are never modified. Every substitution must match exactly once, so
a change in upstream OpenMPT that affects one of them stops the build.
Usage: adapt.py <repository root> <output directory>
"""
import pathlib
import sys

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
                             # Not ported yet: tool bar, tree view, start screen, list of modified documents (MFC's own question appears instead)
                             ("	if (!m_wndToolBar.Create(this)) return -1;\n", ""),
                             ("	if (!m_wndTree.Create(this, IDD_TREEVIEW, TrackerSettings::Instance().treeViewOnLeft ? CBRS_LEFT : CBRS_RIGHT, IDD_TREEVIEW)) return -1;\n", ""),
                             ("	m_wndToolBar.Init(this);\n	m_wndTree.RecalcLayout();\n", ""),
                             ("const bool shouldLoad = !m_unloading &&", "const bool shouldLoad = false && !m_unloading &&"),
                             ("	if(!(TrackerSettings::Instance().patternSetup & PatternSetup::NoCustomCloseDialog))\n	{\n		// Show modified", "	if(false)\n	{\n		// Show modified")],
    # Not ported yet: the upper half of the document window and all lower halves except the pattern editor
    "mptrack/Childfrm.cpp": [
        ("	// create a splitter with 2 rows, 1 column\n", "#if 0\n"),
        ("	const BOOL bStatus = ChangeViewClass(RUNTIME_CLASS(CViewGlobals), pContext);\n", "#endif\n	pContext->m_pNewViewClass = RUNTIME_CLASS(CViewPattern);\n	CWnd *view = CreateView(pContext);\n	const BOOL bStatus = (view != nullptr);\n	m_dpi = HighDPISupport::GetDpiForWindow(m_hWnd);\n	if(view)\n	{\n		m_hWndView = view->m_hWnd;\n		m_currentViewClassName = pContext->m_pNewViewClass->m_lpszClassName;\n		AttachPatternControls(static_cast<CView &>(*view), *this);\n	}\n"),
        ("CChildFrame::CChildFrame()\n", "void AttachPatternControls(CView &view, CWnd &frame);  // native/app/PatternControls.cpp\n\nCChildFrame::CChildFrame()\n"),
    ],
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
        # Not ported yet: splash screen, welcome dialog
        ("if(cmdInfo.m_bShowSplash && TrackerSettings::Instance().m_ShowSplashScreen)", "if(false)"),
        ("		new WelcomeDlg(m_pMainWnd);\n", ""),
        # Never compiled upstream
        ("IsComponentAvailable(m_PulseAudio)", "IsComponentAvailable(m_Pulseaudio)"),
        ("IsComponentAvailable(m_PulseAudioSimple)", "IsComponentAvailable(m_PulseaudioSimple)"),
        ("appInfo.SetHWND(*m_pMainWnd);", ""),
    ],
    "mptrack/FolderScanner.cpp": [
        ('_tcscmp(m_wfd.cFileName, _T("..")) && _tcscmp(m_wfd.cFileName, _T("."))', 'strcmp(m_wfd.cFileName, "..") && strcmp(m_wfd.cFileName, ".")'),
    ],
    # The branch for other systems has never been compiled upstream
    "src/mpt/textfile/textfile.hpp": [("result = encoding::locale;", "result = encoding{encoding::type::utf8, encoding::header::none};")],
}


def main():
    root, out = map(pathlib.Path, sys.argv[1:])
    for name, substitutions in SUBSTITUTIONS.items():
        text = (root / name).read_text(encoding="utf-8")
        for old, new in substitutions:
            if text.count(old) != 1:
                sys.exit(f"{name}: expected exactly one occurrence of {old!r}, found {text.count(old)}")
            text = text.replace(old, new)
        target = out / name.removeprefix("src/")
        text = f'#line 1 "{root / name}"\n{text}'
        if not target.exists() or target.read_text(encoding="utf-8") != text:
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(text, encoding="utf-8")


main()
