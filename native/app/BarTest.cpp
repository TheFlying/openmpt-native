// Operates the main tool bar and the tree with the mouse and the keyboard.

#include "stdafx.h"

#include "mfcqt.h"

#include "Tests.h"

#include "Childfrm.h"
#include "Globals.h"
#include "Mainfrm.h"
#include "Moddoc.h"
#include "TrackerSettings.h"
#include "View_tre.h"
#include "resource.h"

#include <QApplication>
#include <QAbstractButton>
#include <QDir>
#include <QDragEnterEvent>
#include <QFile>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUrl>

#include <cstdio>
#include <functional>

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
		std::printf("FAIL %s\n", qPrintable(what));
		std::fflush(stdout);
	}
}

CMainFrame *Main() { return CMainFrame::GetMainFrame(); }
QWidget *Window() { return ToWidget(Main()->m_hWnd); }
QWidget *Client(const CWnd *wnd)
{
	auto area = dynamic_cast<MfcWidget *>(ToWidget(wnd->m_hWnd));
	return area ? area->viewport() : ToWidget(wnd->m_hWnd);
}
QString Text(const CString &text) { return QString::fromWCharArray(text.GetString()); }
CWnd *Bar(int id)
{
	ControlHost *host = ControlHost::Find(Window(), id);
	return host ? host->m_wnd : nullptr;
}
QString LowerClass()
{
	auto frame = static_cast<CChildFrame *>(Main()->MDIGetActive());
	CWnd *wnd = static_cast<CSplitterWnd *>(frame->GetModControlView()->GetParent())->GetPane(1, 0);
	return wnd ? QString::fromLatin1(wnd->GetRuntimeClass()->m_lpszClassName) : QString{};
}

// Looks for an item by the texts of its parents
HTREEITEM Find(const CTreeCtrl &tree, const QStringList &path)
{
	HTREEITEM item = nullptr;
	for(const QString &part : path)
	{
		item = item ? tree.GetChildItem(item) : tree.GetRootItem();
		while(item && !Text(tree.GetItemText(item)).contains(part))
			item = tree.GetNextSiblingItem(item);
		if(!item)
			return nullptr;
	}
	return item;
}
QPoint PosOf(CTreeCtrl &tree, HTREEITEM item)
{
	tree.EnsureVisible(item);
	QTest::qWait(5);
	RECT rect{};
	Check(tree.GetItemRect(item, &rect, TRUE), "Item " + Text(tree.GetItemText(item)) + " is visible");
	return {std::max<int>(rect.left, 0) + 8, (rect.top + rect.bottom) / 2};
}
void MoveTo(QWidget *widget, const QPoint &pos, Qt::MouseButtons buttons = {})
{
	// Receives the event as if the mouse really was there. QTest does not tell which button is held.
	const QPoint global = widget->mapToGlobal(pos);
	if(!buttons)
	{
		// This also creates an event without a button, which would end dragging
		QCursor::setPos(global);
		QCoreApplication::processEvents();
	}
	QMouseEvent move{QEvent::MouseMove, pos, global, Qt::NoButton, buttons, Qt::NoModifier};
	QApplication::sendEvent(widget, &move);
}
void Click(CTreeCtrl &tree, HTREEITEM item, bool twice = false)
{
	const QPoint pos = PosOf(tree, item);
	MoveTo(Client(&tree), pos);
	QTest::mouseClick(Client(&tree), Qt::LeftButton, {}, pos);
	if(twice)
		QTest::mouseDClick(Client(&tree), Qt::LeftButton, {}, pos);
	QTest::qWait(50);
}
void Drag(CTreeCtrl &tree, HTREEITEM item, QWidget *target, QPoint targetPos)
{
	QWidget *source = Client(&tree);
	const QPoint from = PosOf(tree, item);
	MoveTo(source, from);
	QTest::mousePress(source, Qt::LeftButton, {}, from);
	const QPoint to = source->mapFromGlobal(target->mapToGlobal(targetPos));
	for(int step = 1; step <= 4; step++)
	{
		MoveTo(source, from + (to - from) * step / 4, Qt::LeftButton);
		QTest::qWait(10);
	}
	QTest::mouseRelease(source, Qt::LeftButton, {}, to);
	QTest::qWait(50);
}
}  // namespace

