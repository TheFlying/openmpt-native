// Starts the native Linux version of the OpenMPT tracker, or one of its checks.

#include "stdafx.h"
#include "Moddoc.h"
#include "ModDocTemplate.h"
#include "Mptrack.h"
#include "PSRatioCalc.h"
#include "resource.h"
#include "../soundlib/Sndfile.h"

#include "mfcqt.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#ifdef NATIVE_TESTS
#include <QTest>
#endif
#include <QTimer>

#include <cstdio>

#ifdef __ANDROID__
#include "../android/Android.h"
#endif

#include "Tests.h"

OPENMPT_NAMESPACE_BEGIN

#ifdef NATIVE_TESTS
static QLineEdit *Edit(int id)
{
	for(QWidget *window : QApplication::topLevelWidgets())
	{
		if(window->objectName() == "IDD_PITCHSHIFT")
			return ControlHost::Find(window, id)->m_edit;
	}
	return nullptr;
}

static bool Near(int id, double expected)
{
	const double value = QLocale::system().toDouble(Edit(id)->text());
	const bool ok = std::abs(value - expected) <= 1e-6 * std::max(1.0, std::abs(expected));
	std::printf("%s control %d: %.9g, expected %.9g\n", ok ? "PASS" : "FAIL", id, value, expected);
	return ok;
}

// Operates the dialog with real key events and compares with independently calculated values.
static int SelfTest(CSoundFile &sndFile, SAMPLEINDEX smp, CPSRatioCalc &dlg)
{
	constexpr int SampleLengthNew = 2211, RowsNew = 2213, RowsOriginal = 2214, Ratio = 2215, DurationNew = 2216, Tempo = 2217, SampleLengthOriginal = 2212, DurationOriginal = 2219;
	const ModSample &sample = sndFile.GetSample(smp);
	const double length = sample.nLength, duration = length * 1000.0 / sample.GetSampleRate(sndFile.GetType());
	const double rows = duration / sndFile.GetRowDuration(TEMPO(125, 0), 6);
	const auto type = [](int id, const char *text) { Edit(id)->setFocus(); Edit(id)->selectAll(); QTest::keyClicks(Edit(id), text); };

	bool ok = Near(SampleLengthOriginal, length) && Near(DurationOriginal, duration);
	type(Ratio, "200");
	ok &= Near(SampleLengthNew, length * 2) & Near(DurationNew, duration * 2);
	type(DurationNew, "1");
	ok &= Near(Ratio, 100.0 / duration);
	type(Ratio, "5x0-");  // Letters and the minus sign must be rejected
	ok &= Near(Ratio, 50) & Near(SampleLengthNew, std::round(length / 2));
	type(Tempo, "125");
	type(2218, "6");
	ok &= Near(RowsOriginal, rows) & Near(RowsNew, rows / 2);
	QTest::mouseClick(ControlHost::Find(Edit(Ratio)->parentWidget(), IDOK)->m_widget, Qt::LeftButton);
	ok &= !Edit(Ratio)->window()->isVisible() && std::abs(dlg.m_ratio - 50.0) < 1e-9;
	std::printf("%s\n", ok ? "All checks passed" : "FAILED");
	return ok ? 0 : 1;
}
#endif  // NATIVE_TESTS

bool g_dark = false;
bool NativeDarkMode() { return g_dark; }


static CModDoc *FirstDocument()
{
	POSITION pos = theApp.GetModDocTemplate()->GetFirstDocPosition();
	return pos ? static_cast<CModDoc *>(theApp.GetModDocTemplate()->GetNextDoc(pos)) : nullptr;
}

#ifdef NATIVE_TESTS
static int DialogTest(CModDoc &modDoc)
{
	CPSRatioCalc dlg{modDoc.GetSoundFile(), 1, 100.0};
	dlg.Create(IDD_PITCHSHIFT, nullptr);
	ToWidget(dlg.m_hWnd)->show();
	return SelfTest(modDoc.GetSoundFile(), 1, dlg);
}
#endif  // NATIVE_TESTS

static int RenderAll(const QString &directory)
{
	QDir().mkpath(directory);
	for(int i = 0; i < g_numDialogTemplates; i++)
	{
		NativeDialog dialog{g_dialogTemplates[i], nullptr};
		if(!dialog.grab().save(directory + "/" + dialog.objectName() + ".png"))
			qFatal("Cannot save picture");
	}
	std::printf("%d dialogs\n", g_numDialogTemplates);
	return 0;
}

