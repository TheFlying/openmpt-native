// Win32 / MFC layer on top of Qt.

#include "mfcqt.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFontDatabase>
#include <QFontInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <locale.h>

////////////////////////////////////////////////////////////////////////////////
// Win32

static int CopyOut(const std::wstring &str, TCHAR *buffer, int size)
{
	if(size <= 0)
		return 0;
	const size_t length = std::min(str.size(), static_cast<size_t>(size - 1));
	std::copy_n(str.data(), length, buffer);
	buffer[length] = 0;
	return static_cast<int>(length);
}

int GetLocaleInfo(LCID, UINT type, TCHAR *buffer, int size)
{
	const QLocale locale = QLocale::system();
	const QString value = (type == LOCALE_SDECIMAL) ? locale.decimalPoint() : (type == LOCALE_SNEGATIVESIGN) ? locale.negativeSign() : QString{};
	return CopyOut(value.toStdWString(), buffer, size) + 1;
}

static std::wstring s_clipboardText;
BOOL IsClipboardFormatAvailable(UINT format) { return format == CF_UNICODETEXT && !QApplication::clipboard()->text().isEmpty(); }
BOOL OpenClipboard(HWND) { return TRUE; }
BOOL CloseClipboard() { return TRUE; }
HANDLE GetClipboardData(UINT)
{
	s_clipboardText = QApplication::clipboard()->text().toStdWString();
	return s_clipboardText.data();
}
void *GlobalLock(HGLOBAL mem) { return mem; }
BOOL GlobalUnlock(HGLOBAL) { return TRUE; }

////////////////////////////////////////////////////////////////////////////////
// Microsoft C runtime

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
// ControlHost

static constexpr char HostProperty[] = "openmptControlHost";

static QWidget *ToWidget(HWND hwnd) { return reinterpret_cast<QWidget *>(hwnd); }
static HWND ToHandle(QWidget *widget) { return reinterpret_cast<HWND>(widget); }

ControlHost::ControlHost(QWidget *widget, int id, DWORD style)
	: QObject{widget}
	, m_widget{widget}
	, m_edit{qobject_cast<QLineEdit *>(widget)}
	, m_id{id}
	, m_style{style}
{
	widget->setProperty(HostProperty, QVariant::fromValue<QObject *>(this));
	if(m_edit)
	{
		widget->installEventFilter(this);
		connect(m_edit, &QLineEdit::textChanged, this, [this] { NotifyParent(EN_UPDATE); NotifyParent(EN_CHANGE); });
	}
}

ControlHost *ControlHost::Of(const QWidget *widget)
{
	return static_cast<ControlHost *>(widget->property(HostProperty).value<QObject *>());
}

ControlHost *ControlHost::Find(const QWidget *dialog, int id)
{
	for(QObject *child : dialog->children())
	{
		if(auto widget = qobject_cast<QWidget *>(child))
		{
			if(ControlHost *host = Of(widget); host && host->m_id == id)
				return host;
		}
	}
	return nullptr;
}

LRESULT ControlHost::Dispatch(UINT message, WPARAM wParam, LPARAM lParam)
{
	return m_wnd ? m_wnd->WindowProc(message, wParam, lParam) : DefaultProc(message, wParam, lParam);
}

LRESULT ControlHost::DefaultProc(UINT message, WPARAM wParam, LPARAM)
{
	if(!m_edit || m_edit->isReadOnly())
		return 0;
	QString text;
	if(message == WM_CHAR)
	{
		const char32_t c = static_cast<char32_t>(wParam);
		text = QString::fromUcs4(&c, 1);
	} else if(message == WM_PASTE)
		text = QApplication::clipboard()->text();
	else
		return 0;

	const bool digitsOnly = std::all_of(text.begin(), text.end(), [](QChar c) { return c >= u'0' && c <= u'9'; });
	if(!(m_style & ES_NUMBER) || digitsOnly)
		m_edit->insert(text);
	return 0;
}

