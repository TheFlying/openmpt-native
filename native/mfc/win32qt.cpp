// The Win32 interface on top of Qt: windows, messages, input, menus, clipboard, resources, .ini files, files.

#include "mfcqt.h"

#include <set>
#include <QApplication>
#include <QClipboard>
#include <QCollator>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLocale>
#include <QMainWindow>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStatusBar>
#include <QStyle>
#include <QThread>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <cstdio>
#include <locale.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/poll.h>
#include <sys/resource.h>
#include <sys/sysinfo.h>
#include <unistd.h>

int CopyOut(const std::wstring &str, TCHAR *buffer, int size)
{
	if(size <= 0 || !buffer)
		return 0;
	const size_t length = std::min(str.size(), static_cast<size_t>(size - 1));
	std::copy_n(str.data(), length, buffer);
	buffer[length] = 0;
	return static_cast<int>(length);
}

static QString FromWide(const TCHAR *s) { return s ? QString::fromWCharArray(s) : QString{}; }

// Original code uses backslashes in its own relative paths
static QString NativePath(const char *path) { return QString::fromLocal8Bit(path).replace('\\', '/'); }

static HWND g_capture = nullptr;
static HWND g_cursorWindow = nullptr;
static HOOKPROC g_focusHook = nullptr;

////////////////////////////////////////////////////////////////////////////////
// Messages

LRESULT SendMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	ControlHost *host = ControlHost::Of(hwnd);
	return host ? host->Dispatch(message, wParam, lParam) : 0;
}

BOOL PostMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	// May be called by any thread
	return QMetaObject::invokeMethod(qApp, [=] {
		if(ControlHost *host = ControlHost::Of(hwnd))
			host->DispatchEvent(message, wParam, lParam);
	}, Qt::QueuedConnection);
}

BOOL SendNotifyMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	if(QThread::currentThread() != qApp->thread())
		return PostMessage(hwnd, message, wParam, lParam);
	SendMessage(hwnd, message, wParam, lParam);
	return TRUE;
}

BOOL PeekMessage(MSG *, HWND, UINT, UINT, UINT) { return FALSE; }
BOOL TranslateMessage(const MSG *) { return FALSE; }
LRESULT DispatchMessage(const MSG *msg) { return SendMessage(msg->hwnd, msg->message, msg->wParam, msg->lParam); }
static LPARAM g_extraInfo = 0;
LPARAM GetMessageExtraInfo() { return g_extraInfo; }
LPARAM SetMessageExtraInfo(LPARAM info) { return std::exchange(g_extraInfo, info); }
DWORD GetMessagePos() { const QPoint p = QCursor::pos(); return static_cast<DWORD>(MAKELONG(p.x(), p.y())); }
LONG GetMessageTime() { return static_cast<LONG>(GetTickCount()); }

////////////////////////////////////////////////////////////////////////////////
// Windows

static QWidget *Widget(HWND hwnd)
{
	ControlHost *host = ControlHost::Of(hwnd);
	return host ? host->m_widget : nullptr;
}

// Client area. Only windows that are drawn by the original code have scroll bars or the like.
static QWidget *Client(HWND hwnd)
{
	QWidget *widget = Widget(hwnd);
	if(auto custom = dynamic_cast<MfcWidget *>(widget))
		return custom->viewport();
	if(auto dialog = dynamic_cast<NativeDialog *>(widget))
		return dialog->m_client;
	return widget;
}

HWND WindowFromPoint(POINT pt)
{
	ControlHost *host = ControlHost::Nearest(QApplication::widgetAt(pt.x, pt.y));
	return host ? host->Handle() : nullptr;
}
BOOL IsWindow(HWND hwnd) { return Widget(hwnd) != nullptr; }
BOOL IsWindowVisible(HWND hwnd) { const QWidget *w = Widget(hwnd); return w && w->isVisible(); }
BOOL IsWindowEnabled(HWND hwnd) { const QWidget *w = Widget(hwnd); return w && w->isEnabled(); }
BOOL IsChild(HWND parent, HWND child) { const QWidget *p = Widget(parent), *c = Widget(child); return p && c && p != c && p->isAncestorOf(c); }

static QWidget *Outer(QWidget *widget)
{
	auto sub = widget ? qobject_cast<QMdiSubWindow *>(widget->parentWidget()) : nullptr;
	return sub ? sub : widget;
}

BOOL IsIconic(HWND hwnd) { const QWidget *w = Outer(Widget(hwnd)); return w && w->isMinimized(); }
BOOL IsZoomed(HWND hwnd) { const QWidget *w = Outer(Widget(hwnd)); return w && w->isMaximized(); }

HWND GetParent(HWND hwnd)
{
	const QWidget *w = Widget(hwnd);
	for(QWidget *p = w ? w->parentWidget() : nullptr; p; p = p->parentWidget())
	{
		if(ControlHost::Of(p))
			return ToHandle(p);
	}
	return nullptr;
}

HWND GetFocus()
{
	ControlHost *host = ControlHost::Nearest(QApplication::focusWidget());
	return host ? host->Handle() : nullptr;
}

HWND SetFocus(HWND hwnd)
{
	const HWND old = GetFocus();
	if(QWidget *w = Widget(hwnd))
		w->setFocus(Qt::OtherFocusReason);
	return old;
}

HWND GetActiveWindow()
{
	QWidget *w = QApplication::activeWindow();
	return w && ControlHost::Of(w) ? ToHandle(w) : nullptr;
}
HWND GetForegroundWindow() { return GetActiveWindow(); }

// While a mouse button is pressed, Qt delivers all mouse events to the same window anyway
HWND GetCapture() { return g_capture; }
HWND SetCapture(HWND hwnd) { return std::exchange(g_capture, hwnd); }
BOOL ReleaseCapture() { g_capture = nullptr; return TRUE; }

HWND GetWindow(HWND hwnd, UINT cmd)
{
	ControlHost *host = ControlHost::Of(hwnd);
	if(!host)
		return nullptr;
	if(cmd == GW_CHILD)
	{
		const auto children = host->Children();
		return children.empty() ? nullptr : children.front()->Handle();
	}
	if(cmd == GW_OWNER)
		return nullptr;
	ControlHost *parent = ControlHost::Of(GetParent(hwnd));
	if(!parent)
		return nullptr;
	const auto siblings = parent->Children();
	const auto it = std::find(siblings.begin(), siblings.end(), host);
	switch(cmd)
	{
	case GW_HWNDFIRST: return siblings.front()->Handle();
	case GW_HWNDLAST: return siblings.back()->Handle();
	case GW_HWNDNEXT: return it != siblings.end() && it + 1 != siblings.end() ? (*(it + 1))->Handle() : nullptr;
	case GW_HWNDPREV: return it != siblings.begin() ? (*(it - 1))->Handle() : nullptr;
	default: return nullptr;
	}
}

HWND GetDlgItem(HWND hwnd, int id)
{
	QWidget *w = Widget(hwnd);
	ControlHost *host = w ? ControlHost::Find(w, id) : nullptr;
	return host ? host->Handle() : nullptr;
}
int GetDlgCtrlID(HWND hwnd) { ControlHost *host = ControlHost::Of(hwnd); return host ? host->m_id : 0; }

HWND GetNextDlgTabItem(HWND dialog, HWND ctrl, BOOL previous)
{
	ControlHost *host = ControlHost::Of(dialog);
	if(!host)
		return nullptr;
	std::vector<ControlHost *> stops;
	for(ControlHost *child : host->Children())
	{
		if((child->m_style & WS_TABSTOP) && child->m_widget->isVisible() && child->m_widget->isEnabled())
			stops.push_back(child);
	}
	if(stops.empty())
		return ctrl;
	const auto it = std::find_if(stops.begin(), stops.end(), [ctrl](ControlHost *c) { return c->Handle() == ctrl; });
	const size_t n = stops.size(), i = static_cast<size_t>(it - stops.begin());
	return stops[(it == stops.end()) ? (previous ? n - 1 : 0) : (i + (previous ? n - 1 : 1)) % n]->Handle();
}

BOOL ShowWindow(HWND hwnd, int cmd)
{
	QWidget *w = Outer(Widget(hwnd));
	if(!w)
		return FALSE;
	const bool wasVisible = w->isVisible();
	switch(cmd)
	{
	case SW_HIDE: w->hide(); break;
	case SW_SHOWMAXIMIZED: w->showMaximized(); break;
	case SW_MINIMIZE: case SW_SHOWMINIMIZED: w->showMinimized(); break;
	case SW_RESTORE: case SW_SHOWNORMAL: w->showNormal(); break;
	default: w->show(); break;
	}
	return wasVisible;
}

BOOL EnumChildWindows(HWND parent, BOOL (*proc)(HWND, LPARAM), LPARAM param)
{
	ControlHost *host = ControlHost::Of(parent);
	if(!host)
		return FALSE;
	for(ControlHost *child : host->Children())
	{
		const HWND hwnd = child->Handle();
		if(!proc(hwnd, param))
			return FALSE;
		if(IsWindow(hwnd) && !EnumChildWindows(hwnd, proc, param))
			return FALSE;
	}
	return TRUE;
}
BOOL EnableWindow(HWND hwnd, BOOL enable)
{
	QWidget *w = Widget(hwnd);
	if(!w)
		return FALSE;
	const bool wasDisabled = !w->isEnabled();
	w->setEnabled(enable);
	return wasDisabled;
}

BOOL DestroyWindow(HWND hwnd)
{
	ControlHost *host = ControlHost::Of(hwnd);
	if(!host)
		return FALSE;
	QWidget *widget = Outer(host->m_widget);
	if(auto sub = qobject_cast<QMdiSubWindow *>(widget); sub && sub->mdiArea() && sub->mdiArea()->currentSubWindow() == sub)
		host->Dispatch(WM_MDIACTIVATE, reinterpret_cast<WPARAM>(hwnd), 0);
	const std::function<void(ControlHost *)> announce = [&](ControlHost *h) { h->Dispatch(WM_DESTROY); for(ControlHost *c : h->Children()) announce(c); };
	const std::function<void(ControlHost *)> detach = [&](ControlHost *h) { for(ControlHost *c : h->Children()) detach(c); h->Detach(); };
	// The window loses the focus while everything in it still exists
	if(QWidget *focus = QApplication::focusWidget(); focus && (focus == widget || widget->isAncestorOf(focus)))
		focus->clearFocus();
	announce(host);
	host->Dispatch(WM_NCDESTROY);
	widget->hide();
	detach(host);
	if(auto sub = qobject_cast<QMdiSubWindow *>(widget))
		sub->mdiArea()->removeSubWindow(sub);
	widget->deleteLater();  // Its event handlers may still be running
	return TRUE;
}

BOOL SetWindowPos(HWND hwnd, HWND after, int x, int y, int cx, int cy, UINT flags)
{
	QWidget *w = Outer(Widget(hwnd));
	if(!w)
		return FALSE;
	QRect r = w->geometry();
	if(!(flags & SWP_NOSIZE))
		r.setSize({cx, cy});
	if(!(flags & SWP_NOMOVE))
		r.moveTo(x, y);
	if((flags & (SWP_NOSIZE | SWP_NOMOVE)) != (SWP_NOSIZE | SWP_NOMOVE))
	{
		// Only the user cannot change the size of such dialogs
		if(!(flags & SWP_NOSIZE) && w->isWindow() && w->minimumSize() == w->maximumSize())
			w->setFixedSize(r.size());
		w->setGeometry(r);
	}
	if(auto own = dynamic_cast<MfcWidget *>(w); own && (flags & SWP_FRAMECHANGED))
		own->UpdateFrame();
	if(!(flags & SWP_NOZORDER))
	{
		if(after == HWND_BOTTOM)
			w->lower();
		else
			w->raise();
	}
	if(flags & SWP_HIDEWINDOW)
		w->hide();
	if(flags & SWP_SHOWWINDOW)
		w->show();
	return TRUE;
}
BOOL MoveWindow(HWND hwnd, int x, int y, int cx, int cy, BOOL) { return SetWindowPos(hwnd, nullptr, x, y, cx, cy, SWP_NOZORDER | SWP_NOACTIVATE); }
HANDLE BeginDeferWindowPos(int) { return reinterpret_cast<HANDLE>(1); }
HANDLE DeferWindowPos(HANDLE info, HWND hwnd, HWND after, int x, int y, int cx, int cy, UINT flags) { SetWindowPos(hwnd, after, x, y, cx, cy, flags); return info; }
BOOL EndDeferWindowPos(HANDLE) { return TRUE; }

BOOL GetClientRect(HWND hwnd, RECT *rect)
{
	const QWidget *w = Client(hwnd);
	*rect = w ? RECT{0, 0, w->width(), w->height()} : RECT{};
	return w != nullptr;
}

