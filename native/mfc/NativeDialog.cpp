// Creates native Qt windows from the original OpenMPT dialog templates.

#include "mfcqt.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QGroupBox>
#include <QHeaderView>
#include <QPainter>
#include <QProxyStyle>
#include <QStyleOption>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QSlider>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <cstring>

const DialogTemplate *FindDialogTemplate(int id)
{
	for(int i = 0; i < g_numDialogTemplates; i++)
	{
		if(g_dialogTemplates[i].id == id)
			return &g_dialogTemplates[i];
	}
	return nullptr;
}

const DialogTemplate *FindDialogTemplate(const char *name)
{
	for(int i = 0; i < g_numDialogTemplates; i++)
	{
		if(!std::strcmp(g_dialogTemplates[i].name, name))
			return &g_dialogTemplates[i];
	}
	return nullptr;
}

// Windows measures dialogs in units of the dialog font: 1/4 of the average character width and 1/8 of the height.
// All OpenMPT dialogs use "MS Shell Dlg" 8pt, for which these are 6 x 13 pixels at 100% scaling.
// Qt applies the display scaling factor on top.
static int UnitsX(int x) { return qRound(x * 6 / 4.0); }
static int UnitsY(int y) { return qRound(y * 13 / 8.0); }
QSize DialogSize(const DialogTemplate &tmpl) { return {UnitsX(tmpl.w), UnitsY(tmpl.h)}; }

QFont DialogFont()
{
	// MS Shell Dlg cannot be shipped, so use what comes closest to its metrics.
	QFont font;
	for(const char *family : {"Tahoma", "Microsoft Sans Serif", "Liberation Sans", "Noto Sans"})
	{
		if(QFontDatabase::hasFamily(family))
		{
			font.setFamily(family);
			break;
		}
	}
	font.setPixelSize(11);
	font.setHintingPreference(QFont::PreferFullHinting);
	return font;
}

static bool Is(const DialogControl &c, const char *windowClass) { return !std::strcmp(c.windowClass, windowClass); }

static QWidget *CreateButton(const DialogControl &c, const QString &text, QWidget *parent)
{
	switch(c.style & 0x0F)
	{
	case 7:
		return new QGroupBox{text, parent};
	case BS_OWNERDRAW:
		return CreateOwnerDrawButton(parent);
	case 2: case 3: case 5: case 6:
	case 4: case 9:
	{
		const bool radio = (c.style & 0x0F) == 4 || (c.style & 0x0F) == 9;
		if(c.style & 0x1000)  // BS_PUSHLIKE
		{
			auto button = new QPushButton{text, parent};
			button->setCheckable(true);
			return button;
		}
		if(radio)
			return new QRadioButton{text, parent};
		return new QCheckBox{text, parent};
	}
	default:
	{
		auto button = new QPushButton{text, parent};
		button->setAutoDefault(false);
		button->setDefault((c.style & 0x0F) == 1);
		return button;
	}
	}
}

static QWidget *CreateStatic(const DialogControl &c, const QString &text, QWidget *parent)
{
	const int type = c.style & 0x1F;
	if(type >= SS_BLACKRECT && type <= SS_WHITEFRAME)
	{
		// Rectangles are place holders that are drawn by the application
		auto area = new MfcWidget{parent};
		if(type > SS_WHITERECT)
			area->setFrameStyle(QFrame::Box | QFrame::Plain);
		else if(type == SS_GRAYRECT || (c.style & SS_SUNKEN))
			area->setFrameStyle(QFrame::Panel | QFrame::Sunken);
		return area;
	}
	auto label = new QLabel{parent};
	if(type >= 0x10 && type <= 0x12)
	{
		label->setFrameStyle((type == 0x10 ? QFrame::HLine : type == 0x11 ? QFrame::VLine : QFrame::Box) | QFrame::Sunken);
		return label;
	}
	if(type == 3)
	{
		// Icons are drawn by the application
		label->setFrameStyle(QFrame::Box | QFrame::Plain);
		return label;
	}
	label->setText(text);
	label->setTextFormat(Qt::PlainText);
	label->setWordWrap(type != 0x0C && c.h > 12);
	const auto horizontal = (type == 1) ? Qt::AlignHCenter : (type == 2) ? Qt::AlignRight : Qt::AlignLeft;
	label->setAlignment(horizontal | ((c.style & 0x200) ? Qt::AlignVCenter : Qt::AlignTop));
	if(c.style & 0x1000)
		label->setFrameStyle(QFrame::Panel | QFrame::Sunken);
	return label;
}

