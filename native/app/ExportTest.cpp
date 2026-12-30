// Operates the MIDI export window. The written file is checked by test/check_midi.py.

#include "stdafx.h"

#include "mfcqt.h"

#include "Tests.h"

#include "Mainfrm.h"
#include "Moddoc.h"
#include "Mptrack.h"
#include "mod2midi.h"
#include "resource.h"
#include "../soundlib/plugins/PluginManager.h"
#include "../soundlib/plugins/PlugInterface.h"

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>

OPENMPT_NAMESPACE_BEGIN

namespace
{
int g_failures = 0, g_checks = 0;

void Check(bool ok, const QString &what)
{
	g_checks++;
	g_failures += !ok;
	if(!ok)
		std::printf("FAIL %s\n", qPrintable(what));
}
}  // namespace

int ExportTest(CModDoc &modDoc)
{
	g_answerMessages = [](const QString &text) {
		Check(false, "Message: " + text);
		return IDOK;
	};
	QTemporaryDir temporary;
	const QString folder = g_pictureFolder.isEmpty() ? temporary.path() : g_pictureFolder;
	QDir().mkpath(folder);
	const QString file = folder + "/export.mid";
	QFile::remove(file);
	CSoundFile &sndFile = modDoc.GetSoundFile();
	// The export replaces the plugins of the song for a while
	SNDMIXPLUGIN &plugin = sndFile.m_MixPlugins[20];  // A slot of an exported instrument would move the notes of the instrument to the track of the plugin
	plugin.Info.dwPluginId1 = PLUGMAGIC('V', 's', 't', 'P');
	plugin.Info.dwPluginId2 = PLUGMAGIC('M', 'M', 'I', 'D');
	theApp.GetPluginManager()->CreateMixPlugin(plugin, sndFile);
	IMixPlugin *const midiPlugin = plugin.pMixPlugin;
	Check(midiPlugin != nullptr, "The MIDI Input Output plugin is available");
	const auto instruments = sndFile.GetNumInstruments();
	const auto position = sndFile.Order.GetCurrentSequenceIndex();

	bool operated = false, saved = false;
	QTimer::singleShot(200, qApp, [&] {
		QWidget *window = QApplication::activeModalWidget();
		ControlHost *host = window ? ControlHost::Of(window) : nullptr;
		auto dialog = host ? dynamic_cast<CModToMidi *>(host->m_wnd) : nullptr;
		Check(dialog != nullptr, "The export window opens");
		if(!dialog)
			return;
		operated = true;
		auto &instrument = static_cast<CComboBox &>(*dialog->GetDlgItem(IDC_COMBO1));
		auto &channel = static_cast<CComboBox &>(*dialog->GetDlgItem(IDC_COMBO2));
		auto &program = static_cast<CComboBox &>(*dialog->GetDlgItem(IDC_COMBO3));
		const auto select = [&](CComboBox &box, int item) {
			box.SetCurSel(item);
			ControlHost::Of(box.m_hWnd)->NotifyParent(CBN_SELCHANGE);
		};
		Check(instrument.GetCount() > 0, "The instruments are listed");
		Check(channel.GetCount() == 18, QString{"%1 MIDI channels"}.arg(channel.GetCount()));
		select(instrument, 0);
		if(channel.GetCurSel() == 2)
			select(channel, 1);
		Check(program.GetCount() == 129, QString{"%1 programs"}.arg(program.GetCount()));
		select(program, 41);
		// The last instrument becomes percussion, which has another list
		const int last = instrument.GetCount() - 1;
		if(last > 0)
		{
			select(instrument, last);
			select(channel, 2);
			Check(program.GetCount() == 62, QString{"%1 percussion instruments"}.arg(program.GetCount()));
			select(program, 42 - 23);
			select(instrument, 0);
			Check(program.GetCurSel() == 41, "The program is remembered");
		}
		if(!g_pictureFolder.isEmpty())
			window->grab().save(folder + "/export.png");
		QTimer::singleShot(200, qApp, [&] {
			auto files = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
			Check(files != nullptr, "The program asks for the name of the file");
			if(!files)
				return;
			saved = true;
			files->findChild<QLineEdit *>("fileNameEdit")->setText(file);
			static_cast<QDialog *>(files)->accept();
		});
		dialog->SendMessage(WM_COMMAND, IDOK);
	});
	CMainFrame::GetMainFrame()->SendMessage(WM_COMMAND, ID_FILE_SAVEMIDI);
	Check(operated && saved, "The export window has been operated");
	Check(QFileInfo{file}.size() > 100, "The file has been written");
	Check(plugin.pMixPlugin == midiPlugin, "The plugin is still there");
	Check(sndFile.GetNumInstruments() == instruments && sndFile.Order.GetCurrentSequenceIndex() == position, "The song stays as it was");
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}

OPENMPT_NAMESPACE_END
