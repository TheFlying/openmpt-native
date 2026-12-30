// Opens the settings window, visits all pages, and changes settings.

#include "stdafx.h"

#include "mfcqt.h"

#include "Tests.h"

#include "CommandSet.h"
#include "InputHandler.h"
#include "Mainfrm.h"
#include "Moddoc.h"
#include "Mptrack.h"
#include "Settings.h"
#include "TrackerSettings.h"
#include "resource.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFontDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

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

// Opens the window and operates it while it is running
void WithSettings(const std::function<void(CPropertySheet &)> &function)
{
	bool opened = false;
	QTimer::singleShot(200, qApp, [&] {
		QWidget *window = QApplication::activeModalWidget();
		ControlHost *host = window ? ControlHost::Of(window) : nullptr;
		auto sheet = host ? dynamic_cast<CPropertySheet *>(host->m_wnd) : nullptr;
		Check(sheet != nullptr, "The settings window opens");
		if(sheet)
		{
			opened = true;
			function(*sheet);
		}
		static int count = 0;
		count++;
		if(QWidget *still = QApplication::activeModalWidget())
		{
			Check(false, QString{"Settings window %1 is closed"}.arg(count));
			static_cast<QDialog *>(still)->reject();
		}
	});
	CMainFrame::GetMainFrame()->SendMessage(WM_COMMAND, ID_VIEW_OPTIONS);
	Check(opened, "The settings window has been operated");
}
void Press(CPropertySheet &sheet, const QString &text)
{
	for(auto button : ToWidget(sheet.m_hWnd)->findChildren<QAbstractButton *>(QString{}, Qt::FindDirectChildrenOnly))
	{
		if(button->text().remove('&') == text)
			return button->click();
	}
	Check(false, "Button " + text);
}
bool CanApply(CPropertySheet &sheet) { return ::IsWindowEnabled(sheet.GetDlgItem(ID_APPLY_NOW)->m_hWnd); }
QString Text(const CString &text) { return QString::fromWCharArray(text.GetString()); }

// The controls of the page that is shown
CPropertyPage &Page(CPropertySheet &sheet) { return *sheet.GetPage(sheet.GetActiveIndex()); }
template<typename T = QWidget>
T *Control(CPropertySheet &sheet, int id)
{
	CWnd *wnd = Page(sheet).GetDlgItem(id);
	auto widget = wnd ? dynamic_cast<T *>(ToWidget(wnd->m_hWnd)) : nullptr;
	Check(widget != nullptr, QString{"Control %1 on page %2"}.arg(id).arg(sheet.GetActiveIndex()));
	if(!widget)
		std::exit(1);
	return widget;
}
CListCtrl &List(CPropertySheet &sheet, int id) { return static_cast<CListCtrl &>(*Page(sheet).GetDlgItem(id)); }
QString Field(CPropertySheet &sheet, int id)
{
	CString text;
	Page(sheet).GetDlgItemText(id, text);
	return Text(text);
}
void Type(CPropertySheet &sheet, int id, const QString &text)
{
	auto edit = Control<QLineEdit>(sheet, id);
	edit->setFocus();
	edit->selectAll();
	QTest::keyClick(edit, Qt::Key_Delete);
	QTest::keyClicks(edit, text);
}
void Click(QWidget *widget) { QTest::mouseClick(widget, Qt::LeftButton); }
void Select(QComboBox *combo, int index)
{
	combo->setFocus();
	combo->setCurrentIndex(index);
	emit combo->activated(index);
	QTest::qWait(20);
}
int FindRow(const CListCtrl &list, const QString &text)
{
	for(int i = 0; i < list.GetItemCount(); i++)
	{
		if(Text(list.GetItemText(i, 0)) == text)
			return i;
	}
	return -1;
}
void ClickRow(CListCtrl &list, int row, int column = 0, bool twice = false)
{
	auto view = static_cast<QTreeWidget *>(ToWidget(list.m_hWnd));
	QTreeWidgetItem *item = nullptr;
	for(QTreeWidgetItemIterator it{view}; *it; ++it)
	{
		if((*it)->text(0) == Text(list.GetItemText(row, 0)) && (*it)->flags().testFlag(Qt::ItemIsSelectable))
			item = *it;
	}
	Check(item != nullptr, QString{"Row %1"}.arg(row));
	view->scrollToItem(item);
	QTest::qWait(20);
	const QPoint pos{view->columnViewportPosition(column) + 5, view->visualItemRect(item).center().y()};
	QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, pos);
	if(twice)
		QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, pos);
	QTest::qWait(20);
}
// Answers a dialog that is about to be opened
template<typename T>
void WhenOpened(std::function<void(T &)> function)
{
	QTimer::singleShot(150, qApp, [function] {
		auto dialog = dynamic_cast<T *>(QApplication::activeModalWidget());
		Check(dialog != nullptr, "The expected dialog opens");
		if(dialog)
			function(*dialog);
	});
}
QByteArray SavedSettings()
{
	theApp.GetSettings().Flush();
	QFile file{QFile::decodeName(QByteArray::fromStdString(std::string{theApp.GetConfigFileName().AsNative().c_str()}))};
	Check(file.open(QFile::ReadOnly), "The settings file can be read");
	return file.readAll();
}
}  // namespace

