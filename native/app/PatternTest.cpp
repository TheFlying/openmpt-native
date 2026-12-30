// Operates the pattern editor with real events and reads the result back from
// the pixels on the screen, using the letters in the original font picture.

#include "stdafx.h"

#include "mfcqt.h"

#include "Tests.h"

#include "Mainfrm.h"
#include "Moddoc.h"
#include "TrackerSettings.h"
#include "View_pat.h"

#include <QApplication>
#include <QFile>
#include <QKeyEvent>
#include <QScrollBar>
#include <QTest>

#include <cstdio>
#include <map>

#include <set>

OPENMPT_NAMESPACE_BEGIN

namespace
{

int g_failures = 0, g_checks = 0;

void Check(bool ok, const QString &what)
{
	g_checks++;
	if(!ok)
	{
		g_failures++;
		std::printf("FAIL %s\n", qPrintable(what));
	}
}

// Knows where the letters of the small font are in view_pat.bmp
class Reader
{
public:
	explicit Reader(const QString &font) : m_font{QImage{font}.convertToFormat(QImage::Format_RGB32)} {}
	bool IsValid() const { return !m_font.isNull(); }

	// Same notation as in make_song.py, without the volume column
	QString Cell(const QImage &screen, QPoint pos) const
	{
		QString cell;
		const QString note = Find(screen, {pos, QSize{10, Height}}, m_notes);
		cell += note;
		if(note != "...")
			cell += Find(screen, {pos + QPoint{10, 0}, QSize{6, Height}}, m_octaves);
		const QRect instr{pos + QPoint{16, 0}, QSize{14, Height}};
		if(Matches(screen, instr, {92 + 16, 0}))
			cell += "..";
		else
			cell += Find(screen, {pos + QPoint{16, 0}, QSize{9, Height}}, m_instrTens) + Find(screen, {pos + QPoint{25, 0}, QSize{5, Height}}, m_instrOnes);
		if(Matches(screen, {pos + QPoint{48, 0}, QSize{18, Height}}, {92 + 48, 0}))
			cell += "...";
		else
			cell += Find(screen, {pos + QPoint{48, 0}, QSize{7, Height}}, m_commands) + Find(screen, {pos + QPoint{55, 0}, QSize{6, Height}}, m_paramHi) + Find(screen, {pos + QPoint{61, 0}, QSize{5, Height}}, m_paramLo);
		return cell;
	}

private:
	static constexpr int Height = 11, Spacing = 13;

	static QByteArray Shape(const QImage &image, const QRect &rect)
	{
		std::map<QRgb, int> colors;
		for(int y = rect.top(); y <= rect.bottom(); y++)
			for(int x = rect.left(); x <= rect.right(); x++)
				colors[image.pixel(x, y)]++;
		const QRgb background = std::max_element(colors.begin(), colors.end(), [](auto &a, auto &b) { return a.second < b.second; })->first;
		QByteArray shape;
		for(int y = rect.top(); y <= rect.bottom(); y++)
			for(int x = rect.left(); x <= rect.right(); x++)
				shape += image.pixel(x, y) == background ? ' ' : '#';
		return shape;
	}
	bool Matches(const QImage &screen, const QRect &rect, QPoint glyph) const { return Shape(screen, rect) == Shape(m_font, {glyph, rect.size()}); }

	using Glyphs = std::vector<std::pair<QString, QPoint>>;
	QString Find(const QImage &screen, const QRect &rect, const Glyphs &glyphs) const
	{
		for(const auto &[text, pos] : glyphs)
		{
			if(Matches(screen, rect, pos))
				return text;
		}
		return "?";
	}
	static Glyphs Digits(int x, int count)
	{
		Glyphs glyphs;
		for(int i = 0; i < count; i++)
			glyphs.push_back({QString::number(i, 16).toUpper(), {x, 13 + i * Spacing}});
		return glyphs;
	}
	static Glyphs Notes()
	{
		Glyphs glyphs{{"...", {92, 0}}};
		const char *names[] = {"C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"};
		for(int i = 0; i < 12; i++)
			glyphs.push_back({names[i], {92, (i + 1) * Spacing}});
		return glyphs;
	}
	static Glyphs Commands()
	{
		Glyphs glyphs = Digits(108 - 1, 10);
		for(int i = 0; i < 13; i++)
			glyphs.push_back({QString{QChar('A' + i)}, {142 - 1, 26 + i * Spacing}});
		return glyphs;
	}

	QImage m_font;
	const Glyphs m_notes = Notes(), m_octaves = Digits(108, 10), m_instrTens = Digits(108 - 3, 10), m_instrOnes = Digits(108 + 1, 10);
	const Glyphs m_commands = Commands(), m_paramHi = Digits(108, 16), m_paramLo = Digits(108 + 1, 16);
};

}  // namespace