static QWidget *CreateWidget(const DialogControl &c, QWidget *parent)
{
	const QString text = QString::fromUtf8(c.text);
	if(Is(c, "Button"))
		return CreateButton(c, text, parent);
	if(Is(c, "Static"))
		return CreateStatic(c, text, parent);
	if(Is(c, "Edit"))
	{
		if(c.style & 4)  // ES_MULTILINE
		{
			auto edit = new QPlainTextEdit{parent};
			edit->setReadOnly(c.style & 0x800);
			return edit;
		}
		auto edit = new QLineEdit{parent};
		edit->setReadOnly(c.style & 0x800);
		if((c.style & 0x800) && !(c.style & WS_BORDER))
			edit->setStyleSheet("border: none; background: transparent;");
		edit->setAlignment((c.style & 3) == 2 ? Qt::AlignRight : (c.style & 3) == 1 ? Qt::AlignHCenter : Qt::AlignLeft);
		edit->setMaxLength(30000);  // Windows default
		return edit;
	}
	if(Is(c, "ComboBox") || Is(c, "ComboBoxEx32"))
	{
		auto combo = new QComboBox{parent};
		combo->setEditable((c.style & 3) == 2);
		return combo;
	}
	if(Is(c, "ListBox"))
	{
		auto list = new QListWidget{parent};
		if(c.style & 0x808)  // LBS_MULTIPLESEL, LBS_EXTENDEDSEL
			list->setSelectionMode(c.style & 8 ? QAbstractItemView::MultiSelection : QAbstractItemView::ExtendedSelection);
		return list;
	}
	if(Is(c, "ScrollBar"))
		return new QScrollBar{(c.style & 1) ? Qt::Vertical : Qt::Horizontal, parent};
	if(Is(c, "msctls_trackbar32"))
	{
		auto slider = new QSlider{(c.style & 2) ? Qt::Vertical : Qt::Horizontal, parent};
		if(c.style & 2)
		{
			// The lowest value is at the top on Windows
			slider->setInvertedAppearance(true);
			slider->setInvertedControls(true);
		}
		slider->setTickPosition((c.style & 0x10) ? QSlider::NoTicks : (c.style & 8) ? QSlider::TicksBothSides : QSlider::TicksBelow);
		return slider;
	}
	if(Is(c, "msctls_progress32"))
	{
		auto bar = new QProgressBar{parent};
		bar->setTextVisible(false);
		return bar;
	}
	if(Is(c, "msctls_updown32"))
	{
		return new SpinWidget{parent};
	}
	if(Is(c, "SysListView32"))
		return CreateList(parent, c.style);
	if(Is(c, "SysTreeView32"))
		return CreateTree(parent, c.style);
	if(Is(c, "SysTabControl32"))
	{
		return CreateTabs(parent);
	}
	if(Is(c, "SysLink"))
	{
		auto label = new QLabel{text, parent};
		label->setTextFormat(Qt::RichText);
		return label;
	}
	if(Is(c, "ToolbarWindow32"))
		return CreateToolBar(parent);  // Filled with buttons by the application
	qFatal("Unsupported control class %s", c.windowClass);
}

