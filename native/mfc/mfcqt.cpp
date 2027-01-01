// Windows, controls, frames, documents and views of MFC on top of Qt.

#include "mfcqt.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QHash>
#include <QHelpEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QStatusBar>
#include <QTextBlock>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cwctype>

static QString FromWide(const TCHAR *s) { return s ? QString::fromWCharArray(s) : QString{}; }
static CString ToCStr(const QString &s) { return s.toStdWString().c_str(); }

////////////////////////////////////////////////////////////////////////////////
// Errors

void FromQt(const std::function<void()> &code)
{
	try
	{
		code();
	} catch(const NotPorted &e)
	{
		std::fprintf(stderr, "Not ported yet: %s\n", e.what.c_str());
		const QString text = QStringLiteral("This part of OpenMPT does not work on Linux yet.\n\n") + QString::fromStdString(e.what);
		QTimer::singleShot(0, qApp, [text] { ::MessageBox(nullptr, text.toStdWString().c_str(), L"OpenMPT", MB_OK | MB_ICONINFORMATION); });
	} catch(CException *e)
	{
		e->Delete();
		std::fprintf(stderr, "Unhandled exception\n");
	}
}

void AfxNotImplemented(const char *what) { throw NotPorted{what}; }
void AfxAssertFailed(const char *expr, const char *file, int line) { std::fprintf(stderr, "%s:%d: Assertion failed: %s\n", file, line, expr); }
void AfxThrowMemoryException() { throw new CMemoryException; }

////////////////////////////////////////////////////////////////////////////////
// Strings

// Microsoft's printf expects strings in the character type of the format by default
template <typename char_t>
static std::basic_string<char_t> TranslateFormat(const char_t *f)
{
	constexpr bool wide = sizeof(char_t) > 1;
	std::basic_string<char_t> out;
	while(*f)
	{
		out += *f;
		if(*f++ != '%')
			continue;
		if(*f == '%')
		{
			out += *f++;
			continue;
		}
		while(*f && (*f == '-' || *f == '+' || *f == ' ' || *f == '#' || *f == '.' || *f == '*' || (*f >= '0' && *f <= '9')))
			out += *f++;
		bool isLong = false, isShort = false;
		if(f[0] == 'I' && f[1] == '6' && f[2] == '4')
		{
			out += 'l';
			out += 'l';
			f += 3;
		} else if((*f == 'l' || *f == 'h') && (f[1] == 's' || f[1] == 'c'))
			(*f++ == 'l' ? isLong : isShort) = true;
		else if(*f == 'l' && f[1] != 'l')
			f++;  // long has 32 bits
		if(*f == 's' || *f == 'c' || *f == 'S' || *f == 'C')
		{
			const bool opposite = (*f == 'S' || *f == 'C');
			if(isLong || (!isShort && wide != opposite))
				out += 'l';
			out += (*f == 's' || *f == 'S') ? 's' : 'c';
			f++;
		}
	}
	return out;
}

static std::wstring Print(const wchar_t *format, va_list args)
{
	const std::wstring f = TranslateFormat(format);
	for(size_t size = 256; size <= (size_t(1) << 24); size *= 4)
	{
		std::wstring buffer(size, 0);
		va_list copy;
		va_copy(copy, args);
		const int length = ::vswprintf(buffer.data(), size, f.c_str(), copy);
		va_end(copy);
		if(length >= 0)
			return buffer.substr(0, static_cast<size_t>(length));
	}
	return {};
}
static std::string Print(const char *format, va_list args)
{
	const std::string f = TranslateFormat(format);
	va_list copy;
	va_copy(copy, args);
	const int length = std::vsnprintf(nullptr, 0, f.c_str(), copy);
	va_end(copy);
	std::string buffer(static_cast<size_t>(std::max(length, 0)), 0);
	std::vsnprintf(buffer.data(), buffer.size() + 1, f.c_str(), args);
	return buffer;
}
template <typename char_t>
void CStringT<char_t>::Format(const char_t *format, ...)
{
	va_list args;
	va_start(args, format);
	m_str = Print(format, args);
	va_end(args);
}
template <typename char_t>
void CStringT<char_t>::AppendFormat(const char_t *format, ...)
{
	va_list args;
	va_start(args, format);
	m_str += Print(format, args);
	va_end(args);
}
template <typename char_t>
CStringT<char_t> &CStringT<char_t>::MakeLower()
{
	for(char_t &c : m_str)
		c = static_cast<char_t>(sizeof(char_t) > 1 ? std::towlower(static_cast<wint_t>(c)) : (c >= 'A' && c <= 'Z') ? c + 32 : c);
	return *this;
}
template <typename char_t>
CStringT<char_t> &CStringT<char_t>::MakeUpper()
{
	for(char_t &c : m_str)
		c = static_cast<char_t>(sizeof(char_t) > 1 ? std::towupper(static_cast<wint_t>(c)) : (c >= 'a' && c <= 'z') ? c - 32 : c);
	return *this;
}
template <typename char_t>
BOOL CStringT<char_t>::LoadString(UINT id)
{
	const QString text = LoadStringResource(id);
	if constexpr(sizeof(char_t) > 1)
		m_str = text.toStdWString();
	else
		m_str = text.toStdString();
	return !text.isEmpty();
}
template class CStringT<wchar_t>;
template class CStringT<char>;

int wsprintf(TCHAR *buffer, const TCHAR *format, ...)
{
	va_list args;
	va_start(args, format);
	const std::wstring text = Print(format, args);
	va_end(args);
	return CopyOut(text, buffer, 1024);
}

////////////////////////////////////////////////////////////////////////////////
// ControlHost

static QHash<const QWidget *, ControlHost *> &Hosts()
{
	static QHash<const QWidget *, ControlHost *> hosts;
	return hosts;
}

ControlHost::ControlHost(QWidget *widget, int id, DWORD style, std::wstring className)
	: QObject{widget}
	, m_widget{widget}
	, m_edit{qobject_cast<QLineEdit *>(widget)}
	, m_id{id}
	, m_style{style}
	, m_className{std::move(className)}
{
	Hosts()[widget] = this;
	widget->installEventFilter(this);
	if(m_edit)
		connect(m_edit, &QLineEdit::textChanged, this, [this] { NotifyParent(EN_UPDATE); NotifyParent(EN_CHANGE); });
}

ControlHost::~ControlHost()
{
	Hosts().remove(m_widget);
	if(m_wnd)
		m_wnd->m_hWnd = nullptr;
}

void ControlHost::Detach()
{
	Hosts().remove(m_widget);
	for(const auto &timer : m_timers)
		timer.second->stop();
	if(CWnd *wnd = std::exchange(m_wnd, nullptr))
	{
		wnd->m_hWnd = nullptr;
		wnd->PostNcDestroy();
	}
}

ControlHost *ControlHost::Of(const QWidget *widget) { return widget ? Hosts().value(widget) : nullptr; }

ControlHost *ControlHost::Nearest(QWidget *widget)
{
	for(; widget; widget = widget->isWindow() ? nullptr : widget->parentWidget())
	{
		if(ControlHost *host = Of(widget))
			return host;
	}
	return nullptr;
}

static void CollectChildren(const QWidget *widget, std::vector<ControlHost *> &out)
{
	for(QObject *object : widget->children())
	{
		auto child = qobject_cast<QWidget *>(object);
		if(!child || (child->isWindow() && !qobject_cast<QMdiSubWindow *>(child)))
			continue;
		if(ControlHost *host = ControlHost::Of(child))
			out.push_back(host);
		else
			CollectChildren(child, out);
	}
}
std::vector<ControlHost *> ControlHost::Children() const
{
	std::vector<ControlHost *> children;
	CollectChildren(m_widget, children);
	// Group boxes are behind the other controls for Qt, but the program expects the order of the template
	if(dynamic_cast<NativeDialog *>(m_widget))
		std::stable_sort(children.begin(), children.end(), [](const ControlHost *a, const ControlHost *b) { return a->m_order < b->m_order; });
	return children;
}
ControlHost *ControlHost::Find(const QWidget *parent, int id)
{
	std::vector<ControlHost *> children;
	CollectChildren(parent, children);
	const auto it = std::find_if(children.begin(), children.end(), [id](const ControlHost *h) { return h->m_id == id; });
	return it != children.end() ? *it : nullptr;
}

CWnd *ControlHost::Wnd()
{
	if(m_wnd)
		return m_wnd;
	if(!m_temporary)
		m_temporary = std::make_unique<CWnd>();
	m_temporary->m_hWnd = Handle();
	return m_temporary.get();
}

LRESULT ControlHost::Dispatch(UINT message, WPARAM wParam, LPARAM lParam)
{
	return m_wnd ? m_wnd->WindowProc(message, wParam, lParam) : DefaultProc(message, wParam, lParam);
}
void ControlHost::DispatchEvent(UINT message, WPARAM wParam, LPARAM lParam)
{
	FromQt([=, this] { Dispatch(message, wParam, lParam); });
}

bool ControlHost::PreTranslate(UINT message, WPARAM wParam, LPARAM lParam)
{
	bool result = false;
	FromQt([&] {
		MSG msg{};
		msg.hwnd = Handle();
		msg.message = message;
		msg.wParam = wParam;
		msg.lParam = lParam;
		msg.time = GetTickCount();
		GetCursorPos(&msg.pt);
		CWinApp *app = AfxGetApp();
		if(app && app->PreTranslateMessage(&msg))
		{
			result = true;
			return;
		}
		CWnd *main = AfxGetMainWnd();
		for(ControlHost *host = this; host; host = Of(host->m_widget->isWindow() ? nullptr : GetParent(host->Handle())))
		{
			const QPointer<ControlHost> alive{host};
			if(host->m_wnd && host->m_wnd->PreTranslateMessage(&msg))
			{
				result = true;
				return;
			}
			if(!alive)
			{
				result = true;
				return;
			}
			if(host->m_wnd && host->m_wnd == main)
				return;
			// Input for a dialog in its own window ends there (IsDialogMessage)
			if(host->m_widget->isWindow() && host->m_className == L"#32770")
				return;
		}
		if(main && main->PreTranslateMessage(&msg))
			result = true;
	});
	return result;
}

void ControlHost::NotifyParent(UINT code)
{
	if(ControlHost *parent = Of(GetParent(Handle())))
		parent->DispatchEvent(WM_COMMAND, static_cast<WPARAM>((code << 16) | (static_cast<UINT>(m_id) & 0xFFFF)), reinterpret_cast<LPARAM>(Handle()));
}

QString ControlHost::Text() const
{
	if(m_edit)
		return m_edit->text();
	if(auto text = qobject_cast<QPlainTextEdit *>(m_widget))
		return text->toPlainText().replace('\n', "\r\n");
	if(auto combo = qobject_cast<QComboBox *>(m_widget))
		return combo->currentText();
	if(m_widget->isWindow() || !m_widget->metaObject()->indexOfProperty("text"))
		return m_widget->windowTitle();
	const QVariant text = m_widget->property("text");
	return text.isValid() ? text.toString() : m_widget->windowTitle();
}

void ControlHost::SetText(const QString &text)
{
	if(auto multiLine = qobject_cast<QPlainTextEdit *>(m_widget))
		multiLine->setPlainText(QString{text}.remove('\r'));
	else if(auto combo = qobject_cast<QComboBox *>(m_widget))
		combo->setEditText(text);
	else if(m_edit)
	{
		// Unlike Qt, Windows always notifies the dialog, even if the text stays the same, and shows the start of the text.
		{
			const QSignalBlocker blocker{m_edit};
			m_edit->setText(text);
			m_edit->setCursorPosition(0);
		}
		NotifyParent(EN_UPDATE);
		NotifyParent(EN_CHANGE);
	} else if(m_widget->metaObject()->indexOfProperty("text") >= 0)
		m_widget->setProperty("text", text);
	else
		m_widget->setWindowTitle(text);
}

LRESULT ControlHost::DefaultProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	if(LRESULT result = 0; auto own = dynamic_cast<MfcWidget *>(m_widget))
	{
		if(own->ControlMessage(message, wParam, lParam, result))
			return result;
	}
	switch(message)
	{
	case WM_CLOSE:
		::DestroyWindow(Handle());
		return 0;
	case WM_SETCURSOR:
		if(dynamic_cast<MfcWidget *>(m_widget))
			SetCursor(LoadCursor(nullptr, IDC_ARROW));
		return 0;
	case WM_ERASEBKGND:
		if(dynamic_cast<MfcWidget *>(m_widget))
		{
			RECT rect;
			GetClipBox(reinterpret_cast<HDC>(wParam), &rect);
			FillRect(reinterpret_cast<HDC>(wParam), &rect, GetSysColorBrush(COLOR_BTNFACE));
		}
		return 1;
	case WM_PAINT:
		if(auto own = dynamic_cast<MfcWidget *>(m_widget))
		{
			const DWORD type = m_className == L"Static" ? m_style & 0x1F : 0;
			CPaintDC dc{Wnd()};
			if(type >= SS_BLACKRECT && type <= SS_WHITERECT)
				dc.FillSolidRect(CRect{0, 0, own->viewport()->width(), own->viewport()->height()}, GetSysColor(type == SS_BLACKRECT ? COLOR_WINDOWFRAME : type == SS_GRAYRECT ? COLOR_BTNSHADOW : COLOR_WINDOW));
		}
		return 0;
	case WM_RBUTTONUP:
	{
		POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		ClientToScreen(Handle(), &pt);
		return Dispatch(WM_CONTEXTMENU, reinterpret_cast<WPARAM>(Handle()), MAKELPARAM(pt.x, pt.y));
	}
	case WM_CONTEXTMENU:
	case WM_MOUSEWHEEL:
	case WM_MOUSEHWHEEL:
		if(ControlHost *parent = m_widget->isWindow() ? nullptr : Of(GetParent(Handle())))
			return parent->Dispatch(message, wParam, lParam);
		return 0;
	case LVM_INSERTITEMW:
		if(auto list = dynamic_cast<CListCtrl *>(m_wnd))
			return list->InsertItem(reinterpret_cast<const LVITEM *>(lParam));
		break;
	case CB_ADDSTRING:
		if(qobject_cast<QComboBox *>(m_widget))
			return static_cast<CComboBox *>(CWnd::FromHandle(Handle()))->AddString(reinterpret_cast<const TCHAR *>(lParam));
		return CB_ERR;
	case EM_SETLIMITTEXT:
		if(auto edit = qobject_cast<QLineEdit *>(m_widget))
			edit->setMaxLength(wParam ? static_cast<int>(wParam) : 32767);
		return 0;
	case WM_SETFONT:
		m_font = reinterpret_cast<HFONT>(wParam);
		m_widget->setFont(m_font ? ToQFont(m_font) : DialogFont());
		return 0;
	case WM_GETFONT:
		return reinterpret_cast<LRESULT>(m_font);
	case WM_SETTEXT:
		SetText(FromWide(reinterpret_cast<LPCTSTR>(lParam)));
		return TRUE;
	case PBM_SETRANGE32:
	case PBM_SETPOS:
		if(auto bar = qobject_cast<QProgressBar *>(m_widget))
		{
			if(message == PBM_SETPOS)
				bar->setValue(static_cast<int>(wParam));
			else
				bar->setRange(static_cast<int>(wParam), static_cast<int>(lParam));
		}
		return 0;
	case WM_CHAR:
	case WM_PASTE:
	{
		if(!m_edit || m_edit->isReadOnly())
			return 0;
		const char32_t c = static_cast<char32_t>(wParam);
		const QString text = message == WM_CHAR ? QString::fromUcs4(&c, 1) : QApplication::clipboard()->text();
		if(!(m_style & ES_NUMBER) || std::all_of(text.begin(), text.end(), [](QChar ch) { return ch >= u'0' && ch <= u'9'; }))
			m_edit->insert(text);
		return 0;
	}
	default:
		return 0;
	}
}