// Linux adds 8 to the numbers of the keys
void Key(QWidget *widget, int key, quint32 scanCode, Qt::KeyboardModifiers modifiers, const QString &text)
{
	QKeyEvent controlPress{QEvent::KeyPress, Qt::Key_Control, Qt::NoModifier, 29 + 8, 0, 0}, controlRelease{QEvent::KeyRelease, Qt::Key_Control, Qt::ControlModifier, 29 + 8, 0, 0};
	if(modifiers & Qt::ControlModifier)
		QApplication::sendEvent(widget, &controlPress);
	QKeyEvent press{QEvent::KeyPress, key, modifiers, scanCode + 8, 0, 0, text}, release{QEvent::KeyRelease, key, modifiers, scanCode + 8, 0, 0, text};
	QApplication::sendEvent(widget, &press);
	QApplication::sendEvent(widget, &release);
	if(modifiers & Qt::ControlModifier)
		QApplication::sendEvent(widget, &controlRelease);
	QApplication::processEvents();
}

int PatternTest(CModDoc &modDoc)
{
	std::setvbuf(stdout, nullptr, _IOLBF, 0);
	g_answerMessages = [](const QString &text) {
		Check(false, "message: " + text);
		return IDCANCEL;
	};
	ClickTab("Patterns");
	CViewPattern *view = nullptr;
	for(POSITION pos = modDoc.GetFirstViewPosition(); pos && !view;)
		view = dynamic_cast<CViewPattern *>(modDoc.GetNextView(pos));
	const QStringList args = QApplication::arguments();
	QFile cells{args.last() + ".txt"};
	const Reader reader{QStringLiteral(MPTRACK_RES "/view_pat.bmp")};
	if(!view || !cells.open(QIODevice::ReadOnly) || !reader.IsValid())
	{
		std::printf("FAILED: Pattern editor, list of cells or font is missing\n");
		return 1;
	}
	std::map<std::pair<int, int>, QStringList> expected;
	for(const QString &line : QString::fromUtf8(cells.readAll()).split('\n', Qt::SkipEmptyParts))
	{
		QStringList words = line.split(' ');
		const int pattern = words.takeFirst().toInt(), row = words.takeFirst().toInt();
		expected[{pattern, row}] = words;
	}

	CSoundFile &sndFile = modDoc.GetSoundFile();
	auto widget = static_cast<MfcWidget *>(ToWidget(view->m_hWnd));
	widget->setFocus();
	const auto screen = [&] { return widget->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32); };
	const auto read = [&](const QImage &image, ROWINDEX row, CHANNELINDEX chn) {
		const POINT pos = view->GetPointFromPosition(PatternCursor{row, chn});
		// Rows above the visible part get the position of the first visible one
		if(row > 0 ? pos.y == view->GetPointFromPosition(PatternCursor{row - 1, chn}).y : pos.y == view->GetPointFromPosition(PatternCursor{1, chn}).y)
			return QString{};
		return QRect{QPoint{pos.x, pos.y}, QSize{70, 11}}.intersected(image.rect()).size() == QSize{70, 11} ? reader.Cell(image, {pos.x, pos.y}) : QString{};
	};

	// Every row while moving down with the arrow key, which moves the picture and only draws the new part
	int shown = 0;
	for(ORDERINDEX order = 0; order < 2; order++)
	{
		view->SetCurrentOrder(order);
		view->SetCurrentPattern(sndFile.Order()[order], 0);
		const int pattern = sndFile.Order()[order];
		for(ROWINDEX row = 0; row < 64; row++)
		{
			Check(view->GetCurrentRow() == row, QString{"cursor is in row %1 instead of %2"}.arg(view->GetCurrentRow()).arg(row));
			const QImage image = screen();
			for(ROWINDEX r = row % 8 ? row : 0; r < (row % 8 ? row + 1 : 64); r++)
			{
				for(CHANNELINDEX chn = 0; chn < 8; chn++)
				{
					const QString cell = read(image, r, chn), wanted = expected[{pattern, static_cast<int>(r)}].value(chn);
					if(cell.isEmpty())
						continue;
					shown++;
					Check(cell == wanted, QString{"cursor in row %1: pattern %2, row %3, channel %4 shows %5 instead of %6"}.arg(row).arg(pattern).arg(r).arg(chn + 1).arg(cell).arg(wanted));
				}
			}
			if(row < 63)
				Key(widget, Qt::Key_Down, 80);
		}
	}
	std::printf("%d cells read from the screen\n", shown);
	Check(shown > 1024, "too few cells were visible");

	// There is no sound device during the test
	FlagSet<PatternSetup> setup = TrackerSettings::Instance().patternSetup;
	setup.reset(PatternSetup::PlayNewNotesWhileRecording);
	TrackerSettings::Instance().patternSetup = setup;

	// Notes are entered with the letter keys, by position
	view->SetCurrentOrder(0);
	view->SetCurrentPattern(0, 1);
	const auto original = sndFile.Patterns[0];
	const bool recording = TrackerSettings::Instance().gbPatternRecord;
	Key(widget, Qt::Key_Space, 57, Qt::ControlModifier);
	Check(TrackerSettings::Instance().gbPatternRecord != recording, "Ctrl+Space does not switch recording");
	if(!TrackerSettings::Instance().gbPatternRecord)
		Key(widget, Qt::Key_Space, 57, Qt::ControlModifier);
	const struct { int key; quint32 scanCode; const char *note; } notes[] = {{Qt::Key_Q, 16, "C-"}, {Qt::Key_W, 17, "C#"}, {Qt::Key_E, 18, "D-"}, {Qt::Key_R, 19, "D#"}, {Qt::Key_T, 20, "E-"}};
	const int entered = static_cast<int>(std::size(notes));
	for(int i = 0; i < entered; i++)
	{
		const ROWINDEX row = view->GetCurrentRow();
		Key(widget, notes[i].key, notes[i].scanCode, {}, QKeySequence{notes[i].key}.toString().toLower());
		const QString cell = read(screen(), row, 0);
		Check(cell.startsWith(notes[i].note), QString{"entering %1 in row %2 shows %3"}.arg(notes[i].note).arg(row).arg(cell));
	}
	Check(modDoc.IsModified(), "the song is not marked as modified");
	for(int i = 0; i < entered; i++)
		Key(widget, Qt::Key_Z, 44, Qt::ControlModifier);
	bool restored = true;
	for(ROWINDEX row = 0; row < 64; row++)
		restored &= (*sndFile.Patterns[0].GetpModCommand(row, 0) == *original.GetpModCommand(row, 0));
	Check(restored, "undo does not restore the pattern");

	// Mouse
	view->SetCurrentPattern(0, 20);
	const POINT target = view->GetPointFromPosition(PatternCursor{24, 4});
	QTest::mouseClick(widget->viewport(), Qt::LeftButton, {}, QPoint{target.x + 4, target.y + 5});
	QApplication::processEvents();
	Check(view->GetCurrentRow() == 24 && view->GetCurrentChannel() == 4, QString{"a click moves the cursor to row %1, channel %2"}.arg(view->GetCurrentRow()).arg(view->GetCurrentChannel() + 1));
	const int before = widget->verticalScrollBar()->value();
	const QPoint middle = widget->viewport()->rect().center();
	QWheelEvent wheel{middle, widget->viewport()->mapToGlobal(middle), {}, {0, -120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false};
	QApplication::sendEvent(widget->viewport(), &wheel);
	QApplication::processEvents();
	Check(widget->verticalScrollBar()->value() > before, "the mouse wheel does not scroll");

	std::printf("%d checks, %d failed\n%s\n", g_checks, g_failures, g_failures ? "FAILED" : "All checks passed");
	return g_failures ? 1 : 0;
}

