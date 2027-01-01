// What the original plugin code needs from the system: shared libraries and a window for the plugin.

#include "stdafx.h"

#include "../soundlib/plugins/PluginManager.h"
#include "Vstplug.h"
#include "NativeBridge.h"
#include "WineBridge.h"

#include "mfcqt.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QSocketNotifier>

#include <map>

#include <dlfcn.h>
#include <elf.h>
#ifndef __ANDROID__
#include <xcb/xcb.h>
#endif

// Windows plugins are files for another program, all others are shared libraries
static std::map<HMODULE, std::string> g_windowsPlugins;

HMODULE LoadLibrary(const char *path)
{
	if(HasWine() && WindowsPluginBits(path) == 64)
	{
		const auto handle = reinterpret_cast<HMODULE>(new char);
		g_windowsPlugins[handle] = path;
		return handle;
	}
	// Some plugins bring libraries of their own, which must not get mixed up with those of other plugins
	void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	if(!library)
		std::fprintf(stderr, "%s\n", dlerror());
	return reinterpret_cast<HMODULE>(library);
}
BOOL FreeLibrary(HMODULE library)
{
	if(g_windowsPlugins.erase(library))
	{
		delete reinterpret_cast<char *>(library);
		return TRUE;
	}
	return library && !dlclose(library);
}
int SHCreateDirectoryEx(HWND, const char *path, const void *) { return QDir{}.mkpath(QFile::decodeName(path)) ? 0 : 1; }
FARPROC GetProcAddress(HMODULE library, const char *name)
{
	if(const auto plugin = g_windowsPlugins.find(library); plugin != g_windowsPlugins.end())
		return reinterpret_cast<FARPROC>(WindowsPluginMain(plugin->second));
	return reinterpret_cast<FARPROC>(dlsym(library, name));
}

OPENMPT_NAMESPACE_BEGIN

PluginArch BridgeWrapper::GetPluginBinaryType(const mpt::PathString &path)
{
	// Those with 64 bits count as native because the tracker loads them the same way
	if(const int bits = HasWine() ? WindowsPluginBits(path.AsNative().c_str()) : 0)
		return bits == 64 ? static_cast<PluginArch>(VSTPluginLib::GetNativePluginArch()) : PluginArch_x86;
	QFile file{QFile::decodeName(path.AsNative().c_str())};
	Elf64_Ehdr header{};
	if(!file.open(QFile::ReadOnly) || file.read(reinterpret_cast<char *>(&header), sizeof(header)) != sizeof(header) || memcmp(header.e_ident, ELFMAG, SELFMAG))
		return PluginArch_unknown;
	switch(header.e_machine)
	{
	case EM_386: return PluginArch_x86;
	case EM_X86_64: return PluginArch_amd64;
	case EM_ARM: return PluginArch_arm;
	case EM_AARCH64: return PluginArch_arm64;
	default: return PluginArch_unknown;
	}
}

mpt::PathString PluginFolder(const mpt::PathString &last)
{
	const QString folder = QDir::homePath() + "/.vst/";
	return last.empty() && QDir{folder}.exists() ? mpt::PathString::FromWide(folder.toStdWString()) : last;
}

#ifdef __ANDROID__
// Plugins get sliders
bool CanShowPluginWindow() { return false; }
void *PluginParentWindow(HWND, const CString &) { return nullptr; }
CSize PluginAreaSize(HWND, int width, int height) { return {width, height}; }
#else
////////////////////////////////////////////////////////////////////////////////
// Plugins for Linux draw into a window of the X server. On an X11 desktop, that is a part of the editor window.
// Wayland has no windows of other programs or libraries, so there it is a window of its own on the X server for
// older programs (Xwayland), next to the editor window with the menu.

static bool IsX11() { return QGuiApplication::platformName() == "xcb"; }
static bool IsWayland() { return QGuiApplication::platformName().startsWith("wayland"); }