// Windows asks the drop target of the window first. If it does not want the files, they are sent as WM_DROPFILES.
bool ControlHost::HandleDrop(QEvent *event)
{
	if(!m_acceptFiles && !m_dropTarget)
		return false;
	if(event->type() == QEvent::DragLeave)
	{
		FromQt([this] { if(m_dropTarget) m_dropTarget->OnDragLeave(Wnd()); });
		return true;
	}
	auto drop = static_cast<QDropEvent *>(event);
	if(!drop->mimeData()->hasUrls())
		return false;
	HDROP__ files;
	for(const QUrl &url : drop->mimeData()->urls())
	{
		if(url.isLocalFile())
			files.files.push_back(url.toLocalFile().toStdWString());
	}
	COleDataObject data{&files};
	const CPoint pos{static_cast<int>(drop->position().x()), static_cast<int>(drop->position().y())};
	const DWORD keys = ((drop->modifiers() & Qt::ShiftModifier) ? MK_SHIFT : 0) | ((drop->modifiers() & Qt::ControlModifier) ? MK_CONTROL : 0);
	const QPointer<ControlHost> alive{this};
	bool done = false;
	FromQt([&] {
		DROPEFFECT effect = DROPEFFECT_NONE;
		if(m_dropTarget && event->type() == QEvent::DragEnter)
			m_dropTarget->OnDragEnter(Wnd(), &data, keys, pos);
		if(m_dropTarget)
			effect = m_dropTarget->OnDragOver(Wnd(), &data, keys, pos);
		if(event->type() != QEvent::Drop)
			done = effect != DROPEFFECT_NONE || m_acceptFiles;
		else if(effect != DROPEFFECT_NONE)
			done = m_dropTarget->OnDrop(Wnd(), &data, effect, pos);
		if(event->type() == QEvent::Drop && !done && alive && m_acceptFiles)
		{
			done = true;
			Dispatch(WM_DROPFILES, reinterpret_cast<WPARAM>(&files));
		}
	});
	if(done || event->type() == QEvent::DragEnter)  // Without this, there would be no further events
		drop->acceptProposedAction();
	else
		drop->ignore();
	return true;
}
BOOL COleDataObject::GetData(UINT format, STGMEDIUM *medium) const
{
	*medium = {TYMED_HGLOBAL, reinterpret_cast<HGLOBAL>(m_files)};
	return IsDataAvailable(format);
}
BOOL COleDropTarget::Register(CWnd *wnd)
{
	ControlHost *host = ControlHost::Of(wnd->GetSafeHwnd());
	if(!host)
		return FALSE;
	m_hWnd = wnd->m_hWnd;
	host->m_dropTarget = this;
	host->m_widget->setAcceptDrops(true);
	return TRUE;
}
void COleDropTarget::Revoke()
{
	if(ControlHost *host = ControlHost::Of(m_hWnd); host && host->m_dropTarget == this)
		host->m_dropTarget = nullptr;
	m_hWnd = nullptr;
}
COleDropTarget::~COleDropTarget() { COleDropTarget::Revoke(); }

bool ControlHost::eventFilter(QObject *object, QEvent *event)
{
	switch(event->type())
	{
	case QEvent::Resize:
		// Windows that are drawn by the program have scroll bars, see MfcWidget
		if(!dynamic_cast<MfcWidget *>(m_widget))
		{
			const QWidget *client = m_widget;
			if(auto dialog = dynamic_cast<NativeDialog *>(m_widget))
			{
				dialog->Arrange();
				client = dialog->m_client;
			}
			DispatchEvent(WM_SIZE, m_widget->isMaximized() ? SIZE_MAXIMIZED : SIZE_RESTORED, MAKELPARAM(client->width(), client->height()));
		}
		break;
	case QEvent::Move:
		if(dynamic_cast<NativeDialog *>(m_widget) && m_widget->isWindow())
			DispatchEvent(WM_MOVE, 0, MAKELPARAM(m_widget->x(), m_widget->y()));
		break;
	case QEvent::Show:
	case QEvent::Hide:
		if(!event->spontaneous())
			DispatchEvent(WM_SHOWWINDOW, event->type() == QEvent::Show);
		break;
	case QEvent::ToolTip:
		if(!dynamic_cast<MfcWidget *>(m_widget) && !m_widget->isWindow() && ShowTip(this, static_cast<QHelpEvent *>(event)))
			return true;
		break;
	case QEvent::MouseButtonPress:
		// Dialogs want to know whether the mouse or the keyboard is used
		if(auto mouse = static_cast<QMouseEvent *>(event); !dynamic_cast<MfcWidget *>(m_widget))
		{
			for(ControlHost *host = this; host && !host->m_widget->isWindow(); host = Of(GetParent(host->Handle())))
			{
				if(auto view = dynamic_cast<CView *>(host->m_wnd))
				{
					FromQt([view] { if(CFrameWnd *frame = view->GetParentFrame()) frame->SetActiveView(view); });
					break;
				}
			}
			const QPointer<ControlHost> alive{this};
			const QPoint pos = mouse->position().toPoint();
			if(PreTranslate(mouse->button() == Qt::RightButton ? WM_RBUTTONDOWN : mouse->button() == Qt::MiddleButton ? WM_MBUTTONDOWN : WM_LBUTTONDOWN, 0, MAKELPARAM(pos.x(), pos.y())) || !alive)
				return true;
		}
		break;
	case QEvent::FocusIn:
	case QEvent::FocusOut:
		if(const auto reason = static_cast<QFocusEvent *>(event)->reason(); reason != Qt::PopupFocusReason && reason != Qt::ActiveWindowFocusReason)
		{
			const bool in = event->type() == QEvent::FocusIn;
			if(m_edit)
				NotifyParent(in ? EN_SETFOCUS : EN_KILLFOCUS);
			else if(qobject_cast<QComboBox *>(m_widget))
				NotifyParent(in ? CBN_SETFOCUS : CBN_KILLFOCUS);
		}
		break;
	case QEvent::Close:
		if(!m_wnd || m_className == L"#32770")
			break;
		event->ignore();
		DispatchEvent(WM_CLOSE);
		return true;
	case QEvent::WindowActivate:
	case QEvent::WindowDeactivate:
		if(m_widget->isWindow())
			DispatchEvent(WM_ACTIVATE, event->type() == QEvent::WindowActivate ? WA_ACTIVE : WA_INACTIVE);
		break;
	case QEvent::DragEnter:
	case QEvent::DragMove:
	case QEvent::DragLeave:
	case QEvent::Drop:
		if(HandleDrop(event))
			return true;
		break;
	case QEvent::KeyPress:
		// Lists would search for an item with this name instead of leaving the key to the dialog
		if(static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape && object == m_widget && qobject_cast<QAbstractItemView *>(m_widget))
		{
			event->ignore();
			return true;
		}
		break;
	default:
		break;
	}
	if(!m_edit)
		return false;

	switch(event->type())
	{
	case QEvent::KeyPress:
	{
		auto key = static_cast<QKeyEvent *>(event);
		if(key->matches(QKeySequence::Paste))
		{
			DispatchEvent(WM_PASTE);
			return true;
		}
		const QString text = key->text();
		if(text.isEmpty() || !text.at(0).isPrint() || (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier)))
			return false;  // Cursor movement, deletion, shortcuts...
		const QPointer<ControlHost> alive{this};
		for(const char32_t c : text.toStdU32String())
		{
			if(alive && !PreTranslate(WM_CHAR, c, 1) && alive)
				DispatchEvent(WM_CHAR, c, 1);
		}
		return true;
	}
	case QEvent::MouseButtonRelease:
		return static_cast<QMouseEvent *>(event)->button() == Qt::MiddleButton;  // The X11 selection must not bypass input validation
	case QEvent::ContextMenu:
	{
		QMenu *menu = m_edit->createStandardContextMenu();
		menu->setAttribute(Qt::WA_DeleteOnClose);
		if(auto paste = menu->findChild<QAction *>("edit-paste"))
		{
			paste->disconnect(m_edit);
			connect(paste, &QAction::triggered, this, [this] { DispatchEvent(WM_PASTE); });
		}
		menu->popup(static_cast<QContextMenuEvent *>(event)->globalPos());
		return true;
	}
	default:
		return false;
	}
}

////////////////////////////////////////////////////////////////////////////////
// Windows that are drawn by the program

void ConnectScrollBar(QScrollBar *bar, QObject *context, std::function<void(UINT, int)> send)
{
	QObject::connect(bar, &QScrollBar::actionTriggered, context, [=](int action) {
		UINT code = SB_THUMBTRACK;
		switch(action)
		{
		case QAbstractSlider::SliderSingleStepAdd: code = SB_LINEDOWN; break;
		case QAbstractSlider::SliderSingleStepSub: code = SB_LINEUP; break;
		case QAbstractSlider::SliderPageStepAdd: code = SB_PAGEDOWN; break;
		case QAbstractSlider::SliderPageStepSub: code = SB_PAGEUP; break;
		case QAbstractSlider::SliderToMinimum: code = SB_TOP; break;
		case QAbstractSlider::SliderToMaximum: code = SB_BOTTOM; break;
		}
		const QPointer<QScrollBar> alive{bar};
		send(code, code == SB_THUMBTRACK ? bar->sliderPosition() : 0);
		// The program decides about the new position
		if(alive)
			bar->setSliderPosition(bar->value());
	});
	QObject::connect(bar, &QScrollBar::sliderReleased, context, [=] { send(SB_ENDSCROLL, 0); });
}

MfcWidget::MfcWidget(QWidget *parent)
	: QAbstractScrollArea{parent}
	, m_picture{1, 1, QImage::Format_RGB32}
{
	setFrameShape(QFrame::NoFrame);
	setMouseTracking(true);
	setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	viewport()->setMouseTracking(true);
	viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
	viewport()->setAutoFillBackground(false);
	for(QScrollBar *bar : {horizontalScrollBar(), verticalScrollBar()})
	{
		const UINT message = bar == verticalScrollBar() ? WM_VSCROLL : WM_HSCROLL;
		ConnectScrollBar(bar, this, [=, this](UINT code, int pos) {
			if(ControlHost *host = ControlHost::Of(this))
				host->DispatchEvent(message, static_cast<WPARAM>(MAKELONG(code, pos)));
		});
	}
}

void MfcWidget::InvalidateArea(const QRect &rect)
{
	const QRect visible = rect & viewport()->rect();
	m_update += visible;
	viewport()->update(visible);
}

void MfcWidget::Changed(const QRect &rect)
{
	if(!m_inPaintEvent && !rect.isEmpty())
		viewport()->update(rect);
}

void MfcWidget::FrameChanged(const QRect &rect)
{
	if(!m_inPaintEvent && !rect.isEmpty())
		update(rect);
}

void MfcWidget::UpdateFrame()
{
	ControlHost *host = ControlHost::Of(this);
	if(!host)
		return;
	NCCALCSIZE_PARAMS params{};
	const QPoint pos = mapToGlobal(QPoint{0, 0});
	const RECT window{pos.x(), pos.y(), pos.x() + width(), pos.y() + height()};
	RECT &client = params.rgrc[0];
	client = window;
	FromQt([&] { host->Dispatch(WM_NCCALCSIZE, TRUE, reinterpret_cast<LPARAM>(&params)); });
	const QMargins margins{client.left - window.left, client.top - window.top, window.right - client.right, window.bottom - client.bottom};
	if(!margins.isNull() && m_framePicture.size() != size())
	{
		m_framePicture = QImage{size().expandedTo({1, 1}), QImage::Format_RGB32};
		m_framePicture.fill(palette().color(QPalette::Window));
		update();
	}
	if(margins != m_margins)
	{
		m_margins = margins;
		setViewportMargins(margins);
	}
}

// The strip around the client area. Everything else belongs to the viewport.
bool MfcWidget::FrameMessage(UINT message, QMouseEvent *event)
{
	ControlHost *host = ControlHost::Of(this);
	if(!host || m_margins.isNull())
		return false;
	const QPoint pos = event->globalPosition().toPoint();
	const LPARAM lParam = MAKELPARAM(pos.x(), pos.y());
	const QPointer<ControlHost> alive{host};
	SetCursorWindow(host->Handle());
	FromQt([&] {
		const auto hit = static_cast<WPARAM>(host->Dispatch(WM_NCHITTEST, 0, lParam));
		if(!host->PreTranslate(message, hit, lParam) && alive)
			host->Dispatch(message, hit, lParam);
	});
	return true;
}

bool MfcWidget::event(QEvent *event)
{
	const auto mouse = [&] { return static_cast<QMouseEvent *>(event); };
	switch(event->type())
	{
	case QEvent::Resize:
	case QEvent::Show:
		UpdateFrame();
		break;
	case QEvent::Paint:
		if(ControlHost *host = ControlHost::Of(this); host && !m_margins.isNull())
		{
			m_inPaintEvent = true;
			host->DispatchEvent(WM_NCPAINT, 1);
			m_inPaintEvent = false;
			QPainter{this}.drawImage(0, 0, m_framePicture);
			return true;
		}
		if(frameStyle() == (QFrame::Box | QFrame::Plain))
		{
			const COLORREF color = GetSysColor(COLOR_WINDOWFRAME);
			QPainter p{this};
			p.setPen(QColor{GetRValue(color), GetGValue(color), GetBValue(color)});
			p.drawRect(rect().adjusted(0, 0, -1, -1));
			return true;
		}
		break;
	case QEvent::MouseMove:
		if(FrameMessage(WM_NCMOUSEMOVE, mouse()))
			return true;
		break;
	case QEvent::MouseButtonPress:
		if(mouse()->button() == Qt::LeftButton && FrameMessage(WM_NCLBUTTONDOWN, mouse()))
			return true;
		break;
	case QEvent::MouseButtonRelease:
		if(FrameMessage(mouse()->button() == Qt::LeftButton ? WM_NCLBUTTONUP : WM_NCRBUTTONUP, mouse()))
			return true;
		break;
	case QEvent::MouseButtonDblClick:
		if(mouse()->button() == Qt::LeftButton && FrameMessage(WM_NCLBUTTONDBLCLK, mouse()))
			return true;
		break;
	case QEvent::Leave:
		if(!m_margins.isNull())
		{
			// Windows does not report this, which leaves the last button highlighted
			QMouseEvent outside{QEvent::MouseMove, QPointF{-1, -1}, mapToGlobal(QPointF{-1, -1}), Qt::NoButton, Qt::NoButton, Qt::NoModifier};
			FrameMessage(WM_NCMOUSEMOVE, &outside);
		}
		break;
	case QEvent::ToolTip:
		if(ControlHost *host = ControlHost::Of(this); host && !m_margins.isNull())
		{
			auto help = static_cast<QHelpEvent *>(event);
			QHelpEvent inside{QEvent::ToolTip, viewport()->mapFrom(this, help->pos()), help->globalPos()};
			return ShowTip(host, &inside);
		}
		break;
	default:
		break;
	}
	return QAbstractScrollArea::event(event);
}

