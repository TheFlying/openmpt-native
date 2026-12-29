// First native Linux piece of the OpenMPT tracker: runs the original
// time-stretch calculator dialog on a sample of a real module.

#include "stdafx.h"
#include "PSRatioCalc.h"
#include "../soundlib/Sndfile.h"
#include "../common/FileReader.h"

#include "mfcqt.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QPushButton>
#include <QTest>

#include <cstdio>

OPENMPT_NAMESPACE_BEGIN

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
static int SelfTest(const CSoundFile &sndFile, SAMPLEINDEX smp, CPSRatioCalc &dlg)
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

static int Run(int argc, char **argv)
{
	QApplication app{argc, argv};
	QCommandLineParser args;
	args.addHelpOption();
	args.addPositionalArgument("module", "Module to take the sample from");
	args.addOption({"dark", "Use dark mode"});
	args.addOption({"sample", "Sample number", "number", "1"});
	args.addOption({"screenshot", "Save a picture of the dialog and exit", "file"});
	args.addOption({"render-all", "Save pictures of all OpenMPT dialog layouts and exit", "directory"});
	args.addOption({"selftest", "Operate the dialog automatically and check the results"});
	args.process(app);
	ApplyWindowsLook(args.isSet("dark"));

	if(args.isSet("render-all"))
	{
		QDir().mkpath(args.value("render-all"));
		for(int i = 0; i < g_numDialogTemplates; i++)
		{
			NativeDialog dialog{g_dialogTemplates[i], nullptr};
			if(!dialog.grab().save(args.value("render-all") + "/" + dialog.objectName() + ".png"))
				qFatal("Cannot save picture");
		}
		std::printf("%d dialogs\n", g_numDialogTemplates);
		return 0;
	}

	if(args.positionalArguments().isEmpty())
		args.showHelp(1);
	QFile file{args.positionalArguments().front()};
	if(!file.open(QIODevice::ReadOnly))
		qFatal("Cannot open %s", qPrintable(file.fileName()));
	const QByteArray data = file.readAll();
	auto sndFile = std::make_unique<CSoundFile>();
	if(!sndFile->Create(FileReader(mpt::byte_cast<mpt::const_byte_span>(mpt::span<const char>(data.data(), data.size())))))
		qFatal("Not a module: %s", qPrintable(file.fileName()));
	const int sample = args.value("sample").toInt();
	if(sample < 1 || sample > sndFile->GetNumSamples() || !sndFile->GetSample(static_cast<SAMPLEINDEX>(sample)).nLength)
		qFatal("Sample %d is empty or does not exist", sample);

	CPSRatioCalc dlg{*sndFile, static_cast<SAMPLEINDEX>(sample), 100.0};
	if(args.isSet("selftest") || args.isSet("screenshot"))
	{
		dlg.Create();
		QWidget *window = Edit(2215)->window();
		window->show();
		if(args.isSet("screenshot"))
			return window->grab().save(args.value("screenshot")) ? 0 : 1;
		return SelfTest(*sndFile, static_cast<SAMPLEINDEX>(sample), dlg);
	}
	if(dlg.DoModal() == IDOK)
		std::printf("Stretch ratio: %.6g%%\n", dlg.m_ratio);
	return 0;
}

OPENMPT_NAMESPACE_END

int main(int argc, char **argv) { return OPENMPT_NAMESPACE::Run(argc, argv); }