int SettingsTest(CModDoc &modDoc)
{
	int answer = 0;
	QString question;
	g_answerMessages = [&](const QString &text) {
		Check(answer != 0, "Message: " + text);
		question = text;
		return answer;
	};
	TrackerSettings &settings = TrackerSettings::Instance();
	const auto picture = [](CPropertySheet &sheet, const QString &name) {
		QTest::qWait(50);
		if(!g_pictureFolder.isEmpty())
		{
			QDir().mkpath(g_pictureFolder);
			ToWidget(sheet.m_hWnd)->grab().save(g_pictureFolder + "/settings-" + name + ".png");
		}
	};

	WithSettings([&](CPropertySheet &sheet) {
		Check(sheet.GetPageCount() == 10, QString{"%1 pages"}.arg(sheet.GetPageCount()));
		for(int i = 0; i < sheet.GetPageCount(); i++)
		{
			Check(sheet.GetActiveIndex() == i || sheet.SetActivePage(i), QString{"Page %1 opens"}.arg(i));
			picture(sheet, QString::number(i));
		}
		Press(sheet, "Cancel");
	});

	enum { General, SoundCard, Mixer, Player, Samples, Keyboard, Display, Midi, Paths, Advanced };

	////////////////////////////////////////////////////////////////////////////
	// The window itself

	const bool drag = settings.patternSetup.Get()[PatternSetup::DragNDropEdit];
	const auto toggleDrag = [](CPropertySheet &sheet) {
		auto list = Control<QListWidget>(sheet, IDC_LIST1);
		const auto items = list->findItems("Drag and Drop Editing", Qt::MatchExactly);
		Check(items.size() == 1, "The option for dragging exists");
		list->scrollToItem(items[0]);
		QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(items[0]).topLeft() + QPoint{8, 7});
		QTest::qWait(20);
	};
	WithSettings([&](CPropertySheet &sheet) {
		Check(sheet.GetActiveIndex() == Advanced, "The last page is opened again");
		sheet.SetActivePage(General);
		toggleDrag(sheet);
		Check(CanApply(sheet), "Apply is available after a change");
		QTest::keyClick(Control(sheet, IDC_LIST1), Qt::Key_Escape);
	});
	Check(settings.patternSetup.Get()[PatternSetup::DragNDropEdit] == drag, "Escape discards the change");
	WithSettings([&](CPropertySheet &sheet) {
		toggleDrag(sheet);
		Press(sheet, "Apply");
		Check(!CanApply(sheet) && ToWidget(sheet.m_hWnd)->isVisible(), "Apply keeps the window open");
		Check(settings.patternSetup.Get()[PatternSetup::DragNDropEdit] != drag, "Apply changes the setting");
		toggleDrag(sheet);
		Type(sheet, IDC_EDIT1, "Tester");
		QTest::keyClick(Control(sheet, IDC_EDIT1), Qt::Key_Return);
	});
	Check(settings.patternSetup.Get()[PatternSetup::DragNDropEdit] == drag, "Return applies the changes");
	Check(settings.defaultArtist.Get() == U_("Tester"), "Name of the artist");
	Check(SavedSettings().contains("Tester"), "The name of the artist is in the file");
	WithSettings([&](CPropertySheet &sheet) {
		QWidget *window = ToWidget(sheet.m_hWnd);
		QTest::keyClick(window, Qt::Key_Tab, Qt::ControlModifier);
		Check(sheet.GetActiveIndex() == SoundCard, "Ctrl+Tab opens the next page");
		QTest::keyClick(window, Qt::Key_Backtab, Qt::ControlModifier | Qt::ShiftModifier);
		Check(sheet.GetActiveIndex() == General, "Shift+Ctrl+Tab opens the previous page");
		sheet.SetActivePage(General);
		Check(Field(sheet, IDC_EDIT1) == "Tester", "The name is shown");
		Type(sheet, IDC_EDIT1, "");
		Press(sheet, "OK");
	});

	////////////////////////////////////////////////////////////////////////////
	// Sound card

	QString latency;
	WithSettings([&](CPropertySheet &sheet) {
		sheet.SetActivePage(SoundCard);
		latency = Field(sheet, IDC_COMBO2);
		Check(latency.contains("ms"), "The latency is shown: " + latency);
		Control<QComboBox>(sheet, IDC_COMBO2)->setEditText("123 ms");
		Check(CanApply(sheet), "Apply is available after changing the latency");
		Press(sheet, "OK");
	});
	WithSettings([&](CPropertySheet &sheet) {
		Check(Field(sheet, IDC_COMBO2).startsWith("123"), "The latency has been changed: " + Field(sheet, IDC_COMBO2));
		Control<QComboBox>(sheet, IDC_COMBO2)->setEditText(latency);
		Press(sheet, "OK");
	});

	////////////////////////////////////////////////////////////////////////////
	// Keyboard

	const auto key = [](CommandID command) { return Text(CMainFrame::GetInputHandler()->m_activeCommandSet->GetKeyTextFromCommand(command, 0)); };
	const auto setKey = [&](CPropertySheet &sheet, int qtKey, quint32 scanCode, Qt::KeyboardModifiers modifiers) {
		Click(Control(sheet, IDC_BUTTON1));
		QWidget *field = Control(sheet, IDC_CUSTHOTKEY);
		Check(field->hasFocus(), "The field waits for keys");
		QKeyEvent press{QEvent::KeyPress, Qt::Key_Shift, Qt::NoModifier, 0x2A + 8, 0, 0}, release{QEvent::KeyRelease, Qt::Key_Shift, Qt::ShiftModifier, 0x2A + 8, 0, 0};
		if(modifiers & Qt::ShiftModifier)
			QApplication::sendEvent(field, &press);
		Key(field, qtKey, scanCode, modifiers);
		if(modifiers & Qt::ShiftModifier)
			QApplication::sendEvent(field, &release);
		QTest::qWait(50);
	};
	Check(key(kcFileExportCompat).isEmpty(), "The command has no key: " + key(kcFileExportCompat));
	WithSettings([&](CPropertySheet &sheet) {
		sheet.SetActivePage(Keyboard);
		CListCtrl &list = List(sheet, IDC_COMMAND_LIST);
		const int all = list.GetItemCount();
		Check(all > 50, QString{"%1 commands"}.arg(all));
		int row = FindRow(list, "File/Compatibility Export");
		Check(row >= 0, "The command is in the list");
		ClickRow(list, row);
		Check(Field(sheet, IDC_CUSTHOTKEY).isEmpty(), "No key is shown");
		setKey(sheet, Qt::Key_F7, 0x41, Qt::ControlModifier | Qt::ShiftModifier);
		Check(Text(list.GetItemText(FindRow(list, "File/Compatibility Export"), 1)) == "Shift+Ctrl+F7", "The new key is in the list: " + Text(list.GetItemText(row, 1)));
		picture(sheet, "key");
		Check(key(kcFileExportCompat).isEmpty(), "The key is not used before OK");

		// A key that is already used
		answer = IDCANCEL;
		setKey(sheet, Qt::Key_S, 0x1F, Qt::ControlModifier);
		Check(question.contains("File/Save"), "A conflict is reported: " + question);
		answer = 0;

		Type(sheet, IDC_FIND, "transpose");
		QTest::qWait(50);
		Check(list.GetItemCount() > 0 && list.GetItemCount() < all, "Searching shows some commands");
		Type(sheet, IDC_FIND, "");
		auto category = Control<QComboBox>(sheet, IDC_KEYCATEGORY);
		Select(category, category->findText("Sample Context", Qt::MatchContains) >= 0 ? category->findText("Sample Context", Qt::MatchContains) : 2);
		Check(FindRow(list, "File/Save") < 0, "Another category has other commands");
		Press(sheet, "OK");
	});
	Check(key(kcFileExportCompat) == "Shift+Ctrl+F7", "The key is used after OK: " + key(kcFileExportCompat));
	WithSettings([&](CPropertySheet &sheet) {
		Check(sheet.GetActiveIndex() == Keyboard, "The page for keys is opened again");
		CListCtrl &list = List(sheet, IDC_COMMAND_LIST);
		Select(Control<QComboBox>(sheet, IDC_KEYCATEGORY), 0);
		ClickRow(list, FindRow(list, "File/Compatibility Export"));
		Check(Field(sheet, IDC_CUSTHOTKEY) == "Shift+Ctrl+F7", "The key is shown");
		Click(Control(sheet, IDC_DELETE));
		Press(sheet, "OK");
	});
	Check(key(kcFileExportCompat).isEmpty(), "The key has been removed");

	////////////////////////////////////////////////////////////////////////////
	// Colours and fonts

	const auto colours = settings.rgbCustomColors;
	WithSettings([&](CPropertySheet &sheet) {
		sheet.SetActivePage(Display);
		auto presets = Control<QComboBox>(sheet, IDC_COMBO3);
		Check(presets->count() > 3, "There are colour schemes");
		const QImage before = Control(sheet, IDC_BUTTON4)->grab().toImage();
		Select(presets, 3);
		Check(Control(sheet, IDC_BUTTON4)->grab().toImage() != before, "The preview shows the colour scheme");
		picture(sheet, "scheme");
		Press(sheet, "Cancel");
	});
	Check(settings.rgbCustomColors == colours, "Cancel keeps the colours");
	const FontSetting commentsFont = settings.commentsFont;
	WithSettings([&](CPropertySheet &sheet) {
		WhenOpened<QColorDialog>([](QColorDialog &dialog) {
			dialog.setCurrentColor(QColor{0x12, 0x34, 0x56});
			dialog.accept();
		});
		Click(Control(sheet, IDC_BUTTON1));
		WhenOpened<QFontDialog>([&](QFontDialog &dialog) {
			Check(std::abs(dialog.currentFont().pointSizeF() * 10 - settings.commentsFont.Get().size) < 6, QString{"Size of the font: %1"}.arg(dialog.currentFont().pointSizeF()));
			QFont font = dialog.currentFont();
			font.setPointSize(15);
			font.setStyleName({});
			font.setBold(true);
			dialog.setCurrentFont(font);
			Check(dialog.currentFont().bold(), "The dialog can select a bold font: " + dialog.currentFont().toString());
			dialog.accept();
		});
		Click(Control(sheet, IDC_BUTTON10));
		Check(Field(sheet, IDC_BUTTON10).contains("15"), "The new font is shown: " + Field(sheet, IDC_BUTTON10));

		// Leaving the page is refused while the numbers make no sense
		const QString beats = Field(sheet, IDC_SECONDARYHILITE);
		Type(sheet, IDC_SECONDARYHILITE, "99");
		answer = IDOK;
		Check(!sheet.SetActivePage(General) && sheet.GetActiveIndex() == Display, "The page cannot be left");
		Check(question.contains("highlight"), "The reason is shown");
		answer = 0;
		Type(sheet, IDC_SECONDARYHILITE, beats);
		Press(sheet, "OK");
	});
	Check(settings.rgbCustomColors[MODCOLOR_BACKNORMAL] == RGB(0x12, 0x34, 0x56), "The chosen colour is used");
	Check(settings.commentsFont.Get().size == 150 && settings.commentsFont.Get().flags[FontSetting::Bold], QString{"The chosen font is used: %1, bold: %2"}.arg(settings.commentsFont.Get().size).arg(settings.commentsFont.Get().flags[FontSetting::Bold]));
	settings.rgbCustomColors = colours;
	settings.commentsFont = commentsFont;
	CMainFrame::UpdateColors();

	////////////////////////////////////////////////////////////////////////////
	// Advanced settings

	const bool deletePermanently = settings.AutosaveDeletePermanently;
	const uint32 history = settings.AutosaveHistoryDepth;
	WithSettings([&](CPropertySheet &sheet) {
		sheet.SetActivePage(Advanced);
		CListCtrl &list = List(sheet, IDC_LIST1);
		const int all = list.GetItemCount();
		Check(all > 200, QString{"%1 settings"}.arg(all));
		Type(sheet, IDC_EDIT1, "AutoSave.");
		QTest::qWait(50);
		Check(list.GetItemCount() > 3 && list.GetItemCount() < all, QString{"Searching finds %1 settings"}.arg(list.GetItemCount()));
		ClickRow(list, FindRow(list, "DeletePermanently"), 0, true);
		WhenOpened<QDialog>([](QDialog &dialog) {
			auto edit = dialog.findChild<QLineEdit *>();
			Check(edit && edit->isVisible(), "The field for the value is shown");
			if(!g_pictureFolder.isEmpty())
				dialog.grab().save(g_pictureFolder + "/settings-input.png");
			edit->setText("7");
			QTest::keyClick(edit, Qt::Key_Return);
		});
		ClickRow(list, FindRow(list, "BackupHistory"), 0, true);
		Check(Text(list.GetItemText(FindRow(list, "BackupHistory"), 2)) == "7", "The list shows the new value");
		Press(sheet, "OK");
	});
	Check(settings.AutosaveDeletePermanently != deletePermanently, "A double click switches the setting");
	Check(settings.AutosaveHistoryDepth == 7u, "The number has been changed");
	settings.AutosaveDeletePermanently = true;
	settings.AutosaveHistoryDepth = history;

	////////////////////////////////////////////////////////////////////////////
	// Paths and saving automatically

	QTemporaryDir folder;
	const QString path = QDir{folder.path()}.canonicalPath();
	const auto saves = [&] { return QDir{path}.entryList({"*.AutoSave.*"}, QDir::Files); };
	const uint32 interval = settings.AutosaveIntervalMinutes;
	const mpt::PathString oldPath = settings.AutosavePath.GetDefaultDir();
	const auto write = [&](const QString &name, int daysAgo) {
		QFile file{path + "/" + name};
		Check(file.open(QFile::WriteOnly) && file.write("x") == 1, "File " + name);
		file.flush();
		file.setFileTime(QDateTime::currentDateTime().addDays(-daysAgo), QFile::FileModificationTime);
	};
	write("old.AutoSave.20200101.120000.mod", 100);
	write("new.AutoSave.20200101.120000.mod", 1);
	write("Notes.txt", 100);
	WithSettings([&](CPropertySheet &sheet) {
		sheet.SetActivePage(Paths);
		Check(static_cast<QAbstractButton *>(Control(sheet, IDC_AUTOSAVE_ENABLE))->isChecked(), "Saving automatically is switched on");
		Type(sheet, IDC_AUTOSAVE_PATH, path);
		Type(sheet, IDC_AUTOSAVE_INTERVAL, "0");
		Type(sheet, IDC_AUTOSAVE_HISTORY, "2");
		Type(sheet, IDC_OPTIONS_DIR_MODS, path);
		Press(sheet, "OK");
	});
	Check(QString::fromStdWString(settings.PathSongs.GetDefaultDir().ToWide()) == path + "/", "Folder for songs");
	QTest::qWait(300);
	Check(!saves().contains("old.AutoSave.20200101.120000.mod"), "A very old file is deleted");
	Check(saves().contains("new.AutoSave.20200101.120000.mod") && QFile::exists(path + "/Notes.txt"), "Other files are kept");
	const auto own = [&] {
		QStringList list = saves();
		list.removeAll("new.AutoSave.20200101.120000.mod");
		return list;
	};
	Check(own().isEmpty(), "An unchanged song is not saved");
	QStringList first;
	for(int i = 0; i < 3; i++)
	{
		modDoc.SetModified();
		QTest::qWait(1100);
		if(!i)
			first = own();
	}
	Check(first.size() == 1, "A changed song is saved: " + first.join(", "));
	Check(own().size() == 2 && !own().contains(first.value(0)), "Only the newest files are kept: " + own().join(", "));
	Check(modDoc.IsModified(), "The song still counts as changed");
	if(!own().isEmpty())
	{
		QFile file{path + "/" + own().last()};
		Check(file.open(QFile::ReadOnly), "The saved song can be read");
		const QByteArray data = file.readAll();
		CSoundFile saved;
		Check(saved.Create(FileReader{mpt::as_span(data.constData(), static_cast<size_t>(data.size()))}, CSoundFile::loadCompleteModule), QString{"%1 is a complete song (%2 bytes)"}.arg(file.fileName()).arg(data.size()));
		Check(saved.GetNumSamples() == modDoc.GetSoundFile().GetNumSamples() && saved.Patterns.Size() == modDoc.GetSoundFile().Patterns.Size(), "It has the same samples and patterns");
	}
	modDoc.SetModified(false);
	settings.AutosaveIntervalMinutes = interval;
	settings.AutosaveHistoryDepth = history;
	settings.AutosaveDeletePermanently = deletePermanently;
	settings.AutosavePath.SetDefaultDir(oldPath);
	settings.PathSongs.SetDefaultDir({});

	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}

OPENMPT_NAMESPACE_END
