// Tree control of MFC. Unlike most other controls, it does not use the one of Qt: the program follows
// every message of the mouse, so it has to receive the same ones in the same order as on Windows.

#include "mfcqt.h"

#include <QApplication>
#include <QHelpEvent>
#include <QLineEdit>
#include <QPainter>
#include <QPointer>
#include <QScrollBar>
#include <QToolTip>

#include <algorithm>
#include <unordered_map>

static QString FromWide(const TCHAR *s) { return s ? QString::fromWCharArray(s) : QString{}; }

namespace
{
struct Item
{
	HTREEITEM handle = nullptr;
	Item *parent = nullptr, *previous = nullptr, *next = nullptr, *first = nullptr, *last = nullptr;
	std::wstring text;
	bool callback = false;  // The program is asked for the text
	int image = 0, selectedImage = 0;
	UINT state = 0;
	LPARAM data = 0;
};

class TreeWidget : public MfcWidget
{
public:
	explicit TreeWidget(QWidget *parent)
		: MfcWidget{parent}
	{
		setFocusPolicy(Qt::StrongFocus);
	}
	~TreeWidget() override
	{
		m_editor = nullptr;
		if(m_edit.m_hWnd)
			m_edit.UnsubclassWindow();
	}

	////////////////////////////////////////////////////////////////////////////
	// Items

	// Handles are never used again, because the program sometimes compares the ones of deleted items
	Item *Find(HTREEITEM handle)
	{
		const auto it = m_items.find(handle);
		return it != m_items.end() ? it->second.get() : nullptr;
	}
	static HTREEITEM Handle(const Item *item) { return item ? item->handle : nullptr; }

	Item *Insert(HTREEITEM parentHandle, HTREEITEM after)
	{
		Item *parent = (!parentHandle || parentHandle == TVI_ROOT) ? &m_root : Find(parentHandle);
		if(!parent)
			return nullptr;
		auto owned = std::make_unique<Item>();
		Item *item = owned.get();
		item->handle = reinterpret_cast<HTREEITEM>(++m_lastHandle << 4);
		item->parent = parent;
		Item *previous = after == TVI_FIRST ? nullptr : parent->last;
		if(Item *wanted = (after == TVI_FIRST || after == TVI_LAST || after == TVI_SORT) ? nullptr : Find(after); wanted && wanted->parent == parent)
			previous = wanted;
		item->previous = previous;
		item->next = previous ? previous->next : parent->first;
		(item->previous ? item->previous->next : parent->first) = item;
		(item->next ? item->next->previous : parent->last) = item;
		m_items.emplace(item->handle, std::move(owned));
		return item;
	}
	// Moves an item with TVI_SORT to the right place as soon as its text is known
	void Sort(Item *item)
	{
		Item *parent = item->parent;
		const QString text = Text(item);
		Item *next = parent->first;
		while(next && (next == item || QString::localeAwareCompare(Text(next), text) <= 0))
			next = next->next;
		if(!next)
			return;  // Already at the end
		Unlink(item);
		item->parent = parent;
		item->next = next;
		item->previous = next->previous;
		(item->previous ? item->previous->next : parent->first) = item;
		next->previous = item;
	}
	void Unlink(Item *item)
	{
		(item->previous ? item->previous->next : item->parent->first) = item->next;
		(item->next ? item->next->previous : item->parent->last) = item->previous;
		item->previous = item->next = nullptr;
	}
	static bool Contains(const Item *ancestor, const Item *item)
	{
		while(item && item != ancestor)
			item = item->parent;
		return item != nullptr;
	}
	void Forget(Item *item)
	{
		while(item->first)
		{
			Item *child = item->first;
			Unlink(child);
			Forget(child);
		}
		for(Item **known : {&m_selected, &m_drop, &m_top, &m_pressed, &m_edited})
		{
			if(*known == item)
				*known = nullptr;
		}
		m_items.erase(item->handle);
	}
	void Delete(Item *item)
	{
		if(m_edited && Contains(item, m_edited))
			EndEdit(true);
		if(Contains(item, m_selected))
		{
			// The selection moves to the nearest remaining item
			Item *next = item->next ? item->next : item->previous ? item->previous : item->parent != &m_root ? item->parent : nullptr;
			const HTREEITEM handle = item->handle;
			Select(next, TVC_UNKNOWN, false);
			if(Find(handle) != item)
				return;
		}
		if(m_top && Contains(item, m_top))
			m_top = item->next ? item->next : item->previous ? item->previous : item->parent != &m_root ? item->parent : nullptr;
		Unlink(item);
		Forget(item);
		Changed();
	}
	void Clear()
	{
		if(m_editor)
			EndEdit(true);
		m_selected = nullptr;
		Forget(&m_root);
		Changed();
	}

	QString Text(Item *item)
	{
		ControlHost *host = ControlHost::Of(this);
		if(!item->callback || !host)
			return QString::fromStdWString(item->text);
		TCHAR buffer[1024]{};
		NMTVDISPINFO info{};
		info.item = Describe(item);
		info.item.mask = TVIF_TEXT;
		info.item.pszText = buffer;
		info.item.cchTextMax = static_cast<int>(std::size(buffer));
		NotifyControl(host, info.hdr, TVN_GETDISPINFO);
		return FromWide(info.item.pszText);
	}
	static void SetText(Item *item, LPCTSTR text)
	{
		item->callback = text == LPSTR_TEXTCALLBACK;
		item->text = item->callback || !text ? std::wstring{} : std::wstring{text};
	}
	TVITEM Describe(const Item *item) const
	{
		TVITEM info{};
		if(!item)
			return info;
		info.mask = TVIF_HANDLE | TVIF_IMAGE | TVIF_SELECTEDIMAGE | TVIF_STATE | TVIF_PARAM;
		info.hItem = item->handle;
		info.state = item->state | (item == m_selected ? TVIS_SELECTED : 0);
		info.stateMask = ~0u;
		info.iImage = item->image;
		info.iSelectedImage = item->selectedImage;
		info.cChildren = item->first != nullptr;
		info.lParam = item->data;
		return info;
	}