void ControlHost::NotifyParent(UINT code)
{
	if(auto dialog = dynamic_cast<NativeDialog *>(m_widget->parentWidget()); dialog && dialog->m_wnd)
		dialog->m_wnd->WindowProc(WM_COMMAND, static_cast<WPARAM>((code << 16) | (m_id & 0xFFFF)), reinterpret_cast<LPARAM>(m_widget));
}

QString ControlHost::Text() const
{
	return m_edit ? m_edit->text() : m_widget->property("text").toString();
}

void ControlHost::SetText(const QString &text)
{
	if(!m_edit)
	{
		m_widget->setProperty("text", text);
		return;
	}
	// Unlike Qt, Windows always notifies the dialog, even if the text stays the same, and shows the start of the text.
	{
		const QSignalBlocker blocker{m_edit};
		m_edit->setText(text);
		m_edit->setCursorPosition(0);
	}
	NotifyParent(EN_UPDATE);
	NotifyParent(EN_CHANGE);
}

bool ControlHost::eventFilter(QObject *, QEvent *event)
{
	switch(event->type())
	{
	case QEvent::KeyPress:
	{
		auto key = static_cast<QKeyEvent *>(event);
		if(key->matches(QKeySequence::Paste))
		{
			Dispatch(WM_PASTE, 0, 0);
			return true;
		}
		const QString text = key->text();
		if(text.isEmpty() || !text.at(0).isPrint() || (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier)))
			return false;  // Cursor movement, deletion, shortcuts...
		for(const char32_t c : text.toStdU32String())
			Dispatch(WM_CHAR, c, 1);
		return true;
	}
	case QEvent::MouseButtonRelease:
		if(static_cast<QMouseEvent *>(event)->button() == Qt::MiddleButton)
			return true;  // The X11 selection must not bypass input validation
		break;
	case QEvent::ContextMenu:
	{
		QMenu *menu = m_edit->createStandardContextMenu();
		menu->setAttribute(Qt::WA_DeleteOnClose);
		if(auto paste = menu->findChild<QAction *>("edit-paste"))
		{
			paste->disconnect(m_edit);
			connect(paste, &QAction::triggered, this, [this] { Dispatch(WM_PASTE, 0, 0); });
		}
		menu->popup(static_cast<QContextMenuEvent *>(event)->globalPos());
		return true;
	}
	default:
		break;
	}
	return false;
}

////////////////////////////////////////////////////////////////////////////////
// CWnd

CWnd::~CWnd()
{
	if(m_host)
		m_host->m_wnd = nullptr;
}

BOOL CWnd::SubclassDlgItem(UINT id, CWnd *parent)
{
	m_host = ControlHost::Find(ToWidget(parent->m_hWnd), static_cast<int>(id));
	if(!m_host)
		return FALSE;
	m_host->m_wnd = this;
	m_hWnd = ToHandle(m_host->m_widget);
	QObject::connect(m_host, &QObject::destroyed, m_host, [this] { m_host = nullptr; m_hWnd = nullptr; });
	return TRUE;
}

DWORD CWnd::GetStyle() const { return m_host ? m_host->m_style : 0; }

int CWnd::GetWindowText(TCHAR *buffer, int size) const
{
	return CopyOut(m_host ? m_host->Text().toStdWString() : std::wstring{}, buffer, size);
}

void CWnd::GetWindowText(CString &str) const
{
	str = CString{m_host ? m_host->Text().toStdWString().c_str() : L""};
}

void CWnd::SetWindowText(const TCHAR *text)
{
	if(m_host)
		m_host->SetText(QString::fromWCharArray(text));
}

LRESULT CWnd::SendMessage(UINT message, WPARAM wParam, LPARAM lParam) { return WindowProc(message, wParam, lParam); }