namespace
{
class XWindow : public QObject
{
public:
	XWindow(QWidget *area, const QString &title, xcb_window_t parent)
		: QObject{area}
		, m_embedded{parent != 0}
		, m_area{area}
	{
		int screenNumber = 0;
		m_connection = xcb_connect(nullptr, &screenNumber);
		if(xcb_connection_has_error(m_connection))
			return;
		auto it = xcb_setup_roots_iterator(xcb_get_setup(m_connection));
		for(; screenNumber > 0 && it.rem > 1; screenNumber--)
			xcb_screen_next(&it);
		m_window = xcb_generate_id(m_connection);
		const uint32_t values[] = {it.data->black_pixel, XCB_EVENT_MASK_STRUCTURE_NOTIFY};
		xcb_create_window(m_connection, XCB_COPY_FROM_PARENT, m_window, parent ? parent : it.data->root, 0, 0, 100, 100, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, it.data->root_visual, XCB_CW_BACK_PIXEL | XCB_CW_EVENT_MASK, values);
		m_root = it.data->root;
		if(!parent)
			SetProperties(title);
		else
		{
			const uint32_t moves = XCB_EVENT_MASK_STRUCTURE_NOTIFY;
			xcb_change_window_attributes(m_connection, static_cast<xcb_window_t>(area->window()->winId()), XCB_CW_EVENT_MASK, &moves);
		}
		xcb_map_window(m_connection, m_window);
		// The plugin has its own connection, so the window must exist before the plugin hears about it
		free(xcb_get_input_focus_reply(m_connection, xcb_get_input_focus(m_connection), nullptr));
		auto notifier = new QSocketNotifier{xcb_get_file_descriptor(m_connection), QSocketNotifier::Read, this};
		connect(notifier, &QSocketNotifier::activated, this, [this, notifier] { Read(notifier); });
	}
	~XWindow() override { xcb_disconnect(m_connection); }

	void Resize(int width, int height)
	{
		if(!m_window)
			return;
		const uint32_t size[] = {static_cast<uint32_t>(std::max(width, 1)), static_cast<uint32_t>(std::max(height, 1))};
		if(!m_embedded)
		{
			// The user cannot change the size: flags, 4 unused values, minimum, maximum and the rest
			uint32_t hints[18] = {(1u << 4) | (1u << 5), 0, 0, 0, 0, size[0], size[1], size[0], size[1]};
			xcb_change_property(m_connection, XCB_PROP_MODE_REPLACE, m_window, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_SIZE_HINTS, 32, 18, hints);
		}
		xcb_configure_window(m_connection, m_window, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, size);
		xcb_flush(m_connection);
		Announce();
	}

