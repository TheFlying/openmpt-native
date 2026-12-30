// Dividers, tabs, tool bars, forms and tooltips of MFC on top of Qt.

#include "mfcqt.h"

#include <QAbstractButton>
#include <QApplication>
#include <QColorDialog>
#include <QHelpEvent>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QStyleOptionTab>
#include <QTabBar>
#include <QToolTip>

#include <algorithm>
#include <cstdio>

static QString FromWide(const TCHAR *s) { return s ? QString::fromWCharArray(s) : QString{}; }
static RECT ToRect(const QRect &r) { return {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()}; }
template <typename T>
static T *Native(const CWnd *wnd) { return IsWindow(wnd->GetSafeHwnd()) ? dynamic_cast<T *>(ToWidget(wnd->m_hWnd)) : nullptr; }

static bool IsDark() { return QApplication::palette().color(QPalette::Window).lightness() < 128; }

// Sends WM_NOTIFY to the parent
LRESULT NotifyControl(ControlHost *host, NMHDR &header, int code)
{
	header.hwndFrom = host->Handle();
	header.idFrom = static_cast<UINT_PTR>(host->m_id);
	header.code = static_cast<UINT>(code);
	LRESULT result = 0;
	if(ControlHost *parent = ControlHost::Of(GetParent(host->Handle())))
		FromQt([&] { result = parent->Dispatch(WM_NOTIFY, header.idFrom, reinterpret_cast<LPARAM>(&header)); });
	return result;
}

////////////////////////////////////////////////////////////////////////////////
// Tooltips

// Asks a window and its parents for the text of a tooltip, like MFC does
static QString TipText(ControlHost *target, UINT_PTR id, UINT flags)
{
	const QPointer<ControlHost> first{target};
	for(ControlHost *host = target; host; host = host->m_widget->isWindow() ? nullptr : ControlHost::Of(GetParent(host->Handle())))
	{
		TOOLTIPTEXT tip{};
		tip.hdr = {nullptr, id, static_cast<UINT>(TTN_NEEDTEXT)};
		tip.lpszText = tip.szText;
		tip.uFlags = flags;
		FromQt([&] { host->Dispatch(WM_NOTIFY, id, reinterpret_cast<LPARAM>(&tip)); });
		if(!first)
			return {};
		if(tip.lpszText && *tip.lpszText)
			return FromWide(tip.lpszText);
	}
	return {};
}

bool ShowTip(ControlHost *host, QHelpEvent *event)
{
	QString text;
	if(dynamic_cast<MfcWidget *>(host->m_widget))
	{
		TOOLINFO tool{};
		INT_PTR hit = -1;
		FromQt([&] { if(host->m_wnd) hit = host->m_wnd->OnToolHitTest({event->pos().x(), event->pos().y()}, &tool); });
		if(hit < 0)
			return false;
		text = TipText(host, tool.uId, tool.uFlags);
	} else if(ControlHost *parent = host->m_widget->isWindow() ? nullptr : ControlHost::Of(GetParent(host->Handle())))
		text = TipText(parent, reinterpret_cast<UINT_PTR>(host->Handle()), TTF_IDISHWND);
	if(text.isEmpty())
		return false;
	QToolTip::showText(event->globalPos(), "<p style='white-space:pre'>" + text.remove('\r').toHtmlEscaped() + "</p>", host->m_widget);
	return true;
}

////////////////////////////////////////////////////////////////////////////////
// Tabs

class TabWidget : public QWidget
{
public:
	explicit TabWidget(QWidget *parent)
		: QWidget{parent}
		, bar{new QTabBar{this}}
	{
		bar->setExpanding(false);
		bar->setDrawBase(false);
		bar->setFocusPolicy(Qt::NoFocus);
		bar->setIconSize({16, 16});
		connect(bar, &QTabBar::currentChanged, this, [this] {
			if(ControlHost *host = ControlHost::Of(this))
			{
				NMHDR header{};
				NotifyControl(host, header, TCN_SELCHANGE);
			}
		});
		Arrange();
	}
	void Arrange() { bar->setGeometry(2, 0, std::max(width() - 4, 0), 22); }