void MfcWidget::UpdateSize()
{
	const QSize size = viewport()->size().expandedTo({1, 1});
	if(size == m_picture.size())
		return;
	QImage picture{size, QImage::Format_RGB32};
	picture.fill(0);
	QPainter{&picture}.drawImage(0, 0, m_picture);
	m_picture = picture;
	m_erase = true;
	InvalidateArea(viewport()->rect());
	if(ControlHost *host = ControlHost::Of(this))
		host->DispatchEvent(WM_SIZE, SIZE_RESTORED, MAKELPARAM(size.width(), size.height()));
}

void MfcWidget::PaintNow()
{
	// Showing or hiding a scroll bar in response to a new size changes the size again, which Qt does not report in all cases
	for(int i = 0; i < 4 && viewport()->size() != m_picture.size(); i++)
		UpdateSize();
	ControlHost *host = ControlHost::Of(this);
	if(m_update.isEmpty() || !host)
		return;
	host->DispatchEvent(WM_PAINT);
}

void MfcWidget::ScrollArea(int dx, int dy, const QRect &rect)
{
	const QRect area = rect & m_picture.rect(), target = area.translated(dx, dy) & area;
	if(!target.isEmpty())
	{
		const QImage copy = m_picture.copy(target.translated(-dx, -dy));
		QPainter{&m_picture}.drawImage(target.topLeft(), copy);
	}
	const QRegion moved = (m_update & area).translated(dx, dy) & area;
	m_update = (m_update - area) + moved + (QRegion{area} - target);
	viewport()->update(area);
}

void MfcWidget::paintEvent(QPaintEvent *event)
{
	m_inPaintEvent = true;
	PaintNow();
	m_inPaintEvent = false;
	QPainter{viewport()}.drawImage(event->rect(), m_picture, event->rect());
}

static WPARAM MouseKeys(Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers)
{
	return static_cast<WPARAM>(((buttons & Qt::LeftButton) ? MK_LBUTTON : 0) | ((buttons & Qt::RightButton) ? MK_RBUTTON : 0) | ((buttons & Qt::MiddleButton) ? MK_MBUTTON : 0)
		| ((modifiers & Qt::ShiftModifier) ? MK_SHIFT : 0) | ((modifiers & Qt::ControlModifier) ? MK_CONTROL : 0));
}

void MfcWidget::MouseMessage(UINT message, QMouseEvent *event, WPARAM extra)
{
	ControlHost *host = ControlHost::Of(this);
	if(!host)
		return;
	const QPoint pos = event->position().toPoint();
	const WPARAM wParam = MouseKeys(event->buttons(), event->modifiers()) | (extra << 16);
	const LPARAM lParam = MAKELPARAM(pos.x(), pos.y());
	const QPointer<ControlHost> alive{host};
	if(!host->PreTranslate(message, wParam, lParam) && alive)
		host->DispatchEvent(message, wParam, lParam);
}

