// The part of the MFC class library that OpenMPT's own user interface code
// needs, implemented natively on top of Qt. See win32.h.
#pragma once

#include "win32.h"

#include <ctime>
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#define _MFC_VER 0x0E00
#define _CSTRING_DISABLE_NARROW_WIDE_CONVERSION

[[noreturn]] void AfxNotImplemented(const char *what);
void AfxAssertFailed(const char *expr, const char *file, int line);
#ifdef _DEBUG
#define ASSERT(f) ((f) ? (void)0 : AfxAssertFailed(#f, __FILE__, __LINE__))
#define VERIFY(f) ASSERT(f)
#else
#define ASSERT(f) ((void)0)
#define VERIFY(f) ((void)(f))
#endif
#define ASSERT_VALID(p) ((void)0)
#define TRACE(...) ((void)0)

////////////////////////////////////////////////////////////////////////////////
// Strings

template <typename char_t>
class CStringT
{
public:
	using XCHAR = char_t;
	using PCXSTR = const char_t *;
	using PXSTR = char_t *;

	CStringT() = default;
	CStringT(std::nullptr_t) {}
	CStringT(const char_t *s) { if(s) m_str = s; }
	CStringT(const char_t *s, int length) : m_str(s, static_cast<size_t>(length)) {}
	CStringT(char_t c, int repeat = 1) : m_str(static_cast<size_t>(repeat), c) {}
	CStringT &operator=(const char_t *s) { m_str = s ? std::basic_string<char_t>{s} : std::basic_string<char_t>{}; return *this; }

	bool IsEmpty() const { return m_str.empty(); }
	void Empty() { m_str.clear(); }
	int GetLength() const { return static_cast<int>(m_str.size()); }
	const char_t *GetString() const { return m_str.c_str(); }
	operator const char_t *() const { return m_str.c_str(); }
	char_t GetAt(int i) const { return m_str[static_cast<size_t>(i)]; }
	char_t operator[](int i) const { return m_str[static_cast<size_t>(i)]; }
	void SetString(const char_t *s) { m_str = s ? s : m_str.c_str() + m_str.size(); }
	void SetAt(int i, char_t c) { m_str[static_cast<size_t>(i)] = c; }

	void Append(const char_t *s) { m_str += s; }
	void Append(const char_t *s, int length) { m_str.append(s, static_cast<size_t>(length)); }
	void AppendChar(char_t c) { m_str += c; }
	void Preallocate(int size) { m_str.reserve(static_cast<size_t>(size)); }
	CStringT &operator+=(const CStringT &s) { m_str += s.m_str; return *this; }
	CStringT &operator+=(const char_t *s) { m_str += s; return *this; }
	CStringT &operator+=(char_t c) { m_str += c; return *this; }
	friend CStringT operator+(CStringT a, const CStringT &b) { a += b; return a; }
	friend CStringT operator+(CStringT a, const char_t *b) { a += b; return a; }
	friend CStringT operator+(const char_t *a, const CStringT &b) { return CStringT{a} + b; }
	friend CStringT operator+(CStringT a, char_t b) { a += b; return a; }
	friend CStringT operator+(char_t a, const CStringT &b) { return CStringT(a) + b; }
	friend bool operator==(const CStringT &a, const CStringT &b) { return a.m_str == b.m_str; }
	friend bool operator==(const CStringT &a, const char_t *b) { return a.m_str == b; }
	friend bool operator!=(const CStringT &a, const CStringT &b) { return a.m_str != b.m_str; }
	friend bool operator!=(const CStringT &a, const char_t *b) { return a.m_str != b; }
	friend bool operator<(const CStringT &a, const CStringT &b) { return a.m_str < b.m_str; }

	CStringT Left(int n) const { return FromStd(m_str.substr(0, Clamp(n))); }
	CStringT Right(int n) const { return FromStd(m_str.substr(m_str.size() - Clamp(n))); }
	CStringT Mid(int first) const { return FromStd(m_str.substr(Clamp(first))); }
	CStringT Mid(int first, int n) const { return FromStd(m_str.substr(Clamp(first), static_cast<size_t>(std::max(n, 0)))); }
	void Truncate(int n) { m_str.resize(Clamp(n)); }
	int Delete(int first, int n = 1) { if(first < GetLength()) m_str.erase(static_cast<size_t>(first), static_cast<size_t>(n)); return GetLength(); }
	int Insert(int pos, const char_t *s) { m_str.insert(Clamp(pos), s); return GetLength(); }
	int Insert(int pos, char_t c) { m_str.insert(Clamp(pos), 1, c); return GetLength(); }

	int Find(char_t c, int start = 0) const { return Index(m_str.find(c, static_cast<size_t>(start))); }
	int Find(const char_t *s, int start = 0) const { return Index(m_str.find(s, static_cast<size_t>(start))); }
	int ReverseFind(char_t c) const { return Index(m_str.rfind(c)); }
	int FindOneOf(const char_t *s) const { return Index(m_str.find_first_of(s)); }
	int Replace(char_t from, char_t to) { int n = 0; for(auto &c : m_str) if(c == from) { c = to; n++; } return n; }
	int Replace(const char_t *from, const char_t *to)
	{
		const std::basic_string<char_t> f{from}, t{to ? to : std::basic_string<char_t>{}.c_str()};
		int n = 0;
		if(!f.empty())
			for(size_t pos = 0; (pos = m_str.find(f, pos)) != m_str.npos; pos += t.size(), n++)
				m_str.replace(pos, f.size(), t);
		return n;
	}
	int Remove(char_t c) { return static_cast<int>(std::erase(m_str, c)); }
	int Compare(const char_t *s) const { return m_str.compare(s); }
	int CompareNoCase(const char_t *s) const { CStringT a{*this}, b{s}; return a.MakeLower().m_str.compare(b.MakeLower().m_str); }
	CStringT &MakeLower();
	CStringT &MakeUpper();
	CStringT &Trim() { TrimRight(); return TrimLeft(); }
	CStringT &TrimLeft() { size_t n = 0; while(n < m_str.size() && IsSpace(m_str[n])) n++; m_str.erase(0, n); return *this; }
	CStringT &TrimRight() { while(!m_str.empty() && IsSpace(m_str.back())) m_str.pop_back(); return *this; }
	CStringT Tokenize(const char_t *separators, int &start) const
	{
		if(start < 0) return {};
		const size_t first = m_str.find_first_not_of(separators, static_cast<size_t>(start));
		if(first == m_str.npos) { start = -1; return {}; }
		const size_t last = std::min(m_str.find_first_of(separators, first), m_str.size());
		start = static_cast<int>(std::min(last + 1, m_str.size()));
		return FromStd(m_str.substr(first, last - first));
	}

	char_t *GetBuffer() { return m_str.data(); }
	char_t *GetBuffer(int size) { if(static_cast<size_t>(size) > m_str.size()) m_str.resize(static_cast<size_t>(size)); return m_str.data(); }
	char_t *GetBufferSetLength(int size) { m_str.resize(static_cast<size_t>(size)); return m_str.data(); }
	int GetAllocLength() const { return static_cast<int>(m_str.capacity()); }
	void ReleaseBuffer(int size = -1) { m_str.resize(size < 0 ? std::char_traits<char_t>::length(m_str.c_str()) : static_cast<size_t>(size)); }
	void ReleaseBufferSetLength(int size) { m_str.resize(static_cast<size_t>(size)); }

	void Format(const char_t *format, ...);
	void AppendFormat(const char_t *format, ...);
	BOOL LoadString(UINT id);
	BSTR AllocSysString() const requires std::is_same_v<char_t, wchar_t> { return ::wcsdup(m_str.c_str()); }

private:
	static CStringT FromStd(std::basic_string<char_t> s) { CStringT r; r.m_str = std::move(s); return r; }
	static int Index(size_t pos) { return pos == std::basic_string<char_t>::npos ? -1 : static_cast<int>(pos); }
	static bool IsSpace(char_t c) { return c == ' ' || (c >= 9 && c <= 13); }
	size_t Clamp(int n) const { return std::min(static_cast<size_t>(std::max(n, 0)), m_str.size()); }

	std::basic_string<char_t> m_str;
};

using CString = CStringT<wchar_t>;
using CStringW = CStringT<wchar_t>;
using CStringA = CStringT<char>;

////////////////////////////////////////////////////////////////////////////////
// Geometry

class CSize : public SIZE
{
public:
	CSize() : SIZE{0, 0} {}
	CSize(int x, int y) : SIZE{x, y} {}
	CSize(SIZE s) : SIZE{s} {}
	CSize(POINT p) : SIZE{p.x, p.y} {}
	void SetSize(int x, int y) { cx = x; cy = y; }
	bool operator==(SIZE s) const { return cx == s.cx && cy == s.cy; }
	bool operator!=(SIZE s) const { return !(*this == s); }
	CSize operator+(SIZE s) const { return {cx + s.cx, cy + s.cy}; }
	CSize operator-(SIZE s) const { return {cx - s.cx, cy - s.cy}; }
	CSize operator-() const { return {-cx, -cy}; }
};

class CPoint : public POINT
{
public:
	CPoint() : POINT{0, 0} {}
	CPoint(int px, int py) : POINT{px, py} {}
	CPoint(POINT p) : POINT{p} {}
	CPoint(SIZE s) : POINT{s.cx, s.cy} {}
	explicit CPoint(LPARAM lp) : POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)} {}
	void SetPoint(int px, int py) { x = px; y = py; }
	void Offset(int dx, int dy) { x += dx; y += dy; }
	void Offset(POINT p) { x += p.x; y += p.y; }
	bool operator==(POINT p) const { return x == p.x && y == p.y; }
	bool operator!=(POINT p) const { return !(*this == p); }
	CPoint operator+(SIZE s) const { return {x + s.cx, y + s.cy}; }
	CPoint operator+(POINT p) const { return {x + p.x, y + p.y}; }
	CPoint operator-(SIZE s) const { return {x - s.cx, y - s.cy}; }
	CSize operator-(POINT p) const { return {x - p.x, y - p.y}; }
	CPoint &operator+=(POINT p) { x += p.x; y += p.y; return *this; }
	CPoint &operator-=(POINT p) { x -= p.x; y -= p.y; return *this; }
};

class CRect : public RECT
{
public:
	CRect() : RECT{0, 0, 0, 0} {}
	CRect(int l, int t, int r, int b) : RECT{l, t, r, b} {}
	CRect(const RECT &r) : RECT{r} {}
	CRect(const RECT *r) : RECT{*r} {}
	CRect(POINT p, SIZE s) : RECT{p.x, p.y, p.x + s.cx, p.y + s.cy} {}
	CRect(POINT a, POINT b) : RECT{a.x, a.y, b.x, b.y} {}
	operator RECT *() { return this; }
	operator const RECT *() const { return this; }
	int Width() const { return right - left; }
	int Height() const { return bottom - top; }
	CSize Size() const { return {Width(), Height()}; }
	CPoint TopLeft() const { return {left, top}; }
	CPoint BottomRight() const { return {right, bottom}; }
	CPoint &BottomRight() { return *reinterpret_cast<CPoint *>(&right); }
	CPoint CenterPoint() const { return {(left + right) / 2, (top + bottom) / 2}; }
	BOOL IsRectEmpty() const { return ::IsRectEmpty(this); }
	BOOL IsRectNull() const { return !left && !top && !right && !bottom; }
	BOOL PtInRect(POINT p) const { return ::PtInRect(this, p); }
	void SetRect(int l, int t, int r, int b) { left = l; top = t; right = r; bottom = b; }
	void SetRectEmpty() { SetRect(0, 0, 0, 0); }
	void InflateRect(int dx, int dy) { ::InflateRect(this, dx, dy); }
	void InflateRect(int l, int t, int r, int b) { left -= l; top -= t; right += r; bottom += b; }
	void DeflateRect(int dx, int dy) { ::InflateRect(this, -dx, -dy); }
	void DeflateRect(int l, int t, int r, int b) { left += l; top += t; right -= r; bottom -= b; }
	void OffsetRect(int dx, int dy) { ::OffsetRect(this, dx, dy); }
	void OffsetRect(POINT p) { ::OffsetRect(this, p.x, p.y); }
	void OffsetRect(SIZE s) { ::OffsetRect(this, s.cx, s.cy); }
	void MoveToX(int x) { right += x - left; left = x; }
	void MoveToY(int y) { bottom += y - top; top = y; }
	void MoveToXY(int x, int y) { MoveToX(x); MoveToY(y); }
	void NormalizeRect() { if(left > right) std::swap(left, right); if(top > bottom) std::swap(top, bottom); }
	CRect &operator&=(const RECT &r) { ::IntersectRect(this, this, &r); return *this; }
	CRect &operator|=(const RECT &r) { ::UnionRect(this, this, &r); return *this; }
	CRect operator&(const RECT &r) const { CRect c{*this}; c &= r; return c; }
	CRect operator|(const RECT &r) const { CRect c{*this}; c |= r; return c; }
	BOOL IntersectRect(const RECT *a, const RECT *b) { return ::IntersectRect(this, a, b); }
	BOOL UnionRect(const RECT *a, const RECT *b) { return ::UnionRect(this, a, b); }
	bool operator==(const RECT &r) const { return left == r.left && top == r.top && right == r.right && bottom == r.bottom; }
	bool operator!=(const RECT &r) const { return !(*this == r); }
	CRect operator+(POINT p) const { CRect r{*this}; r.OffsetRect(p); return r; }
	CRect operator-(POINT p) const { CRect r{*this}; r.OffsetRect(-p.x, -p.y); return r; }
};

////////////////////////////////////////////////////////////////////////////////
// Run-time class information

class CObject;
struct CRuntimeClass
{
	const char *m_lpszClassName;
	CObject *(*m_pfnCreateObject)();
	const CRuntimeClass *m_pBaseClass;
	CObject *CreateObject() const { return m_pfnCreateObject ? m_pfnCreateObject() : nullptr; }
	BOOL IsDerivedFrom(const CRuntimeClass *base) const
	{
		for(auto c = this; c; c = c->m_pBaseClass)
			if(c == base) return TRUE;
		return FALSE;
	}
};

