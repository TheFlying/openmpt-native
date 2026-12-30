// GDI on top of QImage and QPainter. Everything is drawn to 32 bit pictures.

#include "mfcqt.h"
#include "gdiplus.h"

#include <QApplication>
#include <QFontDatabase>
#include <set>
#include <QFontMetrics>
#include <QPainter>
#include <QPaintEvent>
#include <QPainterPath>
#include <QMainWindow>
#include <QScreen>
#include <QWidget>

#include <algorithm>
#include <cmath>

static QRgb Rgb(COLORREF c) { return qRgb(GetRValue(c), GetGValue(c), GetBValue(c)); }
static COLORREF ToColorRef(const QColor &c) { return RGB(c.red(), c.green(), c.blue()); }
static QRect ToQRect(const RECT &r) { return {r.left, r.top, r.right - r.left, r.bottom - r.top}; }

////////////////////////////////////////////////////////////////////////////////
// Objects

template <typename T>
static T *Stock(T object) { auto p = new T{std::move(object)}; p->stock = true; return p; }

static HBITMAP DefaultBitmap()
{
	static const HBITMAP bitmap = [] { BitmapObject b; b.image = std::make_shared<QImage>(1, 1, QImage::Format_RGB32); return Stock(std::move(b)); }();
	return bitmap;
}

HGDIOBJ GetStockObject(int index)
{
	static std::map<int, HGDIOBJ> objects;
	HGDIOBJ &object = objects[index];
	if(object)
		return object;
	const auto brush = [](COLORREF color, bool null, bool dc) { BrushObject b; b.color = color; b.null = null; b.useDC = dc; return Stock(b); };
	const auto pen = [](COLORREF color, int style, bool dc) { PenObject p; p.color = color; p.style = style; p.useDC = dc; return Stock(p); };
	switch(index)
	{
	case WHITE_BRUSH: return object = brush(RGB(255, 255, 255), false, false);
	case LTGRAY_BRUSH: return object = brush(RGB(192, 192, 192), false, false);
	case GRAY_BRUSH: return object = brush(RGB(128, 128, 128), false, false);
	case BLACK_BRUSH: return object = brush(0, false, false);
	case NULL_BRUSH: return object = brush(0, true, false);
	case DC_BRUSH: return object = brush(0, false, true);
	case WHITE_PEN: return object = pen(RGB(255, 255, 255), PS_SOLID, false);
	case BLACK_PEN: return object = pen(0, PS_SOLID, false);
	case NULL_PEN: return object = pen(0, PS_NULL, false);
	case DC_PEN: return object = pen(0, PS_SOLID, true);
	case SYSTEM_FONT:
	case DEFAULT_GUI_FONT:
	{
		FontObject font;
		font.font.lfHeight = -11;
		font.font.lfWeight = FW_NORMAL;
		::wcscpy(font.font.lfFaceName, L"MS Shell Dlg");
		return object = Stock(font);
	}
	default: return nullptr;
	}
}

BOOL DeleteObject(HGDIOBJ object)
{
	if(object && !object->stock)
		delete object;
	return object != nullptr;
}

int GetObject(HGDIOBJ object, int size, void *out)
{
	if(auto font = dynamic_cast<FontObject *>(object); font && size >= static_cast<int>(sizeof(LOGFONT)))
	{
		*static_cast<LOGFONT *>(out) = font->font;
		return sizeof(LOGFONT);
	}
	if(auto bitmap = dynamic_cast<BitmapObject *>(object); bitmap && size >= static_cast<int>(sizeof(BITMAP)))
	{
		const QImage *image = ToImage(bitmap);
		*static_cast<BITMAP *>(out) = {0, image->width(), image->height(), image->width() * bitmap->bitsPerPixel / 8, 1, static_cast<WORD>(bitmap->bitsPerPixel), bitmap->bits};
		return sizeof(BITMAP);
	}
	return 0;
}

HPEN CreatePen(int style, int width, COLORREF color) { auto p = new PenObject; p->style = style; p->width = std::max(width, 1); p->color = color; return p; }
HBRUSH CreateSolidBrush(COLORREF color) { auto b = new BrushObject; b->color = color; return b; }
HFONT CreateFontIndirect(const LOGFONT *font) { auto f = new FontObject; f->font = *font; return f; }
HRGN CreateRectRgn(int left, int top, int right, int bottom) { auto r = new RegionObject; r->rect = {left, top, right, bottom}; return r; }

HBITMAP CreateBitmap(int width, int height, UINT, UINT bitsPerPixel, const void *bits)
{
	if(bitsPerPixel != 32)
		AfxNotImplemented("CreateBitmap");
	auto bitmap = new BitmapObject;
	bitmap->image = std::make_shared<QImage>(QImage{static_cast<const uchar *>(bits), width, height, width * 4, QImage::Format_RGB32}.convertToFormat(QImage::Format_ARGB32));
	return bitmap;
}
HBITMAP CreateCompatibleBitmap(HDC, int width, int height)
{
	auto image = std::make_shared<QImage>(std::max(width, 1), std::max(height, 1), QImage::Format_ARGB32);
	image->fill(0xFF000000);
	auto bitmap = new BitmapObject;
	bitmap->image = image;
	return bitmap;
}

// Colour tables may be followed by up to 256 entries
static std::vector<RGBQUAD> ColorTable(const BITMAPINFO &info)
{
	const int bits = info.bmiHeader.biBitCount;
	if(bits > 8)
		return {};
	const DWORD used = info.bmiHeader.biClrUsed;
	const size_t count = used ? std::min<size_t>(used, size_t(1) << bits) : size_t(1) << bits;
	const auto first = reinterpret_cast<const RGBQUAD *>(reinterpret_cast<const uint8_t *>(&info) + info.bmiHeader.biSize);
	return {first, first + count};
}
static size_t DibStride(const BITMAPINFOHEADER &h) { return (static_cast<size_t>(std::abs(h.biWidth)) * h.biBitCount + 31) / 32 * 4; }

// One line of pixels, counted from the top of the picture
template <typename Tput>
static void ReadDibLine(const BITMAPINFOHEADER &h, const std::vector<RGBQUAD> &colors, const uint8_t *line, int x0, int x1, Tput put)
{
	const auto color = [&](unsigned i) { return i < colors.size() ? qRgb(colors[i].rgbRed, colors[i].rgbGreen, colors[i].rgbBlue) : qRgb(0, 0, 0); };
	for(int x = x0; x < x1; x++)
	{
		switch(h.biBitCount)
		{
		case 1: put(x, color((line[x / 8] >> (7 - x % 8)) & 1u)); break;
		case 4: put(x, color((x & 1) ? line[x / 2] & 0x0Fu : line[x / 2] >> 4)); break;
		case 8: put(x, color(line[x])); break;
		case 24: put(x, qRgb(line[x * 3 + 2], line[x * 3 + 1], line[x * 3])); break;
		case 32: put(x, reinterpret_cast<const uint32_t *>(line)[x]); break;
		}
	}
}

