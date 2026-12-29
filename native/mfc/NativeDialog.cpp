// Creates native Qt windows from the original OpenMPT dialog templates.

#include "mfcqt.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QSlider>
#include <QTabBar>
#include <QToolBar>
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

static QFont DialogFont()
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
	auto label = new QLabel{parent};
	const int type = c.style & 0x1F;
	if(type >= 0x10 && type <= 0x12)
	{
		label->setFrameStyle((type == 0x10 ? QFrame::HLine : type == 0x11 ? QFrame::VLine : QFrame::Box) | QFrame::Sunken);
		return label;
	}
	if(type >= 3 && type <= 9)
	{
		// Icons and filled rectangles are drawn by the application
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

static QWidget *CreateControl(const DialogControl &c, QWidget *parent)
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
		return new QListWidget{parent};
	if(Is(c, "ScrollBar"))
		return new QScrollBar{(c.style & 1) ? Qt::Vertical : Qt::Horizontal, parent};
	if(Is(c, "msctls_trackbar32"))
	{
		auto slider = new QSlider{(c.style & 2) ? Qt::Vertical : Qt::Horizontal, parent};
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
		auto updown = new QWidget{parent};
		auto layout = new QVBoxLayout{updown};
		layout->setContentsMargins({});
		layout->setSpacing(0);
		for(const auto arrow : {Qt::UpArrow, Qt::DownArrow})
		{
			auto button = new QToolButton{updown};
			button->setArrowType(arrow);
			button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
			button->setFocusPolicy(Qt::NoFocus);
			layout->addWidget(button);
		}
		return updown;
	}
	if(Is(c, "SysListView32") || Is(c, "SysTreeView32"))
	{
		auto tree = new QTreeWidget{parent};
		tree->setRootIsDecorated(Is(c, "SysTreeView32"));
		tree->setHeaderHidden(Is(c, "SysTreeView32"));
		tree->setHeaderLabels({QString{}});
		return tree;
	}
	if(Is(c, "SysTabControl32"))
	{
		auto tabs = new QTabBar{parent};
		tabs->setExpanding(false);
		return tabs;
	}
	if(Is(c, "SysLink"))
	{
		auto label = new QLabel{text, parent};
		label->setTextFormat(Qt::RichText);
		return label;
	}
	if(Is(c, "ToolbarWindow32"))
		return new QToolBar{parent};  // Filled with buttons by the application
	qFatal("Unsupported control class %s", c.windowClass);
}

NativeDialog::NativeDialog(const DialogTemplate &tmpl, QWidget *parent)
	: QDialog{parent}
{
	setObjectName(tmpl.name);
	setWindowTitle(QString::fromUtf8(tmpl.caption));
	setFont(DialogFont());
	if(tmpl.style & 0x00040000)  // WS_THICKFRAME
		resize(UnitsX(tmpl.w), UnitsY(tmpl.h));
	else
		setFixedSize(UnitsX(tmpl.w), UnitsY(tmpl.h));

	QWidget *previous = nullptr, *previousTabStop = nullptr;
	QList<QLabel *> mnemonicLabels;  // Labels whose shortcut belongs to the next control
	for(int i = 0; i < tmpl.numControls; i++)
	{
		const DialogControl &c = tmpl.controls[i];
		QWidget *widget = CreateControl(c, this);
		widget->setFont(font());
		QRect rect{UnitsX(c.x), UnitsY(c.y), UnitsX(c.w), UnitsY(c.h)};
		if(Is(c, "ComboBox") || Is(c, "ComboBoxEx32"))
			rect.setHeight(21);  // The template contains the height of the opened list
		if(Is(c, "msctls_updown32") && (c.style & 0x14) == 0x14 && previous)
		{
			// UDS_AUTOBUDDY | UDS_ALIGNRIGHT: Sits inside the right edge of the preceding control
			QRect buddyRect = previous->geometry();
			rect = QRect{buddyRect.right() - 16, buddyRect.top(), 17, buddyRect.height()};
			buddyRect.setRight(rect.left());
			previous->setGeometry(buddyRect);
		}
		widget->setGeometry(rect);
		widget->setVisible(c.style & 0x10000000);
		widget->setEnabled(!(c.style & 0x08000000));

		auto host = new ControlHost{widget, c.id, c.style};
		if(auto button = qobject_cast<QAbstractButton *>(widget))
			connect(button, &QAbstractButton::clicked, host, [host] { host->NotifyParent(BN_CLICKED); });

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
			else
				widget->setFocus();
			previousTabStop = widget;
		} else
			widget->setFocusPolicy(Qt::NoFocus);
		previous = widget;
	}
	for(QLabel *label : mnemonicLabels)
		label->setText(label->text().remove('&'));
}

void NativeDialog::reject()
{
	// Escape and the close button send IDCANCEL on Windows
	if(m_wnd)
		m_wnd->WindowProc(WM_COMMAND, IDCANCEL, 0);
	else
		QDialog::reject();
}

////////////////////////////////////////////////////////////////////////////////

void ApplyWindowsLook(bool dark)
{
	struct Colors { const char *window, *text, *field, *disabled, *frame, *group, *button, *buttonFrame, *hover; };
	static constexpr Colors light{"#f0f0f0", "#000000", "#ffffff", "#6d6d6d", "#7a7a7a", "#dcdcdc", "#e1e1e1", "#adadad", "#e5f1fb"};
	static constexpr Colors night{"#202020", "#f0f0f0", "#2b2b2b", "#8a8a8a", "#6a6a6a", "#454545", "#333333", "#5a5a5a", "#3c4a57"};
	const Colors &c = dark ? night : light;

	QApplication::setStyle("Fusion");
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
	QApplication::setPalette(p);

	QString css = QStringLiteral(R"(
		QLineEdit, QPlainTextEdit, QListWidget, QTreeWidget { background: @field; color: @text; border: 1px solid @frame; border-radius: 0; }
		QLineEdit { padding: 0 1px; }
		QLineEdit:focus { border-color: #0078d7; }
		QLineEdit:read-only, QLineEdit:disabled { background: @window; }
		QPushButton { background: @button; color: @text; border: 1px solid @buttonframe; border-radius: 0; padding: 0; }
		QPushButton:default, QPushButton:focus { border: 2px solid #0078d7; }
		QPushButton:hover { background: @hover; border-color: #0078d7; }
		QPushButton:disabled { color: @disabled; }
		QGroupBox { border: 1px solid @group; margin-top: 6px; }
		QGroupBox::title { subcontrol-origin: margin; left: 7px; padding: 0 2px; background: @window; }
	)");
	css.replace("@window", c.window).replace("@text", c.text).replace("@field", c.field).replace("@frame", c.frame);
	css.replace("@group", c.group).replace("@buttonframe", c.buttonFrame).replace("@button", c.button);
	css.replace("@hover", c.hover).replace("@disabled", c.disabled);
	qApp->setStyleSheet(css);
}