BOOL GetWindowRect(HWND hwnd, RECT *rect)
{
	const QWidget *w = Outer(Widget(hwnd));
	if(!w)
	{
		*rect = {};
		return FALSE;
	}
	const QPoint p = w->mapToGlobal(QPoint{0, 0});
	*rect = {p.x(), p.y(), p.x() + w->width(), p.y() + w->height()};
	return TRUE;
}

HWND GetDesktopWindow() { return nullptr; }
HWND SetParent(HWND hwnd, HWND parent)
{
	const HWND old = GetParent(hwnd);
	if(QWidget *w = Widget(hwnd))
		w->setParent(Widget(parent));
	return old;
}
BOOL GetComboBoxInfo(HWND hwnd, COMBOBOXINFO *info) { info->hwndCombo = info->hwndItem = hwnd; info->hwndList = nullptr; return IsWindow(hwnd); }

BOOL GetWindowPlacement(HWND hwnd, WINDOWPLACEMENT *p)
{
	const QWidget *w = Outer(Widget(hwnd));
	if(!w)
		return FALSE;
	const QRect r = w->normalGeometry();
	p->flags = 0;
	p->showCmd = w->isMaximized() ? SW_SHOWMAXIMIZED : w->isMinimized() ? SW_SHOWMINIMIZED : SW_SHOWNORMAL;
	p->ptMinPosition = p->ptMaxPosition = {-1, -1};
	p->rcNormalPosition = {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
	return TRUE;
}
BOOL SetWindowPlacement(HWND hwnd, const WINDOWPLACEMENT *p)
{
	const RECT &r = p->rcNormalPosition;
	if(!IsRectEmpty(&r))
		SetWindowPos(hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
	ShowWindow(hwnd, static_cast<int>(p->showCmd));
	return IsWindow(hwnd);
}
BOOL AdjustWindowRectEx(RECT *, DWORD, BOOL, DWORD) { return TRUE; }

BOOL ClientToScreen(HWND hwnd, POINT *pt)
{
	if(const QWidget *w = Client(hwnd))
	{
		const QPoint p = w->mapToGlobal(QPoint{pt->x, pt->y});
		*pt = {p.x(), p.y()};
	}
	return TRUE;
}
BOOL ScreenToClient(HWND hwnd, POINT *pt)
{
	if(const QWidget *w = Client(hwnd))
	{
		const QPoint p = w->mapFromGlobal(QPoint{pt->x, pt->y});
		*pt = {p.x(), p.y()};
	}
	return TRUE;
}
int MapWindowPoints(HWND from, HWND to, POINT *points, UINT count)
{
	for(UINT i = 0; i < count; i++)
	{
		ClientToScreen(from, &points[i]);
		ScreenToClient(to, &points[i]);
	}
	return 0;
}

// Fields whose class chooses their colours
static void ApplyControlColors(ControlHost *host)
{
	auto edit = host && host->m_wnd ? qobject_cast<QLineEdit *>(host->m_widget) : nullptr;
	if(!edit)
		return;
	QImage nothing{1, 1, QImage::Format_ARGB32};
	DeviceContext context;
	context.target = &nothing;
	CDC dc;
	dc.Attach(&context);
	LRESULT brush = 0;
	const bool found = host->m_wnd->FindHandler(AFX_MSGMAP_ENTRY::Message, WM_CTLCOLOR_REFLECT, 0, 0, reinterpret_cast<WPARAM>(&dc), 0, brush, true);
	dc.Detach();
	if(!found || !brush)
		return;
	const auto name = [](COLORREF c) { return QColor{GetRValue(c), GetGValue(c), GetBValue(c)}.name(); };
	const QString style = QStringLiteral("QLineEdit { color: %1; background: %2; }").arg(name(context.s.text), name(context.s.background));
	if(edit->styleSheet() != style)
		edit->setStyleSheet(style);
}
BOOL InvalidateRect(HWND hwnd, const RECT *rect, BOOL erase)
{
	QWidget *w = Widget(hwnd);
	if(auto custom = dynamic_cast<MfcWidget *>(w))
	{
		custom->m_erase |= (erase != FALSE);
		custom->InvalidateArea(rect ? QRect{rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top} : custom->viewport()->rect());
	} else if(w)
	{
		ApplyControlColors(ControlHost::Of(w));
		w->update();
	}
	return w != nullptr;
}
BOOL UpdateWindow(HWND hwnd)
{
	if(auto custom = dynamic_cast<MfcWidget *>(Widget(hwnd)))
		custom->PaintNow();
	return TRUE;
}

int GetWindowText(HWND hwnd, TCHAR *buffer, int size)
{
	ControlHost *host = ControlHost::Of(hwnd);
	return CopyOut(host ? host->Text().toStdWString() : std::wstring{}, buffer, size);
}
BOOL SetWindowText(HWND hwnd, const TCHAR *text)
{
	if(ControlHost *host = ControlHost::Of(hwnd))
		host->SetText(FromWide(text));
	return TRUE;
}
BOOL SetWindowText(HWND hwnd, const char *path) { return SetWindowText(hwnd, QString::fromLocal8Bit(path).toStdWString().c_str()); }
int GetClassName(HWND hwnd, TCHAR *buffer, int size) { ControlHost *host = ControlHost::Of(hwnd); return CopyOut(host ? host->m_className : L"", buffer, size); }

LONG_PTR GetWindowLongPtr(HWND hwnd, int index)
{
	ControlHost *host = ControlHost::Of(hwnd);
	if(!host)
		return 0;
	switch(index)
	{
	case GWL_STYLE:
		return static_cast<LONG_PTR>((host->m_style & ~static_cast<DWORD>(WS_VISIBLE | WS_DISABLED)) | (host->m_widget->isHidden() ? 0u : WS_VISIBLE) | (host->m_widget->isEnabled() ? 0u : WS_DISABLED) | (IsZoomed(hwnd) ? WS_MAXIMIZE : 0u));
	case GWL_EXSTYLE: return host->m_exStyle;
	case GWLP_USERDATA: return host->m_userData;
	default: return 0;
	}
}
LONG_PTR SetWindowLongPtr(HWND hwnd, int index, LONG_PTR value)
{
	const LONG_PTR old = GetWindowLongPtr(hwnd, index);
	if(ControlHost *host = ControlHost::Of(hwnd))
	{
		if(index == GWL_STYLE)
			host->m_style = static_cast<DWORD>(value);
		else if(index == GWL_EXSTYLE)
		{
			host->m_exStyle = static_cast<DWORD>(value);
			if((value ^ old) & WS_EX_ACCEPTFILES)
				host->Wnd()->DragAcceptFiles((value & WS_EX_ACCEPTFILES) != 0);
		}
		else if(index == GWLP_USERDATA)
			host->m_userData = value;
	}
	return old;
}

UINT_PTR SetTimer(HWND hwnd, UINT_PTR id, UINT elapse, TIMERPROC proc)
{
	ControlHost *host = ControlHost::Of(hwnd);
	if(!host)
		return 0;
	QTimer *&timer = host->m_timers[id];
	if(!timer)
		timer = new QTimer{host};
	timer->disconnect();
	timer->setTimerType(Qt::PreciseTimer);
	QObject::connect(timer, &QTimer::timeout, host, [=] {
		if(proc)
			FromQt([=] { proc(hwnd, WM_TIMER, id, GetTickCount()); });
		else
			host->DispatchEvent(WM_TIMER, id);
	});
	timer->start(static_cast<int>(elapse));
	return id;
}
BOOL KillTimer(HWND hwnd, UINT_PTR id)
{
	ControlHost *host = ControlHost::Of(hwnd);
	const auto it = host ? host->m_timers.find(id) : decltype(host->m_timers.end()){};
	if(!host || it == host->m_timers.end())
		return FALSE;
	it->second->stop();
	it->second->deleteLater();
	host->m_timers.erase(it);
	return TRUE;
}
int GetScrollPos(HWND hwnd, int bar)
{
	auto custom = dynamic_cast<MfcWidget *>(Widget(hwnd));
	return custom ? (bar == SB_VERT ? custom->verticalScrollBar() : custom->horizontalScrollBar())->value() : 0;
}

////////////////////////////////////////////////////////////////////////////////
// Keyboard. Virtual key codes and scan codes of the American PC keyboard; letters follow the keyboard layout.

static BYTE g_keys[256];

static UINT ScanToVK(UINT scan)
{
	static constexpr BYTE normal[] = {0, VK_ESCAPE, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', VK_OEM_MINUS, VK_OEM_PLUS, VK_BACK, VK_TAB,
		'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', VK_OEM_4, VK_OEM_6, VK_RETURN, VK_LCONTROL, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', VK_OEM_1, VK_OEM_7, VK_OEM_3,
		VK_LSHIFT, VK_OEM_5, 'Z', 'X', 'C', 'V', 'B', 'N', 'M', VK_OEM_COMMA, VK_OEM_PERIOD, VK_OEM_2, VK_RSHIFT, VK_MULTIPLY, VK_LMENU, VK_SPACE, VK_CAPITAL,
		VK_F1, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_NUMLOCK, VK_SCROLL,
		VK_NUMPAD7, VK_NUMPAD8, VK_NUMPAD9, VK_SUBTRACT, VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, VK_ADD, VK_NUMPAD1, VK_NUMPAD2, VK_NUMPAD3, VK_NUMPAD0, VK_DECIMAL, 0, 0, VK_OEM_102, VK_F11, VK_F12};
	switch(scan)
	{
	case 0x11C: return VK_RETURN;
	case 0x11D: return VK_RCONTROL;
	case 0x135: return VK_DIVIDE;
	case 0x138: return VK_RMENU;
	case 0x147: return VK_HOME;
	case 0x148: return VK_UP;
	case 0x149: return VK_PRIOR;
	case 0x14B: return VK_LEFT;
	case 0x14D: return VK_RIGHT;
	case 0x14F: return VK_END;
	case 0x150: return VK_DOWN;
	case 0x151: return VK_NEXT;
	case 0x152: return VK_INSERT;
	case 0x153: return VK_DELETE;
	case 0x15B: return VK_LWIN;
	case 0x15C: return VK_RWIN;
	case 0x15D: return VK_APPS;
	}
	return scan < std::size(normal) ? normal[scan] : 0;
}

static UINT VKToScan(UINT vk)
{
	if(vk == VK_SHIFT) vk = VK_LSHIFT;
	if(vk == VK_CONTROL) vk = VK_LCONTROL;
	if(vk == VK_MENU) vk = VK_LMENU;
	for(UINT scan = 1; vk && scan < 0x160; scan++)
	{
		if(ScanToVK(scan) == vk)
			return scan;
	}
	return 0;
}

static UINT EvdevToScan(UINT code)
{
	static constexpr WORD extended[] = {0x11C, 0x11D, 0x135, 0, 0x138, 0, 0x147, 0x148, 0x149, 0x14B, 0x14D, 0x14F, 0x150, 0x151, 0x152, 0x153};
	if(code <= 88)
		return code;
	if(code >= 96 && code < 96 + std::size(extended))
		return extended[code - 96];
	return code >= 125 && code <= 127 ? 0x15B + code - 125 : 0;
}

static constexpr struct { UINT vk; char normal, shifted; } g_symbolKeys[] = {
	{'1', '1', '!'}, {'2', '2', '@'}, {'3', '3', '#'}, {'4', '4', '$'}, {'5', '5', '%'}, {'6', '6', '^'}, {'7', '7', '&'}, {'8', '8', '*'}, {'9', '9', '('}, {'0', '0', ')'},
	{VK_OEM_MINUS, '-', '_'}, {VK_OEM_PLUS, '=', '+'}, {VK_OEM_4, '[', '{'}, {VK_OEM_6, ']', '}'}, {VK_OEM_1, ';', ':'}, {VK_OEM_7, '\'', '"'}, {VK_OEM_3, '`', '~'},
	{VK_OEM_5, '\\', '|'}, {VK_OEM_COMMA, ',', '<'}, {VK_OEM_PERIOD, '.', '>'}, {VK_OEM_2, '/', '?'}, {VK_SPACE, ' ', ' '}};

static constexpr struct { int key; UINT vk; const wchar_t *name; } g_namedKeys[] = {
	{Qt::Key_Escape, VK_ESCAPE, L"Esc"}, {Qt::Key_Backspace, VK_BACK, L"Backspace"}, {Qt::Key_Tab, VK_TAB, L"Tab"}, {Qt::Key_Backtab, VK_TAB, L"Tab"}, {Qt::Key_Return, VK_RETURN, L"Enter"},
	{Qt::Key_Enter, VK_RETURN, L"Enter"}, {Qt::Key_Space, VK_SPACE, L"Space"}, {Qt::Key_PageUp, VK_PRIOR, L"Page Up"}, {Qt::Key_PageDown, VK_NEXT, L"Page Down"}, {Qt::Key_End, VK_END, L"End"},
	{Qt::Key_Home, VK_HOME, L"Home"}, {Qt::Key_Left, VK_LEFT, L"Left"}, {Qt::Key_Up, VK_UP, L"Up"}, {Qt::Key_Right, VK_RIGHT, L"Right"}, {Qt::Key_Down, VK_DOWN, L"Down"},
	{Qt::Key_Insert, VK_INSERT, L"Insert"}, {Qt::Key_Delete, VK_DELETE, L"Delete"}, {Qt::Key_Shift, VK_LSHIFT, L"Shift"}, {Qt::Key_Control, VK_LCONTROL, L"Ctrl"}, {Qt::Key_Alt, VK_LMENU, L"Alt"},
	{Qt::Key_AltGr, VK_RMENU, L"Right Alt"}, {Qt::Key_Meta, VK_LWIN, L"Left Windows"}, {Qt::Key_Menu, VK_APPS, L"Application"}, {Qt::Key_CapsLock, VK_CAPITAL, L"Caps Lock"},
	{Qt::Key_NumLock, VK_NUMLOCK, L"Num Lock"}, {Qt::Key_ScrollLock, VK_SCROLL, L"Scroll Lock"}, {Qt::Key_Pause, VK_PAUSE, L"Pause"}, {Qt::Key_Print, VK_SNAPSHOT, L"Print Screen"}, {Qt::Key_Clear, VK_CLEAR, L"Num 5"}};

static UINT QtKeyToVK(const QKeyEvent &event, UINT scan)
{
	const int key = event.key();
	if(key >= Qt::Key_A && key <= Qt::Key_Z)
		return static_cast<UINT>('A' + key - Qt::Key_A);
	const bool numpad = scan >= 71 && scan <= 83 && scan != 74 && scan != 78;
	if(scan && !(numpad && !(event.modifiers() & Qt::KeypadModifier && key >= Qt::Key_0 && key <= Qt::Key_9) && key != Qt::Key_Period && key != Qt::Key_Comma))
	{
		if(const UINT vk = ScanToVK(scan))
			return vk;
	}
	if(event.modifiers() & Qt::KeypadModifier)
	{
		if(key >= Qt::Key_0 && key <= Qt::Key_9) return static_cast<UINT>(VK_NUMPAD0 + key - Qt::Key_0);
		if(key == Qt::Key_Plus) return VK_ADD;
		if(key == Qt::Key_Minus) return VK_SUBTRACT;
		if(key == Qt::Key_Asterisk) return VK_MULTIPLY;
		if(key == Qt::Key_Slash) return VK_DIVIDE;
	}
	if(key >= Qt::Key_F1 && key <= Qt::Key_F24)
		return static_cast<UINT>(VK_F1 + key - Qt::Key_F1);
	for(const auto &k : g_namedKeys)
	{
		if(k.key == key)
			return k.vk;
	}
	for(const auto &k : g_symbolKeys)
	{
		if(key == k.normal || key == k.shifted)
			return k.vk;
	}
	return 0;
}

static void SetKey(UINT vk, bool down)
{
	const auto set = [](UINT k, bool d) { g_keys[k] = static_cast<BYTE>(d ? 0x80 : 0); };
	set(vk, down);
	set(VK_SHIFT, (g_keys[VK_LSHIFT] | g_keys[VK_RSHIFT]) != 0);
	set(VK_CONTROL, (g_keys[VK_LCONTROL] | g_keys[VK_RCONTROL]) != 0);
	set(VK_MENU, (g_keys[VK_LMENU] | g_keys[VK_RMENU]) != 0);
}

// Key events may have gone to other programs
static void SyncModifiers(Qt::KeyboardModifiers modifiers)
{
	for(const auto &[flag, left, right] : {std::tuple{Qt::ShiftModifier, VK_LSHIFT, VK_RSHIFT}, {Qt::ControlModifier, VK_LCONTROL, VK_RCONTROL}, {Qt::AltModifier, VK_LMENU, VK_RMENU}})
	{
		const bool down = modifiers & flag;
		if(!down)
		{
			SetKey(static_cast<UINT>(left), false);
			if(right != VK_RMENU)
				SetKey(static_cast<UINT>(right), false);
		} else if(!g_keys[left] && !g_keys[right])
			SetKey(static_cast<UINT>(left), true);
	}
}

SHORT GetKeyState(int vk) { return static_cast<SHORT>((g_keys[vk & 0xFF] & 0x80) ? 0x8000 : 0); }
SHORT GetAsyncKeyState(int vk)
{
	const auto buttons = QGuiApplication::mouseButtons();
	if((vk == VK_LBUTTON && (buttons & Qt::LeftButton)) || (vk == VK_RBUTTON && (buttons & Qt::RightButton)) || (vk == VK_MBUTTON && (buttons & Qt::MiddleButton)))
		return static_cast<SHORT>(0x8000);
	return GetKeyState(vk);
}
BOOL GetKeyboardState(BYTE *state) { std::copy_n(g_keys, 256, state); return TRUE; }
HKL GetKeyboardLayout(DWORD) { return reinterpret_cast<HKL>(uintptr_t(0x04090409)); }
int GetKeyboardLayoutList(int count, HKL *list) { if(count > 0) list[0] = GetKeyboardLayout(0); return 1; }
UINT MapVirtualKey(UINT code, UINT type) { return MapVirtualKeyEx(code, type, nullptr); }
UINT MapVirtualKeyEx(UINT code, UINT type, HKL)
{
	const auto generic = [](UINT vk) -> UINT { return (vk == VK_LSHIFT || vk == VK_RSHIFT) ? VK_SHIFT : (vk == VK_LCONTROL || vk == VK_RCONTROL) ? VK_CONTROL : (vk == VK_LMENU || vk == VK_RMENU) ? VK_MENU : vk; };
	switch(type)
	{
	case MAPVK_VK_TO_VSC: return VKToScan(code) & 0xFF;
	case MAPVK_VSC_TO_VK: return generic(ScanToVK(code & 0xFF));
	case MAPVK_VSC_TO_VK_EX: return ScanToVK((code & 0xFF) | ((code >> 8) == 0xE0 ? 0x100 : 0));
	case MAPVK_VK_TO_CHAR:
		if(code >= 'A' && code <= 'Z')
			return code;
		for(const auto &k : g_symbolKeys)
		{
			if(k.vk == code)
				return static_cast<UINT>(k.normal);
		}
	}
	return 0;
}
static std::wstring KeyName(UINT vk)
{
	if(vk == VK_SHIFT) vk = VK_LSHIFT;
	if(vk == VK_CONTROL) vk = VK_LCONTROL;
	if(vk == VK_MENU) vk = VK_LMENU;
	if(vk == VK_RSHIFT) return L"Right Shift";
	if(vk == VK_RCONTROL) return L"Right Ctrl";
	if(vk >= VK_F1 && vk <= VK_F24) return L"F" + std::to_wstring(vk - VK_F1 + 1);
	if(vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return L"Num " + std::to_wstring(vk - VK_NUMPAD0);
	switch(vk)
	{
	case VK_MULTIPLY: return L"Num *";
	case VK_ADD: return L"Num +";
	case VK_SUBTRACT: return L"Num -";
	case VK_DECIMAL: return L"Num Del";
	case VK_DIVIDE: return L"Num /";
	}
	for(const auto &k : g_namedKeys)
	{
		if(k.vk == vk)
			return k.name;
	}
	const UINT c = MapVirtualKeyEx(vk, MAPVK_VK_TO_CHAR, nullptr);
	return c ? std::wstring(1, static_cast<wchar_t>(c)) : std::wstring{};
}
int GetKeyNameText(LONG lParam, TCHAR *buffer, int size) { return CopyOut(KeyName(ScanToVK(static_cast<UINT>((lParam >> 16) & 0x1FF))), buffer, size); }
CString CHotKeyCtrl::GetKeyName(UINT vk, BOOL) { return KeyName(vk).c_str(); }
int ToUnicodeEx(UINT vk, UINT, const BYTE *state, WCHAR *buffer, int size, UINT, HKL)
{
	const bool shift = state && (state[VK_SHIFT] & 0x80);
	wchar_t c = 0;
	if(vk >= 'A' && vk <= 'Z')
		c = static_cast<wchar_t>(shift ? vk : vk + 32);
	for(const auto &k : g_symbolKeys)
	{
		if(k.vk == vk)
			c = shift ? k.shifted : k.normal;
	}
	if(!c || size < 1)
		return 0;
	buffer[0] = c;
	return 1;
}
int ToUnicode(UINT vk, UINT scan, const BYTE *state, WCHAR *buffer, int size, UINT flags) { return ToUnicodeEx(vk, scan, state, buffer, size, flags, nullptr); }
SHORT VkKeyScan(WCHAR c) { return VkKeyScanEx(c, nullptr); }
SHORT VkKeyScanEx(WCHAR c, HKL)
{
	if(c >= 'a' && c <= 'z') return static_cast<SHORT>(c - 32);
	if(c >= 'A' && c <= 'Z') return static_cast<SHORT>(c | 0x100);
	for(const auto &k : g_symbolKeys)
	{
		if(c == static_cast<WCHAR>(k.normal)) return static_cast<SHORT>(k.vk);
		if(c == static_cast<WCHAR>(k.shifted)) return static_cast<SHORT>(k.vk | 0x100);
	}
	return -1;
}
UINT SendInput(UINT, INPUT *, int) { return 0; }

namespace
{
// Sees key events before Qt's own shortcuts, like PreTranslateMessage on Windows.
class Keyboard : public QObject
{
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *object, QEvent *event) override
	{
		const auto type = event->type();
		if(g_capture && (type == QEvent::MouseMove || type == QEvent::MouseButtonPress || type == QEvent::MouseButtonRelease || type == QEvent::MouseButtonDblClick) && Redirect(object, static_cast<QMouseEvent *>(event)))
			return true;
		if(type == QEvent::ApplicationDeactivate)
			std::fill(std::begin(g_keys), std::end(g_keys), BYTE(0));
		if(type == QEvent::MouseButtonPress || type == QEvent::MouseMove || type == QEvent::Wheel)
			SyncModifiers(static_cast<QInputEvent *>(event)->modifiers());
		if(type != QEvent::KeyPress && type != QEvent::KeyRelease && type != QEvent::ShortcutOverride)
			return false;
		auto widget = qobject_cast<QWidget *>(object);
		if(!widget || widget != QApplication::focusWidget() || QApplication::activePopupWidget())
			return false;
		ControlHost *host = ControlHost::Nearest(widget);
		auto &key = *static_cast<QKeyEvent *>(event);
		if(!host)
			return false;
		if(type == QEvent::KeyRelease && key.isAutoRepeat())
			return true;  // Windows only repeats the key press

		const UINT scan = key.nativeScanCode() > 8 ? EvdevToScan(key.nativeScanCode() - 8) : 0;
		UINT vk = QtKeyToVK(key, scan);
		if(!vk)
			return false;
		const bool down = type != QEvent::KeyRelease;
		const auto isModifier = [](UINT k) { return (k >= VK_LSHIFT && k <= VK_RMENU) || k == VK_SHIFT || k == VK_CONTROL || k == VK_MENU || k == VK_LWIN || k == VK_RWIN; };
		if(!isModifier(vk) && key.spontaneous())
			SyncModifiers(key.modifiers());  // They may have been pressed or released while another program had the focus
		// Qt announces a key press with a ShortcutOverride, which must not make the press itself look like a repetition
		const bool wasDown = (type == QEvent::KeyPress && m_done) ? m_wasDown : g_keys[vk] & 0x80;
		m_wasDown = wasDown;
		if(type != QEvent::KeyPress || !m_done)
			SetKey(vk, down);
		const UINT realScan = scan ? scan : VKToScan(vk);
		const bool alt = (g_keys[VK_MENU] & 0x80) && !(g_keys[VK_CONTROL] & 0x80);
		const bool system = alt || vk == VK_LMENU || vk == VK_F10;
		vk = (vk == VK_LSHIFT || vk == VK_RSHIFT) ? VK_SHIFT : (vk == VK_LCONTROL || vk == VK_RCONTROL) ? VK_CONTROL : (vk == VK_LMENU || vk == VK_RMENU) ? VK_MENU : vk;
		const UINT message = down ? (system ? WM_SYSKEYDOWN : WM_KEYDOWN) : (system ? WM_SYSKEYUP : WM_KEYUP);
		const LPARAM lParam = static_cast<LPARAM>(1u | (realScan << 16) | (alt ? 1u << 29 : 0u) | ((down ? wasDown : true) ? 1u << 30 : 0u) | (down ? 0u : 1u << 31));

		if(type == QEvent::ShortcutOverride)
		{
			m_done = true;
			m_consumed = host->PreTranslate(message, vk, lParam);
			if(m_consumed)
				event->accept();
			return m_consumed;
		}
		const QPointer<ControlHost> alive{host};
		const bool consumed = (down && m_done) ? m_consumed : host->PreTranslate(message, vk, lParam);
		if(down)
			m_done = false;
		if(consumed || !alive)
			return true;
		if(!dynamic_cast<MfcWidget *>(widget))
			return false;
		host->DispatchEvent(message, vk, lParam);
		if(down && alive && !system && !(key.modifiers() & Qt::ControlModifier))
		{
			for(const char32_t c : key.text().toStdU32String())
				if(alive && !host->PreTranslate(WM_CHAR, c, lParam) && alive)
					host->DispatchEvent(WM_CHAR, c, lParam);
		}
		return true;
	}

private:
	// A window with SetCapture receives all messages of the mouse, wherever it is
	static bool Redirect(QObject *object, QMouseEvent *event)
	{
		auto target = dynamic_cast<MfcWidget *>(Widget(g_capture));
		if(!target || !target->isVisible())
		{
			g_capture = nullptr;
			return false;
		}
		auto widget = qobject_cast<QWidget *>(object);
		if(!widget || widget == target->viewport() || QApplication::activePopupWidget() || widget->window() != target->window())
			return false;
		QMouseEvent copy{event->type(), target->viewport()->mapFromGlobal(event->globalPosition()), event->globalPosition(), event->button(), event->buttons(), event->modifiers(), event->pointingDevice()};
		QCoreApplication::sendEvent(target->viewport(), &copy);
		return true;
	}
	bool m_done = false, m_consumed = false, m_wasDown = false;
};
}  // namespace

void InstallKeyboard()
{
	qApp->installEventFilter(new Keyboard{qApp});
	QObject::connect(qApp, &QApplication::focusChanged, qApp, [](QWidget *old, QWidget *now) {
		ControlHost *from = ControlHost::Nearest(old), *to = ControlHost::Nearest(now);
		if(from == to)
			return;
		if(g_focusHook)
			FromQt([&] { g_focusHook(HCBT_SETFOCUS, reinterpret_cast<WPARAM>(to ? to->Handle() : nullptr), reinterpret_cast<LPARAM>(from ? from->Handle() : nullptr)); });
		const QPointer<ControlHost> target{to};
		const HWND fromHandle = from ? from->Handle() : nullptr;
		if(from)
			from->DispatchEvent(WM_KILLFOCUS, reinterpret_cast<WPARAM>(to ? to->Handle() : nullptr));
		if(target)
			target->DispatchEvent(WM_SETFOCUS, reinterpret_cast<WPARAM>(fromHandle));
	});
}

HHOOK SetWindowsHookEx(int type, HOOKPROC proc, HINSTANCE, DWORD)
{
	if(type != WH_CBT)
		return nullptr;
	g_focusHook = proc;
	return reinterpret_cast<HHOOK>(&g_focusHook);
}
BOOL UnhookWindowsHookEx(HHOOK) { g_focusHook = nullptr; return TRUE; }
LRESULT CallNextHookEx(HHOOK, int, WPARAM, LPARAM) { return 0; }

////////////////////////////////////////////////////////////////////////////////
// Mouse, cursors, icons

BOOL GetCursorPos(POINT *pt) { const QPoint p = QCursor::pos(); *pt = {p.x(), p.y()}; return TRUE; }
BOOL SetCursorPos(int x, int y) { QCursor::setPos(x, y); return TRUE; }
int ShowCursor(BOOL show)
{
	static int count = 0;
	count += show ? 1 : -1;
	if(count == -1 && !show)
		QApplication::setOverrideCursor(Qt::BlankCursor);
	else if(count == 0 && show)
		QApplication::restoreOverrideCursor();
	return count;
}

void SetCursorWindow(HWND hwnd) { g_cursorWindow = hwnd; }
HCURSOR SetCursor(HCURSOR cursor)
{
	static HCURSOR current = nullptr;
	if(QWidget *w = Client(g_cursorWindow); w && cursor && cursor->cursor)
	{
		w->setCursor(*static_cast<QCursor *>(cursor->cursor.get()));
		if(auto own = dynamic_cast<MfcWidget *>(Widget(g_cursorWindow)))
			own->setCursor(*static_cast<QCursor *>(cursor->cursor.get()));  // Around the client area
	}
	return std::exchange(current, cursor);
}

static const FileResource *FindFile(int id, const char *type)
{
	for(int i = 0; i < g_numFileResources; i++)
	{
		if(g_fileResources[i].id == id && !std::strcmp(g_fileResources[i].type, type))
			return &g_fileResources[i];
	}
	return nullptr;
}
static QImage LoadPicture(int id, const char *type)
{
	const FileResource *file = FindFile(id, type);
	return file ? QImage::fromData(file->data, static_cast<int>(file->end - file->data)) : QImage{};
}

HCURSOR LoadCursor(HINSTANCE, LPCTSTR name)
{
	static std::map<uintptr_t, HCURSOR> cache;
	const auto id = reinterpret_cast<uintptr_t>(name);
	HCURSOR &cursor = cache[id];
	if(cursor)
		return cursor;
	cursor = new CursorObject;
	cursor->stock = true;
	QCursor shape{Qt::ArrowCursor};
	switch(id)
	{
	case 32513: shape = Qt::IBeamCursor; break;
	case 32514: shape = Qt::WaitCursor; break;
	case 32515: shape = Qt::CrossCursor; break;
	case 32644: case AFX_IDC_HSPLITBAR: shape = Qt::SizeHorCursor; break;
	case 32645: case AFX_IDC_VSPLITBAR: shape = Qt::SizeVerCursor; break;
	case 32648: shape = Qt::ForbiddenCursor; break;
	case 32649: shape = Qt::PointingHandCursor; break;
	default:
		if(const QImage picture = LoadPicture(static_cast<int>(id), "CURSOR"); !picture.isNull())
			shape = QCursor{QPixmap::fromImage(picture)};
	}
	cursor->cursor = std::make_shared<QCursor>(shape);
	return cursor;
}
HICON LoadIcon(HINSTANCE, LPCTSTR name)
{
	auto icon = new IconObject;
	icon->stock = true;
	icon->image = std::make_shared<QImage>(LoadPicture(static_cast<int>(reinterpret_cast<uintptr_t>(name)), "ICON"));
	return icon;
}
HANDLE LoadImage(HINSTANCE, LPCTSTR name, UINT, int cx, int cy, UINT)
{
	const auto id = reinterpret_cast<uintptr_t>(name);
	const auto type = id == reinterpret_cast<uintptr_t>(IDI_EXCLAMATION) ? QStyle::SP_MessageBoxWarning : id == reinterpret_cast<uintptr_t>(IDI_HAND) ? QStyle::SP_MessageBoxCritical : QStyle::SP_MessageBoxInformation;
	auto icon = new IconObject;
	icon->image = std::make_shared<QImage>(QApplication::style()->standardIcon(type).pixmap(cx, cy).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied));
	return icon;
}
BOOL DestroyIcon(HICON icon)
{
	if(icon && !icon->stock)
		delete icon;
	return TRUE;
}

////////////////////////////////////////////////////////////////////////////////
// Menus

int HMENU__::Find(UINT id, UINT flags, HMENU *owner)
{
	if(owner)
		*owner = this;
	if(flags & MF_BYPOSITION)
		return id < items.size() ? static_cast<int>(id) : -1;
	for(size_t i = 0; i < items.size(); i++)
	{
		if(items[i].id == id && !items[i].popup && !(items[i].flags & MF_SEPARATOR))
			return static_cast<int>(i);
	}
	for(const Item &item : items)
	{
		if(const int i = item.popup ? item.popup->Find(id, flags, owner) : -1; i >= 0)
			return i;
	}
	return -1;
}

void HMENU__::Changed()
{
	for(QMenuBar *bar : bars)
		FillMenuBar(bar, this, ToHandle(bar->window()));
}
BOOL GetMenuBarInfo(HWND hwnd, LONG, LONG, MENUBARINFO *info)
{
	auto dialog = dynamic_cast<NativeDialog *>(Widget(hwnd));
	const QMenuBar *bar = dialog ? dialog->MenuBar(false) : nullptr;
	if(!bar)
		return FALSE;
	const QPoint p = bar->mapToGlobal(QPoint{0, 0});
	info->rcBar = {p.x(), p.y(), p.x() + bar->width(), p.y() + bar->sizeHint().height()};
	return TRUE;
}

static HMENU__::Item MakeItem(UINT flags, UINT_PTR id, LPCTSTR text)
{
	HMENU__::Item item;
	item.flags = flags & ~static_cast<UINT>(MF_BYPOSITION);
	if(flags & MF_POPUP)
		item.popup = reinterpret_cast<HMENU>(id);
	else
		item.id = static_cast<UINT>(id);
	if(text && !IS_INTRESOURCE(text))
		item.text = text;
	return item;
}

// The program also tries to destroy menus that were already destroyed together with the menu they belonged to
static std::set<HMENU> &Menus()
{
	static std::set<HMENU> menus;
	return menus;
}
HMENU CreateMenu() { return *Menus().insert(new HMENU__).first; }
HMENU CreatePopupMenu() { return CreateMenu(); }
BOOL DestroyMenu(HMENU menu)
{
	if(!menu || !Menus().erase(menu))
		return FALSE;
	for(const auto &item : menu->items)
		DestroyMenu(item.popup);
	if(menu->wrapper)
		menu->wrapper->m_hMenu = nullptr;
	delete menu;
	return TRUE;
}
BOOL SetMenuDefaultItem(HMENU menu, UINT item, UINT byPosition)
{
	const int index = menu ? menu->Find(item, byPosition ? MF_BYPOSITION : MF_BYCOMMAND) : -1;
	if(index < 0)
		return FALSE;
	for(size_t i = 0; i < menu->items.size(); i++)
		menu->items[i].isDefault = (i == static_cast<size_t>(index));
	menu->Changed();
	return TRUE;
}
BOOL AppendMenu(HMENU menu, UINT flags, UINT_PTR id, LPCTSTR text)
{
	if(!menu)
		return FALSE;
	menu->items.push_back(MakeItem(flags, id, text));
	menu->Changed();
	return TRUE;
}
BOOL InsertMenu(HMENU menu, UINT pos, UINT flags, UINT_PTR id, LPCTSTR text)
{
	if(!menu)
		return FALSE;
	HMENU owner = menu;
	const int i = menu->Find(pos, flags, &owner);
	if(i < 0)
		owner = menu;
	owner->items.insert(i < 0 ? owner->items.end() : owner->items.begin() + i, MakeItem(flags, id, text));
	owner->Changed();
	return TRUE;
}
BOOL ModifyMenu(HMENU menu, UINT pos, UINT flags, UINT_PTR id, LPCTSTR text)
{
	HMENU owner = nullptr;
	const int i = menu ? menu->Find(pos, flags, &owner) : -1;
	if(i < 0)
		return FALSE;
	auto &item = owner->items[static_cast<size_t>(i)];
	const HMENU oldPopup = item.popup;
	item = MakeItem(flags, id, text);
	if(oldPopup && oldPopup != item.popup)
	{
		// The only popup that OpenMPT turns back into an item keeps its sub menu
		if(!(flags & MF_POPUP) && (flags & MF_BYPOSITION))
			item.popup = oldPopup;
		else
			DestroyMenu(oldPopup);
	}
	owner->Changed();
	return TRUE;
}
BOOL RemoveMenu(HMENU menu, UINT pos, UINT flags)
{
	HMENU owner = nullptr;
	const int i = menu ? menu->Find(pos, flags, &owner) : -1;
	if(i < 0)
		return FALSE;
	owner->items.erase(owner->items.begin() + i);
	owner->Changed();
	return TRUE;
}
BOOL DeleteMenu(HMENU menu, UINT pos, UINT flags)
{
	HMENU owner = nullptr;
	const int i = menu ? menu->Find(pos, flags, &owner) : -1;
	if(i < 0)
		return FALSE;
	const HMENU popup = owner->items[static_cast<size_t>(i)].popup;
	RemoveMenu(menu, pos, flags);
	DestroyMenu(popup);
	return TRUE;
}
static DWORD ChangeState(HMENU menu, UINT id, UINT flags, UINT mask)
{
	HMENU owner = nullptr;
	const int i = menu ? menu->Find(id, flags, &owner) : -1;
	if(i < 0)
		return 0xFFFFFFFFu;
	UINT &state = owner->items[static_cast<size_t>(i)].flags;
	const UINT old = state & mask;
	state = (state & ~mask) | (flags & mask);
	return old;
}
DWORD CheckMenuItem(HMENU menu, UINT id, UINT flags) { return ChangeState(menu, id, flags, MF_CHECKED); }
BOOL EnableMenuItem(HMENU menu, UINT id, UINT flags) { return static_cast<BOOL>(ChangeState(menu, id, flags, MF_GRAYED | MF_DISABLED)); }
HMENU GetSubMenu(HMENU menu, int pos) { return menu && pos >= 0 && static_cast<size_t>(pos) < menu->items.size() ? menu->items[static_cast<size_t>(pos)].popup : nullptr; }
int GetMenuItemCount(HMENU menu) { return menu ? static_cast<int>(menu->items.size()) : -1; }
UINT GetMenuItemID(HMENU menu, int pos)
{
	if(!menu || pos < 0 || static_cast<size_t>(pos) >= menu->items.size())
		return 0xFFFFFFFFu;
	const auto &item = menu->items[static_cast<size_t>(pos)];
	return item.popup ? 0xFFFFFFFFu : item.id;
}
UINT GetMenuState(HMENU menu, UINT id, UINT flags)
{
	HMENU owner = nullptr;
	const int i = menu ? menu->Find(id, flags, &owner) : -1;
	return i < 0 ? 0xFFFFFFFFu : owner->items[static_cast<size_t>(i)].flags;
}
int GetMenuString(HMENU menu, UINT id, TCHAR *buffer, int size, UINT flags)
{
	HMENU owner = nullptr;
	const int i = menu ? menu->Find(id, flags, &owner) : -1;
	const std::wstring text = i < 0 ? std::wstring{} : owner->items[static_cast<size_t>(i)].text;
	return buffer ? CopyOut(text, buffer, size) : static_cast<int>(text.size());
}
BOOL DrawMenuBar(HWND hwnd)
{
	if(ControlHost *host = ControlHost::Of(hwnd); host && host->m_menu)
		host->m_menu->Changed();
	return TRUE;
}

namespace
{
struct MenuCmdUI : CCmdUI
{
	HMENU__::Item *item = nullptr;
	bool enableChanged = false;
	void Set(UINT flag, bool on) { item->flags = on ? (item->flags | flag) : (item->flags & ~flag); }
	void Enable(BOOL on) override { enableChanged = true; Set(MF_GRAYED, !on); }
	void SetCheck(int check) override { Set(MF_CHECKED, check != 0); }
	void SetText(LPCTSTR text) override { item->text = text; }
};
}  // namespace

// Asks the program which items are available, like MFC does right before a menu opens
static void UpdateMenuItems(HMENU menu, CFrameWnd *frame)
{
	for(auto &item : menu->items)
	{
		if(item.popup || (item.flags & MF_SEPARATOR) || !item.id)
			continue;
		MenuCmdUI ui;
		ui.m_nID = item.id;
		ui.m_pMenu = CMenu::FromHandle(menu);
		ui.item = &item;
		frame->OnCmdMsg(item.id, CN_UPDATE_COMMAND_UI, &ui, nullptr);
		if(!ui.enableChanged && frame->m_bAutoMenuEnable)
		{
			AFX_CMDHANDLERINFO info{};
			ui.Enable(frame->OnCmdMsg(item.id, CN_COMMAND, nullptr, &info));
		}
	}
}

static void FillMenu(QMenu *target, HMENU menu, HWND hwnd, const std::function<void(UINT)> &chosen, bool update)
{
	target->clear();
	for(const auto &item : menu->items)
	{
		if((item.flags & (MF_MENUBARBREAK | MF_MENUBREAK)) || (item.flags & MF_SEPARATOR))
			target->addSeparator();
		if(item.flags & MF_SEPARATOR)
			continue;
		const QString text = QString::fromStdWString(item.text);
		if(item.popup)
		{
			QMenu *sub = target->addMenu(text);
			sub->setEnabled(!(item.flags & (MF_GRAYED | MF_DISABLED)));
			const HMENU popup = item.popup;
			const auto index = static_cast<WPARAM>(&item - menu->items.data());
			const auto fill = [=] {
				FromQt([=] {
					SendMessage(hwnd, WM_MENUSELECT, index | (MF_POPUP << 16), reinterpret_cast<LPARAM>(menu));
					if(auto frame = dynamic_cast<CFrameWnd *>(CWnd::FromHandlePermanent(hwnd)); update && frame)
						UpdateMenuItems(popup, frame);
				});
				FillMenu(sub, popup, hwnd, chosen, update);
			};
			QObject::connect(sub, &QMenu::aboutToShow, sub, fill);
			continue;
		}
		QAction *action = target->addAction(text);
		if(item.isDefault)
		{
			QFont font = target->font();
			font.setBold(true);
			action->setFont(font);
		}
		action->setEnabled(!(item.flags & (MF_GRAYED | MF_DISABLED)));
		action->setCheckable(item.flags & MF_CHECKED);
		action->setChecked(item.flags & MF_CHECKED);
		const UINT id = item.id;
		QObject::connect(action, &QAction::triggered, target, [=] { chosen(id); });
		QObject::connect(action, &QAction::hovered, target, [=] {
			if(auto window = qobject_cast<QMainWindow *>(Widget(hwnd)))
				window->statusBar()->showMessage(LoadStringResource(id).section('\n', 0, 0));
		});
	}
	target->setToolTipsVisible(false);
}

void FillMenuBar(QMenuBar *bar, HMENU menu, HWND frame)
{
	const auto disabled = [](const HMENU__::Item &item) { return (item.flags & (MF_GRAYED | MF_DISABLED)) != 0; };
	// A menu that is about to open may change others, so they must not be replaced without need
	const QList<QAction *> actions = bar->actions();
	bool same = static_cast<size_t>(actions.size()) == menu->items.size();
	for(qsizetype i = 0; same && i < actions.size(); i++)
		same = !actions[i]->menu() == !menu->items[static_cast<size_t>(i)].popup;
	if(!same)
	{
		for(QAction *action : actions)
		{
			if(action->menu())
				action->menu()->deleteLater();
			else
				action->deleteLater();
		}
		bar->clear();
	}
	const auto chosen = [frame](UINT id) {
		if(ControlHost *host = ControlHost::Of(frame))
			host->DispatchEvent(WM_COMMAND, id, 0);
	};
	for(size_t i = 0; i < menu->items.size(); i++)
	{
		const auto &item = menu->items[i];
		const QString text = QString::fromStdWString(item.text);
		if(same)
		{
			QAction *action = actions[static_cast<qsizetype>(i)];
			action->setText(text);
			action->setEnabled(!disabled(item));
			continue;
		}
		if(!item.popup)
		{
			QAction *action = bar->addAction(text);
			action->setEnabled(!disabled(item));
			QObject::connect(action, &QAction::triggered, bar, [=] {
				if(i < menu->items.size())
					chosen(menu->items[i].id);
			});
			continue;
		}
		QMenu *sub = bar->addMenu(text);
		sub->menuAction()->setEnabled(!disabled(item));
		QObject::connect(sub, &QMenu::aboutToShow, sub, [=] {
			FromQt([=] {
				SendMessage(frame, WM_INITMENU, reinterpret_cast<WPARAM>(menu), 0);
				SendMessage(frame, WM_MENUSELECT, i | (MF_POPUP << 16), reinterpret_cast<LPARAM>(menu));
				if(auto wnd = dynamic_cast<CFrameWnd *>(CWnd::FromHandlePermanent(frame)))
					UpdateMenuItems(menu->items[i].popup, wnd);
			});
			FillMenu(sub, menu->items[i].popup, frame, chosen, true);
		});
		QObject::connect(sub, &QMenu::aboutToHide, sub, [=] {
			if(auto window = qobject_cast<QMainWindow *>(Widget(frame)))
				window->statusBar()->clearMessage();
		});
	}
}

BOOL TrackPopupMenu(HMENU menu, UINT flags, int x, int y, int, HWND hwnd, const RECT *)
{
	if(!menu)
		return FALSE;
	UINT result = 0;
	QMenu popup{Widget(hwnd)};
	FillMenu(&popup, menu, hwnd, [&result](UINT id) { result = id; }, false);
	QPoint pos{x, y};
	if(flags & TPM_RIGHTALIGN)
		pos.rx() -= popup.sizeHint().width();
	if(flags & TPM_BOTTOMALIGN)
		pos.ry() -= popup.sizeHint().height();
	popup.exec(pos);
	if(flags & TPM_RETURNCMD)
		return static_cast<BOOL>(result);
	if(result)
		PostMessage(hwnd, WM_COMMAND, result, 0);
	return TRUE;
}

HMENU LoadMenuResource(int id)
{
	for(int i = 0; i < g_numMenuResources; i++)
	{
		if(g_menuResources[i].id != id)
			continue;
		std::vector<HMENU> levels{CreateMenu()};
		for(int j = 0; j < g_menuResources[i].numItems; j++)
		{
			const MenuItemResource &src = g_menuResources[i].items[j];
			levels.resize(static_cast<size_t>(src.depth + 1));
			HMENU__::Item item;
			item.flags = src.flags;
			item.id = static_cast<UINT>(src.id);
			item.text = QString::fromUtf8(src.text).toStdWString();
			if(src.flags & MF_POPUP)
				item.popup = CreatePopupMenu();
			levels.back()->items.push_back(item);
			if(item.popup)
				levels.push_back(item.popup);
		}
		return levels.front();
	}
	return nullptr;
}

////////////////////////////////////////////////////////////////////////////////
// Resources

QString LoadStringResource(UINT id)
{
	for(int i = 0; i < g_numStringResources; i++)
	{
		if(static_cast<UINT>(g_stringResources[i].id) == id)
			return QString::fromUtf8(g_stringResources[i].text);
	}
	return {};
}

HRSRC FindResource(HMODULE, LPCTSTR name, LPCTSTR type)
{
	if(!IS_INTRESOURCE(type) && !std::wcscmp(type, RT_DIALOG_LAYOUT))
	{
		static FileResource layout;
		const DialogTemplate *tmpl = FindDialogTemplate(static_cast<int>(reinterpret_cast<uintptr_t>(name)));
		if(!tmpl || !tmpl->layout)
			return nullptr;
		layout.data = reinterpret_cast<const unsigned char *>(tmpl->layout);
		layout.end = reinterpret_cast<const unsigned char *>(tmpl->layout + 4 * tmpl->numLayoutItems);
		return reinterpret_cast<HRSRC>(&layout);
	}
	const std::string typeName = IS_INTRESOURCE(type) ? (type == RT_BITMAP ? "BITMAP" : "") : QString::fromWCharArray(type).toStdString();
	return reinterpret_cast<HRSRC>(const_cast<FileResource *>(FindFile(static_cast<int>(reinterpret_cast<uintptr_t>(name)), typeName.c_str())));
}
HGLOBAL LoadResource(HMODULE, HRSRC resource) { return resource; }
void *LockResource(HGLOBAL mem) { return mem ? const_cast<unsigned char *>(static_cast<const FileResource *>(mem)->data) : nullptr; }
DWORD SizeofResource(HMODULE, HRSRC resource)
{
	auto file = reinterpret_cast<const FileResource *>(resource);
	return file ? static_cast<DWORD>(file->end - file->data) : 0;
}

////////////////////////////////////////////////////////////////////////////////
// Clipboard and memory blocks

namespace { struct Block { std::vector<char> data; }; }
HGLOBAL GlobalAlloc(UINT, SIZE_T size) { return new Block{std::vector<char>(size)}; }
HGLOBAL GlobalFree(HGLOBAL mem) { delete static_cast<Block *>(mem); return nullptr; }
void *GlobalLock(HGLOBAL mem) { return mem ? static_cast<Block *>(mem)->data.data() : nullptr; }
BOOL GlobalUnlock(HGLOBAL) { return TRUE; }
SIZE_T GlobalSize(HGLOBAL mem) { return mem ? static_cast<Block *>(mem)->data.size() : 0; }

static std::vector<HGLOBAL> g_clipboardBlocks;
static std::unique_ptr<QMimeData> g_clipboardNew;
static std::map<UINT, QString> &ClipboardFormats()
{
	static std::map<UINT, QString> formats{{CF_WAVE, "audio/x-wav"}};  // Already needed before main()
	return formats;
}

UINT RegisterClipboardFormat(LPCTSTR name)
{
	const QString mime = "application/x-openmpt-" + QString::fromLatin1(FromWide(name).toUtf8().toPercentEncoding());
	for(const auto &[id, known] : ClipboardFormats())
	{
		if(known == mime)
			return id;
	}
	const UINT id = 0xC000u + static_cast<UINT>(ClipboardFormats().size());
	ClipboardFormats()[id] = mime;
	return id;
}
static const QMimeData *ClipboardContent() { return g_clipboardNew ? g_clipboardNew.get() : QApplication::clipboard()->mimeData(); }
BOOL IsClipboardFormatAvailable(UINT format)
{
	const QMimeData *data = ClipboardContent();
	if(!data)
		return FALSE;
	if(format == CF_UNICODETEXT || format == CF_TEXT)
		return data->hasText();
	const auto it = ClipboardFormats().find(format);
	return it != ClipboardFormats().end() && data->hasFormat(it->second);
}
BOOL OpenClipboard(HWND) { return TRUE; }
BOOL EmptyClipboard() { g_clipboardNew = std::make_unique<QMimeData>(); return TRUE; }
BOOL CloseClipboard()
{
	if(g_clipboardNew)
		QApplication::clipboard()->setMimeData(g_clipboardNew.release());
	for(HGLOBAL block : g_clipboardBlocks)
		GlobalFree(block);
	g_clipboardBlocks.clear();
	return TRUE;
}
HANDLE GetClipboardData(UINT format)
{
	if(!IsClipboardFormatAvailable(format))
		return nullptr;
	const QMimeData *data = ClipboardContent();
	auto block = new Block;
	if(format == CF_UNICODETEXT)
	{
		const std::wstring text = data->text().toStdWString();
		block->data.assign(reinterpret_cast<const char *>(text.c_str()), reinterpret_cast<const char *>(text.c_str() + text.size() + 1));
	} else
	{
		const QByteArray bytes = (format == CF_TEXT) ? data->text().toLocal8Bit() : data->data(ClipboardFormats()[format]);
		block->data.assign(bytes.begin(), bytes.end());
		if(format == CF_TEXT)
			block->data.push_back(0);
	}
	g_clipboardBlocks.push_back(block);
	return block;
}
HANDLE SetClipboardData(UINT format, HANDLE mem)
{
	if(!g_clipboardNew)
		EmptyClipboard();
	const auto &data = static_cast<Block *>(mem)->data;
	if(format == CF_UNICODETEXT)
		g_clipboardNew->setText(QString::fromWCharArray(reinterpret_cast<const wchar_t *>(data.data()), static_cast<qsizetype>(::wcsnlen(reinterpret_cast<const wchar_t *>(data.data()), data.size() / sizeof(wchar_t)))));
	else if(format == CF_TEXT)
		g_clipboardNew->setText(QString::fromLocal8Bit(data.data(), static_cast<qsizetype>(::strnlen(data.data(), data.size()))));
	else
		g_clipboardNew->setData(ClipboardFormats()[format], QByteArray{data.data(), static_cast<qsizetype>(data.size())});
	g_clipboardBlocks.push_back(mem);
	return mem;
}

////////////////////////////////////////////////////////////////////////////////
// .ini files. Read once, written shortly after the last change.

namespace
{
struct IniSection
{
	QString name;
	std::vector<std::pair<QString, QString>> entries;  // Comments have an empty name
};
class IniFile
{
public:
	explicit IniFile(QString path) : m_path{std::move(path)} { Read(); }
	~IniFile() { Write(); }

	void Read()
	{
		m_sections.clear();
		QFile file{m_path};
		m_time = QFileInfo{m_path}.lastModified();
		if(!file.open(QIODevice::ReadOnly))
			return;
		const QByteArray data = file.readAll();
		QString text;
		if(data.startsWith("\xFF\xFE"))  // Configuration from Windows
			text = QString::fromUtf16(reinterpret_cast<const char16_t *>(data.constData() + 2), (data.size() - 2) / 2);
		else
			text = QString::fromUtf8(data.startsWith("\xEF\xBB\xBF") ? data.mid(3) : data);
		for(const QString &raw : text.split('\n'))
		{
			const QString line = raw.trimmed();
			if(line.isEmpty())
				continue;
			if(line.startsWith('[') && line.contains(']'))
			{
				m_sections.push_back({line.mid(1, line.lastIndexOf(']') - 1), {}});
				continue;
			}
			if(m_sections.empty())
				m_sections.push_back({});
			const auto split = line.indexOf('=');
			if(line.startsWith(';') || split < 0)
				m_sections.back().entries.push_back({QString{}, line});
			else
				m_sections.back().entries.push_back({line.left(split).trimmed(), line.mid(split + 1).trimmed()});
		}
	}
	void Write()
	{
		if(!m_changed)
			return;
		m_changed = false;
		QString text;
		for(const IniSection &section : m_sections)
		{
			if(!section.name.isEmpty())
				text += '[' + section.name + "]\n";
			for(const auto &[key, value] : section.entries)
				text += key.isEmpty() ? value + '\n' : key + '=' + value + '\n';
		}
		QSaveFile file{m_path};
		if(!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.commit())
			std::fprintf(stderr, "Cannot write %s\n", qPrintable(m_path));
		m_time = QFileInfo{m_path}.lastModified();
	}
	void Refresh()
	{
		if(!m_changed && QFileInfo{m_path}.lastModified() != m_time)
			Read();
	}
	void Changed()
	{
		m_changed = true;
		if(!m_timer)
		{
			m_timer = std::make_unique<QTimer>();
			m_timer->setSingleShot(true);
			QObject::connect(m_timer.get(), &QTimer::timeout, m_timer.get(), [this] { Write(); });
		}
		m_timer->start(500);
	}
	IniSection *Section(const QString &name, bool create = false)
	{
		for(IniSection &section : m_sections)
		{
			if(!section.name.compare(name, Qt::CaseInsensitive))
				return &section;
		}
		if(!create)
			return nullptr;
		m_sections.push_back({name, {}});
		return &m_sections.back();
	}
	std::vector<IniSection> m_sections;

private:
	QString m_path;
	QDateTime m_time;
	bool m_changed = false;
	std::unique_ptr<QTimer> m_timer;
};
}  // namespace

static std::map<QString, std::unique_ptr<IniFile>> &IniFiles()
{
	static std::map<QString, std::unique_ptr<IniFile>> files;
	static const bool registered = [] { qAddPostRoutine([] { files.clear(); }); return true; }();
	(void)registered;
	return files;
}
static IniFile &Ini(const char *path)
{
	auto &file = IniFiles()[NativePath(path)];
	if(!file)
		file = std::make_unique<IniFile>(NativePath(path));
	else
		file->Refresh();
	return *file;
}
static auto FindEntry(IniSection &section, const QString &key)
{
	return std::find_if(section.entries.begin(), section.entries.end(), [&](const auto &e) { return !e.first.isEmpty() && !e.first.compare(key, Qt::CaseInsensitive); });
}

BOOL WritePrivateProfileString(LPCTSTR section, LPCTSTR key, LPCTSTR value, const char *path)
{
	IniFile &file = Ini(path);
	if(!section)
	{
		file.Write();
		return TRUE;
	}
	const QString name = FromWide(section);
	if(!key)
	{
		std::erase_if(file.m_sections, [&](const IniSection &s) { return !s.name.compare(name, Qt::CaseInsensitive); });
	} else if(IniSection *s = file.Section(name, value != nullptr))
	{
		const auto it = FindEntry(*s, FromWide(key));
		QString text = FromWide(value);
		if(value && !text.isEmpty() && (text != text.trimmed() || (text.startsWith('"') && text.endsWith('"'))))
			text = '"' + text + '"';
		if(!value && it != s->entries.end())
			s->entries.erase(it);
		else if(value && it != s->entries.end())
		{
			if(it->second == text)
				return TRUE;
			it->second = text;
		} else if(value)
			s->entries.push_back({FromWide(key), text});
	}
	file.Changed();
	return TRUE;
}
BOOL WritePrivateProfileSection(LPCTSTR section, LPCTSTR values, const char *path)
{
	IniFile &file = Ini(path);
	IniSection *s = file.Section(FromWide(section), true);
	s->entries.clear();
	for(; values && *values; values += ::wcslen(values) + 1)
	{
		const QString line = FromWide(values);
		s->entries.push_back({line.section('=', 0, 0).trimmed(), line.section('=', 1).trimmed()});
	}
	file.Changed();
	return TRUE;
}
// Lists of strings end with an additional null character
static DWORD CopyList(const std::wstring &list, TCHAR *buffer, DWORD size)
{
	if(size < 2)
		return 0;
	const size_t length = std::min(list.size(), static_cast<size_t>(size - 2));
	std::copy_n(list.data(), length, buffer);
	buffer[length] = buffer[length + 1] = 0;
	return static_cast<DWORD>(length);
}
DWORD GetPrivateProfileSectionNames(TCHAR *buffer, DWORD size, const char *path)
{
	std::wstring list;
	for(const IniSection &s : Ini(path).m_sections)
		list += s.name.toStdWString() + L'\0';
	return CopyList(list, buffer, size);
}
DWORD GetPrivateProfileSection(LPCTSTR section, TCHAR *buffer, DWORD size, const char *path)
{
	std::wstring list;
	if(IniSection *s = Ini(path).Section(FromWide(section)))
	{
		for(const auto &[key, value] : s->entries)
			if(!key.isEmpty())
				list += (key + '=' + value).toStdWString() + L'\0';
	}
	return CopyList(list, buffer, size);
}
DWORD GetPrivateProfileString(LPCTSTR section, LPCTSTR key, LPCTSTR def, TCHAR *buffer, DWORD size, const char *path)
{
	if(!section)
		return GetPrivateProfileSectionNames(buffer, size, path);
	IniSection *s = Ini(path).Section(FromWide(section));
	if(!key)
	{
		std::wstring list;
		if(s)
		{
			for(const auto &e : s->entries)
				if(!e.first.isEmpty())
					list += e.first.toStdWString() + L'\0';
		}
		return CopyList(list, buffer, size);
	}
	std::wstring value = def ? def : L"";
	if(s)
	{
		if(const auto it = FindEntry(*s, FromWide(key)); it != s->entries.end())
		{
			value = it->second.toStdWString();
			if(value.size() >= 2 && (value.front() == L'"' || value.front() == L'\'') && value.front() == value.back())
				value = value.substr(1, value.size() - 2);
		}
	}
	return static_cast<DWORD>(CopyOut(value, buffer, static_cast<int>(size)));
}
UINT GetPrivateProfileInt(LPCTSTR section, LPCTSTR key, INT def, const char *path)
{
	TCHAR buffer[64];
	return GetPrivateProfileString(section, key, L"", buffer, 64, path) ? static_cast<UINT>(::wcstol(buffer, nullptr, 0)) : static_cast<UINT>(def);
}
// Hexadecimal bytes followed by their sum
BOOL WritePrivateProfileStruct(LPCTSTR section, LPCTSTR key, void *data, UINT size, const char *path)
{
	QByteArray bytes{static_cast<const char *>(data), static_cast<qsizetype>(size)};
	uint8_t sum = 0;
	for(const char c : bytes)
		sum = static_cast<uint8_t>(sum + static_cast<uint8_t>(c));
	bytes.append(static_cast<char>(sum));
	return WritePrivateProfileString(section, key, QString::fromLatin1(bytes.toHex().toUpper()).toStdWString().c_str(), path);
}
BOOL GetPrivateProfileStruct(LPCTSTR section, LPCTSTR key, void *data, UINT size, const char *path)
{
	std::vector<TCHAR> buffer(size * 2 + 16);
	GetPrivateProfileString(section, key, L"", buffer.data(), static_cast<DWORD>(buffer.size()), path);
	const QByteArray bytes = QByteArray::fromHex(FromWide(buffer.data()).toLatin1());
	if(bytes.size() != static_cast<qsizetype>(size) + 1)
		return FALSE;
	uint8_t sum = 0;
	for(qsizetype i = 0; i < bytes.size() - 1; i++)
		sum = static_cast<uint8_t>(sum + static_cast<uint8_t>(bytes[i]));
	if(sum != static_cast<uint8_t>(bytes.back()))
		return FALSE;
	std::memcpy(data, bytes.data(), size);
	return TRUE;
}

////////////////////////////////////////////////////////////////////////////////
// Files

BOOL CopyFile(const char *from, const char *to, BOOL failIfExists)
{
	const QString target = NativePath(to);
	if(QFile::exists(target) && (failIfExists || !QFile::remove(target)))
		return FALSE;
	return QFile::copy(NativePath(from), target);
}
BOOL MoveFile(const char *from, const char *to) { return QFile::rename(NativePath(from), NativePath(to)); }
BOOL DeleteFile(const char *name) { return QFile::remove(NativePath(name)); }
BOOL CreateDirectory(const char *name, void *) { return QDir{}.mkpath(NativePath(name)); }
BOOL RemoveDirectory(const char *name) { return QDir{}.rmdir(NativePath(name)); }
DWORD GetCurrentDirectory(DWORD size, char *buffer)
{
	const QByteArray path = QDir::currentPath().toLocal8Bit();
	if(static_cast<DWORD>(path.size()) >= size)
		return static_cast<DWORD>(path.size()) + 1;
	std::memcpy(buffer, path.constData(), static_cast<size_t>(path.size()) + 1);
	return static_cast<DWORD>(path.size());
}
#ifdef __ANDROID__
BOOL SetCurrentDirectory(const char *) { return TRUE; }  // The folder of the program would be of no use in file dialogs
#else
BOOL SetCurrentDirectory(const char *name) { return QDir::setCurrent(NativePath(name)); }
#endif
DWORD GetFileAttributes(const char *name)
{
	const QFileInfo info{NativePath(name)};
	if(!info.exists())
		return 0xFFFFFFFFu;
	return (info.isDir() ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL) | (info.isWritable() ? 0 : FILE_ATTRIBUTE_READONLY);
}
// Only used to check whether a file can be opened or created
HANDLE CreateFile(const char *name, DWORD access, DWORD, void *, DWORD disposition, DWORD, HANDLE)
{
	auto file = std::make_unique<QFile>(NativePath(name));
	if(disposition == OPEN_EXISTING && !file->exists())
		return INVALID_HANDLE_VALUE;
	QIODevice::OpenMode mode = (access & GENERIC_WRITE) ? ((access & GENERIC_READ) ? QIODevice::ReadWrite : QIODevice::WriteOnly | QIODevice::Append) : QIODevice::ReadOnly;
	if(disposition == CREATE_ALWAYS)
		mode |= QIODevice::Truncate;
	if(!file->open(mode))
		return INVALID_HANDLE_VALUE;
	return file.release();
}

// Everything that can be waited for is a file descriptor of the kernel. Its handle is distinguished from
// the one of a file by the lowest bit.
static HANDLE DescriptorHandle(int fd) { return fd < 0 ? nullptr : reinterpret_cast<HANDLE>((static_cast<intptr_t>(fd) << 1) | 1); }
static int Descriptor(HANDLE handle) { return static_cast<int>(reinterpret_cast<intptr_t>(handle) >> 1); }
static bool IsDescriptor(HANDLE handle) { return handle != INVALID_HANDLE_VALUE && (reinterpret_cast<intptr_t>(handle) & 1); }

HANDLE CreateEvent(void *, BOOL, BOOL signaled, LPCTSTR) { return DescriptorHandle(::eventfd(signaled ? 1 : 0, EFD_CLOEXEC | EFD_NONBLOCK)); }  // Always resets itself
BOOL SetEvent(HANDLE event)
{
	const uint64_t one = 1;
	return IsDescriptor(event) && ::write(Descriptor(event), &one, sizeof(one)) == sizeof(one);
}
HANDLE FindFirstChangeNotification(const char *path, BOOL, DWORD)
{
	const int fd = ::inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
	if(fd < 0)
		return INVALID_HANDLE_VALUE;
	if(::inotify_add_watch(fd, path, IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_ONLYDIR) < 0)
	{
		::close(fd);
		return INVALID_HANDLE_VALUE;
	}
	return DescriptorHandle(fd);
}
static void Drain(int fd)
{
	char buffer[4096];
	while(::read(fd, buffer, sizeof(buffer)) > 0) {}
}
BOOL FindNextChangeNotification(HANDLE handle) { Drain(Descriptor(handle)); return TRUE; }
BOOL FindCloseChangeNotification(HANDLE handle) { return CloseHandle(handle); }
DWORD WaitForMultipleObjects(DWORD count, const HANDLE *handles, BOOL, DWORD timeout)
{
	std::vector<pollfd> list;
	for(DWORD i = 0; i < count; i++)
		list.push_back({Descriptor(handles[i]), POLLIN, 0});
	int ready = 0;
	do
		ready = ::poll(list.data(), list.size(), timeout == INFINITE ? -1 : static_cast<int>(std::min<DWORD>(timeout, 0x7FFFFFFF)));
	while(ready < 0 && errno == EINTR);
	if(!ready)
		return WAIT_TIMEOUT;
	for(DWORD i = 0; ready > 0 && i < count; i++)
	{
		if(!list[i].revents)
			continue;
		Drain(list[i].fd);
		return WAIT_OBJECT_0 + i;
	}
	return 0xFFFFFFFF;
}
void GetSystemTimeAsFileTime(FILETIME *time)
{
	const uint64_t t = static_cast<uint64_t>(QDateTime::currentMSecsSinceEpoch() + 11644473600000ll) * 10000;
	*time = {static_cast<DWORD>(t), static_cast<DWORD>(t >> 32)};
}
HANDLE GetCurrentThread() { return nullptr; }
BOOL SetThreadPriority(HANDLE, int priority) { return priority >= 0 || !::setpriority(PRIO_PROCESS, static_cast<id_t>(::gettid()), 10); }  // Only used by the current thread

BOOL CloseHandle(HANDLE handle)
{
	if(IsDescriptor(handle))
		return !::close(Descriptor(handle));
	if(handle && handle != INVALID_HANDLE_VALUE)
		delete static_cast<QFile *>(handle);
	return TRUE;
}

// Only used to delete files. Asks first, like the file manager of Windows.
int SHFileOperation(SHFILEOPSTRUCT *operation)
{
	if(operation->wFunc != FO_DELETE)
		return 1;
	const QString path = FromWide(operation->pFrom);
	const bool trash = operation->fFlags & FOF_ALLOWUNDO;
	const QString question = (trash ? QStringLiteral("Do you want to move this file to the trash?\n%1") : QStringLiteral("Do you want to permanently delete this file?\n%1")).arg(path);
	const bool ask = (operation->fFlags & FOF_NO_UI) != FOF_NO_UI;
	if(ask && MessageBox(operation->hwnd, question.toStdWString().c_str(), L"OpenMPT", MB_YESNO | MB_ICONQUESTION) != IDYES)
	{
		operation->fAnyOperationsAborted = TRUE;
		return 0;
	}
	if(trash ? QFile::moveToTrash(path) : QFile::remove(path))
		return 0;
	if(ask)
		MessageBox(operation->hwnd, (trash ? L"The file could not be moved to the trash." : L"The file could not be deleted."), L"OpenMPT", MB_OK | MB_ICONERROR);
	return 1;
}
std::vector<std::wstring> GetMountedFolders()
{
	QStringList folders{"/", QDir::homePath()};
	for(const QStorageInfo &volume : QStorageInfo::mountedVolumes())
	{
		const QString path = volume.rootPath();
		if(volume.isValid() && (path.startsWith("/mnt/") || path.startsWith("/media/") || path.startsWith("/run/media/")))
			folders.push_back(path);
	}
	folders.removeDuplicates();
	std::vector<std::wstring> result;
	for(const QString &folder : folders)
		result.push_back((folder.endsWith('/') ? folder : folder + '/').toStdWString());
	return result;
}
HICON GetFolderIcon(LPCTSTR path)
{
	const bool home = FromWide(path) == QDir::homePath() + '/';
	auto icon = new IconObject;
	icon->image = std::make_shared<QImage>(QApplication::style()->standardIcon(home ? QStyle::SP_DirHomeIcon : QStyle::SP_DriveHDIcon).pixmap(16, 16).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied));
	return icon;
}
BOOL PathMatchSpec(LPCTSTR file, LPCTSTR pattern)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
	const QString regex = QRegularExpression::wildcardToRegularExpression(FromWide(pattern), QRegularExpression::NonPathWildcardConversion);
