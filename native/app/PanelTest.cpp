// Operates the upper half of the document window with the mouse and the keyboard.

#include "stdafx.h"

#include "mfcqt.h"

#include "Tests.h"

#include "Childfrm.h"
#include "Ctrl_pat.h"
#include "Globals.h"
#include "Mainfrm.h"
#include "Moddoc.h"
#include "TrackerSettings.h"
#include "View_pat.h"
#include "resource.h"

#include <QApplication>
#include <QAbstractButton>
#include <QComboBox>
#include <QDir>
#include <QLineEdit>
#include <QMouseEvent>
#include <QTabBar>
#include <QTest>
#include <QTreeWidget>

#include <cstdio>

QString g_pictureFolder;

OPENMPT_NAMESPACE_BEGIN

namespace
{
int g_failures = 0, g_checks = 0;

void Check(bool ok, const QString &what)
{
	g_checks++;
	if(!ok)
	{
		g_failures++;
		{ std::printf("FAIL %s\n", qPrintable(what)); std::fflush(stdout); }
	}
}

CChildFrame *Frame() { return static_cast<CChildFrame *>(CMainFrame::GetMainFrame()->MDIGetActive()); }
QWidget *Child(CWnd *parent, int id)
{
	ControlHost *host = ControlHost::Find(ToWidget(parent->m_hWnd), id);
	return host ? host->m_widget : nullptr;
}

}  // namespace

// Clicks on the tab with the given name and returns whether it exists
bool ClickTab(const QString &name)
{
	QWidget *tabs = Child(Frame()->GetModControlView(), IDC_TABCTRL1);
	auto bar = tabs ? tabs->findChild<QTabBar *>() : nullptr;
	for(int i = 0; bar && i < bar->count(); i++)
	{
		if(bar->tabText(i) == name)
		{
			QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, bar->tabRect(i).center());
			QTest::qWait(100);
			return true;
		}
	}
	return false;
}

namespace
{
void Picture(const QString &name)
{
	if(!g_pictureFolder.isEmpty())
		ToWidget(CMainFrame::GetMainFrame()->m_hWnd)->grab().save(g_pictureFolder + "/" + name + ".png");
}

CWnd *Lower() { return static_cast<CSplitterWnd *>(Frame()->GetModControlView()->GetParent())->GetPane(1, 0); }
QString ClassOf(CWnd *wnd) { return wnd ? QString::fromLatin1(wnd->GetRuntimeClass()->m_lpszClassName) : QString{}; }
}  // namespace