HBITMAP CreateDIBSection(HDC, const BITMAPINFO *info, UINT, void **bits, HANDLE, DWORD)
{
	const BITMAPINFOHEADER &h = info->bmiHeader;
	auto bitmap = new BitmapObject;
	bitmap->header = h;
	bitmap->bitsPerPixel = h.biBitCount;
	bitmap->colors = ColorTable(*info);
	bitmap->data.resize(DibStride(h) * static_cast<size_t>(std::abs(h.biHeight)));
	bitmap->bits = bitmap->data.data();
	*bits = bitmap->bits;
	if(h.biBitCount == 32 && h.biHeight < 0)
		bitmap->image = std::make_shared<QImage>(bitmap->data.data(), h.biWidth, -h.biHeight, QImage::Format_ARGB32);
	else
	{
		auto image = std::make_shared<QImage>(h.biWidth, std::abs(h.biHeight), QImage::Format_RGB32);
		image->fill(0xFF000000);
		bitmap->image = image;
	}
	return bitmap;
}

// Copies what was drawn to a DIB section with a palette or a bottom-up picture to the memory that the program sees
static std::vector<HBITMAP> g_changedSections;
BOOL GdiFlush()
{
	for(HBITMAP bitmap : g_changedSections)
	{
		const QImage &image = *ToImage(bitmap);
		const BITMAPINFOHEADER &h = bitmap->header;
		const size_t stride = DibStride(h);
		QHash<QRgb, uint8_t> known;
		const auto nearest = [&](QRgb c) {
			if(const auto it = known.constFind(c); it != known.constEnd())
				return *it;
			int best = INT_MAX;
			uint8_t index = 0;
			for(size_t i = 0; i < bitmap->colors.size(); i++)
			{
				const int r = qRed(c) - bitmap->colors[i].rgbRed, g = qGreen(c) - bitmap->colors[i].rgbGreen, b = qBlue(c) - bitmap->colors[i].rgbBlue;
				if(const int distance = r * r + g * g + b * b; distance < best)
				{
					best = distance;
					index = static_cast<uint8_t>(i);
				}
			}
			known[c] = index;
			return index;
		};
		for(int y = 0; y < image.height(); y++)
		{
			const auto src = reinterpret_cast<const QRgb *>(image.constScanLine(y));
			uint8_t *dest = bitmap->data.data() + stride * static_cast<size_t>(h.biHeight > 0 ? h.biHeight - 1 - y : y);
			std::fill_n(dest, stride, uint8_t(0));
			for(int x = 0; x < image.width(); x++)
			{
				switch(h.biBitCount)
				{
				case 1: dest[x / 8] |= static_cast<uint8_t>(nearest(src[x]) << (7 - x % 8)); break;
				case 4: dest[x / 2] |= static_cast<uint8_t>(nearest(src[x]) << ((x & 1) ? 0 : 4)); break;
				case 8: dest[x] = nearest(src[x]); break;
				case 24: dest[x * 3] = static_cast<uint8_t>(qBlue(src[x])); dest[x * 3 + 1] = static_cast<uint8_t>(qGreen(src[x])); dest[x * 3 + 2] = static_cast<uint8_t>(qRed(src[x])); break;
				case 32: reinterpret_cast<QRgb *>(dest)[x] = src[x]; break;
				}
			}
		}
	}
	return TRUE;
}

QImage *ToImage(HBITMAP bitmap) { return static_cast<QImage *>(bitmap->image.get()); }

////////////////////////////////////////////////////////////////////////////////
// Device contexts

DeviceContext::DeviceContext()
	: s{static_cast<HPEN>(GetStockObject(BLACK_PEN)), static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)), static_cast<HFONT>(GetStockObject(SYSTEM_FONT)), DefaultBitmap()}
{
}
QRegion DeviceContext::Clip() const { return s.clipped ? s.clip & Bounds() : QRegion{Bounds()}; }

// Shows what the program draws above all controls of a main window: the line that follows the mouse while a
// border is moved. It is only drawn by inverting, so black means that nothing changes.
class Overlay : public QWidget
{
public:
	explicit Overlay(QWidget *window) : QWidget{window}
	{
		setAttribute(Qt::WA_TransparentForMouseEvents);
		setAttribute(Qt::WA_NoSystemBackground);
	}
	std::shared_ptr<QImage> picture = std::make_shared<QImage>();

protected:
	void paintEvent(QPaintEvent *event) override
	{
		QPainter p{this};
		p.setCompositionMode(QPainter::CompositionMode_Difference);
		p.drawImage(event->rect(), *picture, event->rect());
	}
};
static Overlay *OverlayOf(QWidget *window)
{
	for(QObject *child : window->children())
	{
		if(auto overlay = dynamic_cast<Overlay *>(child))
			return overlay;
	}
	return new Overlay{window};
}

HDC GetDC(HWND hwnd)
{
	auto dc = new DeviceContext;
	ControlHost *host = ControlHost::Of(hwnd);
	dc->widget = host ? dynamic_cast<MfcWidget *>(host->m_widget) : nullptr;
	dc->target = dc->widget ? &dc->widget->m_picture : ToImage(DefaultBitmap());
	if(auto window = host ? qobject_cast<QMainWindow *>(host->m_widget) : nullptr)
	{
		Overlay *overlay = OverlayOf(window);
		if(overlay->picture->size() != window->size())
		{
			*overlay->picture = QImage{window->size(), QImage::Format_RGB32};
			overlay->picture->fill(Qt::black);
		}
		dc->window = window;
		dc->overlay = overlay->picture;
		dc->target = dc->overlay.get();
	}
	return dc;
}
HDC GetWindowDC(HWND hwnd)
{
	HDC dc = GetDC(hwnd);
	if(dc->widget)
	{
		dc->widget->UpdateFrame();
		dc->target = &dc->widget->m_framePicture;
		dc->frame = true;
	}
	return dc;
}
int ReleaseDC(HWND, HDC dc)
{
	if(!dc)
		return 0;
	if(dc->widget && dc->frame)
		dc->widget->FrameChanged(dc->changed);
	else if(dc->widget)
		dc->widget->Changed(dc->changed);
	else if(dc->window && !dc->changed.isEmpty())
	{
		Overlay *overlay = OverlayOf(dc->window);
		QImage empty{overlay->picture->size(), QImage::Format_RGB32};
		empty.fill(Qt::black);
		overlay->setGeometry(dc->window->rect());
		overlay->raise();
		overlay->setVisible(*overlay->picture != empty);
		overlay->update(dc->changed);
	}
	delete dc;
	return 1;
}
HDC CreateCompatibleDC(HDC) { auto dc = new DeviceContext; dc->target = ToImage(DefaultBitmap()); return dc; }
BOOL DeleteDC(HDC dc)
{
	if(dc)
		std::erase(g_changedSections, dc->s.bitmap);
	delete dc;
	return TRUE;
}

