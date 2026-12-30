// List control of MFC on top of Qt.

#include "mfcqt.h"

#include <QHeaderView>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPointer>
#include <QStyledItemDelegate>
#include <QTreeWidget>

#include <algorithm>

static QString FromWide(const TCHAR *s) { return s ? QString::fromWCharArray(s) : QString{}; }

namespace
{
class ListWidget;

// Edits labels and asks the program for the font of each cell
class ListDelegate : public QStyledItemDelegate
{
public:
	explicit ListDelegate(ListWidget *list);
	QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
	void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override;
	void destroyEditor(QWidget *editor, const QModelIndex &index) const override;

protected:
	void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override;

private:
	void Finish(const QModelIndex &index, const std::wstring *text) const;
	ListWidget *const m_list;
	mutable bool m_finished = true;
};

class ListWidget : public QTreeWidget
{
public:
	explicit ListWidget(QWidget *parent)
		: QTreeWidget{parent}
	{
		setRootIsDecorated(false);
		setUniformRowHeights(true);
		setColumnCount(0);
		setItemDelegate(new ListDelegate{this});
		header()->setSectionsMovable(false);
		connect(this, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int column) { Notify(NM_DBLCLK, indexOfTopLevelItem(item), column); });
		connect(this, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *current, QTreeWidgetItem *previous) {
			if(previous)
				Notify(LVN_ITEMCHANGED, indexOfTopLevelItem(previous), 0, 0, LVIS_SELECTED | LVIS_FOCUSED);
			if(current)
				Notify(LVN_ITEMCHANGED, indexOfTopLevelItem(current), 0, LVIS_SELECTED | LVIS_FOCUSED, 0);
		});
		connect(this, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
			if(!column && (extendedStyle & LVS_EX_CHECKBOXES))
				Notify(LVN_ITEMCHANGED, indexOfTopLevelItem(item), 0, item->checkState(0) == Qt::Checked ? 0x2000 : 0x1000, item->checkState(0) == Qt::Checked ? 0x1000 : 0x2000);
		});
	}
	void ApplyStyle(DWORD style)
	{
		setSelectionMode((style & LVS_SINGLESEL) ? SingleSelection : ExtendedSelection);
		setEditTriggers((style & LVS_EDITLABELS) ? SelectedClicked | EditKeyPressed : NoEditTriggers);
		setHeaderHidden(style & LVS_NOCOLUMNHEADER);
		header()->setSectionsClickable(!(style & LVS_NOSORTHEADER));
	}
	LRESULT Notify(int code, int item, int column, UINT newState = 0, UINT oldState = 0)
	{
		ControlHost *host = ControlHost::Of(this);
		if(!host)
			return 0;
		NMITEMACTIVATE info{};
		info.iItem = item;
		info.iSubItem = column;
		info.uNewState = newState;
		info.uOldState = oldState;
		info.uChanged = (newState | oldState) ? LVIF_STATE : 0;
		return NotifyControl(host, info.hdr, code);
	}
	// Only the first column can be edited
	bool edit(const QModelIndex &index, EditTrigger trigger, QEvent *event) override
	{
		if(index.column() > 0)
			return false;
		return QTreeWidget::edit(index, trigger, event);
	}
	QTreeWidgetItem *NewItem(const QString &text)
	{
		auto item = new QTreeWidgetItem{{text}};
		item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsEditable | Qt::ItemNeverHasChildren);
		if(extendedStyle & LVS_EX_CHECKBOXES)
		{
			item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
			item->setCheckState(0, Qt::Unchecked);
		}
		return item;
	}

	CEdit edit_;
	DWORD extendedStyle = 0;
	int mark = -1;
	bool drawing = false;

protected:
	void mousePressEvent(QMouseEvent *event) override
	{
		QTreeWidget::mousePressEvent(event);
		QTreeWidgetItem *item = itemAt(event->position().toPoint());
		if(event->button() == Qt::RightButton)
			Notify(NM_RCLICK, item ? indexOfTopLevelItem(item) : -1, columnAt(static_cast<int>(event->position().x())));
	}
	void mouseReleaseEvent(QMouseEvent *event) override
	{
		QTreeWidget::mouseReleaseEvent(event);
		QTreeWidgetItem *item = itemAt(event->position().toPoint());
		if(event->button() == Qt::LeftButton)
			Notify(NM_CLICK, item ? indexOfTopLevelItem(item) : -1, columnAt(static_cast<int>(event->position().x())));
	}
};

ListDelegate::ListDelegate(ListWidget *list)
	: QStyledItemDelegate{list}
	, m_list{list}
{
}