bool MfcWidget::viewportEvent(QEvent *event)
{
	ControlHost *host = ControlHost::Of(this);
	const auto button = [&](UINT left, UINT right, UINT middle, UINT other) {
		auto mouse = static_cast<QMouseEvent *>(event);
		switch(mouse->button())
		{
		case Qt::LeftButton: MouseMessage(left, mouse); break;
		case Qt::RightButton: MouseMessage(right, mouse); break;
		case Qt::MiddleButton: MouseMessage(middle, mouse); break;
		case Qt::BackButton: MouseMessage(other, mouse, 1); break;
		case Qt::ForwardButton: MouseMessage(other, mouse, 2); break;
		default: break;
		}
	};
	switch(event->type())
	{
	case QEvent::Resize:
		UpdateSize();
		return true;
	case QEvent::Enter:
		if(!m_margins.isNull())
		{
			auto enter = static_cast<QEnterEvent *>(event);
			QMouseEvent move{QEvent::MouseMove, enter->position(), enter->globalPosition(), Qt::NoButton, Qt::NoButton, Qt::NoModifier};
			FrameMessage(WM_NCMOUSEMOVE, &move);
		}
		return true;
	case QEvent::MouseButtonPress:
		if(host)
		{
			FromQt([&] {
				if(auto view = dynamic_cast<CView *>(host->m_wnd); view && view->GetParentFrame())
					view->GetParentFrame()->SetActiveView(view);
			});
		}
		button(WM_LBUTTONDOWN, WM_RBUTTONDOWN, WM_MBUTTONDOWN, WM_XBUTTONDOWN);
		return true;
	case QEvent::MouseButtonRelease:
		button(WM_LBUTTONUP, WM_RBUTTONUP, WM_MBUTTONUP, WM_XBUTTONUP);
		return true;
	case QEvent::MouseButtonDblClick:
		button(WM_LBUTTONDBLCLK, WM_RBUTTONDBLCLK, WM_MBUTTONDOWN, WM_XBUTTONDOWN);
		return true;
	case QEvent::MouseMove:
		if(host)
			SetCursorWindow(host->Handle());
		if(host && !GetCapture())
		{
			host->DispatchEvent(WM_SETCURSOR, reinterpret_cast<WPARAM>(host->Handle()), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
		}
		MouseMessage(WM_MOUSEMOVE, static_cast<QMouseEvent *>(event));
		return true;
	case QEvent::Leave:
		if(host)
			host->DispatchEvent(WM_MOUSELEAVE);
		return true;
	case QEvent::Wheel:
	{
		auto wheel = static_cast<QWheelEvent *>(event);
		const QPoint pos = wheel->globalPosition().toPoint();
		QPoint delta = wheel->angleDelta();
		if((wheel->modifiers() & Qt::AltModifier) && !delta.y())
			delta = delta.transposed();  // Qt exchanges the directions
		for(const auto &[message, amount] : {std::pair{WM_MOUSEWHEEL, delta.y()}, {WM_MOUSEHWHEEL, -delta.x()}})
		{
			const WPARAM wParam = MouseKeys(wheel->buttons(), wheel->modifiers()) | (static_cast<WPARAM>(amount & 0xFFFF) << 16);
			const LPARAM lParam = MAKELPARAM(pos.x(), pos.y());
			if(amount && ControlHost::Of(this) && !host->PreTranslate(static_cast<UINT>(message), wParam, lParam) && ControlHost::Of(this))
				host->DispatchEvent(static_cast<UINT>(message), wParam, lParam);
		}
		event->accept();
		return true;
	}
	case QEvent::ToolTip:
		return host && ShowTip(host, static_cast<QHelpEvent *>(event));
	case QEvent::ContextMenu:
		if(auto menu = static_cast<QContextMenuEvent *>(event); host && menu->reason() != QContextMenuEvent::Mouse)
			host->DispatchEvent(WM_CONTEXTMENU, reinterpret_cast<WPARAM>(host->Handle()), -1);
		return true;
	case QEvent::DragEnter:
	case QEvent::DragMove:
	case QEvent::DragLeave:
	case QEvent::Drop:
		return host && host->HandleDrop(event);
	default:
		return QAbstractScrollArea::viewportEvent(event);
	}
}

////////////////////////////////////////////////////////////////////////////////
// Message maps

const CRuntimeClass CObject::classCObject{"CObject", nullptr, nullptr};
const CRuntimeClass CWnd::classCWnd{"CWnd", nullptr, &CObject::classCObject};
const CRuntimeClass CFrameWnd::classCFrameWnd{"CFrameWnd", nullptr, &CWnd::classCWnd};
const CRuntimeClass CMDIFrameWnd::classCMDIFrameWnd{"CMDIFrameWnd", nullptr, &CFrameWnd::classCFrameWnd};
const CRuntimeClass CMDIChildWnd::classCMDIChildWnd{"CMDIChildWnd", nullptr, &CFrameWnd::classCFrameWnd};
const CRuntimeClass CDocument::classCDocument{"CDocument", nullptr, &CObject::classCObject};
const CRuntimeClass CView::classCView{"CView", nullptr, &CWnd::classCWnd};
const CRuntimeClass CScrollView::classCScrollView{"CScrollView", nullptr, &CView::classCView};
const CRuntimeClass CFormView::classCFormView{"CFormView", nullptr, &CScrollView::classCScrollView};
static const CWnd &MakeOrder(HWND value)
{
	auto wnd = new CWnd;  // Never destroyed, because it is not a window
	wnd->m_hWnd = value;
	return *wnd;
}
const CWnd &CWnd::wndTop = MakeOrder(HWND_TOP), &CWnd::wndBottom = MakeOrder(HWND_BOTTOM);
const SIZE CScrollView::sizeDefault{0, 0};
const RECT CFrameWnd::rectDefault{0, 0, 0, 0};

const AFX_MSGMAP *CCmdTarget::GetThisMessageMap()
{
	static const AFX_MSGMAP map{nullptr, {}};
	return &map;
}
const AFX_MSGMAP *CCmdTarget::GetMessageMap() const { return GetThisMessageMap(); }

bool CCmdTarget::FindHandler(AFX_MSGMAP_ENTRY::Kind kind, UINT message, int code, UINT id, WPARAM w, LPARAM l, LRESULT &result, bool call)
{
	for(const AFX_MSGMAP *map = GetMessageMap(); map; map = map->baseMap ? map->baseMap() : nullptr)
	{
		for(const AFX_MSGMAP_ENTRY &entry : map->entries)
		{
			if(entry.kind != kind)
				continue;
			const bool matches = (kind == AFX_MSGMAP_ENTRY::Message) ? entry.message == message
				: (kind == AFX_MSGMAP_ENTRY::Reflect) ? entry.code == code
				: (kind == AFX_MSGMAP_ENTRY::UpdateUI || entry.code == code) && id >= entry.id && id <= entry.lastID;
			if(matches && (!call || entry.handler(this, w, l, result)))
				return true;
		}
	}
	return false;
}

BOOL CCmdTarget::OnCmdMsg(UINT id, int code, void *extra, AFX_CMDHANDLERINFO *info)
{
	AFX_CMDINFO command;
	command.id = id;
	command.code = code;
	const bool update = (code == CN_UPDATE_COMMAND_UI);
	if(update)
		command.cmdUI = static_cast<CCmdUI *>(extra);
	LRESULT result = 0;
	const bool found = FindHandler(update ? AFX_MSGMAP_ENTRY::UpdateUI : AFX_MSGMAP_ENTRY::Command, 0, code, id, 0, reinterpret_cast<LPARAM>(&command), result, !info);
	if(found && info)
		info->pTarget = this;
	return found;
}

static int g_waitCursors = 0;
void CCmdTarget::BeginWaitCursor()
{
	if(!g_waitCursors++)
		QApplication::setOverrideCursor(Qt::WaitCursor);
}
void CCmdTarget::EndWaitCursor()
{
	if(g_waitCursors > 0 && !--g_waitCursors)
		QApplication::restoreOverrideCursor();
}
CWaitCursor::CWaitCursor() { CCmdTarget{}.BeginWaitCursor(); }
CWaitCursor::~CWaitCursor() { CCmdTarget{}.EndWaitCursor(); }

////////////////////////////////////////////////////////////////////////////////
// GDI objects

// Objects that were not created through their class. The wrappers do not own them.
template <typename T>
static T *Wrap(HGDIOBJ handle)
{
	static auto &wrappers = *new QHash<HGDIOBJ, T *>;
	if(!handle)
		return nullptr;
	T *&wrapper = wrappers[handle];
	if(!wrapper)
		wrapper = new T;
	wrapper->m_hObject = handle;
	return wrapper;
}
template <typename T>
T *CDC::Select(T *object) { return Wrap<T>(::SelectObject(m_hDC, object->GetSafeHandle())); }
template CPen *CDC::Select(CPen *);
template CBrush *CDC::Select(CBrush *);
template CFont *CDC::Select(CFont *);
template CBitmap *CDC::Select(CBitmap *);
template CGdiObject *CDC::Select(CGdiObject *);
CBrush *CBrush::FromHandle(HBRUSH brush) { return Wrap<CBrush>(brush); }
CFont *CFont::FromHandle(HFONT font) { return Wrap<CFont>(font); }
CGdiObject *CDC::SelectStockObject(int index) { return Wrap<CGdiObject>(::SelectObject(m_hDC, ::GetStockObject(index))); }

BOOL CFont::CreateFont(int height, int width, int escapement, int orientation, int weight, BYTE italic, BYTE underline, BYTE strikeOut, BYTE charSet, BYTE outPrecision, BYTE clipPrecision, BYTE quality, BYTE pitch, LPCTSTR name)
{
	LOGFONT font{};
	font.lfHeight = height;
	font.lfWidth = width;
	font.lfEscapement = escapement;
	font.lfOrientation = orientation;
	font.lfWeight = weight;
	font.lfItalic = italic;
	font.lfUnderline = underline;
	font.lfStrikeOut = strikeOut;
	font.lfCharSet = charSet;
	font.lfOutPrecision = outPrecision;
	font.lfClipPrecision = clipPrecision;
	font.lfQuality = quality;
	font.lfPitchAndFamily = pitch;
	CopyOut(name, font.lfFaceName, static_cast<int>(std::size(font.lfFaceName)));
	return CreateFontIndirect(&font);
}
BOOL CBitmap::CreateBitmap(int width, int height, UINT planes, UINT bitsPerPixel, const void *bits) { return Attach(::CreateBitmap(width, height, planes, bitsPerPixel, bits)); }
BOOL CBitmap::CreateCompatibleBitmap(CDC *dc, int width, int height) { return Attach(::CreateCompatibleBitmap(dc->m_hDC, width, height)); }

CDC *CDC::FromHandle(HDC dc)
{
	if(!dc)
		return nullptr;
	if(!dc->wrapper)
		dc->wrapper = std::make_unique<CDC>();
	dc->wrapper->m_hDC = dc;
	return dc->wrapper.get();
}
CBrush *CDC::GetHalftoneBrush()
{
	static BrushObject brush;
	brush.stock = true;
	brush.halftone = true;
	return CBrush::FromHandle(&brush);
}
void CDC::FillSolidRect(const RECT *r, COLORREF color)
{
	SetBkColor(color);
	BrushObject brush;
	brush.color = color;
	::FillRect(m_hDC, r, &brush);
}
void CDC::Draw3dRect(const RECT *r, COLORREF topLeft, COLORREF bottomRight)
{
	const int w = r->right - r->left, h = r->bottom - r->top;
	FillSolidRect(r->left, r->top, w - 1, 1, topLeft);
	FillSolidRect(r->left, r->top, 1, h - 1, topLeft);
	FillSolidRect(r->right - 1, r->top, 1, h, bottomRight);
	FillSolidRect(r->left, r->bottom - 1, w, 1, bottomRight);
}

CPaintDC::CPaintDC(CWnd *wnd)
	: m_wnd{wnd}
{
	m_hDC = ::GetDC(wnd->m_hWnd);
	m_ps.hdc = m_hDC;
	auto widget = dynamic_cast<MfcWidget *>(ToWidget(wnd->m_hWnd));
	if(!widget)
		return;
	m_hDC->s.clip = std::exchange(widget->m_update, QRegion{});
	m_hDC->s.clipped = true;
	const QRect r = m_hDC->s.clip.boundingRect();
	m_ps.rcPaint = {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
	if(std::exchange(widget->m_erase, false))
		m_ps.fErase = !wnd->SendMessage(WM_ERASEBKGND, reinterpret_cast<WPARAM>(m_hDC));
}
CPaintDC::~CPaintDC() { ::ReleaseDC(m_wnd->m_hWnd, Detach()); }
CClientDC::CClientDC(CWnd *wnd) : m_hWnd{wnd->GetSafeHwnd()} { m_hDC = ::GetDC(m_hWnd); }
CClientDC::~CClientDC() { ::ReleaseDC(m_hWnd, Detach()); }
CWindowDC::CWindowDC(CWnd *wnd) : m_hWnd{wnd->GetSafeHwnd()} { m_hDC = ::GetWindowDC(m_hWnd); }
CWindowDC::~CWindowDC() { ::ReleaseDC(m_hWnd, Detach()); }

CMenu *CMenu::FromHandle(HMENU menu)
{
	if(!menu)
		return nullptr;
	if(!menu->wrapper)
		menu->wrapper = std::make_unique<CMenu>();
	menu->wrapper->m_hMenu = menu;
	return menu->wrapper.get();
}
BOOL CMenu::LoadMenu(UINT id) { return Attach(LoadMenuResource(static_cast<int>(id))); }
int CMenu::GetMenuString(UINT id, CString &text, UINT flags) const
{
	const int length = ::GetMenuString(m_hMenu, id, nullptr, 0, flags);
	::GetMenuString(m_hMenu, id, text.GetBufferSetLength(length + 1), length + 1, flags);
	text.ReleaseBuffer();
	return length;
}
BOOL CMenu::TrackPopupMenu(UINT flags, int x, int y, CWnd *wnd, const RECT *rect) { return ::TrackPopupMenu(m_hMenu, flags, x, y, 0, wnd->GetSafeHwnd(), rect); }

////////////////////////////////////////////////////////////////////////////////
// CWnd

CWnd::~CWnd()
{
	if(ControlHost *host = ControlHost::Of(m_hWnd); host && host->m_wnd == this)
		host->m_wnd = nullptr;
}

CWnd *CWnd::FromHandle(HWND hwnd)
{
	ControlHost *host = ControlHost::Of(hwnd);
	return host ? host->Wnd() : nullptr;
}
CWnd *CWnd::FromHandlePermanent(HWND hwnd)
{
	ControlHost *host = ControlHost::Of(hwnd);
	return host ? host->m_wnd : nullptr;
}

BOOL CWnd::SubclassWindow(HWND hwnd)
{
	ControlHost *host = ControlHost::Of(hwnd);
	if(!host)
		return FALSE;
	if(host->m_wnd && host->m_wnd != this)
		host->m_wnd->m_hWnd = nullptr;
	host->m_wnd = this;
	m_hWnd = hwnd;
	PreSubclassWindow();
	return TRUE;
}
HWND CWnd::UnsubclassWindow()
{
	if(ControlHost *host = ControlHost::Of(m_hWnd))
		host->m_wnd = nullptr;
	return std::exchange(m_hWnd, nullptr);
}

BOOL CWnd::Create(LPCTSTR className, LPCTSTR name, DWORD style, const RECT &rect, CWnd *parent, UINT id, CCreateContext *context)
{
	return CreateEx(0, className, name, style | WS_CHILD, rect, parent, id, context);
}

BOOL CWnd::CreateEx(DWORD exStyle, LPCTSTR className, LPCTSTR name, DWORD style, const RECT &rect, CWnd *parent, UINT id, LPVOID param)
{
	CREATESTRUCT cs{};
	cs.lpCreateParams = param;
	cs.hwndParent = parent->GetSafeHwnd();
	cs.x = rect.left;
	cs.y = rect.top;
	cs.cx = rect.right - rect.left;
	cs.cy = rect.bottom - rect.top;
	cs.style = static_cast<LONG>(style);
	cs.dwExStyle = exStyle;
	cs.lpszName = name;
	cs.lpszClass = className;
	if(!PreCreateWindow(cs))
	{
		PostNcDestroy();
		return FALSE;
	}
	style = static_cast<DWORD>(cs.style);

	static constexpr const char *controls[] = {"Button", "Static", "Edit", "ComboBox", "ComboBoxEx32", "ListBox", "ScrollBar", "ToolbarWindow32", "msctls_trackbar32", "msctls_progress32", "msctls_updown32", "SysListView32", "SysTreeView32", "SysTabControl32", "SysLink"};
	const QByteArray type = FromWide(cs.lpszClass).toUtf8(), text = FromWide(cs.lpszName).toUtf8();
	const auto known = std::find_if(std::begin(controls), std::end(controls), [&](const char *c) { return !type.compare(c, Qt::CaseInsensitive); });
	QWidget *parentWidget = ToWidget(cs.hwndParent);
	if(auto dialog = dynamic_cast<NativeDialog *>(parentWidget))
		parentWidget = dialog->m_client;
	ControlHost *host = nullptr;
	if(!type.compare("Static", Qt::CaseInsensitive) && [&] { LRESULT result = 0; return FindHandler(AFX_MSGMAP_ENTRY::Message, WM_PAINT, 0, 0, 0, 0, result, false); }())
	{
		// The program draws the control
		auto area = new MfcWidget{parentWidget};
		if(style & WS_BORDER)
			area->setFrameStyle(QFrame::Box | QFrame::Plain);
		host = new ControlHost{area, static_cast<int>(id), style, L"Static"};
	} else if(known != std::end(controls))
	{
		DialogControl control{*known, text.constData(), static_cast<int>(id), style, 0, 0, cs.cx, cs.cy};
		host = CreateNativeControl(control, parentWidget);
	} else
		host = new ControlHost{new MfcWidget{parentWidget}, static_cast<int>(id), style, FromWide(cs.lpszClass).toStdWString()};
	host->m_exStyle = cs.dwExStyle;
	host->m_widget->setGeometry(cs.x, cs.y, cs.cx, cs.cy);
	SubclassWindow(host->Handle());
	const HWND created = m_hWnd;
	if(host->Dispatch(WM_CREATE, 0, reinterpret_cast<LPARAM>(&cs)) == -1)
	{
		::DestroyWindow(created);
		return FALSE;
	}
	if(auto own = dynamic_cast<MfcWidget *>(host->m_widget))
		own->UpdateFrame();
	if(style & WS_VISIBLE)
		host->m_widget->show();
	return TRUE;
}

BOOL CWnd::DestroyWindow() { return ::DestroyWindow(m_hWnd); }

BOOL CWnd::ModifyStyle(DWORD remove, DWORD add, UINT)
{
	const auto old = GetStyle();
	::SetWindowLongPtr(m_hWnd, GWL_STYLE, static_cast<LONG_PTR>((old & ~remove) | add));
	return old != GetStyle();
}
BOOL CWnd::ModifyStyleEx(DWORD remove, DWORD add, UINT)
{
	const auto old = GetExStyle();
	::SetWindowLongPtr(m_hWnd, GWL_EXSTYLE, static_cast<LONG_PTR>((old & ~remove) | add));
	return old != GetExStyle();
}

CFrameWnd *CWnd::GetParentFrame() const
{
	for(HWND hwnd = ::GetParent(m_hWnd); hwnd; hwnd = ::GetParent(hwnd))
	{
		if(auto frame = dynamic_cast<CFrameWnd *>(FromHandlePermanent(hwnd)))
			return frame;
	}
	return nullptr;
}
CFrameWnd *CWnd::GetTopLevelFrame() const
{
	auto frame = const_cast<CFrameWnd *>(dynamic_cast<const CFrameWnd *>(this));
	if(!frame)
		frame = GetParentFrame();
	while(CFrameWnd *parent = frame ? frame->GetParentFrame() : nullptr)
		frame = parent;
	return frame;
}
CWnd *CWnd::GetTopLevelParent() const { return IsWindow(m_hWnd) ? FromHandle(ToHandle(ToWidget(m_hWnd)->window())) : nullptr; }

void CWnd::GetWindowText(CString &str) const
{
	ControlHost *host = ControlHost::Of(m_hWnd);
	str = host ? ToCStr(host->Text()) : CString{};
}
int CWnd::GetWindowTextLength() const
{
	CString text;
	GetWindowText(text);
	return text.GetLength();
}
int CWnd::GetDlgItemText(int id, CString &text) const
{
	ControlHost *host = ControlHost::Of(::GetDlgItem(m_hWnd, id));
	text = host ? ToCStr(host->Text()) : CString{};
	return text.GetLength();
}
void CWnd::SetDlgItemInt(int id, UINT value, BOOL isSigned)
{
	if(ControlHost *host = ControlHost::Of(::GetDlgItem(m_hWnd, id)))
		host->SetText(isSigned ? QString::number(static_cast<int>(value)) : QString::number(value));
}
UINT CWnd::GetDlgItemInt(int id, BOOL *translated, BOOL isSigned) const
{
	bool ok = false;
	UINT value = 0;
	if(ControlHost *host = ControlHost::Of(::GetDlgItem(m_hWnd, id)))
		value = isSigned ? static_cast<UINT>(host->Text().toInt(&ok)) : host->Text().toUInt(&ok);
	if(translated)
		*translated = ok;
	return value;
}

static QAbstractButton *ButtonOf(HWND hwnd) { return IsWindow(hwnd) ? qobject_cast<QAbstractButton *>(ToWidget(hwnd)) : nullptr; }
static void SetChecked(QAbstractButton *button, bool checked)
{
	if(!button)
		return;
	// Buttons that exclude each other cannot be switched off otherwise
	const bool exclusive = button->autoExclusive();
	button->setAutoExclusive(false);
	button->setChecked(checked);
	button->setAutoExclusive(exclusive);
}
void CWnd::CheckDlgButton(int id, UINT check) { SetChecked(ButtonOf(::GetDlgItem(m_hWnd, id)), check != 0); }
UINT CWnd::IsDlgButtonChecked(int id) const { auto button = ButtonOf(::GetDlgItem(m_hWnd, id)); return button && button->isChecked(); }
int CWnd::GetCheckedRadioButton(int first, int last) const
{
	for(int id = first; id <= last; id++)
	{
		if(IsDlgButtonChecked(id))
			return id;
	}
	return 0;
}
void CWnd::CheckRadioButton(int first, int last, int checked)
{
	for(int id = first; id <= last; id++)
		CheckDlgButton(id, id == checked);
}

void CWnd::SendMessageToDescendants(UINT message, WPARAM w, LPARAM l, BOOL deep, BOOL onlyPermanent)
{
	ControlHost *host = ControlHost::Of(m_hWnd);
	if(!host)
		return;
	for(ControlHost *child : host->Children())
	{
		const HWND hwnd = child->Handle();
		if(child->m_wnd || !onlyPermanent)
			::SendMessage(hwnd, message, w, l);
		if(deep && IsWindow(hwnd))
			child->Wnd()->SendMessageToDescendants(message, w, l, deep, onlyPermanent);
	}
}

CWnd *CWnd::SetActiveWindow()
{
	CWnd *old = GetActiveWindow();
	SetForegroundWindow();
	return old;
}
BOOL CWnd::SetForegroundWindow()
{
	if(!IsWindow(m_hWnd))
		return FALSE;
	ToWidget(m_hWnd)->window()->raise();
	ToWidget(m_hWnd)->window()->activateWindow();
	return TRUE;
}
void CWnd::CenterWindow(CWnd *other)
{
	if(!IsWindow(m_hWnd))
		return;
	QWidget *widget = ToWidget(m_hWnd), *around = other ? ToWidget(other->m_hWnd) : widget->parentWidget();
	if(around)
		widget->move(around->window()->geometry().center() - widget->rect().center());
}
void CWnd::SetRedraw(BOOL redraw)
{
	if(IsWindow(m_hWnd))
		ToWidget(m_hWnd)->setUpdatesEnabled(redraw);
}
void CWnd::ScrollWindow(int dx, int dy, const RECT *rect, const RECT *clip)
{
	auto widget = IsWindow(m_hWnd) ? dynamic_cast<MfcWidget *>(ToWidget(m_hWnd)) : nullptr;
	if(!widget)
		return;
	QRect area = widget->viewport()->rect();
	if(rect)
		area &= QRect{rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top};
	if(clip)
		area &= QRect{clip->left, clip->top, clip->right - clip->left, clip->bottom - clip->top};
	widget->ScrollArea(dx, dy, area);
	if(!rect)
	{
		for(QObject *child : widget->viewport()->children())
			if(auto w = qobject_cast<QWidget *>(child))
				w->move(w->pos() + QPoint{dx, dy});
	}
}
void CWnd::SetFont(CFont *font, BOOL)
{
	if(ControlHost *host = ControlHost::Of(m_hWnd); host && font)
	{
		host->m_font = *font;
		host->m_widget->setFont(ToQFont(host->m_font));
	}
}
CFont *CWnd::GetFont() const
{
	ControlHost *host = ControlHost::Of(m_hWnd);
	return CFont::FromHandle(host && host->m_font ? host->m_font : static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT)));
}
HICON CWnd::SetIcon(HICON icon, BOOL)
{
	if(IsWindow(m_hWnd) && icon && icon->image)
		ToWidget(m_hWnd)->setWindowIcon(QPixmap::fromImage(*static_cast<QImage *>(icon->image.get())));
	return nullptr;
}
CMenu *CWnd::GetMenu() const
{
	ControlHost *host = ControlHost::Of(m_hWnd);
	return host ? CMenu::FromHandle(host->m_menu) : nullptr;
}
BOOL CWnd::SetMenu(CMenu *menu)
{
	ControlHost *host = ControlHost::Of(m_hWnd);
	auto window = host ? qobject_cast<QMainWindow *>(host->m_widget) : nullptr;
	auto dialog = host ? dynamic_cast<NativeDialog *>(host->m_widget) : nullptr;
	if(!window && !dialog)
		return FALSE;
	const HMENU handle = menu ? menu->m_hMenu : nullptr;
	if(dialog && handle == host->m_menu)
		return TRUE;  // Done whenever a menu is about to open
	QMenuBar *bar = window ? window->menuBar() : dialog->MenuBar(true);
	if(host->m_menu)
		std::erase(host->m_menu->bars, bar);
	host->m_menu = handle;
	bar->clear();
	if(host->m_menu)
	{
		host->m_menu->bars.push_back(bar);
		host->m_menu->Changed();
	}
	if(dialog)
		dialog->Arrange();
	return TRUE;
}
void CWnd::DragAcceptFiles(BOOL accept)
{
	if(ControlHost *host = ControlHost::Of(m_hWnd))
	{
		host->m_acceptFiles = accept;
		host->m_widget->setAcceptDrops(accept);
	}
}