#else
	const QString regex = QRegularExpression::wildcardToRegularExpression(FromWide(pattern));
#endif
	const QRegularExpression expression{regex, QRegularExpression::CaseInsensitiveOption};
	return expression.match(FromWide(file)).hasMatch();
}

namespace { struct Search { QFileInfoList files; qsizetype next = 0; }; }
HANDLE FindFirstFile(const char *pattern, WIN32_FIND_DATA *data)
{
	const QFileInfo info{NativePath(pattern)};
	const QDir dir = info.absoluteDir();
	const bool everything = info.fileName() == "*.*" || info.fileName() == "*";
	auto search = new Search{dir.entryInfoList({everything ? QStringLiteral("*") : info.fileName().replace('[', "[[]")}, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)};
	if(everything && !dir.isRoot())
		search->files.prepend(QFileInfo{dir, ".."});
	if(FindNextFile(search, data))
		return search;
	delete search;
	return INVALID_HANDLE_VALUE;
}
BOOL FindNextFile(HANDLE find, WIN32_FIND_DATA *data)
{
	auto &search = *static_cast<Search *>(find);
	if(search.next >= search.files.size())
		return FALSE;
	const QFileInfo &info = search.files[search.next++];
	*data = {};
	const uint64_t size = static_cast<uint64_t>(info.size()), time = (static_cast<uint64_t>(info.lastModified().toMSecsSinceEpoch()) + 11644473600000ull) * 10000ull;
	data->dwFileAttributes = (info.isDir() ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL) | (info.fileName().startsWith('.') && info.fileName() != ".." ? FILE_ATTRIBUTE_HIDDEN : 0);
	data->nFileSizeLow = static_cast<DWORD>(size);
	data->nFileSizeHigh = static_cast<DWORD>(size >> 32);
	data->ftLastWriteTime = {static_cast<DWORD>(time), static_cast<DWORD>(time >> 32)};
	const QByteArray name = info.fileName().toLocal8Bit();
	std::strncpy(data->cFileName, name.constData(), sizeof(data->cFileName) - 1);
	return TRUE;
}
BOOL FindClose(HANDLE find) { if(find && find != INVALID_HANDLE_VALUE) delete static_cast<Search *>(find); return TRUE; }