	LRESULT Notify(int code, UINT action = 0, const Item *from = nullptr, const Item *to = nullptr, QPoint pos = {})
	{
		ControlHost *host = ControlHost::Of(this);
		if(!host)
			return 0;
		NMTREEVIEW info{};
		info.action = action;
		info.itemOld = Describe(from);
		info.itemNew = Describe(to);
		info.ptDrag = {pos.x(), pos.y()};
		return NotifyControl(host, info.hdr, code);
	}

	bool Select(Item *item, UINT action, bool ask = true)
	{
		if(item == m_selected)
		{
			if(item)
				ShowItem(item);
			return true;
		}
		const HTREEITEM handle = Handle(item);
		if(ask && Notify(TVN_SELCHANGING, action, m_selected, item))
			return false;
		item = Find(handle);
		Item *previous = std::exchange(m_selected, item);
		if(item)
			ShowItem(item);
		InvalidateArea(viewport()->rect());
		Notify(TVN_SELCHANGED, action, previous, item);
		return true;
	}

	bool Expand(Item *item, UINT code, bool user)
	{
		if(!item->first)
			return false;
		const bool expanded = item->state & TVIS_EXPANDED;
		code &= 3;
		const bool expand = code == TVE_TOGGLE ? !expanded : code == TVE_EXPAND;
		if(expand == expanded)
			return true;
		const HTREEITEM handle = item->handle;
		const bool notify = user || !(item->state & TVIS_EXPANDEDONCE);  // As on Windows
		if(notify && Notify(TVN_ITEMEXPANDING, expand ? TVE_EXPAND : TVE_COLLAPSE, nullptr, item))
			return false;
		item = Find(handle);
		if(!item)
			return false;
		item->state = expand ? item->state | TVIS_EXPANDED | TVIS_EXPANDEDONCE : item->state & ~static_cast<UINT>(TVIS_EXPANDED);
		Changed();
		if(!expand && m_selected != item && Contains(item, m_selected))
			Select(item, TVC_UNKNOWN);
		if(notify)
			Notify(TVN_ITEMEXPANDED, expand ? TVE_EXPAND : TVE_COLLAPSE, nullptr, item);
		item = Find(handle);
		if(user && expand && item)
		{
			// Shows as many of the new items as possible
			ShowRow(RowOf(LastVisible(item)));
			ShowRow(RowOf(item));
		}
		return true;
	}

	////////////////////////////////////////////////////////////////////////////
	// Layout