SpinWidget::SpinWidget(QWidget *parent)
	: QWidget{parent}
{
	auto layout = new QVBoxLayout{this};
	layout->setContentsMargins({});
	layout->setSpacing(0);
	for(const auto arrow : {Qt::UpArrow, Qt::DownArrow})
	{
		auto button = new QToolButton{this};
		button->setArrowType(arrow);
		button->setAutoRepeat(true);
		button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		button->setFocusPolicy(Qt::NoFocus);
		layout->addWidget(button);
		connect(button, &QToolButton::pressed, this, [this] {
			// Also sent before every repetition
			if(!m_held.isValid())
				m_held.start();
		});
		connect(button, &QToolButton::released, this, [this, button] {
			if(!button->isDown())
				m_held.invalidate();
		});
		connect(button, &QToolButton::clicked, this, [this, arrow] {
			ControlHost *host = ControlHost::Of(this), *dialog = host ? ControlHost::Of(GetParent(host->Handle())) : nullptr;
			if(!dialog)
				return;
			if(ControlHost *buddy = ControlHost::Of(m_buddy))
				m_pos = buddy->Text().toInt();
			int increment = 1;
			for(const UDACCEL &accel : m_accel)
			{
				if(!accel.nSec || (m_held.isValid() && m_held.elapsed() >= accel.nSec * 1000))
					increment = static_cast<int>(accel.nInc);
			}
			const int step = ((arrow == Qt::UpArrow) == (m_min <= m_max)) ? increment : -increment;
			SetPos(m_pos + step);
			dialog->DispatchEvent(WM_VSCROLL, static_cast<WPARAM>(MAKELONG(SB_THUMBPOSITION, m_pos)), reinterpret_cast<LPARAM>(host->Handle()));
		});
	}
}

void SpinWidget::SetPos(int pos)
{
	m_pos = std::clamp(pos, std::min(m_min, m_max), std::max(m_min, m_max));
	ControlHost *host = ControlHost::Of(this);
	if(ControlHost *buddy = ControlHost::Of(m_buddy); buddy && host && (host->m_style & UDS_SETBUDDYINT))
		buddy->SetText(QString::number(m_pos));
}

ControlHost *CreateNativeControl(const DialogControl &c, QWidget *parent)
{
	QWidget *widget = CreateWidget(c, parent);
	QFont font = parent->font();
	if(!dynamic_cast<NativeDialog *>(parent) && !dynamic_cast<NativeDialog *>(parent->parentWidget()))
		font.setPixelSize(12);  // Controls outside of dialogs
	widget->setFont(font);
	if(auto combo = qobject_cast<QComboBox *>(widget); combo && combo->isEditable())
		combo->lineEdit()->setFont(font);
	widget->setVisible(c.style & 0x10000000);
	widget->setEnabled(!(c.style & 0x08000000));
	auto host = new ControlHost{widget, c.id, c.style, QString::fromLatin1(c.windowClass).toStdWString()};
	if(auto button = qobject_cast<QAbstractButton *>(widget))
		QObject::connect(button, &QAbstractButton::clicked, host, [host] { host->NotifyParent(BN_CLICKED); });
	if(auto combo = qobject_cast<QComboBox *>(widget))
	{
		QObject::connect(combo, &QComboBox::activated, host, [host] { host->NotifyParent(CBN_SELENDOK); host->NotifyParent(CBN_SELCHANGE); });
		QObject::connect(combo, &QComboBox::editTextChanged, host, [host] { host->NotifyParent(CBN_EDITCHANGE); });
	}
	if(auto list = qobject_cast<QListWidget *>(widget))
	{
		QObject::connect(list, &QListWidget::itemSelectionChanged, host, [host] { host->NotifyParent(LBN_SELCHANGE); });
		QObject::connect(list, &QListWidget::itemChanged, host, [host] { host->NotifyParent(CLBN_CHKCHANGE); });
		QObject::connect(list, &QListWidget::itemDoubleClicked, host, [host] { host->NotifyParent(LBN_DBLCLK); });
	}
	if(auto slider = qobject_cast<QSlider *>(widget))
	{
		QObject::connect(slider, &QSlider::valueChanged, host, [host, slider](int value) {
			if(ControlHost *dialog = ControlHost::Of(GetParent(host->Handle())))
				dialog->DispatchEvent(slider->orientation() == Qt::Vertical ? WM_VSCROLL : WM_HSCROLL, static_cast<WPARAM>(MAKELONG(SB_THUMBTRACK, value)), reinterpret_cast<LPARAM>(host->Handle()));
		});
	}
	if(auto bar = qobject_cast<QScrollBar *>(widget))
	{
		ConnectScrollBar(bar, host, [host, bar](UINT code, int pos) {
			if(ControlHost *dialog = ControlHost::Of(GetParent(host->Handle())))
				dialog->DispatchEvent(bar->orientation() == Qt::Vertical ? WM_VSCROLL : WM_HSCROLL, static_cast<WPARAM>(MAKELONG(code, pos)), reinterpret_cast<LPARAM>(host->Handle()));
		});
	}
	return host;
}