	QTabBar *const bar;
	std::vector<LPARAM> data;
	HIMAGELIST images = nullptr;

protected:
	void resizeEvent(QResizeEvent *) override { Arrange(); }
	void paintEvent(QPaintEvent *) override
	{
		if(height() <= 24)
			return;
		QPainter p{this};
		p.setPen(IsDark() ? QColor{0x50, 0x50, 0x50} : QColor{0xDC, 0xDC, 0xDC});
		p.setBrush(palette().window());
		p.drawRect(0, 21, width() - 1, height() - 22);
	}
};
QWidget *CreateTabs(QWidget *parent) { return new TabWidget{parent}; }

BOOL CTabCtrl::Create(DWORD style, const RECT &rect, CWnd *parent, UINT id) { return CWnd::Create(L"SysTabControl32", nullptr, style, rect, parent, id); }
int CTabCtrl::GetItemCount() const { auto w = Native<TabWidget>(this); return w ? w->bar->count() : 0; }
int CTabCtrl::GetCurSel() const { auto w = Native<TabWidget>(this); return w ? w->bar->currentIndex() : -1; }
int CTabCtrl::SetCurSel(int index)
{
	auto w = Native<TabWidget>(this);
	if(!w)
		return -1;
	const QSignalBlocker blocker{w->bar};
	const int old = w->bar->currentIndex();
	w->bar->setCurrentIndex(index);
	return old;
}
BOOL CTabCtrl::GetItem(int index, TCITEM *item) const
{
	auto w = Native<TabWidget>(this);
	if(!w || index < 0 || index >= w->bar->count())
		return FALSE;
	if(item->mask & TCIF_PARAM)
		item->lParam = w->data[static_cast<size_t>(index)];
	if(item->mask & TCIF_TEXT)
		CopyOut(w->bar->tabText(index).toStdWString(), item->pszText, item->cchTextMax);
	return TRUE;
}
LONG CTabCtrl::InsertItem(int index, TCITEM *item)
{
	auto w = Native<TabWidget>(this);
	if(!w)
		return -1;
	const QSignalBlocker blocker{w->bar};
	const int pos = std::clamp(index, 0, w->bar->count());
	w->data.insert(w->data.begin() + pos, (item->mask & TCIF_PARAM) ? item->lParam : 0);
	w->bar->insertTab(pos, (item->mask & TCIF_IMAGE) ? QIcon{QPixmap::fromImage(ImageOf(w->images, item->iImage))} : QIcon{}, (item->mask & TCIF_TEXT) ? FromWide(item->pszText) : QString{});
	return pos;
}
BOOL CTabCtrl::DeleteItem(int index)
{
	auto w = Native<TabWidget>(this);
	if(!w || index < 0 || index >= w->bar->count())
		return FALSE;
	const QSignalBlocker blocker{w->bar};
	w->bar->removeTab(index);
	w->data.erase(w->data.begin() + index);
	return TRUE;
}
BOOL CTabCtrl::DeleteAllItems()
{
	while(GetItemCount())
		DeleteItem(GetItemCount() - 1);
	return TRUE;
}
BOOL CTabCtrl::GetItemRect(int index, RECT *rect) const
{
	auto w = Native<TabWidget>(this);
	if(!w || index < 0 || index >= w->bar->count())
		return FALSE;
	*rect = ToRect(w->bar->tabRect(index).translated(w->bar->pos()));
	return TRUE;
}
CImageList *CTabCtrl::SetImageList(CImageList *list)
{
	if(auto w = Native<TabWidget>(this))
		w->images = list ? list->m_hImageList : nullptr;
	return nullptr;
}
void CTabCtrl::AdjustRect(BOOL larger, RECT *rect)
{
	const int sign = larger ? -1 : 1;
	rect->left += sign * 3;
	rect->top += sign * 24;
	rect->right -= sign * 3;
	rect->bottom -= sign * 3;
}

////////////////////////////////////////////////////////////////////////////////
// Tool bars

class ToolBarWidget : public QWidget
{
public:
	struct Button
	{
		int id = 0, image = 0;
		UINT style = 0, state = TBSTATE_ENABLED;
		int width = 0;  // 0: Standard
	};