	void Changed()
	{
		m_rowsValid = false;
		InvalidateArea(viewport()->rect());
		if(!std::exchange(m_updatePending, true))
			QMetaObject::invokeMethod(this, [this] { UpdateBars(); }, Qt::QueuedConnection);
	}
	const std::vector<Item *> &Rows()
	{
		if(m_rowsValid)
			return m_rows;
		m_rowsValid = true;
		m_rows.clear();
		AddRows(&m_root);
		if(const int row = m_top ? RowOf(m_top) : -1; row >= 0)
			m_topRow = row;
		m_topRow = std::clamp(m_topRow, 0, std::max(static_cast<int>(m_rows.size()) - Page(), 0));
		m_top = m_topRow < static_cast<int>(m_rows.size()) ? m_rows[static_cast<size_t>(m_topRow)] : nullptr;
		return m_rows;
	}
	int RowOf(const Item *item)
	{
		const auto &rows = Rows();
		const auto it = std::find(rows.begin(), rows.end(), item);
		return it != rows.end() ? static_cast<int>(it - rows.begin()) : -1;
	}
	static Item *LastVisible(Item *item)
	{
		while(item->last && (item->state & TVIS_EXPANDED))
			item = item->last;
		return item;
	}
	int RowHeight() const { return std::max(16, (fontMetrics().height() + 3) & ~1); }
	int Page() const { return std::max(viewport()->height() / RowHeight(), 1); }
	bool HasButtons() const { return Style() & TVS_HASBUTTONS; }
	bool HasLines() const { return Style() & TVS_HASLINES; }
	DWORD Style() const { const ControlHost *host = ControlHost::Of(this); return host ? host->m_style : 0; }
	int Level(const Item *item) const
	{
		int level = (Style() & TVS_LINESATROOT) && (HasButtons() || HasLines()) ? 1 : 0;
		for(item = item->parent; item && item != &m_root; item = item->parent)
			level++;
		return level;
	}
	int ImageX(const Item *item) const { return Level(item) * indent - m_scrollX; }
	int TextX(const Item *item) const { return ImageX(item) + (images ? 19 : 0); }
	QFont FontOf(const Item *item) const
	{
		QFont f = font();
		f.setBold(item->state & TVIS_BOLD);
		return f;
	}
	int TextWidth(Item *item) { return QFontMetrics{FontOf(item)}.horizontalAdvance(Text(item)) + 5; }
	QRect RowRect(int row) const { return {0, (row - m_topRow) * RowHeight(), viewport()->width(), RowHeight()}; }
	QRect TextRect(int row)
	{
		Item *item = Rows()[static_cast<size_t>(row)];
		return {TextX(item), RowRect(row).top(), TextWidth(item), RowHeight()};
	}
	void SetTop(int row)
	{
		const auto &rows = Rows();
		row = std::clamp(row, 0, std::max(static_cast<int>(rows.size()) - Page(), 0));
		if(row == m_topRow)
			return;
		if(m_editor)
			EndEdit(false);
		m_topRow = row;
		m_top = static_cast<size_t>(row) < Rows().size() ? Rows()[static_cast<size_t>(row)] : nullptr;
		verticalScrollBar()->setValue(m_topRow);
		InvalidateArea(viewport()->rect());
	}
	void ShowRow(int row)
	{
		if(row < 0)
			return;
		if(row < m_topRow)
			SetTop(row);
		else if(row >= m_topRow + Page())
			SetTop(row - Page() + 1);
	}
	void ShowItem(Item *item)
	{
		for(Item *parent = item->parent; parent && parent != &m_root; parent = parent->parent)
		{
			if(!(parent->state & TVIS_EXPANDED))
			{
				const HTREEITEM handle = item->handle;
				Expand(parent, TVE_EXPAND, false);
				if(Find(handle) != item)
					return;
			}
		}
		ShowRow(RowOf(item));
	}
	// The horizontal bar depends on the widest text, which is only measured for the visible part like on Windows
	void UpdateBars()
	{
		m_updatePending = false;
		for(int pass = 0; pass < 2; pass++)
		{
			const auto &rows = Rows();
			const int page = Page(), count = static_cast<int>(rows.size());
			int widest = 0;
			for(int row = m_topRow; row < std::min(count, m_topRow + page + 1); row++)
				widest = std::max(widest, TextRect(row).right() + 1 + m_scrollX);
			const int width = viewport()->width();
			const bool vertical = count > page, horizontal = widest > width && !(Style() & TVS_NOHSCROLL);
			if(!horizontal)
				m_scrollX = 0;
			m_scrollX = std::clamp(m_scrollX, 0, std::max(widest - width, 0));
			for(auto [bar, range, step, value] : {std::tuple{verticalScrollBar(), count - page, page, m_topRow}, {horizontalScrollBar(), widest - width, width, m_scrollX}})
			{
				bar->setPageStep(step);
				bar->setRange(0, std::max(range, 0));
				bar->setValue(value);
			}
			setVerticalScrollBarPolicy(vertical ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
			setHorizontalScrollBarPolicy(horizontal ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
		}
		InvalidateArea(viewport()->rect());
	}

	Item *HitTest(const QPoint &pos, UINT &flags)
	{
		const auto &rows = Rows();
		flags = 0;
		const QRect area = viewport()->rect();
		if(!area.contains(pos))
		{
			flags = (pos.y() < area.top() ? TVHT_ABOVE : pos.y() > area.bottom() ? TVHT_BELOW : 0) | (pos.x() < area.left() ? TVHT_TOLEFT : pos.x() > area.right() ? TVHT_TORIGHT : 0);
			return nullptr;
		}
		const int row = m_topRow + pos.y() / RowHeight();
		if(static_cast<size_t>(row) >= rows.size())
		{
			flags = TVHT_NOWHERE;
			return nullptr;
		}
		Item *item = rows[static_cast<size_t>(row)];
		const int x = pos.x(), image = ImageX(item), text = TextX(item);
		if(x < image)
			flags = (HasButtons() && item->first && x >= image - indent) ? TVHT_ONITEMBUTTON : TVHT_ONITEMINDENT;
		else if(x < text)
			flags = TVHT_ONITEMICON;
		else
			flags = x < text + TextWidth(item) ? TVHT_ONITEMLABEL : TVHT_ONITEMRIGHT;
		return item;
	}

	////////////////////////////////////////////////////////////////////////////
	// Changing the text of an item

	CEdit *Edit(Item *item)
	{
		ControlHost *host = ControlHost::Of(this);
		if(!host || !(Style() & TVS_EDITLABELS))
			return nullptr;
		EndEdit(false);
		const HTREEITEM handle = item->handle;
		ShowItem(item);
		if(Find(handle) != item)
			return nullptr;
		if(!hasFocus())
			setFocus();
		auto editor = new QLineEdit{viewport()};
		editor->hide();
		editor->setFont(FontOf(item));
		if(m_edit.m_hWnd)
			m_edit.UnsubclassWindow();
		m_edit.SubclassWindow((new ControlHost{editor, 0, WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, L"Edit"})->Handle());
		m_editor = editor;
		m_edited = item;
		editor->setText(Text(item));
		NMTVDISPINFO info{};
		info.item = Describe(item);
		std::wstring text = Text(item).toStdWString();
		info.item.mask |= TVIF_TEXT;
		info.item.pszText = text.data();
		info.item.cchTextMax = static_cast<int>(text.size() + 1);
		if(NotifyControl(host, info.hdr, TVN_BEGINLABELEDIT) || m_editor != editor || Find(handle) != item)
		{
			if(m_editor == editor)
				RemoveEditor();
			return nullptr;
		}
		const auto resize = [this, editor] {
			const int row = m_edited ? RowOf(m_edited) : -1;
			if(row < 0)
				return;
			const QRect rect = TextRect(row);
			const int left = rect.left() - 1, width = editor->fontMetrics().horizontalAdvance(editor->text()) + 20;
			editor->setGeometry(left, rect.top() - 1, std::clamp(width, 30, std::max(viewport()->width() - left, 30)), rect.height() + 2);
		};
		connect(editor, &QLineEdit::textChanged, this, resize);
		resize();
		editor->installEventFilter(this);
		editor->show();
		editor->selectAll();
		editor->setFocus();
		return &m_edit;
	}
	void RemoveEditor()
	{
		QLineEdit *editor = m_editor;
		m_editor = nullptr;
		m_edited = nullptr;
		if(!editor)
			return;
		const bool focus = editor->hasFocus();
		editor->removeEventFilter(this);
		editor->disconnect(this);
		if(focus)
			setFocus();
		editor->hide();
		if(m_edit.m_hWnd)
			m_edit.UnsubclassWindow();
		editor->deleteLater();
	}
	bool EndEdit(bool cancel)
	{
		if(!m_editor || !m_edited)
			return false;
		std::wstring text = m_editor->text().toStdWString();
		const HTREEITEM handle = m_edited->handle;
		NMTVDISPINFO info{};
		info.item = Describe(m_edited);
		info.item.mask = TVIF_HANDLE | TVIF_PARAM | (cancel ? 0 : TVIF_TEXT);
		info.item.pszText = cancel ? nullptr : text.data();
		info.item.cchTextMax = static_cast<int>(text.size() + 1);
		RemoveEditor();
		ControlHost *host = ControlHost::Of(this);
		const bool accepted = host && NotifyControl(host, info.hdr, TVN_ENDLABELEDIT);
		if(Item *item = Find(handle); item && accepted && !cancel)
		{
			SetText(item, text.c_str());
			Changed();
		}
		return true;
	}

	////////////////////////////////////////////////////////////////////////////
	// Messages

	bool ControlMessage(UINT message, WPARAM wParam, LPARAM lParam, LRESULT &result) override
	{
		const QPoint pos{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		result = 0;
		switch(message)
		{
		case WM_PAINT:
			Paint();
			return true;
		case WM_ERASEBKGND:
			result = 1;
			return true;
		case WM_SIZE:
		case WM_SETFONT:
			Changed();
			return message == WM_SIZE;
		case WM_SETFOCUS:
		case WM_KILLFOCUS:
			InvalidateArea(viewport()->rect());
			return true;
		case WM_LBUTTONDOWN:
		case WM_RBUTTONDOWN:
			Press(pos, message == WM_RBUTTONDOWN);
			return true;
		case WM_LBUTTONDBLCLK:
			DoubleClick(pos);
			return true;
		case WM_MOUSEMOVE:
			Move(pos);
			return true;
		case WM_LBUTTONUP:
		case WM_RBUTTONUP:
			Release(pos, message == WM_RBUTTONUP);
			return true;
		case WM_TIMER:
			if(wParam != editTimer)
				return false;
			::KillTimer(ControlHost::Of(this)->Handle(), editTimer);
			if(m_selected && Handle(m_selected) == m_editNext)
				Edit(m_selected);
			return true;
		case WM_KEYDOWN:
			KeyDown(static_cast<UINT>(wParam));
			return true;
		case WM_CHAR:
			Search(static_cast<char32_t>(wParam));
			return true;
		case WM_MOUSEWHEEL:
			m_wheel += static_cast<short>(HIWORD(wParam)) * 3;
			SetTop(m_topRow - m_wheel / 120);
			m_wheel %= 120;
			return true;
		case WM_MOUSEHWHEEL:
			SetScrollX(m_scrollX + static_cast<short>(HIWORD(wParam)) / 4);
			return true;
		case WM_VSCROLL:
		case WM_HSCROLL:
		{
			const bool vertical = message == WM_VSCROLL;
			QScrollBar *bar = vertical ? verticalScrollBar() : horizontalScrollBar();
			const int line = vertical ? 1 : 16, now = vertical ? m_topRow : m_scrollX;
			int to = now;
			switch(LOWORD(wParam))
			{
			case SB_LINEUP: to = now - line; break;
			case SB_LINEDOWN: to = now + line; break;
			case SB_PAGEUP: to = now - bar->pageStep(); break;
			case SB_PAGEDOWN: to = now + bar->pageStep(); break;
			case SB_TOP: to = 0; break;
			case SB_BOTTOM: to = bar->maximum(); break;
			case SB_THUMBTRACK: case SB_THUMBPOSITION: to = bar->sliderPosition(); break;
			}
			vertical ? SetTop(to) : SetScrollX(to);
			return true;
		}
		case TVM_ENSUREVISIBLE:
			if(Item *item = Find(reinterpret_cast<HTREEITEM>(lParam)))
				ShowItem(item);
			return true;
		default:
			return false;
		}
	}

	std::unordered_map<HTREEITEM, std::unique_ptr<Item>> m_items;
	Item m_root;
	Item *m_selected = nullptr, *m_drop = nullptr, *m_edited = nullptr;
	HIMAGELIST images = nullptr;
	CEdit m_edit;
	QLineEdit *m_editor = nullptr;
	int m_topRow = 0;
	static constexpr int indent = 19;

protected:
	bool eventFilter(QObject *object, QEvent *event) override
	{
		if(object == m_editor && event->type() == QEvent::FocusOut)
		{
			const auto reason = static_cast<QFocusEvent *>(event)->reason();
			if(reason != Qt::PopupFocusReason && reason != Qt::ActiveWindowFocusReason)
				EndEdit(false);
		} else if(object == m_editor && event->type() == QEvent::KeyPress)
		{
			const int key = static_cast<QKeyEvent *>(event)->key();
			if(key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape)
			{
				EndEdit(key == Qt::Key_Escape);
				return true;
			}
		}
		return MfcWidget::eventFilter(object, event);
	}
	bool viewportEvent(QEvent *event) override
	{
		if(event->type() != QEvent::ToolTip)
			return MfcWidget::viewportEvent(event);
		// Shows texts that do not fit
		auto help = static_cast<QHelpEvent *>(event);
		UINT flags = 0;
		Item *item = HitTest(help->pos(), flags);
		const int row = item ? RowOf(item) : -1;
		const QRect rect = row >= 0 ? TextRect(row) : QRect{};
		if((flags & TVHT_ONITEM) && (rect.right() > viewport()->width() || rect.left() < 0))
			QToolTip::showText(viewport()->mapToGlobal(rect.topLeft() + QPoint{0, -4}), Text(item).toHtmlEscaped(), viewport(), RowRect(row));
		else
			QToolTip::hideText();
		return true;
	}

private:
	static constexpr UINT_PTR editTimer = 0x4541;

	void AddRows(Item *parent)
	{
		for(Item *item = parent->first; item; item = item->next)
		{
			m_rows.push_back(item);
			if(item->first && (item->state & TVIS_EXPANDED))
				AddRows(item);
		}
	}
	void SetScrollX(int x)
	{
		x = std::clamp(x, 0, horizontalScrollBar()->maximum());
		if(x == m_scrollX)
			return;
		m_scrollX = x;
		horizontalScrollBar()->setValue(x);
		InvalidateArea(viewport()->rect());
	}

	void Paint()
	{
		const auto &rows = Rows();
		const QRegion region = std::exchange(m_update, {});
		m_erase = false;
		const auto color = [](int index) { const COLORREF c = GetSysColor(index); return QColor{GetRValue(c), GetGValue(c), GetBValue(c)}; };
		QPainter p{&m_picture};
		p.setClipRegion(region);
		p.fillRect(m_picture.rect(), color(COLOR_WINDOW));
		const QColor lines = color(COLOR_BTNSHADOW).lightness() < 40 ? QColor{0x70, 0x70, 0x70} : color(COLOR_BTNSHADOW);
		const auto dots = [&](int x0, int y0, int x1, int y1) {
			p.setPen(lines);
			for(int y = y0; y <= y1; y++)
				for(int x = x0; x <= x1; x++)
					if(!((x + m_scrollX + y + m_topRow * RowHeight()) & 1))
						p.drawPoint(x, y);
		};
		const int height = RowHeight();
		for(int row = m_topRow; row < static_cast<int>(rows.size()) && RowRect(row).top() < m_picture.height(); row++)
		{
			Item *item = rows[static_cast<size_t>(row)];
			const QRect rect = RowRect(row);
			const int x = ImageX(item), middle = rect.top() + height / 2, glyph = x - indent / 2 - 1;
			const bool atLeft = x < indent - m_scrollX;  // No space for lines and buttons
			if(HasLines() && !atLeft)
			{
				dots(glyph, middle, x - 1, middle);
				if(item->previous || item->parent != &m_root)
					dots(glyph, rect.top(), glyph, middle);
				if(item->next)
					dots(glyph, middle, glyph, rect.bottom());
				int column = glyph - indent;
				for(const Item *parent = item->parent; parent != &m_root; parent = parent->parent, column -= indent)
				{
					if(parent->next && column >= -m_scrollX)
						dots(column, rect.top(), column, rect.bottom());
				}
			}
			if(HasButtons() && item->first && !atLeft)
			{
				p.setPen(lines);
				p.setBrush(color(COLOR_WINDOW));
				p.drawRect(glyph - 4, middle - 4, 8, 8);
				p.setPen(color(COLOR_WINDOWTEXT));
				p.drawLine(glyph - 2, middle, glyph + 2, middle);
				if(!(item->state & TVIS_EXPANDED))
					p.drawLine(glyph, middle - 2, glyph, middle + 2);
			}
			const bool drop = m_drop == item, pressed = m_pressed == item && !m_pressedRight, selected = item == m_selected && !m_drop && (!m_pressed || m_pressedRight);
			const bool active = hasFocus() || m_editor, highlighted = drop || pressed || (selected && (active || (Style() & TVS_SHOWSELALWAYS)));
			if(const QImage image = ImageOf(images, selected ? item->selectedImage : item->image); !image.isNull())
			{
				p.setOpacity((item->state & TVIS_CUT) ? 0.5 : 1.0);
				p.drawImage(x, rect.top() + (height - image.height()) / 2, image);
				p.setOpacity(1.0);
			}
			if(item == m_edited)
				continue;
			const QRect textRect = TextRect(row);
			const bool strong = drop || pressed || active;
			if(highlighted)
				p.fillRect(textRect, color(strong ? COLOR_HIGHLIGHT : COLOR_BTNFACE));
			p.setFont(FontOf(item));
			p.setPen(color(highlighted && strong ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
			p.drawText(textRect.adjusted(2, 0, 20, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, Text(item));
		}
	}

	// The selection changes when the button is released, because the item could also be dragged somewhere else
	void Press(const QPoint &pos, bool right)
	{
		ControlHost *host = ControlHost::Of(this);
		::KillTimer(host->Handle(), editTimer);
		m_hadFocus = hasFocus();
		EndEdit(false);
		setFocus(Qt::MouseFocusReason);
		UINT flags = 0;
		Item *item = HitTest(pos, flags);
		if(!right && item && (flags & TVHT_ONITEMBUTTON))
		{
			m_waiting = false;
			Expand(item, TVE_TOGGLE, true);
			return;
		}
		m_waiting = true;
		m_pressedRight = right;
		m_pressed = (flags & TVHT_ONITEM) ? item : nullptr;
		m_pressPos = pos;
		InvalidateArea(viewport()->rect());
	}
	void Move(const QPoint &pos)
	{
		if(!m_waiting || (pos - m_pressPos).manhattanLength() < 5)
			return;
		m_waiting = false;
		Item *item = std::exchange(m_pressed, nullptr);
		InvalidateArea(viewport()->rect());
		if(item && !(Style() & TVS_DISABLEDRAGDROP))
			Notify(m_pressedRight ? TVN_BEGINRDRAG : TVN_BEGINDRAG, 0, nullptr, item, m_pressPos);
	}
	void Release(const QPoint &pos, bool right)
	{
		if(!std::exchange(m_waiting, false) || right != m_pressedRight)
			return;
		const HTREEITEM handle = Handle(std::exchange(m_pressed, nullptr));
		InvalidateArea(viewport()->rect());
		const QPointer<ControlHost> host{ControlHost::Of(this)};
		NMHDR header{};
		if(NotifyControl(host, header, right ? NM_RCLICK : NM_CLICK) || !host)
			return;
		if(right)
		{
			const QPoint screen = viewport()->mapToGlobal(pos);
			host->Dispatch(WM_CONTEXTMENU, reinterpret_cast<WPARAM>(host->Handle()), MAKELPARAM(screen.x(), screen.y()));
			return;
		}
		Item *item = Find(handle);
		if(!item)
			return;
		Item *const before = m_selected;
		if(item == before && m_hadFocus && (Style() & TVS_EDITLABELS) && !(Style() & TVS_SINGLEEXPAND))
		{
			// A second, slow click changes the text
			m_editNext = handle;
			::SetTimer(host->Handle(), editTimer, static_cast<UINT>(QApplication::doubleClickInterval()), nullptr);
			return;
		}
		const HTREEITEM old = Handle(before);
		if(!Select(item, TVC_BYMOUSE) || !(Style() & TVS_SINGLEEXPAND))
			return;
		item = Find(handle);
		if(!item)
			return;
		if(Handle(before) == handle)
		{
			Expand(item, TVE_TOGGLE, true);
			return;
		}
		if(!(GetKeyState(VK_CONTROL) & 0x8000))
		{
			for(Item *other = Find(old); other && other != &m_root; other = other->parent)
			{
				if(!Contains(other, item))
					Expand(other, TVE_COLLAPSE, true);
			}
		}
		if(Item *now = Find(handle))
			Expand(now, TVE_EXPAND, true);
	}
	void DoubleClick(const QPoint &pos)
	{
		const QPointer<ControlHost> host{ControlHost::Of(this)};
		::KillTimer(host->Handle(), editTimer);
		m_waiting = false;
		UINT flags = 0;
		Item *item = HitTest(pos, flags);
		if(item && (flags & TVHT_ONITEMBUTTON))
		{
			Expand(item, TVE_TOGGLE, true);
			return;
		}
		const HTREEITEM handle = Handle(item);
		NMHDR header{};
		if(NotifyControl(host, header, NM_DBLCLK) || !host)
			return;
		if(item = Find(handle); item && (flags & TVHT_ONITEM))
			Expand(item, TVE_TOGGLE, true);
	}

	void KeyDown(UINT key)
	{
		if(key == VK_RETURN)
		{
			NMHDR header{};
			NotifyControl(ControlHost::Of(this), header, NM_RETURN);
			return;
		}
		const auto &rows = Rows();
		if(rows.empty())
			return;
		if(GetKeyState(VK_CONTROL) & 0x8000)
		{
			switch(key)
			{
			case VK_UP: SetTop(m_topRow - 1); break;
			case VK_DOWN: SetTop(m_topRow + 1); break;
			case VK_PRIOR: SetTop(m_topRow - Page()); break;
			case VK_NEXT: SetTop(m_topRow + Page()); break;
			case VK_HOME: SetTop(0); break;
			case VK_END: SetTop(static_cast<int>(rows.size())); break;
			}
			return;
		}
		const int count = static_cast<int>(rows.size()), now = m_selected ? RowOf(m_selected) : -1;
		int to = -1;
		switch(key)
		{
		case VK_UP: to = std::max(now - 1, 0); break;
		case VK_DOWN: to = std::min(now + 1, count - 1); break;
		case VK_PRIOR: to = std::max(now - Page() + 1, 0); break;
		case VK_NEXT: to = std::min(now + Page() - 1, count - 1); break;
		case VK_HOME: to = 0; break;
		case VK_END: to = count - 1; break;
		case VK_LEFT:
			if(m_selected && m_selected->first && (m_selected->state & TVIS_EXPANDED))
				Expand(m_selected, TVE_COLLAPSE, true);
			else if(m_selected && m_selected->parent != &m_root)
				Select(m_selected->parent, TVC_BYKEYBOARD);
			break;
		case VK_BACK:
			if(m_selected && m_selected->parent != &m_root)
				Select(m_selected->parent, TVC_BYKEYBOARD);
			break;
		case VK_RIGHT:
			if(m_selected && m_selected->first && !(m_selected->state & TVIS_EXPANDED))
				Expand(m_selected, TVE_EXPAND, true);
			else if(m_selected && m_selected->first)
				Select(m_selected->first, TVC_BYKEYBOARD);
			break;
		case VK_ADD: case VK_SUBTRACT:
			if(m_selected)
				Expand(m_selected, key == VK_ADD ? TVE_EXPAND : TVE_COLLAPSE, true);
			break;
		}
		if(to >= 0)
			Select(rows[static_cast<size_t>(to)], TVC_BYKEYBOARD);
	}
	// Jumps to the next text that starts with the typed letters
	void Search(char32_t c)
	{
		const auto &rows = Rows();
		if(c < U' ' || rows.empty())
			return;
		if(!m_searchTime.isValid() || m_searchTime.elapsed() > 1000)
			m_search.clear();
		m_searchTime.start();
		const QString typed = QString::fromUcs4(&c, 1);
		const bool repeated = m_search == typed;
		if(!repeated)
			m_search += typed;
		const size_t start = m_selected ? static_cast<size_t>(std::max(RowOf(m_selected), 0)) : 0, skip = (m_search.size() == 1) ? 1 : 0;
		for(size_t i = 0; i < rows.size(); i++)
		{
			Item *item = rows[(start + skip + i) % rows.size()];
			if(Text(item).startsWith(m_search, Qt::CaseInsensitive))
			{
				Select(item, TVC_BYKEYBOARD);
				return;
			}
		}
	}

	uintptr_t m_lastHandle = 0;
	std::vector<Item *> m_rows;
	bool m_rowsValid = true, m_updatePending = false;
	Item *m_top = nullptr, *m_pressed = nullptr;
	int m_scrollX = 0, m_wheel = 0;
	bool m_waiting = false, m_pressedRight = false, m_hadFocus = false;  // Waiting: could become a click or a drag
	QPoint m_pressPos;
	HTREEITEM m_editNext = nullptr;
	QString m_search;
	QElapsedTimer m_searchTime;
};

TreeWidget *Tree(const CWnd *wnd) { return IsWindow(wnd->GetSafeHwnd()) ? dynamic_cast<TreeWidget *>(ToWidget(wnd->m_hWnd)) : nullptr; }
Item *ItemOf(const CWnd *wnd, HTREEITEM handle) { auto tree = Tree(wnd); return tree ? tree->Find(handle) : nullptr; }
}  // namespace

QWidget *CreateTree(QWidget *parent, DWORD style)
{
	auto tree = new TreeWidget{parent};
	if(style & WS_BORDER)
		tree->setFrameStyle(QFrame::Box | QFrame::Plain);
	return tree;
}

BOOL CTreeCtrl::Create(DWORD style, const RECT &rect, CWnd *parent, UINT id) { return CWnd::Create(L"SysTreeView32", nullptr, style, rect, parent, id); }

HTREEITEM CTreeCtrl::InsertItem(UINT mask, LPCTSTR text, int image, int selectedImage, UINT state, UINT stateMask, LPARAM data, HTREEITEM parent, HTREEITEM after)
{
	auto tree = Tree(this);
	Item *item = tree ? tree->Insert(parent, after) : nullptr;
	if(!item)
		return nullptr;
	const HTREEITEM handle = item->handle;
	SetItem(handle, mask, text, image, selectedImage, state, stateMask, data);
	if(after == TVI_SORT)
		tree->Sort(item);
	tree->Changed();
	return handle;
}
HTREEITEM CTreeCtrl::InsertItem(LPCTSTR text, int image, int selectedImage, HTREEITEM parent, HTREEITEM after) { return InsertItem(TVIF_TEXT | TVIF_IMAGE | TVIF_SELECTEDIMAGE, text, image, selectedImage, 0, 0, 0, parent, after); }
HTREEITEM CTreeCtrl::InsertItem(LPCTSTR text, HTREEITEM parent, HTREEITEM after) { return InsertItem(TVIF_TEXT, text, 0, 0, 0, 0, 0, parent, after); }
BOOL CTreeCtrl::DeleteItem(HTREEITEM handle)
{
	auto tree = Tree(this);
	if(!tree)
		return FALSE;
	if(handle == TVI_ROOT || !handle)
	{
		tree->Clear();
		return TRUE;
	}
	Item *item = tree->Find(handle);
	if(item)
		tree->Delete(item);
	return item != nullptr;
}
BOOL CTreeCtrl::DeleteAllItems() { return DeleteItem(TVI_ROOT); }
UINT CTreeCtrl::GetCount() const { auto tree = Tree(this); return tree ? static_cast<UINT>(tree->m_items.size()) : 0; }

BOOL CTreeCtrl::SetItem(HTREEITEM handle, UINT mask, LPCTSTR text, int image, int selectedImage, UINT state, UINT stateMask, LPARAM data)
{
	Item *item = ItemOf(this, handle);
	if(!item)
		return FALSE;
	if(mask & TVIF_TEXT)
		TreeWidget::SetText(item, text);
	if(mask & TVIF_IMAGE)
		item->image = image;
	if(mask & TVIF_SELECTEDIMAGE)
		item->selectedImage = selectedImage;
	if(mask & TVIF_STATE)
		item->state = (item->state & ~stateMask) | (state & stateMask);
	if(mask & TVIF_PARAM)
		item->data = data;
	auto tree = Tree(this);
	if((mask & TVIF_STATE) && (stateMask & TVIS_EXPANDED))
		tree->Changed();
	else if(mask & (TVIF_TEXT | TVIF_IMAGE | TVIF_SELECTEDIMAGE | TVIF_STATE))
		tree->InvalidateArea(tree->viewport()->rect());
	return TRUE;
}
BOOL CTreeCtrl::SetItem(TVITEM *info) { return SetItem(info->hItem, info->mask, info->pszText, info->iImage, info->iSelectedImage, info->state, info->stateMask, info->lParam); }
BOOL CTreeCtrl::GetItem(TVITEM *info) const
{
	auto tree = Tree(this);
	Item *item = tree ? tree->Find(info->hItem) : nullptr;
	if(!item)
		return FALSE;
	const TVITEM all = tree->Describe(item);
	if((info->mask & TVIF_TEXT) && info->pszText && info->cchTextMax > 0)
		CopyOut(tree->Text(item).toStdWString(), info->pszText, info->cchTextMax);
	if(info->mask & TVIF_IMAGE)
		info->iImage = all.iImage;
	if(info->mask & TVIF_SELECTEDIMAGE)
		info->iSelectedImage = all.iSelectedImage;
	if(info->mask & TVIF_CHILDREN)
		info->cChildren = all.cChildren;
	if(info->mask & TVIF_PARAM)
		info->lParam = all.lParam;
	info->state = all.state;
	return TRUE;
}
BOOL CTreeCtrl::SetItemText(HTREEITEM item, LPCTSTR text) { return SetItem(item, TVIF_TEXT, text, 0, 0, 0, 0, 0); }
CString CTreeCtrl::GetItemText(HTREEITEM handle) const
{
	auto tree = Tree(this);
	Item *item = tree ? tree->Find(handle) : nullptr;
	return item ? CString{tree->Text(item).toStdWString().c_str()} : CString{};
}
BOOL CTreeCtrl::SetItemImage(HTREEITEM item, int image, int selectedImage) { return SetItem(item, TVIF_IMAGE | TVIF_SELECTEDIMAGE, nullptr, image, selectedImage, 0, 0, 0); }
BOOL CTreeCtrl::GetItemImage(HTREEITEM handle, int &image, int &selectedImage) const
{
	const Item *item = ItemOf(this, handle);
	if(item)
	{
		image = item->image;
		selectedImage = item->selectedImage;
	}
	return item != nullptr;
}
BOOL CTreeCtrl::SetItemState(HTREEITEM item, UINT state, UINT mask) { return SetItem(item, TVIF_STATE, nullptr, 0, 0, state, mask, 0); }
UINT CTreeCtrl::GetItemState(HTREEITEM handle, UINT mask) const
{
	auto tree = Tree(this);
	const Item *item = tree ? tree->Find(handle) : nullptr;
	return item ? tree->Describe(item).state & mask : 0;
}
BOOL CTreeCtrl::SetItemData(HTREEITEM item, DWORD_PTR data) { return SetItem(item, TVIF_PARAM, nullptr, 0, 0, 0, 0, static_cast<LPARAM>(data)); }
DWORD_PTR CTreeCtrl::GetItemData(HTREEITEM handle) const { const Item *item = ItemOf(this, handle); return item ? static_cast<DWORD_PTR>(item->data) : 0; }

HTREEITEM CTreeCtrl::GetNextItem(HTREEITEM handle, UINT code) const
{
	auto tree = Tree(this);
	if(!tree)
		return nullptr;
	Item *item = tree->Find(handle);
	const auto visible = [&](int offset) -> HTREEITEM {
		const int row = item ? tree->RowOf(item) : -1;
		return row < 0 || row + offset < 0 || static_cast<size_t>(row + offset) >= tree->Rows().size() ? nullptr : tree->Rows()[static_cast<size_t>(row + offset)]->handle;
	};
	switch(code)
	{
	case TVGN_ROOT: return TreeWidget::Handle(tree->m_root.first);
	case TVGN_CARET: return TreeWidget::Handle(tree->m_selected);
	case TVGN_DROPHILITE: return TreeWidget::Handle(tree->m_drop);
	case TVGN_FIRSTVISIBLE: return static_cast<size_t>(tree->m_topRow) < tree->Rows().size() ? tree->Rows()[static_cast<size_t>(tree->m_topRow)]->handle : nullptr;
	case TVGN_CHILD: return TreeWidget::Handle(!handle || handle == TVI_ROOT ? tree->m_root.first : item ? item->first : nullptr);
	case TVGN_NEXT: return TreeWidget::Handle(item ? item->next : nullptr);
	case TVGN_PREVIOUS: return TreeWidget::Handle(item ? item->previous : nullptr);
	case TVGN_PARENT: return TreeWidget::Handle(item && item->parent != &tree->m_root ? item->parent : nullptr);
	case TVGN_NEXTVISIBLE: return visible(1);
	case TVGN_PREVIOUSVISIBLE: return visible(-1);
	default: return nullptr;
	}
}
BOOL CTreeCtrl::Select(HTREEITEM handle, UINT code)
{
	auto tree = Tree(this);
	if(!tree)
		return FALSE;
	Item *item = tree->Find(handle);
	if(handle && !item)
		return FALSE;
	if(code == TVGN_CARET)
		return tree->Select(item, TVC_UNKNOWN);
	if(code == TVGN_DROPHILITE)
	{
		if(std::exchange(tree->m_drop, item) != item)
			tree->InvalidateArea(tree->viewport()->rect());
	} else if(code == TVGN_FIRSTVISIBLE && item)
	{
		tree->ShowItem(item);
		tree->SetTop(tree->RowOf(item));
	}
	return TRUE;
}
BOOL CTreeCtrl::Expand(HTREEITEM handle, UINT code)
{
	auto tree = Tree(this);
	Item *item = tree ? tree->Find(handle) : nullptr;
	return item && tree->Expand(item, code, false);
}
BOOL CTreeCtrl::EnsureVisible(HTREEITEM handle)
{
	auto tree = Tree(this);
	Item *item = tree ? tree->Find(handle) : nullptr;
	if(item)
		tree->ShowItem(item);
	return item != nullptr;
}
BOOL CTreeCtrl::GetItemRect(HTREEITEM handle, RECT *rect, BOOL textOnly) const
{
	auto tree = Tree(this);
	Item *item = tree ? tree->Find(handle) : nullptr;
	const int row = item ? tree->RowOf(item) : -1;
	if(row < 0)
		return FALSE;
	const QRect r = textOnly ? tree->TextRect(row) : tree->RowRect(row);
	*rect = {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
	return r.intersects(tree->viewport()->rect());
}
HTREEITEM CTreeCtrl::HitTest(CPoint pt, UINT *flags) const
{
	auto tree = Tree(this);
	UINT unused = 0;
	return tree ? TreeWidget::Handle(tree->HitTest({pt.x, pt.y}, flags ? *flags : unused)) : nullptr;
}
UINT CTreeCtrl::GetVisibleCount() const { auto tree = Tree(this); return tree ? static_cast<UINT>(tree->Page()) : 0; }
CImageList *CTreeCtrl::SetImageList(CImageList *list, int type)
{
	auto tree = Tree(this);
	if(tree && type == TVSIL_NORMAL)
	{
		tree->images = list ? list->m_hImageList : nullptr;
		tree->Changed();
	}
	return nullptr;
}
CEdit *CTreeCtrl::EditLabel(HTREEITEM handle)
{
	auto tree = Tree(this);
	Item *item = tree ? tree->Find(handle) : nullptr;
	return item ? tree->Edit(item) : nullptr;
}
CEdit *CTreeCtrl::GetEditControl() const { auto tree = Tree(this); return tree && tree->m_editor ? &tree->m_edit : nullptr; }
BOOL CTreeCtrl::EndEditLabelNow(BOOL cancel) { auto tree = Tree(this); return tree && tree->EndEdit(cancel); }