QWidget *ListDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &index) const
{
	auto editor = new QLineEdit{parent};
	auto host = new ControlHost{editor, 0, WS_CHILD | WS_VISIBLE, L"Edit"};
	m_list->edit_.SubclassWindow(host->Handle());
	m_finished = false;
	NMLVDISPINFO info{};
	info.item.iItem = index.row();
	info.item.lParam = static_cast<LPARAM>(index.data(Qt::UserRole).toLongLong());
	if(NotifyControl(ControlHost::Of(m_list), info.hdr, LVN_BEGINLABELEDIT))
	{
		m_finished = true;
		delete editor;
		return nullptr;
	}
	return editor;
}

void ListDelegate::Finish(const QModelIndex &index, const std::wstring *text) const
{
	if(m_finished)
		return;
	m_finished = true;
	const QPersistentModelIndex position{index};
	std::wstring buffer = text ? *text : std::wstring{};
	NMLVDISPINFO info{};
	info.item.mask = LVIF_TEXT;
	info.item.iItem = index.row();
	info.item.pszText = text ? buffer.data() : nullptr;
	info.item.cchTextMax = static_cast<int>(buffer.size() + 1);
	if(ControlHost *host = ControlHost::Of(m_list); host && NotifyControl(host, info.hdr, LVN_ENDLABELEDIT) && text && position.isValid())
		m_list->model()->setData(position, QString::fromStdWString(buffer));
}

void ListDelegate::setModelData(QWidget *editor, QAbstractItemModel *, const QModelIndex &index) const
{
	const std::wstring text = static_cast<QLineEdit *>(editor)->text().toStdWString();
	Finish(index, &text);
}

void ListDelegate::destroyEditor(QWidget *editor, const QModelIndex &index) const
{
	Finish(index, nullptr);
	QStyledItemDelegate::destroyEditor(editor, index);
}

void ListDelegate::initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const
{
	QStyledItemDelegate::initStyleOption(option, index);
	ControlHost *host = ControlHost::Of(m_list);
	if(!host || m_list->drawing)
		return;
	m_list->drawing = true;
	QImage nothing{1, 1, QImage::Format_ARGB32};
	DeviceContext dc;
	dc.target = &nothing;
	const HFONT standard = dc.s.font;
	NMLVCUSTOMDRAW info{};
	info.nmcd.hdc = &dc;
	info.nmcd.dwItemSpec = static_cast<DWORD_PTR>(index.row());
	info.nmcd.lItemlParam = static_cast<LPARAM>(index.data(Qt::UserRole).toLongLong());
	info.iSubItem = index.column();
	info.clrText = info.clrTextBk = CLR_DEFAULT;
	const auto send = [&](DWORD stage) {
		info.nmcd.dwDrawStage = stage;
		return NotifyControl(host, info.nmcd.hdr, NM_CUSTOMDRAW);
	};
	if((send(CDDS_PREPAINT) & CDRF_NOTIFYITEMDRAW) && (send(CDDS_ITEMPREPAINT) & CDRF_NOTIFYSUBITEMDRAW))
	{
		const LRESULT result = send(CDDS_ITEMPREPAINT | CDDS_SUBITEM);
		if(dc.s.font != standard)
			option->font = ToQFont(dc.s.font);
		if(info.clrText != CLR_DEFAULT)
			option->palette.setColor(QPalette::Text, QColor{GetRValue(info.clrText), GetGValue(info.clrText), GetBValue(info.clrText)});
		if(info.clrTextBk != CLR_DEFAULT)
			option->backgroundBrush = QColor{GetRValue(info.clrTextBk), GetGValue(info.clrTextBk), GetBValue(info.clrTextBk)};
		if(result & CDRF_NOTIFYPOSTPAINT)
			send(CDDS_ITEMPOSTPAINT | CDDS_SUBITEM);
	}
	m_list->drawing = false;
}

ListWidget *List(const CWnd *wnd) { return IsWindow(wnd->GetSafeHwnd()) ? dynamic_cast<ListWidget *>(ToWidget(wnd->m_hWnd)) : nullptr; }
QTreeWidgetItem *Item(const CWnd *wnd, int index) { auto list = List(wnd); return list ? list->topLevelItem(index) : nullptr; }
}  // namespace

QWidget *CreateList(QWidget *parent, DWORD style)
{
	auto list = new ListWidget{parent};
	list->ApplyStyle(style);
	return list;
}