static int RunTracker(int (*test)(CModDoc &), const QString &picture)
{
	CWinApp &tracker = *AfxGetApp();
	if(!tracker.InitInstance())
		return tracker.ExitInstance();
	int result = 0;
	if(test || !picture.isEmpty())
	{
		QTimer::singleShot(500, [&] {
			result = 1;
			CModDoc *modDoc = FirstDocument();
			if(test && !modDoc)
				std::printf("FAILED: No module is open\n");
			else if(test)
				result = test(*modDoc);
			else
				result = ToWidget(tracker.m_pMainWnd->m_hWnd)->grab().save(picture) ? 0 : 1;
			if(modDoc)
				modDoc->SetModifiedFlag(FALSE);
			tracker.m_pMainWnd->PostMessage(WM_CLOSE);
		});
	}
	const int exitCode = tracker.Run();
	return result ? result : exitCode;
}

OPENMPT_NAMESPACE_END

int main(int argc, char **argv)
{
	// The names of modules must be absolute because OpenMPT changes the current directory
	const auto absolute = [](const char *path) { return QFile::encodeName(QFileInfo{QFile::decodeName(path)}.absoluteFilePath()); };
	std::vector<QByteArray> values;
	int (*test)(CModDoc &) = nullptr;
	QString picture, renderAll;
	for(int i = 0; i < argc; i++)
	{
		const QByteArray arg = argv[i];
		if(arg == "--help")
		{
			std::printf("Usage: %s [options] [modules]\n"
				"  --dark                  Use dark mode\n"
				"Checks:\n"
				"  --picture <file>        Save a picture of the main window and exit\n"
				"  --render-all <folder>   Save pictures of all dialog layouts and exit\n"
#ifdef NATIVE_TESTS
				"  --selftest <module>     Operate the time-stretch calculator and check its results\n"
				"  --patterntest <module>  Operate the pattern editor and check what it shows\n"
				"  --paneltest <module>    Operate the tabs above the lower half of the window\n"
				"  --bartest <module>      Operate the tool bar and the tree\n"
				"  --settingstest <module> Operate the settings window\n"
				"  --miditest <MIDI file>  Check that all instruments of a MIDI file have sounds\n"
				"  --exporttest <module>   Export the module as a MIDI file\n"
				"  --vsttest <module>      Operate the plugin manager and the windows of plugins\n"
				"  --banktest <module>     Measure playing and importing instruments of the sound banks (audible)\n"
				"  --pictures <folder>     Save pictures during --paneltest, --bartest and --settingstest\n"
				"  --playtest <module>     Play the module for a few seconds (audible)\n"
#endif  // NATIVE_TESTS
				, argv[0]);
			return 0;
		} else if(arg == "--dark")
			g_dark = true;
#ifdef NATIVE_TESTS
		else if(arg == "--selftest")
			test = DialogTest;
		else if(arg == "--patterntest")
			test = PatternTest;
		else if(arg == "--paneltest")
			test = PanelTest;
		else if(arg == "--bartest")
			test = BarTest;
		else if(arg == "--settingstest")
			test = SettingsTest;
		else if(arg == "--miditest")
			test = MidiTest;
		else if(arg == "--banktest")
			test = BankTest;
		else if(arg == "--vsttest")
			test = VstTest;
		else if(arg == "--exporttest")
			test = ExportTest;
		else if(arg == "--pictures" && i + 1 < argc)
			g_pictureFolder = QFile::decodeName(absolute(argv[++i]));
		else if(arg == "--playtest")
			test = PlayTest;
#endif  // NATIVE_TESTS
		else if(arg == "--picture" && i + 1 < argc)
			picture = QFile::decodeName(absolute(argv[++i]));
		else if(arg == "--render-all" && i + 1 < argc)
			renderAll = QFile::decodeName(absolute(argv[++i]));
		else
			values.push_back(!i || arg.startsWith('-') ? arg : absolute(argv[i]));
	}
	std::vector<char *> pointers;
	for(QByteArray &value : values)
		pointers.push_back(value.data());
	int count = static_cast<int>(pointers.size());
	pointers.push_back(nullptr);

	QApplication app{count, pointers.data()};
#ifdef __ANDROID__
	SetUpAndroid();
#endif
	QGuiApplication::setDesktopFileName("openmpt-linux");  // Gives the windows their icon on Wayland
	QApplication::setQuitOnLastWindowClosed(false);
	::setlocale(LC_NUMERIC, "C");
	ApplyWindowsLook(g_dark);
#ifdef __ANDROID__
	SetAndroidFonts();
#endif
	InstallKeyboard();
	return renderAll.isEmpty() ? RunTracker(test, picture) : RenderAll(renderAll);
}