HRESULT SHGetFolderPath(HWND, int folder, HANDLE, DWORD, char *path)
{
	const auto location = (folder == CSIDL_APPDATA) ? QStandardPaths::GenericConfigLocation : (folder == CSIDL_LOCAL_APPDATA) ? QStandardPaths::GenericDataLocation : (folder == CSIDL_MYDOCUMENTS) ? QStandardPaths::DocumentsLocation : QStandardPaths::RuntimeLocation;
#ifdef __ANDROID__
	if(folder == CSIDL_MYDOCUMENTS)  // Qt returns a folder that other programs cannot see
	{
		std::strcpy(path, "/storage/emulated/0/Documents");
		return S_OK;
	}
#endif
	const QByteArray dir = QStandardPaths::writableLocation(location).toLocal8Bit();
	if(dir.isEmpty() || dir.size() >= MAX_PATH || folder == CSIDL_PROGRAM_FILES)
		return E_FAIL;
	std::strcpy(path, dir.constData());
	return S_OK;
}
DWORD ExpandEnvironmentStrings(LPCTSTR from, TCHAR *to, DWORD size)
{
	if(to && size)
		CopyOut(from, to, static_cast<int>(size));
	return static_cast<DWORD>(wcslen(from)) + 1;
}
HINSTANCE ShellExecute(HWND, LPCTSTR, const char *file, LPCTSTR, LPCTSTR, int)
{
	const QString target = QString::fromLocal8Bit(file);
	const bool ok = QDesktopServices::openUrl(target.contains("://") ? QUrl{target} : QUrl::fromLocalFile(NativePath(file)));
	return reinterpret_cast<HINSTANCE>(static_cast<uintptr_t>(ok ? 42 : 2));
}