#define RUNTIME_CLASS(class_name) (const_cast<CRuntimeClass *>(&class_name::class##class_name))
#define DECLARE_DYNAMIC(class_name) \
public: \
	static const CRuntimeClass class##class_name; \
	CRuntimeClass *GetRuntimeClass() const override;
#define DECLARE_DYNCREATE(class_name) DECLARE_DYNAMIC(class_name) static CObject *CreateObject();
#define DECLARE_SERIAL(class_name) DECLARE_DYNCREATE(class_name)
#define IMPLEMENT_RUNTIMECLASS_(class_name, base, create) \
	const CRuntimeClass class_name::class##class_name{#class_name, create, RUNTIME_CLASS(base)}; \
	CRuntimeClass *class_name::GetRuntimeClass() const { return RUNTIME_CLASS(class_name); }
#define IMPLEMENT_DYNAMIC(class_name, base) IMPLEMENT_RUNTIMECLASS_(class_name, base, nullptr)
#define IMPLEMENT_DYNCREATE(class_name, base) \
	CObject *class_name::CreateObject() { return new class_name; } \
	IMPLEMENT_RUNTIMECLASS_(class_name, base, &class_name::CreateObject)
#define IMPLEMENT_SERIAL(class_name, base, schema) IMPLEMENT_DYNCREATE(class_name, base)

class CDumpContext { };
class CArchive { public: BOOL IsStoring() const { return FALSE; } };

