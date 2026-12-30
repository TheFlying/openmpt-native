// The part of GDI+ that OpenMPT uses, on top of QPainter and QImage.
#pragma once
#include "win32.h"

struct IStream { std::vector<unsigned char> data; void Release() { delete this; } };
IStream *SHCreateMemStream(const unsigned char *data, UINT size);
HRESULT CreateStreamOnHGlobal(HGLOBAL memory, BOOL deleteOnRelease, IStream **stream);
template <typename T>
class CComPtr
{
public:
	CComPtr() = default;
	CComPtr(CComPtr &&other) : m_p{std::exchange(other.m_p, nullptr)} {}
	~CComPtr() { if(m_p) m_p->Release(); }
	void Attach(T *p) { m_p = p; }
	T **operator&() { return &m_p; }
	operator T *() const { return m_p; }
private:
	T *m_p = nullptr;
};
#include <vector>

namespace Gdiplus
{
using ARGB = DWORD;
using REAL = float;
enum Status { Ok, GenericError };
enum PixelOffsetMode { PixelOffsetModeHighQuality = 2, PixelOffsetModeHalf = 4 };
enum SmoothingMode { SmoothingModeHighQuality = 2, SmoothingModeNone = 3 };
enum InterpolationMode { InterpolationModeHighQuality = 2, InterpolationModeNearestNeighbor = 5, InterpolationModeHighQualityBicubic = 7 };
enum Unit { UnitPixel = 2 };
enum ImageLockMode { ImageLockModeRead = 1 };
struct Color { Color() = default; Color(BYTE a, BYTE r, BYTE g, BYTE b) : value{(DWORD(a) << 24) | (DWORD(r) << 16) | (DWORD(g) << 8) | b} {} Color(BYTE r, BYTE g, BYTE b) : value{0xFF000000u | (DWORD(r) << 16) | (DWORD(g) << 8) | b} {} DWORD value = 0xFF000000u; };
struct Point { INT X = 0, Y = 0; };
struct PointF { REAL X = 0, Y = 0; };
enum LineJoin { LineJoinMiter = 0, LineJoinBevel = 1 };
class Pen
{
public:
	explicit Pen(const Color &color, REAL width = 1) : m_color{color.value}, m_width{width} {}
	void SetColor(const Color &color) { m_color = color.value; }
	void SetLineJoin(LineJoin join) { m_join = join; }
	void SetDashPattern(const REAL *dashes, INT count) { m_dashes.assign(dashes, dashes + count); }
	ARGB m_color;
	REAL m_width;
	LineJoin m_join = LineJoinMiter;
	std::vector<REAL> m_dashes;
};
class SolidBrush { public: explicit SolidBrush(const Color &color) : m_color{color.value} {} ARGB m_color; };
struct Size { INT Width = 0, Height = 0; };
struct Rect { Rect(Point p, Size s) : X{p.X}, Y{p.Y}, Width{s.Width}, Height{s.Height} {} Rect(int x, int y, int w, int h) : X{x}, Y{y}, Width{w}, Height{h} {} INT X, Y, Width, Height; };
struct BitmapData { UINT Width, Height; INT Stride, PixelFormat; void *Scan0; UINT_PTR Reserved; };
class Image
{
public:
	virtual ~Image() = default;
	UINT GetWidth() const;
	UINT GetHeight() const;
	Status GetLastStatus() const { return m_image ? Ok : GenericError; }
	std::shared_ptr<void> m_image;
};
class Bitmap : public Image
{
public:
	Bitmap(IStream *stream, BOOL);
	Bitmap(int width, int height, int format);
	Status LockBits(const Rect *rect, UINT flags, int format, BitmapData *data);
	Status UnlockBits(BitmapData *data);
};
class Metafile : public Image { public: explicit Metafile(IStream *stream); };
class Graphics
{
public:
	explicit Graphics(HDC dc);
	static Graphics *FromImage(Image *image);
	void SetPixelOffsetMode(PixelOffsetMode) {}
	void SetSmoothingMode(SmoothingMode mode);
	void SetInterpolationMode(InterpolationMode mode);
	Status Clear(const Color &color);
	Status DrawLine(const Pen *pen, REAL x1, REAL y1, REAL x2, REAL y2);
	Status DrawLines(const Pen *pen, const PointF *points, INT count);
	Status DrawRectangle(const Pen *pen, REAL x, REAL y, REAL w, REAL h);
	Status FillRectangle(const SolidBrush *brush, int x, int y, int w, int h);
	Status DrawImage(Image *image, int x, int y);
	Status DrawImage(Image *image, int x, int y, int w, int h);
	Status DrawImage(Image *image, const Rect &dest, int x, int y, int w, int h, Unit unit);
private:
	std::shared_ptr<void> m_painter;
};
struct GdiplusStartupInput { };
inline Status GdiplusStartup(ULONG_PTR *, const GdiplusStartupInput *, void *) { return Ok; }
inline void GdiplusShutdown(ULONG_PTR) {}
}  // namespace Gdiplus
#define PixelFormat32bppARGB 0x26200A