UINT DragQueryFile(HDROP drop, UINT index, LPTSTR buffer, UINT size)
{
	if(index == 0xFFFFFFFFu)
		return static_cast<UINT>(drop->files.size());
	if(index >= drop->files.size())
		return 0;
	return buffer ? static_cast<UINT>(CopyOut(drop->files[index], buffer, static_cast<int>(size))) : static_cast<UINT>(drop->files[index].size());
}
void DragFinish(HDROP) {}
HWND HtmlHelp(HWND, const char *, UINT command, DWORD_PTR)
{
	if(command == HH_DISPLAY_TOPIC || command == HH_DISPLAY_TOC)
		QDesktopServices::openUrl(QUrl{"https://wiki.openmpt.org/Manual"});
	return nullptr;
}

////////////////////////////////////////////////////////////////////////////////
// System

int MulDiv(int number, int numerator, int denominator)
{
	if(!denominator)
		return -1;
	const int64_t product = static_cast<int64_t>(number) * numerator, half = std::abs(static_cast<int64_t>(denominator)) / 2;
	return static_cast<int>((product >= 0 ? product + half : product - half) / denominator);
}
ULONGLONG GetTickCount64()
{
	timespec t;
	::clock_gettime(CLOCK_MONOTONIC, &t);
	return static_cast<ULONGLONG>(t.tv_sec) * 1000 + static_cast<ULONGLONG>(t.tv_nsec) / 1000000;
}
DWORD GetTickCount() { return static_cast<DWORD>(GetTickCount64()); }
DWORD timeGetTime() { return GetTickCount(); }
void Sleep(DWORD ms) { ::usleep(ms * 1000); }
DWORD GetCurrentThreadId() { return static_cast<DWORD>(::gettid()); }
DWORD GetCurrentProcessId() { return static_cast<DWORD>(::getpid()); }
DWORD GetLastError() { return static_cast<DWORD>(errno); }
void ExitProcess(UINT code) { std::exit(static_cast<int>(code)); }
HRESULT CoCreateGuid(GUID *guid)
{
	const QUuid id = QUuid::createUuid();
	guid->Data1 = id.data1;
	guid->Data2 = id.data2;
	guid->Data3 = id.data3;
	std::copy_n(id.data4, 8, guid->Data4);
	return S_OK;
}
BOOL GlobalMemoryStatusEx(MEMORYSTATUSEX *status)
{
	struct sysinfo info;
	::sysinfo(&info);
	status->ullTotalPhys = static_cast<uint64_t>(info.totalram) * info.mem_unit;
	status->ullAvailPhys = static_cast<uint64_t>(info.freeram) * info.mem_unit;
	status->ullTotalVirtual = status->ullAvailVirtual = uint64_t(1) << 47;
	status->dwMemoryLoad = static_cast<DWORD>(100 - status->ullAvailPhys * 100 / status->ullTotalPhys);
	return TRUE;
}

