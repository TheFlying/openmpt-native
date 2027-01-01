// Unpacks Wine, and makes a folder with a small Windows for it. Android starts programs only from the folder for
// libraries, so Wine's two programs are there. Everything else is in the folder of the app's data.

#include "stdafx.h"

#include "../app/WineBridge.h"

#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QProgressDialog>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <csignal>
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

OPENMPT_NAMESPACE_BEGIN

#ifdef __aarch64__
static constexpr char Processor[] = "aarch64";
#else
static constexpr char Processor[] = "x86_64";
#endif

bool HasWine()
{
	static const bool has = QFile::exists("assets:/wine/PluginHost.exe");
	return has;
}

static QString LibraryFolder()
{
	Dl_info info{};
	dladdr(reinterpret_cast<void *>(&LibraryFolder), &info);
	return QFileInfo{QFile::decodeName(info.dli_fname)}.path();
}

static bool Copy(const QString &from, const QString &to)
{
	QFile source{from}, target{to};
	if(!source.open(QFile::ReadOnly) || !target.open(QFile::WriteOnly))
		return false;
	while(!source.atEnd())
	{
		const QByteArray data = source.read(1 << 20);
		if(data.isEmpty() || target.write(data) != data.size())
			return false;
	}
	return true;
}

// Keeps the program alive while it waits
static int Run(const WineFiles &wine, const std::vector<std::string> &arguments, int seconds)
{
	const int null = open("/dev/null", O_RDWR | O_CLOEXEC);
	const pid_t process = StartWine(wine, arguments, null, null);
	close(null);
	if(process < 0)
		return -1;
	QElapsedTimer time;
	time.start();
	int status = 0;
	while(waitpid(process, &status, WNOHANG) == 0)
	{
		if(time.hasExpired(seconds * 1000))
		{
			kill(process, SIGKILL);
			waitpid(process, nullptr, 0);
			return -1;
		}
		QEventLoop pause;
		QTimer::singleShot(50, &pause, &QEventLoop::quit);
		pause.exec();
	}
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

WineFiles PrepareWine()
{
	const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/wine", libraries = LibraryFolder();
	const QString files = base + "/files", windows = base + "/windows", system = windows + "/drive_c/windows/system32", ready = base + "/ready";
	const QString unixFolder = files + "/lib/wine/" + Processor + "-unix", windowsFolder = files + "/lib/wine/" + Processor + "-windows";
	const auto variable = [](const char *name, const QString &value) { return name + ("=" + value).toStdString(); };
	WineFiles wine{(libraries + "/libwine.so").toStdString(), (files + "/PluginHost.exe").toStdString(), {
		variable("HOME", base),
		variable("TMPDIR", base + "/tmp"),
		variable("WINEPREFIX", windows),
		variable("WINE_NTDLL", unixFolder + "/ntdll.so"),
		variable("WINEDLLPATH", files + "/lib/wine"),
		variable("LD_LIBRARY_PATH", unixFolder),
		variable("WINEDEBUG", qEnvironmentVariable("WINEDEBUG", "-all")),
		// Parts that are left out and would be asked for
		"WINEDLLOVERRIDES=mscoree,mshtml,winemenubuilder.exe,winedbg.exe=",
		"LC_ALL=C.UTF-8",
	}};

	WineFiles server = wine;
	server.loader = (libraries + "/libwineserver.so").toStdString();
	// Android ends programs without a warning. What Wine then leaves in its temporary folder can keep it from starting
	// ever again ("wineserver: out of memory").
	static bool cleaned = false;
	if(!cleaned && QDir{windows}.exists())
	{
		Run(server, {"-k"}, 10);
		QDir{base + "/tmp"}.removeRecursively();
		QDir{}.mkpath(base + "/tmp");
	}
	cleaned = true;

	// A new version of the app can have another Wine, and lives in another folder
	const QString version = libraries + " " + QCoreApplication::applicationVersion();
	if(QFile file{ready}; file.open(QFile::ReadOnly) && QString::fromUtf8(file.readAll()) == version)
		return wine;

	QStringList names;
	for(QDirIterator it{"assets:/wine", QDir::Files, QDirIterator::Subdirectories}; it.hasNext();)
		names << it.next();
	// Opening a window while the input method is still busy with the last one (here the file dialog) ends the program
	QEventLoop pause;
	QTimer::singleShot(500, &pause, &QEventLoop::quit);
	pause.exec();
	QProgressDialog progress{"Preparing Windows plugins. This is only needed once.", {}, 0, static_cast<int>(names.size()) + 1, QApplication::activeWindow()};
	progress.setWindowTitle("OpenMPT");
	progress.setWindowModality(Qt::ApplicationModal);
	progress.setMinimumDuration(0);
	QFile::remove(ready);
	QDir{files}.removeRecursively();
	for(const QString &name : names)
	{
		const QString target = files + name.mid(static_cast<int>(strlen("assets:/wine")));
		QDir{}.mkpath(QFileInfo{target}.path());
		if(!Copy(name, target))
		{
			std::fprintf(stderr, "Cannot unpack %s\n", qPrintable(name));
			return {};
		}
		progress.setValue(progress.value() + 1);
	}
	// Where Wine looks for its programs
	QDir{}.mkpath(files + "/bin");
	QFile::link(libraries + "/libwine.so", unixFolder + "/wine");
	QFile::link(libraries + "/libwineserver.so", files + "/bin/wineserver");
	const QString letters = QFileInfo{base}.path() + "/nls";  // See packaging/android/wine.sh
	QFile::remove(letters);
	QFile::link(files + "/share/wine/nls", letters);
	QDir{}.mkpath(base + "/tmp");
	QDir{}.mkpath(system);
	QDir{}.mkpath(windows + "/dosdevices");
#ifdef __aarch64__
	QFile::link(windowsFolder + "/libarm64ecfex.dll", system + "/libarm64ecfex.dll");  // FEX
#endif
	QFile::link("../drive_c", windows + "/dosdevices/c:");
	QFile::link("/", windows + "/dosdevices/z:");
	const int result = Run(wine, {"wineboot.exe", "-u"}, 300);
	if(result != 0 || !QFile::exists(system + "/kernel32.dll"))
	{
		std::fprintf(stderr, "Wine cannot be set up: %d\n", result);
		return {};
	}
	// Nothing of Wine is shown, but many plugins use hidden windows. This driver makes them possible.
	if(Run(wine, {"reg.exe", "add", "HKCU\\Software\\Wine\\Drivers", "/v", "Graphics", "/d", "null", "/f"}, 60) != 0)
	{
		std::fprintf(stderr, "Wine cannot be set up for hidden windows\n");
		return {};
	}
	// The server saves the settings when it is asked to end
	Run(server, {"-k15"}, 30);
	for(int i = 0; i < 100 && Run(server, {"-k0"}, 10) == 0; i++)
		QThread::msleep(100);
	QFile settings{windows + "/user.reg"};
	if(!settings.open(QFile::ReadOnly) || !settings.readAll().contains("\"Graphics\"=\"null\""))
	{
		std::fprintf(stderr, "Wine has not saved its settings\n");
		return {};
	}
	// Wine has copied its files there. Links do the same without using the space twice.
	for(const QFileInfo &file : QDir{system}.entryInfoList(QDir::Files | QDir::NoSymLinks))
	{
		const QString original = windowsFolder + "/" + file.fileName();
		if(QFileInfo{original}.size() == file.size() && QFile::remove(file.filePath()))
			QFile::link(original, file.filePath());
	}
	progress.setValue(progress.maximum());
	if(QFile file{ready}; file.open(QFile::WriteOnly))
		file.write(version.toUtf8());
	return wine;
}

OPENMPT_NAMESPACE_END
