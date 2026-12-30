// Windows with several pages (property sheets) and the dialog for fonts of MFC on top of Qt.

#include "mfcqt.h"

#include <QApplication>
#include <QFontDatabase>
#include <QFontDialog>
#include <QFontInfo>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyleOptionTab>
#include <QStylePainter>

#include <algorithm>
#include <functional>

static QString FromWide(const TCHAR *s) { return s ? QString::fromWCharArray(s) : QString{}; }

namespace
{
// Tabs in several rows. The row with the current tab is always the one next to the page.
class SheetTabs : public QWidget
{
public:
	using QWidget::QWidget;
	std::function<void(int)> clicked;

	void SetTabs(const QStringList &texts, int width)
	{
		static constexpr int padding = 14;
		m_tabs.clear();
		int x = 0, row = 0;
		for(const QString &text : texts)
		{
			const int w = fontMetrics().horizontalAdvance(text) + padding;
			if(x && x + w > width - 4)
			{
				row++;
				x = 0;
			}
			m_tabs.push_back({text, {x, 0, w, rowHeight}, row});
			x += w;
		}
		m_rows = row + 1;
		// Several rows are filled up to the right edge
		for(int r = 0; m_rows > 1 && r < m_rows; r++)
		{
			std::vector<Tab *> tabs;
			for(Tab &tab : m_tabs)
				if(tab.row == r)
					tabs.push_back(&tab);
			const int used = tabs.back()->rect.right() + 1, free = width - 4 - used, count = static_cast<int>(tabs.size());
			for(int i = 0, pos = 0; i < count; i++)
			{
				const int w = tabs[static_cast<size_t>(i)]->rect.width() + free * (i + 1) / count - free * i / count;
				tabs[static_cast<size_t>(i)]->rect = {pos, 0, w, rowHeight};
				pos += w;
			}
		}
		setFixedSize(width, m_rows * rowHeight + 2);
	}
	void SetCurrent(int index)
	{
		m_current = index;
		update();
	}
	QRect TabRect(int index) const
	{
		const Tab &tab = m_tabs[static_cast<size_t>(index)];
		const int shift = m_rows - 1 - m_tabs[static_cast<size_t>(m_current)].row;
		return tab.rect.translated(2, 2 + (tab.row + shift) % m_rows * rowHeight);
	}
	int Count() const { return static_cast<int>(m_tabs.size()); }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QStylePainter p{this};
		const auto draw = [&](int i) {
			QStyleOptionTab option;
			option.initFrom(this);
			option.rect = TabRect(i);
			option.text = m_tabs[static_cast<size_t>(i)].text;
			option.shape = QTabBar::RoundedNorth;
			option.position = QStyleOptionTab::Middle;
			option.state &= ~(QStyle::State_HasFocus | QStyle::State_MouseOver);
			if(i == m_current)
			{
				option.state |= QStyle::State_Selected;
				option.rect.adjust(-2, -2, 2, 0);
			}
			p.drawControl(QStyle::CE_TabBarTabShape, option);
			p.drawText(TabRect(i).translated(0, i == m_current ? -1 : 0), Qt::AlignCenter, option.text);
		};
		for(int i = 0; i < Count(); i++)
			if(i != m_current)
				draw(i);
		if(m_current >= 0 && m_current < Count())
			draw(m_current);
	}
	void mousePressEvent(QMouseEvent *event) override
	{
		for(int i = 0; event->button() == Qt::LeftButton && i < Count(); i++)
		{
			if(TabRect(i).contains(event->position().toPoint()))
			{
				clicked(i);
				return;
			}
		}
	}

private:
	static constexpr int rowHeight = 20;
	struct Tab { QString text; QRect rect; int row; };
	std::vector<Tab> m_tabs;
	int m_current = 0, m_rows = 1;
};

class SheetWindow : public QDialog
{
public:
	explicit SheetWindow(CPropertySheet &sheet, QWidget *parent)
		: QDialog{parent}
		, m_sheet{sheet}
	{
		setFont(DialogFont());
		ok = new QPushButton{"OK", this};
		cancel = new QPushButton{"Cancel", this};
		apply = new QPushButton{"&Apply", this};
		ok->setDefault(true);
		cancel->setAutoDefault(false);
		apply->setAutoDefault(false);
		apply->setEnabled(false);
		new ControlHost{ok, IDOK, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, L"Button"};
		new ControlHost{cancel, IDCANCEL, WS_CHILD | WS_VISIBLE | WS_TABSTOP, L"Button"};
		new ControlHost{apply, ID_APPLY_NOW, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_DISABLED, L"Button"};
		tabs = new SheetTabs{this};
		connect(ok, &QPushButton::clicked, this, [this] { FromQt([this] { m_sheet.PressButton(PSBTN_OK); }); });
		connect(cancel, &QPushButton::clicked, this, &SheetWindow::reject);
		connect(apply, &QPushButton::clicked, this, [this] { FromQt([this] { m_sheet.PressButton(PSBTN_APPLYNOW); }); });
		tabs->clicked = [this](int index) { FromQt([this, index] { m_sheet.SetActivePage(index); }); };
	}
	void reject() override { FromQt([this] { m_sheet.PressButton(PSBTN_CANCEL); }); }