static MfcWidget *ScrollWidget(HWND hwnd) { return IsWindow(hwnd) ? dynamic_cast<MfcWidget *>(ToWidget(hwnd)) : nullptr; }
static QScrollBar *BarOf(HWND hwnd, int bar)
{
	if(bar == SB_CTL)
		return IsWindow(hwnd) ? qobject_cast<QScrollBar *>(ToWidget(hwnd)) : nullptr;
	MfcWidget *widget = ScrollWidget(hwnd);
	return !widget ? nullptr : bar == SB_VERT ? widget->verticalScrollBar() : widget->horizontalScrollBar();
}
int CWnd::SetScrollPos(int bar, int pos, BOOL)
{
	QScrollBar *b = BarOf(m_hWnd, bar);
	if(!b)
		return 0;
	const int old = b->value();
	b->setValue(pos);
	return old;
}
BOOL CWnd::SetScrollInfo(int bar, SCROLLINFO *info, BOOL)
{
	QScrollBar *b = BarOf(m_hWnd, bar);
	if(!b)
		return FALSE;
	const int page = (info->fMask & SIF_PAGE) ? static_cast<int>(info->nPage) : b->pageStep();
	if(info->fMask & SIF_RANGE)
	{
		b->setPageStep(page);
		b->setRange(info->nMin, std::max(info->nMin, info->nMax - std::max(page - 1, 0)));
		ShowScrollBar(static_cast<UINT>(bar), b->maximum() > b->minimum());
	}
	if(info->fMask & SIF_POS)
		b->setValue(info->nPos);
	return TRUE;
}
BOOL CWnd::GetScrollInfo(int bar, SCROLLINFO *info, UINT mask)
{
	const QScrollBar *b = BarOf(m_hWnd, bar);
	if(!b)
		return FALSE;
	info->cbSize = sizeof(SCROLLINFO);
	info->fMask = mask;
	info->nMin = b->minimum();
	info->nMax = b->maximum() + std::max(b->pageStep() - 1, 0);
	info->nPage = static_cast<UINT>(b->pageStep());
	info->nPos = b->value();
	info->nTrackPos = b->sliderPosition();
	return TRUE;
}
void CWnd::SetScrollRange(int bar, int min, int max, BOOL redraw)
{
	SCROLLINFO info{sizeof(SCROLLINFO), SIF_RANGE | SIF_PAGE, min, max, 0, 0, 0};
	SetScrollInfo(bar, &info, redraw);
}
void CWnd::GetScrollRange(int bar, int *min, int *max) const
{
	const QScrollBar *b = BarOf(m_hWnd, bar);
	*min = b ? b->minimum() : 0;
	*max = b ? b->maximum() : 0;
}
int CWnd::GetScrollLimit(int bar) { const QScrollBar *b = BarOf(m_hWnd, bar); return b ? b->maximum() : 0; }
void CWnd::ShowScrollBar(UINT bar, BOOL show)
{
	ControlHost *host = ControlHost::Of(m_hWnd);
	MfcWidget *widget = ScrollWidget(m_hWnd);
	if(!widget)
		return;
	const auto policy = show ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff;
	const auto set = [&](DWORD flag) { host->m_style = show ? host->m_style | flag : host->m_style & ~flag; };
	if(bar == SB_VERT || bar == SB_BOTH)
	{
		set(WS_VSCROLL);
		widget->setVerticalScrollBarPolicy(policy);
	}
	if(bar == SB_HORZ || bar == SB_BOTH)
	{
		set(WS_HSCROLL);
		widget->setHorizontalScrollBarPolicy(policy);
	}
}

void CDataExchange::Fail() { throw new CUserException; }
BOOL CWnd::UpdateData(BOOL saveAndValidate)
{
	CDataExchange dx;
	dx.m_bSaveAndValidate = saveAndValidate;
	dx.m_pDlgWnd = this;
	try
	{
		DoDataExchange(&dx);
	} catch(CUserException *e)
	{
		e->Delete();
		return FALSE;
	}
	return TRUE;
}

namespace
{
struct CurrentMessage { CWnd *wnd; UINT message; WPARAM wParam; LPARAM lParam; };
}  // namespace
static std::vector<CurrentMessage> g_messages;

LRESULT CWnd::WindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	struct Entry
	{
		explicit Entry(const CurrentMessage &m) { g_messages.push_back(m); }
		~Entry() { g_messages.pop_back(); }
	} entry{{this, message, wParam, lParam}};

	LRESULT result = 0;
	if(message == WM_COMMAND)
	{
		if(OnCommand(wParam, lParam))
			return 1;
	} else if(message == WM_NOTIFY)
	{
		if(lParam && OnNotify(wParam, lParam, &result))
			return result;
	} else if(FindHandler(AFX_MSGMAP_ENTRY::Message, message, 0, 0, wParam, lParam, result))
	{
		if(message == WM_SIZE && m_hWnd)
			ResizeDynamicLayout();
		return result;
	}
	if(message == WM_SIZE)
		ResizeDynamicLayout();
	return DefWindowProc(message, wParam, lParam);
}

LRESULT CWnd::Default()
{
	if(g_messages.empty())
		return 0;
	const CurrentMessage m = g_messages.back();
	return DefWindowProc(m.message, m.wParam, m.lParam);
}

LRESULT CWnd::DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	ControlHost *host = ControlHost::Of(m_hWnd);
	return host ? host->DefaultProc(message, wParam, lParam) : 0;
}

BOOL CWnd::OnCommand(WPARAM wParam, LPARAM) { return OnCmdMsg(LOWORD(wParam), HIWORD(wParam), nullptr, nullptr); }
BOOL CWnd::OnNotify(WPARAM, LPARAM lParam, LRESULT *result)
{
	AFX_CMDINFO info;
	info.notify = reinterpret_cast<NMHDR *>(lParam);
	info.id = static_cast<UINT>(::GetDlgCtrlID(info.notify->hwndFrom));  // 0 for tooltips
	info.code = static_cast<int>(info.notify->code);
	CWnd *child = FromHandlePermanent(info.notify->hwndFrom);
	const LPARAM data = reinterpret_cast<LPARAM>(&info);
	const bool handled = (child && child->FindHandler(AFX_MSGMAP_ENTRY::Reflect, 0, info.code, 0, 0, data, *result)) || FindHandler(AFX_MSGMAP_ENTRY::Notify, 0, info.code, info.id, 0, data, *result);
	*result = info.result;
	return handled;
}

const AFX_MSGMAP *CWnd::GetThisMessageMap() { return CCmdTarget::GetThisMessageMap(); }
const AFX_MSGMAP *CWnd::GetMessageMap() const { return GetThisMessageMap(); }

////////////////////////////////////////////////////////////////////////////////
// Controls

template <typename T>
static T *Control(const CWnd *wnd) { return IsWindow(wnd->m_hWnd) ? qobject_cast<T *>(ToWidget(wnd->m_hWnd)) : nullptr; }

int CButton::GetCheck() const { auto b = Control<QAbstractButton>(this); return b && b->isChecked(); }
void CButton::SetCheck(int check) { SetChecked(Control<QAbstractButton>(this), check != 0); }

void CEdit::GetSel(int &start, int &end) const
{
	start = end = 0;
	if(auto edit = Control<QLineEdit>(this))
	{
		start = edit->hasSelectedText() ? edit->selectionStart() : edit->cursorPosition();
		end = start + static_cast<int>(edit->selectedText().size());
	} else if(auto text = Control<QPlainTextEdit>(this))
	{
		start = text->textCursor().selectionStart();
		end = text->textCursor().selectionEnd();
	}
}
void CEdit::SetSel(int start, int end, BOOL)
{
	if(auto edit = Control<QLineEdit>(this))
	{
		if(start < 0)
			edit->deselect();
		else
			edit->setSelection(start, end < 0 ? static_cast<int>(edit->text().size()) : end - start);
	}
}
void CEdit::ReplaceSel(const TCHAR *text, BOOL)
{
	if(auto edit = Control<QLineEdit>(this))
		edit->insert(FromWide(text));
	else if(auto multiLine = Control<QPlainTextEdit>(this))
		multiLine->insertPlainText(FromWide(text).remove('\r'));
}
BOOL CEdit::GetModify() const
{
	if(auto text = Control<QPlainTextEdit>(this))
		return text->document()->isModified();
	auto edit = Control<QLineEdit>(this);
	return edit && edit->isModified();
}
void CEdit::SetModify(BOOL modified)
{
	if(auto text = Control<QPlainTextEdit>(this))
		text->document()->setModified(modified);
	else if(auto edit = Control<QLineEdit>(this))
		edit->setModified(modified);
}
int CEdit::LineFromChar(int index) const
{
	auto text = Control<QPlainTextEdit>(this);
	if(!text)
		return 0;
	return text->document()->findBlock(index < 0 ? text->textCursor().selectionStart() : index).blockNumber();
}
int CEdit::LineIndex(int line) const
{
	auto text = Control<QPlainTextEdit>(this);
	if(!text)
		return 0;
	return line < 0 ? text->textCursor().block().position() : text->document()->findBlockByNumber(line).position();
}
UINT CEdit::GetLimitText() const { auto edit = Control<QLineEdit>(this); return edit ? static_cast<UINT>(edit->maxLength()) : 0; }
void CEdit::SetLimitText(UINT size)
{
	if(auto edit = Control<QLineEdit>(this))
		edit->setMaxLength(size ? static_cast<int>(size) : 30000);
}
BOOL CEdit::SetReadOnly(BOOL readOnly)
{
	if(auto edit = Control<QLineEdit>(this))
		edit->setReadOnly(readOnly);
	else if(auto text = Control<QPlainTextEdit>(this))
		text->setReadOnly(readOnly);
	return TRUE;
}

int CComboBox::AddString(LPCTSTR text) { return InsertString(-1, text); }
int CComboBox::InsertString(int index, LPCTSTR text)
{
	auto box = Control<QComboBox>(this);
	if(!box)
		return CB_ERR;
	const QSignalBlocker blocker{box};
	const int current = box->currentIndex(), pos = index < 0 ? box->count() : index;
	const QString edit = box->isEditable() ? box->currentText() : QString{};
	box->insertItem(pos, FromWide(text));
	if(current < 0)
		box->setCurrentIndex(-1);  // Qt selects the first item
	if(box->isEditable())
		box->setEditText(edit);
	return pos;
}
int CComboBox::DeleteString(UINT index) { auto box = Control<QComboBox>(this); if(!box) return CB_ERR; box->removeItem(static_cast<int>(index)); return box->count(); }
void CComboBox::ResetContent() { if(auto box = Control<QComboBox>(this)) { const QSignalBlocker blocker{box}; box->clear(); } }
int CComboBox::GetCount() const { auto box = Control<QComboBox>(this); return box ? box->count() : 0; }
int CComboBox::GetCurSel() const { auto box = Control<QComboBox>(this); return box ? box->currentIndex() : CB_ERR; }
int CComboBox::SetCurSel(int index)
{
	auto box = Control<QComboBox>(this);
	if(!box)
		return CB_ERR;
	const QSignalBlocker blocker{box};
	box->setCurrentIndex(index < box->count() ? index : -1);
	box->update();
	return box->currentIndex();
}
DWORD_PTR CComboBox::GetItemData(int index) const { auto box = Control<QComboBox>(this); return box ? static_cast<DWORD_PTR>(box->itemData(index).toULongLong()) : 0; }
int CComboBox::SetItemData(int index, DWORD_PTR data) { if(auto box = Control<QComboBox>(this)) box->setItemData(index, static_cast<qulonglong>(data)); return 0; }

void CComboBox::Clear() { if(auto box = Control<QComboBox>(this); box && box->lineEdit()) box->lineEdit()->del(); }
static constexpr int ComboImage = Qt::UserRole + 100;
int CComboBoxEx::InsertItem(const COMBOBOXEXITEM *item)
{
	const int pos = InsertString(static_cast<int>(item->iItem), (item->mask & CBEIF_TEXT) ? item->pszText : L"");
	if(pos >= 0 && (item->mask & CBEIF_LPARAM))
		SetItemData(pos, static_cast<DWORD_PTR>(item->lParam));
	if(auto box = Control<QComboBox>(this); box && pos >= 0 && (item->mask & CBEIF_IMAGE))
		box->setItemData(pos, item->iImage, ComboImage);
	return pos;
}
CImageList *CComboBoxEx::SetImageList(CImageList *list)
{
	auto box = Control<QComboBox>(this);
	for(int i = 0; box && i < box->count(); i++)
	{
		if(const QVariant image = box->itemData(i, ComboImage); image.isValid())
			box->setItemIcon(i, QPixmap::fromImage(ImageOf(list->m_hImageList, image.toInt())));
	}
	return nullptr;
}