class CTime
{
public:
	explicit CTime(time_t t) : m_time{t} {}
	explicit CTime(const FILETIME &t) : m_time{static_cast<time_t>(((static_cast<uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 10000000 - 11644473600ull)} {}
	static CTime GetCurrentTime() { return CTime{::time(nullptr)}; }
	CString Format(LPCTSTR format) const
	{
		wchar_t text[256];
		tm local{};
		::localtime_r(&m_time, &local);
		return CString{text, static_cast<int>(::wcsftime(text, 256, format, &local))};
	}
private:
	time_t m_time;
};
class CObject
{
public:
	static const CRuntimeClass classCObject;
	virtual CRuntimeClass *GetRuntimeClass() const { return const_cast<CRuntimeClass *>(&classCObject); }
	virtual ~CObject() = default;
	CObject() = default;
	CObject(const CObject &) = delete;
	CObject &operator=(const CObject &) = delete;
	BOOL IsKindOf(const CRuntimeClass *c) const { return GetRuntimeClass()->IsDerivedFrom(c); }
	virtual void Serialize(CArchive &) {}
	virtual void AssertValid() const {}
	virtual void Dump(CDumpContext &) const {}
};
#define DYNAMIC_DOWNCAST(class_name, object) (dynamic_cast<class_name *>(object))
#define STATIC_DOWNCAST(class_name, object) (static_cast<class_name *>(object))

class CException : public CObject { public: virtual int ReportError(UINT = 0, UINT = 0) { return 0; } void Delete() { delete this; } };
class CMemoryException : public CException { };
class CUserException : public CException { };
class CFileException : public CException { };
[[noreturn]] void AfxThrowMemoryException();
#define TRY try
#define CATCH_ALL(e) catch(CException *e)
#define END_CATCH_ALL

////////////////////////////////////////////////////////////////////////////////
// Message maps

class CCmdTarget;
class CCmdUI;
class CWnd;
class CDC;
class CMenu;
class CScrollBar;
class ControlHost;

// What has to be passed to a handler of WM_COMMAND, WM_NOTIFY and command updates
struct AFX_CMDINFO
{
	UINT id = 0;
	int code = 0;
	NMHDR *notify = nullptr;
	LRESULT result = 0;
	CCmdUI *cmdUI = nullptr;
};

struct AFX_MSGMAP_ENTRY
{
	enum Kind { Message, Command, UpdateUI, Notify, Reflect };
	Kind kind;
	UINT message;      // Message: the window message
	int code;          // Command, Notify: notification code
	UINT id, lastID;   // Command, Notify, UpdateUI: control or menu item
	// Returns false if other handlers should be tried
	bool (*handler)(CCmdTarget *target, WPARAM wParam, LPARAM lParam, LRESULT &result);
};

struct AFX_MSGMAP
{
	const AFX_MSGMAP *(*baseMap)();
	std::vector<AFX_MSGMAP_ENTRY> entries;
};

#define DECLARE_MESSAGE_MAP() \
protected: \
	static const AFX_MSGMAP *GetThisMessageMap(); \
	const AFX_MSGMAP *GetMessageMap() const override;

#define BEGIN_MESSAGE_MAP(theClass, baseClass) \
	const AFX_MSGMAP *theClass::GetMessageMap() const { return GetThisMessageMap(); } \
	const AFX_MSGMAP *theClass::GetThisMessageMap() \
	{ \
		using ThisClass = theClass; \
		static const AFX_MSGMAP map{&baseClass::GetThisMessageMap, {

#define END_MESSAGE_MAP() \
		}}; \
		return &map; \
	}

#define AFX_ENTRY_(kind, message, code, id, lastID, ...) \
	AFX_MSGMAP_ENTRY{AFX_MSGMAP_ENTRY::kind, static_cast<UINT>(message), static_cast<int>(code), static_cast<UINT>(id), static_cast<UINT>(lastID), \
		[]([[maybe_unused]] CCmdTarget *target, [[maybe_unused]] WPARAM w, [[maybe_unused]] LPARAM l, [[maybe_unused]] LRESULT &result) -> bool { \
			[[maybe_unused]] auto self = static_cast<ThisClass *>(target); __VA_ARGS__ return true; }},
#define AFX_WM_(message, ...) AFX_ENTRY_(Message, message, 0, 0, 0, __VA_ARGS__)
#define AFX_CMD_ (reinterpret_cast<AFX_CMDINFO *>(l))
#define AFX_PT_ (CPoint{l})

template <typename T, typename Tbase>
inline LRESULT AfxCallMessage(T *self, LRESULT (Tbase::*func)(WPARAM, LPARAM), WPARAM w, LPARAM l) { return (self->*func)(w, l); }
#define ON_MESSAGE(message, func) AFX_WM_(message, result = AfxCallMessage(self, func, w, l);)
#define ON_REGISTERED_MESSAGE(message, func) ON_MESSAGE(message, func)
// Selects the overload without parameters
template <typename T>
inline void AfxCallCommand(T *self, void (T::*func)()) { (self->*func)(); }
template <typename T, typename Tbase, typename Tret>
	requires (std::is_base_of_v<Tbase, T> && !(std::is_same_v<Tbase, T> && std::is_void_v<Tret>))
inline void AfxCallCommand(T *self, Tret (Tbase::*func)()) { (self->*func)(); }
#define ON_CONTROL(code, id, func) AFX_ENTRY_(Command, 0, code, id, id, AfxCallCommand(self, func);)
#define ON_COMMAND(id, func) ON_CONTROL(0, id, func)
#define ON_COMMAND_RANGE(first, last, func) AFX_ENTRY_(Command, 0, 0, first, last, (self->*(func))(AFX_CMD_->id);)
#define ON_CONTROL_RANGE(code, first, last, func) AFX_ENTRY_(Command, 0, code, first, last, (self->*(func))(AFX_CMD_->id);)
#define ON_COMMAND_EX(first, func) AFX_ENTRY_(Command, 0, 0, first, first, return (self->*(func))(AFX_CMD_->id) != FALSE;)
#define ON_UPDATE_COMMAND_UI(id, func) AFX_ENTRY_(UpdateUI, 0, 0, id, id, (self->*(func))(AFX_CMD_->cmdUI);)
#define ON_UPDATE_COMMAND_UI_RANGE(id, last, func) AFX_ENTRY_(UpdateUI, 0, 0, id, last, (self->*(func))(AFX_CMD_->cmdUI);)
#define ON_NOTIFY(code, id, func) AFX_ENTRY_(Notify, 0, code, id, id, (self->*(func))(AFX_CMD_->notify, &AFX_CMD_->result);)
#define ON_NOTIFY_RANGE(code, first, last, func) AFX_ENTRY_(Notify, 0, code, first, last, (self->*(func))(AFX_CMD_->id, AFX_CMD_->notify, &AFX_CMD_->result);)
#define ON_NOTIFY_EX(code, first, func) AFX_ENTRY_(Notify, 0, code, first, first, return (self->*(func))(AFX_CMD_->id, AFX_CMD_->notify, &AFX_CMD_->result) != FALSE;)
#define ON_NOTIFY_EX_RANGE(code, first, last, func) AFX_ENTRY_(Notify, 0, code, first, last, return (self->*(func))(AFX_CMD_->id, AFX_CMD_->notify, &AFX_CMD_->result) != FALSE;)
#define ON_WM_DRAWITEM() AFX_ENTRY_(Message, WM_DRAWITEM, 0, 0, 0, self->OnDrawItem(static_cast<int>(w), reinterpret_cast<LPDRAWITEMSTRUCT>(l));)
#define ON_CLBN_CHKCHANGE(id, func) ON_CONTROL(CLBN_CHKCHANGE, id, func)
#define ON_WM_CTLCOLOR_REFLECT() AFX_ENTRY_(Message, WM_CTLCOLOR_REFLECT, 0, 0, 0, result = reinterpret_cast<LRESULT>(self->CtlColor(reinterpret_cast<CDC *>(w), static_cast<UINT>(l)));)
#define ON_NOTIFY_REFLECT(code, func) AFX_ENTRY_(Reflect, 0, code, 0, 0, (self->*static_cast<void (std::remove_pointer_t<decltype(self)>::*)(NMHDR *, LRESULT *)>(func))(AFX_CMD_->notify, &AFX_CMD_->result);)
#define ON_CBN_SETFOCUS(id, func) ON_CONTROL(CBN_SETFOCUS, id, func)
#define ON_CBN_SELENDCANCEL(id, func) ON_CONTROL(CBN_SELENDCANCEL, id, func)
#define ON_EN_CHANGE(id, func) ON_CONTROL(EN_CHANGE, id, func)
#define ON_EN_UPDATE(id, func) ON_CONTROL(EN_UPDATE, id, func)
#define ON_EN_SETFOCUS(id, func) ON_CONTROL(EN_SETFOCUS, id, func)
#define ON_EN_KILLFOCUS(id, func) ON_CONTROL(EN_KILLFOCUS, id, func)
#define ON_BN_CLICKED(id, func) ON_CONTROL(BN_CLICKED, id, func)
#define ON_CBN_SELCHANGE(id, func) ON_CONTROL(CBN_SELCHANGE, id, func)
#define ON_CBN_SELENDOK(id, func) ON_CONTROL(CBN_SELENDOK, id, func)
#define ON_CBN_EDITCHANGE(id, func) ON_CONTROL(CBN_EDITCHANGE, id, func)
#define ON_CBN_DROPDOWN(id, func) ON_CONTROL(CBN_DROPDOWN, id, func)
#define ON_LBN_SELCHANGE(id, func) ON_CONTROL(LBN_SELCHANGE, id, func)
#define ON_LBN_DBLCLK(id, func) ON_CONTROL(LBN_DBLCLK, id, func)

#define ON_WM_CREATE() AFX_WM_(WM_CREATE, result = self->OnCreate(reinterpret_cast<LPCREATESTRUCT>(l));)
#define ON_WM_DESTROY() AFX_WM_(WM_DESTROY, self->OnDestroy();)
#define ON_WM_CLOSE() AFX_WM_(WM_CLOSE, self->OnClose();)
#define ON_WM_MOVE() AFX_WM_(WM_MOVE, self->OnMove(static_cast<int>(static_cast<short>(LOWORD(l))), static_cast<int>(static_cast<short>(HIWORD(l))));)
#define ON_WM_SIZE() AFX_WM_(WM_SIZE, self->OnSize(static_cast<UINT>(w), LOWORD(l), HIWORD(l));)
#define ON_WM_PAINT() AFX_WM_(WM_PAINT, self->OnPaint();)
#define ON_WM_ERASEBKGND() AFX_WM_(WM_ERASEBKGND, result = self->OnEraseBkgnd(CDC::FromHandle(reinterpret_cast<HDC>(w)));)
#define ON_WM_TIMER() AFX_WM_(WM_TIMER, self->OnTimer(static_cast<UINT_PTR>(w));)
#define ON_WM_SETFOCUS() AFX_WM_(WM_SETFOCUS, self->OnSetFocus(CWnd::FromHandle(reinterpret_cast<HWND>(w)));)
#define ON_WM_KILLFOCUS() AFX_WM_(WM_KILLFOCUS, self->OnKillFocus(CWnd::FromHandle(reinterpret_cast<HWND>(w)));)
#define ON_WM_SHOWWINDOW() AFX_WM_(WM_SHOWWINDOW, self->OnShowWindow(static_cast<BOOL>(w), static_cast<UINT>(l));)
#define ON_WM_ACTIVATE() AFX_WM_(WM_ACTIVATE, self->OnActivate(LOWORD(w), CWnd::FromHandle(reinterpret_cast<HWND>(l)), HIWORD(w));)
#define ON_WM_ACTIVATEAPP() AFX_WM_(WM_ACTIVATEAPP, self->OnActivateApp(static_cast<BOOL>(w), static_cast<DWORD>(l));)
#define ON_WM_CHAR() AFX_WM_(WM_CHAR, self->OnChar(static_cast<UINT>(w), LOWORD(l), HIWORD(l));)
#define ON_WM_KEYDOWN() AFX_WM_(WM_KEYDOWN, self->OnKeyDown(static_cast<UINT>(w), LOWORD(l), HIWORD(l));)
#define ON_WM_KEYUP() AFX_WM_(WM_KEYUP, self->OnKeyUp(static_cast<UINT>(w), LOWORD(l), HIWORD(l));)
#define ON_WM_GETDLGCODE() AFX_WM_(WM_GETDLGCODE, result = self->OnGetDlgCode();)
#define ON_WM_MOUSEMOVE() AFX_WM_(WM_MOUSEMOVE, self->OnMouseMove(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_LBUTTONDOWN() AFX_WM_(WM_LBUTTONDOWN, self->OnLButtonDown(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_LBUTTONUP() AFX_WM_(WM_LBUTTONUP, self->OnLButtonUp(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_LBUTTONDBLCLK() AFX_WM_(WM_LBUTTONDBLCLK, self->OnLButtonDblClk(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_RBUTTONDOWN() AFX_WM_(WM_RBUTTONDOWN, self->OnRButtonDown(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_RBUTTONUP() AFX_WM_(WM_RBUTTONUP, self->OnRButtonUp(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_RBUTTONDBLCLK() AFX_WM_(WM_RBUTTONDBLCLK, self->OnRButtonDblClk(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_MBUTTONDOWN() AFX_WM_(WM_MBUTTONDOWN, self->OnMButtonDown(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_MBUTTONUP() AFX_WM_(WM_MBUTTONUP, self->OnMButtonUp(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_XBUTTONUP() AFX_WM_(WM_XBUTTONUP, self->OnXButtonUp(LOWORD(w), HIWORD(w), AFX_PT_);)
#define ON_WM_MOUSEWHEEL() AFX_WM_(WM_MOUSEWHEEL, result = self->OnMouseWheel(LOWORD(w), static_cast<short>(HIWORD(w)), AFX_PT_);)
#define ON_WM_MOUSEHWHEEL() AFX_WM_(WM_MOUSEHWHEEL, self->OnMouseHWheel(LOWORD(w), static_cast<short>(HIWORD(w)), AFX_PT_);)
#define ON_WM_MOUSELEAVE() AFX_WM_(WM_MOUSELEAVE, self->OnMouseLeave();)
#define ON_WM_CONTEXTMENU() AFX_WM_(WM_CONTEXTMENU, self->OnContextMenu(CWnd::FromHandle(reinterpret_cast<HWND>(w)), AFX_PT_);)
#define ON_WM_SETCURSOR() AFX_WM_(WM_SETCURSOR, result = self->OnSetCursor(CWnd::FromHandle(reinterpret_cast<HWND>(w)), LOWORD(l), HIWORD(l));)
#define ON_WM_HSCROLL() AFX_WM_(WM_HSCROLL, self->OnHScroll(LOWORD(w), HIWORD(w), reinterpret_cast<CScrollBar *>(CWnd::FromHandle(reinterpret_cast<HWND>(l))));)
#define ON_WM_VSCROLL() AFX_WM_(WM_VSCROLL, self->OnVScroll(LOWORD(w), HIWORD(w), reinterpret_cast<CScrollBar *>(CWnd::FromHandle(reinterpret_cast<HWND>(l))));)
#define ON_WM_SYSCOMMAND() AFX_WM_(WM_SYSCOMMAND, self->OnSysCommand(static_cast<UINT>(w), l);)
#define ON_WM_QUERYENDSESSION() AFX_WM_(WM_QUERYENDSESSION, result = self->OnQueryEndSession();)
#define ON_WM_DEVICECHANGE() AFX_WM_(WM_DEVICECHANGE, result = self->OnDeviceChange(static_cast<UINT>(w), static_cast<DWORD_PTR>(l));)
#define ON_WM_INITMENU() AFX_WM_(WM_INITMENU, self->OnInitMenu(CMenu::FromHandle(reinterpret_cast<HMENU>(w)));)
#define ON_WM_MENUSELECT() AFX_WM_(WM_MENUSELECT, self->OnMenuSelect(LOWORD(w), HIWORD(w), reinterpret_cast<HMENU>(l));)
#define ON_WM_DROPFILES() AFX_WM_(WM_DROPFILES, self->OnDropFiles(reinterpret_cast<HDROP>(w));)
#define ON_WM_MDIACTIVATE() AFX_WM_(WM_MDIACTIVATE, self->OnMDIActivate(self->m_hWnd == reinterpret_cast<HWND>(l), CWnd::FromHandle(reinterpret_cast<HWND>(l)), CWnd::FromHandle(reinterpret_cast<HWND>(w)));)
#define ON_WM_GETMINMAXINFO() AFX_WM_(WM_GETMINMAXINFO, self->OnGetMinMaxInfo(reinterpret_cast<MINMAXINFO *>(l));)
#define ON_WM_NCACTIVATE() AFX_WM_(WM_NCACTIVATE, result = self->OnNcActivate(static_cast<BOOL>(w));)
#define ON_WM_NCPAINT() AFX_WM_(WM_NCPAINT, self->OnNcPaint();)
#define ON_WM_NCHITTEST() AFX_WM_(WM_NCHITTEST, result = self->OnNcHitTest(AFX_PT_);)
#define ON_WM_NCCALCSIZE() AFX_WM_(WM_NCCALCSIZE, self->OnNcCalcSize(static_cast<BOOL>(w), reinterpret_cast<NCCALCSIZE_PARAMS *>(l));)
#define ON_WM_NCMOUSEMOVE() AFX_WM_(WM_NCMOUSEMOVE, self->OnNcMouseMove(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_NCLBUTTONDOWN() AFX_WM_(WM_NCLBUTTONDOWN, self->OnNcLButtonDown(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_NCLBUTTONUP() AFX_WM_(WM_NCLBUTTONUP, self->OnNcLButtonUp(static_cast<UINT>(w), AFX_PT_);)
#define ON_WM_NCLBUTTONDBLCLK() AFX_WM_(WM_NCLBUTTONDBLCLK, self->OnNcLButtonDblClk(static_cast<UINT>(w), AFX_PT_);)

struct AFX_CMDHANDLERINFO { CCmdTarget *pTarget; };
#define CN_COMMAND 0
#define CN_UPDATE_COMMAND_UI (-1)

class CCmdTarget : public CObject
{
public:
	virtual BOOL OnCmdMsg(UINT id, int code, void *extra, AFX_CMDHANDLERINFO *info);
	virtual HRESULT get_accName(VARIANT, BSTR *) { return S_FALSE; }
	virtual HRESULT get_accValue(VARIANT, BSTR *) { return S_FALSE; }
	virtual HRESULT get_accDescription(VARIANT, BSTR *) { return S_FALSE; }
	void EnableActiveAccessibility() {}
	void BeginWaitCursor();
	void EndWaitCursor();
	void RestoreWaitCursor() {}
	void EnableAutomation() {}

protected:
	static const AFX_MSGMAP *GetThisMessageMap();
	virtual const AFX_MSGMAP *GetMessageMap() const;
public:
	bool FindHandler(AFX_MSGMAP_ENTRY::Kind kind, UINT message, int code, UINT id, WPARAM w, LPARAM l, LRESULT &result, bool call = true);
};

class CWaitCursor { public: CWaitCursor(); ~CWaitCursor(); void Restore() {} };

class CCmdUI
{
public:
	virtual ~CCmdUI() = default;
	UINT m_nID = 0, m_nIndex = 0;
	CMenu *m_pMenu = nullptr;
	CWnd *m_pOther = nullptr;
	virtual void Enable(BOOL = TRUE) {}
	virtual void SetCheck(int = 1) {}
	virtual void SetRadio(BOOL on = TRUE) { SetCheck(on); }
	virtual void SetText(LPCTSTR) {}
	void ContinueRouting() {}
};

////////////////////////////////////////////////////////////////////////////////
// GDI

class CGdiObject : public CObject
{
public:
	~CGdiObject() override { DeleteObject(); }
	HGDIOBJ m_hObject = nullptr;
	BOOL Attach(HGDIOBJ object) { DeleteObject(); m_hObject = object; return object != nullptr; }
	HGDIOBJ Detach() { return std::exchange(m_hObject, nullptr); }
	HGDIOBJ GetSafeHandle() const { return this ? m_hObject : nullptr; }
	BOOL DeleteObject() { return m_hObject ? ::DeleteObject(Detach()) : FALSE; }
	BOOL CreateStockObject(int index) { return Attach(::GetStockObject(index)); }
	int GetObject(int size, void *out) const { return ::GetObject(m_hObject, size, out); }
};

class CPen : public CGdiObject
{
public:
	CPen() = default;
	CPen(int style, int width, COLORREF color) { CreatePen(style, width, color); }
	BOOL CreatePen(int style, int width, COLORREF color) { return Attach(::CreatePen(style, width, color)); }
	operator HPEN() const { return static_cast<HPEN>(m_hObject); }
};
class CBrush : public CGdiObject
{
public:
	CBrush() = default;
	explicit CBrush(COLORREF color) { CreateSolidBrush(color); }
	BOOL CreateSolidBrush(COLORREF color) { return Attach((::CreateSolidBrush(color))); }
	operator HBRUSH() const { return static_cast<HBRUSH>(m_hObject); }
	static CBrush *FromHandle(HBRUSH brush);
};
class CFont : public CGdiObject
{
public:
	BOOL CreateFontIndirect(const LOGFONT *font) { return Attach((::CreateFontIndirect(font))); }
	BOOL CreateFont(int height, int width, int escapement, int orientation, int weight, BYTE italic, BYTE underline, BYTE strikeOut, BYTE charSet, BYTE outPrecision, BYTE clipPrecision, BYTE quality, BYTE pitch, LPCTSTR name);
	BOOL CreatePointFont(int size, LPCTSTR name, CDC *dc = nullptr);
	int GetLogFont(LOGFONT *font) const { return GetObject(sizeof(LOGFONT), font); }
	operator HFONT() const { return static_cast<HFONT>(m_hObject); }
	static CFont *FromHandle(HFONT font);
};
class CBitmap : public CGdiObject
{
public:
	BOOL CreateCompatibleBitmap(CDC *dc, int width, int height);
	BOOL CreateBitmap(int width, int height, UINT planes, UINT bitsPerPixel, const void *bits);
	BOOL LoadBitmap(UINT id);
	int GetBitmap(BITMAP *out) const { return GetObject(sizeof(BITMAP), out); }
	operator HBITMAP() const { return static_cast<HBITMAP>(m_hObject); }
};
class CRgn : public CGdiObject
{
public:
	BOOL CreateRectRgn(int l, int t, int r, int b) { return Attach((::CreateRectRgn(l, t, r, b))); }
	operator HRGN() const { return static_cast<HRGN>(m_hObject); }
};

class CDC : public CObject
{
public:
	~CDC() override { if(m_owned) DeleteDC(); }
	HDC m_hDC = nullptr;
	operator HDC() const { return m_hDC; }
	HDC GetSafeHdc() const { return m_hDC; }
	static CDC *FromHandle(HDC dc);
	static CBrush *GetHalftoneBrush();
	BOOL Attach(HDC dc) { m_hDC = dc; return TRUE; }
	HDC Detach() { return std::exchange(m_hDC, nullptr); }
	BOOL CreateCompatibleDC(CDC *dc) { m_owned = true; m_hDC = ::CreateCompatibleDC(dc ? dc->m_hDC : nullptr); return TRUE; }
	BOOL DeleteDC() { m_owned = false; return m_hDC ? ::DeleteDC(Detach()) : FALSE; }
	virtual BOOL IsPrinting() const { return FALSE; }

	CPen *SelectObject(CPen *o) { return Select(o); }
	CBrush *SelectObject(CBrush *o) { return Select(o); }
	CFont *SelectObject(CFont *o) { return Select(o); }
	CBitmap *SelectObject(CBitmap *o) { return Select(o); }
	CGdiObject *SelectObject(CGdiObject *o) { return Select(o); }
	HGDIOBJ SelectObject(const CGdiObject &o) { return ::SelectObject(m_hDC, o.m_hObject); }
	HGDIOBJ SelectObject(HGDIOBJ o) { return ::SelectObject(m_hDC, o); }
	CGdiObject *SelectStockObject(int index);
	int SaveDC() { return ::SaveDC(m_hDC); }
	BOOL RestoreDC(int state) { return ::RestoreDC(m_hDC, state); }
	COLORREF SetTextColor(COLORREF c) { return ::SetTextColor(m_hDC, c); }
	COLORREF SetBkColor(COLORREF c) { return ::SetBkColor(m_hDC, c); }
	int SetBkMode(int mode) { return ::SetBkMode(m_hDC, mode); }
	COLORREF SetDCBrushColor(COLORREF c) { return ::SetDCBrushColor(m_hDC, c); }
	COLORREF SetDCPenColor(COLORREF c) { return ::SetDCPenColor(m_hDC, c); }
	UINT SetTextAlign(UINT align) { return ::SetTextAlign(m_hDC, align); }
	int GetDeviceCaps(int index) const { return ::GetDeviceCaps(m_hDC, index); }
	int GetClipBox(RECT *rect) const { return ::GetClipBox(m_hDC, rect); }
	BOOL RectVisible(const RECT *rect) const { return ::RectVisible(m_hDC, rect); }
	int IntersectClipRect(const RECT *r) { return ::IntersectClipRect(m_hDC, r->left, r->top, r->right, r->bottom); }
	int ExcludeClipRect(const RECT *r) { return ::ExcludeClipRect(m_hDC, r->left, r->top, r->right, r->bottom); }
	int SelectClipRgn(CRgn *r) { return ::SelectClipRgn(m_hDC, r ? static_cast<HRGN>(*r) : nullptr); }

	BOOL MoveTo(int x, int y) { return ::MoveToEx(m_hDC, x, y, nullptr); }
	BOOL MoveTo(POINT p) { return MoveTo(p.x, p.y); }
	BOOL LineTo(int x, int y) { return ::LineTo(m_hDC, x, y); }
	BOOL LineTo(POINT p) { return LineTo(p.x, p.y); }
	BOOL Polyline(const POINT *p, int n) { return ::Polyline(m_hDC, p, n); }
	BOOL Polygon(const POINT *p, int n) { return ::Polygon(m_hDC, p, n); }
	BOOL Rectangle(const RECT *r) { return ::Rectangle(m_hDC, r->left, r->top, r->right, r->bottom); }
	BOOL Rectangle(int l, int t, int r, int b) { return ::Rectangle(m_hDC, l, t, r, b); }
	BOOL Ellipse(const RECT *r) { return ::Ellipse(m_hDC, r->left, r->top, r->right, r->bottom); }
	BOOL Ellipse(int l, int t, int r, int b) { return ::Ellipse(m_hDC, l, t, r, b); }
	COLORREF SetPixel(int x, int y, COLORREF c) { return ::SetPixel(m_hDC, x, y, c); }
	void FillRect(const RECT *r, CBrush *brush) { ::FillRect(m_hDC, r, *brush); }
	void FrameRect(const RECT *r, CBrush *brush) { ::FrameRect(m_hDC, r, *brush); }
	void InvertRect(const RECT *r) { ::InvertRect(m_hDC, r); }
	void FillSolidRect(const RECT *r, COLORREF color);
	void FillSolidRect(int x, int y, int w, int h, COLORREF color) { const RECT r{x, y, x + w, y + h}; FillSolidRect(&r, color); }
	void Draw3dRect(const RECT *r, COLORREF topLeft, COLORREF bottomRight);
	void Draw3dRect(int x, int y, int cx, int cy, COLORREF topLeft, COLORREF bottomRight) { const RECT r{x, y, x + cx, y + cy}; Draw3dRect(&r, topLeft, bottomRight); }
	BOOL PatBlt(int x, int y, int w, int h, DWORD rop) { return ::PatBlt(m_hDC, x, y, w, h, rop); }
	void DrawFocusRect(const RECT *r) { ::DrawFocusRect(m_hDC, r); }
	BOOL DrawEdge(RECT *r, UINT edge, UINT flags) { return ::DrawEdge(m_hDC, r, edge, flags); }
	BOOL BitBlt(int x, int y, int w, int h, CDC *src, int sx, int sy, DWORD rop) { return ::BitBlt(m_hDC, x, y, w, h, src ? src->m_hDC : nullptr, sx, sy, rop); }
	BOOL TransparentBlt(int x, int y, int w, int h, CDC *src, int sx, int sy, int sw, int sh, UINT color) { return ::TransparentBlt(m_hDC, x, y, w, h, src->m_hDC, sx, sy, sw, sh, color); }
	BOOL StretchBlt(int x, int y, int w, int h, CDC *src, int sx, int sy, int sw, int sh, DWORD rop) { return ::StretchBlt(m_hDC, x, y, w, h, src->m_hDC, sx, sy, sw, sh, rop); }
	int DrawText(LPCTSTR s, int n, RECT *r, UINT format) { return ::DrawText(m_hDC, s, n, r, format); }
	int DrawText(const CString &s, RECT *r, UINT format) { return ::DrawText(m_hDC, s, s.GetLength(), r, format); }
	BOOL TextOut(int x, int y, LPCTSTR s, int n) { return ::TextOut(m_hDC, x, y, s, n); }
	BOOL TextOut(int x, int y, const CString &s) { return ::TextOut(m_hDC, x, y, s, s.GetLength()); }
	CSize GetTextExtent(LPCTSTR s, int n) const { CSize size; ::GetTextExtentPoint32(m_hDC, s, n, &size); return size; }
	CSize GetTextExtent(const CString &s) const { return GetTextExtent(s, s.GetLength()); }
	BOOL GetTextMetrics(TEXTMETRIC *m) const { return ::GetTextMetrics(m_hDC, m); }

protected:
	template <typename T>
	T *Select(T *object);
	bool m_owned = false;
};
struct CPrintInfo { };

class CPaintDC : public CDC { public: explicit CPaintDC(CWnd *wnd); ~CPaintDC() override; PAINTSTRUCT m_ps{}; private: CWnd *m_wnd; };
class CClientDC : public CDC { public: explicit CClientDC(CWnd *wnd); ~CClientDC() override; private: HWND m_hWnd; };
class CWindowDC : public CDC { public: explicit CWindowDC(CWnd *wnd); ~CWindowDC() override; private: HWND m_hWnd; };

struct IMAGEINFO { HBITMAP hbmImage, hbmMask; RECT rcImage; };
class CImageList : public CObject
{
public:
	~CImageList() override;
	HIMAGELIST m_hImageList = nullptr;
	operator HIMAGELIST() const { return m_hImageList; }
	HIMAGELIST GetSafeHandle() const { return m_hImageList; }
	BOOL Create(int cx, int cy, UINT flags, int initial, int grow);
	BOOL DeleteImageList();
	int Add(CBitmap *image, CBitmap *mask);
	int Add(CBitmap *image, COLORREF mask);
	int Add(HICON icon);
	int GetImageCount() const;
	BOOL SetImageCount(UINT count);
	BOOL GetImageInfo(int index, IMAGEINFO *info) const;
	BOOL Draw(CDC *dc, int index, POINT pt, UINT style);
};

class CMenu : public CObject
{
public:
	~CMenu() override { if(m_owned) DestroyMenu(); }
	HMENU m_hMenu = nullptr;
	operator HMENU() const { return m_hMenu; }
	HMENU GetSafeHmenu() const { return m_hMenu; }
	static CMenu *FromHandle(HMENU menu);
	BOOL Attach(HMENU menu) { m_hMenu = menu; m_owned = true; return TRUE; }
	HMENU Detach() { m_owned = false; return std::exchange(m_hMenu, nullptr); }
	BOOL CreateMenu() { return Attach(::CreateMenu()); }
	BOOL CreatePopupMenu() { return Attach(::CreatePopupMenu()); }
	BOOL LoadMenu(UINT id);
	BOOL DestroyMenu() { return m_hMenu ? ::DestroyMenu(Detach()) : FALSE; }
	BOOL AppendMenu(UINT flags, UINT_PTR id = 0, LPCTSTR text = nullptr) { return ::AppendMenu(m_hMenu, flags, id, text); }
	BOOL InsertMenu(UINT pos, UINT flags, UINT_PTR id = 0, LPCTSTR text = nullptr) { return ::InsertMenu(m_hMenu, pos, flags, id, text); }
	BOOL ModifyMenu(UINT pos, UINT flags, UINT_PTR id = 0, LPCTSTR text = nullptr) { return ::ModifyMenu(m_hMenu, pos, flags, id, text); }
	BOOL RemoveMenu(UINT pos, UINT flags) { return ::RemoveMenu(m_hMenu, pos, flags); }
	BOOL DeleteMenu(UINT pos, UINT flags) { return ::DeleteMenu(m_hMenu, pos, flags); }
	UINT CheckMenuItem(UINT id, UINT flags) { return ::CheckMenuItem(m_hMenu, id, flags); }
	UINT EnableMenuItem(UINT id, UINT flags) { return static_cast<UINT>(::EnableMenuItem(m_hMenu, id, flags)); }
	int GetMenuItemCount() const { return ::GetMenuItemCount(m_hMenu); }
	UINT GetMenuItemID(int pos) const { return ::GetMenuItemID(m_hMenu, pos); }
	UINT GetMenuState(UINT id, UINT flags) const { return ::GetMenuState(m_hMenu, id, flags); }
	int GetMenuString(UINT id, CString &text, UINT flags) const;
	CMenu *GetSubMenu(int pos) const { return FromHandle(::GetSubMenu(m_hMenu, pos)); }
	BOOL TrackPopupMenu(UINT flags, int x, int y, CWnd *wnd, const RECT *rect = nullptr);
	BOOL TrackPopupMenuEx(UINT flags, int x, int y, CWnd *wnd, TPMPARAMS *) { return TrackPopupMenu(flags, x, y, wnd); }

private:
	bool m_owned = false;
};

using POSITION = struct POSITION__ *;

////////////////////////////////////////////////////////////////////////////////
// Windows

class CDocument;
class CFrameWnd;
class CView;
struct CCreateContext { CRuntimeClass *m_pNewViewClass = nullptr; CDocument *m_pCurrentDoc = nullptr; class CDocTemplate *m_pNewDocTemplate = nullptr; CView *m_pLastView = nullptr; CFrameWnd *m_pCurrentFrame = nullptr; };
class CDataExchange { public: BOOL m_bSaveAndValidate = FALSE; CWnd *m_pDlgWnd = nullptr; void Fail(); };

class CMFCDynamicLayout;
class CWnd : public CCmdTarget
{
public:
	static const CRuntimeClass classCWnd;
	CRuntimeClass *GetRuntimeClass() const override { return const_cast<CRuntimeClass *>(&classCWnd); }
	CWnd() = default;
	~CWnd() override;
	static const CWnd &wndTop, &wndBottom;

	HWND m_hWnd = nullptr;
	operator HWND() const { return m_hWnd; }
	HWND GetSafeHwnd() const { return this ? m_hWnd : nullptr; }
	static CWnd *FromHandle(HWND hwnd);
	static CWnd *FromHandlePermanent(HWND hwnd);

	virtual BOOL Create(LPCTSTR className, LPCTSTR name, DWORD style, const RECT &rect, CWnd *parent, UINT id, CCreateContext *context = nullptr);
	virtual BOOL CreateEx(DWORD exStyle, LPCTSTR className, LPCTSTR name, DWORD style, const RECT &rect, CWnd *parent, UINT id, LPVOID param = nullptr);
	virtual BOOL PreCreateWindow(CREATESTRUCT &) { return TRUE; }
	virtual BOOL DestroyWindow();
	virtual void PreSubclassWindow() {}
	virtual void PostNcDestroy() {}
	BOOL SubclassWindow(HWND hwnd);
	HWND UnsubclassWindow();
	BOOL SubclassDlgItem(UINT id, CWnd *parent) { return SubclassWindow(::GetDlgItem(parent->m_hWnd, static_cast<int>(id))); }

	DWORD GetStyle() const { return static_cast<DWORD>(::GetWindowLongPtr(m_hWnd, GWL_STYLE)); }
	DWORD GetExStyle() const { return static_cast<DWORD>(::GetWindowLongPtr(m_hWnd, GWL_EXSTYLE)); }
	BOOL ModifyStyle(DWORD remove, DWORD add, UINT flags = 0);
	BOOL ModifyStyleEx(DWORD remove, DWORD add, UINT flags = 0);
	int GetDlgCtrlID() const { return ::GetDlgCtrlID(m_hWnd); }
	CWnd *GetDlgItem(int id) const { return FromHandle(::GetDlgItem(m_hWnd, id)); }
	void GetDlgItem(int id, HWND *hwnd) const { *hwnd = ::GetDlgItem(m_hWnd, id); }
	CWnd *GetParent() const { return FromHandle(::GetParent(m_hWnd)); }
	CWnd *GetNextWindow(UINT flag = GW_HWNDNEXT) const { return GetWindow(flag); }
	CWnd *GetWindow(UINT flag) const { return FromHandle(::GetWindow(m_hWnd, flag)); }
	CWnd *GetTopWindow() const { return GetWindow(GW_CHILD); }
	CFrameWnd *GetParentFrame() const;
	CFrameWnd *GetTopLevelFrame() const;
	CWnd *GetTopLevelParent() const;
	BOOL IsChild(const CWnd *child) const { return ::IsChild(m_hWnd, child->m_hWnd); }

	int GetWindowText(TCHAR *buffer, int size) const { return ::GetWindowText(m_hWnd, buffer, size); }
	void GetWindowText(CString &str) const;
	int GetWindowTextLength() const;
	void SetWindowText(LPCTSTR text) { ::SetWindowText(m_hWnd, text); }
	void SetWindowText(const char *nativePath) { ::SetWindowText(m_hWnd, nativePath); }
	int GetDlgItemText(int id, CString &text) const;
	int GetDlgItemText(int id, TCHAR *buffer, int size) const { return ::GetWindowText(::GetDlgItem(m_hWnd, id), buffer, size); }
	void SetDlgItemText(int id, const char *nativePath) { ::SetWindowText(::GetDlgItem(m_hWnd, id), nativePath); }
	void SetDlgItemText(int id, LPCTSTR text) { ::SetWindowText(::GetDlgItem(m_hWnd, id), text); }
	void SetDlgItemInt(int id, UINT value, BOOL isSigned = TRUE);
	UINT GetDlgItemInt(int id, BOOL *translated = nullptr, BOOL isSigned = TRUE) const;
	void CheckDlgButton(int id, UINT check);
	UINT IsDlgButtonChecked(int id) const;
	void CheckRadioButton(int first, int last, int checked);
	int GetCheckedRadioButton(int first, int last) const;
	LRESULT SendDlgItemMessage(int id, UINT message, WPARAM w = 0, LPARAM l = 0) { return ::SendMessage(::GetDlgItem(m_hWnd, id), message, w, l); }

	LRESULT SendMessage(UINT message, WPARAM w = 0, LPARAM l = 0) const { return ::SendMessage(m_hWnd, message, w, l); }
	BOOL PostMessage(UINT message, WPARAM w = 0, LPARAM l = 0) const { return ::PostMessage(m_hWnd, message, w, l); }
	BOOL SendNotifyMessage(UINT message, WPARAM w = 0, LPARAM l = 0) { return ::SendNotifyMessage(m_hWnd, message, w, l); }
	BOOL OpenClipboard() { return ::OpenClipboard(m_hWnd); }
	void SendMessageToDescendants(UINT message, WPARAM w = 0, LPARAM l = 0, BOOL deep = TRUE, BOOL onlyPermanent = FALSE);

	BOOL ShowWindow(int cmd) { return ::ShowWindow(m_hWnd, cmd); }
	BOOL IsWindowVisible() const { return ::IsWindowVisible(m_hWnd); }
	BOOL IsWindowEnabled() const { return ::IsWindowEnabled(m_hWnd); }
	BOOL EnableWindow(BOOL enable = TRUE) { return ::EnableWindow(m_hWnd, enable); }
	BOOL IsIconic() const { return ::IsIconic(m_hWnd); }
	BOOL IsZoomed() const { return ::IsZoomed(m_hWnd); }
	CWnd *SetFocus() { return FromHandle(::SetFocus(m_hWnd)); }
	static CWnd *GetFocus() { return FromHandle(::GetFocus()); }
	static CWnd *GetCapture() { return FromHandle(::GetCapture()); }
	CWnd *SetCapture() { return FromHandle(::SetCapture(m_hWnd)); }
	static CWnd *GetActiveWindow() { return FromHandle(::GetActiveWindow()); }
	CWnd *SetActiveWindow();
	BOOL SetForegroundWindow();
	void BringWindowToTop();
	void GetClientRect(RECT *rect) const { ::GetClientRect(m_hWnd, rect); }
	void GetWindowRect(RECT *rect) const { ::GetWindowRect(m_hWnd, rect); }
	void ClientToScreen(POINT *pt) const { ::ClientToScreen(m_hWnd, pt); }
	void ClientToScreen(RECT *r) const { ::MapWindowPoints(m_hWnd, nullptr, reinterpret_cast<POINT *>(r), 2); }
	void ScreenToClient(POINT *pt) const { ::ScreenToClient(m_hWnd, pt); }
	void ScreenToClient(RECT *r) const { ::MapWindowPoints(nullptr, m_hWnd, reinterpret_cast<POINT *>(r), 2); }
	void MapWindowPoints(CWnd *to, RECT *r) const { ::MapWindowPoints(m_hWnd, to->GetSafeHwnd(), reinterpret_cast<POINT *>(r), 2); }
	void MapWindowPoints(CWnd *to, POINT *p, UINT n) const { ::MapWindowPoints(m_hWnd, to->GetSafeHwnd(), p, n); }
	BOOL SetWindowPos(const CWnd *after, int x, int y, int cx, int cy, UINT flags) { return ::SetWindowPos(m_hWnd, after ? after->m_hWnd : nullptr, x, y, cx, cy, flags); }
	void MoveWindow(int x, int y, int cx, int cy, BOOL repaint = TRUE) { ::MoveWindow(m_hWnd, x, y, cx, cy, repaint); }
	void MoveWindow(const RECT *r, BOOL repaint = TRUE) { MoveWindow(r->left, r->top, r->right - r->left, r->bottom - r->top, repaint); }
	BOOL GetWindowPlacement(WINDOWPLACEMENT *p) const { return ::GetWindowPlacement(m_hWnd, p); }
	BOOL SetWindowPlacement(const WINDOWPLACEMENT *p) { return ::SetWindowPlacement(m_hWnd, p); }
	void CenterWindow(CWnd *other = nullptr);

	void Invalidate(BOOL erase = TRUE) { ::InvalidateRect(m_hWnd, nullptr, erase); }
	void InvalidateRect(const RECT *rect, BOOL erase = TRUE) { ::InvalidateRect(m_hWnd, rect, erase); }
	void UpdateWindow() { ::UpdateWindow(m_hWnd); }
	BOOL GetUpdateRect(RECT *, BOOL = FALSE) { return FALSE; }  // Only asked for plugins in the bridge
	BOOL RedrawWindow(const RECT *rect = nullptr, CRgn * = nullptr, UINT = RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE) { InvalidateRect(rect); return TRUE; }
	void SetRedraw(BOOL redraw = TRUE);
	void ScrollWindow(int dx, int dy, const RECT *rect = nullptr, const RECT *clip = nullptr);
	CWnd *SetParent(CWnd *parent) { return FromHandle(::SetParent(m_hWnd, parent->GetSafeHwnd())); }
	CDC *GetWindowDC() { return CDC::FromHandle(::GetWindowDC(m_hWnd)); }
	CDC *GetDC() { return CDC::FromHandle(::GetDC(m_hWnd)); }
	int ReleaseDC(CDC *dc) { return ::ReleaseDC(m_hWnd, dc->m_hDC); }
	CDC *BeginPaint(PAINTSTRUCT *ps);
	void EndPaint(PAINTSTRUCT *ps);
	void NotifyWinEvent(DWORD event, LONG object, LONG child) { ::NotifyWinEvent(event, m_hWnd, object, child); }
	void SetFont(CFont *font, BOOL redraw = TRUE);
	CFont *GetFont() const;
	HICON SetIcon(HICON icon, BOOL big);

	UINT_PTR SetTimer(UINT_PTR id, UINT elapse, TIMERPROC proc = nullptr) { return ::SetTimer(m_hWnd, id, elapse, proc); }
	BOOL KillTimer(UINT_PTR id) { return ::KillTimer(m_hWnd, id); }
	CMenu *GetMenu() const;
	BOOL SetMenu(CMenu *menu);
	void DrawMenuBar() { ::DrawMenuBar(m_hWnd); }
	int MessageBox(LPCTSTR text, LPCTSTR caption = nullptr, UINT type = MB_OK) { return ::MessageBox(m_hWnd, text, caption, type); }
	void DragAcceptFiles(BOOL accept = TRUE);

	int GetScrollPos(int bar) const { return ::GetScrollPos(m_hWnd, bar); }
	int SetScrollPos(int bar, int pos, BOOL redraw = TRUE);
	void SetScrollRange(int bar, int min, int max, BOOL redraw = TRUE);
	void GetScrollRange(int bar, int *min, int *max) const;
	BOOL GetScrollInfo(int bar, SCROLLINFO *info, UINT mask = SIF_ALL);
	BOOL SetScrollInfo(int bar, SCROLLINFO *info, BOOL redraw = TRUE);
	int GetScrollLimit(int bar);
	void ShowScrollBar(UINT bar, BOOL show = TRUE);
	void EnableScrollBarCtrl(int bar, BOOL enable = TRUE) { ShowScrollBar(static_cast<UINT>(bar), enable); }
	virtual CScrollBar *GetScrollBarCtrl(int) const { return nullptr; }

	BOOL EnableToolTips(BOOL = TRUE) { return TRUE; }
	void CancelToolTips() {}
	virtual INT_PTR OnToolHitTest(CPoint, TOOLINFO *) const { return -1; }
	BOOL UpdateData(BOOL saveAndValidate = TRUE);
	virtual void ResizeDynamicLayout() {}
	CMFCDynamicLayout *GetDynamicLayout() { return nullptr; }
	void EnableDynamicLayout(BOOL = TRUE) {}
	void OnGetMinMaxInfo(MINMAXINFO *) { Default(); }
	void OnInitMenu(CMenu *) { Default(); }
	void OnMove(int, int) { Default(); }
	void OnMenuSelect(UINT, UINT, HMENU) { Default(); }
	virtual void DoDataExchange(CDataExchange *) {}
	virtual BOOL OnGesturePan(CPoint, CPoint) { return FALSE; }
	virtual BOOL OnGestureZoom(CPoint, long) { return FALSE; }
	BOOL SetGestureConfig(void *) { return TRUE; }

	virtual BOOL PreTranslateMessage(MSG *) { return FALSE; }
	virtual LRESULT WindowProc(UINT message, WPARAM wParam, LPARAM lParam);
	virtual LRESULT DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam);
	virtual BOOL OnCommand(WPARAM wParam, LPARAM lParam);
	virtual BOOL OnNotify(WPARAM wParam, LPARAM lParam, LRESULT *result);

	// Standard behaviour of the message handlers
	LRESULT Default();
	int OnCreate(LPCREATESTRUCT) { return static_cast<int>(Default()); }
	void OnDestroy() { Default(); }
	void OnClose() { Default(); }
	void OnSize(UINT, int, int) { Default(); }
	void OnPaint() { Default(); }
	BOOL OnEraseBkgnd(CDC *) { return Default() != 0; }
	void OnTimer(UINT_PTR) { Default(); }
	void OnSetFocus(CWnd *) { Default(); }
	void OnKillFocus(CWnd *) { Default(); }
	void OnShowWindow(BOOL, UINT) { Default(); }
	void OnActivate(UINT, CWnd *, BOOL) { Default(); }
	void OnActivateApp(BOOL, DWORD) { Default(); }
	void OnChar(UINT, UINT, UINT) { Default(); }
	void OnKeyDown(UINT, UINT, UINT) { Default(); }
	void OnKeyUp(UINT, UINT, UINT) { Default(); }
	UINT OnGetDlgCode() { return static_cast<UINT>(Default()); }
	void OnMouseMove(UINT, CPoint) { Default(); }
	void OnLButtonDown(UINT, CPoint) { Default(); }
	void OnLButtonUp(UINT, CPoint) { Default(); }
	void OnLButtonDblClk(UINT, CPoint) { Default(); }
	void OnRButtonDown(UINT, CPoint) { Default(); }
	void OnRButtonUp(UINT, CPoint) { Default(); }
	void OnRButtonDblClk(UINT, CPoint) { Default(); }
	void OnMButtonDown(UINT, CPoint) { Default(); }
	void OnMButtonUp(UINT, CPoint) { Default(); }
	void OnXButtonUp(UINT, UINT, CPoint) { Default(); }
	BOOL OnMouseWheel(UINT, short, CPoint) { return Default() != 0; }
	void OnMouseHWheel(UINT, short, CPoint) { Default(); }
	void OnMouseLeave() { Default(); }
	void OnContextMenu(CWnd *, CPoint) { Default(); }
	BOOL OnSetCursor(CWnd *, UINT, UINT) { return Default() != 0; }
	void OnHScroll(UINT, UINT, CScrollBar *) { Default(); }
	void OnVScroll(UINT, UINT, CScrollBar *) { Default(); }
	void OnDrawItem(int id, LPDRAWITEMSTRUCT item);
	void OnSysCommand(UINT, LPARAM) { Default(); }
	BOOL OnQueryEndSession() { return TRUE; }
	BOOL OnDeviceChange(UINT, DWORD_PTR) { return TRUE; }
	void OnDropFiles(HDROP) { Default(); }
	BOOL OnNcActivate(BOOL) { return TRUE; }
	void OnNcPaint() {}
	LRESULT OnNcHitTest(CPoint) { return HTCLIENT; }
	void OnNcCalcSize(BOOL, NCCALCSIZE_PARAMS *) {}
	void OnNcMouseMove(UINT, CPoint) {}
	void OnNcLButtonDown(UINT, CPoint) {}
	void OnNcLButtonUp(UINT, CPoint) {}
	void OnNcLButtonDblClk(UINT, CPoint) {}

protected:
	static const AFX_MSGMAP *GetThisMessageMap();
	const AFX_MSGMAP *GetMessageMap() const override;
};

////////////////////////////////////////////////////////////////////////////////
// Controls

class CStatic : public CWnd { public: HICON SetIcon(HICON icon); BOOL Create(LPCTSTR text, DWORD style, const RECT &rect, CWnd *parent, UINT id = 0xFFFF) { return CWnd::Create(L"Static", text, style, rect, parent, id); } };
class CButton : public CWnd
{
public:
	BOOL Create(LPCTSTR text, DWORD style, const RECT &rect, CWnd *parent, UINT id) { return CWnd::Create(L"Button", text, style, rect, parent, id); }
	int GetCheck() const;
	void SetCheck(int check);
	virtual void DrawItem(LPDRAWITEMSTRUCT) {}
	void SetButtonStyle(UINT, BOOL = TRUE) {}
};

class CEdit : public CWnd
{
public:
	BOOL Create(DWORD style, const RECT &rect, CWnd *parent, UINT id) { return CWnd::Create(L"Edit", nullptr, style, rect, parent, id); }
	void GetSel(int &start, int &end) const;
	void SetSel(int start, int end, BOOL noScroll = FALSE);
	void ReplaceSel(const TCHAR *text, BOOL canUndo = FALSE);
	UINT GetLimitText() const;
	void SetLimitText(UINT size);
	void LimitText(UINT size = 0) { SetLimitText(size); }
	BOOL SetReadOnly(BOOL readOnly = TRUE);
	void Clear() { ReplaceSel(L"", TRUE); }
	BOOL GetModify() const;
	void SetModify(BOOL modified = TRUE);
	int LineFromChar(int index = -1) const;
	int LineIndex(int line = -1) const;
	void SetMargins(UINT, UINT) {}
	BOOL FmtLines(BOOL) { return TRUE; }
	void SetCueBanner(LPCTSTR text, BOOL whenFocused = FALSE);
};

class CComboBox : public CWnd
{
public:
	BOOL Create(DWORD style, const RECT &rect, CWnd *parent, UINT id) { return CWnd::Create(L"ComboBox", nullptr, style, rect, parent, id); }
	int InitStorage(int, UINT) { return 0; }
	int AddString(LPCTSTR text);
	int InsertString(int index, LPCTSTR text);
	int DeleteString(UINT index);
	void ResetContent();
	int GetCount() const;
	int GetCurSel() const;
	int SetCurSel(int index);
	DWORD_PTR GetItemData(int index) const;
	void *GetItemDataPtr(int index) const { return reinterpret_cast<void *>(GetItemData(index)); }
	int SetItemDataPtr(int index, void *data) { return SetItemData(index, reinterpret_cast<DWORD_PTR>(data)); }
	int SetItemData(int index, DWORD_PTR data);
	void GetLBText(int index, CString &text) const;
	int FindString(int start, LPCTSTR text) const;
	int FindStringExact(int start, LPCTSTR text) const;
	int SetDroppedWidth(UINT) { return 0; }
	BOOL GetDroppedState() const;
	void Clear();  // Deletes the selected text
};

class CComboBoxEx : public CComboBox
{
public:
	int InsertItem(const COMBOBOXEXITEM *item);
	CImageList *SetImageList(CImageList *list);
};
class CListBox : public CWnd
{
public:
	int AddString(LPCTSTR text);
	void ResetContent();
	int GetCount() const;
	int GetCurSel() const;
	int SetCurSel(int index);
	int SetSel(int index, BOOL select = TRUE);
	int GetSel(int index) const;
	DWORD_PTR GetItemData(int index) const;
	int SetItemData(int index, DWORD_PTR data);
	void *GetItemDataPtr(int index) const { return reinterpret_cast<void *>(GetItemData(index)); }
	int SetItemDataPtr(int index, void *data) { return SetItemData(index, reinterpret_cast<DWORD_PTR>(data)); }
	int GetItemRect(int index, RECT *rect) const;
	int InsertString(int index, LPCTSTR text);
	int DeleteString(UINT index);
	int SelItemRange(BOOL select, int first, int last);
	int GetSelCount() const;
	int GetSelItems(int max, int *items) const;
	int SetItemHeight(int, UINT) { return 0; }
};
class CCheckListBox : public CListBox { public: void SetCheck(int index, int check); int GetCheck(int index) const; };

class CScrollBar : public CWnd
{
public:
	BOOL Create(DWORD style, const RECT &rect, CWnd *parent, UINT id) { return CWnd::Create(L"ScrollBar", nullptr, style, rect, parent, id); }
	int GetScrollPos() const { return CWnd::GetScrollPos(SB_CTL); }
	int SetScrollPos(int pos, BOOL redraw = TRUE) { return CWnd::SetScrollPos(SB_CTL, pos, redraw); }
	void SetScrollRange(int min, int max, BOOL redraw = TRUE) { CWnd::SetScrollRange(SB_CTL, min, max, redraw); }
	void GetScrollRange(int *min, int *max) const { CWnd::GetScrollRange(SB_CTL, min, max); }
	BOOL GetScrollInfo(SCROLLINFO *info, UINT mask = SIF_ALL) { return CWnd::GetScrollInfo(SB_CTL, info, mask); }
	BOOL SetScrollInfo(SCROLLINFO *info, BOOL redraw = TRUE) { return CWnd::SetScrollInfo(SB_CTL, info, redraw); }
};
class CSpinButtonCtrl : public CWnd
{
public:
	BOOL Create(DWORD style, const RECT &rect, CWnd *parent, UINT id) { return CWnd::Create(L"msctls_updown32", nullptr, style, rect, parent, id); }
	int GetPos() const; int GetPos32(BOOL *error = nullptr) const;
	int SetPos(int pos); int SetPos32(int pos);
	void SetRange(short low, short high); void SetRange32(int low, int high);
	void GetRange32(int &low, int &high) const; void GetRange(int &low, int &high) const { GetRange32(low, high); }
	BOOL SetAccel(int count, UDACCEL *accel);
	CWnd *SetBuddy(CWnd *buddy);
};
class CSliderCtrl : public CWnd
{
public:
	BOOL Create(DWORD style, const RECT &rect, CWnd *parent, UINT id) { return CWnd::Create(L"msctls_trackbar32", nullptr, style, rect, parent, id); }
	int GetPos() const;
	void SetPos(int pos);
	void SetRange(int min, int max, BOOL redraw = FALSE);
	void SetTicFreq(int freq);
	int SetPageSize(int size); int SetLineSize(int size);
};
class CProgressCtrl : public CWnd { public: void SetRange32(int low, int high); int SetPos(int pos); };
class CHotKeyCtrl : public CWnd { public: static CString GetKeyName(UINT vk, BOOL extended); };
class CToolTipCtrl : public CWnd
{
public:
	virtual BOOL Create(CWnd *parent, DWORD style = 0);
	BOOL AddTool(CWnd *wnd, LPCTSTR text = nullptr, const RECT *rect = nullptr, UINT_PTR id = 0);
	void SetMaxTipWidth(int) {}
	void Activate(BOOL) {}
	void Pop();
	void UpdateTipText(LPCTSTR text, CWnd *wnd, UINT_PTR id = 0);
	BOOL SendMessage(UINT message, WPARAM w = 0, LPARAM l = 0) { return static_cast<BOOL>(CWnd::SendMessage(message, w, l)); }
};
class CTabCtrl : public CWnd
{
public:
	virtual BOOL Create(DWORD style, const RECT &rect, CWnd *parent, UINT id);
	int GetItemCount() const;
	int GetCurSel() const;
	int SetCurSel(int index);
	BOOL GetItem(int index, TCITEM *item) const;
	LONG InsertItem(int index, TCITEM *item);
	BOOL DeleteItem(int index);
	BOOL DeleteAllItems();
	BOOL GetItemRect(int index, RECT *rect) const;
	CImageList *SetImageList(CImageList *list);
	void AdjustRect(BOOL larger, RECT *rect);
};
class CListCtrl : public CWnd
{
public:
	int InsertColumn(int index, LPCTSTR text, int format = 0, int width = -1, int subItem = -1);
	BOOL SetColumnWidth(int index, int width);
	int GetColumnWidth(int index) const;
	DWORD GetExtendedStyle() const;
	DWORD SetExtendedStyle(DWORD style);
	int GetItemCount() const;
	DWORD_PTR GetItemData(int index) const;
	BOOL SetItemData(int index, DWORD_PTR data);
	int InsertItem(int index, LPCTSTR text, int image = -1);
	BOOL SetItemText(int index, int subItem, LPCTSTR text);
	CString GetItemText(int index, int subItem) const;
	BOOL DeleteAllItems();
	POSITION GetFirstSelectedItemPosition() const;
	int GetNextItem(int item, int flags) const;
	int GetNextSelectedItem(POSITION &pos) const;
	int GetSelectionMark() const;
	int SetSelectionMark(int index);
	BOOL Create(DWORD style, const RECT &rect, CWnd *parent, UINT id);
	BOOL DeleteColumn(int index);
	int GetColumnCount() const;
	int InsertItem(const LVITEM *item);
	int InsertItem(int index, const char *nativePath);
	BOOL SetItemText(int index, int subItem, const char *nativePath);
	BOOL DeleteItem(int index);
	BOOL SetItemState(int index, UINT state, UINT mask);
	UINT GetItemState(int index, UINT mask) const;
	BOOL EnsureVisible(int index, BOOL partial);
	CEdit *EditLabel(int index);
	CEdit *GetEditControl() const;
	BOOL SetCheck(int index, BOOL check = TRUE);
	BOOL GetCheck(int index) const;
	BOOL SetItemCount(int) { return TRUE; }  // Only reserves memory
	COLORREF GetTextColor() const { return ::GetSysColor(COLOR_WINDOWTEXT); }
	COLORREF GetBkColor() const { return ::GetSysColor(COLOR_WINDOW); }
};
// Lists with groups. The macros of Windows return the same values.
int ListView_EnableGroupView(HWND hwnd, BOOL enable);
int ListView_InsertGroup(HWND hwnd, int index, const LVGROUP *group);
void ListView_RemoveAllGroups(HWND hwnd);
void ListView_SetGroupState(HWND hwnd, int id, UINT mask, UINT state);
class CMFCListCtrl : public CListCtrl
{
public:
	virtual COLORREF OnGetCellTextColor(int, int) { return GetTextColor(); }
	virtual COLORREF OnGetCellBkColor(int, int) { return GetBkColor(); }
};
class CTreeCtrl : public CWnd
{
public:
	virtual BOOL Create(DWORD style, const RECT &rect, CWnd *parent, UINT id);
	HTREEITEM InsertItem(UINT mask, LPCTSTR text, int image, int selectedImage, UINT state, UINT stateMask, LPARAM data, HTREEITEM parent, HTREEITEM after);
	HTREEITEM InsertItem(LPCTSTR text, int image, int selectedImage, HTREEITEM parent = TVI_ROOT, HTREEITEM after = TVI_LAST);
	HTREEITEM InsertItem(LPCTSTR text, HTREEITEM parent = TVI_ROOT, HTREEITEM after = TVI_LAST);
	BOOL DeleteItem(HTREEITEM item);
	BOOL DeleteAllItems();
	UINT GetCount() const;
	BOOL SetItem(HTREEITEM item, UINT mask, LPCTSTR text, int image, int selectedImage, UINT state, UINT stateMask, LPARAM data);
	BOOL SetItem(TVITEM *info); BOOL GetItem(TVITEM *info) const;
	BOOL SetItemText(HTREEITEM item, LPCTSTR text); CString GetItemText(HTREEITEM item) const;
	BOOL SetItemImage(HTREEITEM item, int image, int selectedImage); BOOL GetItemImage(HTREEITEM item, int &image, int &selectedImage) const;
	BOOL SetItemState(HTREEITEM item, UINT state, UINT mask); UINT GetItemState(HTREEITEM item, UINT mask) const;
	BOOL SetItemData(HTREEITEM item, DWORD_PTR data); DWORD_PTR GetItemData(HTREEITEM item) const;
	HTREEITEM GetNextItem(HTREEITEM item, UINT code) const;
	HTREEITEM GetRootItem() const { return GetNextItem(nullptr, TVGN_ROOT); }
	HTREEITEM GetChildItem(HTREEITEM item) const { return GetNextItem(item, TVGN_CHILD); }
	HTREEITEM GetParentItem(HTREEITEM item) const { return GetNextItem(item, TVGN_PARENT); }
	HTREEITEM GetNextSiblingItem(HTREEITEM item) const { return GetNextItem(item, TVGN_NEXT); }
	HTREEITEM GetPrevSiblingItem(HTREEITEM item) const { return GetNextItem(item, TVGN_PREVIOUS); }
	HTREEITEM GetNextVisibleItem(HTREEITEM item) const { return GetNextItem(item, TVGN_NEXTVISIBLE); }
	HTREEITEM GetPrevVisibleItem(HTREEITEM item) const { return GetNextItem(item, TVGN_PREVIOUSVISIBLE); }
	HTREEITEM GetFirstVisibleItem() const { return GetNextItem(nullptr, TVGN_FIRSTVISIBLE); }
	HTREEITEM GetSelectedItem() const { return GetNextItem(nullptr, TVGN_CARET); }
	HTREEITEM GetDropHilightItem() const { return GetNextItem(nullptr, TVGN_DROPHILITE); }
	BOOL ItemHasChildren(HTREEITEM item) const { return GetChildItem(item) != nullptr; }
	BOOL Select(HTREEITEM item, UINT code);
	BOOL SelectItem(HTREEITEM item) { return Select(item, TVGN_CARET); }
	BOOL SelectDropTarget(HTREEITEM item) { return Select(item, TVGN_DROPHILITE); }
	BOOL SelectSetFirstVisible(HTREEITEM item) { return Select(item, TVGN_FIRSTVISIBLE); }
	BOOL Expand(HTREEITEM item, UINT code);
	BOOL EnsureVisible(HTREEITEM item);
	BOOL GetItemRect(HTREEITEM item, RECT *rect, BOOL textOnly) const;
	HTREEITEM HitTest(CPoint pt, UINT *flags = nullptr) const;
	UINT GetVisibleCount() const;
	void SetIndent(UINT) {}  // OpenMPT only asks for the smallest one
	CImageList *SetImageList(CImageList *list, int type);
	CEdit *EditLabel(HTREEITEM item);
	CEdit *GetEditControl() const;
	BOOL EndEditLabelNow(BOOL cancel);
};
class CToolBarCtrl : public CWnd
{
public:
	virtual BOOL Create(DWORD style, const RECT &rect, CWnd *parent, UINT id);
	BOOL AddButtons(int count, TBBUTTON *buttons);
	int GetButtonCount() const;
	BOOL SetState(int id, UINT state); int GetState(int id) const;
	BOOL CheckButton(int id, BOOL check = TRUE);
	BOOL EnableButton(int id, BOOL enable = TRUE);
	BOOL HideButton(int id, BOOL hide = TRUE);
	BOOL SetButtonSize(CSize size); BOOL SetBitmapSize(CSize size);
	void SetButtonStructSize(int) {}
	void AutoSize() {}
	CImageList *SetImageList(CImageList *list); CImageList *SetDisabledImageList(CImageList *list);
	DWORD GetExtendedStyle() const;
	DWORD SetExtendedStyle(DWORD style);
	BOOL IsButtonChecked(int id) const; BOOL IsButtonEnabled(int id) const;
	BOOL ChangeBitmap(int id, int image);
	void SetIndent(int) {}
	BOOL GetItemRect(int index, RECT *rect) const;
	BOOL GetRect(int id, RECT *rect) const;
	int CommandToIndex(UINT id) const;
};

////////////////////////////////////////////////////////////////////////////////
// Dialogs

struct MoveSettings
{
	int m_nXRatio = 0, m_nYRatio = 0;
	BOOL IsHorizontal() const { return m_nXRatio != 0; }
	BOOL IsVertical() const { return m_nYRatio != 0; }
	BOOL IsNone() const { return !m_nXRatio && !m_nYRatio; }
};
struct SizeSettings : MoveSettings { };
class CMFCDynamicLayout : public CObject
{
public:
	using MoveSettings = ::MoveSettings;
	using SizeSettings = ::SizeSettings;
	static MoveSettings MoveNone() { return {}; }
	static MoveSettings MoveHorizontal(int r) { return {r, 0}; }
	static MoveSettings MoveVertical(int r) { return {0, r}; }
	static MoveSettings MoveHorizontalAndVertical(int x, int y) { return {x, y}; }
	static SizeSettings SizeNone() { return {}; }
	static SizeSettings SizeHorizontal(int r) { return {{r, 0}}; }
	static SizeSettings SizeVertical(int r) { return {{0, r}}; }
	static SizeSettings SizeHorizontalAndVertical(int x, int y) { return {{x, y}}; }
	BOOL AddItem(HWND, MoveSettings, SizeSettings) { return TRUE; }
};
class CMFCDynamicLayoutData
{
public:
	struct Item { MoveSettings m_moveSettings; SizeSettings m_sizeSettings; };
	BOOL ReadResource(void *data, UINT size);
protected:
	struct ItemList
	{
		std::vector<Item> items;
		POSITION GetHeadPosition() const { return items.empty() ? nullptr : reinterpret_cast<POSITION>(uintptr_t(1)); }
		const Item &GetNext(POSITION &pos) const
		{
			const auto index = reinterpret_cast<uintptr_t>(pos);
			pos = index < items.size() ? reinterpret_cast<POSITION>(index + 1) : nullptr;
			return items[index - 1];
		}
	} m_listCtrls;
};

class CDialog : public CWnd
{
public:
	CDialog() = default;
	explicit CDialog(UINT id, CWnd *parent = nullptr) : m_templateID{id}, m_pParentWnd{parent} {}
	explicit CDialog(LPCTSTR id, CWnd *parent = nullptr) : m_templateID{static_cast<UINT>(reinterpret_cast<uintptr_t>(id))}, m_pParentWnd{parent} {}
	~CDialog() override;

