// Operates the plugin manager and the windows of plugins with the plugins in the folder $NATIVE_TEST_PLUGINS,
// see native/test/testplugin.cpp.

#include "stdafx.h"

#include "mfcqt.h"

#include "Tests.h"

#include "AbstractVstEditor.h"
#include "Mainfrm.h"
#include "Moddoc.h"
#include "Mptrack.h"
#include "resource.h"
#include "SelectPluginDialog.h"
#include "Vstplug.h"
#include "../soundlib/plugins/PlugInterface.h"
#include "../soundlib/plugins/PluginManager.h"

#include <QApplication>
#include <QDir>
#include <QMenu>
#include <QMenuBar>
#include <QScreen>
#include <QScrollBar>
#include <QSlider>
#include <QTest>
#include <QTimer>
#include <QWindow>

#include <cstdio>

OPENMPT_NAMESPACE_BEGIN

namespace
{
int g_failures = 0, g_checks = 0;

void Check(bool ok, const QString &what)
{
	g_checks++;
	g_failures += !ok;
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
	std::fflush(stdout);
}
void Picture(QWidget *widget, const QString &name)
{
	if(g_pictureFolder.isEmpty())
		return;
	QDir().mkpath(g_pictureFolder);
	// A plugin draws for itself, which only the screen knows about
	const bool screen = QGuiApplication::platformName() == "xcb" && widget->isWindow();
	(screen ? widget->screen()->grabWindow(widget->winId()) : widget->grab()).save(g_pictureFolder + "/" + name + ".png");
}
QString Text(const CString &text) { return QString::fromWCharArray(text.GetString()); }

// Answers the next modal dialog
void WhenDialogOpens(const std::function<void(QDialog &)> &function)
{
	auto timer = new QTimer{qApp};
	QObject::connect(timer, &QTimer::timeout, timer, [timer, function] {
		auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
		if(!dialog || !dialog->isVisible())
			return;
		timer->stop();
		timer->deleteLater();
		function(*dialog);
	});
	timer->start(50);
}

HTREEITEM FindItem(const CTreeCtrl &tree, const QString &text, HTREEITEM item)
{
	for(; item; item = tree.GetNextSiblingItem(item))
	{
		if(Text(tree.GetItemText(item)).contains(text))
			return item;
		if(HTREEITEM child = FindItem(tree, text, tree.GetChildItem(item)))
			return child;
	}
	return nullptr;
}

// Adds the plugin with this name to the song, the way users do
void Add(CModDoc &modDoc, PLUGINDEX slot, const QString &name)
{
	WhenDialogOpens([&](QDialog &dialog) {
		ControlHost *tree = ControlHost::Find(&dialog, IDC_TREE1), *ok = ControlHost::Find(&dialog, IDOK);
		auto &items = *static_cast<CTreeCtrl *>(tree->m_wnd);
		if(slot == 0)
		{
			const QSize size = tree->m_widget->size();
			const int right = dialog.width() - ok->m_widget->geometry().right();
			dialog.resize(dialog.width() + 60, dialog.height() + 40);
			QTest::qWait(50);
			Check(tree->m_widget->size() == size + QSize{60, 40}, "The list of plugins grows with the window");
			Check(dialog.width() - ok->m_widget->geometry().right() == right, "The buttons stay at the right side");
		}
		HTREEITEM item = FindItem(items, name, items.GetRootItem());
		Check(item != nullptr, name + " is in the list");
		if(item)
			items.SelectItem(item);
		QTest::qWait(50);
		Picture(&dialog, "Manager_" + name);
		QTest::mouseClick(item ? ok->m_widget : ControlHost::Find(&dialog, IDCANCEL)->m_widget, Qt::LeftButton);
	});
	CSelectPluginDlg{&modDoc, slot, CMainFrame::GetMainFrame()}.DoModal();
	Check(modDoc.GetSoundFile().m_MixPlugins[slot].pMixPlugin != nullptr, name + " was added to the song");
}

QAction *Entry(const QList<QAction *> &actions, const QString &text)
{
	for(QAction *action : actions)
	{
		if(action->text().remove('&').startsWith(text))
			return action;
	}
	return nullptr;
}
QMenu *Open(QAction *action)
{
	QMenu *menu = action ? action->menu() : nullptr;
	if(menu)
		QMetaObject::invokeMethod(menu, "aboutToShow");
	return menu;
}

void CheckMenus(QWidget *window, IMixPlugin &plugin)
{
	auto bar = window->findChild<QMenuBar *>();
	Check(bar != nullptr, "The window has a menu");
	if(!bar)
		return;
	QStringList texts;
	for(const QAction *action : bar->actions())
		texts << action->text().remove('&');
	Check(texts == QStringList{"File", "Presets", "Info", "Options", "<<", "<", ">", ">>", "1: Preset 1"} || texts.join(' ').contains("Preset 1"), "Menu: " + texts.join(" | "));
	Entry(bar->actions(), ">")->trigger();
	Check(plugin.GetCurrentProgram() == 1, "The button for the next preset works");
	const QMenu *presets = Open(Entry(bar->actions(), "Presets"));
	Check(presets && presets->actions().size() == 3, "The presets are in two groups");
	QMenu *bank = presets ? Open(Entry(presets->actions(), "Bank 2")) : nullptr;
	QAction *preset = bank ? Entry(bank->actions(), "131") : nullptr;
	Check(preset != nullptr, "The second group has preset 131");
	if(preset)
		preset->trigger();
	Check(plugin.GetCurrentProgram() == 130, "A preset can be chosen from the menu");
	Check(bar->actions().last()->text().contains("131"), "The menu shows the new preset");
	QMenu *options = Open(Entry(bar->actions(), "Options"));
	if(QAction *bypass = options ? Entry(options->actions(), "Bypass") : nullptr)
		bypass->trigger();
	Check(plugin.IsBypassed(), "The plugin can be bypassed");
	plugin.Bypass(false);
	const QMenu *info = Open(Entry(bar->actions(), "Info")), *outputs = info ? Open(Entry(info->actions(), "Outputs")) : nullptr;
	Check(outputs && Entry(outputs->actions(), "Master Output"), "The plugin is connected to the master output");
}
}  // namespace