int CListBox::InsertString(int index, LPCTSTR text)
{
	auto list = Control<QListWidget>(this);
	if(!list)
		return LB_ERR;
	const QSignalBlocker blocker{list};
	const int pos = index < 0 ? list->count() : std::min(index, list->count());
	list->insertItem(pos, FromWide(text));
	return pos;
}
int CListBox::DeleteString(UINT index)
{
	auto list = Control<QListWidget>(this);
	if(!list)
		return LB_ERR;
	const QSignalBlocker blocker{list};
	delete list->takeItem(static_cast<int>(index));
	return list->count();
}
int CListBox::SelItemRange(BOOL select, int first, int last)
{
	for(int i = first; i <= last && i < GetCount(); i++)
		SetSel(i, select);
	return 0;
}
int CListBox::GetCount() const { auto list = Control<QListWidget>(this); return list ? list->count() : 0; }
int CListBox::GetSel(int index) const { auto list = Control<QListWidget>(this); return list && list->item(index) ? list->item(index)->isSelected() : LB_ERR; }
int CListBox::SetSel(int index, BOOL select)
{
	auto list = Control<QListWidget>(this);
	if(!list)
		return LB_ERR;
	const QSignalBlocker blocker{list};
	for(int i = std::max(index, 0); i < (index < 0 ? list->count() : std::min(index + 1, list->count())); i++)
		list->item(i)->setSelected(select);
	return 0;
}
int CListBox::GetSelCount() const { auto list = Control<QListWidget>(this); return list ? static_cast<int>(list->selectedItems().size()) : 0; }
int CListBox::GetSelItems(int max, int *items) const
{
	int found = 0;
	for(int i = 0; i < GetCount() && found < max; i++)
	{
		if(GetSel(i) > 0)
			items[found++] = i;
	}
	return found;
}
int CListBox::AddString(LPCTSTR text)
{
	auto list = Control<QListWidget>(this);
	if(!list)
		return LB_ERR;
	list->addItem(FromWide(text));
	return list->count() - 1;
}
void CListBox::ResetContent() { if(auto list = Control<QListWidget>(this)) { const QSignalBlocker blocker{list}; list->clear(); } }
int CListBox::GetCurSel() const { auto list = Control<QListWidget>(this); return list ? list->currentRow() : LB_ERR; }
int CListBox::SetCurSel(int index) { if(auto list = Control<QListWidget>(this)) { const QSignalBlocker blocker{list}; list->setCurrentRow(index); } return index; }
DWORD_PTR CListBox::GetItemData(int index) const { auto list = Control<QListWidget>(this); return list && list->item(index) ? static_cast<DWORD_PTR>(list->item(index)->data(Qt::UserRole).toULongLong()) : 0; }
int CListBox::SetItemData(int index, DWORD_PTR data) { if(auto list = Control<QListWidget>(this); list && list->item(index)) list->item(index)->setData(Qt::UserRole, static_cast<qulonglong>(data)); return 0; }
void CCheckListBox::SetCheck(int index, int check)
{
	auto list = Control<QListWidget>(this);
	if(!list || !list->item(index))
		return;
	const QSignalBlocker blocker{list};
	list->item(index)->setCheckState(check ? Qt::Checked : Qt::Unchecked);
}
int CCheckListBox::GetCheck(int index) const
{
	auto list = Control<QListWidget>(this);
	return list && list->item(index) && list->item(index)->checkState() == Qt::Checked;
}
CWnd *CSpinButtonCtrl::SetBuddy(CWnd *buddy)
{
	auto spin = IsWindow(m_hWnd) ? dynamic_cast<SpinWidget *>(ToWidget(m_hWnd)) : nullptr;
	if(!spin || !buddy || !IsWindow(buddy->m_hWnd))
		return nullptr;
	ControlHost *old = ControlHost::Of(spin->m_buddy);
	QWidget *widget = ToWidget(buddy->m_hWnd);
	if(spin->m_buddy != widget || spin->geometry().left() != widget->geometry().right())
	{
		// Takes the right end of the field
		QRect rect = widget->geometry();
		spin->setGeometry(rect.right() - 16, rect.top(), 17, rect.height());
		rect.setRight(spin->geometry().left());
		widget->setGeometry(rect);
	}
	spin->m_buddy = widget;
	return old ? CWnd::FromHandle(old->Handle()) : nullptr;
}
HICON CStatic::SetIcon(HICON icon)
{
	auto label = Control<QLabel>(this);
	if(label)
		label->setFrameStyle(QFrame::NoFrame);
	if(label)
		label->setPixmap(icon ? QPixmap::fromImage(*static_cast<const QImage *>(icon->image.get())) : QPixmap{});
	return nullptr;
}
int CListBox::GetItemRect(int index, RECT *rect) const
{
	auto list = Control<QListWidget>(this);
	if(!list || !list->item(index))
		return LB_ERR;
	const QRect r = list->visualItemRect(list->item(index));
	*rect = {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
	return 0;
}

static SpinWidget *Spin(const CWnd *wnd) { return IsWindow(wnd->m_hWnd) ? dynamic_cast<SpinWidget *>(ToWidget(wnd->m_hWnd)) : nullptr; }
int CSpinButtonCtrl::GetPos32(BOOL *error) const
{
	SpinWidget *spin = Spin(this);
	if(error)
		*error = !spin;
	if(!spin)
		return 0;
	if(ControlHost *buddy = ControlHost::Of(spin->m_buddy))
	{
		bool ok = false;
		const int pos = buddy->Text().toInt(&ok);
		if(error)
			*error = !ok;
		if(ok)
			spin->m_pos = std::clamp(pos, std::min(spin->m_min, spin->m_max), std::max(spin->m_min, spin->m_max));
	}
	return spin->m_pos;
}
int CSpinButtonCtrl::GetPos() const { return static_cast<short>(GetPos32()); }
int CSpinButtonCtrl::SetPos32(int pos) { SpinWidget *spin = Spin(this); if(!spin) return 0; const int old = spin->m_pos; spin->SetPos(pos); return old; }
int CSpinButtonCtrl::SetPos(int pos) { return SetPos32(pos); }
void CSpinButtonCtrl::SetRange32(int low, int high) { if(SpinWidget *spin = Spin(this)) { spin->m_min = low; spin->m_max = high; } }
void CSpinButtonCtrl::SetRange(short low, short high) { SetRange32(low, high); }
void CSpinButtonCtrl::GetRange32(int &low, int &high) const { if(const SpinWidget *spin = Spin(this)) { low = spin->m_min; high = spin->m_max; } }
BOOL CSpinButtonCtrl::SetAccel(int count, UDACCEL *accel) { SpinWidget *spin = Spin(this); if(spin) spin->m_accel.assign(accel, accel + count); return spin != nullptr; }

int CSliderCtrl::GetPos() const { auto slider = Control<QSlider>(this); return slider ? slider->value() : 0; }
void CSliderCtrl::SetPos(int pos) { if(auto slider = Control<QSlider>(this)) { const QSignalBlocker blocker{slider}; slider->setValue(pos); } }
void CSliderCtrl::SetRange(int min, int max, BOOL) { if(auto slider = Control<QSlider>(this)) { const QSignalBlocker blocker{slider}; slider->setRange(min, max); } }
void CSliderCtrl::SetTicFreq(int freq) { if(auto slider = Control<QSlider>(this)) slider->setTickInterval(freq); }
int CSliderCtrl::SetLineSize(int size) { if(auto slider = Control<QSlider>(this)) slider->setSingleStep(size); return 0; }
int CSliderCtrl::SetPageSize(int size) { if(auto slider = Control<QSlider>(this)) slider->setPageStep(size); return 0; }

BOOL CToolTipCtrl::Create(CWnd *, DWORD) { return TRUE; }
void CToolTipCtrl::Pop() { QToolTip::hideText(); }


////////////////////////////////////////////////////////////////////////////////
// Status bar

namespace
{
struct Pane : QLabel
{
	using QLabel::QLabel;
	UINT id = 0;
};
struct PaneCmdUI : CCmdUI
{
	Pane *pane = nullptr;
	void Enable(BOOL on) override { pane->setEnabled(on); }
	void SetText(LPCTSTR text) override
	{
		if(const QString t = FromWide(text); pane->text() != t)
			pane->setText(t);
	}
};
}  // namespace
static QList<Pane *> Panes(const CWnd *bar)
{
	QList<Pane *> panes;
	if(IsWindow(bar->m_hWnd))
	{
		for(QObject *child : ToWidget(bar->m_hWnd)->children())
			if(auto pane = dynamic_cast<Pane *>(child))
				panes.push_back(pane);
	}
	return panes;
}
BOOL CStatusBar::Create(CWnd *parent, DWORD style, UINT id)
{
	auto window = qobject_cast<QMainWindow *>(ToWidget(parent->m_hWnd));
	auto host = new ControlHost{window->statusBar(), static_cast<int>(id), style, L"msctls_statusbar32"};
	host->m_widget->setFont(DialogFont());
	return SubclassWindow(host->Handle());
}
BOOL CStatusBar::SetIndicators(const UINT *ids, int count)
{
	auto bar = Control<QStatusBar>(this);
	for(int i = 0; i < count; i++)
	{
		auto pane = new Pane{bar};
		pane->id = ids[i];
		pane->setTextFormat(Qt::PlainText);
		if(i)
			bar->addPermanentWidget(pane);
		else
			bar->addWidget(pane, 1);
	}
	return TRUE;
}
void CStatusBar::SetPaneInfo(int index, UINT id, UINT style, int width)
{
	Pane *pane = Panes(this).value(index);
	if(!pane)
		return;
	pane->id = id;
	if(!(style & SBPS_STRETCH))
		pane->setFixedWidth(width + 6);
}
int CStatusBar::CommandToIndex(UINT id) const
{
	const auto panes = Panes(this);
	for(int i = 0; i < panes.size(); i++)
	{
		if(panes[i]->id == id)
			return i;
	}
	return -1;
}
CString CStatusBar::GetPaneText(int index) const { Pane *pane = Panes(this).value(index); return pane ? ToCStr(pane->text()) : CString{}; }
BOOL CStatusBar::SetPaneText(int index, LPCTSTR text, BOOL)
{
	Pane *pane = Panes(this).value(index);
	if(pane)
		pane->setText(FromWide(text));
	return pane != nullptr;
}
void CStatusBar::OnUpdateCmdUI(CFrameWnd *frame, BOOL)
{
	UINT index = 0;
	for(Pane *pane : Panes(this))
	{
		PaneCmdUI ui;
		ui.m_nID = pane->id;
		ui.m_nIndex = index++;
		ui.m_pOther = this;
		ui.pane = pane;
		if(pane->id)
			frame->OnCmdMsg(pane->id, CN_UPDATE_COMMAND_UI, &ui, nullptr);
	}
}

////////////////////////////////////////////////////////////////////////////////
// CDialog

CDialog::~CDialog()
{
	if(m_hWnd)
		::DestroyWindow(m_hWnd);
}

BOOL CDialog::Create(UINT id, CWnd *parent)
{
	const DialogTemplate *tmpl = FindDialogTemplate(static_cast<int>(id));
	if(!tmpl)
		return FALSE;
	if(!parent)
		parent = m_pParentWnd ? m_pParentWnd : AfxGetMainWnd();
	auto dialog = new NativeDialog{*tmpl, IsWindow(parent->GetSafeHwnd()) ? ToWidget(parent->m_hWnd) : nullptr};
	SubclassWindow((new ControlHost{dialog, 0, tmpl->style, L"#32770"})->Handle());
	dialog->setModal(m_modal);  // Some dialogs already show themselves in OnInitDialog
	m_lpszTemplateName = MAKEINTRESOURCE(id);
	OnInitDialog();
	if(m_hWnd && (tmpl->style & WS_THICKFRAME))
	{
		MINMAXINFO info{};
		SendMessage(WM_GETMINMAXINFO, 0, reinterpret_cast<LPARAM>(&info));
		if(m_hWnd && info.ptMinTrackSize.x > 0)
			dialog->setMinimumSize(info.ptMinTrackSize.x, info.ptMinTrackSize.y);
	}
	if(m_hWnd && (tmpl->style & WS_VISIBLE))
		dialog->show();
	return m_hWnd != nullptr;
}

INT_PTR CDialog::DoModal()
{
	m_ended = false;
	m_modal = true;
	const BOOL created = Create(m_templateID, m_pParentWnd);
	m_modal = false;
	if(!created)
		return -1;
	auto dialog = static_cast<QDialog *>(ToWidget(m_hWnd));
	const int result = m_ended ? m_endResult : dialog->exec();  // Some dialogs already know the answer while they open
	if(m_hWnd)
		DestroyWindow();
	return result;
}

void CDialog::NextDlgCtrl() const { ::SetFocus(::GetNextDlgTabItem(m_hWnd, ::GetFocus(), FALSE)); }
void CDialog::EndDialog(int result)
{
	m_ended = true;
	m_endResult = result;
	if(IsWindow(m_hWnd))
		static_cast<QDialog *>(ToWidget(m_hWnd))->done(result);
}

BOOL CMFCDynamicLayoutData::ReadResource(void *data, UINT size)
{
	const int *values = static_cast<const int *>(data);
	for(UINT i = 0; i + 4 <= size / sizeof(int); i += 4)
		m_listCtrls.items.push_back({{values[i], values[i + 1]}, {{values[i + 2], values[i + 3]}}});
	return TRUE;
}

BOOL CDialog::OnInitDialog()
{
	UpdateData(FALSE);
	return TRUE;
}

BOOL CDialog::OnCommand(WPARAM wParam, LPARAM lParam)
{
	if(CWnd::OnCommand(wParam, lParam))
		return TRUE;
	if(HIWORD(wParam) != BN_CLICKED)
		return FALSE;
	if(LOWORD(wParam) == IDOK)
		OnOK();
	else if(LOWORD(wParam) == IDCANCEL)
		OnCancel();
	else
		return FALSE;
	return TRUE;
}

void DDX_Control(CDataExchange *dx, int id, CWnd &ctrl)
{
	if(!ctrl.m_hWnd && !ctrl.SubclassDlgItem(static_cast<UINT>(id), dx->m_pDlgWnd))
		std::fprintf(stderr, "Control %d is missing\n", id);
}
void DDX_Check(CDataExchange *dx, int id, int &value)
{
	if(dx->m_bSaveAndValidate)
		value = static_cast<int>(dx->m_pDlgWnd->IsDlgButtonChecked(id));
	else
		dx->m_pDlgWnd->CheckDlgButton(id, static_cast<UINT>(value));
}
void DDX_Text(CDataExchange *dx, int id, CString &value)
{
	if(dx->m_bSaveAndValidate)
		dx->m_pDlgWnd->GetDlgItemText(id, value);
	else
		dx->m_pDlgWnd->SetDlgItemText(id, value);
}

////////////////////////////////////////////////////////////////////////////////
// Frames

static QMdiArea *AreaOf(const CWnd *wnd)
{
	auto main = dynamic_cast<const CMDIFrameWnd *>(wnd);
	return main && IsWindow(main->m_hWndMDIClient) ? static_cast<QMdiArea *>(ToWidget(main->m_hWndMDIClient)) : nullptr;
}
static QMdiSubWindow *SubWindow(const CWnd *wnd) { return IsWindow(wnd->GetSafeHwnd()) ? qobject_cast<QMdiSubWindow *>(ToWidget(wnd->m_hWnd)->parentWidget()) : nullptr; }
static ControlHost *HostIn(const QMdiSubWindow *sub) { return sub ? ControlHost::Of(sub->widget()) : nullptr; }

BOOL CFrameWnd::LoadFrame(UINT id, DWORD style, CWnd *parent, CCreateContext *context)
{
	const QStringList texts = LoadStringResource(id).split('\n');
	m_strTitle = ToCStr(texts.value(0));
	CREATESTRUCT cs{};
	cs.lpCreateParams = context;
	cs.lpszName = m_strTitle;
	cs.style = static_cast<LONG>(style | FWS_ADDTOTITLE);
	cs.cx = 1024;
	cs.cy = 720;
	if(!PreCreateWindow(cs))
		return FALSE;

	ControlHost *host = nullptr;
	if(auto main = dynamic_cast<CMDIFrameWnd *>(this))
	{
		auto window = new QMainWindow;
		window->resize(cs.cx, cs.cy);
		window->setContextMenuPolicy(Qt::NoContextMenu);
		auto area = new QMdiArea{window};
		area->setBackground(QApplication::palette().color(QPalette::Dark));
		window->setCentralWidget(CreateDockSite(window, area));
		host = new ControlHost{window, 0, static_cast<DWORD>(cs.style), L"MainFrame"};
		if(HICON icon = ::LoadIcon(nullptr, MAKEINTRESOURCE(id)); icon && icon->image)
			window->setWindowIcon(QPixmap::fromImage(*static_cast<QImage *>(icon->image.get())));
		main->m_hWndMDIClient = (new ControlHost{area, 0, WS_CHILD | WS_VISIBLE, L"MDIClient"})->Handle();
		QObject::connect(area, &QMdiArea::subWindowActivated, host, [previous = QPointer<QMdiSubWindow>{}](QMdiSubWindow *sub) mutable {
			// Qt also reports this when the user switches to another program
			if(!sub || sub == previous)
				return;
			ControlHost *from = HostIn(previous), *to = HostIn(sub);
			const HWND fromHandle = from ? from->Handle() : nullptr, toHandle = to ? to->Handle() : nullptr;
			previous = sub;
			if(from)
				from->DispatchEvent(WM_MDIACTIVATE, reinterpret_cast<WPARAM>(fromHandle), reinterpret_cast<LPARAM>(toHandle));
			if(ControlHost::Of(toHandle))
				to->DispatchEvent(WM_MDIACTIVATE, reinterpret_cast<WPARAM>(fromHandle), reinterpret_cast<LPARAM>(toHandle));
		});
		if(HMENU menu = LoadMenuResource(static_cast<int>(id)))
		{
			SubclassWindow(host->Handle());
			SetMenu(CMenu::FromHandle(menu));
		}
	} else
	{
		QMdiArea *area = AreaOf(parent ? parent : AfxGetMainWnd());
		if(!area)
			return FALSE;
		auto window = new QWidget;
		auto layout = new QVBoxLayout{window};
		layout->setContentsMargins({});
		layout->setSpacing(0);
		QMdiSubWindow *sub = area->addSubWindow(window);
		if(HICON icon = ::LoadIcon(nullptr, MAKEINTRESOURCE(id)); icon && icon->image)
			sub->setWindowIcon(QPixmap::fromImage(*static_cast<QImage *>(icon->image.get())));
		sub->resize(area->size() * 3 / 4);
		host = new ControlHost{window, 0, static_cast<DWORD>(cs.style), L"ChildFrame"};
		cs.cx = sub->width();
		cs.cy = sub->height();
	}
	if(!m_hWnd)
		SubclassWindow(host->Handle());
	const HWND created = m_hWnd;
	if(host->Dispatch(WM_CREATE, 0, reinterpret_cast<LPARAM>(&cs)) == -1)
	{
		::DestroyWindow(created);
		return FALSE;
	}
	return TRUE;
}

LRESULT CFrameWnd::DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	switch(message)
	{
	case WM_CREATE:
	{
		auto cs = reinterpret_cast<LPCREATESTRUCT>(lParam);
		return OnCreateClient(cs, static_cast<CCreateContext *>(cs->lpCreateParams)) ? 0 : -1;
	}
	case WM_CLOSE:
	{
		CDocument *doc = GetActiveDocument();
		if(doc && !doc->CanCloseFrame(this))
			return 0;
		CWinApp *app = AfxGetApp();
		if(app && app->m_pMainWnd == this)
		{
			if(!app->SaveAllModified())
				return 0;
			app->CloseAllDocuments(FALSE);
		} else if(doc)
		{
			bool others = false;
			for(POSITION pos = doc->GetFirstViewPosition(); pos;)
				others |= doc->GetNextView(pos)->GetParentFrame() != this;
			if(!others)
			{
				doc->OnCloseDocument();
				return 0;
			}
			doc->PreCloseFrame(this);
		}
		DestroyWindow();
		if(app && app->m_pMainWnd == this)
			app->m_pMainWnd = nullptr;
		return 0;
	}
	case WM_MDIACTIVATE:
	{
		const bool activate = reinterpret_cast<HWND>(lParam) == m_hWnd;
		if(CView *view = GetActiveView())
			view->OnActivateView(activate, view, view);
		if(CFrameWnd *main = GetParentFrame(); main && activate)
			main->OnUpdateFrameTitle(TRUE);
		return 0;
	}
	case WM_NCDESTROY:
		if(CWinApp *app = AfxGetApp(); app && app->m_pMainWnd == this)
		{
			app->m_pMainWnd = nullptr;
			QCoreApplication::exit();  // quit() would close all windows again
		}
		break;
	}
	return CWnd::DefWindowProc(message, wParam, lParam);
}