int PanelTest(CModDoc &modDoc)
{
	g_answerMessages = [](const QString &text) { Check(false, "Message: " + text); return IDOK; };
	if(!g_pictureFolder.isEmpty())
		QDir().mkpath(g_pictureFolder);
	const bool instruments = modDoc.GetNumInstruments() > 0;

	const std::pair<const char *, const char *> pages[] = {{"General", "CViewGlobals"}, {"Patterns", "CViewPattern"}, {"Samples", "CViewSample"}, {"Instruments", "CViewInstrument"}, {"Comments", "CViewComments"}};
	Check(ClassOf(Lower()) == "CViewGlobals", "The General tab is shown first, not " + ClassOf(Lower()));
	for(int round = 0; round < 2; round++)
	{
		for(const auto &[tab, view] : pages)
		{
			const bool found = ClickTab(tab);
			if(!strcmp(tab, "Instruments") && !found && !instruments)
				continue;
			Check(found, QString{"Tab %1 exists"}.arg(tab));
			Check(ClassOf(Lower()) == view, QString{"Tab %1 shows %2 instead of %3"}.arg(tab, ClassOf(Lower()), view));
			if(!round)
				Picture(tab);
		}
	}

	CSoundFile &sndFile = modDoc.GetSoundFile();
	const auto upper = [] { return Frame()->GetModControlView()->GetCurrentControlDlg(); };
	const auto edit = [&](int id) { return qobject_cast<QLineEdit *>(Child(upper(), id)); };
	const auto type = [&](int id, const QString &text) {
		QLineEdit *e = edit(id);
		Check(e && e->isEnabled(), QString{"Field %1 can be used"}.arg(id));
		if(!e)
			return;
		QTest::mouseClick(e, Qt::LeftButton);
		e->selectAll();
		for(const QChar c : text)
		{
			QTest::keyClicks(e, QString{c});
			QTest::qWait(1);  // The program handles its own messages between two keys
		}
		QTest::qWait(20);
	};
	const auto spin = [&](int id, bool up) {
		QWidget *w = Child(upper(), id);
		const auto buttons = w ? w->findChildren<QAbstractButton *>() : QList<QAbstractButton *>{};
		Check(buttons.size() == 2, QString{"Arrows %1 exist"}.arg(id));
		if(buttons.size() == 2)
			QTest::mouseClick(buttons[up ? 0 : 1], Qt::LeftButton);
		QTest::qWait(20);
	};
	const auto button = [&](int bar, int id) {
		auto tools = static_cast<CToolBarCtrl *>(upper()->GetDlgItem(bar));
		RECT rect{};
		Check(tools && tools->GetRect(id, &rect), QString{"Tool button %1 exists"}.arg(id));
		if(tools)
			QTest::mouseClick(ToWidget(tools->m_hWnd), Qt::LeftButton, {}, {rect.left + 8, rect.top + 8});
		QTest::qWait(50);
		return tools;
	};

	// General
	ClickTab("General");
	type(IDC_EDIT_SONGTITLE, "Typed title");
	Check(sndFile.GetTitle() == "Typed title", "The title is " + QString::fromStdString(sndFile.GetTitle()));
	const auto globalVolume = sndFile.m_nSamplePreAmp;
	if(edit(IDC_EDIT_SAMPLEPA)->isEnabled())
	{
		spin(IDC_SPIN_SAMPLEPA, true);
		Check(sndFile.m_nSamplePreAmp == globalVolume + 1, QString{"The arrow changes the sample volume from %1 to %2"}.arg(globalVolume).arg(sndFile.m_nSamplePreAmp));
	}

	// Order list
	ClickTab("Patterns");
	auto view = static_cast<CViewPattern *>(Lower());
	auto &orders = static_cast<CCtrlPatterns *>(upper())->GetOrderList();
	auto orderWidget = static_cast<MfcWidget *>(ToWidget(orders.m_hWnd));
	const auto clickOrder = [&](ORDERINDEX order) {
		const CRect rect = orders.GetRectFromOrder(order);
		QTest::mouseClick(orderWidget->viewport(), Qt::LeftButton, {}, {rect.CenterPoint().x, rect.CenterPoint().y});
		QTest::qWait(50);
	};
	for(const ORDERINDEX order : {ORDERINDEX(1), ORDERINDEX(0)})
	{
		clickOrder(order);
		Check(view->GetCurrentOrder() == order && view->GetCurrentPattern() == sndFile.Order()[order], QString{"A click on position %1 shows position %2, pattern %3"}.arg(order).arg(view->GetCurrentOrder()).arg(view->GetCurrentPattern()));
	}
	Check(::GetFocus() == orders.m_hWnd, "The order list has the keyboard focus after a click");
	const std::vector<PATTERNINDEX> before(sndFile.Order().begin(), sndFile.Order().end());
	Key(orderWidget, Qt::Key_Insert, 82);
	Check(sndFile.Order()[1] == before[0] && sndFile.Order()[2] == before[1], "Insert adds a position");
	Key(orderWidget, Qt::Key_Delete, 83);
	Check(std::equal(before.begin(), before.begin() + std::min<size_t>(before.size(), sndFile.Order().size()), sndFile.Order().begin()), "Delete removes the position again");
	clickOrder(0);
	Key(orderWidget, Qt::Key_Right, 77);
	Check(view->GetCurrentOrder() == 1, QString{"The right arrow key goes to position %1"}.arg(view->GetCurrentOrder()));

	// Tool bar
	const auto patterns = sndFile.Patterns.GetNumPatterns();
	const auto countPatterns = [&] { int n = 0; for(PATTERNINDEX p = 0; p < sndFile.Patterns.Size(); p++) n += sndFile.Patterns.IsValidPat(p); return n; };
	const int validPatterns = countPatterns();
	button(IDC_TOOLBAR1, IDC_PATTERN_NEW);
	Check(countPatterns() == validPatterns + 1, QString{"The button for a new pattern changes the number of patterns from %1 to %2 (list: %3)"}.arg(validPatterns).arg(countPatterns()).arg(patterns));
	Check(sndFile.Patterns.IsValidPat(view->GetCurrentPattern()) && view->GetCurrentPattern() == sndFile.Order()[view->GetCurrentOrder()], "The new pattern is shown");
	const bool record = TrackerSettings::Instance().gbPatternRecord;
	CToolBarCtrl *tools = button(IDC_TOOLBAR1, IDC_PATTERN_RECORD);
	Check(TrackerSettings::Instance().gbPatternRecord != record && (tools->IsButtonChecked(IDC_PATTERN_RECORD) != FALSE) != record, "The record button switches recording");
	button(IDC_TOOLBAR1, IDC_PATTERN_RECORD);
	Check(TrackerSettings::Instance().gbPatternRecord == record, "The record button switches recording back");

	// Instrument list and edit step
	auto combo = qobject_cast<QComboBox *>(Child(upper(), IDC_COMBO_INSTRUMENT));
	Check(combo && combo->count() > 1, "The instrument list is filled");
	const int entry = combo && combo->count() > 2 ? 2 : 1;
	if(combo && combo->count() > entry)
	{
		combo->setFocus();
		combo->setCurrentIndex(entry);
		emit combo->activated(entry);
		QTest::qWait(20);
		Check(view->GetCurrentInstrument() == static_cast<UINT>(entry), QString{"Entry %1 of the list selects instrument %2"}.arg(entry).arg(view->GetCurrentInstrument()));
	}
	type(IDC_EDIT_SPACING, "3");
	FlagSet<PatternSetup> setup = TrackerSettings::Instance().patternSetup;
	setup.reset(PatternSetup::PlayNewNotesWhileRecording);  // There is no sound device during the test
	TrackerSettings::Instance().patternSetup = setup;
	const POINT firstRow = view->GetPointFromPosition(PatternCursor{0, 0});
	QTest::mouseClick(static_cast<MfcWidget *>(ToWidget(view->m_hWnd))->viewport(), Qt::LeftButton, {}, {firstRow.x + 4, firstRow.y + 5});
	QTest::qWait(20);
	Check(::GetFocus() == view->m_hWnd && view->GetCurrentRow() == 0, "A click gives the pattern editor the keyboard focus");
	const PATTERNINDEX pattern = view->GetCurrentPattern();
	const CHANNELINDEX channel = view->GetCurrentChannel();
	Key(ToWidget(view->m_hWnd), Qt::Key_Q, 16, {}, "q");
	const ModCommand &entered = *sndFile.Patterns[pattern].GetpModCommand(0, channel);
	Check(entered.IsNote() && entered.instr == entry, QString{"The entered note is %1 with instrument %2"}.arg(entered.note).arg(entered.instr));
	Check(view->GetCurrentRow() == 3, QString{"The cursor moves %1 rows instead of 3"}.arg(view->GetCurrentRow()));

	// The divider
	const QWidget *lower = ToWidget(Lower()->m_hWnd);
	const int top = lower->y();
	const auto dragDivider = [&](int distance) {
		QWidget *divider = lower->parentWidget();
		const QPoint from{100, lower->y() - 3}, to = from + QPoint{0, distance};
		QTest::mousePress(divider, Qt::LeftButton, {}, from);
		QMouseEvent drag{QEvent::MouseMove, to, divider->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
		QApplication::sendEvent(divider, &drag);
		QTest::mouseRelease(divider, Qt::LeftButton, {}, to);
	};
	dragDivider(40);
	Check(lower->y() == top + 40, QString{"Dragging the divider moves it by %1 pixels"}.arg(lower->y() - top));
	ClickTab("General");
	ClickTab("Patterns");
	lower = ToWidget(Lower()->m_hWnd);
	Check(lower->y() == top + 40, QString{"The tab remembers the position of the divider (%1, %2)"}.arg(lower->y()).arg(top + 40));
	dragDivider(-40);

	// Samples
	ClickTab("Samples");
	const auto sample = static_cast<SAMPLEINDEX>(edit(IDC_EDIT_SAMPLE)->text().toInt());  // The one of the instrument that was selected last
	Check(sample == (instruments ? 1 : 2), QString{"Sample %1 is shown"}.arg(sample));
	type(IDC_SAMPLE_NAME, "Typed sample");
	Check(sndFile.m_szNames[sample] == "Typed sample", "The sample name is " + QString::fromStdString(std::string(sndFile.m_szNames[sample])));
	const auto volume = sndFile.GetSample(sample).nVolume;
	spin(IDC_SPIN7, volume < 128);
	Check(std::abs(sndFile.GetSample(sample).nVolume - volume) == 4, QString{"The arrow changes the volume from %1 to %2"}.arg(volume).arg(sndFile.GetSample(sample).nVolume));
	auto sampleView = static_cast<MfcWidget *>(ToWidget(Lower()->m_hWnd));
	const QRect area = sampleView->viewport()->rect();
	QTest::mousePress(sampleView->viewport(), Qt::LeftButton, {}, {area.width() / 4, area.height() / 2});
	QMouseEvent select{QEvent::MouseMove, QPoint{area.width() / 2, area.height() / 2}, sampleView->viewport()->mapToGlobal(QPoint{area.width() / 2, area.height() / 2}), Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
	QApplication::sendEvent(sampleView->viewport(), &select);
	QTest::mouseRelease(sampleView->viewport(), Qt::LeftButton, {}, {area.width() / 2, area.height() / 2});
	QTest::qWait(20);
	Picture("Sample selection");
	const auto length = sndFile.GetSample(sample).nLength;
	Key(sampleView, Qt::Key_Delete, 83);
	const auto shorter = sndFile.GetSample(sample).nLength;
	Check(shorter < length && shorter >= length / 2, QString{"Deleting a quarter of the sample changes the length from %1 to %2"}.arg(length).arg(shorter));
	Key(sampleView, Qt::Key_Z, 44, Qt::ControlModifier);
	Check(sndFile.GetSample(sample).nLength == length, "Undo restores the sample");

	// The strips at the top of the sample and envelope editors belong to the window and not to its client area
	const auto strip = [](UINT_PTR id) {
		CWnd *wnd = Lower();
		for(int x = 0; x < 800; x += 4)
		{
			TOOLINFO tool{};
			if(wnd->OnToolHitTest({x, -12}, &tool) < 0 || tool.uId != id)
				continue;
			QWidget *widget = ToWidget(wnd->m_hWnd);
			const QPoint pos = widget->mapFromGlobal(static_cast<MfcWidget *>(widget)->viewport()->mapToGlobal(QPoint{x + 6, -12}));
			QMouseEvent move{QEvent::MouseMove, pos, widget->mapToGlobal(pos), Qt::NoButton, Qt::NoButton, Qt::NoModifier};
			QApplication::sendEvent(widget, &move);
			QTest::mouseClick(widget, Qt::LeftButton, {}, pos);
			QTest::qWait(50);
			return true;
		}
		return false;
	};
	auto zoom = qobject_cast<QComboBox *>(Child(upper(), IDC_COMBO_ZOOM));
	const int oldZoom = zoom ? zoom->currentIndex() : 0;
	Check(strip(ID_SAMPLE_ZOOMUP), "The sample editor has a button for zooming in");
	// Very short samples are shown in full size already
	Check(zoom && (zoom->currentIndex() != oldZoom || sndFile.GetSample(sample).nLength < 64), "The button zooms in");
	Picture("Sample zoom");

	// Instruments
	if(instruments)
	{
		ClickTab("Instruments");
		const ModInstrument &instrument = *sndFile.Instruments[1];
		type(IDC_SAMPLE_NAME, "Typed instrument");
		Check(instrument.name == "Typed instrument", "The instrument name is " + QString::fromStdString(std::string(instrument.name)));
		auto envelopeView = static_cast<MfcWidget *>(ToWidget(Lower()->m_hWnd));
		const auto points = instrument.VolEnv.size();
		const QPoint free{envelopeView->viewport()->width() * 3 / 4, 60};
		QTest::mouseClick(envelopeView->viewport(), Qt::LeftButton, Qt::ShiftModifier, free);
		QTest::qWait(20);
		Check(instrument.VolEnv.size() == points + 1, QString{"Shift and a click change the number of envelope points from %1 to %2"}.arg(points).arg(instrument.VolEnv.size()));
		Picture("Envelope");
		const QImage volumeEnvelope = envelopeView->viewport()->grab().toImage();
		Check(strip(ID_ENVSEL_PANNING), "The envelope editor has a button for the panning envelope");
		Check(envelopeView->viewport()->grab().toImage() != volumeEnvelope, "The button shows another envelope");
		strip(ID_ENVSEL_VOLUME);

		// Sample map: enters the sample with the number 2 for the selected note
		auto map = static_cast<MfcWidget *>(Child(upper(), IDC_NOTEMAP));
		const auto keyboard = instrument.Keyboard;
		const int row = map->viewport()->height() / 2;
		QTest::mouseClick(map->viewport(), Qt::LeftButton, {}, {map->viewport()->width() - 10, row});
		// The program plays the note, but the tests have to be silent
		const auto answer = std::exchange(g_answerMessages, [](const QString &) { return IDCANCEL; });
		Key(map, Qt::Key_2, 3, {}, "2");
		g_answerMessages = answer;
		int changes = 0;
		for(size_t i = 0; i < std::size(keyboard); i++)
			changes += keyboard[i] != instrument.Keyboard[i];
		Check(changes == 1, QString{"Typing a number into the sample map changes %1 notes"}.arg(changes));
		Picture("Sample map");
	}

	// Comments
	ClickTab("Comments");
	auto list = qobject_cast<QTreeWidget *>(Child(Lower(), IDC_LIST_DETAILS));
	Check(list && list->topLevelItemCount() > 0, "The list of samples or instruments is filled");
	if(list && list->topLevelItemCount() > 0)
	{
		const int line = instruments ? 0 : sample - 1;
		const QString shown = list->topLevelItem(line)->text(0);
		Check(shown == (instruments ? "Typed instrument" : "Typed sample"), "The list shows " + shown);
		const QPoint name = list->visualItemRect(list->topLevelItem(line)).center();
		QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, {20, name.y()});
		QTest::qWait(QApplication::doubleClickInterval() + 100);
		QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, {20, name.y()});
		QTest::qWait(QApplication::doubleClickInterval() + 100);
		auto editor = list->findChild<QLineEdit *>();
		Check(editor != nullptr, "Clicking a selected name edits it");
		if(editor)
		{
			editor->selectAll();
			QTest::keyClicks(editor, "From list");
			QTest::keyClick(editor, Qt::Key_Return);
			QTest::qWait(50);
			const std::string result = instruments ? std::string(sndFile.Instruments[1]->name) : std::string(sndFile.m_szNames[sample]);
			Check(result == "From list", "Editing in the list sets the name " + QString::fromStdString(result));
			Check(list->topLevelItem(line)->text(0) == "From list", "The list shows the new name");
		}
		Picture("Comments edited");
	}

	std::printf("%d checks, %d failed\n%s\n", g_checks, g_failures, g_failures ? "FAILED" : "All checks passed");
	return g_failures ? 1 : 0;
}

OPENMPT_NAMESPACE_END