// Qt does not wrap the text of buttons
static QString WrapText(const QString &text, const QFontMetrics &metrics, int width)
{
	QString result, line;
	for(const QString &word : text.split(' '))
	{
		const QString longer = line.isEmpty() ? word : line + ' ' + word;
		if(!line.isEmpty() && metrics.size(Qt::TextShowMnemonic, longer).width() > width)
		{
			result += line + '\n';
			line = word;
		} else
			line = longer;
	}
	return result + line;
}

NativeDialog::NativeDialog(const DialogTemplate &tmpl, QWidget *parent)
	: QDialog{parent}
{
	setObjectName(tmpl.name);
	setWindowTitle(QString::fromUtf8(tmpl.caption));
	setFont(DialogFont());
	const bool embedded = (tmpl.style & WS_CHILD) && parent;
	if(embedded)
	{
		setWindowFlags(Qt::Widget);
		setBackgroundRole(QPalette::Window);  // Views have the colour of text fields
		setAutoFillBackground(true);
	}
	if(embedded || (tmpl.style & WS_THICKFRAME))
		resize(UnitsX(tmpl.w), UnitsY(tmpl.h));
	else
		setFixedSize(UnitsX(tmpl.w), UnitsY(tmpl.h));

	QWidget *previous = nullptr, *previousTabStop = nullptr;
	QList<QLabel *> mnemonicLabels;  // Labels whose shortcut belongs to the next control
	for(int i = 0; i < tmpl.numControls; i++)
	{
		const DialogControl &c = tmpl.controls[i];
		ControlHost *host = CreateNativeControl(c, this);
		QWidget *widget = host->m_widget;
		QRect rect{UnitsX(c.x), UnitsY(c.y), UnitsX(c.w), UnitsY(c.h)};
		if(Is(c, "ComboBox") || Is(c, "ComboBoxEx32"))
			rect.setHeight(21);  // The template contains the height of the opened list
		if(auto spin = dynamic_cast<SpinWidget *>(widget); spin && (c.style & UDS_AUTOBUDDY))
			spin->m_buddy = previous;
		if(Is(c, "msctls_updown32") && (c.style & 0x14) == 0x14 && previous)
		{
			// UDS_AUTOBUDDY | UDS_ALIGNRIGHT: Sits inside the right edge of the preceding control
			QRect buddyRect = previous->geometry();
			rect = QRect{buddyRect.right() - 16, buddyRect.top(), 17, buddyRect.height()};
			buddyRect.setRight(rect.left());
			previous->setGeometry(buddyRect);
		}
		widget->setGeometry(rect);
		if(auto button = qobject_cast<QAbstractButton *>(widget); button && (c.style & BS_MULTILINE))
			button->setText(WrapText(button->text(), button->fontMetrics(), rect.width() - ((c.style & 0xF) > BS_DEFPUSHBUTTON ? 20 : 8)));
		if(qobject_cast<QGroupBox *>(widget))
		{
			widget->setAttribute(Qt::WA_TransparentForMouseEvents);
			widget->setFocusPolicy(Qt::NoFocus);
			widget->lower();
		}
		if(auto label = qobject_cast<QLabel *>(widget); label && !(c.style & 0x80) && label->text().contains('&'))
			mnemonicLabels.push_back(label);
		if(c.style & 0x00010000)
		{
			// Qt only resolves mnemonics for labels that have a buddy
			for(QLabel *label : mnemonicLabels)
				label->setBuddy(widget);
			mnemonicLabels.clear();
			if(previousTabStop)
				setTabOrder(previousTabStop, widget);
			else if(!embedded)
				widget->setFocus();
			previousTabStop = widget;
		} else
			widget->setFocusPolicy(Qt::NoFocus);
		previous = widget;
	}
	for(QLabel *label : mnemonicLabels)
		label->setText(label->text().remove('&'));
}