	QPushButton *ok, *cancel, *apply;
	SheetTabs *tabs;
	QRect page;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QStylePainter p{this};
		QStyleOptionTabWidgetFrame option;
		option.initFrom(this);
		option.rect = page.adjusted(-2, -2, 2, 2);
		option.lineWidth = 1;
		option.shape = QTabBar::RoundedNorth;
		p.drawPrimitive(QStyle::PE_FrameTabWidget, option);
	}
	// The pages leave these keys to the window
	bool eventFilter(QObject *object, QEvent *event) override
	{
		if(event->type() == QEvent::KeyPress && object->parent() == this)
		{
			switch(static_cast<QKeyEvent *>(event)->key())
			{
			case Qt::Key_Return:
			case Qt::Key_Enter: ok->click(); return true;
			case Qt::Key_Escape: reject(); return true;
			default: return false;
			}
		}
		return QDialog::eventFilter(object, event);
	}
	bool event(QEvent *event) override
	{
		if(event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)
		{
			auto key = static_cast<QKeyEvent *>(event);
			const bool ctrl = key->modifiers() & Qt::ControlModifier;
			const int step = (ctrl && (key->key() == Qt::Key_Tab || key->key() == Qt::Key_PageDown)) ? 1 : (ctrl && (key->key() == Qt::Key_Backtab || key->key() == Qt::Key_PageUp)) ? -1 : 0;
			if(step && event->type() == QEvent::KeyPress)
				FromQt([&] { m_sheet.SetActivePage((m_sheet.GetActiveIndex() + step + m_sheet.GetPageCount()) % m_sheet.GetPageCount()); });
			if(step)
			{
				event->accept();
				return true;
			}
		}
		return QDialog::event(event);
	}

private:
	CPropertySheet &m_sheet;
};
SheetWindow *Window(const CPropertySheet *sheet) { return IsWindow(sheet->GetSafeHwnd()) ? static_cast<SheetWindow *>(ToWidget(sheet->m_hWnd)) : nullptr; }
}  // namespace

const CRuntimeClass CPropertyPage::classCPropertyPage{"CPropertyPage", nullptr, &CWnd::classCWnd};

void CPropertyPage::SetModified(BOOL changed)
{
	m_changed = changed != FALSE;
	if(m_sheet)
		m_sheet->UpdateApplyButton();
}

CPropertySheet::CPropertySheet(LPCTSTR caption, CWnd *parent, UINT page)
	: m_caption{caption}
	, m_parent{parent}
	, m_active{static_cast<int>(page)}
{
}
CPropertySheet::~CPropertySheet()
{
	if(m_hWnd)
		::DestroyWindow(m_hWnd);
	for(CPropertyPage *page : m_pages)
		page->m_sheet = nullptr;
}
void CPropertySheet::AddPage(CPropertyPage *page)
{
	page->m_sheet = this;
	m_pages.push_back(page);
}

INT_PTR CPropertySheet::DoModal()
{
	if(m_pages.empty())
		return -1;
	CWnd *parent = m_parent ? m_parent : AfxGetMainWnd();
	auto window = new SheetWindow{*this, IsWindow(parent->GetSafeHwnd()) ? ToWidget(parent->m_hWnd)->window() : nullptr};
	window->setWindowTitle(FromWide(m_caption));

	// All pages have the space of the largest one
	QSize size;
	QStringList titles;
	for(const CPropertyPage *page : m_pages)
	{
		const DialogTemplate *tmpl = FindDialogTemplate(static_cast<int>(page->GetTemplateID()));
		if(!tmpl)
			return -1;
		size = size.expandedTo(DialogSize(*tmpl));
		titles += QString::fromUtf8(tmpl->caption);
	}
	static constexpr int margin = 7, buttonWidth = 75, buttonHeight = 23;
	window->tabs->setFont(DialogFont());
	window->tabs->SetTabs(titles, size.width() + 4);
	window->tabs->move(margin, margin);
	window->page = {{margin + 2, margin + window->tabs->height() + 2}, size};
	const int bottom = window->page.bottom() + 3 + margin, right = window->page.right() + 3;
	window->apply->setGeometry(right - buttonWidth, bottom, buttonWidth, buttonHeight);
	window->cancel->setGeometry(right - 2 * buttonWidth - 6, bottom, buttonWidth, buttonHeight);
	window->ok->setGeometry(right - 3 * buttonWidth - 12, bottom, buttonWidth, buttonHeight);
	window->setFixedSize(right + margin, bottom + buttonHeight + margin);

	SubclassWindow((new ControlHost{window, 0, WS_POPUP | WS_CAPTION | WS_SYSMENU, L"#32770"})->Handle());
	const int first = std::clamp(m_active, 0, GetPageCount() - 1);
	m_active = -1;
	OnInitDialog();
	SetActivePage(first);
	const int result = window->exec();
	if(m_hWnd)
		DestroyWindow();
	return result;
}