	explicit ToolBarWidget(QWidget *parent)
		: QWidget{parent}
	{
		setMouseTracking(true);
	}

	static constexpr int arrowWidth = 15;
	bool HasArrow(const Button &b) const { return (b.style & TBSTYLE_DROPDOWN) && (extendedStyle & TBSTYLE_EX_DRAWDDARROWS); }
	QRect RectOf(size_t index) const
	{
		int x = 0;
		for(size_t i = 0; i <= index; i++)
		{
			const Button &b = buttons[i];
			const int width = (b.state & TBSTATE_HIDDEN) ? 0 : (b.style & TBSTYLE_SEP) ? (b.width ? b.width : 8) : (b.width ? b.width : buttonSize.width()) + (HasArrow(b) ? arrowWidth : 0);
			if(i == index)
				return {x, 0, width, buttonSize.height()};
			x += width;
		}
		return {};
	}
	Button *Find(int id)
	{
		const auto it = std::find_if(buttons.begin(), buttons.end(), [id](const Button &b) { return b.id == id && !(b.style & TBSTYLE_SEP); });
		return it != buttons.end() ? &*it : nullptr;
	}
	int At(const QPoint &pos) const
	{
		for(size_t i = 0; i < buttons.size(); i++)
		{
			if(!(buttons[i].style & TBSTYLE_SEP) && RectOf(i).contains(pos))
				return static_cast<int>(i);
		}
		return -1;
	}
	void SetState(int id, UINT set, UINT clear)
	{
		if(Button *b = Find(id); b && ((b->state & ~clear) | set) != b->state)
		{
			b->state = (b->state & ~clear) | set;
			update();
		}
	}