int BarTest(CModDoc &modDoc)
{
	bool answerExpected = false;
	int answer = IDOK;
	QString question;
	g_answerMessages = [&](const QString &text) {
		Check(answerExpected, "Message: " + text);
		question = text;
		return answer;
	};
	CSoundFile &sndFile = modDoc.GetSoundFile();
	const auto picture = [](const QString &name) {
		if(!g_pictureFolder.isEmpty())
		{
			QDir().mkpath(g_pictureFolder);
			Window()->grab().save(g_pictureFolder + "/" + name + ".png");
		}
	};

	////////////////////////////////////////////////////////////////////////////
	// Tool bar

	auto toolBar = static_cast<CToolBar *>(Bar(ID_VIEW_TOOLBAR));
	Check(toolBar != nullptr, "The tool bar exists");
	if(!toolBar)
		return 1;
	QTest::qWait(100);
	const CToolBarCtrl &tools = toolBar->GetToolBarCtrl();
	Check(tools.IsButtonEnabled(ID_FILE_SAVE), "Save is available");
	Check(!tools.IsButtonEnabled(ID_EDIT_CUT), "Cut is not available on the General tab");
	ClickTab("Patterns");
	QTest::qWait(100);
	Check(tools.IsButtonEnabled(ID_EDIT_CUT), "Cut is available on the Patterns tab");
	ClickTab("General");

	const auto press = [&](int id, bool arrow = false) {
		RECT rect{};
		Check(tools.GetRect(id, &rect), QString{"Button %1 exists"}.arg(id));
		QTest::mouseClick(ToWidget(toolBar->m_hWnd), Qt::LeftButton, {}, {arrow ? rect.right - 6 : rect.left + 8, rect.top + 8});
		QTest::qWait(50);
	};
	int entries = 0;
	// The menu is open while its command is running, so a timer has to look for it
	const auto whenMenuOpens = [](std::function<void(QMenu &)> function) {
		auto timer = new QTimer{qApp};
		QObject::connect(timer, &QTimer::timeout, timer, [timer, function, tries = 0]() mutable {
			auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if(!menu && ++tries < 100)
				return;
			timer->stop();
			timer->deleteLater();
			if(menu)
				function(*menu);
		});
		timer->start(50);
	};
	whenMenuOpens([&](QMenu &menu) {
		entries = static_cast<int>(menu.actions().size());
		picture("NewMenu");
		menu.close();
	});
	press(ID_FILE_NEW, true);
	Check(entries >= 5, QString{"The arrow next to New opens a menu with %1 entries"}.arg(entries));

	QWidget *octave = ToWidget(Bar(ID_VIEW_TOOLBAR)->GetDlgItem(IDC_EDIT_BASEOCTAVE)->GetSafeHwnd());
	ControlHost *arrows = ControlHost::Find(ToWidget(toolBar->m_hWnd), IDC_SPIN_BASEOCTAVE);
	const int before = Main()->GetBaseOctave();
	const auto buttons = arrows ? arrows->m_widget->findChildren<QAbstractButton *>() : QList<QAbstractButton *>{};
	Check(octave && buttons.size() == 2, "The field for the octave exists");
	if(octave && buttons.size() == 2)
	{
		QTest::mouseClick(buttons[0], Qt::LeftButton);
		QTest::qWait(30);
		Check(Main()->GetBaseOctave() == before + 1, "The arrow raises the octave");
		Check(static_cast<QLineEdit *>(octave)->text().contains(QString::number(before + 1)), "The field shows the octave: " + static_cast<QLineEdit *>(octave)->text());
		QTest::mouseClick(buttons[1], Qt::LeftButton);
		QTest::qWait(30);
		Check(Main()->GetBaseOctave() == before, "The arrow lowers the octave");
	}

	auto treeBar = static_cast<CModTreeBar *>(Bar(IDD_TREEVIEW));
	Check(treeBar && treeBar->IsVisible(), "The tree is visible");
	if(!treeBar)
		return 1;
	QWidget *documents = ToWidget(Main()->m_hWndMDIClient);
	const QRect space = documents->geometry();
	for(const int id : {ID_VIEW_TOOLBAR, IDD_TREEVIEW})
	{
		Main()->SendMessage(WM_COMMAND, static_cast<WPARAM>(id));
		Check(!static_cast<CControlBar *>(Bar(id))->IsVisible(), QString{"Bar %1 can be hidden"}.arg(id));
		Check(id == IDD_TREEVIEW ? documents->width() > space.width() : documents->height() > space.height(), QString{"The documents use the space of bar %1"}.arg(id));
		Main()->SendMessage(WM_COMMAND, static_cast<WPARAM>(id));
		Check(documents->geometry() == space, QString{"Bar %1 can be shown again"}.arg(id));
	}

	////////////////////////////////////////////////////////////////////////////
	// Borders of the tree

	{
		QWidget *bar = ToWidget(treeBar->m_hWnd);
		const int old = bar->width();
		const auto dragBorder = [&](QPoint from, QPoint to, const QString &name) {
			MoveTo(bar, from);
			QTest::mousePress(bar, Qt::LeftButton, {}, from);
			MoveTo(bar, (from + to) / 2, Qt::LeftButton);
			QTest::qWait(20);
			picture(name);
			MoveTo(bar, to, Qt::LeftButton);
			QTest::mouseRelease(bar, Qt::LeftButton, {}, to);
			QTest::qWait(50);
		};
		dragBorder({old - 2, 100}, {old + 78, 100}, "Border");
		Check(std::abs(bar->width() - old - 80) <= 3, QString{"The border of the tree can be moved from %1 to %2, now %3"}.arg(old).arg(old + 80).arg(bar->width()));
		Check(bar->width() + documents->width() == Window()->width(), "The documents fill the rest of the window");
		dragBorder({bar->width() - 2, 100}, {old - 2, 100}, "BorderBack");
		Check(std::abs(bar->width() - old) <= 3, QString{"The border can be moved back to %1, now %2"}.arg(old).arg(bar->width()));
		const int upper = ToWidget(treeBar->m_pModTree->m_hWnd)->height();
		dragBorder({40, upper + 1}, {40, upper + 61}, "Divider");
		const int now = ToWidget(treeBar->m_pModTree->m_hWnd)->height();
		Check(std::abs(now - upper - 60) <= 4, QString{"The divider between the trees can be moved from %1 to %2, now %3"}.arg(upper).arg(upper + 60).arg(now));
		dragBorder({40, now + 1}, {40, upper + 1}, "DividerBack");
		MoveTo(documents, {200, 200});
		Check(GetCapture() == nullptr, "The mouse is released");
	}

	////////////////////////////////////////////////////////////////////////////
	// Songs

	CModTree &tree = *treeBar->m_pModTree, &library = *treeBar->m_pModTreeData;
	const QString name = Text(modDoc.GetTitle());
	const HTREEITEM song = Find(tree, {name}), samples = Find(tree, {name, "Samples"});
	Check(song && tree.IsItemExpanded(song), "The song is open in the tree");
	Check(samples && Find(tree, {name, "Patterns"}) && Find(tree, {name, "Comments"}), "The song has the usual parts");
	if(!samples)
		return 1;

	// The box in front of the item
	{
		RECT rect{};
		tree.GetItemRect(samples, &rect, TRUE);
		QTest::mouseClick(Client(&tree), Qt::LeftButton, {}, {rect.left - 19 - 10, rect.top + 8});
		Check(tree.IsItemExpanded(samples), "The box opens an item");
		tree.GetItemRect(samples, &rect, TRUE);  // Scrolls to show the new items
		QTest::mouseClick(Client(&tree), Qt::LeftButton, {}, {rect.left - 19 - 10, rect.top + 8});
		Check(!tree.IsItemExpanded(samples), "The box closes an item");
	}
	Click(tree, samples, true);
	Check(tree.IsItemExpanded(samples), "A double click opens an item");
	int count = 0;
	for(HTREEITEM item = tree.GetChildItem(samples); item; item = tree.GetNextSiblingItem(item))
	{
		count++;
		const QString expected = QString::fromStdWString(mpt::ToWide(sndFile.GetCharsetInternal(), sndFile.m_szNames[count]));
		Check(Text(tree.GetItemText(item)).contains(expected), QString{"Sample %1 has its name: %2"}.arg(count).arg(Text(tree.GetItemText(item))));
	}
	Check(count > 0 && count <= sndFile.GetNumSamples(), QString{"The tree shows %1 samples"}.arg(count));
	const HTREEITEM first = tree.GetChildItem(samples);
	Click(tree, first, true);
	Check(LowerClass() == "CViewSample", "A double click on a sample opens the sample editor, not " + LowerClass());
	picture("Tree");

	// Keyboard. The keys for notes play the sample, so only the ones for moving are used.
	Click(tree, samples);
	Check(tree.GetSelectedItem() == samples, "A click selects an item");
	QWidget *control = ToWidget(tree.m_hWnd);
	Check(QApplication::focusWidget() == control, "The tree has the focus");
	Key(control, Qt::Key_Down, 0x150);
	Check(tree.GetSelectedItem() == first, "Down selects the next item");
	Key(control, Qt::Key_Left, 0x14B);
	Check(tree.GetSelectedItem() == samples, "Left selects the parent");
	Key(control, Qt::Key_Left, 0x14B);
	Check(!tree.IsItemExpanded(samples), "Left closes an item");
	Key(control, Qt::Key_Right, 0x14D);
	Check(tree.IsItemExpanded(samples), "Right opens an item");

	// New name, with a slow second click like on Windows
	const std::string oldName{sndFile.m_szNames[1]};
	const auto rename = [&](const QString &text, bool accept) {
		Click(tree, samples);
		Click(tree, first);
		QTest::qWait(QApplication::doubleClickInterval() + 100);
		Click(tree, first);
		QTest::qWait(QApplication::doubleClickInterval() + 100);
		auto editor = Client(&tree)->findChild<QLineEdit *>();
		Check(editor && editor->isVisible() && QApplication::focusWidget() == editor, "The name can be edited");
		if(!editor)
			return;
		Check(editor->text().toStdString() == std::string{sndFile.m_szNames[1]}, "The field contains the old name: " + editor->text());
		editor->selectAll();
		QTest::keyClicks(editor, text);
		picture("Rename");
		Key(editor, accept ? Qt::Key_Return : Qt::Key_Escape, accept ? 0x1C : 0x01);
		QTest::qWait(50);
	};
	rename("Not this", false);
	Check(std::string{sndFile.m_szNames[1]} == oldName, "Escape keeps the old name");
	rename("Renamed", true);
	Check(std::string{sndFile.m_szNames[1]} == "Renamed", QString{"Enter changes the name: %1"}.arg(QString::fromStdString(sndFile.m_szNames[1])));
	Check(Text(tree.GetItemText(first)).contains("Renamed"), "The tree shows the new name");
	Check(QApplication::focusWidget() == control, "The tree gets the focus back");

	// Changes the order of the song
	const HTREEITEM orders = Find(tree, {name, "Sequence"});
	Click(tree, orders, true);
	const auto &order = sndFile.Order();
	const HTREEITEM order0 = tree.GetChildItem(orders), order1 = tree.GetNextSiblingItem(order0);
	if(order1 && order.GetLength() >= 2 && order[0] != order[1])
	{
		const PATTERNINDEX a = order[0], b = order[1];
		Drag(tree, order1, Client(&tree), PosOf(tree, order0));
		Check(order[0] == b && order[1] == a, QString{"Dragging changes the sequence: %1 %2"}.arg(order[0]).arg(order[1]));
	}
	Check(GetCapture() == nullptr, "The mouse is released after dragging");

	// Menu
	entries = 0;
	whenMenuOpens([&](QMenu &menu) {
		for(const QAction *action : menu.actions())
			entries += action->text().contains("Sample");
		picture("SampleMenu");
		menu.close();
	});
	{
		const QPoint pos = PosOf(tree, first);
		MoveTo(Client(&tree), pos);
		QTest::mouseClick(Client(&tree), Qt::RightButton, {}, pos);
		QTest::qWait(50);
	}
	Check(entries >= 3, QString{"The right button opens the menu for samples, %1 entries"}.arg(entries));
	Check(tree.GetSelectedItem() == first, "The right button selects the item");

	////////////////////////////////////////////////////////////////////////////
	// Instrument library

	QTemporaryDir folder;
	const QString path = folder.path();
	QDir{path}.mkdir("folder");
	const auto writeSample = [](const QString &fileName, int length) {
		QByteArray wave;
		const auto add32 = [&](quint32 value) { for(int i = 0; i < 4; i++) wave.append(static_cast<char>(value >> (8 * i))); };
		wave += "RIFF"; add32(static_cast<quint32>(36 + length)); wave += "WAVEfmt "; add32(16); add32(1 | (1 << 16)); add32(22050); add32(22050); add32(1 | (8 << 16)); wave += "data"; add32(static_cast<quint32>(length));
		for(int i = 0; i < length; i++)
			wave.append(static_cast<char>((i & 32) ? 0x60 : 0xA0));
		QFile file{fileName};
		file.open(QIODevice::WriteOnly);
		file.write(wave);
	};
	for(const char *file : {"sample10.wav", "sample2.wav", "other.wav", "folder/inside.wav", ".hidden.wav"})
		writeSample(path + "/" + file, 1000);
	QFile::copy(QString::fromStdWString(modDoc.GetPathNameMpt().ToWide()), path + "/song.mod");
	tree.SetFullInstrumentLibraryPath(mpt::PathString::FromWide(path.toStdWString()));
	QTest::qWait(200);
	const auto names = [](CTreeCtrl &control, HTREEITEM item) {
		QStringList result;
		for(; item; item = control.GetNextSiblingItem(item))
			result += Text(control.GetItemText(item));
		return result;
	};
	const HTREEITEM root = Find(tree, {"Instrument Library"});
	Check(names(library, library.GetRootItem()) == QStringList{path + "/", "other.wav", "sample2.wav", "sample10.wav"}, "The library shows the samples in natural order: " + names(library, library.GetRootItem()).join(", "));
	const QStringList upperNames = names(tree, tree.GetChildItem(root));
	Check(upperNames.value(0) == ".." && upperNames.value(1) == "folder" && upperNames.value(2) == "song.mod", "The upper tree shows folders and songs: " + upperNames.join(", "));
	Check(upperNames.contains("/") && upperNames.contains(QDir::homePath() + "/"), "The upper tree shows the mounted folders");
	picture("Library");

	writeSample(path + "/new.wav", 1000);
	QTest::qWait(static_cast<int>(TrackerSettings::Instance().FSUpdateInterval) + 1000);
	Check(names(library, library.GetRootItem()).contains("new.wav"), "A new file appears by itself");

	Click(tree, Find(tree, {"Instrument Library", "folder"}), true);
	QTest::qWait(100);
	Check(names(library, library.GetRootItem()).contains("inside.wav"), "A double click opens a folder");
	tree.Expand(Find(tree, {"Instrument Library"}), TVE_EXPAND);
	Click(tree, Find(tree, {"Instrument Library", ".."}), true);
	QTest::qWait(100);
	Check(names(library, library.GetRootItem()).contains("new.wav"), "A double click on .. leaves the folder");
	Click(tree, Find(tree, {"Instrument Library", "song.mod"}), true);
	QTest::qWait(100);
	Check(library.GetCount() > 1 && Text(library.GetItemText(library.GetRootItem())) == "song.mod", "A double click on a song shows its samples: " + names(library, library.GetRootItem()).join(", "));
	tree.SetFullInstrumentLibraryPath(mpt::PathString::FromWide(path.toStdWString()));
	QTest::qWait(200);

	// Drag a file from the library to the sample editor
	ClickTab("Samples");
	{
		auto frame = static_cast<CChildFrame *>(Main()->MDIGetActive());
		CWnd *view = static_cast<CSplitterWnd *>(frame->GetModControlView()->GetParent())->GetPane(1, 0);
		answerExpected = true;
		answer = IDYES;
		Drag(library, Find(library, {"other.wav"}), Client(view), {100, 60});
		answerExpected = false;
		Check(sndFile.GetSample(1).nLength == 1000, QString{"A file can be dragged to the sample editor, length %1"}.arg(sndFile.GetSample(1).nLength));
	}

	// Search field
	Click(library, Find(library, {"other.wav"}));
	library.SendMessage(WM_COMMAND, ID_OPEN_LIBRARY_FILTER);
	QTest::qWait(50);
	if(auto filter = qobject_cast<QLineEdit *>(QApplication::focusWidget()))
	{
		QTest::keyClicks(filter, "sample");
		QTest::qWait(600);
		Check(names(library, library.GetRootItem()) == QStringList{path + "/", "sample2.wav", "sample10.wav"}, "The search field reduces the list: " + names(library, library.GetRootItem()).join(", "));
		picture("Filter");
		Key(filter, Qt::Key_Escape, 0x01);
		QTest::qWait(100);
		Check(names(library, library.GetRootItem()).size() == 5, "Escape closes the search field");
	} else
		Check(false, "The search field opens");

	// Files from other programs
	{
		const HTREEITEM midi = Find(tree, {"MIDI Library"});
		tree.Expand(midi, TVE_EXPAND);
		HTREEITEM instrument = tree.GetChildItem(tree.GetChildItem(midi));
		const QPoint pos = PosOf(tree, instrument);
		QMimeData files;
		files.setUrls({QUrl::fromLocalFile(path + "/sample2.wav")});
		QDragEnterEvent enter{pos, Qt::CopyAction, &files, Qt::LeftButton, Qt::NoModifier};
		QApplication::sendEvent(Client(&tree), &enter);
		QDropEvent drop{pos, Qt::CopyAction, &files, Qt::LeftButton, Qt::NoModifier};
		QApplication::sendEvent(Client(&tree), &drop);
		QTest::qWait(50);
		Check(Text(tree.GetItemText(instrument)).contains("sample2.wav"), "A file can be dropped on a MIDI instrument: " + Text(tree.GetItemText(instrument)));
		CTrackApp::GetMidiLibrary()[0].reset();
		tree.Expand(midi, TVE_COLLAPSE);
	}

	// Deleting a file asks first
	answerExpected = true;
	answer = IDNO;
	library.DeleteTreeItem(Find(library, {"new.wav"}), true);
	Check(question.contains("new.wav") && question.contains("permanently"), "Deleting a file asks first: " + question);
	Check(QFile::exists(path + "/new.wav"), "No keeps the file");
	answer = IDYES;
	library.DeleteTreeItem(Find(library, {"new.wav"}), true);
	answerExpected = false;
	QTest::qWait(100);
	Check(!QFile::exists(path + "/new.wav") && !Find(library, {"new.wav"}), "Yes deletes the file");

	tree.SetFullInstrumentLibraryPath(mpt::PathString::FromWide(QDir::homePath().toStdWString()));
	QTest::qWait(100);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}

OPENMPT_NAMESPACE_END
