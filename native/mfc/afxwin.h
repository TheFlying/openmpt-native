// The part of the Win32 / MFC programming interface that OpenMPT's own user
// interface code needs, implemented natively on top of Qt (see mfcqt.cpp).
//
// This is written from the public API documentation. It only grows by what the
// original mptrack/ source files require in order to compile unmodified.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>

#ifndef _UNICODE
#define _UNICODE
#endif

////////////////////////////////////////////////////////////////////////////////
// Win32 types and constants

using BOOL = int;
using UINT = unsigned int;
using DWORD = uint32_t;
using LONG = int32_t;
using LCID = uint32_t;
using HRESULT = int32_t;
using INT_PTR = intptr_t;
using UINT_PTR = uintptr_t;
using WPARAM = uintptr_t;
using LPARAM = intptr_t;
using LRESULT = intptr_t;
using TCHAR = wchar_t;
using LPCTSTR = const wchar_t *;
using BSTR = wchar_t *;
using HANDLE = void *;
using HGLOBAL = void *;
using HWND = struct HWND__ *;

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#define _T(x) L##x
#define afx_msg

struct POINT { LONG x, y; };
struct RECT { LONG left, top, right, bottom; };
struct CPoint : POINT { CPoint(LONG px = 0, LONG py = 0) : POINT{px, py} {} };
struct MSG { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; };
struct NMHDR { HWND hwndFrom; UINT_PTR idFrom; UINT code; };
struct TOOLINFO { UINT cbSize, uFlags; HWND hwnd; UINT_PTR uId; RECT rect; };
struct VARIANT { LONG lVal; };

inline constexpr HRESULT S_OK = 0;
inline constexpr HRESULT S_FALSE = 1;
inline constexpr LONG CHILDID_SELF = 0;

inline constexpr UINT WM_CHAR = 0x0102;
inline constexpr UINT WM_COMMAND = 0x0111;
inline constexpr UINT WM_PASTE = 0x0302;
inline constexpr UINT BN_CLICKED = 0;
inline constexpr UINT EN_CHANGE = 0x0300;
inline constexpr UINT EN_UPDATE = 0x0400;

inline constexpr DWORD ES_NUMBER = 0x2000;

inline constexpr int IDOK = 1;
inline constexpr int IDCANCEL = 2;

inline constexpr LCID LOCALE_USER_DEFAULT = 0x0400;
inline constexpr UINT LOCALE_SDECIMAL = 0x0E;
inline constexpr UINT LOCALE_SNEGATIVESIGN = 0x51;
int GetLocaleInfo(LCID locale, UINT type, TCHAR *buffer, int size);

inline constexpr UINT CF_UNICODETEXT = 13;
BOOL IsClipboardFormatAvailable(UINT format);
BOOL OpenClipboard(HWND hwnd);
BOOL CloseClipboard();
HANDLE GetClipboardData(UINT format);
void *GlobalLock(HGLOBAL mem);
BOOL GlobalUnlock(HGLOBAL mem);

////////////////////////////////////////////////////////////////////////////////
// Microsoft C runtime

#define _CVTBUFSIZE (309 + 40)
double _tcstod(const TCHAR *str, TCHAR **end);  // Always uses '.', independent of the locale
int _ecvt_s(char *buffer, size_t size, double value, int count, int *dec, int *sign);
int _fcvt_s(char *buffer, size_t size, double value, int count, int *dec, int *sign);
template <size_t N>
int _ecvt_s(char (&buffer)[N], double value, int count, int *dec, int *sign) { return _ecvt_s(buffer, N, value, count, dec, sign); }
template <size_t N>
int _fcvt_s(char (&buffer)[N], double value, int count, int *dec, int *sign) { return _fcvt_s(buffer, N, value, count, dec, sign); }

////////////////////////////////////////////////////////////////////////////////
// MFC

class CString
{
public:
	CString() = default;
	CString(const TCHAR *s) : m_str{s ? s : L""} {}
	bool IsEmpty() const { return m_str.empty(); }
	int GetLength() const { return static_cast<int>(m_str.size()); }
	const TCHAR *GetString() const { return m_str.c_str(); }
	operator const TCHAR *() const { return m_str.c_str(); }
	BSTR AllocSysString() const { return ::wcsdup(m_str.c_str()); }
	friend CString operator+(const CString &a, const CString &b) { return CString{(a.m_str + b.m_str).c_str()}; }

private:
	std::wstring m_str;
};