BOOL CPropertySheet::SetActivePage(int index)
{
	SheetWindow *window = Window(this);
	if(!window || index < 0 || index >= GetPageCount() || index == m_active)
		return FALSE;
	CPropertyPage *old = m_active >= 0 ? m_pages[static_cast<size_t>(m_active)] : nullptr;
	if(old && !old->OnKillActive())
		return FALSE;

	// Pages are created when they are shown for the first time
	CPropertyPage *page = m_pages[static_cast<size_t>(index)];
	if(!page->m_hWnd)
	{
		if(!page->Create(page->GetTemplateID(), this))
			return FALSE;
		QWidget *widget = ToWidget(page->m_hWnd);
		widget->setGeometry(window->page);
		widget->installEventFilter(window);
	}
	m_active = index;
	window->tabs->SetCurrent(index);
	page->OnSetActive();
	if(old)
		ToWidget(old->m_hWnd)->hide();
	QWidget *widget = ToWidget(page->m_hWnd);
	widget->show();
	widget->raise();
	for(QWidget *next = widget->nextInFocusChain(); next != widget; next = next->nextInFocusChain())
	{
		if(widget->isAncestorOf(next) && (next->focusPolicy() & Qt::TabFocus) && next->isVisible() && next->isEnabled())
		{
			next->setFocus(Qt::TabFocusReason);
			break;
		}
	}
	return TRUE;
}

void CPropertySheet::UpdateApplyButton()
{
	if(SheetWindow *window = Window(this))
		window->apply->setEnabled(std::any_of(m_pages.begin(), m_pages.end(), [](const CPropertyPage *page) { return page->m_changed; }));
}

// The current page can refuse to be left. After that, every page that has been opened applies its changes.
BOOL CPropertySheet::PressButton(int button)
{
	SheetWindow *window = Window(this);
	if(!window)
		return FALSE;
	if(button == PSBTN_CANCEL)
	{
		for(CPropertyPage *page : m_pages)
			if(page->m_hWnd)
				page->OnReset();
		window->done(IDCANCEL);
		return TRUE;
	}
	if(m_active >= 0 && !m_pages[static_cast<size_t>(m_active)]->OnKillActive())
		return FALSE;
	for(CPropertyPage *page : m_pages)
	{
		if(page->m_hWnd && !page->OnApply())
			return FALSE;
	}
	for(CPropertyPage *page : m_pages)
		page->m_changed = false;
	UpdateApplyButton();
	if(button == PSBTN_OK)
		window->done(IDOK);
	else if(m_active >= 0)
		m_pages[static_cast<size_t>(m_active)]->OnSetActive();
	return TRUE;
}

////////////////////////////////////////////////////////////////////////////////

CFontDialog::CFontDialog(LOGFONT *initial, DWORD flags)
{
	if(initial)
		m_lf = *initial;
	m_cf.lpLogFont = &m_lf;
	m_cf.Flags = flags;
}
INT_PTR CFontDialog::DoModal()
{
	QWidget *parent = IsWindow(m_cf.hwndOwner) ? ToWidget(m_cf.hwndOwner)->window() : QApplication::activeWindow();
	const LOGFONT &lf = *m_cf.lpLogFont;
	const QString face = FromWide(lf.lfFaceName);
	QFont font{QFontDatabase::hasFamily(face) ? face : QFontInfo{QFont{face}}.family()};  // Shows the font that is used instead of a missing one
	if(lf.lfHeight)
		font.setPointSizeF(std::abs(lf.lfHeight) * 72.0 / ::GetDeviceCaps(nullptr, LOGPIXELSY));
	font.setBold(lf.lfWeight >= FW_BOLD);
	font.setItalic(lf.lfItalic);
	bool ok = false;
	font = QFontDialog::getFont(&ok, font, parent, {}, QFontDialog::DontUseNativeDialog);
	if(!ok)
		return IDCANCEL;
	m_face = font.family().toStdWString().c_str();
	m_size = qRound(font.pointSizeF() * 10);
	m_bold = font.bold();
	m_italic = font.italic();
	return IDOK;
}
BOOL ChooseColor(CHOOSECOLOR *cc)
{
	CColorDialog dialog;
	dialog.m_cc = *cc;
	const bool ok = dialog.DoModal() == IDOK;
	cc->rgbResult = dialog.m_cc.rgbResult;
	return ok;
}
