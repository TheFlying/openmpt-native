// Qt side of the Win32 / MFC layer. Not visible to the original OpenMPT sources.
#pragma once

#include "DialogTemplate.h"
#include "afxwin.h"

#include <QElapsedTimer>
#include <QAbstractScrollArea>
#include <QDialog>
#include <QFont>
#include <QImage>
#include <QObject>
#include <QRegion>
#include <QTimer>

#include <functional>
#include <map>

class QHelpEvent;
class QKeyEvent;
class QLineEdit;
class QMenu;
class QMenuBar;
class QMouseEvent;
class QScrollBar;

// Thrown by everything that has not been ported yet. Caught where Qt calls into the original code.
extern std::function<int(const QString &)> g_answerMessages;  // For tests: replaces message boxes
struct NotPorted { std::string what; };

// Runs a piece of original code from a Qt event. Exceptions must not travel through Qt.
void FromQt(const std::function<void()> &code);

inline QWidget *ToWidget(HWND hwnd) { return reinterpret_cast<QWidget *>(hwnd); }
inline HWND ToHandle(const QWidget *widget) { return reinterpret_cast<HWND>(const_cast<QWidget *>(widget)); }
int CopyOut(const std::wstring &str, TCHAR *buffer, int size);

// Attached to every native window and control: remembers its Win32 identity and turns
// Qt events into the window messages that the original code expects.
class ControlHost : public QObject
{
public:
	ControlHost(QWidget *widget, int id, DWORD style, std::wstring className = {});
	~ControlHost() override;

	static ControlHost *Of(const QWidget *widget);
	static ControlHost *Of(HWND hwnd) { return Of(ToWidget(hwnd)); }
	static ControlHost *Find(const QWidget *parent, int id);
	static ControlHost *Nearest(QWidget *widget);  // The widget itself or the closest parent in the same window

	LRESULT Dispatch(UINT message, WPARAM wParam = 0, LPARAM lParam = 0);    // To the attached CWnd, if any
	LRESULT DefaultProc(UINT message, WPARAM wParam, LPARAM lParam);         // What the Windows control does by itself
	void DispatchEvent(UINT message, WPARAM wParam = 0, LPARAM lParam = 0);  // From a Qt event
	bool PreTranslate(UINT message, WPARAM wParam, LPARAM lParam);           // Offers a message to this window and its parents
	void NotifyParent(UINT code);
	void SetText(const QString &text);
	QString Text() const;
	CWnd *Wnd();  // The attached CWnd, or a temporary one
	HWND Handle() const { return ToHandle(m_widget); }
	std::vector<ControlHost *> Children() const;
	void Detach();  // The window is about to disappear
	bool HandleDrop(QEvent *event);

	QWidget *const m_widget;
	QLineEdit *const m_edit;
	const int m_id;
	const unsigned m_order = s_count++;  // Which controls were created first
	static inline unsigned s_count = 0;
	DWORD m_style, m_exStyle = 0;
	const std::wstring m_className;
	CWnd *m_wnd = nullptr;
	HMENU m_menu = nullptr;
	HFONT m_font = nullptr;
	COleDropTarget *m_dropTarget = nullptr;
	bool m_acceptFiles = false, m_trackLeave = false;
	LONG_PTR m_userData = 0;
	std::map<UINT_PTR, QTimer *> m_timers;

protected:
	bool eventFilter(QObject *object, QEvent *event) override;

private:
	std::unique_ptr<CWnd> m_temporary;
};

// A window that is drawn by the original code. Like on Windows, drawing is possible at any time and not only
// while handling WM_PAINT, so everything goes to a picture that is copied to the screen when Qt asks for it.
class MfcWidget : public QAbstractScrollArea
{
public:
	explicit MfcWidget(QWidget *parent);

	void InvalidateArea(const QRect &rect);
	void PaintNow();
	void UpdateSize();
	void Changed(const QRect &rect);  // Something was drawn to the picture
	void FrameChanged(const QRect &rect);
	void ScrollArea(int dx, int dy, const QRect &rect);
	virtual bool ControlMessage(UINT, WPARAM, LPARAM, LRESULT &) { return false; }  // For controls that are drawn by this layer
	void UpdateFrame();  // Asks the program how much space it needs around the client area, for example for a strip with buttons