void CFrameWnd::ActivateFrame(int cmdShow)
{
	if(QMdiSubWindow *sub = SubWindow(this))
	{
		const bool maximized = [&] { auto active = sub->mdiArea()->currentSubWindow(); return active && active != sub && active->isMaximized(); }();
		if(cmdShow == SW_SHOWMAXIMIZED || (cmdShow == -1 && maximized))
			sub->showMaximized();
		else if(cmdShow == -1 && sub->isMinimized())
			sub->showNormal();
		else
			::ShowWindow(m_hWnd, cmdShow == -1 ? SW_SHOW : cmdShow);
		if(QWidget *content = sub->widget())
			content->show();
		sub->mdiArea()->setActiveSubWindow(sub);
		return;
	}
	::ShowWindow(m_hWnd, cmdShow == -1 ? SW_SHOW : cmdShow);
	SetForegroundWindow();
}
CDocument *CFrameWnd::GetActiveDocument() { return m_activeView ? m_activeView->GetDocument() : nullptr; }
void CFrameWnd::OnUpdateFrameTitle(BOOL addToTitle)
{
	CDocument *doc = GetActiveDocument();
	UpdateFrameTitleForDocument(addToTitle && doc ? doc->GetTitle().GetString() : nullptr);
}
void CFrameWnd::UpdateFrameTitleForDocument(LPCTSTR docName)
{
	CString title = m_strTitle;
	if(docName && *docName)
		title = CString{docName} + L" - " + m_strTitle;
	if(IsWindow(m_hWnd))
		ToWidget(m_hWnd)->setWindowTitle(FromWide(title));
}
void CFrameWnd::SetActiveView(CView *view, BOOL notify)
{
	CView *old = m_activeView;
	if(view == old)
		return;
	m_activeView = nullptr;
	if(old)
		old->OnActivateView(FALSE, view, old);
	if(m_activeView)
		return;
	m_activeView = view;
	if(view && notify)
		view->OnActivateView(TRUE, view, old);
}
CWnd *CFrameWnd::CreateView(CCreateContext *context, UINT id)
{
	auto view = static_cast<CWnd *>(context->m_pNewViewClass->CreateObject());
	if(!view || !view->Create(nullptr, nullptr, WS_CHILD | WS_VISIBLE, {0, 0, 0, 0}, this, id, context))
		return nullptr;
	if(QLayout *layout = ToWidget(m_hWnd)->layout())
		layout->addWidget(ToWidget(view->m_hWnd));
	return view;
}

static void ForEachView(HWND hwnd, const std::function<void(CView *)> &func)
{
	ControlHost *host = ControlHost::Of(hwnd);
	if(!host)
		return;
	for(ControlHost *child : host->Children())
	{
		const HWND handle = child->Handle();
		if(auto view = dynamic_cast<CView *>(child->m_wnd))
			func(view);
		ForEachView(handle, func);
	}
}
void CFrameWnd::InitialUpdateFrame(CDocument *doc, BOOL makeVisible)
{
	CView *view = GetActiveView();
	if(!view)
	{
		ForEachView(m_hWnd, [&](CView *v) { if(!view) view = v; });
		if(view)
			SetActiveView(view, FALSE);
	}
	if(makeVisible)
	{
		ForEachView(m_hWnd, [](CView *v) { v->OnInitialUpdate(); });
		if(view)
			view->OnActivateFrame(WA_INACTIVE, this);
		ActivateFrame(-1);
		if(view)
			view->OnActivateView(TRUE, view, view);
	}
	if(doc)
		doc->UpdateFrameCounts();
	OnUpdateFrameTitle(TRUE);
}
BOOL CFrameWnd::OnCmdMsg(UINT id, int code, void *extra, AFX_CMDHANDLERINFO *info)
{
	if(CView *view = GetActiveView(); view && view->OnCmdMsg(id, code, extra, info))
		return TRUE;
	if(CWnd::OnCmdMsg(id, code, extra, info))
		return TRUE;
	CWinApp *app = AfxGetApp();
	return app && app->OnCmdMsg(id, code, extra, info);
}
BEGIN_MESSAGE_MAP(CFrameWnd, CWnd)
	ON_COMMAND_EX(ID_VIEW_TOOLBAR, &CFrameWnd::OnBarCheck)
	ON_UPDATE_COMMAND_UI(ID_VIEW_TOOLBAR, &CFrameWnd::OnUpdateBarCheck)
	ON_COMMAND_EX(ID_VIEW_STATUS_BAR, &CFrameWnd::OnBarCheck)
	ON_UPDATE_COMMAND_UI(ID_VIEW_STATUS_BAR, &CFrameWnd::OnUpdateBarCheck)
END_MESSAGE_MAP()

CMDIChildWnd *CMDIFrameWnd::MDIGetActive(BOOL *maximized) const
{
	QMdiArea *area = AreaOf(this);
	QMdiSubWindow *sub = area ? area->currentSubWindow() : nullptr;
	if(maximized)
		*maximized = sub && sub->isMaximized();
	ControlHost *host = HostIn(sub);
	return host ? dynamic_cast<CMDIChildWnd *>(host->m_wnd) : nullptr;
}
CFrameWnd *CMDIFrameWnd::GetActiveFrame()
{
	CMDIChildWnd *child = MDIGetActive();
	return child ? static_cast<CFrameWnd *>(child) : this;
}
void CMDIFrameWnd::MDIActivate(CWnd *child) { if(QMdiSubWindow *sub = SubWindow(child)) AreaOf(this)->setActiveSubWindow(sub); }
void CMDIFrameWnd::MDIMaximize(CWnd *child) { ::ShowWindow(child->m_hWnd, SW_SHOWMAXIMIZED); }
void CMDIFrameWnd::MDIRestore(CWnd *child) { ::ShowWindow(child->m_hWnd, SW_RESTORE); }
void CMDIFrameWnd::MDINext() { if(QMdiArea *area = AreaOf(this)) area->activateNextSubWindow(); }
void CMDIFrameWnd::MDIPrev() { if(QMdiArea *area = AreaOf(this)) area->activatePreviousSubWindow(); }
void CMDIFrameWnd::OnWindowCascade() { AreaOf(this)->cascadeSubWindows(); }
void CMDIFrameWnd::OnWindowTile() { AreaOf(this)->tileSubWindows(); }
void CMDIFrameWnd::OnUpdateWindowMenu(CCmdUI *ui) { ui->Enable(MDIGetActive() != nullptr); }
BOOL CMDIFrameWnd::OnCmdMsg(UINT id, int code, void *extra, AFX_CMDHANDLERINFO *info)
{
	if(CMDIChildWnd *child = MDIGetActive(); child && child->OnCmdMsg(id, code, extra, info))
		return TRUE;
	return CFrameWnd::OnCmdMsg(id, code, extra, info);
}
BEGIN_MESSAGE_MAP(CMDIFrameWnd, CFrameWnd)
	ON_COMMAND(ID_WINDOW_CASCADE, &CMDIFrameWnd::OnWindowCascade)
	ON_COMMAND(ID_WINDOW_TILE_HORZ, &CMDIFrameWnd::OnWindowTile)
	ON_COMMAND(ID_WINDOW_TILE_VERT, &CMDIFrameWnd::OnWindowTile)
	ON_UPDATE_COMMAND_UI(ID_WINDOW_CASCADE, &CMDIFrameWnd::OnUpdateWindowMenu)
	ON_UPDATE_COMMAND_UI(ID_WINDOW_TILE_HORZ, &CMDIFrameWnd::OnUpdateWindowMenu)
	ON_UPDATE_COMMAND_UI(ID_WINDOW_TILE_VERT, &CMDIFrameWnd::OnUpdateWindowMenu)
END_MESSAGE_MAP()

CMDIFrameWnd *CMDIChildWnd::GetMDIFrame() { return dynamic_cast<CMDIFrameWnd *>(GetParentFrame()); }
void CMDIChildWnd::MDIActivate() { if(QMdiSubWindow *sub = SubWindow(this)) sub->mdiArea()->setActiveSubWindow(sub); }
void CMDIChildWnd::MDIMaximize() { ::ShowWindow(m_hWnd, SW_SHOWMAXIMIZED); }
void CMDIChildWnd::MDIRestore() { ::ShowWindow(m_hWnd, SW_RESTORE); }
void CMDIChildWnd::MDIDestroy() { DestroyWindow(); }

////////////////////////////////////////////////////////////////////////////////
// Documents

CDocument::~CDocument()
{
	for(CView *view : m_views)
		view->m_pDocument = nullptr;
	if(m_docTemplate)
		m_docTemplate->RemoveDocument(this);
}
void CDocument::SetTitle(LPCTSTR title)
{
	m_strTitle = title;
	UpdateFrameCounts();
}
void CDocument::SetPathName(LPCTSTR path, BOOL addToMRU)
{
	m_strPathName = path;
	m_bEmbedded = FALSE;
	SetTitle(ToCStr(FromWide(path).section('/', -1)));
	if(addToMRU)
		AfxGetApp()->AddToRecentFileList(path);
}
void CDocument::AddView(CView *view)
{
	m_views.push_back(view);
	view->m_pDocument = this;
	OnChangedViewList();
}
void CDocument::RemoveView(CView *view)
{
	std::erase(m_views, view);
	view->m_pDocument = nullptr;
	if(m_views.empty() && m_bAutoDelete)
		OnCloseDocument();
	else
		UpdateFrameCounts();
}
// Positions are indices that start with 1
POSITION CDocument::GetFirstViewPosition() const { return m_views.empty() ? nullptr : reinterpret_cast<POSITION>(uintptr_t(1)); }
CView *CDocument::GetNextView(POSITION &pos) const
{
	const auto index = reinterpret_cast<uintptr_t>(pos);
	pos = index < m_views.size() ? reinterpret_cast<POSITION>(index + 1) : nullptr;
	return m_views[index - 1];
}
void CDocument::UpdateAllViews(CView *sender, LPARAM hint, CObject *object)
{
	const auto views = m_views;
	for(CView *view : views)
	{
		if(view != sender)
			view->OnUpdate(sender, hint, object);
	}
}
static std::vector<CFrameWnd *> FramesOf(const std::vector<CView *> &views)
{
	std::vector<CFrameWnd *> frames;
	for(CView *view : views)
	{
		CFrameWnd *frame = view->GetParentFrame();
		if(frame && std::find(frames.begin(), frames.end(), frame) == frames.end())
			frames.push_back(frame);
	}
	return frames;
}
void CDocument::UpdateFrameCounts()
{
	const auto frames = FramesOf(m_views);
	for(size_t i = 0; i < frames.size(); i++)
	{
		frames[i]->m_nWindow = frames.size() > 1 ? static_cast<int>(i + 1) : 0;
		frames[i]->OnUpdateFrameTitle(TRUE);
	}
}
void CDocument::SendInitialUpdate()
{
	const auto views = m_views;
	for(CView *view : views)
		view->OnInitialUpdate();
}
void CDocument::OnCloseDocument()
{
	const BOOL autoDelete = std::exchange(m_bAutoDelete, FALSE);
	for(CFrameWnd *frame : FramesOf(m_views))
	{
		PreCloseFrame(frame);
		frame->DestroyWindow();
	}
	m_bAutoDelete = autoDelete;
	DeleteContents();
	if(m_bAutoDelete)
		delete this;
}
BOOL CDocument::CanCloseFrame(CFrameWnd *) { return FramesOf(m_views).size() > 1 || SaveModified(); }
BOOL CDocument::SaveModified()
{
	if(!IsModified())
		return TRUE;
	const CString text = L"Save changes to " + (m_strTitle.IsEmpty() ? CString{L"Untitled"} : m_strTitle) + L"?";
	switch(AfxMessageBox(text, MB_YESNOCANCEL | MB_ICONWARNING))
	{
	case IDYES: return DoFileSave();
	case IDNO: return TRUE;
	default: return FALSE;
	}
}
BOOL CDocument::DoFileSave() { return DoSave(m_strPathName.IsEmpty() ? nullptr : m_strPathName.GetString()); }
void CDocument::OnFileClose()
{
	if(SaveModified())
		OnCloseDocument();
}
BEGIN_MESSAGE_MAP(CDocument, CCmdTarget)
	ON_COMMAND(ID_FILE_CLOSE, &CDocument::OnFileClose)
	ON_COMMAND(ID_FILE_SAVE, &CDocument::OnFileSave)
	ON_COMMAND(ID_FILE_SAVE_AS, &CDocument::OnFileSaveAs)