int GetLocaleInfo(LCID, UINT type, TCHAR *buffer, int size)
{
	const QLocale locale = QLocale::system();
	const QString value = (type == LOCALE_SDECIMAL) ? locale.decimalPoint() : (type == LOCALE_SNEGATIVESIGN) ? locale.negativeSign() : (type == LOCALE_STHOUSAND) ? locale.groupSeparator() : QString{};
	return CopyOut(value.toStdWString(), buffer, size) + 1;
}
static int Compare(DWORD flags, const QString &a, const QString &b)
{
	if(flags & SORT_DIGITSASNUMBERS)
	{
		static QCollator collator = [] {
			QCollator c{QLocale{}.language() == QLocale::C ? QLocale{QLocale::English} : QLocale{}};  // There are no rules for "C"
			c.setNumericMode(true);
			c.setCaseSensitivity(Qt::CaseInsensitive);
			return c;
		}();
		const int order = collator.compare(a, b);
		return order < 0 ? CSTR_LESS_THAN : order > 0 ? CSTR_GREATER_THAN : CSTR_EQUAL;
	}
	const int order = QString::localeAwareCompare((flags & NORM_IGNORECASE) ? a.toCaseFolded() : a, (flags & NORM_IGNORECASE) ? b.toCaseFolded() : b);
	return order < 0 ? CSTR_LESS_THAN : order > 0 ? CSTR_GREATER_THAN : CSTR_EQUAL;
}
int CompareString(LCID, DWORD flags, LPCTSTR a, int lengthA, LPCTSTR b, int lengthB) { return Compare(flags, QString::fromWCharArray(a, lengthA), QString::fromWCharArray(b, lengthB)); }
int CompareString(LCID, DWORD flags, const char *a, int lengthA, const char *b, int lengthB) { return Compare(flags, QString::fromLocal8Bit(a, lengthA), QString::fromLocal8Bit(b, lengthB)); }