QMenuBar *NativeDialog::MenuBar(bool create)
{
	if(m_menuBar || !create)
		return m_menuBar;
	const QObjectList controls = children();
	m_client = new QWidget{this};
	for(QObject *control : controls)
	{
		if(auto widget = qobject_cast<QWidget *>(control); widget && !widget->isWindow())
		{
			const bool hidden = widget->isHidden();
			widget->setParent(m_client);
			widget->setVisible(!hidden);
		}
	}
	m_menuBar = new QMenuBar{this};
	m_menuBar->setNativeMenuBar(false);
	m_client->show();
	m_menuBar->show();
	return m_menuBar;
}
void NativeDialog::Arrange()
{
	if(!m_menuBar)
		return;
	const int height = m_menuBar->sizeHint().height();
	m_menuBar->setGeometry(0, 0, width(), height);
	m_client->setGeometry(0, height, width(), std::max(0, this->height() - height));
}

void NativeDialog::reject()
{
	// Escape and the close button send IDCANCEL on Windows
	if(ControlHost *host = ControlHost::Of(this); host && host->m_wnd)
		host->DispatchEvent(WM_COMMAND, IDCANCEL);
	else
		QDialog::reject();
}

////////////////////////////////////////////////////////////////////////////////

namespace
{
// Boxes and circles as Windows draws them. The ones of Fusion can hardly be seen on a dark window.
class WindowsLook : public QProxyStyle
{
public:
	WindowsLook()
		: QProxyStyle{"Fusion"}
	{
	}
	void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
	{
		const bool circle = element == PE_IndicatorRadioButton;
		if(!circle && element != PE_IndicatorCheckBox && element != PE_IndicatorItemViewItemCheck)
			return QProxyStyle::drawPrimitive(element, option, painter, widget);

		const QPalette &palette = option->palette;
		const bool dark = palette.color(QPalette::Window).lightness() < 128, enabled = option->state & State_Enabled;
		const QColor ink = !enabled ? palette.color(QPalette::Disabled, QPalette::Text) : dark ? QColor{0xF0, 0xF0, 0xF0} : QColor{0x33, 0x33, 0x33};
		const QColor edge = (option->state & State_MouseOver) && enabled ? QColor{0x00, 0x78, 0xD7} : dark && enabled ? QColor{0xA0, 0xA0, 0xA0} : ink;
		const qreal size = std::min({option->rect.width(), option->rect.height(), 13}) - 1;
		QRectF rect{0, 0, size, size};
		rect.moveCenter(QRectF{option->rect}.center());
		rect.moveTopLeft({std::floor(rect.x()) + 0.5, std::floor(rect.y()) + 0.5});
		painter->save();
		painter->setRenderHint(QPainter::Antialiasing, circle);
		painter->setPen(edge);
		painter->setBrush((option->state & State_Sunken) ? palette.color(QPalette::Window) : palette.color(QPalette::Active, QPalette::Base));
		if(circle)
		{
			painter->drawEllipse(rect);
			if(option->state & State_On)
			{
				painter->setPen(Qt::NoPen);
				painter->setBrush(ink);
				painter->drawEllipse(rect.center(), 3.0, 3.0);
			}
		} else
		{
			painter->drawRect(rect);
			painter->setRenderHint(QPainter::Antialiasing);
			if(option->state & State_On)
			{
				painter->setPen(QPen{ink, 1.6});
				painter->setBrush(Qt::NoBrush);
				const QPointF tick[] = {rect.topLeft() + QPointF{2.5, 6}, rect.topLeft() + QPointF{5, 8.5}, rect.topLeft() + QPointF{9.8, 3.3}};
				painter->drawPolyline(tick, 3);
			} else if(option->state & State_NoChange)
			{
				painter->fillRect(rect.adjusted(3, 3, -3, -3), ink);
			}
		}
		painter->restore();
	}
	int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
	{
		switch(metric)
		{
		case PM_IndicatorWidth: case PM_IndicatorHeight: case PM_ExclusiveIndicatorWidth: case PM_ExclusiveIndicatorHeight: return 13;
		default: return QProxyStyle::pixelMetric(metric, option, widget);
		}
	}
};
}  // namespace