	std::vector<Button> buttons;
	QSize buttonSize{23, 22};
	HIMAGELIST images = nullptr, disabledImages = nullptr;
	DWORD extendedStyle = 0;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p{this};
		const bool dark = IsDark();
		for(size_t i = 0; i < buttons.size(); i++)
		{
			const Button &b = buttons[i];
			const QRect rect = RectOf(i);
			if(b.state & TBSTATE_HIDDEN)
				continue;
			if(b.style & TBSTYLE_SEP)
			{
				p.setPen(dark ? QColor{0x58, 0x58, 0x58} : QColor{0xC4, 0xC4, 0xC4});
				p.drawLine(rect.center().x(), rect.top() + 2, rect.center().x(), rect.bottom() - 2);
				continue;
			}
			const bool enabled = isEnabled() && (b.state & TBSTATE_ENABLED), checked = b.state & TBSTATE_CHECKED;
			const bool hot = enabled && m_hover == static_cast<int>(i), down = hot && m_pressed == m_hover;
			if(hot || checked)
			{
				p.setPen(dark ? QColor{0x4A, 0x7A, 0xA8} : (checked || down) ? QColor{0x99, 0xD1, 0xFF} : QColor{0xCC, 0xE8, 0xFF});
				p.setBrush(dark ? (checked || down) ? QColor{0x2D, 0x50, 0x70} : QColor{0x33, 0x40, 0x4C} : (checked || down) ? QColor{0xCC, 0xE8, 0xFF} : QColor{0xE5, 0xF3, 0xFF});
				p.drawRect(rect.adjusted(0, 0, -1, -1));
				if(HasArrow(b))
					p.drawLine(rect.right() - arrowWidth, rect.top(), rect.right() - arrowWidth, rect.bottom());
			}
			const QRect face = rect.adjusted(0, 0, HasArrow(b) ? -arrowWidth : 0, 0);
			QImage image = ImageOf(enabled || !disabledImages ? images : disabledImages, b.image);
			if(!image.isNull())
				p.drawImage(face.left() + (face.width() - image.width()) / 2, face.top() + (face.height() - image.height()) / 2, image);
			if(HasArrow(b))
			{
				const QPoint c{rect.right() - arrowWidth / 2, rect.center().y()};
				p.setPen(palette().color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
				for(int line = 0; line < 3; line++)
					p.drawLine(c.x() - 2 + line, c.y() + line, c.x() + 2 - line, c.y() + line);
			}
		}
	}
	void leaveEvent(QEvent *) override { m_hover = -1; update(); }
	void mouseMoveEvent(QMouseEvent *event) override
	{
		const int at = At(event->position().toPoint());
		if(at != m_hover)
		{
			m_hover = at;
			update();
		}
	}
	void mousePressEvent(QMouseEvent *event) override
	{
		m_hover = At(event->position().toPoint());
		if(event->button() != Qt::LeftButton || m_hover < 0 || !(buttons[static_cast<size_t>(m_hover)].state & TBSTATE_ENABLED))
			return;
		const Button b = buttons[static_cast<size_t>(m_hover)];
		const QRect rect = RectOf(static_cast<size_t>(m_hover));
		ControlHost *host = ControlHost::Of(this);
		if(host && (b.style & TBSTYLE_DROPDOWN) && (!HasArrow(b) || event->position().x() > rect.right() - arrowWidth))
		{
			NMTOOLBAR info{};
			info.iItem = b.id;
			info.rcButton = ToRect(rect);
			// The coordinates are relative to the tool bar on Windows, too
			const QPointer<QWidget> alive{this};
			NotifyControl(host, info.hdr, TBN_DROPDOWN);
			if(alive)
				leaveEvent(nullptr);
			return;
		}
		m_pressed = m_hover;
		update();
	}
	void mouseReleaseEvent(QMouseEvent *event) override
	{
		if(event->button() != Qt::LeftButton)
			return;
		const int pressed = std::exchange(m_pressed, -1);
		update();
		if(pressed < 0 || pressed != At(event->position().toPoint()) || static_cast<size_t>(pressed) >= buttons.size())
			return;
		Button &b = buttons[static_cast<size_t>(pressed)];
		if(b.style & TBSTYLE_CHECK)
			b.state ^= TBSTATE_CHECKED;
		if(ControlHost *host = ControlHost::Of(this), *parent = host ? ControlHost::Of(GetParent(host->Handle())) : nullptr; parent)
			parent->DispatchEvent(WM_COMMAND, static_cast<WPARAM>(b.id), reinterpret_cast<LPARAM>(host->Handle()));
	}
	void mouseDoubleClickEvent(QMouseEvent *event) override { mousePressEvent(event); }
	bool event(QEvent *event) override
	{
		if(event->type() != QEvent::ToolTip)
			return QWidget::event(event);
		auto help = static_cast<QHelpEvent *>(event);
		const int at = At(help->pos());
		ControlHost *host = ControlHost::Of(this);
		const QString text = at >= 0 && host ? TipText(host, static_cast<UINT_PTR>(buttons[static_cast<size_t>(at)].id), 0) : QString{};
		if(text.isEmpty())
			QToolTip::hideText();
		else
			QToolTip::showText(help->globalPos(), text.toHtmlEscaped(), this, RectOf(static_cast<size_t>(at)));
		return true;
	}

private:
	int m_hover = -1, m_pressed = -1;
};
QWidget *CreateToolBar(QWidget *parent) { return new ToolBarWidget{parent}; }