class CWnd;
class ControlHost;

struct AFX_MSGMAP_ENTRY
{
	UINT message, code;
	int id;
	LRESULT (*handler)(CWnd *, WPARAM, LPARAM);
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

#define ON_MESSAGE(message, func) \
	AFX_MSGMAP_ENTRY{message, 0, 0, [](CWnd *wnd, WPARAM w, LPARAM l) -> LRESULT { return (static_cast<ThisClass *>(wnd)->*(func))(w, l); }},
#define ON_WM_CHAR() \
	AFX_MSGMAP_ENTRY{WM_CHAR, 0, 0, [](CWnd *wnd, WPARAM w, LPARAM l) -> LRESULT { static_cast<ThisClass *>(wnd)->OnChar(static_cast<UINT>(w), l & 0xFFFF, (l >> 16) & 0xFFFF); return 0; }},
#define ON_CONTROL(code, id, func) \
	AFX_MSGMAP_ENTRY{WM_COMMAND, code, id, [](CWnd *wnd, WPARAM, LPARAM) -> LRESULT { (static_cast<ThisClass *>(wnd)->*(func))(); return 0; }},
#define ON_EN_UPDATE(id, func) ON_CONTROL(EN_UPDATE, id, func)
#define ON_EN_CHANGE(id, func) ON_CONTROL(EN_CHANGE, id, func)
#define ON_BN_CLICKED(id, func) ON_CONTROL(BN_CLICKED, id, func)
#define ON_COMMAND(id, func) ON_CONTROL(BN_CLICKED, id, func)

class CWnd
{
public:
	CWnd() = default;
	CWnd(const CWnd &) = delete;
	CWnd &operator=(const CWnd &) = delete;
	virtual ~CWnd();

	HWND m_hWnd = nullptr;
	operator HWND() const { return m_hWnd; }

	BOOL SubclassDlgItem(UINT id, CWnd *parent);
	DWORD GetStyle() const;
	int GetWindowText(TCHAR *buffer, int size) const;
	void GetWindowText(CString &str) const;
	void SetWindowText(const TCHAR *text);
	LRESULT SendMessage(UINT message, WPARAM wParam = 0, LPARAM lParam = 0);

	void SetDlgItemInt(int id, UINT value, BOOL isSigned = TRUE);
	UINT GetDlgItemInt(int id, BOOL *translated = nullptr, BOOL isSigned = TRUE) const;

	BOOL EnableToolTips(BOOL = TRUE) { return TRUE; }
	void EnableActiveAccessibility() {}
	virtual HRESULT get_accName(VARIANT, BSTR *) { return S_FALSE; }
	virtual HRESULT get_accValue(VARIANT, BSTR *) { return S_FALSE; }
	virtual HRESULT get_accDescription(VARIANT, BSTR *) { return S_FALSE; }

	virtual BOOL PreTranslateMessage(MSG *) { return FALSE; }
	virtual INT_PTR OnToolHitTest(CPoint, TOOLINFO *) const { return -1; }
	virtual LRESULT WindowProc(UINT message, WPARAM wParam, LPARAM lParam);
	virtual LRESULT DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam);

protected:
	void OnChar(UINT nChar, UINT nRepCnt, UINT nFlags);

	static const AFX_MSGMAP *GetThisMessageMap();
	virtual const AFX_MSGMAP *GetMessageMap() const;

	ControlHost *m_host = nullptr;
	friend class ControlHost;
};

class CButton : public CWnd { };
class CComboBox : public CWnd { };

class CEdit : public CWnd
{
public:
	void GetSel(int &start, int &end) const;
	void ReplaceSel(const TCHAR *text, BOOL canUndo = FALSE);
	UINT GetLimitText() const;
};

class CDialog : public CWnd
{
public:
	explicit CDialog(UINT id, CWnd *parent = nullptr) : m_templateID{id}, m_parentWnd{parent} {}
	~CDialog() override;

	BOOL Create();  // Modeless
	virtual INT_PTR DoModal();
	void EndDialog(int result);

	LRESULT DefWindowProc(UINT message, WPARAM wParam, LPARAM lParam) override;

protected:
	virtual BOOL OnInitDialog() { return TRUE; }
	virtual void OnOK() { EndDialog(IDOK); }
	virtual void OnCancel() { EndDialog(IDCANCEL); }

private:
	UINT m_templateID;
	CWnd *m_parentWnd;
};