int GetDeviceCaps(HDC, int index)
{
	switch(index)
	{
	case LOGPIXELSX: case LOGPIXELSY: return 96;  // Qt applies the display scaling
	case BITSPIXEL: return 32;
	case PLANES: return 1;
	default: return 0;
	}
}

HGDIOBJ SelectObject(HDC dc, HGDIOBJ object)
{
	if(!dc || !object)
		return nullptr;
	if(auto pen = dynamic_cast<PenObject *>(object))
		return std::exchange(dc->s.pen, pen);
	if(auto brush = dynamic_cast<BrushObject *>(object))
		return std::exchange(dc->s.brush, brush);
	if(auto font = dynamic_cast<FontObject *>(object))
		return std::exchange(dc->s.font, font);
	if(auto bitmap = dynamic_cast<BitmapObject *>(object); bitmap && !dc->widget)
	{
		GdiFlush();
		std::erase(g_changedSections, dc->s.bitmap);
		if(bitmap->bits && !(bitmap->header.biBitCount == 32 && bitmap->header.biHeight < 0))
			g_changedSections.push_back(bitmap);
		dc->target = ToImage(bitmap);
		return std::exchange(dc->s.bitmap, bitmap);
	}
	if(auto region = dynamic_cast<RegionObject *>(object))
		SelectClipRgn(dc, region);
	return nullptr;
}

COLORREF SetTextColor(HDC dc, COLORREF c) { return std::exchange(dc->s.text, c); }
COLORREF SetBkColor(HDC dc, COLORREF c) { return std::exchange(dc->s.background, c); }
int SetBkMode(HDC dc, int mode) { return std::exchange(dc->s.backgroundMode, mode); }
COLORREF SetDCBrushColor(HDC dc, COLORREF c) { return std::exchange(dc->s.dcBrush, c); }
COLORREF SetDCPenColor(HDC dc, COLORREF c) { return std::exchange(dc->s.dcPen, c); }
UINT SetTextAlign(HDC dc, UINT align) { return std::exchange(dc->s.align, align); }
int SaveDC(HDC dc) { dc->saved.push_back(dc->s); return static_cast<int>(dc->saved.size()); }
BOOL RestoreDC(HDC dc, int state)
{
	const int index = state < 0 ? static_cast<int>(dc->saved.size()) + state : state - 1;
	if(index < 0 || static_cast<size_t>(index) >= dc->saved.size())
		return FALSE;
	dc->s = dc->saved[static_cast<size_t>(index)];
	dc->saved.resize(static_cast<size_t>(index));
	if(!dc->widget)
		dc->target = ToImage(dc->s.bitmap);
	return TRUE;
}