BOOL CToolBarCtrl::Create(DWORD style, const RECT &rect, CWnd *parent, UINT id) { return CWnd::Create(L"ToolbarWindow32", nullptr, style, rect, parent, id); }
BOOL CToolBarCtrl::AddButtons(int count, TBBUTTON *buttons)
{
	auto bar = Native<ToolBarWidget>(this);
	for(int i = 0; bar && i < count; i++)
		bar->buttons.push_back({buttons[i].idCommand, buttons[i].iBitmap, buttons[i].fsStyle, buttons[i].fsState, 0});
	if(bar)
		bar->update();
	return bar != nullptr;
}
int CToolBarCtrl::GetButtonCount() const { auto bar = Native<ToolBarWidget>(this); return bar ? static_cast<int>(bar->buttons.size()) : 0; }
int CToolBarCtrl::GetState(int id) const { auto bar = Native<ToolBarWidget>(this); auto b = bar ? bar->Find(id) : nullptr; return b ? static_cast<int>(b->state) : -1; }
BOOL CToolBarCtrl::SetState(int id, UINT state) { auto bar = Native<ToolBarWidget>(this); if(bar) bar->SetState(id, state, ~0u); return bar != nullptr; }
BOOL CToolBarCtrl::CheckButton(int id, BOOL check) { auto bar = Native<ToolBarWidget>(this); if(bar) bar->SetState(id, check ? TBSTATE_CHECKED : 0, TBSTATE_CHECKED); return bar != nullptr; }
BOOL CToolBarCtrl::EnableButton(int id, BOOL enable) { auto bar = Native<ToolBarWidget>(this); if(bar) bar->SetState(id, enable ? TBSTATE_ENABLED : 0, TBSTATE_ENABLED); return bar != nullptr; }
BOOL CToolBarCtrl::HideButton(int id, BOOL hide) { auto bar = Native<ToolBarWidget>(this); if(bar) bar->SetState(id, hide ? TBSTATE_HIDDEN : 0, TBSTATE_HIDDEN); return bar != nullptr; }
BOOL CToolBarCtrl::IsButtonChecked(int id) const { const int state = GetState(id); return state >= 0 && (state & TBSTATE_CHECKED); }
BOOL CToolBarCtrl::IsButtonEnabled(int id) const { const int state = GetState(id); return state >= 0 && (state & TBSTATE_ENABLED); }
BOOL CToolBarCtrl::ChangeBitmap(int id, int image)
{
	auto bar = Native<ToolBarWidget>(this);
	auto b = bar ? bar->Find(id) : nullptr;
	if(!b)
		return FALSE;
	b->image = image;
	bar->update();
	return TRUE;
}
BOOL CToolBarCtrl::SetButtonSize(CSize size) { if(auto bar = Native<ToolBarWidget>(this)) bar->buttonSize = {size.cx, size.cy}; return TRUE; }
BOOL CToolBarCtrl::SetBitmapSize(CSize) { return TRUE; }  // Images have the size of the image list
CImageList *CToolBarCtrl::SetImageList(CImageList *list) { if(auto bar = Native<ToolBarWidget>(this)) bar->images = list->m_hImageList; return nullptr; }
CImageList *CToolBarCtrl::SetDisabledImageList(CImageList *list) { if(auto bar = Native<ToolBarWidget>(this)) bar->disabledImages = list->m_hImageList; return nullptr; }
DWORD CToolBarCtrl::GetExtendedStyle() const { auto bar = Native<ToolBarWidget>(this); return bar ? bar->extendedStyle : 0; }
DWORD CToolBarCtrl::SetExtendedStyle(DWORD style) { auto bar = Native<ToolBarWidget>(this); return bar ? std::exchange(bar->extendedStyle, style) : 0; }
int CToolBarCtrl::CommandToIndex(UINT id) const
{
	auto bar = Native<ToolBarWidget>(this);
	auto b = bar ? bar->Find(static_cast<int>(id)) : nullptr;
	return b ? static_cast<int>(b - bar->buttons.data()) : -1;
}
BOOL CToolBarCtrl::GetItemRect(int index, RECT *rect) const
{
	auto bar = Native<ToolBarWidget>(this);
	if(!bar || index < 0 || static_cast<size_t>(index) >= bar->buttons.size())
		return FALSE;
	*rect = ToRect(bar->RectOf(static_cast<size_t>(index)));
	return TRUE;
}
BOOL CToolBarCtrl::GetRect(int id, RECT *rect) const { return GetItemRect(CommandToIndex(static_cast<UINT>(id)), rect); }

////////////////////////////////////////////////////////////////////////////////
// Divider between the upper and lower half of a document window

class SplitterWidget : public QWidget
{
public:
	explicit SplitterWidget(QWidget *parent)
		: QWidget{parent}
	{
		setCursor(Qt::SplitVCursor);
	}
	static constexpr int handle = 7;