	QImage m_picture;
	QImage m_framePicture;  // Of the entire window, only used outside of the client area
	QRegion m_update;  // Has to be drawn by WM_PAINT
	bool m_erase = false;

protected:
	bool event(QEvent *event) override;
	bool viewportEvent(QEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void scrollContentsBy(int, int) override {}
	bool focusNextPrevChild(bool) override { return false; }
	void wheelEvent(QWheelEvent *) override {}

private:
	void MouseMessage(UINT message, QMouseEvent *event, WPARAM extra = 0);
	bool FrameMessage(UINT message, QMouseEvent *event);
	bool m_inPaintEvent = false;
	QMargins m_margins;
};

// Two buttons that change the number in the preceding control
class SpinWidget : public QWidget
{
public:
	explicit SpinWidget(QWidget *parent);
	void SetPos(int pos);
	int m_min = 0, m_max = 100, m_pos = 0;
	QWidget *m_buddy = nullptr;
	std::vector<UDACCEL> m_accel{{0, 1}, {2, 5}, {5, 20}};  // Bigger steps while a button is held, as on Windows

private:
	QElapsedTimer m_held;
};

class NativeDialog : public QDialog
{
public:
	NativeDialog(const DialogTemplate &tmpl, QWidget *parent);
	void reject() override;
	QMenuBar *MenuBar(bool create);  // The controls are in m_client from then on
	void Arrange();
	QWidget *m_client = this;
	QMenuBar *m_menuBar = nullptr;
};
ControlHost *CreateNativeControl(const DialogControl &control, QWidget *parent);  // Position and size are left to the caller
QFont DialogFont();
QSize DialogSize(const DialogTemplate &tmpl);

// panels.cpp
LRESULT NotifyControl(ControlHost *host, NMHDR &header, int code);  // Sends WM_NOTIFY to the parent
QWidget *CreateList(QWidget *parent, DWORD style);
QWidget *CreateTree(QWidget *parent, DWORD style);
QWidget *CreateTabs(QWidget *parent);
QWidget *CreateToolBar(QWidget *parent);
QWidget *CreateDockSite(QWidget *window, QWidget *content);  // Leaves space for tool bars around the content
QWidget *CreateOwnerDrawButton(QWidget *parent);
bool ShowTip(ControlHost *host, QHelpEvent *event);  // Asks the program for the text
QImage ImageOf(HIMAGELIST list, int index);

struct DeviceContext
{
	struct State
	{
		HPEN pen; HBRUSH brush; HFONT font; HBITMAP bitmap;
		COLORREF text = 0, background = 0xFFFFFF, dcPen = 0, dcBrush = 0xFFFFFF;
		int backgroundMode = OPAQUE;
		UINT align = 0;
		POINT pos{};
		bool clipped = false;
		QRegion clip;
	};
	State s;
	std::unique_ptr<CDC> wrapper;
	std::vector<State> saved;
	QImage *target = nullptr;
	MfcWidget *widget = nullptr;
	std::shared_ptr<QImage> overlay;  // For lines above all controls of a main window
	QWidget *window = nullptr;
	bool frame = false;  // Coordinates are relative to the window instead of the client area
	QRect changed;

	DeviceContext();
	QRegion Clip() const;
	QRect Bounds() const { return target ? target->rect() : QRect{}; }
	void Changed(const QRect &rect) { if(widget || window) changed |= rect; }
};
QFont ToQFont(HFONT font);
QImage *ToImage(HBITMAP bitmap);

// Menus are kept as plain data and shown with Qt
struct HMENU__
{
	struct Item { UINT flags = 0, id = 0; HMENU popup = nullptr; std::wstring text; bool isDefault = false; };
	std::vector<Item> items;
	std::vector<QMenuBar *> bars;
	std::unique_ptr<CMenu> wrapper;
	int Find(UINT id, UINT flags, HMENU *owner = nullptr);
	void Changed();
};
HMENU LoadMenuResource(int id);
void ConnectScrollBar(QScrollBar *bar, QObject *context, std::function<void(UINT, int)> send);  // Turns what the user does into SB_ codes
void FillMenuBar(QMenuBar *bar, HMENU menu, HWND frame);
QString LoadStringResource(UINT id);

struct HDROP__ { std::vector<std::wstring> files; };

void InstallKeyboard();
void SetCursorWindow(HWND hwnd);  // SetCursor applies to the window below the mouse
void ApplyWindowsLook(bool dark);