BOOL CListCtrl::Create(DWORD style, const RECT &rect, CWnd *parent, UINT id) { return CWnd::Create(L"SysListView32", nullptr, style, rect, parent, id); }

int CListCtrl::InsertColumn(int index, LPCTSTR text, int format, int width, int)
{
	auto list = List(this);
	if(!list)
		return -1;
	// Items keep their texts, because OpenMPT only adds columns at the end
	index = std::clamp(index, 0, list->columnCount());
	if(index != list->columnCount())
		AfxNotImplemented("CListCtrl::InsertColumn");
	const QSignalBlocker blocker{list};
	list->setColumnCount(index + 1);
	list->header()->setStretchLastSection(false);
	QTreeWidgetItem *header = list->headerItem();
	header->setText(index, FromWide(text));
	const auto align = (format & LVCFMT_JUSTIFYMASK) == LVCFMT_RIGHT ? Qt::AlignRight : (format & LVCFMT_JUSTIFYMASK) == LVCFMT_CENTER ? Qt::AlignHCenter : Qt::AlignLeft;
	header->setTextAlignment(index, align | Qt::AlignVCenter);
	if(width >= 0)
		list->setColumnWidth(index, width);
	return index;
}
BOOL CListCtrl::DeleteColumn(int index)
{
	auto list = List(this);
	if(!list || index < 0 || index >= list->columnCount())
		return FALSE;
	const QSignalBlocker blocker{list};
	const int last = list->columnCount() - 1;
	for(int c = index; c < last; c++)
	{
		list->headerItem()->setText(c, list->headerItem()->text(c + 1));
		list->headerItem()->setTextAlignment(c, static_cast<Qt::Alignment>(list->headerItem()->textAlignment(c + 1)));
		list->setColumnWidth(c, list->columnWidth(c + 1));
		for(int row = 0; row < list->topLevelItemCount(); row++)
			list->topLevelItem(row)->setText(c, list->topLevelItem(row)->text(c + 1));
	}
	list->setColumnCount(last);
	return TRUE;
}
int CListCtrl::GetColumnCount() const { auto list = List(this); return list ? list->columnCount() : 0; }
BOOL CListCtrl::SetColumnWidth(int index, int width)
{
	auto list = List(this);
	if(!list)
		return FALSE;
	if(width == LVSCW_AUTOSIZE_USEHEADER && index == list->columnCount() - 1)
		list->header()->setStretchLastSection(true);
	else if(width < 0)
		list->resizeColumnToContents(index);
	else
		list->setColumnWidth(index, width);
	return TRUE;
}
int CListCtrl::GetColumnWidth(int index) const { auto list = List(this); return list ? list->columnWidth(index) : 0; }
DWORD CListCtrl::GetExtendedStyle() const { auto list = List(this); return list ? list->extendedStyle : 0; }
DWORD CListCtrl::SetExtendedStyle(DWORD style)
{
	auto list = List(this);
	if(!list)
		return 0;
	list->setAllColumnsShowFocus(style & LVS_EX_FULLROWSELECT);
	return std::exchange(list->extendedStyle, style);
}
int CListCtrl::GetItemCount() const { auto list = List(this); return list ? list->topLevelItemCount() : 0; }
DWORD_PTR CListCtrl::GetItemData(int index) const { auto item = Item(this, index); return item ? static_cast<DWORD_PTR>(item->data(0, Qt::UserRole).toLongLong()) : 0; }
BOOL CListCtrl::SetItemData(int index, DWORD_PTR data)
{
	auto item = Item(this, index);
	if(!item)
		return FALSE;
	const QSignalBlocker blocker{List(this)};
	item->setData(0, Qt::UserRole, static_cast<qlonglong>(data));
	return TRUE;
}
int CListCtrl::InsertItem(int index, LPCTSTR text, int)
{
	auto list = List(this);
	if(!list)
		return -1;
	const QSignalBlocker blocker{list};
	index = std::clamp(index, 0, list->topLevelItemCount());
	list->insertTopLevelItem(index, list->NewItem(FromWide(text)));
	return index;
}
int CListCtrl::InsertItem(const LVITEM *item)
{
	const int index = InsertItem(item->iItem, (item->mask & LVIF_TEXT) ? item->pszText : L"");
	if(index >= 0 && (item->mask & LVIF_PARAM))
		SetItemData(index, static_cast<DWORD_PTR>(item->lParam));
	return index;
}
int CListCtrl::InsertItem(int index, const char *nativePath) { return InsertItem(index, QString::fromLocal8Bit(nativePath).toStdWString().c_str()); }
BOOL CListCtrl::SetItemText(int index, int subItem, const char *nativePath) { return SetItemText(index, subItem, QString::fromLocal8Bit(nativePath).toStdWString().c_str()); }
BOOL CListCtrl::SetItemText(int index, int subItem, LPCTSTR text)
{
	auto item = Item(this, index);
	if(!item)
		return FALSE;
	const QSignalBlocker blocker{List(this)};
	item->setText(subItem, FromWide(text));
	item->setTextAlignment(subItem, static_cast<Qt::Alignment>(List(this)->headerItem()->textAlignment(subItem)));
	List(this)->viewport()->update();
	return TRUE;
}
CString CListCtrl::GetItemText(int index, int subItem) const { auto item = Item(this, index); return item ? CString{item->text(subItem).toStdWString().c_str()} : CString{}; }
BOOL CListCtrl::DeleteItem(int index)
{
	auto list = List(this);
	if(!list)
		return FALSE;
	const QSignalBlocker blocker{list};
	QTreeWidgetItem *item = list->takeTopLevelItem(index);
	delete item;
	return item != nullptr;
}
BOOL CListCtrl::DeleteAllItems()
{
	if(auto list = List(this))
	{
		const QSignalBlocker blocker{list};
		list->clear();
		list->mark = -1;
	}
	return TRUE;
}
POSITION CListCtrl::GetFirstSelectedItemPosition() const
{
	const int first = GetNextItem(-1, LVNI_SELECTED);
	return reinterpret_cast<POSITION>(static_cast<INT_PTR>(first + 1));
}
int CListCtrl::GetNextSelectedItem(POSITION &pos) const
{
	const int current = static_cast<int>(reinterpret_cast<INT_PTR>(pos)) - 1;
	pos = reinterpret_cast<POSITION>(static_cast<INT_PTR>(GetNextItem(current, LVNI_SELECTED) + 1));
	return current;
}
int CListCtrl::GetNextItem(int index, int flags) const
{
	auto list = List(this);
	for(int i = index + 1; list && i < list->topLevelItemCount(); i++)
	{
		QTreeWidgetItem *item = list->topLevelItem(i);
		if((!(flags & LVNI_SELECTED) || item->isSelected()) && (!(flags & LVNI_FOCUSED) || item == list->currentItem()))
			return i;
	}
	return -1;
}
int CListCtrl::GetSelectionMark() const
{
	auto list = List(this);
	if(!list)
		return -1;
	return list->currentItem() ? list->indexOfTopLevelItem(list->currentItem()) : list->mark;
}
int CListCtrl::SetSelectionMark(int index)
{
	const int old = GetSelectionMark();
	if(auto list = List(this))
		list->mark = index;
	return old;
}
BOOL CListCtrl::SetItemState(int index, UINT state, UINT mask)
{
	auto list = List(this);
	auto item = Item(this, index);
	if(!item)
		return FALSE;
	if(mask & state & LVIS_FOCUSED)
		list->setCurrentItem(item, 0, QItemSelectionModel::NoUpdate);
	if(mask & LVIS_SELECTED)
	{
		if((state & LVIS_SELECTED) && list->selectionMode() == QAbstractItemView::SingleSelection)
			list->clearSelection();
		item->setSelected(state & LVIS_SELECTED);
	}
	return TRUE;
}
UINT CListCtrl::GetItemState(int index, UINT mask) const
{
	auto item = Item(this, index);
	return !item ? 0 : ((item->isSelected() ? LVIS_SELECTED : 0u) | (item == List(this)->currentItem() ? LVIS_FOCUSED : 0u)) & mask;
}
BOOL CListCtrl::EnsureVisible(int index, BOOL)
{
	auto item = Item(this, index);
	if(item)
		List(this)->scrollToItem(item);
	return item != nullptr;
}
CEdit *CListCtrl::EditLabel(int index)
{
	auto item = Item(this, index);
	if(!item)
		return nullptr;
	List(this)->setFocus();
	List(this)->editItem(item, 0);
	return GetEditControl();
}
CEdit *CListCtrl::GetEditControl() const { auto list = List(this); return list && list->edit_.m_hWnd ? &list->edit_ : nullptr; }
BOOL CListCtrl::SetCheck(int index, BOOL check)
{
	auto item = Item(this, index);
	if(item)
		item->setCheckState(0, check ? Qt::Checked : Qt::Unchecked);
	return item != nullptr;
}
BOOL CListCtrl::GetCheck(int index) const { auto item = Item(this, index); return item && item->checkState(0) == Qt::Checked; }