static int RegionType(const QRegion &r) { return r.isEmpty() ? NULLREGION : r.rectCount() == 1 ? SIMPLEREGION : COMPLEXREGION; }
static int SetClip(HDC dc, const QRegion &clip) { dc->s.clip = clip; dc->s.clipped = true; return RegionType(clip); }
int IntersectClipRect(HDC dc, int l, int t, int r, int b) { return SetClip(dc, dc->Clip() & QRect{l, t, r - l, b - t}); }
int ExcludeClipRect(HDC dc, int l, int t, int r, int b) { return SetClip(dc, dc->Clip() - QRect{l, t, r - l, b - t}); }
int SelectClipRgn(HDC dc, HRGN region)
{
	if(region)
		return SetClip(dc, ToQRect(region->rect));
	dc->s.clipped = false;
	return SIMPLEREGION;
}
int GetClipBox(HDC dc, RECT *rect)
{
	const QRegion clip = dc->Clip();
	const QRect r = clip.boundingRect();
	*rect = {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
	return RegionType(clip);
}
BOOL RectVisible(HDC dc, const RECT *rect) { return dc->Clip().intersects(ToQRect(*rect)); }

////////////////////////////////////////////////////////////////////////////////
// Pixels

// Calls func(line, x0, x1, y) for every visible line of a rectangle
template <typename Tfunc>
static void ForEachLine(HDC dc, const QRect &rect, Tfunc func)
{
	if(!dc || !dc->target || rect.isEmpty())
		return;
	dc->Changed(rect);
	const auto fill = [&](const QRect &r) {
		for(int y = r.top(); y <= r.bottom(); y++)
			func(reinterpret_cast<QRgb *>(dc->target->scanLine(y)), r.left(), r.right() + 1, y);
	};
	if(!dc->s.clipped)
	{
		fill(rect & dc->Bounds());
		return;
	}
	for(const QRect &part : dc->s.clip)
		fill(part & rect & dc->Bounds());
}

static COLORREF BrushColor(HDC dc, HBRUSH brush) { return brush->useDC ? dc->s.dcBrush : brush->color; }

int FillRect(HDC dc, const RECT *rect, HBRUSH brush)
{
	if(!brush || brush->null)
		return 1;
	if(brush->halftone)
	{
		const QRgb text = Rgb(dc->s.text), background = Rgb(dc->s.background);
		ForEachLine(dc, ToQRect(*rect), [&](QRgb *line, int x0, int x1, int y) { for(int x = x0; x < x1; x++) line[x] = ((x + y) & 1) ? background : text; });
		return 1;
	}
	const QRgb color = Rgb(BrushColor(dc, brush));
	ForEachLine(dc, ToQRect(*rect), [color](QRgb *line, int x0, int x1, int) { std::fill(line + x0, line + x1, color); });
	return 1;
}
int FrameRect(HDC dc, const RECT *r, HBRUSH brush)
{
	const RECT edges[] = {{r->left, r->top, r->right, r->top + 1}, {r->left, r->bottom - 1, r->right, r->bottom}, {r->left, r->top, r->left + 1, r->bottom}, {r->right - 1, r->top, r->right, r->bottom}};
	for(const RECT &edge : edges)
		FillRect(dc, &edge, brush);
	return 1;
}
BOOL InvertRect(HDC dc, const RECT *rect)
{
	ForEachLine(dc, ToQRect(*rect), [](QRgb *line, int x0, int x1, int) { for(int x = x0; x < x1; x++) line[x] ^= 0x00FFFFFF; });
	return TRUE;
}
COLORREF SetPixel(HDC dc, int x, int y, COLORREF color)
{
	ForEachLine(dc, {x, y, 1, 1}, [color](QRgb *line, int x0, int, int) { line[x0] = Rgb(color); });
	return color;
}
BOOL PatBlt(HDC dc, int x, int y, int w, int h, DWORD rop)
{
	const RECT rect{x, y, x + w, y + h};
	if(rop == DSTINVERT)
		return InvertRect(dc, &rect);
	if(rop == BLACKNESS)
		return FillRect(dc, &rect, GetStockBrush(BLACK_BRUSH));
	if(rop == PATCOPY)
		return FillRect(dc, &rect, dc->s.brush);
	if(rop == PATINVERT)
	{
		const QRgb color = Rgb(BrushColor(dc, dc->s.brush)), other = dc->s.brush->halftone ? Rgb(dc->s.background) : color, first = dc->s.brush->halftone ? Rgb(dc->s.text) : color;
		ForEachLine(dc, ToQRect(rect), [=](QRgb *line, int x0, int x1, int py) { for(int px = x0; px < x1; px++) line[px] ^= (((px + py) & 1) ? other : first) & 0x00FFFFFF; });
		return TRUE;
	}
	return FALSE;
}
BOOL DrawFocusRect(HDC dc, const RECT *r)
{
	const auto dots = [](QRgb *line, int x0, int x1, int y) { for(int x = x0; x < x1; x++) if((x + y) & 1) line[x] ^= 0x00FFFFFF; };
	const int w = r->right - r->left, h = r->bottom - r->top;
	ForEachLine(dc, {r->left, r->top, w, 1}, dots);
	ForEachLine(dc, {r->left, r->bottom - 1, w, 1}, dots);
	ForEachLine(dc, {r->left, r->top + 1, 1, h - 2}, dots);
	ForEachLine(dc, {r->right - 1, r->top + 1, 1, h - 2}, dots);
	return TRUE;
}

BOOL BitBlt(HDC dest, int x, int y, int w, int h, HDC src, int sx, int sy, DWORD rop)
{
	if(!src)
		return PatBlt(dest, x, y, w, h, rop);
	// Overlapping parts of the same picture
	const QImage copy = (src->target == dest->target) ? src->target->copy(QRect{sx, sy, w, h}) : QImage{};
	const QImage &from = copy.isNull() ? *src->target : copy;
	const int ox = (copy.isNull() ? sx : 0) - x, oy = (copy.isNull() ? sy : 0) - y;
	const QRect visible = QRect{x, y, w, h} & from.rect().translated(-ox, -oy);
	ForEachLine(dest, visible, [&](QRgb *line, int x0, int x1, int py) {
		const auto s = reinterpret_cast<const QRgb *>(from.constScanLine(py + oy)) + ox;
		switch(rop)
		{
		case SRCAND: for(int i = x0; i < x1; i++) line[i] &= s[i] | 0xFF000000; break;
		case SRCPAINT: for(int i = x0; i < x1; i++) line[i] |= s[i]; break;
		case SRCINVERT: for(int i = x0; i < x1; i++) line[i] ^= s[i] & 0x00FFFFFF; break;
		default: std::copy(s + x0, s + x1, line + x0); break;
		}
	});
	return TRUE;
}
BOOL TransparentBlt(HDC dest, int x, int y, int w, int h, HDC src, int sx, int sy, int sw, int sh, UINT transparent)
{
	if(!sw || !sh)
		return FALSE;
	const QRgb key = Rgb(transparent) & 0x00FFFFFF;
	ForEachLine(dest, {x, y, w, h}, [&](QRgb *line, int x0, int x1, int py) {
		const int fy = sy + (py - y) * sh / h;
		if(fy < 0 || fy >= src->target->height())
			return;
		const auto s = reinterpret_cast<const QRgb *>(src->target->constScanLine(fy));
		for(int i = x0; i < x1; i++)
		{
			const int fx = sx + (i - x) * sw / w;
			if(fx >= 0 && fx < src->target->width() && (s[fx] & 0x00FFFFFF) != key)
				line[i] = s[fx];
		}
	});
	return TRUE;
}

static int DrawDib(HDC dc, const QRect &dest, int sx, int syTop, int sw, int sh, const void *bits, const BITMAPINFO *info)
{
	const BITMAPINFOHEADER &h = info->bmiHeader;
	const auto colors = ColorTable(*info);
	const size_t stride = DibStride(h);
	const int height = std::abs(h.biHeight);
	const bool scaled = sw != dest.width() || sh != dest.height();
	std::vector<QRgb> pixels(static_cast<size_t>(h.biWidth));
	int cached = -1;
	ForEachLine(dc, dest, [&](QRgb *line, int x0, int x1, int y) {
		const int row = syTop + (scaled ? (y - dest.top()) * sh / dest.height() : y - dest.top());
		if(row < 0 || row >= height)
			return;
		if(row != cached)
			ReadDibLine(h, colors, static_cast<const uint8_t *>(bits) + stride * static_cast<size_t>(h.biHeight > 0 ? height - 1 - row : row), 0, h.biWidth, [&](int x, QRgb c) { pixels[static_cast<size_t>(x)] = c | 0xFF000000; });
		cached = row;
		for(int x = x0; x < x1; x++)
		{
			const int column = sx + (scaled ? (x - dest.left()) * sw / dest.width() : x - dest.left());
			if(column >= 0 && column < h.biWidth)
				line[x] = pixels[static_cast<size_t>(column)];
		}
	});
	return sh;
}
// Source coordinates of bottom-up pictures are counted from the bottom
static int SourceTop(const BITMAPINFOHEADER &h, int sy, int sh) { return h.biHeight > 0 ? h.biHeight - sy - sh : sy; }
int SetDIBitsToDevice(HDC dc, int x, int y, DWORD w, DWORD h, int sx, int sy, UINT, UINT, const void *bits, const BITMAPINFO *info, UINT)
{
	const int width = static_cast<int>(w), height = static_cast<int>(h);
	return DrawDib(dc, {x, y, width, height}, sx, SourceTop(info->bmiHeader, sy, height), width, height, bits, info);
}
int StretchDIBits(HDC dc, int x, int y, int w, int h, int sx, int sy, int sw, int sh, const void *bits, const BITMAPINFO *info, UINT, DWORD)
{
	return DrawDib(dc, {x, y, w, h}, sx, SourceTop(info->bmiHeader, sy, sh), sw, sh, bits, info);
}
int SetDIBits(HDC, HBITMAP bitmap, UINT start, UINT lines, const void *bits, const BITMAPINFO *info, UINT)
{
	QImage &image = *ToImage(bitmap);
	const BITMAPINFOHEADER &h = info->bmiHeader;
	const auto colors = ColorTable(*info);
	const int height = std::abs(h.biHeight), width = std::min<int>(h.biWidth, image.width());
	for(UINT i = 0; i < lines; i++)
	{
		const int line = static_cast<int>(start + i), y = h.biHeight > 0 ? height - 1 - line : line;
		if(y < 0 || y >= image.height())
			continue;
		auto dest = reinterpret_cast<QRgb *>(image.scanLine(y));
		ReadDibLine(h, colors, static_cast<const uint8_t *>(bits) + DibStride(h) * i, 0, width, [dest](int x, QRgb c) { dest[x] = c; });
	}
	return static_cast<int>(lines);
}

////////////////////////////////////////////////////////////////////////////////
// Lines and shapes

namespace
{
// Painting must not depend on the alpha values that icons carry
struct Painter
{
	Painter(HDC dc, const QRect &area) : image{dc->target->bits(), dc->target->width(), dc->target->height(), dc->target->bytesPerLine(), QImage::Format_RGB32}, p{&image}
	{
		if(dc->s.clipped)
			p.setClipRegion(dc->s.clip);
		dc->Changed(area);
	}
	QImage image;
	QPainter p;
};
}  // namespace

static QPen ToQPen(HDC dc)
{
	const PenObject &pen = *dc->s.pen;
	if(pen.style == PS_NULL)
		return Qt::NoPen;
	QPen result{QColor{Rgb(pen.useDC ? dc->s.dcPen : pen.color)}, static_cast<qreal>(pen.width), pen.style == PS_DASH ? Qt::DashLine : pen.style == PS_DOT ? Qt::DotLine : Qt::SolidLine};
	result.setCapStyle(pen.width > 1 ? Qt::RoundCap : Qt::FlatCap);
	return result;
}

BOOL MoveToEx(HDC dc, int x, int y, POINT *old)
{
	if(old)
		*old = dc->s.pos;
	dc->s.pos = {x, y};
	return TRUE;
}
// The last point is not part of the line
BOOL LineTo(HDC dc, int x, int y)
{
	const POINT from = std::exchange(dc->s.pos, POINT{x, y});
	const PenObject &pen = *dc->s.pen;
	if(pen.style == PS_NULL || (from.x == x && from.y == y))
		return TRUE;
	if(pen.width == 1 && (from.x == x || from.y == y))
	{
		const QRgb color = Rgb(pen.useDC ? dc->s.dcPen : pen.color);
		const int left = from.x <= x ? from.x : x + 1, top = from.y <= y ? from.y : y + 1;
		const QRect rect = from.y == y ? QRect{left, y, std::abs(x - from.x), 1} : QRect{x, top, 1, std::abs(y - from.y)};
		const int on = pen.style == PS_DOT ? 3 : 18, period = pen.style == PS_DOT ? 6 : 24;
		ForEachLine(dc, rect, [&](QRgb *line, int x0, int x1, int py) {
			for(int px = x0; px < x1; px++)
				if(pen.style == PS_SOLID || (px - rect.left() + py - rect.top()) % period < on)
					line[px] = color;
		});
		return TRUE;
	}
	if(pen.width == 1 && pen.style == PS_SOLID)
	{
		// Bresenham, without the last point
		const int dx = std::abs(x - from.x), dy = -std::abs(y - from.y), stepX = from.x < x ? 1 : -1, stepY = from.y < y ? 1 : -1;
		int px = from.x, py = from.y, error = dx + dy;
		const COLORREF color = pen.useDC ? dc->s.dcPen : pen.color;
		while(px != x || py != y)
		{
			SetPixel(dc, px, py, color);
			const int e2 = 2 * error;
			if(e2 >= dy) { error += dy; px += stepX; }
			if(e2 <= dx) { error += dx; py += stepY; }
		}
		return TRUE;
	}
	Painter painter{dc, QRect{QPoint{from.x, from.y}, QPoint{x, y}}.normalized().adjusted(-pen.width, -pen.width, pen.width, pen.width)};
	painter.p.setPen(ToQPen(dc));
	painter.p.drawLine(from.x, from.y, x, y);
	return TRUE;
}
BOOL Polyline(HDC dc, const POINT *points, int count)
{
	const POINT pos = dc->s.pos;
	if(count > 0)
		MoveToEx(dc, points[0].x, points[0].y, nullptr);
	for(int i = 1; i < count; i++)
		LineTo(dc, points[i].x, points[i].y);
	dc->s.pos = pos;
	return TRUE;
}
BOOL Polygon(HDC dc, const POINT *points, int count)
{
	QPolygon polygon;
	for(int i = 0; i < count; i++)
		polygon << QPoint{points[i].x, points[i].y};
	Painter painter{dc, polygon.boundingRect().adjusted(-1, -1, 1, 1)};
	painter.p.setPen(ToQPen(dc));
	painter.p.setBrush(dc->s.brush->null ? QBrush{Qt::NoBrush} : QBrush{QColor{Rgb(BrushColor(dc, dc->s.brush))}});
	painter.p.drawPolygon(polygon);
	return TRUE;
}
static BOOL Shape(HDC dc, int l, int t, int r, int b, bool ellipse)
{
	const QRect rect{l, t, r - l, b - t};
	Painter painter{dc, rect};
	painter.p.setPen(ToQPen(dc));
	painter.p.setBrush(dc->s.brush->null ? QBrush{Qt::NoBrush} : QBrush{QColor{Rgb(BrushColor(dc, dc->s.brush))}});
	const QRect outline = dc->s.pen->style == PS_NULL ? rect : rect.adjusted(0, 0, -1, -1);
	if(ellipse)
		painter.p.drawEllipse(outline);
	else
		painter.p.drawRect(outline);
	return TRUE;
}
BOOL Rectangle(HDC dc, int l, int t, int r, int b) { return Shape(dc, l, t, r, b, false); }
BOOL Ellipse(HDC dc, int l, int t, int r, int b) { return Shape(dc, l, t, r, b, true); }

static void Edge(HDC dc, const RECT &r, COLORREF topLeft, COLORREF bottomRight, UINT flags)
{
	const auto fill = [dc](RECT part, COLORREF c) { BrushObject brush; brush.color = c; FillRect(dc, &part, &brush); };
	if(flags & BF_TOP) fill({r.left, r.top, r.right, r.top + 1}, topLeft);
	if(flags & BF_LEFT) fill({r.left, r.top, r.left + 1, r.bottom}, topLeft);
	if(flags & BF_BOTTOM) fill({r.left, r.bottom - 1, r.right, r.bottom}, bottomRight);
	if(flags & BF_RIGHT) fill({r.right - 1, r.top, r.right, r.bottom}, bottomRight);
}
BOOL DrawEdge(HDC dc, RECT *rect, UINT edge, UINT flags)
{
	RECT r = *rect;
	if(edge & (BDR_RAISEDOUTER | BDR_SUNKENOUTER))
	{
		if(edge & BDR_RAISEDOUTER) Edge(dc, r, GetSysColor(COLOR_3DLIGHT), GetSysColor(COLOR_3DDKSHADOW), flags);
		else Edge(dc, r, GetSysColor(COLOR_3DSHADOW), GetSysColor(COLOR_3DHIGHLIGHT), flags);
		InflateRect(&r, -1, -1);
	}
	if(edge & (BDR_RAISEDINNER | BDR_SUNKENINNER))
	{
		if(edge & BDR_RAISEDINNER) Edge(dc, r, GetSysColor(COLOR_3DHIGHLIGHT), GetSysColor(COLOR_3DSHADOW), flags);
		else Edge(dc, r, GetSysColor(COLOR_3DDKSHADOW), GetSysColor(COLOR_3DLIGHT), flags);
		InflateRect(&r, -1, -1);
	}
	if(flags & BF_MIDDLE)
		FillRect(dc, &r, GetSysColorBrush(COLOR_BTNFACE));
	if(flags & BF_ADJUST)
		*rect = r;
	return TRUE;
}
BOOL DrawFrameControl(HDC dc, RECT *rect, UINT, UINT state)
{
	return DrawEdge(dc, rect, (state & DFCS_PUSHED) ? EDGE_SUNKEN : EDGE_RAISED, BF_RECT | BF_MIDDLE);
}

////////////////////////////////////////////////////////////////////////////////
// Text

QFont ToQFont(HFONT handle)
{
	const LOGFONT &lf = handle->font;
	QFont font = DialogFont();
	const QString face = QString::fromWCharArray(lf.lfFaceName);
	if(!face.isEmpty() && !face.startsWith("MS Shell Dlg") && QFontDatabase::hasFamily(face))
		font.setFamily(face);
	else if((lf.lfPitchAndFamily & 3) == FIXED_PITCH || face.startsWith("Courier") || face.startsWith("Lucida Console") || face.startsWith("Consolas"))
		font.setFamily(QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
	const int height = lf.lfHeight ? std::abs(lf.lfHeight) : 13;
	font.setPixelSize(height);
	if(lf.lfHeight > 0)
	{
		// Height of the whole line instead of the characters
		while(font.pixelSize() > 1 && QFontMetrics{font}.height() > height)
			font.setPixelSize(font.pixelSize() - 1);
	}
	if(lf.lfWeight)
		font.setWeight(static_cast<QFont::Weight>(std::clamp<int>(lf.lfWeight, 100, 900)));
	font.setItalic(lf.lfItalic);
	font.setUnderline(lf.lfUnderline);
	font.setStrikeOut(lf.lfStrikeOut);
	if(lf.lfQuality == NONANTIALIASED_QUALITY)
		font.setStyleStrategy(QFont::NoAntialias);
	return font;
}

static QString ToText(LPCTSTR text, int length) { return QString::fromWCharArray(text, length); }

static int DrawString(HDC dc, QString text, RECT *rect, UINT format)
{
	const QFont font = ToQFont(dc->s.font);
	const QFontMetrics metrics{font};
	int flags = (format & DT_CENTER) ? Qt::AlignHCenter : (format & DT_RIGHT) ? Qt::AlignRight : Qt::AlignLeft;
	if(format & DT_SINGLELINE)
	{
		flags |= Qt::TextSingleLine | ((format & DT_VCENTER) ? Qt::AlignVCenter : (format & DT_BOTTOM) ? Qt::AlignBottom : Qt::AlignTop);
		text.remove('\r').replace('\n', ' ');
	} else
	{
		flags |= Qt::AlignTop;
		text.replace("\r\n", "\n").replace('\r', '\n');
	}
	if(format & DT_WORDBREAK) flags |= Qt::TextWordWrap;
	if(format & DT_EXPANDTABS) flags |= Qt::TextExpandTabs;
	if(!(format & DT_NOPREFIX)) flags |= (format & DT_HIDEPREFIX) ? Qt::TextHideMnemonic : Qt::TextShowMnemonic;
	const QRect area = ToQRect(*rect);
	if(format & (DT_END_ELLIPSIS | DT_PATH_ELLIPSIS))
		text = metrics.elidedText(text, (format & DT_PATH_ELLIPSIS) ? Qt::ElideMiddle : Qt::ElideRight, area.width(), flags & Qt::TextShowMnemonic);
	if(format & DT_CALCRECT)
	{
		const QRect size = metrics.boundingRect(QRect{0, 0, (format & DT_WORDBREAK) ? area.width() : 0xFFFFFF, 0xFFFFFF}, (flags & ~(Qt::AlignHCenter | Qt::AlignRight | Qt::AlignVCenter | Qt::AlignBottom)) | Qt::AlignLeft | Qt::AlignTop, text);
		rect->right = rect->left + size.width();
		rect->bottom = rect->top + size.height();
		return size.height();
	}
	const QRect bounds = metrics.boundingRect(area, flags, text);
	Painter painter{dc, (format & DT_NOCLIP) ? bounds.adjusted(-4, -4, 4, 4) | area : area};
	painter.p.setFont(font);
	if(dc->s.backgroundMode == OPAQUE)
		painter.p.fillRect((format & DT_NOCLIP) ? bounds : bounds & area, QColor{Rgb(dc->s.background)});
	painter.p.setPen(QColor{Rgb(dc->s.text)});
	if(!(format & DT_NOCLIP))
		painter.p.setClipRect(area, dc->s.clipped ? Qt::IntersectClip : Qt::ReplaceClip);
	else
		flags |= Qt::TextDontClip;
	painter.p.drawText(area, flags, text);
	return bounds.height();
}
int DrawText(HDC dc, LPCTSTR text, int length, RECT *rect, UINT format) { return DrawString(dc, ToText(text, length), rect, format); }
int DrawTextW(HDC dc, LPCWSTR text, int length, RECT *rect, UINT format) { return DrawString(dc, ToText(text, length), rect, format); }
int DrawTextA(HDC dc, LPCSTR text, int length, RECT *rect, UINT format) { return DrawString(dc, QString::fromLocal8Bit(text, length), rect, format); }

BOOL TextOut(HDC dc, int x, int y, LPCTSTR str, int length)
{
	const QFont font = ToQFont(dc->s.font);
	const QFontMetrics metrics{font};
	const QString text = ToText(str, length);
	const int width = metrics.horizontalAdvance(text);
	if((dc->s.align & TA_CENTER) == TA_CENTER) x -= width / 2;
	else if(dc->s.align & TA_RIGHT) x -= width;
	if((dc->s.align & TA_BASELINE) == TA_BASELINE) y -= metrics.ascent();
	else if(dc->s.align & TA_BOTTOM) y -= metrics.height();
	const QRect area{x, y, width, metrics.height()};
	Painter painter{dc, area.adjusted(-4, -2, 4, 2)};
	painter.p.setFont(font);
	if(dc->s.backgroundMode == OPAQUE)
		painter.p.fillRect(area, QColor{Rgb(dc->s.background)});
	painter.p.setPen(QColor{Rgb(dc->s.text)});
	painter.p.drawText(x, y + metrics.ascent(), text);
	return TRUE;
}
BOOL GetTextExtentPoint32(HDC dc, LPCTSTR text, int length, SIZE *size)
{
	const QFontMetrics metrics{ToQFont(dc->s.font)};
	*size = {metrics.horizontalAdvance(ToText(text, length)), metrics.height()};
	return TRUE;
}
BOOL GetTextMetrics(HDC dc, TEXTMETRIC *out)
{
	const QFontMetrics metrics{ToQFont(dc->s.font)};
	*out = {metrics.height(), metrics.ascent(), metrics.descent(), 0, metrics.leading(), metrics.averageCharWidth(), metrics.maxWidth()};
	return TRUE;
}

////////////////////////////////////////////////////////////////////////////////
// Colours

COLORREF GetSysColor(int index)
{
	const QPalette p = QApplication::palette();
	const QColor face = p.color(QPalette::Window);
	const bool dark = face.lightness() < 128;
	switch(index)
	{
	case COLOR_WINDOW: return ToColorRef(p.color(QPalette::Base));
	case COLOR_WINDOWTEXT: case COLOR_BTNTEXT: return ToColorRef(p.color(QPalette::WindowText));
	case COLOR_HIGHLIGHT: return ToColorRef(p.color(QPalette::Highlight));
	case COLOR_HIGHLIGHTTEXT: return ToColorRef(p.color(QPalette::HighlightedText));
	case COLOR_BTNFACE: return ToColorRef(face);
	case COLOR_BTNSHADOW: return dark ? RGB(0x10, 0x10, 0x10) : RGB(160, 160, 160);
	case COLOR_BTNHIGHLIGHT: return dark ? RGB(0x50, 0x50, 0x50) : RGB(255, 255, 255);
	case COLOR_3DDKSHADOW: return dark ? 0 : RGB(105, 105, 105);
	case COLOR_3DLIGHT: return dark ? RGB(0x38, 0x38, 0x38) : RGB(227, 227, 227);
	case COLOR_GRAYTEXT: return ToColorRef(p.color(QPalette::Disabled, QPalette::Text));
	case COLOR_WINDOWFRAME: return dark ? RGB(0x6A, 0x6A, 0x6A) : RGB(100, 100, 100);
	case COLOR_SCROLLBAR: return dark ? RGB(0x2B, 0x2B, 0x2B) : RGB(200, 200, 200);
	case COLOR_INFOTEXT: return ToColorRef(p.color(QPalette::ToolTipText));
	case COLOR_INFOBK: return ToColorRef(p.color(QPalette::ToolTipBase));
	default: return 0;
	}
}
HBRUSH GetSysColorBrush(int index)
{
	static std::map<int, HBRUSH> brushes;
	HBRUSH &brush = brushes[index];
	if(!brush)
		brush = Stock(BrushObject{});
	brush->color = GetSysColor(index);
	return brush;
}

////////////////////////////////////////////////////////////////////////////////
// Rectangles

BOOL IntersectRect(RECT *out, const RECT *a, const RECT *b)
{
	const RECT r{std::max(a->left, b->left), std::max(a->top, b->top), std::min(a->right, b->right), std::min(a->bottom, b->bottom)};
	*out = IsRectEmpty(&r) ? RECT{} : r;
	return !IsRectEmpty(out);
}
BOOL UnionRect(RECT *out, const RECT *a, const RECT *b)
{
	if(IsRectEmpty(a)) *out = IsRectEmpty(b) ? RECT{} : *b;
	else if(IsRectEmpty(b)) *out = *a;
	else *out = {std::min(a->left, b->left), std::min(a->top, b->top), std::max(a->right, b->right), std::max(a->bottom, b->bottom)};
	return !IsRectEmpty(out);
}
// The result has to be a rectangle again, so b only counts if it covers a completely in one direction
BOOL SubtractRect(RECT *out, const RECT *a, const RECT *b)
{
	RECT r = *a, common;
	if(IntersectRect(&common, a, b))
	{
		if(common.top == r.top && common.bottom == r.bottom)
		{
			if(common.left == r.left) r.left = common.right;
			else if(common.right == r.right) r.right = common.left;
		} else if(common.left == r.left && common.right == r.right)
		{
			if(common.top == r.top) r.top = common.bottom;
			else if(common.bottom == r.bottom) r.bottom = common.top;
		}
	}
	*out = IsRectEmpty(&r) ? RECT{} : r;
	return !IsRectEmpty(out);
}

////////////////////////////////////////////////////////////////////////////////
// Lists of icons

struct HIMAGELIST__ { int cx = 0, cy = 0; std::vector<QImage> images; };

// Controls keep using the handle of a list, even when the program has deleted it
static std::set<HIMAGELIST> &g_imageLists = *new std::set<HIMAGELIST>;
CImageList::~CImageList() { DeleteImageList(); }
BOOL CImageList::Create(int cx, int cy, UINT, int, int) { DeleteImageList(); g_imageLists.insert(m_hImageList = new HIMAGELIST__{cx, cy, {}}); return TRUE; }
BOOL CImageList::DeleteImageList() { g_imageLists.erase(m_hImageList); delete std::exchange(m_hImageList, nullptr); return TRUE; }
static int AddImages(HIMAGELIST list, const QImage &source)
{
	const int first = static_cast<int>(list->images.size());
	for(int x = 0; x + list->cx <= source.width(); x += list->cx)
		list->images.push_back(source.copy(x, 0, list->cx, list->cy));
	return first;
}
int CImageList::Add(CBitmap *image, COLORREF mask)
{
	QImage source = ToImage(*image)->convertToFormat(QImage::Format_ARGB32);
	bool hasAlpha = false;
	for(int y = 0; y < source.height() && !hasAlpha; y++)
	{
		const auto line = reinterpret_cast<const QRgb *>(source.constScanLine(y));
		hasAlpha = std::any_of(line, line + source.width(), [](QRgb c) { return qAlpha(c) != 255; });
	}
	for(int y = 0; y < source.height() && !hasAlpha; y++)
	{
		const auto line = reinterpret_cast<QRgb *>(source.scanLine(y));
		std::replace(line, line + source.width(), Rgb(mask), QRgb(0));
	}
	return AddImages(m_hImageList, source);
}
int CImageList::Add(CBitmap *image, CBitmap *) { return AddImages(m_hImageList, *ToImage(*image)); }
int CImageList::Add(HICON icon) { m_hImageList->images.push_back(static_cast<QImage *>(icon->image.get())->scaled(m_hImageList->cx, m_hImageList->cy, Qt::KeepAspectRatio, Qt::SmoothTransformation)); return GetImageCount() - 1; }
BOOL CImageList::SetImageCount(UINT count)
{
	if(!m_hImageList)
		return FALSE;
	m_hImageList->images.resize(count);
	return TRUE;
}
int CImageList::GetImageCount() const { return m_hImageList ? static_cast<int>(m_hImageList->images.size()) : 0; }
BOOL CImageList::GetImageInfo(int index, IMAGEINFO *info) const
{
	if(index < 0 || index >= GetImageCount())
		return FALSE;
	*info = {nullptr, nullptr, {0, 0, m_hImageList->cx, m_hImageList->cy}};
	return TRUE;
}
BOOL CImageList::Draw(CDC *dc, int index, POINT pt, UINT)
{
	if(index < 0 || index >= GetImageCount())
		return FALSE;
	const QImage &image = m_hImageList->images[static_cast<size_t>(index)];
	Painter painter{dc->m_hDC, {QPoint{pt.x, pt.y}, image.size()}};
	painter.p.drawImage(pt.x, pt.y, image);
	return TRUE;
}
QImage ImageOf(HIMAGELIST list, int index) { return g_imageLists.contains(list) && index >= 0 && static_cast<size_t>(index) < list->images.size() ? list->images[static_cast<size_t>(index)] : QImage{}; }
BOOL ImageList_RemoveAll(HIMAGELIST list) { if(list) list->images.clear(); return TRUE; }
BOOL ImageList_SetIconSize(HIMAGELIST list, int cx, int cy) { if(list) *list = {cx, cy, {}}; return TRUE; }

////////////////////////////////////////////////////////////////////////////////
// GDI+

IStream *SHCreateMemStream(const unsigned char *data, UINT size) { return new IStream{{data, data + size}}; }
HRESULT CreateStreamOnHGlobal(HGLOBAL memory, BOOL deleteOnRelease, IStream **stream)
{
	*stream = SHCreateMemStream(static_cast<const unsigned char *>(GlobalLock(memory)), static_cast<UINT>(GlobalSize(memory)));
	GlobalUnlock(memory);
	if(deleteOnRelease)
		GlobalFree(memory);
	return S_OK;
}

namespace Gdiplus
{
static QImage *Picture(const Image &image) { return static_cast<QImage *>(image.m_image.get()); }
UINT Image::GetWidth() const { return m_image ? static_cast<UINT>(Picture(*this)->width()) : 0; }
UINT Image::GetHeight() const { return m_image ? static_cast<UINT>(Picture(*this)->height()) : 0; }
static std::shared_ptr<void> Decode(const IStream &stream)
{
	const QImage image = QImage::fromData(stream.data.data(), static_cast<int>(stream.data.size()));
	return image.isNull() ? nullptr : std::make_shared<QImage>(image.convertToFormat(QImage::Format_ARGB32));
}
Bitmap::Bitmap(IStream *stream, BOOL) { m_image = Decode(*stream); }
Bitmap::Bitmap(int width, int height, int)
{
	auto image = std::make_shared<QImage>(width, height, QImage::Format_ARGB32);
	image->fill(0);
	m_image = image;
}
Metafile::Metafile(IStream *stream) { m_image = Decode(*stream); }
Status Bitmap::LockBits(const Rect *, UINT, int format, BitmapData *data)
{
	QImage &image = *Picture(*this);
	*data = {GetWidth(), GetHeight(), static_cast<INT>(image.bytesPerLine()), format, image.bits(), 0};
	return Ok;
}
Status Bitmap::UnlockBits(BitmapData *) { return Ok; }

Graphics::Graphics(HDC dc) { m_painter = std::make_shared<QPainter>(dc->target); }
Graphics *Graphics::FromImage(Image *image)
{
	DeviceContext dc;
	dc.target = Picture(*image);
	return new Graphics{&dc};
}
static QPainter &P(const std::shared_ptr<void> &painter) { return *static_cast<QPainter *>(painter.get()); }
void Graphics::SetSmoothingMode(SmoothingMode mode) { P(m_painter).setRenderHint(QPainter::Antialiasing, mode == SmoothingModeHighQuality); }
void Graphics::SetInterpolationMode(InterpolationMode mode) { P(m_painter).setRenderHint(QPainter::SmoothPixmapTransform, mode != InterpolationModeNearestNeighbor); }
Status Graphics::Clear(const Color &color)
{
	QPainter &p = P(m_painter);
	p.setCompositionMode(QPainter::CompositionMode_Source);
	p.fillRect(p.viewport(), QColor::fromRgba(color.value));
	p.setCompositionMode(QPainter::CompositionMode_SourceOver);
	return Ok;
}
Status Graphics::DrawImage(Image *image, int x, int y) { return DrawImage(image, x, y, static_cast<int>(image->GetWidth()), static_cast<int>(image->GetHeight())); }
static QPen ToQPen(const Pen &pen)
{
	QPen p{QColor::fromRgba(pen.m_color), pen.m_width, Qt::SolidLine, Qt::FlatCap, pen.m_join == LineJoinBevel ? Qt::BevelJoin : Qt::MiterJoin};
	if(!pen.m_dashes.empty())
		p.setDashPattern(QList<qreal>{pen.m_dashes.begin(), pen.m_dashes.end()});
	return p;
}
Status Graphics::DrawLine(const Pen *pen, REAL x1, REAL y1, REAL x2, REAL y2)
{
	P(m_painter).setPen(ToQPen(*pen));
	P(m_painter).drawLine(QPointF{x1, y1}, QPointF{x2, y2});
	return Ok;
}
Status Graphics::DrawLines(const Pen *pen, const PointF *points, INT count)
{
	QPolygonF line;
	for(INT i = 0; i < count; i++)
		line << QPointF{points[i].X, points[i].Y};
	P(m_painter).setPen(ToQPen(*pen));
	P(m_painter).drawPolyline(line);
	return Ok;
}
Status Graphics::DrawRectangle(const Pen *pen, REAL x, REAL y, REAL w, REAL h)
{
	P(m_painter).setPen(ToQPen(*pen));
	P(m_painter).setBrush(Qt::NoBrush);
	P(m_painter).drawRect(QRectF{x, y, w, h});
	return Ok;
}
Status Graphics::FillRectangle(const SolidBrush *brush, int x, int y, int w, int h)
{
	P(m_painter).fillRect(QRect{x, y, w, h}, QColor::fromRgba(brush->m_color));
	return Ok;
}
Status Graphics::DrawImage(Image *image, int x, int y, int w, int h) { P(m_painter).drawImage(QRect{x, y, w, h}, *Picture(*image)); return Ok; }
Status Graphics::DrawImage(Image *image, const Rect &d, int x, int y, int w, int h, Unit) { P(m_painter).drawImage(QRect{d.X, d.Y, d.Width, d.Height}, *Picture(*image), QRect{x, y, w, h}); return Ok; }
}  // namespace Gdiplus