	BOOL Create(UINT id, CWnd *parent = nullptr);  // Modeless
	virtual INT_PTR DoModal();
	void EndDialog(int result);
	void GotoDlgCtrl(CWnd *ctrl) { ctrl->SetFocus(); }
	bool m_ended = false;
	int m_endResult = 0;
	void NextDlgCtrl() const;
	void MapDialogRect(RECT *rect) const;
	virtual BOOL OnInitDialog();
	virtual void OnOK() { if(UpdateData(TRUE)) EndDialog(IDOK); }
	virtual void OnCancel() { EndDialog(IDCANCEL); }

	BOOL OnCommand(WPARAM wParam, LPARAM lParam) override;

protected:
	UINT m_templateID = 0;
	LPCTSTR m_lpszTemplateName = nullptr;
	bool m_modal = false;
	CWnd *m_pParentWnd = nullptr;
};
struct CHOOSECOLOR { DWORD lStructSize = 0; HWND hwndOwner = nullptr; HINSTANCE hInstance = nullptr; COLORREF rgbResult = 0; COLORREF *lpCustColors = nullptr; DWORD Flags = 0; LPARAM lCustData = 0; void *lpfnHook = nullptr; LPCTSTR lpTemplateName = nullptr; };
BOOL ChooseColor(CHOOSECOLOR *cc);
class CColorDialog
{
public:
	INT_PTR DoModal();
	COLORREF GetColor() const { return m_cc.rgbResult; }
	CHOOSECOLOR m_cc;
};
struct CHOOSEFONT { HWND hwndOwner = nullptr; LOGFONT *lpLogFont = nullptr; DWORD Flags = 0; };
class CFontDialog
{
public:
	explicit CFontDialog(LOGFONT *initial = nullptr, DWORD flags = CF_EFFECTS | CF_SCREENFONTS);
	virtual ~CFontDialog() = default;
	virtual INT_PTR DoModal();
	CString GetFaceName() const { return m_face; }
	int GetSize() const { return m_size; }  // In tenths of points
	BOOL IsBold() const { return m_bold; }
	BOOL IsItalic() const { return m_italic; }
	CHOOSEFONT m_cf;
private:
	LOGFONT m_lf{};
	CString m_face;
	int m_size = 0;
	bool m_bold = false, m_italic = false;
};

class CPropertySheet;
class CPropertyPage : public CDialog
{
public:
	static const CRuntimeClass classCPropertyPage;
	explicit CPropertyPage(UINT id) : CDialog{id} {}
	virtual BOOL OnSetActive() { return TRUE; }
	virtual BOOL OnKillActive() { return UpdateData(TRUE); }
	virtual BOOL OnApply() { OnOK(); return TRUE; }
	virtual void OnReset() { OnCancel(); }
	void OnOK() override {}
	void OnCancel() override {}
	void SetModified(BOOL changed = TRUE);
	UINT GetTemplateID() const { return m_templateID; }
private:
	friend class CPropertySheet;
	CPropertySheet *m_sheet = nullptr;
	bool m_changed = false;
};
class CPropertySheet : public CWnd
{
public:
	explicit CPropertySheet(LPCTSTR caption, CWnd *parent = nullptr, UINT page = 0);
	~CPropertySheet() override;
	void AddPage(CPropertyPage *page);
	virtual BOOL OnInitDialog() { return TRUE; }
	virtual INT_PTR DoModal();
	int GetPageCount() const { return static_cast<int>(m_pages.size()); }
	int GetActiveIndex() const { return m_active; }
	CPropertyPage *GetPage(int index) const { return m_pages[static_cast<size_t>(index)]; }
	BOOL SetActivePage(int index);
	BOOL PressButton(int button);
	void UpdateApplyButton();
private:
	std::vector<CPropertyPage *> m_pages;
	CString m_caption;
	CWnd *m_parent;
	int m_active;
};

////////////////////////////////////////////////////////////////////////////////
// Control bars

struct AFX_SIZEPARENTPARAMS { RECT rect; };
class CControlBar : public CWnd
{
public:
	DWORD GetBarStyle() const { return m_dwStyle; }
	virtual void SetBarStyle(DWORD style) { m_dwStyle = style; }
	void EnableDocking(DWORD) {}
	BOOL IsFloating() const { return FALSE; }
	BOOL IsVisible() const;
	virtual CSize CalcFixedLayout(BOOL stretch, BOOL horz);
	virtual CSize CalcDynamicLayout(int length, DWORD mode);
	virtual void DelayShow(BOOL show) { ShowWindow(show ? SW_SHOW : SW_HIDE); }
	virtual void OnUpdateCmdUI(CFrameWnd *, BOOL) {}
	CFrameWnd *GetDockingFrame() const { return GetParentFrame(); }
protected:
	DWORD m_dwStyle = 0;
};
#define LM_STRETCH 1
#define LM_HORZ 2
#define LM_MRUWIDTH 4
#define LM_HORZDOCK 8
#define LM_VERTDOCK 16
#define LM_LENGTHY 32
#define LM_COMMIT 64
class CToolBar : public CControlBar
{
public:
	virtual BOOL Create(CWnd *parent, DWORD style = WS_CHILD | WS_VISIBLE | CBRS_TOP, UINT id = 0xE800);
	virtual BOOL CreateEx(CWnd *parent, DWORD ctrlStyle = TBSTYLE_FLAT, DWORD style = WS_CHILD | WS_VISIBLE | CBRS_ALIGN_TOP, CRect borders = {}, UINT id = 0xE800);
	BOOL SetButtons(const UINT *ids, int count);
	void SetButtonInfo(int index, UINT id, UINT style, int image);
	void GetButtonInfo(int index, UINT &id, UINT &style, int &image) const;
	UINT GetButtonStyle(int index) const; void SetButtonStyle(int index, UINT style);
	UINT GetItemID(int index) const;
	int CommandToIndex(UINT id) const;
	void GetItemRect(int index, RECT *rect) const;
	void SetSizes(SIZE button, SIZE image);
	void SetHeight(int height);
	CToolBarCtrl &GetToolBarCtrl() const { return reinterpret_cast<CToolBarCtrl &>(const_cast<CToolBar &>(*this)); }
	CSize CalcFixedLayout(BOOL stretch, BOOL horz) override;
	CSize CalcDynamicLayout(int length, DWORD mode) override;
	void OnUpdateCmdUI(CFrameWnd *frame, BOOL disable) override;
};
class CStatusBar : public CControlBar
{
public:
	virtual BOOL Create(CWnd *parent, DWORD style = WS_CHILD | WS_VISIBLE | CBRS_BOTTOM, UINT id = 0xE801);
	BOOL SetIndicators(const UINT *ids, int count);
	void SetPaneInfo(int index, UINT id, UINT style, int width);
	int CommandToIndex(UINT id) const;
	CString GetPaneText(int index) const;
	BOOL SetPaneText(int index, LPCTSTR text, BOOL update = TRUE);
	void OnUpdateCmdUI(CFrameWnd *frame, BOOL disable) override;
};
class CDialogBar : public CControlBar { public: virtual BOOL Create(CWnd *parent, UINT id, UINT style, UINT barID); LRESULT HandleInitDialog(WPARAM, LPARAM) { return Default(); } CSize m_sizeDefault; };

////////////////////////////////////////////////////////////////////////////////
// Frames, documents, views

class CFrameWnd : public CWnd
{
public:
	static const CRuntimeClass classCFrameWnd;
	CRuntimeClass *GetRuntimeClass() const override { return const_cast<CRuntimeClass *>(&classCFrameWnd); }
	static const RECT rectDefault;
	virtual BOOL LoadFrame(UINT id, DWORD style = WS_OVERLAPPEDWINDOW, CWnd *parent = nullptr, CCreateContext *context = nullptr);
	virtual void RecalcLayout(BOOL notify = TRUE);
	virtual void ActivateFrame(int cmdShow = -1);
	virtual CDocument *GetActiveDocument();
	virtual void OnUpdateFrameTitle(BOOL addToTitle);
	virtual BOOL OnCreateClient(LPCREATESTRUCT, CCreateContext *) { return TRUE; }
	virtual CWnd *GetMessageBar() { return nullptr; }
	virtual CFrameWnd *GetActiveFrame() { return this; }
	void UpdateFrameTitleForDocument(LPCTSTR docName);
	CView *GetActiveView() const { return m_activeView; }
	void SetActiveView(CView *view, BOOL notify = TRUE);
	CWnd *CreateView(CCreateContext *context, UINT id = 0xE900);
	void InitialUpdateFrame(CDocument *doc, BOOL makeVisible);
	void EnableDocking(DWORD) {}
	void DockControlBar(CControlBar *, UINT = 0, const RECT * = nullptr) {}
	void FloatControlBar(CControlBar *, CPoint, DWORD = 0) {}
	void ShowControlBar(CControlBar *bar, BOOL show, BOOL delay);
	void AddControlBar(CControlBar *) {}
	void RemoveControlBar(CControlBar *) {}
	BOOL OnBarCheck(UINT id);
	void OnUpdateControlBarMenu(CCmdUI *ui);
	void LoadBarState(LPCTSTR name);
	void SaveBarState(LPCTSTR name) const;
	LPCTSTR GetTitle() const { return m_strTitle; }
	void SetTitle(LPCTSTR title) { m_strTitle = title; }
	BOOL IsTracking() const { return FALSE; }
	BOOL OnCmdMsg(UINT id, int code, void *extra, AFX_CMDHANDLERINFO *info) override;
	LRESULT DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam) override;
	void PostNcDestroy() override { delete this; }
	BOOL m_bAutoMenuEnable = TRUE;
	int m_nWindow = 0;
	CString m_strTitle;
protected:
	void OnUpdateBarCheck(CCmdUI *ui) { OnUpdateControlBarMenu(ui); }
	CView *m_activeView = nullptr;
	DECLARE_MESSAGE_MAP()
};

