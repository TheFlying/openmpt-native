// What the program needs on Android before it starts

#include "Android.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QInputMethod>
#include <QJniObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMainWindow>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QStandardPaths>

#include <android/log.h>
#include <pthread.h>
#include <unistd.h>

// Android throws away what programs print
static void *ForwardOutput(void *pipeEnd)
{
	FILE *file = fdopen(static_cast<int>(reinterpret_cast<intptr_t>(pipeEnd)), "r");
	char line[1000];
	while(file && fgets(line, sizeof(line), file))
		__android_log_write(ANDROID_LOG_INFO, "OpenMPT", line);
	return nullptr;
}

static void LogOutput()
{
	int ends[2];
	pthread_t thread;
	setvbuf(stdout, nullptr, _IOLBF, 0);
	if(pipe(ends) || pthread_create(&thread, nullptr, ForwardOutput, reinterpret_cast<void *>(static_cast<intptr_t>(ends[0]))))
		return;
	pthread_detach(thread);
	dup2(ends[1], STDOUT_FILENO);
	dup2(ends[1], STDERR_FILENO);
}

// The sound bank is read by parts of the program that need a real file
static void Unpack(const QString &asset, const QString &target)
{
	QFile from{asset};
	if(!from.open(QFile::ReadOnly) || QFileInfo{target}.size() == from.size())
		return;
	QDir{}.mkpath(QFileInfo{target}.path());
	QFile::remove(target);
	QFile to{target};
	if(!to.open(QFile::WriteOnly))
		return;
	while(!from.atEnd())
		to.write(from.read(1 << 20));
}

static void AskForFileAccess()
{
	if(QNativeInterface::QAndroidApplication::sdkVersion() < 30 || QJniObject::callStaticMethod<jboolean>("android/os/Environment", "isExternalStorageManager"))
		return;
	QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] {
		const QJniObject context = QNativeInterface::QAndroidApplication::context();
		const QJniObject package = QJniObject::fromString("package:" + context.callObjectMethod<jstring>("getPackageName").toString());
		const QJniObject uri = QJniObject::callStaticObjectMethod("android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;", package.object<jstring>());
		const QJniObject action = QJniObject::fromString("android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION");
		const QJniObject intent{"android/content/Intent", "(Ljava/lang/String;Landroid/net/Uri;)V", action.object<jstring>(), uri.object()};
		context.callMethod<void>("startActivity", "(Landroid/content/Intent;)V", intent.object());
	});
}

////////////////////////////////////////////////////////////////////////////////
// Android does not draw title bars for the windows inside of a program

namespace
{
class TitleBar : public QWidget
{
public:
	static constexpr int Height = 26, CloseWidth = 40;