	xcb_window_t m_window = 0;
	const bool m_embedded;

private:
	void SetProperties(const QString &title)
	{
		m_delete = Atom("WM_DELETE_WINDOW");
		const QByteArray name = title.toUtf8();
		xcb_change_property(m_connection, XCB_PROP_MODE_REPLACE, m_window, Atom("WM_PROTOCOLS"), XCB_ATOM_ATOM, 32, 1, &m_delete);
		xcb_change_property(m_connection, XCB_PROP_MODE_REPLACE, m_window, Atom("_NET_WM_NAME"), Atom("UTF8_STRING"), 8, static_cast<uint32_t>(name.size()), name.constData());
		xcb_change_property(m_connection, XCB_PROP_MODE_REPLACE, m_window, Atom("WM_WINDOW_ROLE"), XCB_ATOM_STRING, 8, 13, "plugin-editor");  // See PluginParentWindow
		xcb_change_property(m_connection, XCB_PROP_MODE_REPLACE, m_window, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, 28, "openmpt-linux\0openmpt-linux\0");
	}
	// Window managers tell windows of programs where they are on the screen. Wine needs that for the mouse, and
	// yabridge passes it on if the window that contains the plugin hears about it.
	void Announce()
	{
		if(!m_embedded)
			return;
		xcb_get_geometry_reply_t *size = xcb_get_geometry_reply(m_connection, xcb_get_geometry(m_connection, m_window), nullptr);
		xcb_translate_coordinates_reply_t *pos = xcb_translate_coordinates_reply(m_connection, xcb_translate_coordinates(m_connection, m_window, m_root, 0, 0), nullptr);
		if(size && pos)
		{
			xcb_configure_notify_event_t event{};
			event.response_type = XCB_CONFIGURE_NOTIFY;
			event.event = event.window = m_window;
			event.x = pos->dst_x;
			event.y = pos->dst_y;
			event.width = size->width;
			event.height = size->height;
			char bytes[32]{};
			memcpy(bytes, &event, sizeof(event));
			xcb_send_event(m_connection, 0, m_window, XCB_EVENT_MASK_STRUCTURE_NOTIFY, bytes);
			xcb_flush(m_connection);
		}
		free(size);
		free(pos);
	}
	xcb_atom_t Atom(const char *name)
	{
		xcb_intern_atom_reply_t *reply = xcb_intern_atom_reply(m_connection, xcb_intern_atom(m_connection, 0, static_cast<uint16_t>(strlen(name)), name), nullptr);
		const xcb_atom_t atom = reply ? reply->atom : 0;
		free(reply);
		return atom;
	}
	void Read(QSocketNotifier *notifier)
	{
		bool close = false, moved = false;
		while(xcb_generic_event_t *event = xcb_poll_for_event(m_connection))
		{
			const int type = event->response_type & 0x7F;
			moved |= type == XCB_CONFIGURE_NOTIFY && reinterpret_cast<xcb_configure_notify_event_t *>(event)->window != m_window;
			if(type == XCB_CLIENT_MESSAGE)
				close |= reinterpret_cast<xcb_client_message_event_t *>(event)->data.data32[0] == m_delete;
			free(event);
		}
		if(xcb_connection_has_error(m_connection))
			notifier->setEnabled(false);
		if(moved)
			Announce();
		if(close)
			::PostMessage(ToHandle(m_area->window()), WM_CLOSE, 0, 0);
	}

	QWidget *const m_area;
	xcb_connection_t *m_connection = nullptr;
	xcb_atom_t m_delete = 0;
	xcb_window_t m_root = 0;
};
}  // namespace

bool CanShowPluginWindow()
{
	if(IsX11())
		return true;
	if(!IsWayland())
		return false;
	xcb_connection_t *connection = xcb_connect(nullptr, nullptr);
	const bool ok = !xcb_connection_has_error(connection);
	xcb_disconnect(connection);
	return ok;
}

void *PluginParentWindow(HWND hwnd, const CString &title)
{
	QWidget *area = ToWidget(hwnd);
	xcb_window_t parent = 0;
	if(IsX11())
	{
		area->window()->setWindowRole("plugin-editor");  // yabridge looks for the window with a role to follow its position
		area->setAttribute(Qt::WA_NativeWindow);
		if(auto scrollArea = qobject_cast<QAbstractScrollArea *>(area))
			scrollArea->viewport()->hide();  // Would be drawn above the plugin
		parent = static_cast<xcb_window_t>(area->winId());
		QGuiApplication::sync();  // The new window has its own connection
	}
	return reinterpret_cast<void *>(static_cast<uintptr_t>((new XWindow{area, QString::fromWCharArray(title), parent})->m_window));
}

// Plugins measure their windows in pixels of the screen
CSize PluginAreaSize(HWND hwnd, int width, int height)
{
	QWidget *area = ToWidget(hwnd);
	for(QObject *child : area->children())
	{
		if(auto window = dynamic_cast<XWindow *>(child))
		{
			window->Resize(width, height);
			if(!window->m_embedded)
				return {std::clamp(width, 300, 500), 0};  // Only the menu
		}
	}
	const double scale = area->devicePixelRatioF();
	return {static_cast<int>(std::ceil(width / scale)), static_cast<int>(std::ceil(height / scale))};
}

#endif  // __ANDROID__

OPENMPT_NAMESPACE_END