std::function<int(const QString &)> g_answerMessages;
int MessageBox(HWND hwnd, LPCTSTR text, LPCTSTR caption, UINT type)
{
	if(g_answerMessages)
		return g_answerMessages(QString::fromWCharArray(text));
	QWidget *parent = Widget(hwnd);
	QMessageBox box{parent ? parent->window() : QApplication::activeWindow()};
	box.setWindowTitle(caption ? FromWide(caption) : QStringLiteral("Error"));
	box.setTextFormat(Qt::PlainText);
	box.setText(FromWide(text));
	switch(type & 0xF0)
	{
	case MB_ICONERROR: box.setIcon(QMessageBox::Critical); break;
	case MB_ICONQUESTION: box.setIcon(QMessageBox::Question); break;
	case MB_ICONWARNING: box.setIcon(QMessageBox::Warning); break;
	case MB_ICONINFORMATION: box.setIcon(QMessageBox::Information); break;
	}
	struct Choice { QMessageBox::StandardButton button; int id; };
	std::vector<Choice> choices;
	switch(type & 0xF)
	{
	case MB_OKCANCEL: choices = {{QMessageBox::Ok, IDOK}, {QMessageBox::Cancel, IDCANCEL}}; break;
	case MB_ABORTRETRYIGNORE: choices = {{QMessageBox::Abort, IDABORT}, {QMessageBox::Retry, IDRETRY}, {QMessageBox::Ignore, IDIGNORE}}; break;
	case MB_YESNOCANCEL: choices = {{QMessageBox::Yes, IDYES}, {QMessageBox::No, IDNO}, {QMessageBox::Cancel, IDCANCEL}}; break;
	case MB_YESNO: choices = {{QMessageBox::Yes, IDYES}, {QMessageBox::No, IDNO}}; break;
	case MB_RETRYCANCEL: choices = {{QMessageBox::Retry, IDRETRY}, {QMessageBox::Cancel, IDCANCEL}}; break;
	default: choices = {{QMessageBox::Ok, IDOK}}; break;
	}
	for(const Choice &c : choices)
		box.addButton(c.button);
	box.setDefaultButton(choices[std::min<size_t>((type >> 8) & 3, choices.size() - 1)].button);
	const int result = box.exec();
	for(const Choice &c : choices)
	{
		if(result == c.button)
			return c.id;
	}
	return IDCANCEL;
}
BOOL MessageBeep(UINT) { QApplication::beep(); return TRUE; }
void OutputDebugString(LPCTSTR text) { std::fprintf(stderr, "%ls", text); }
void NotifyWinEvent(DWORD, HWND, LONG, LONG) {}