class CMDIChildWnd;
class CMDIFrameWnd : public CFrameWnd
{
public:
	static const CRuntimeClass classCMDIFrameWnd;
	HWND m_hWndMDIClient = nullptr;
	CMDIChildWnd *MDIGetActive(BOOL *maximized = nullptr) const;
	void MDIActivate(CWnd *child);
	void MDIMaximize(CWnd *child); void MDIRestore(CWnd *child);
	void MDINext(); void MDIPrev();
	BOOL OnCmdMsg(UINT id, int code, void *extra, AFX_CMDHANDLERINFO *info) override;
	CMenu *GetWindowMenuPopup(HMENU) { return nullptr; }
	CFrameWnd *GetActiveFrame() override;
protected:
	void OnWindowCascade();
	void OnWindowTile();
	void OnUpdateWindowMenu(CCmdUI *ui);
	DECLARE_MESSAGE_MAP()
};
class CMDIChildWnd : public CFrameWnd
{
public:
	static const CRuntimeClass classCMDIChildWnd;
	void MDIActivate(); void MDIMaximize(); void MDIRestore(); void MDIDestroy();
	CMDIFrameWnd *GetMDIFrame();
	void OnMDIActivate(BOOL, CWnd *, CWnd *) { Default(); }
};
class CSplitterWnd : public CWnd
{
public:
	BOOL CreateStatic(CWnd *parent, int rows, int cols, DWORD style = WS_CHILD | WS_VISIBLE, UINT id = 0xE900);
	virtual BOOL CreateView(int row, int col, CRuntimeClass *viewClass, SIZE size, CCreateContext *context);
	virtual void DeleteView(int row, int col);
	CWnd *GetPane(int row, int col) const;
	int IdFromRowCol(int row, int col) const { return 0xE900 + row * 16 + col; }
	void SetRowInfo(int row, int ideal, int min); void GetRowInfo(int row, int &cur, int &min) const;
	virtual void RecalcLayout();
	virtual void SetActivePane(int row, int col, CWnd *wnd = nullptr);
	int m_cySplitter = 7, m_cySplitterGap = 7, m_cxSplitter = 7, m_cxSplitterGap = 7;
};