	QWidget *Pane(int row) const
	{
		ControlHost *host = ControlHost::Find(this, 0xE900 + row * 16);
		return host ? host->m_widget : nullptr;
	}
	int Upper() const { return std::clamp(ideal < minimum ? 0 : ideal, 0, std::max(height() - handle, 0)); }
	void Arrange()
	{
		const int upper = Upper();
		if(QWidget *pane = Pane(0))
		{
			pane->setGeometry(0, 0, width(), upper);
			pane->setCursor(Qt::ArrowCursor);
		}
		if(QWidget *pane = Pane(1))
		{
			pane->setGeometry(0, upper + handle, width(), std::max(height() - upper - handle, 0));
			pane->setCursor(Qt::ArrowCursor);
		}
		update();
	}

	int ideal = 100, minimum = 0;

protected:
	void resizeEvent(QResizeEvent *) override { Arrange(); }
	void mousePressEvent(QMouseEvent *event) override { m_offset = event->position().toPoint().y() - Upper(); }
	void mouseMoveEvent(QMouseEvent *event) override
	{
		if(!(event->buttons() & Qt::LeftButton))
			return;
		ideal = std::max(event->position().toPoint().y() - m_offset, 0);
		Arrange();
	}
	void paintEvent(QPaintEvent *) override
	{
		QPainter p{this};
		const QRect bar{0, Upper(), width(), handle};
		const QColor face = palette().color(QPalette::Window);
		p.fillRect(bar, face);
		p.setPen(IsDark() ? face.lighter(160) : QColor{Qt::white});
		p.drawLine(bar.left(), bar.top() + 1, bar.right(), bar.top() + 1);
		p.setPen(IsDark() ? face.darker(150) : QColor{0xA0, 0xA0, 0xA0});
		p.drawLine(bar.left(), bar.bottom() - 1, bar.right(), bar.bottom() - 1);
	}

private:
	int m_offset = 0;
};

BOOL CSplitterWnd::CreateStatic(CWnd *parent, int, int, DWORD style, UINT id)
{
	QWidget *frame = ToWidget(parent->m_hWnd);
	auto widget = new SplitterWidget{frame};
	SubclassWindow((new ControlHost{widget, static_cast<int>(id), style, L"AfxMDIFrame"})->Handle());
	if(QLayout *layout = frame->layout())
		layout->addWidget(widget);
	widget->show();
	return TRUE;
}
BOOL CSplitterWnd::CreateView(int row, int col, CRuntimeClass *viewClass, SIZE size, CCreateContext *context)
{
	auto widget = Native<SplitterWidget>(this);
	if(!widget)
		return FALSE;
	CCreateContext own;
	const bool initialUpdate = !context;
	if(!context)
	{
		context = &own;
		CFrameWnd *frame = GetParentFrame();
		own.m_pLastView = frame ? frame->GetActiveView() : nullptr;
		if(!own.m_pLastView)
			own.m_pLastView = dynamic_cast<CView *>(GetPane(0, 0));
		if(own.m_pLastView)
		{
			own.m_pCurrentDoc = own.m_pLastView->GetDocument();
			if(own.m_pCurrentDoc)
				own.m_pNewDocTemplate = own.m_pCurrentDoc->GetDocTemplate();
		}
	}
	if(!row && size.cy > 0)
		widget->ideal = size.cy;
	auto view = static_cast<CWnd *>(viewClass->CreateObject());
	const RECT rect{0, 0, size.cx, size.cy};  // The caller arranges the panes once the view is ready
	if(!view || !view->Create(nullptr, nullptr, WS_CHILD | WS_VISIBLE, rect, this, static_cast<UINT>(IdFromRowCol(row, col)), context))
		return FALSE;
	if(auto v = dynamic_cast<CView *>(view); v && initialUpdate)
		v->OnInitialUpdate();
	return TRUE;
}
void CSplitterWnd::DeleteView(int row, int col)
{
	CWnd *pane = GetPane(row, col);
	if(!pane)
		return;
	CFrameWnd *frame = GetParentFrame();
	const bool active = frame && frame->GetActiveView() == pane;
	pane->DestroyWindow();
	if(active)
		SetActivePane(row ? 0 : 1, col);
}
CWnd *CSplitterWnd::GetPane(int row, int col) const { return m_hWnd ? FromHandlePermanent(::GetDlgItem(m_hWnd, IdFromRowCol(row, col))) : nullptr; }
void CSplitterWnd::SetRowInfo(int row, int ideal, int min)
{
	auto widget = Native<SplitterWidget>(this);
	if(!widget || row)
		return;
	widget->ideal = ideal;
	widget->minimum = min;
	RecalcLayout();  // MFC leaves this to the caller, but it does not hurt
}
void CSplitterWnd::GetRowInfo(int row, int &cur, int &min) const
{
	auto widget = Native<SplitterWidget>(this);
	cur = !widget ? 0 : row ? widget->height() - widget->Upper() - SplitterWidget::handle : widget->Upper();
	min = widget && !row ? widget->minimum : 0;
}
void CSplitterWnd::RecalcLayout() { if(auto widget = Native<SplitterWidget>(this)) widget->Arrange(); }
void CSplitterWnd::SetActivePane(int row, int col, CWnd *wnd)
{
	auto view = dynamic_cast<CView *>(wnd ? wnd : GetPane(row, col));
	if(CFrameWnd *frame = GetParentFrame(); frame && view)
		frame->SetActiveView(view);
}