void CWnd::SetDlgItemInt(int id, UINT value, BOOL isSigned)
{
	if(ControlHost *host = ControlHost::Find(ToWidget(m_hWnd), id))
		host->SetText(isSigned ? QString::number(static_cast<int>(value)) : QString::number(value));
}

UINT CWnd::GetDlgItemInt(int id, BOOL *translated, BOOL isSigned) const
{
	bool ok = false;
	UINT value = 0;
	if(ControlHost *host = ControlHost::Find(ToWidget(m_hWnd), id))
		value = isSigned ? static_cast<UINT>(host->Text().toInt(&ok)) : host->Text().toUInt(&ok);
	if(translated)
		*translated = ok;
	return value;
}

const AFX_MSGMAP *CWnd::GetThisMessageMap()
{
	static const AFX_MSGMAP map{nullptr, {}};
	return &map;
}

const AFX_MSGMAP *CWnd::GetMessageMap() const { return GetThisMessageMap(); }

LRESULT CWnd::WindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	for(const AFX_MSGMAP *map = GetMessageMap(); map; map = map->baseMap ? map->baseMap() : nullptr)
	{
		for(const AFX_MSGMAP_ENTRY &entry : map->entries)
		{
			if(entry.message == message && (message != WM_COMMAND || (entry.id == static_cast<int>(wParam & 0xFFFF) && entry.code == (wParam >> 16))))
				return entry.handler(this, wParam, lParam);
		}
	}
	return DefWindowProc(message, wParam, lParam);
}

LRESULT CWnd::DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	return m_host ? m_host->DefaultProc(message, wParam, lParam) : 0;
}

void CWnd::OnChar(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	DefWindowProc(WM_CHAR, nChar, static_cast<LPARAM>(nRepCnt | (nFlags << 16)));
}

////////////////////////////////////////////////////////////////////////////////
// CEdit

void CEdit::GetSel(int &start, int &end) const
{
	start = end = 0;
	if(!m_host || !m_host->m_edit)
		return;
	const QLineEdit &edit = *m_host->m_edit;
	start = edit.hasSelectedText() ? edit.selectionStart() : edit.cursorPosition();
	end = start + static_cast<int>(edit.selectedText().size());
}

void CEdit::ReplaceSel(const TCHAR *text, BOOL)
{
	if(m_host && m_host->m_edit)
		m_host->m_edit->insert(QString::fromWCharArray(text));
}

UINT CEdit::GetLimitText() const { return m_host && m_host->m_edit ? static_cast<UINT>(m_host->m_edit->maxLength()) : 0; }

////////////////////////////////////////////////////////////////////////////////
// CDialog

CDialog::~CDialog()
{
	delete ToWidget(m_hWnd);
}

BOOL CDialog::Create()
{
	const DialogTemplate *tmpl = FindDialogTemplate(static_cast<int>(m_templateID));
	if(!tmpl)
		return FALSE;
	auto dialog = new NativeDialog{*tmpl, m_parentWnd ? ToWidget(m_parentWnd->m_hWnd) : nullptr};
	dialog->m_wnd = this;
	m_hWnd = ToHandle(dialog);
	QObject::connect(dialog, &QObject::destroyed, dialog, [this] { m_hWnd = nullptr; });
	OnInitDialog();
	return TRUE;
}

INT_PTR CDialog::DoModal()
{
	if(!Create())
		return -1;
	const int result = static_cast<QDialog *>(ToWidget(m_hWnd))->exec();
	delete ToWidget(m_hWnd);
	return result;
}

void CDialog::EndDialog(int result)
{
	static_cast<QDialog *>(ToWidget(m_hWnd))->done(result);
}

LRESULT CDialog::DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	if(message == WM_COMMAND && (wParam >> 16) == BN_CLICKED)
	{
		if((wParam & 0xFFFF) == IDOK)
			OnOK();
		else if((wParam & 0xFFFF) == IDCANCEL)
			OnCancel();
		return 0;
	}
	return CWnd::DefWindowProc(message, wParam, lParam);
}