class CDocTemplate;
class CDocument : public CCmdTarget
{
public:
	static const CRuntimeClass classCDocument;
	CRuntimeClass *GetRuntimeClass() const override { return const_cast<CRuntimeClass *>(&classCDocument); }
	~CDocument() override;
	const CString &GetTitle() const { return m_strTitle; }
	virtual void SetTitle(LPCTSTR title);
	const CString &GetPathName() const { return m_strPathName; }
	virtual void SetPathName(LPCTSTR path, BOOL addToMRU = TRUE);
	CDocTemplate *GetDocTemplate() const { return m_docTemplate; }
	virtual BOOL IsModified() { return m_bModified; }
	virtual void SetModifiedFlag(BOOL modified = TRUE) { m_bModified = modified; }
	virtual BOOL OnNewDocument() { return TRUE; }
	virtual BOOL OnOpenDocument(LPCTSTR) { return FALSE; }
	virtual BOOL OnSaveDocument(LPCTSTR) { return FALSE; }
	virtual BOOL DoSave(LPCTSTR, BOOL = TRUE) { return FALSE; }
	virtual BOOL DoFileSave();
	virtual void OnCloseDocument();
	virtual void DeleteContents() {}
	virtual BOOL SaveModified();
	virtual BOOL CanCloseFrame(CFrameWnd *frame);
	virtual void ReportSaveLoadException(LPCTSTR, CException *, BOOL, UINT) {}
	virtual void OnChangedViewList() {}
	virtual void PreCloseFrame(CFrameWnd *) {}
	void AddView(CView *view); void RemoveView(CView *view);
	POSITION GetFirstViewPosition() const;
	CView *GetNextView(POSITION &pos) const;
	void UpdateAllViews(CView *sender, LPARAM hint = 0, CObject *object = nullptr);
	void UpdateFrameCounts();
	void SendInitialUpdate();
	void OnFileClose();
	void OnFileSave() { DoFileSave(); }
	void OnFileSaveAs() { DoSave(nullptr); }
	BOOL m_bAutoDelete = TRUE;
protected:
	CString m_strTitle, m_strPathName;
	BOOL m_bModified = FALSE, m_bEmbedded = FALSE;
	CDocTemplate *m_docTemplate = nullptr;
	std::vector<CView *> m_views;
	friend class CDocTemplate;
	friend class CMultiDocTemplate;
	DECLARE_MESSAGE_MAP()
};