////////////////////////////////////////////////////////////////////////////////
// Views that consist of a dialog

LRESULT CFormView::DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	const LRESULT result = CScrollView::DefWindowProc(message, wParam, lParam);
	if(message == WM_CREATE)
	{
		const DialogTemplate *tmpl = FindDialogTemplate(static_cast<int>(m_templateID));
		auto widget = Native<MfcWidget>(this);
		if(!tmpl || !widget)
			return -1;
		auto form = new NativeDialog{*tmpl, widget->viewport()};
		form->move(0, 0);
		form->show();
		SetScrollSizes(MM_TEXT, {form->width(), form->height()});
	}
	return result;
}
void CFormView::OnInitialUpdate()
{
	UpdateData(FALSE);
	CScrollView::OnInitialUpdate();
}

////////////////////////////////////////////////////////////////////////////////
// Buttons that are drawn by the program

class OwnerDrawButton : public QAbstractButton
{
public:
	using QAbstractButton::QAbstractButton;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QImage picture{size(), QImage::Format_RGB32};
		picture.fill(palette().color(QPalette::Window));
		if(ControlHost *host = ControlHost::Of(this); host && host->m_wnd)
		{
			DeviceContext dc;
			dc.target = &picture;
			DRAWITEMSTRUCT item{};
			item.CtlType = 4;  // ODT_BUTTON
			item.CtlID = static_cast<UINT>(host->m_id);
			item.itemState = (isDown() ? ODS_SELECTED : 0u) | (isEnabled() ? 0u : ODS_DISABLED) | (hasFocus() ? ODS_FOCUS : 0u);
			item.hwndItem = host->Handle();
			item.hDC = &dc;
			item.rcItem = {0, 0, width(), height()};
			FromQt([&] {
				if(auto button = dynamic_cast<CButton *>(host->m_wnd))
					button->DrawItem(&item);
			});
		}
		QPainter{this}.drawImage(0, 0, picture);
	}
};
QWidget *CreateOwnerDrawButton(QWidget *parent) { return new OwnerDrawButton{parent}; }

INT_PTR CColorDialog::DoModal()
{
	const auto toQt = [](COLORREF c) { return QColor{GetRValue(c), GetGValue(c), GetBValue(c)}; };
	for(int i = 0; m_cc.lpCustColors && i < 16; i++)
		QColorDialog::setCustomColor(i, toQt(m_cc.lpCustColors[i]));
	QWidget *parent = IsWindow(m_cc.hwndOwner) ? ToWidget(m_cc.hwndOwner)->window() : QApplication::activeWindow();
	const QColor color = QColorDialog::getColor(toQt(m_cc.rgbResult), parent, {}, QColorDialog::DontUseNativeDialog);
	for(int i = 0; m_cc.lpCustColors && i < 16; i++)
	{
		const QColor c = QColorDialog::customColor(i);
		m_cc.lpCustColors[i] = RGB(c.red(), c.green(), c.blue());
	}
	if(!color.isValid())
		return IDCANCEL;
	m_cc.rgbResult = RGB(color.red(), color.green(), color.blue());
	return IDOK;
}