int VstTest(CModDoc &modDoc)
{
	QStringList messages;
	g_answerMessages = [&](const QString &text) { messages << text; return IDOK; };
	const QString folder = qEnvironmentVariable("NATIVE_TEST_PLUGINS") + "/";
	CSoundFile &sndFile = modDoc.GetSoundFile();
	CVstPluginManager &manager = *theApp.GetPluginManager();

	CSelectPluginDlg::ScanPlugins(mpt::PathString::FromWide(folder.toStdWString()), CMainFrame::GetMainFrame());
	Check(messages.join(' ').startsWith("Found "), "Result of the search: " + messages.join(' '));
	for(const auto &lib : manager)
	{
		if(!lib->dllPath.empty() && lib->pluginId1 == Vst::kEffectMagic)
			Check(lib->IsNative() && lib->vendor == _T("Test Vendor"), "Plugin " + QString::fromStdString(lib->libraryName.ToUTF8()) + " of " + Text(lib->vendor));
	}

	const bool custom = QGuiApplication::platformName() != "offscreen";
	PLUGINDEX slot = 0;
	for(const QString &file : QDir{folder}.entryList({"*.so"}, QDir::Files, QDir::Name))
	{
		const QString name = file.section('.', 0, 0);
		Add(modDoc, slot, name);
		IMixPlugin *plugin = sndFile.m_MixPlugins[slot].pMixPlugin;
		if(!plugin)
			return 1;

		std::vector<float> left(64, 0.5f), right(64, 0.5f);
		plugin->SetParameter(0, 0.5f);
		std::fill_n(plugin->m_mixBuffer.GetInputBuffer(0), 64, 0.5f);
		std::fill_n(plugin->m_mixBuffer.GetInputBuffer(1), 64, 0.5f);
		plugin->Resume();
		plugin->Process(left.data(), right.data(), 64);
		Check(std::abs(left[10] - 0.75f) < 1e-5f && std::abs(right[63] - 0.75f) < 1e-5f, QString{"The plugin changes the sound (%1)"}.arg(static_cast<double>(left[10])));

		modDoc.TogglePluginEditor(slot);
		CAbstractVstEditor *editor = plugin->GetEditor();
		Check(editor && IsWindow(editor->m_hWnd), "The window of the plugin opens");
		if(!editor)
			return 1;
		auto window = static_cast<NativeDialog *>(ToWidget(editor->m_hWnd));
		QTest::qWait(custom ? 1500 : 100);
		Picture(window, "Editor_" + name);
		CheckMenus(window, *plugin);
		if(custom && plugin->HasEditor())
		{
			if(QGuiApplication::platformName() == "xcb")
			{
				const QPoint middle = window->m_client->mapTo(window, QPoint{80, 60});
				const QColor color = window->screen()->grabWindow(window->winId()).toImage().pixelColor(middle * window->devicePixelRatioF());
				Check(color == QColor(0x30, 0x60, 0xC0), "The plugin draws into the window: " + color.name());
				Check(window->m_client->size() == QSize(320, 120), QString{"Size of the plugin: %1 x %2"}.arg(window->m_client->width()).arg(window->m_client->height()));
			}
			// Clicking is up to the script that runs this check
			const auto click = [&](int x, float expected) {
				plugin->SetParameter(0, 0.5f);
				const QPoint pos = window->m_client->mapToGlobal(QPoint{x, 60});
				std::printf("CLICK %d %d\n", pos.x(), pos.y());
				std::fflush(stdout);
				const bool ok = QTest::qWaitFor([&] { return std::abs(plugin->GetParameter(0) - 0.5f) > 0.1f; }, 5000) && std::abs(plugin->GetParameter(0) - expected) < 1e-5f;
				Check(ok, QString{"The plugin reacts to the mouse at %1: %2"}.arg(x).arg(static_cast<double>(plugin->GetParameter(2)) * 1000));
			};
			if(qEnvironmentVariableIsSet("NATIVE_TEST_CLICK"))
			{
				click(150, 0.25f);
				click(170, 0.75f);
				window->move(400, 300);
				QTest::qWait(500);
				for(int i = 0; i < 3; i++)
				{
					click(150, 0.25f);
					click(170, 0.75f);
				}
			}
		} else
		{
			ControlHost *slider = ControlHost::Find(window, ID_PLUGINEDITOR_SLIDERS_BASE);
			Check(slider != nullptr, "There are sliders for the parameters");
			if(slider)
				static_cast<QSlider *>(slider->m_widget)->setValue(300);
			Check(std::abs(plugin->GetParameter(0) - 0.3f) < 1e-5f, "A slider changes its parameter");
			auto bar = qobject_cast<QScrollBar *>(ControlHost::Find(window, IDC_SCROLLBAR1)->m_widget);
			Check(bar && bar->isEnabled() && bar->maximum() > 0, "The list of parameters can be scrolled");
			bar->triggerAction(QAbstractSlider::SliderSingleStepAdd);
			Check(bar->value() == 1, "The list was scrolled");
			static_cast<QSlider *>(slider->m_widget)->setValue(700);
			Check(std::abs(plugin->GetParameter(1) - 0.7f) < 1e-5f, "The first slider has the second parameter now");
			const QRect last = ControlHost::Find(window, ID_PLUGINEDITOR_EDIT_BASE + 7) ? ControlHost::Find(window, ID_PLUGINEDITOR_EDIT_BASE + 7)->m_widget->geometry() : QRect{};
			Check(window->m_client->rect().contains(last), "All controls are visible");
		}
		const QPointer<QWidget> alive{window};
		editor->SendMessage(WM_CLOSE);
		QTest::qWait(100);
		Check(!alive && !plugin->GetEditor(), "The window of the plugin closes");
		slot++;
	}
	for(const QString name : {"LFO", "MIDI Input Output"})
	{
		Add(modDoc, slot, name);
		modDoc.TogglePluginEditor(slot);
		IMixPlugin *plugin = sndFile.m_MixPlugins[slot].pMixPlugin;
		CAbstractVstEditor *editor = plugin ? plugin->GetEditor() : nullptr;
		Check(editor && IsWindow(editor->m_hWnd), "The window of " + name + " opens");
		if(editor)
		{
			QTest::qWait(100);
			Picture(ToWidget(editor->m_hWnd), "Editor_" + name);
			modDoc.TogglePluginEditor(slot);
			Check(!plugin->GetEditor(), "The window of " + name + " closes");
		}
		slot++;
	}
	modDoc.TogglePluginEditor(0);  // Is still open when the program exits
	g_answerMessages = nullptr;
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}

OPENMPT_NAMESPACE_END