class CView : public CWnd
{
public:
	static const CRuntimeClass classCView;
	CRuntimeClass *GetRuntimeClass() const override { return const_cast<CRuntimeClass *>(&classCView); }
	~CView() override;
	CDocument *GetDocument() const { return m_pDocument; }
	virtual void OnInitialUpdate() { OnUpdate(nullptr, 0, nullptr); }
	virtual void OnUpdate(CView *, LPARAM, CObject *) { Invalidate(); }
	virtual void OnDraw(CDC *dc) = 0;
	virtual void OnPrepareDC(CDC *, CPrintInfo * = nullptr) {}
	virtual void OnActivateView(BOOL activate, CView *, CView *) { if(activate) SetFocus(); }
	virtual void OnActivateFrame(UINT, CFrameWnd *) {}
	virtual BOOL OnScroll(UINT, UINT, BOOL = TRUE) { return FALSE; }
	virtual BOOL OnScrollBy(CSize, BOOL = TRUE) { return FALSE; }
	void PostNcDestroy() override { delete this; }
	BOOL OnCmdMsg(UINT id, int code, void *extra, AFX_CMDHANDLERINFO *info) override;
	LRESULT DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam) override;
	CDocument *m_pDocument = nullptr;
};
class CScrollView : public CView
{
public:
	static const CRuntimeClass classCScrollView;
	static const SIZE sizeDefault;
	void SetScrollSizes(int mapMode, SIZE total, const SIZE &page = sizeDefault, const SIZE &line = sizeDefault);
	void GetDeviceScrollSizes(int &mapMode, SIZE &total, SIZE &page, SIZE &line) const;
	CPoint GetScrollPosition() const;
	CPoint GetDeviceScrollPosition() const { return GetScrollPosition(); }
	void ScrollToPosition(POINT pt);
	void ScrollToDevicePosition(POINT pt) { ScrollToPosition(pt); }  // Only MM_TEXT is used
	CSize GetTotalSize() const { return m_totalDev; }
	BOOL OnScroll(UINT code, UINT pos, BOOL doScroll = TRUE) override;
	BOOL OnScrollBy(CSize scroll, BOOL doScroll = TRUE) override;
	BOOL DoMouseWheel(UINT flags, short delta, CPoint pt);
	LRESULT DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam) override;
	void UpdateBars();