int GetSystemMetrics(int index)
{
	const QRect screen = QGuiApplication::primaryScreen()->geometry(), all = QGuiApplication::primaryScreen()->virtualGeometry();
	switch(index)
	{
	case SM_CXSCREEN: return screen.width();
	case SM_CYSCREEN: return screen.height();
	case SM_XVIRTUALSCREEN: return all.x();
	case SM_YVIRTUALSCREEN: return all.y();
	case SM_CXVIRTUALSCREEN: return all.width();
	case SM_CYVIRTUALSCREEN: return all.height();
	case SM_CXVSCROLL: case SM_CYHSCROLL: case SM_CXHSCROLL: case SM_CYVSCROLL: return QApplication::style()->pixelMetric(QStyle::PM_ScrollBarExtent);
	case SM_CXBORDER: case SM_CYBORDER: return 1;
	case SM_CXEDGE: case SM_CYEDGE: return 2;
	case SM_CXICON: case SM_CYICON: return 32;
	case SM_CXSMICON: case SM_CYSMICON: return 16;
	case SM_CXDRAG: case SM_CYDRAG: case SM_CXDOUBLECLK: return 4;
	case SM_CYCAPTION: return 23;
	default: return 0;
	}
}
BOOL SystemParametersInfo(UINT action, UINT, void *data, UINT)
{
	switch(action)
	{
	case SPI_GETWHEELSCROLLLINES:
	case SPI_GETWHEELSCROLLCHARS:
		*static_cast<UINT *>(data) = static_cast<UINT>(QApplication::wheelScrollLines());
		return TRUE;
	case SPI_GETNONCLIENTMETRICS:
	{
		auto &metrics = *static_cast<NONCLIENTMETRICS *>(data);
		metrics = {};
		metrics.cbSize = sizeof(metrics);
		metrics.iBorderWidth = 1;
		metrics.iScrollWidth = metrics.iScrollHeight = GetSystemMetrics(SM_CXVSCROLL);
		LOGFONT font{};
		font.lfHeight = -12;
		font.lfWeight = FW_NORMAL;
		::wcscpy(font.lfFaceName, L"Segoe UI");
		metrics.lfCaptionFont = metrics.lfSmCaptionFont = metrics.lfMenuFont = metrics.lfStatusFont = metrics.lfMessageFont = font;
		return TRUE;
	}
	default:
		return FALSE;
	}
}

////////////////////////////////////////////////////////////////////////////////
// Microsoft C runtime

int wsprintfA(char *buffer, const char *format, ...)
{
	va_list args;
	va_start(args, format);
	const int length = std::vsnprintf(buffer, 1024, format, args);
	va_end(args);
	return length;
}

double _tcstod(const TCHAR *str, TCHAR **end)
{
	static const locale_t cLocale = ::newlocale(LC_ALL_MASK, "C", nullptr);
	return ::wcstod_l(str, end, cLocale);
}

// Splits printf output into the digit string / decimal point position format of _ecvt and _fcvt
static int ConvertDigits(const std::string &printed, char *buffer, size_t size, int *dec, int *sign)
{
	std::string digits;
	int point = -1, exponent = 0;
	for(size_t i = 0; i < printed.size(); i++)
	{
		const char c = printed[i];
		if(c == 'e')
		{
			exponent = std::atoi(printed.c_str() + i + 1);
			break;
		} else if(c >= '0' && c <= '9')
			digits += c;
		else if(c != '-' && point < 0)
			point = static_cast<int>(digits.size());
	}
	if(point < 0)
		point = static_cast<int>(digits.size());
	const size_t firstDigit = digits.find_first_not_of('0');
	*sign = printed[0] == '-';
	if(firstDigit == std::string::npos)
	{
		*dec = 0;
	} else
	{
		digits.erase(0, firstDigit);
		*dec = point + exponent - static_cast<int>(firstDigit);
	}
	if(digits.size() >= size)
	{
		buffer[0] = 0;
		return ERANGE;
	}
	std::memcpy(buffer, digits.c_str(), digits.size() + 1);
	return 0;
}

static std::string Print(const char *format, int precision, double value)
{
	std::string str(std::snprintf(nullptr, 0, format, precision, value), '\0');
	std::snprintf(str.data(), str.size() + 1, format, precision, value);
	return str;
}

int _ecvt_s(char *buffer, size_t size, double value, int count, int *dec, int *sign)
{
	return ConvertDigits(Print("%.*e", std::max(count, 1) - 1, value), buffer, size, dec, sign);
}

int _fcvt_s(char *buffer, size_t size, double value, int count, int *dec, int *sign)
{
	return ConvertDigits(Print("%.*f", count, value), buffer, size, dec, sign);
}

////////////////////////////////////////////////////////////////////////////////
// Registry

// Names used by the distributions come first, so that the choice of the user or the administrator wins
static QString SystemSoundFont()
{
	QStringList folders;
	for(const QString &data : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
		folders << data + "/soundfonts" << data + "/sounds/sf2" << data + "/sounds/sf3";
	for(const QString &pattern : {QStringLiteral("default*"), QStringLiteral("FluidR3_GM.*"), QStringLiteral("FluidR3*"), QStringLiteral("*GM*"), QStringLiteral("*General*"), QStringLiteral("*")})
	{
		for(const QString &folder : folders)
		{
			for(const QFileInfo &file : QDir{folder}.entryInfoList({pattern}, QDir::Files | QDir::Readable, QDir::Name))
			{
				if(QStringList{"sf2", "sf3", "dls"}.contains(file.suffix().toLower()))
					return file.absoluteFilePath();
			}
		}
	}
	return {};
}
LONG RegOpenKeyEx(HKEY, LPCTSTR path, DWORD, DWORD, HKEY *key)
{
	static int directMusic;
	if(std::wstring_view{path} != L"Software\\Microsoft\\DirectMusic")
		return ERROR_FILE_NOT_FOUND;
	*key = &directMusic;
	return ERROR_SUCCESS;
}
LONG RegQueryValueEx(HKEY, LPCTSTR name, DWORD *, DWORD *type, BYTE *data, DWORD *size)
{
	const std::wstring path = std::wstring_view{name} == L"GMFilePath" ? SystemSoundFont().toStdWString() : std::wstring{};
	if(path.empty())
		return ERROR_FILE_NOT_FOUND;
	const DWORD available = *size;
	*size = static_cast<DWORD>((path.size() + 1) * sizeof(TCHAR));
	if(type)
		*type = REG_SZ;
	if(!data)
		return ERROR_SUCCESS;
	if(available < *size)
		return ERROR_MORE_DATA;
	std::memcpy(data, path.c_str(), *size);
	return ERROR_SUCCESS;
}