	explicit TitleBar(QWidget *window) : QWidget{window, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus}, m_window{window}
	{
		setAttribute(Qt::WA_ShowWithoutActivating);
		setObjectName("TitleBar");
		setMouseTracking(true);
	}
	// Dialogs open below the button that was pressed, for example
	void MoveIntoScreen()
	{
		const QRect area = m_window->screen()->availableGeometry();
		const QRect rect = m_window->geometry();
		m_window->move(std::max(area.left(), std::min(rect.left(), area.right() + 1 - rect.width())), std::max(area.top() + Height, std::min(rect.top(), area.bottom() + 1 - rect.height())));
	}
	void Follow()
	{
		const QRect area = m_window->screen()->availableGeometry();
		QRect rect = m_window->geometry();
		rect.moveLeft(std::max(area.left(), std::min(rect.left(), area.right() - 60)));
		rect.moveTop(std::max(area.top() + Height, std::min(rect.top(), area.bottom() - 20)));
		if(rect != m_window->geometry())
			m_window->move(rect.topLeft());
		setGeometry(rect.left(), rect.top() - Height, rect.width(), Height);
		update();
	}

protected:
	QRect CloseButton() const { return {width() - CloseWidth, 0, CloseWidth, Height}; }
	void paintEvent(QPaintEvent *) override
	{
		QPainter p{this};
		const bool active = m_window->isActiveWindow();
		const QColor back = active ? QColor{"#0078d7"} : palette().color(QPalette::Button);
		p.fillRect(rect(), back);
		p.setPen(active ? QColor{Qt::white} : palette().color(QPalette::ButtonText));
		p.drawText(rect().adjusted(8, 0, -CloseWidth - 4, 0), Qt::AlignVCenter | Qt::TextSingleLine, m_window->windowTitle());
		if(m_hover)
			p.fillRect(CloseButton(), QColor{"#e81123"});
		const QPoint c = CloseButton().center();
		p.setRenderHint(QPainter::Antialiasing);
		p.drawLine(c + QPoint{-4, -4}, c + QPoint{5, 5});
		p.drawLine(c + QPoint{-4, 5}, c + QPoint{5, -4});
	}
	void Hover(bool hover)
	{
		if(hover != m_hover)
			update();
		m_hover = hover;
	}
	void leaveEvent(QEvent *) override { Hover(false); }
	void mousePressEvent(QMouseEvent *event) override
	{
		m_closing = CloseButton().contains(event->position().toPoint());
		m_start = event->globalPosition().toPoint() - m_window->pos();
		m_window->activateWindow();
	}
	void mouseMoveEvent(QMouseEvent *event) override
	{
		Hover(CloseButton().contains(event->position().toPoint()));
		if(event->buttons() && !m_closing)
			m_window->move(event->globalPosition().toPoint() - m_start);
	}
	void mouseReleaseEvent(QMouseEvent *event) override
	{
		if(m_closing && CloseButton().contains(event->position().toPoint()))
			QMetaObject::invokeMethod(m_window, &QWidget::close, Qt::QueuedConnection);
	}

private:
	QWidget *m_window;
	QPoint m_start;
	bool m_closing = false, m_hover = false;
};

class Windows : public QObject
{
public:
	using QObject::QObject;
	bool eventFilter(QObject *object, QEvent *event) override
	{
		const QEvent::Type type = event->type();
		if((type == QEvent::KeyPress || type == QEvent::KeyRelease) && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Back)
		{
			// The gesture to go back closes menus and dialogs, but must not end the program with a song that was not saved
			QWidget *target = QApplication::activePopupWidget() ? QApplication::activePopupWidget() : QApplication::activeWindow();
			if(object->isWindowType() && target && !qobject_cast<QMainWindow *>(target))
			{
				QKeyEvent escape{type, Qt::Key_Escape, Qt::NoModifier};
				QApplication::sendEvent(target, &escape);
			}
			event->accept();
			return true;
		}
		if(!object->isWidgetType())
			return false;
		// The list of matching files opens while the input method is being answered, where Qt ends the program if it opens
		// a window ("Failed to acquire deadlock protector")
		if(auto *dialog = qobject_cast<QFileDialog *>(object); dialog && type == QEvent::Show)
		{
			for(QLineEdit *edit : dialog->findChildren<QLineEdit *>())
				edit->setCompleter(nullptr);
		}
		if(type != QEvent::Show && type != QEvent::Hide && type != QEvent::Move && type != QEvent::Resize && type != QEvent::WindowTitleChange && type != QEvent::WindowActivate && type != QEvent::WindowDeactivate)
			return false;
		auto window = static_cast<QWidget *>(object);
		const Qt::WindowType kind = window->windowType();
		if(!window->isWindow() || (kind != Qt::Dialog && kind != Qt::Window && kind != Qt::Tool) || qobject_cast<QMainWindow *>(window) || (window->windowFlags() & Qt::FramelessWindowHint))
			return false;
		auto bar = static_cast<TitleBar *>(window->findChild<QWidget *>("TitleBar", Qt::FindDirectChildrenOnly));
		if(type == QEvent::Hide)
			delete bar;
		else if(type == QEvent::Show)
		{
			if(!bar)
				bar = new TitleBar{window};
			// Once the window has found its place
			QMetaObject::invokeMethod(bar, [bar] { bar->MoveIntoScreen(); bar->Follow(); bar->show(); }, Qt::QueuedConnection);
		} else if(bar && bar->isVisible())
			bar->Follow();
		return false;
	}
};
}  // namespace

void SetUpAndroid()
{
	QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
	QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);  // They know no paths
	LogOutput();
	const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
	for(const QFileInfo &file : QDir{"assets:/soundfonts"}.entryInfoList(QDir::Files))
		Unpack(file.filePath(), data + "/soundfonts/" + file.fileName());
	for(const QFileInfo &file : QDir{"assets:/fonts"}.entryInfoList(QDir::Files))
		QFontDatabase::addApplicationFont(file.filePath());
	qApp->installEventFilter(new Windows{qApp});
	// Keys for notes must not end up as a word in the input method
	QObject::connect(qApp, &QApplication::focusChanged, qApp, [](QWidget *, QWidget *now) {
		if(!now || !now->testAttribute(Qt::WA_InputMethodEnabled))
			QGuiApplication::inputMethod()->hide();
	});
	for(const QString folder : {"extraKeymaps"})
	{
		for(const QFileInfo &file : QDir{"assets:/program/" + folder}.entryInfoList(QDir::Files))
			Unpack(file.filePath(), QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/program/" + folder + "/" + file.fileName());
	}
	chdir("/storage/emulated/0");  // The first folder in file dialogs and the instrument library
	AskForFileAccess();
}

void SetAndroidFonts()
{
	QFont font{"Liberation Sans"};
	font.setPixelSize(12);
	QApplication::setFont(font);
	for(const char *widget : {"QMenu", "QMenuBar", "QAbstractItemView", "QListView", "QTreeView", "QMessageBox", "QPushButton", "QCheckBox", "QRadioButton", "QToolButton", "QHeaderView", "QTabBar", "QStatusBar", "QLabel", "QLineEdit", "QComboBox", "QAbstractButton", "QDialogButtonBox", "QMdiSubWindow", "QToolTip", "QTipLabel"})
		QApplication::setFont(font, widget);  // Instead of the fonts of Android's own programs
}