void ApplyWindowsLook(bool dark)
{
	struct Colors { const char *window, *text, *field, *disabled, *frame, *group, *button, *buttonFrame, *hover; };
	static constexpr Colors light{"#f0f0f0", "#000000", "#ffffff", "#6d6d6d", "#7a7a7a", "#dcdcdc", "#e1e1e1", "#adadad", "#e5f1fb"};
	static constexpr Colors night{"#202020", "#f0f0f0", "#2b2b2b", "#8a8a8a", "#6a6a6a", "#454545", "#333333", "#5a5a5a", "#3c4a57"};
	const Colors &c = dark ? night : light;

	QApplication::setStyle(new WindowsLook);
	QPalette p;
	p.setColor(QPalette::Window, QColor{c.window});
	p.setColor(QPalette::WindowText, QColor{c.text});
	p.setColor(QPalette::Base, QColor{c.field});
	p.setColor(QPalette::Text, QColor{c.text});
	p.setColor(QPalette::Button, QColor{c.button});
	p.setColor(QPalette::ButtonText, QColor{c.text});
	p.setColor(QPalette::Highlight, QColor{"#0078d7"});
	p.setColor(QPalette::HighlightedText, Qt::white);
	for(const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
		p.setColor(QPalette::Disabled, role, QColor{c.disabled});
	if(dark)
		p.setColor(QPalette::Light, QColor{c.group});  // Edges of sunken frames
	QApplication::setPalette(p);

	QString css = QStringLiteral(R"(
		QLineEdit, QPlainTextEdit, QListWidget, QTreeWidget { background: @field; color: @text; border: 1px solid @frame; border-radius: 0; }
		QLineEdit { padding: 0 1px; }
		QHeaderView { font: 11px "@font"; }
		QLineEdit:focus { border-color: #0078d7; }
		QLineEdit:read-only, QLineEdit:disabled { background: @window; }
		QPushButton { background: @button; color: @text; border: 1px solid @buttonframe; border-radius: 0; padding: 0; }
		QPushButton:default, QPushButton:focus { border: 2px solid #0078d7; }
		QPushButton:hover { background: @hover; border-color: #0078d7; }
		QPushButton:disabled { color: @disabled; }
		QGroupBox { border: 1px solid @group; margin-top: 6px; }
		QGroupBox::title { subcontrol-origin: margin; left: 7px; padding: 0 2px; background: @window; }
	)");
	css.replace("@font", DialogFont().family());
	css.replace("@window", c.window).replace("@text", c.text).replace("@field", c.field).replace("@frame", c.frame);
	css.replace("@group", c.group).replace("@buttonframe", c.buttonFrame).replace("@button", c.button);
	css.replace("@hover", c.hover).replace("@disabled", c.disabled);
	qApp->setStyleSheet(css);
}