END_MESSAGE_MAP()

CDocument *CDocTemplate::CreateNewDocument()
{
	auto doc = static_cast<CDocument *>(m_pDocClass->CreateObject());
	AddDocument(doc);
	return doc;
}
CFrameWnd *CDocTemplate::CreateNewFrame(CDocument *doc, CFrameWnd *other)
{
	CCreateContext context;
	context.m_pCurrentFrame = other;
	context.m_pCurrentDoc = doc;
	context.m_pNewViewClass = m_pViewClass;
	context.m_pNewDocTemplate = this;
	auto frame = static_cast<CFrameWnd *>(m_pFrameClass->CreateObject());
	return frame->LoadFrame(m_nIDResource, WS_OVERLAPPEDWINDOW | FWS_ADDTOTITLE, nullptr, &context) ? frame : nullptr;
}
void CDocTemplate::InitialUpdateFrame(CFrameWnd *frame, CDocument *doc, BOOL makeVisible) { frame->InitialUpdateFrame(doc, makeVisible); }

POSITION CDocTemplate::GetFirstDocPosition() const { return m_docs.empty() ? nullptr : reinterpret_cast<POSITION>(uintptr_t(1)); }
CDocument *CDocTemplate::GetNextDoc(POSITION &pos) const
{
	const auto index = reinterpret_cast<uintptr_t>(pos);
	pos = index < m_docs.size() ? reinterpret_cast<POSITION>(index + 1) : nullptr;
	return m_docs[index - 1];
}

void CMultiDocTemplate::SetDefaultTitle(CDocument *doc)
{
	const QString name = LoadStringResource(m_nIDResource).section('\n', 1, 1);
	doc->SetTitle(ToCStr((name.isEmpty() ? QStringLiteral("Untitled") : name) + QString::number(m_nUntitledCount + 1)));
}

CDocument *CMultiDocTemplate::OpenDocumentFile(LPCTSTR path, BOOL addToMRU, BOOL makeVisible)
{
	CDocument *doc = CreateNewDocument();
	const BOOL autoDelete = std::exchange(doc->m_bAutoDelete, FALSE);
	CFrameWnd *frame = CreateNewFrame(doc, nullptr);
	doc->m_bAutoDelete = autoDelete;
	if(!frame)
	{
		delete doc;
		return nullptr;
	}
	bool ok = false;
	if(!path)
	{
		SetDefaultTitle(doc);
		if(!makeVisible)
			doc->m_bEmbedded = TRUE;
		ok = doc->OnNewDocument();
		m_nUntitledCount++;
	} else
	{
		CWaitCursor wait;
		ok = doc->OnOpenDocument(path);
		if(ok)
			doc->SetPathName(path, addToMRU);
	}
	if(!ok)
	{
		frame->DestroyWindow();  // Also deletes the document
		return nullptr;
	}
	InitialUpdateFrame(frame, doc, makeVisible);
	return doc;
}

CDocument *CDocManager::OpenDocumentFile(LPCTSTR path, BOOL addToMRU)
{
	for(CDocTemplate *t : m_templates)
	{
		for(CDocument *doc : t->Documents())
		{
			if(doc->GetPathName() != path)
				continue;
			if(POSITION pos = doc->GetFirstViewPosition())
				doc->GetNextView(pos)->GetParentFrame()->ActivateFrame();
			return doc;
		}
	}
	return m_templates.empty() ? nullptr : m_templates.front()->OpenDocumentFile(path, addToMRU, TRUE);
}
POSITION CDocManager::GetFirstDocTemplatePosition() const { return m_templates.empty() ? nullptr : reinterpret_cast<POSITION>(uintptr_t(1)); }
CDocTemplate *CDocManager::GetNextDocTemplate(POSITION &pos) const
{
	const auto index = reinterpret_cast<uintptr_t>(pos);
	pos = index < m_templates.size() ? reinterpret_cast<POSITION>(index + 1) : nullptr;
	return m_templates[index - 1];
}

////////////////////////////////////////////////////////////////////////////////
// Views

CView::~CView()
{
	if(m_pDocument)
		m_pDocument->RemoveView(this);
}
BOOL CView::OnCmdMsg(UINT id, int code, void *extra, AFX_CMDHANDLERINFO *info)
{
	return CWnd::OnCmdMsg(id, code, extra, info) || (m_pDocument && m_pDocument->OnCmdMsg(id, code, extra, info));
}
LRESULT CView::DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	switch(message)
	{
	case WM_CREATE:
		if(auto context = static_cast<CCreateContext *>(reinterpret_cast<LPCREATESTRUCT>(lParam)->lpCreateParams); context && context->m_pCurrentDoc)
			context->m_pCurrentDoc->AddView(this);
		return 0;
	case WM_DESTROY:
		if(CFrameWnd *frame = GetParentFrame(); frame && frame->GetActiveView() == this)
			frame->SetActiveView(nullptr);
		break;
	case WM_PAINT:
	{
		CPaintDC dc{this};
		OnPrepareDC(&dc);
		OnDraw(&dc);
		return 0;
	}
	}
	return CWnd::DefWindowProc(message, wParam, lParam);
}

void CScrollView::SetScrollSizes(int mapMode, SIZE total, const SIZE &page, const SIZE &line)
{
	const auto part = [](int value, int whole) { return value ? value : std::max(1, whole / 10); };
	m_nMapMode = mapMode;
	m_totalLog = m_totalDev = total;
	m_pageDev = {part(page.cx, total.cx), part(page.cy, total.cy)};
	m_lineDev = {part(line.cx, m_pageDev.cx), part(line.cy, m_pageDev.cy)};
	if(m_hWnd)
		UpdateBars();
}
void CScrollView::GetDeviceScrollSizes(int &mapMode, SIZE &total, SIZE &page, SIZE &line) const { mapMode = m_nMapMode; total = m_totalDev; page = m_pageDev; line = m_lineDev; }
CPoint CScrollView::GetScrollPosition() const { return {GetScrollPos(SB_HORZ), GetScrollPos(SB_VERT)}; }
void CScrollView::ScrollToPosition(POINT pt) { const CPoint now = GetScrollPosition(); OnScrollBy({pt.x - now.x, pt.y - now.y}); }
void CScrollView::UpdateBars()
{
	MfcWidget *widget = ScrollWidget(m_hWnd);
	if(m_bInsideUpdate || !widget)
		return;
	m_bInsideUpdate = TRUE;
	// Each bar takes space that the other one may need
	const int barSize = GetSystemMetrics(SM_CXVSCROLL);
	const QSize full = widget->contentsRect().size();
	bool horizontal = m_totalDev.cx > full.width(), vertical = m_totalDev.cy > full.height();
	horizontal = horizontal || (vertical && m_totalDev.cx > full.width() - barSize);
	vertical = vertical || (horizontal && m_totalDev.cy > full.height() - barSize);
	const CSize client{full.width() - (vertical ? barSize : 0), full.height() - (horizontal ? barSize : 0)};
	const CPoint now = GetScrollPosition(), limit{horizontal ? std::max(m_totalDev.cx - client.cx, 0) : 0, vertical ? std::max(m_totalDev.cy - client.cy, 0) : 0};
	const CPoint pos{std::min(now.x, limit.x), std::min(now.y, limit.y)};
	if(pos != now)
		OnScrollBy({pos.x - now.x, pos.y - now.y});
	SCROLLINFO info{sizeof(SCROLLINFO), SIF_RANGE | SIF_PAGE, 0, horizontal ? m_totalDev.cx - 1 : 0, static_cast<UINT>(std::max(client.cx, 1)), 0, 0};
	SetScrollInfo(SB_HORZ, &info);
	info.nMax = vertical ? m_totalDev.cy - 1 : 0;
	info.nPage = static_cast<UINT>(std::max(client.cy, 1));
	SetScrollInfo(SB_VERT, &info);
	m_bInsideUpdate = FALSE;
}
BOOL CScrollView::OnScroll(UINT code, UINT pos, BOOL doScroll)
{
	const auto target = [&](int bar, UINT c, int page, int line) {
		const int now = GetScrollPos(bar);
		switch(c)
		{
		case SB_TOP: return 0;
		case SB_BOTTOM: return GetScrollLimit(bar);
		case SB_LINEUP: return now - line;
		case SB_LINEDOWN: return now + line;
		case SB_PAGEUP: return now - page;
		case SB_PAGEDOWN: return now + page;
		case SB_THUMBTRACK: return static_cast<int>(pos);
		default: return now;
		}
	};
	const CPoint now = GetScrollPosition();
	const CSize distance{target(SB_HORZ, LOBYTE(code), m_pageDev.cx, m_lineDev.cx) - now.x, target(SB_VERT, HIBYTE(code), m_pageDev.cy, m_lineDev.cy) - now.y};
	const BOOL result = OnScrollBy(distance, doScroll);
	if(result && doScroll)
		UpdateWindow();
	return result;
}
BOOL CScrollView::OnScrollBy(CSize scroll, BOOL doScroll)
{
	const CPoint now = GetScrollPosition();
	const CPoint pos{std::clamp(now.x + scroll.cx, 0, GetScrollLimit(SB_HORZ)), std::clamp(now.y + scroll.cy, 0, GetScrollLimit(SB_VERT))};
	if(pos == now)
		return FALSE;
	if(doScroll)
	{
		ScrollWindow(now.x - pos.x, now.y - pos.y);
		CWnd::SetScrollPos(SB_HORZ, pos.x);
		CWnd::SetScrollPos(SB_VERT, pos.y);
	}
	return TRUE;
}
BOOL CScrollView::DoMouseWheel(UINT flags, short delta, CPoint)
{
	if(flags & (MK_SHIFT | MK_CONTROL))
		return FALSE;
	UINT lines = 3;
	SystemParametersInfo(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
	const bool vertical = (GetStyle() & WS_VSCROLL) != 0;
	const int line = vertical ? m_lineDev.cy : m_lineDev.cx;
	const int distance = -MulDiv(delta, static_cast<int>(lines) * line, WHEEL_DELTA);
	const BOOL result = OnScrollBy(vertical ? CSize{0, distance} : CSize{distance, 0});
	if(result)
		UpdateWindow();
	return result;
}
LRESULT CScrollView::DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	switch(message)
	{
	case WM_SIZE: UpdateBars(); return 0;
	case WM_HSCROLL: OnScroll(MAKEWORD(LOWORD(wParam), 0xFF), HIWORD(wParam)); return 0;
	case WM_VSCROLL: OnScroll(MAKEWORD(0xFF, LOWORD(wParam)), HIWORD(wParam)); return 0;
	case WM_MOUSEWHEEL: return DoMouseWheel(LOWORD(wParam), static_cast<short>(HIWORD(wParam)), CPoint{lParam});
	}
	return CView::DefWindowProc(message, wParam, lParam);
}

////////////////////////////////////////////////////////////////////////////////
// Application

static CWinApp *g_app = nullptr;
CWinApp::CWinApp() { g_app = this; }
CWinApp *AfxGetApp() { return g_app; }
CWnd *AfxGetMainWnd() { return g_app ? g_app->m_pMainWnd : nullptr; }
HINSTANCE AfxGetInstanceHandle() { return nullptr; }
HINSTANCE AfxGetResourceHandle() { return nullptr; }
BOOL AfxOleInit() { return TRUE; }
BOOL AfxInitRichEdit2() { return TRUE; }
LPCTSTR AfxRegisterWndClass(UINT, HCURSOR, HBRUSH, HICON) { return L"AfxWnd"; }
int AfxMessageBox(LPCTSTR text, UINT type, UINT) { return g_app->DoMessageBox(text, type, 0); }
int CWinApp::DoMessageBox(LPCTSTR text, UINT type, UINT) { return ::MessageBox(m_pMainWnd->GetSafeHwnd(), text, L"OpenMPT", type); }

int CWinThread::Run()
{
	QTimer idle;
	QObject::connect(&idle, &QTimer::timeout, &idle, [this] {
		FromQt([this] {
			for(LONG count = 0; count < 4 && OnIdle(count); count++) {}
			auto frame = dynamic_cast<CFrameWnd *>(m_pMainWnd);
			ControlHost *host = frame ? ControlHost::Of(frame->m_hWnd) : nullptr;
			if(!host)
				return;
			for(ControlHost *child : host->Children())
			{
				if(auto bar = dynamic_cast<CControlBar *>(child->m_wnd))
					bar->OnUpdateCmdUI(frame, TRUE);
			}
		});
	});
	idle.start(20);
	if(m_pMainWnd)
		QApplication::exec();
	return ExitInstance();
}

// The settings of MFC itself are in the .ini file of the program
static std::string ProfilePath(const CWinApp *app) { return app->m_pszProfileName ? FromWide(app->m_pszProfileName).toStdString() : std::string{}; }
UINT CWinApp::GetProfileInt(LPCTSTR section, LPCTSTR key, int def)
{
	const std::string path = ProfilePath(this);
	return path.empty() ? static_cast<UINT>(def) : ::GetPrivateProfileInt(section, key, def, path.c_str());
}
BOOL CWinApp::WriteProfileInt(LPCTSTR section, LPCTSTR key, int value)
{
	const std::string path = ProfilePath(this);
	return !path.empty() && ::WritePrivateProfileString(section, key, std::to_wstring(value).c_str(), path.c_str());
}

void CWinApp::ParseCommandLine(CCommandLineInfo &info)
{
	const QStringList args = QApplication::arguments();
	for(qsizetype i = 1; i < args.size(); i++)
	{
		const bool flag = args[i].startsWith('-');  // Not / because that starts a path
		info.ParseParam(args[i].mid(flag ? 1 : 0).toStdWString().c_str(), flag, i + 1 == args.size());
	}
}
BOOL CWinApp::ProcessShellCommand(CCommandLineInfo &info)
{
	return info.m_nShellCommand != CCommandLineInfo::FileOpen || OpenDocumentFile(info.m_strFileName) != nullptr;
}
BOOL CWinApp::SaveAllModified()
{
	for(POSITION pos = m_pDocManager ? GetFirstDocTemplatePosition() : nullptr; pos;)
	{
		const auto docs = GetNextDocTemplate(pos)->Documents();
		for(CDocument *doc : docs)
		{
			if(!doc->SaveModified())
				return FALSE;
		}
	}
	return TRUE;
}
void CWinApp::CloseAllDocuments(BOOL)
{
	for(POSITION pos = m_pDocManager ? GetFirstDocTemplatePosition() : nullptr; pos;)
	{
		const auto docs = GetNextDocTemplate(pos)->Documents();
		for(CDocument *doc : docs)
			doc->OnCloseDocument();
	}
}
HICON CWinApp::LoadIcon(UINT id) const { return ::LoadIcon(nullptr, MAKEINTRESOURCE(id)); }
HCURSOR CWinApp::LoadCursor(UINT id) const { return ::LoadCursor(nullptr, MAKEINTRESOURCE(id)); }
void CWinApp::OnAppExit() { if(m_pMainWnd) m_pMainWnd->SendMessage(WM_CLOSE); }
BEGIN_MESSAGE_MAP(CWinApp, CCmdTarget)
	ON_COMMAND(ID_APP_EXIT, &CWinApp::OnAppExit)
END_MESSAGE_MAP()