protected:
	int m_nMapMode = MM_NONE;
	SIZE m_totalDev{}, m_pageDev{}, m_lineDev{};
	BOOL m_bCenter = FALSE, m_bInsideUpdate = FALSE;
	SIZE m_totalLog{};
};
class CFormView : public CScrollView
{
public:
	static const CRuntimeClass classCFormView;
	explicit CFormView(UINT id) : m_templateID{id} {}
	void OnDraw(CDC *) override {}
	void OnInitialUpdate() override;
	LRESULT DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam) override;

protected:
	UINT m_templateID;
};

class CDocTemplate : public CCmdTarget
{
public:
	CDocTemplate(UINT id, CRuntimeClass *doc, CRuntimeClass *frame, CRuntimeClass *view) : m_nIDResource{id}, m_pDocClass{doc}, m_pFrameClass{frame}, m_pViewClass{view} {}
	virtual void AddDocument(CDocument *doc) { doc->m_docTemplate = this; m_docs.push_back(doc); }
	virtual void RemoveDocument(CDocument *doc) { doc->m_docTemplate = nullptr; std::erase(m_docs, doc); }
	virtual CDocument *OpenDocumentFile(LPCTSTR path, BOOL addToMRU, BOOL makeVisible) = 0;
	virtual CDocument *CreateNewDocument();
	virtual CFrameWnd *CreateNewFrame(CDocument *doc, CFrameWnd *other);
	virtual void InitialUpdateFrame(CFrameWnd *frame, CDocument *doc, BOOL makeVisible = TRUE);
	virtual void SetDefaultTitle(CDocument *) {}
	enum Confidence { noAttempt, maybeAttemptForeign, maybeAttemptNative, yesAttemptForeign, yesAttemptNative, yesAlreadyOpen };
	virtual Confidence MatchDocType(LPCTSTR, CDocument *&) { return yesAttemptNative; }
	virtual POSITION GetFirstDocPosition() const;
	virtual CDocument *GetNextDoc(POSITION &pos) const;
	const std::vector<CDocument *> &Documents() const { return m_docs; }
	CMenu m_menuShared;
	HMENU m_hMenuShared = nullptr;
	HACCEL m_hAccelTable = nullptr;
protected:
	UINT m_nIDResource;
	CRuntimeClass *m_pDocClass, *m_pFrameClass, *m_pViewClass;
	BOOL m_bAutoDelete = TRUE;
	int m_nUntitledCount = 0;
	std::vector<CDocument *> m_docs;
};
class CMultiDocTemplate : public CDocTemplate
{
public:
	using CDocTemplate::CDocTemplate;
	CDocument *OpenDocumentFile(LPCTSTR path, BOOL addToMRU = TRUE, BOOL makeVisible = TRUE) override;
	void SetDefaultTitle(CDocument *doc) override;
};
class CDocManager : public CObject
{
public:
	virtual void AddDocTemplate(CDocTemplate *t) { m_templates.push_back(t); }
	virtual CDocument *OpenDocumentFile(LPCTSTR path, BOOL addToMRU = TRUE);
	virtual BOOL OnDDECommand(LPTSTR) { return FALSE; }
	virtual BOOL DoPromptFileName(CString &, UINT, DWORD, BOOL, CDocTemplate *) { return FALSE; }
	POSITION GetFirstDocTemplatePosition() const;
	CDocTemplate *GetNextDocTemplate(POSITION &pos) const;
protected:
	std::vector<CDocTemplate *> m_templates;
};

class CCommandLineInfo : public CObject
{
public:
	virtual void ParseParam(const TCHAR *, BOOL, BOOL) {}
	virtual void ParseParam(const char *, BOOL, BOOL) {}
	enum { FileNew, FileOpen, FilePrint, FilePrintTo, FileDDE, AppRegister, AppUnregister, RestartByRestartManager, FileNothing = -1 } m_nShellCommand = FileNew;
	BOOL m_bShowSplash = TRUE, m_bRunEmbedded = FALSE, m_bRunAutomated = FALSE;
	CString m_strFileName;
};
class CWinThread : public CCmdTarget
{
public:
	CWnd *m_pMainWnd = nullptr;
	DWORD m_nThreadID = 0;
	virtual BOOL InitInstance() { return TRUE; }
	virtual int ExitInstance() { return 0; }
	virtual int Run();
	virtual BOOL OnIdle(LONG) { return FALSE; }
	virtual BOOL PreTranslateMessage(MSG *) { return FALSE; }
	virtual LRESULT ProcessWndProcException(CException *, const MSG *) { return 0; }
	virtual CWnd *GetMainWnd() { return m_pMainWnd; }
};
class CRecentFileList;
class CMapStringToString
{
public:
	POSITION GetStartPosition() const { return m_map.empty() ? nullptr : reinterpret_cast<POSITION>(uintptr_t(1)); }
	void GetNextAssoc(POSITION &pos, CString &key, CString &value) const
	{
		const auto index = reinterpret_cast<uintptr_t>(pos);
		const auto it = std::next(m_map.begin(), static_cast<ptrdiff_t>(index - 1));
		key = it->first;
		value = it->second;
		pos = (index < m_map.size()) ? reinterpret_cast<POSITION>(index + 1) : nullptr;
	}
	CString &operator[](const CString &key) { return m_map[key]; }
private:
	std::map<CString, CString> m_map;
};
class CDataRecoveryHandler
{
public:
	CDataRecoveryHandler(DWORD, int) {}
	virtual ~CDataRecoveryHandler() = default;
	virtual BOOL Initialize() { return FALSE; }
	virtual BOOL SaveOpenDocumentList() { return TRUE; }
	virtual BOOL ReopenPreviousDocuments() { return TRUE; }
	virtual BOOL ReadOpenDocumentList() { return TRUE; }
	CString GetRestartIdentifier() const { return L"0"; }
protected:
	CMapStringToString m_mapDocNameToAutosaveName;
};
class CWinApp : public CWinThread
{
public:
	CWinApp();
	LPCTSTR m_pszAppName = L"", m_pszProfileName = nullptr, m_pszHelpFilePath = L"", m_pszExeName = L"", m_pszRegistryKey = nullptr;
	HINSTANCE m_hInstance = nullptr;
	LPTSTR m_lpCmdLine = nullptr;
	int m_nCmdShow = SW_SHOW;
	DWORD m_dwRestartManagerSupportFlags = 0;
	int m_nAutosaveInterval = 0;
	CDataRecoveryHandler *m_pDataRecoveryHandler = nullptr;
	BOOL SupportsRestartManager() const { return FALSE; }
	BOOL SupportsApplicationRecovery() const { return FALSE; }
	CDocManager *m_pDocManager = nullptr;
	void AddDocTemplate(CDocTemplate *t) { if(!m_pDocManager) m_pDocManager = new CDocManager; m_pDocManager->AddDocTemplate(t); }
	virtual CDocument *OpenDocumentFile(LPCTSTR path, BOOL addToMRU = TRUE) { return m_pDocManager->OpenDocumentFile(path, addToMRU); }
	virtual void AddToRecentFileList(LPCTSTR) {}
	void ParseCommandLine(CCommandLineInfo &info);
	BOOL ProcessShellCommand(CCommandLineInfo &info);
	HICON LoadIcon(UINT id) const; HICON LoadIcon(LPCTSTR id) const;
	HCURSOR LoadCursor(UINT id) const; HCURSOR LoadCursor(LPCTSTR id) const { return ::LoadCursor(nullptr, id); }
	HCURSOR LoadStandardCursor(LPCTSTR id) const { return ::LoadCursor(nullptr, id); }
	BOOL EnableHtmlHelp() { return TRUE; }
	void LoadStdProfileSettings(UINT) {}
	void SetRegistryKey(LPCTSTR) {}
	void EnableShellOpen() {}
	void RegisterShellFileTypes(BOOL = FALSE) {}
	BOOL SaveAllModified();
	void CloseAllDocuments(BOOL endSession);
	void HideApplication() {}
	int DoMessageBox(LPCTSTR text, UINT type, UINT);
	POSITION GetFirstDocTemplatePosition() const { return m_pDocManager->GetFirstDocTemplatePosition(); }
	CDocTemplate *GetNextDocTemplate(POSITION &pos) const { return m_pDocManager->GetNextDocTemplate(pos); }
	void OnFileNew() {}
	void OnFileOpen() {}
	virtual CDataRecoveryHandler *GetDataRecoveryHandler() { return nullptr; }
	virtual UINT GetProfileInt(LPCTSTR section, LPCTSTR key, int def);
	virtual BOOL WriteProfileInt(LPCTSTR section, LPCTSTR key, int value);
	virtual CString GetProfileString(LPCTSTR, LPCTSTR, LPCTSTR def = nullptr) { return def; }
	virtual BOOL WriteProfileString(LPCTSTR, LPCTSTR, LPCTSTR) { return FALSE; }
	virtual BOOL GetProfileBinary(LPCTSTR, LPCTSTR, BYTE **, UINT *) { return FALSE; }
	virtual BOOL WriteProfileBinary(LPCTSTR, LPCTSTR, LPBYTE, UINT) { return FALSE; }
	void OnAppExit();
	DECLARE_MESSAGE_MAP()
};

////////////////////////////////////////////////////////////////////////////////
// Drag and drop, misc

using DROPEFFECT = DWORD;
class COleDataObject
{
public:
	explicit COleDataObject(HDROP files = nullptr) : m_files{files} {}
	BOOL IsDataAvailable(UINT format) const { return m_files && format == CF_HDROP; }
	BOOL GetData(UINT format, STGMEDIUM *medium) const;
private:
	HDROP m_files;
};
class COleDropTarget : public CCmdTarget
{
public:
	~COleDropTarget() override;
	BOOL Register(CWnd *wnd);
	virtual void Revoke();
	virtual DROPEFFECT OnDragEnter(CWnd *, COleDataObject *, DWORD, CPoint) { return DROPEFFECT_NONE; }
	virtual DROPEFFECT OnDragOver(CWnd *, COleDataObject *, DWORD, CPoint) { return DROPEFFECT_NONE; }
	virtual BOOL OnDrop(CWnd *, COleDataObject *, DROPEFFECT, CPoint) { return FALSE; }
	virtual void OnDragLeave(CWnd *) {}
	HWND m_hWnd = nullptr;
};

CWinApp *AfxGetApp();
CWnd *AfxGetMainWnd();
HINSTANCE AfxGetInstanceHandle();
HINSTANCE AfxGetResourceHandle();
int AfxMessageBox(LPCTSTR text, UINT type = MB_OK, UINT help = 0);
BOOL AfxOleInit();
BOOL AfxInitRichEdit2();
LPCTSTR AfxRegisterWndClass(UINT style, HCURSOR cursor = nullptr, HBRUSH background = nullptr, HICON icon = nullptr);

inline void AfxSetWindowText(HWND hwnd, LPCTSTR text) { ::SetWindowText(hwnd, text); }

void DDX_Control(CDataExchange *dx, int id, CWnd &ctrl);
void DDX_Check(CDataExchange *dx, int id, int &value);
void DDX_Text(CDataExchange *dx, int id, CString &value);
void DDX_Text(CDataExchange *dx, int id, int &value);
void DDX_Text(CDataExchange *dx, int id, UINT &value);