// Plays the song on the default sound device and checks that the pattern editor follows it
int PlayTest(CModDoc &modDoc)
{
	g_answerMessages = [](const QString &text) {
		Check(false, "message: " + text);
		return IDCANCEL;
	};
	ClickTab("Patterns");
	CViewPattern *view = nullptr;
	for(POSITION pos = modDoc.GetFirstViewPosition(); pos && !view;)
		view = dynamic_cast<CViewPattern *>(modDoc.GetNextView(pos));
	Check(view != nullptr, "no pattern editor");
	if(!view)
		return 1;
	auto widget = ToWidget(view->m_hWnd);
	QTest::qWait(300);
	Key(widget, Qt::Key_F6, 64);
	std::set<std::pair<int, ROWINDEX>> rows;
	int last = -1, backwards = 0;
	for(int i = 0; i < 400; i++)
	{
		QTest::qWait(10);
		const int position = static_cast<int>(view->GetCurrentOrder() * 1000 + view->GetCurrentRow());
		backwards += position < last;
		last = position;
		rows.insert({view->GetCurrentOrder(), view->GetCurrentRow()});
	}
	Check(CMainFrame::GetMainFrame()->GetModPlaying() == &modDoc, "the song is not playing");
	std::printf("The editor followed the song through %d rows in 4 seconds\n", static_cast<int>(rows.size()));
	Check(rows.size() > 10 && !backwards, QString{"the editor does not follow the song (%1 rows, %2 jumps back)"}.arg(rows.size()).arg(backwards));
	Key(widget, Qt::Key_Escape, 1);
	QTest::qWait(300);
	Check(CMainFrame::GetMainFrame()->GetModPlaying() == nullptr, "the song does not stop");
	std::printf("%d checks, %d failed\n%s\n", g_checks, g_failures, g_failures ? "FAILED" : "All checks passed");
	return g_failures ? 1 : 0;
}

OPENMPT_NAMESPACE_END
