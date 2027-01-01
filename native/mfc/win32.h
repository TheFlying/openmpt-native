// The part of the Win32 interface that OpenMPT's own user interface code needs.
// Implemented natively on top of Qt in win32qt.cpp and gdiqt.cpp.
//
// This is written from the public API documentation. It only grows by what the
// original mptrack/ source files require in order to compile unmodified.
#pragma once

#include "winconst.h"

#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <climits>
#include <cwchar>
#include <memory>
#include <string>
#include <vector>

#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef UNICODE
#define UNICODE
#endif

#define CALLBACK
#define WINAPI
#define APIENTRY
#define STDMETHODCALLTYPE
#define afx_msg
#define AFX_CDECL
#define __cdecl
#define __stdcall
#define __RPC__out
#define _T(x) L##x
#define TEXT(x) L##x
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif

using BOOL = int;
using INT = int;
using UINT = unsigned int;
using BYTE = uint8_t;
using WORD = uint16_t;
using DWORD = uint32_t;
using ULONG = uint32_t;
using LONG = int32_t;
using SHORT = int16_t;
using USHORT = uint16_t;
using DWORD64 = uint64_t;
using DWORDLONG = uint64_t;
using LONGLONG = int64_t;
using ULONGLONG = uint64_t;
using LCID = uint32_t;
using LANGID = uint16_t;
using COLORREF = uint32_t;
using HRESULT = int32_t;
using INT_PTR = intptr_t;
using UINT_PTR = uintptr_t;
using LONG_PTR = intptr_t;
using ULONG_PTR = uintptr_t;
using DWORD_PTR = uintptr_t;
using SIZE_T = size_t;
using WPARAM = uintptr_t;
using LPARAM = intptr_t;
using LRESULT = intptr_t;
using CHAR = char;
using WCHAR = wchar_t;
using TCHAR = wchar_t;
using LPSTR = char *;
using LPCSTR = const char *;
using LPWSTR = wchar_t *;
using LPCWSTR = const wchar_t *;
using LPTSTR = wchar_t *;
using LPCTSTR = const wchar_t *;
using LPBYTE = BYTE *;
using BSTR = wchar_t *;
using PVOID = void *;
using LPVOID = void *;
using HANDLE = void *;
using HGLOBAL = void *;
using HDROP = struct HDROP__ *;
using HWND = struct HWND__ *;
using HDC = struct DeviceContext *;
using HMENU = struct HMENU__ *;
using HACCEL = struct HACCEL__ *;
using HINSTANCE = struct HINSTANCE__ *;
using HMODULE = HINSTANCE;
using HHOOK = struct HHOOK__ *;
using HKL = struct HKL__ *;
using HMONITOR = struct HMONITOR__ *;
using HIMAGELIST = struct HIMAGELIST__ *;
using HTREEITEM = struct HTREEITEM__ *;

// Everything that can be selected into a device context
struct GdiObject { virtual ~GdiObject() = default; bool stock = false; };
struct PenObject; struct BrushObject; struct FontObject; struct BitmapObject; struct RegionObject;
struct IconObject; struct CursorObject;
using HGDIOBJ = GdiObject *;
using HPEN = PenObject *;
using HBRUSH = BrushObject *;
using HFONT = FontObject *;
using HBITMAP = BitmapObject *;
using HRGN = RegionObject *;
using HICON = IconObject *;
using HCURSOR = CursorObject *;

#define INVALID_HANDLE_VALUE (reinterpret_cast<HANDLE>(intptr_t(-1)))
#define HWND_TOP (static_cast<HWND>(nullptr))
#define HWND_DESKTOP (static_cast<HWND>(nullptr))
#define HWND_TOPMOST (reinterpret_cast<HWND>(intptr_t(-1)))
#define HWND_BOTTOM (reinterpret_cast<HWND>(intptr_t(1)))
#define LPSTR_TEXTCALLBACK (reinterpret_cast<LPTSTR>(intptr_t(-1)))
#define MAKEINTRESOURCE(id) (reinterpret_cast<LPCTSTR>(static_cast<uintptr_t>(static_cast<WORD>(id))))
#define IS_INTRESOURCE(p) ((reinterpret_cast<uintptr_t>(p) >> 16) == 0)
#define IDI_EXCLAMATION MAKEINTRESOURCE(32515)
#define IDI_QUESTION MAKEINTRESOURCE(32514)
#define IDI_INFORMATION MAKEINTRESOURCE(32516)
#define IDC_ARROW MAKEINTRESOURCE(32512)
#define IDC_IBEAM MAKEINTRESOURCE(32513)
#define IDC_WAIT MAKEINTRESOURCE(32514)
#define IDC_CROSS MAKEINTRESOURCE(32515)
#define IDC_SIZEWE MAKEINTRESOURCE(32644)
#define IDC_SIZENS MAKEINTRESOURCE(32645)
#define IDC_NO MAKEINTRESOURCE(32648)
#define IDC_HAND MAKEINTRESOURCE(32649)

#define LOWORD(l) (static_cast<WORD>(static_cast<DWORD_PTR>(l) & 0xFFFF))
#define HIWORD(l) (static_cast<WORD>((static_cast<DWORD_PTR>(l) >> 16) & 0xFFFF))
#define LOBYTE(w) (static_cast<BYTE>(static_cast<DWORD_PTR>(w) & 0xFF))
#define HIBYTE(w) (static_cast<BYTE>((static_cast<DWORD_PTR>(w) >> 8) & 0xFF))
#define MAKEWORD(a, b) (static_cast<WORD>(static_cast<BYTE>(a) | (static_cast<WORD>(static_cast<BYTE>(b)) << 8)))
#define MAKELONG(a, b) (static_cast<LONG>(static_cast<DWORD>(static_cast<WORD>(a)) | (static_cast<DWORD>(static_cast<WORD>(b)) << 16)))
#define MAKEWPARAM(a, b) (static_cast<WPARAM>(static_cast<DWORD>(MAKELONG(a, b))))
#define MAKELPARAM(a, b) (static_cast<LPARAM>(static_cast<DWORD>(MAKELONG(a, b))))
#define GET_X_LPARAM(lp) (static_cast<int>(static_cast<short>(LOWORD(lp))))
#define GET_Y_LPARAM(lp) (static_cast<int>(static_cast<short>(HIWORD(lp))))
#define RGB(r, g, b) (static_cast<COLORREF>(static_cast<BYTE>(r) | (static_cast<WORD>(static_cast<BYTE>(g)) << 8) | (static_cast<DWORD>(static_cast<BYTE>(b)) << 16)))
#define GetRValue(c) (static_cast<BYTE>(c))
#define GetGValue(c) (static_cast<BYTE>((c) >> 8))
#define GetBValue(c) (static_cast<BYTE>((c) >> 16))
#define CLR_NONE 0xFFFFFFFFu
#define CLR_INVALID 0xFFFFFFFFu
#define SUCCEEDED(hr) (static_cast<HRESULT>(hr) >= 0)
#define FAILED(hr) (static_cast<HRESULT>(hr) < 0)
#define _countof(a) (sizeof(a) / sizeof((a)[0]))

inline constexpr HRESULT S_OK = 0;
inline constexpr HRESULT S_FALSE = 1;
inline constexpr HRESULT E_NOTIMPL = static_cast<HRESULT>(0x80004001);
inline constexpr HRESULT E_NOINTERFACE = static_cast<HRESULT>(0x80004002);
inline constexpr HRESULT E_FAIL = static_cast<HRESULT>(0x80004005);

struct POINT { LONG x, y; };
struct SIZE { LONG cx, cy; };
struct RECT { LONG left, top, right, bottom; };
using LPRECT = RECT *;
using LPCRECT = const RECT *;
using LPPOINT = POINT *;
struct FILETIME { DWORD dwLowDateTime, dwHighDateTime; };
struct MSG { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; };
struct NMHDR { HWND hwndFrom; UINT_PTR idFrom; UINT code; };
using LPNMHDR = NMHDR *;
struct TOOLINFO { UINT cbSize, uFlags; HWND hwnd; UINT_PTR uId; RECT rect; HINSTANCE hinst; LPTSTR lpszText; LPARAM lParam; };
struct TOOLTIPTEXT { NMHDR hdr; LPTSTR lpszText; TCHAR szText[80]; HINSTANCE hinst; UINT uFlags; LPARAM lParam; };
struct VARIANT { WORD vt; LONG lVal; };
struct RGBQUAD { BYTE rgbBlue, rgbGreen, rgbRed, rgbReserved; };
struct BITMAPINFOHEADER { DWORD biSize; LONG biWidth, biHeight; WORD biPlanes, biBitCount; DWORD biCompression, biSizeImage; LONG biXPelsPerMeter, biYPelsPerMeter; DWORD biClrUsed, biClrImportant; };
using LPBITMAPINFOHEADER = BITMAPINFOHEADER *;
struct BITMAPINFO { BITMAPINFOHEADER bmiHeader; RGBQUAD bmiColors[1]; };
using LPBITMAPINFO = BITMAPINFO *;
struct BITMAP { LONG bmType, bmWidth, bmHeight, bmWidthBytes; WORD bmPlanes, bmBitsPixel; void *bmBits; };
struct LOGFONT { LONG lfHeight, lfWidth, lfEscapement, lfOrientation, lfWeight; BYTE lfItalic, lfUnderline, lfStrikeOut, lfCharSet, lfOutPrecision, lfClipPrecision, lfQuality, lfPitchAndFamily; TCHAR lfFaceName[LF_FACESIZE]; };
struct NONCLIENTMETRICS { UINT cbSize; int iBorderWidth, iScrollWidth, iScrollHeight, iCaptionWidth, iCaptionHeight; LOGFONT lfCaptionFont; int iSmCaptionWidth, iSmCaptionHeight; LOGFONT lfSmCaptionFont; int iMenuWidth, iMenuHeight; LOGFONT lfMenuFont, lfStatusFont, lfMessageFont; int iPaddedBorderWidth; };
struct TEXTMETRIC { LONG tmHeight, tmAscent, tmDescent, tmInternalLeading, tmExternalLeading, tmAveCharWidth, tmMaxCharWidth; };
struct PAINTSTRUCT { HDC hdc; BOOL fErase; RECT rcPaint; };
struct SCROLLINFO { UINT cbSize, fMask; int nMin, nMax; UINT nPage; int nPos, nTrackPos; };
using LPSCROLLINFO = SCROLLINFO *;
struct WINDOWPLACEMENT { UINT length, flags, showCmd; POINT ptMinPosition, ptMaxPosition; RECT rcNormalPosition; };
struct WINDOWPOS { HWND hwnd, hwndInsertAfter; int x, y, cx, cy; UINT flags; };
struct NCCALCSIZE_PARAMS { RECT rgrc[3]; WINDOWPOS *lppos; };
struct CREATESTRUCT { LPVOID lpCreateParams; HINSTANCE hInstance; HMENU hMenu; HWND hwndParent; int cy, cx, y, x; LONG style; LPCTSTR lpszName, lpszClass; DWORD dwExStyle; };
using LPCREATESTRUCT = CREATESTRUCT *;
struct COMBOBOXEXITEM { UINT mask; INT_PTR iItem; LPTSTR pszText; int cchTextMax, iImage, iSelectedImage, iOverlay, iIndent; LPARAM lParam; };
struct UDACCEL { UINT nSec, nInc; };
struct DRAWITEMSTRUCT { UINT CtlType, CtlID, itemID, itemAction, itemState; HWND hwndItem; HDC hDC; RECT rcItem; ULONG_PTR itemData; };
using LPDRAWITEMSTRUCT = DRAWITEMSTRUCT *;
struct MEASUREITEMSTRUCT { UINT CtlType, CtlID, itemID, itemWidth, itemHeight; ULONG_PTR itemData; };
using LPMEASUREITEMSTRUCT = MEASUREITEMSTRUCT *;
struct TCITEM { UINT mask; DWORD dwState, dwStateMask; LPTSTR pszText; int cchTextMax, iImage; LPARAM lParam; };
using TC_ITEM = TCITEM;
struct LVITEM { UINT mask; int iItem, iSubItem; UINT state, stateMask; LPTSTR pszText; int cchTextMax, iImage; LPARAM lParam; int iIndent, iGroupId; };
using LVITEMW = LVITEM;
struct LVGROUP { UINT cbSize, mask; LPTSTR pszHeader; int cchHeader; LPTSTR pszFooter; int cchFooter, iGroupId; UINT stateMask, state, uAlign; };
using LV_ITEM = LVITEM;
struct NMLVDISPINFO { NMHDR hdr; LVITEM item; };
using LV_DISPINFO = NMLVDISPINFO;
struct NMCUSTOMDRAW { NMHDR hdr; DWORD dwDrawStage; HDC hdc; RECT rc; DWORD_PTR dwItemSpec; UINT uItemState; LPARAM lItemlParam; };
struct NMLVCUSTOMDRAW { NMCUSTOMDRAW nmcd; COLORREF clrText, clrTextBk; int iSubItem; };
struct TVITEM { UINT mask; HTREEITEM hItem; UINT state, stateMask; LPTSTR pszText; int cchTextMax, iImage, iSelectedImage, cChildren; LPARAM lParam; };
struct NMTREEVIEW { NMHDR hdr; UINT action; TVITEM itemOld, itemNew; POINT ptDrag; };
using LPNMTREEVIEW = NMTREEVIEW *;
struct NMTVDISPINFO { NMHDR hdr; TVITEM item; };
struct NMLISTVIEW { NMHDR hdr; int iItem, iSubItem; UINT uNewState, uOldState, uChanged; POINT ptAction; LPARAM lParam; };
struct NMITEMACTIVATE { NMHDR hdr; int iItem, iSubItem; UINT uNewState, uOldState, uChanged; POINT ptAction; LPARAM lParam; UINT uKeyFlags; };
struct TBBUTTON { int iBitmap, idCommand; BYTE fsState, fsStyle; DWORD_PTR dwData; INT_PTR iString; };
struct TBBUTTONINFO { UINT cbSize; DWORD dwMask; int idCommand, iImage; BYTE fsState, fsStyle; WORD cx; DWORD_PTR lParam; LPTSTR pszText; int cchText; };
struct NMTOOLBAR { NMHDR hdr; int iItem; TBBUTTON tbButton; int cchText; LPTSTR pszText; RECT rcButton; };
struct MENUITEMINFO { UINT cbSize, fMask, fType, fState, wID; HMENU hSubMenu; HBITMAP hbmpChecked, hbmpUnchecked; ULONG_PTR dwItemData; LPTSTR dwTypeData; UINT cch; HBITMAP hbmpItem; };
struct WIN32_FIND_DATA { DWORD dwFileAttributes, nFileSizeHigh, nFileSizeLow; FILETIME ftLastWriteTime; char cFileName[1024]; };
struct COMBOBOXINFO { DWORD cbSize; RECT rcItem, rcButton; DWORD stateButton; HWND hwndCombo, hwndItem, hwndList; };
struct KEYBDINPUT { WORD wVk, wScan; DWORD dwFlags, time; ULONG_PTR dwExtraInfo; };
struct INPUT { DWORD type; KEYBDINPUT ki; };
#define INPUT_KEYBOARD 1
#define KEYEVENTF_KEYUP 2
struct GUID { uint32_t Data1; uint16_t Data2, Data3; uint8_t Data4[8]; };
inline bool operator==(const GUID &a, const GUID &b) { return !std::memcmp(&a, &b, sizeof(GUID)); }
using IID = GUID;
using REFIID = const IID &;
using CLSID = GUID;

struct PenObject : GdiObject { int style = PS_SOLID, width = 1; COLORREF color = 0; bool useDC = false; };
struct BrushObject : GdiObject { COLORREF color = 0; bool null = false, useDC = false, halftone = false; };
struct FontObject : GdiObject { LOGFONT font{}; };
struct BitmapObject : GdiObject { std::shared_ptr<void> image; int bitsPerPixel = 32; void *bits = nullptr; BITMAPINFOHEADER header{}; std::vector<RGBQUAD> colors; std::vector<uint8_t> data; };
struct RegionObject : GdiObject { RECT rect{}; };
struct IconObject : GdiObject { std::shared_ptr<void> image; };
struct CursorObject : GdiObject { std::shared_ptr<void> cursor; };

struct MENUBARINFO { DWORD cbSize; RECT rcBar; HMENU hMenu; HWND hwndMenu; BOOL fBarFocused, fFocused; };
struct MINMAXINFO { POINT ptReserved, ptMaxSize, ptMaxPosition, ptMinTrackSize, ptMaxTrackSize; };
struct EXCEPTION_RECORD;
struct _EXCEPTION_POINTERS;
struct MEMORYSTATUSEX { DWORD dwLength, dwMemoryLoad; uint64_t ullTotalPhys, ullAvailPhys, ullTotalPageFile, ullAvailPageFile, ullTotalVirtual, ullAvailVirtual, ullAvailExtendedVirtual; };
using HRSRC = struct HRSRC__ *;
using HDWP = HANDLE;

using WNDPROC = LRESULT (*)(HWND, UINT, WPARAM, LPARAM);
using HOOKPROC = LRESULT (*)(int, WPARAM, LPARAM);
using TIMERPROC = void (*)(HWND, UINT, UINT_PTR, DWORD);

////////////////////////////////////////////////////////////////////////////////
// Windows

LRESULT SendMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
inline LRESULT SendMessageW(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) { return SendMessage(hwnd, message, wParam, lParam); }
BOOL PostMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
BOOL SendNotifyMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
BOOL PeekMessage(MSG *msg, HWND hwnd, UINT first, UINT last, UINT remove);
BOOL TranslateMessage(const MSG *msg);
LRESULT DispatchMessage(const MSG *msg);
DWORD GetMessagePos();
LONG GetMessageTime();
LPARAM GetMessageExtraInfo();
LPARAM SetMessageExtraInfo(LPARAM info);

BOOL IsWindow(HWND hwnd);
BOOL IsWindowVisible(HWND hwnd);
BOOL IsWindowEnabled(HWND hwnd);
BOOL IsChild(HWND parent, HWND child);
BOOL IsIconic(HWND hwnd);
BOOL IsZoomed(HWND hwnd);
HWND GetParent(HWND hwnd);
HWND GetFocus();
HWND SetFocus(HWND hwnd);
HWND GetActiveWindow();
HWND GetForegroundWindow();
HWND GetCapture();
HWND SetCapture(HWND hwnd);
BOOL ReleaseCapture();
HWND GetWindow(HWND hwnd, UINT cmd);
HWND GetDlgItem(HWND hwnd, int id);
int GetDlgCtrlID(HWND hwnd);
HWND GetNextDlgTabItem(HWND dialog, HWND ctrl, BOOL previous);
BOOL ShowWindow(HWND hwnd, int cmd);
BOOL EnumChildWindows(HWND parent, BOOL (*proc)(HWND, LPARAM), LPARAM param);
BOOL EnableWindow(HWND hwnd, BOOL enable);
BOOL DestroyWindow(HWND hwnd);
BOOL SetWindowPos(HWND hwnd, HWND after, int x, int y, int cx, int cy, UINT flags);
BOOL MoveWindow(HWND hwnd, int x, int y, int cx, int cy, BOOL repaint);
HANDLE BeginDeferWindowPos(int count);
HANDLE DeferWindowPos(HANDLE info, HWND hwnd, HWND after, int x, int y, int cx, int cy, UINT flags);
BOOL EndDeferWindowPos(HANDLE info);
BOOL GetClientRect(HWND hwnd, RECT *rect);
BOOL GetWindowRect(HWND hwnd, RECT *rect);
HWND GetDesktopWindow();
HWND SetParent(HWND hwnd, HWND parent);
BOOL GetComboBoxInfo(HWND hwnd, COMBOBOXINFO *info);
BOOL GetWindowPlacement(HWND hwnd, WINDOWPLACEMENT *placement);
BOOL SetWindowPlacement(HWND hwnd, const WINDOWPLACEMENT *placement);
BOOL AdjustWindowRectEx(RECT *rect, DWORD style, BOOL menu, DWORD exStyle);
BOOL ClientToScreen(HWND hwnd, POINT *pt);
BOOL ScreenToClient(HWND hwnd, POINT *pt);
int MapWindowPoints(HWND from, HWND to, POINT *points, UINT count);
BOOL InvalidateRect(HWND hwnd, const RECT *rect, BOOL erase);
BOOL UpdateWindow(HWND hwnd);
int GetWindowText(HWND hwnd, TCHAR *buffer, int size);
BOOL SetWindowText(HWND hwnd, const TCHAR *text);
BOOL SetWindowText(HWND hwnd, const char *nativePath);
int GetClassName(HWND hwnd, TCHAR *buffer, int size);
LONG_PTR GetWindowLongPtr(HWND hwnd, int index);
LONG_PTR SetWindowLongPtr(HWND hwnd, int index, LONG_PTR value);
UINT_PTR SetTimer(HWND hwnd, UINT_PTR id, UINT elapse, TIMERPROC proc);
BOOL KillTimer(HWND hwnd, UINT_PTR id);
int GetScrollPos(HWND hwnd, int bar);
BOOL GetMenuBarInfo(HWND hwnd, LONG object, LONG item, MENUBARINFO *info);
using FARPROC = void (*)();
HMODULE LoadLibrary(const char *path);  // VstNative.cpp
BOOL FreeLibrary(HMODULE library);
FARPROC GetProcAddress(HMODULE library, const char *name);
int SHCreateDirectoryEx(HWND, const char *path, const void *);
inline LONG GetWindowLong(HWND hwnd, int index) { return static_cast<LONG>(GetWindowLongPtr(hwnd, index)); }
inline LONG SetWindowLong(HWND hwnd, int index, LONG value) { return static_cast<LONG>(SetWindowLongPtr(hwnd, index, value)); }

////////////////////////////////////////////////////////////////////////////////
// Input, menus

SHORT GetKeyState(int vk);
HWND WindowFromPoint(POINT pt);
SHORT GetAsyncKeyState(int vk);
BOOL GetKeyboardState(BYTE *state);
UINT MapVirtualKey(UINT code, UINT type);
UINT MapVirtualKeyEx(UINT code, UINT type, HKL layout);
int GetKeyNameText(LONG lParam, TCHAR *buffer, int size);
int ToUnicode(UINT vk, UINT scan, const BYTE *state, WCHAR *buffer, int size, UINT flags);
int ToUnicodeEx(UINT vk, UINT scan, const BYTE *state, WCHAR *buffer, int size, UINT flags, HKL layout);
HKL GetKeyboardLayout(DWORD thread);
SHORT VkKeyScan(WCHAR c);
inline SHORT VkKeyScanW(WCHAR c) { return VkKeyScan(c); }
SHORT VkKeyScanEx(WCHAR c, HKL layout);
int GetKeyboardLayoutList(int count, HKL *list);
UINT SendInput(UINT count, INPUT *inputs, int size);
BOOL GetCursorPos(POINT *pt);
BOOL SetCursorPos(int x, int y);
HCURSOR SetCursor(HCURSOR cursor);
HICON LoadIcon(HINSTANCE instance, LPCTSTR name);
HANDLE LoadImage(HINSTANCE instance, LPCTSTR name, UINT type, int cx, int cy, UINT flags);  // Only icons of the system
using PCWSTR = LPCWSTR;
#define MAKEINTRESOURCEW(id) MAKEINTRESOURCE(id)
struct TPMPARAMS { UINT cbSize; RECT rcExclude; };
BOOL DestroyIcon(HICON icon);
HCURSOR LoadCursor(HINSTANCE instance, LPCTSTR name);
int ShowCursor(BOOL show);
HHOOK SetWindowsHookEx(int type, HOOKPROC proc, HINSTANCE instance, DWORD thread);
BOOL UnhookWindowsHookEx(HHOOK hook);
LRESULT CallNextHookEx(HHOOK hook, int code, WPARAM wParam, LPARAM lParam);
#define WH_CBT 5
#define WH_KEYBOARD 2
#define HCBT_SETFOCUS 9

HMENU CreateMenu();
HMENU CreatePopupMenu();
BOOL DestroyMenu(HMENU menu);
BOOL SetMenuDefaultItem(HMENU menu, UINT item, UINT byPosition);
BOOL AppendMenu(HMENU menu, UINT flags, UINT_PTR id, LPCTSTR text);
inline BOOL AppendMenuW(HMENU menu, UINT flags, UINT_PTR id, LPCTSTR text) { return AppendMenu(menu, flags, id, text); }
BOOL InsertMenu(HMENU menu, UINT pos, UINT flags, UINT_PTR id, LPCTSTR text);
BOOL ModifyMenu(HMENU menu, UINT pos, UINT flags, UINT_PTR id, LPCTSTR text);
BOOL RemoveMenu(HMENU menu, UINT pos, UINT flags);
BOOL DeleteMenu(HMENU menu, UINT pos, UINT flags);
DWORD CheckMenuItem(HMENU menu, UINT id, UINT flags);
BOOL EnableMenuItem(HMENU menu, UINT id, UINT flags);
HMENU GetSubMenu(HMENU menu, int pos);
int GetMenuItemCount(HMENU menu);
UINT GetMenuItemID(HMENU menu, int pos);
UINT GetMenuState(HMENU menu, UINT id, UINT flags);
int GetMenuString(HMENU menu, UINT id, TCHAR *buffer, int size, UINT flags);
BOOL TrackPopupMenu(HMENU menu, UINT flags, int x, int y, int reserved, HWND hwnd, const RECT *rect);
BOOL DrawMenuBar(HWND hwnd);

////////////////////////////////////////////////////////////////////////////////
// Drawing

HDC GetDC(HWND hwnd);
HDC GetWindowDC(HWND hwnd);
BOOL TransparentBlt(HDC dest, int x, int y, int w, int h, HDC src, int sx, int sy, int sw, int sh, UINT transparent);
int ReleaseDC(HWND hwnd, HDC dc);
HDC CreateCompatibleDC(HDC dc);
BOOL DeleteDC(HDC dc);
int GetDeviceCaps(HDC dc, int index);
BOOL GdiFlush();
HGDIOBJ GetStockObject(int index);
HGDIOBJ SelectObject(HDC dc, HGDIOBJ object);
BOOL DeleteObject(HGDIOBJ object);
int GetObject(HGDIOBJ object, int size, void *out);
HPEN CreatePen(int style, int width, COLORREF color);
HBRUSH CreateSolidBrush(COLORREF color);
HFONT CreateFontIndirect(const LOGFONT *font);
HBITMAP CreateBitmap(int width, int height, UINT planes, UINT bitsPerPixel, const void *bits);
HBITMAP CreateCompatibleBitmap(HDC dc, int width, int height);
HBITMAP CreateDIBSection(HDC dc, const BITMAPINFO *info, UINT usage, void **bits, HANDLE section, DWORD offset);
HRGN CreateRectRgn(int left, int top, int right, int bottom);
COLORREF SetTextColor(HDC dc, COLORREF color);
COLORREF SetBkColor(HDC dc, COLORREF color);
int SetBkMode(HDC dc, int mode);
COLORREF SetDCBrushColor(HDC dc, COLORREF color);
COLORREF SetDCPenColor(HDC dc, COLORREF color);
UINT SetTextAlign(HDC dc, UINT align);
int SaveDC(HDC dc);
BOOL RestoreDC(HDC dc, int state);
int IntersectClipRect(HDC dc, int left, int top, int right, int bottom);
int ExcludeClipRect(HDC dc, int left, int top, int right, int bottom);
int SelectClipRgn(HDC dc, HRGN region);
int GetClipBox(HDC dc, RECT *rect);
BOOL RectVisible(HDC dc, const RECT *rect);
BOOL MoveToEx(HDC dc, int x, int y, POINT *old);
BOOL LineTo(HDC dc, int x, int y);
BOOL Polygon(HDC dc, const POINT *points, int count);
BOOL Polyline(HDC dc, const POINT *points, int count);
BOOL Rectangle(HDC dc, int left, int top, int right, int bottom);
BOOL Ellipse(HDC dc, int left, int top, int right, int bottom);
COLORREF SetPixel(HDC dc, int x, int y, COLORREF color);
int FillRect(HDC dc, const RECT *rect, HBRUSH brush);
int FrameRect(HDC dc, const RECT *rect, HBRUSH brush);
BOOL InvertRect(HDC dc, const RECT *rect);
BOOL PatBlt(HDC dc, int x, int y, int w, int h, DWORD rop);
BOOL DrawFocusRect(HDC dc, const RECT *rect);
BOOL DrawFrameControl(HDC dc, RECT *rect, UINT type, UINT state);
BOOL DrawEdge(HDC dc, RECT *rect, UINT edge, UINT flags);
BOOL BitBlt(HDC dest, int x, int y, int w, int h, HDC src, int sx, int sy, DWORD rop);
BOOL StretchBlt(HDC dest, int x, int y, int w, int h, HDC src, int sx, int sy, int sw, int sh, DWORD rop);
int SetDIBitsToDevice(HDC dc, int x, int y, DWORD w, DWORD h, int sx, int sy, UINT startScan, UINT lines, const void *bits, const BITMAPINFO *info, UINT usage);
int SetDIBits(HDC dc, HBITMAP bitmap, UINT start, UINT lines, const void *bits, const BITMAPINFO *info, UINT usage);
BOOL ImageList_RemoveAll(HIMAGELIST list);
BOOL ImageList_SetIconSize(HIMAGELIST list, int cx, int cy);
int StretchDIBits(HDC dc, int x, int y, int w, int h, int sx, int sy, int sw, int sh, const void *bits, const BITMAPINFO *info, UINT usage, DWORD rop);
int DrawText(HDC dc, LPCTSTR text, int length, RECT *rect, UINT format);
int DrawTextW(HDC dc, LPCWSTR text, int length, RECT *rect, UINT format);
int DrawTextA(HDC dc, LPCSTR text, int length, RECT *rect, UINT format);
BOOL TextOut(HDC dc, int x, int y, LPCTSTR text, int length);
BOOL GetTextExtentPoint32(HDC dc, LPCTSTR text, int length, SIZE *size);
BOOL GetTextMetrics(HDC dc, TEXTMETRIC *metrics);
HBRUSH GetSysColorBrush(int index);
COLORREF GetSysColor(int index);
int GetSystemMetrics(int index);
BOOL SystemParametersInfo(UINT action, UINT param, void *data, UINT flags);

#define SelectBitmap(dc, obj) (static_cast<HBITMAP>(SelectObject(dc, obj)))
#define SelectBrush(dc, obj) (static_cast<HBRUSH>(SelectObject(dc, obj)))
#define SelectPen(dc, obj) (static_cast<HPEN>(SelectObject(dc, obj)))
#define SelectFont(dc, obj) (static_cast<HFONT>(SelectObject(dc, obj)))
#define GetStockBrush(i) (static_cast<HBRUSH>(GetStockObject(i)))
#define GetStockPen(i) (static_cast<HPEN>(GetStockObject(i)))
#define GetStockFont(i) (static_cast<HFONT>(GetStockObject(i)))
#define DeleteBitmap(obj) DeleteObject(obj)
#define DeletePen(obj) DeleteObject(obj)
#define DeleteBrush(obj) DeleteObject(obj)
#define DeleteFont(obj) DeleteObject(obj)

#define EDGE_RAISED 5
#define EDGE_SUNKEN 10
#define EDGE_ETCHED 6
#define BF_LEFT 1
#define BF_TOP 2
#define BF_RIGHT 4
#define BF_BOTTOM 8
#define BF_RECT 15
#define BF_TOPLEFT 3
#define BF_BOTTOMRIGHT 12
#define BF_ADJUST 0x2000
#define BF_MIDDLE 0x800

inline BOOL SetRect(RECT *r, int left, int top, int right, int bottom) { *r = {left, top, right, bottom}; return TRUE; }
inline BOOL SetRectEmpty(RECT *r) { *r = {}; return TRUE; }
inline BOOL IsRectEmpty(const RECT *r) { return r->right <= r->left || r->bottom <= r->top; }
inline BOOL PtInRect(const RECT *r, POINT p) { return p.x >= r->left && p.x < r->right && p.y >= r->top && p.y < r->bottom; }
inline BOOL OffsetRect(RECT *r, int dx, int dy) { r->left += dx; r->right += dx; r->top += dy; r->bottom += dy; return TRUE; }
inline BOOL InflateRect(RECT *r, int dx, int dy) { r->left -= dx; r->right += dx; r->top -= dy; r->bottom += dy; return TRUE; }
BOOL IntersectRect(RECT *out, const RECT *a, const RECT *b);
BOOL UnionRect(RECT *out, const RECT *a, const RECT *b);
BOOL SubtractRect(RECT *out, const RECT *a, const RECT *b);

////////////////////////////////////////////////////////////////////////////////
// System

int MulDiv(int number, int numerator, int denominator);
DWORD GetTickCount();
ULONGLONG GetTickCount64();
DWORD timeGetTime();
void Sleep(DWORD ms);
DWORD GetCurrentThreadId();
DWORD GetCurrentProcessId();
DWORD GetLastError();
[[noreturn]] void ExitProcess(UINT code);
inline BOOL IsDebuggerPresent() { return FALSE; }
inline HANDLE GetCurrentProcess() { return nullptr; }
inline BOOL SetPriorityClass(HANDLE, DWORD) { return TRUE; }
inline UINT midiInGetNumDevs() { return 0; }
// Only used around Windows structured exceptions, which cannot happen here
struct StructuredException { };
#ifndef __try
#define __try try  // GCC's library has it already
#endif
#define __except(filter) catch(const StructuredException &)
HRESULT CoCreateGuid(GUID *guid);

int GetLocaleInfo(LCID locale, UINT type, TCHAR *buffer, int size);
int CompareString(LCID locale, DWORD flags, LPCTSTR a, int lengthA, LPCTSTR b, int lengthB);
int CompareString(LCID locale, DWORD flags, const char *a, int lengthA, const char *b, int lengthB);  // Native paths
#define CSTR_LESS_THAN 1
#define CSTR_EQUAL 2
#define CSTR_GREATER_THAN 3
#define NORM_IGNORECASE 1
#define NORM_IGNOREWIDTH 0x20000
#define SORT_DIGITSASNUMBERS 8

BOOL IsClipboardFormatAvailable(UINT format);
BOOL OpenClipboard(HWND hwnd);
BOOL EmptyClipboard();
BOOL CloseClipboard();
HANDLE GetClipboardData(UINT format);
HANDLE SetClipboardData(UINT format, HANDLE mem);
UINT RegisterClipboardFormat(LPCTSTR name);
HGLOBAL GlobalAlloc(UINT flags, SIZE_T size);
HGLOBAL GlobalFree(HGLOBAL mem);
void *GlobalLock(HGLOBAL mem);
BOOL GlobalUnlock(HGLOBAL mem);
SIZE_T GlobalSize(HGLOBAL mem);

HRSRC FindResource(HMODULE module, LPCTSTR name, LPCTSTR type);
HGLOBAL LoadResource(HMODULE module, HRSRC resource);
void *LockResource(HGLOBAL mem);
DWORD SizeofResource(HMODULE module, HRSRC resource);
BOOL GlobalMemoryStatusEx(MEMORYSTATUSEX *status);
inline LONG InterlockedExchange(LONG volatile *target, LONG value) { return __atomic_exchange_n(target, value, __ATOMIC_SEQ_CST); }

// .ini files. Paths are native file names here.
BOOL WritePrivateProfileString(LPCTSTR section, LPCTSTR key, LPCTSTR value, const char *file);
BOOL WritePrivateProfileSection(LPCTSTR section, LPCTSTR values, const char *file);
BOOL WritePrivateProfileStruct(LPCTSTR section, LPCTSTR key, void *data, UINT size, const char *file);
DWORD GetPrivateProfileString(LPCTSTR section, LPCTSTR key, LPCTSTR def, TCHAR *buffer, DWORD size, const char *file);
DWORD GetPrivateProfileSection(LPCTSTR section, TCHAR *buffer, DWORD size, const char *file);
DWORD GetPrivateProfileSectionNames(TCHAR *buffer, DWORD size, const char *file);
UINT GetPrivateProfileInt(LPCTSTR section, LPCTSTR key, INT def, const char *file);
BOOL GetPrivateProfileStruct(LPCTSTR section, LPCTSTR key, void *data, UINT size, const char *file);
BOOL CopyFile(const char *from, const char *to, BOOL failIfExists);
BOOL MoveFile(const char *from, const char *to);
BOOL DeleteFile(const char *name);
HANDLE CreateFile(const char *name, DWORD access, DWORD share, void *security, DWORD disposition, DWORD attributes, HANDLE tmpl);
BOOL CloseHandle(HANDLE handle);
DWORD GetFileAttributes(const char *name);

// Events and changes of folders
HANDLE CreateEvent(void *security, BOOL manualReset, BOOL signaled, LPCTSTR name);
BOOL SetEvent(HANDLE event);
HANDLE FindFirstChangeNotification(const char *path, BOOL subtree, DWORD filter);
BOOL FindNextChangeNotification(HANDLE handle);
BOOL FindCloseChangeNotification(HANDLE handle);
DWORD WaitForMultipleObjects(DWORD count, const HANDLE *handles, BOOL all, DWORD timeout);
HANDLE GetCurrentThread();
union ULARGE_INTEGER { struct { DWORD LowPart, HighPart; }; uint64_t QuadPart; };
void GetSystemTimeAsFileTime(FILETIME *time);
BOOL SetThreadPriority(HANDLE thread, int priority);

struct SHFILEOPSTRUCT { HWND hwnd; UINT wFunc; LPCTSTR pFrom, pTo; WORD fFlags; BOOL fAnyOperationsAborted; HANDLE hNameMappings; LPCTSTR lpszProgressTitle; };
int SHFileOperation(SHFILEOPSTRUCT *operation);
std::vector<std::wstring> GetMountedFolders();  // Instead of drives. All of them end with a slash.
HICON GetFolderIcon(LPCTSTR path);
BOOL PathMatchSpec(LPCTSTR file, LPCTSTR pattern);
struct STGMEDIUM { DWORD tymed; HGLOBAL hGlobal; };

HANDLE FindFirstFile(const char *pattern, WIN32_FIND_DATA *data);
BOOL FindNextFile(HANDLE find, WIN32_FIND_DATA *data);
BOOL FindClose(HANDLE find);
HRESULT SHGetFolderPath(HWND hwnd, int folder, HANDLE token, DWORD flags, char *path);
BOOL CreateDirectory(const char *name, void *security);
DWORD ExpandEnvironmentStrings(LPCTSTR from, TCHAR *to, DWORD size);
BOOL RemoveDirectory(const char *name);
DWORD GetCurrentDirectory(DWORD size, char *buffer);
BOOL SetCurrentDirectory(const char *name);
HINSTANCE ShellExecute(HWND hwnd, LPCTSTR verb, const char *file, LPCTSTR parameters, LPCTSTR directory, int show);

int MessageBox(HWND hwnd, LPCTSTR text, LPCTSTR caption, UINT type);
BOOL MessageBeep(UINT type);
UINT DragQueryFile(HDROP drop, UINT index, LPTSTR buffer, UINT size);
inline UINT DragQueryFileW(HDROP drop, UINT index, LPTSTR buffer, UINT size) { return DragQueryFile(drop, index, buffer, size); }
void DragFinish(HDROP drop);
HWND HtmlHelp(HWND hwnd, const char *file, UINT command, DWORD_PTR data);

void OutputDebugString(LPCTSTR text);
void NotifyWinEvent(DWORD event, HWND hwnd, LONG object, LONG child);

////////////////////////////////////////////////////////////////////////////////
// Microsoft C runtime

#define _CVTBUFSIZE (309 + 40)
using errno_t = int;
inline int _tcsncmp(const TCHAR *a, const TCHAR *b, size_t n) { return ::wcsncmp(a, b, n); }
inline int _tcsicmp(const TCHAR *a, const TCHAR *b) { return ::wcscasecmp(a, b); }
double _tcstod(const TCHAR *str, TCHAR **end);
inline int _tstoi(const TCHAR *s) { return static_cast<int>(::wcstol(s, nullptr, 10)); }
inline int _ttoi(const TCHAR *s) { return static_cast<int>(::wcstol(s, nullptr, 10)); }
inline double _tstof(const TCHAR *s) { return _tcstod(s, nullptr); }
// All uses in OpenMPT write into arrays
template <size_t N, typename... Args>
int _stprintf(TCHAR (&buffer)[N], const TCHAR *format, Args... args) { return ::swprintf(buffer, N, format, args...); }
template <typename... Args>
int _sntprintf(TCHAR *buffer, size_t size, const TCHAR *format, Args... args)
{
	std::wstring native{format};  // %s stands for TCHAR here
	for(size_t pos = 0; (pos = native.find(L"%s", pos)) != std::wstring::npos;)
		native.insert(pos + 1, 1, L'l');
	return ::swprintf(buffer, size, native.c_str(), args...);
}
inline TCHAR *_tcscpy(TCHAR *d, const TCHAR *s) { return ::wcscpy(d, s); }
inline BOOL LPtoDP(HDC, POINT *, int) { return TRUE; }  // Dialogs do not scale
inline HRESULT EnableThemeDialogTexture(HWND, DWORD) { return 0; }
using LPINT = int *;
inline TCHAR *_tcscat(TCHAR *d, const TCHAR *s) { return ::wcscat(d, s); }
inline void InitCommonControls() {}
inline HRESULT ResultFromScode(HRESULT hr) { return hr; }
inline TCHAR *_tcsdup(const TCHAR *s) { return ::wcsdup(s); }
inline int _tcscmp(const TCHAR *a, const TCHAR *b) { return ::wcscmp(a, b); }
inline size_t _tcslen(const TCHAR *s) { return ::wcslen(s); }
inline const TCHAR *_tcschr(const TCHAR *s, TCHAR c) { return ::wcschr(s, c); }
inline TCHAR *_tcschr(TCHAR *s, TCHAR c) { return ::wcschr(s, c); }
inline int lstrcmpi(const TCHAR *a, const TCHAR *b) { return ::wcscasecmp(a, b); }
inline int lstrcmpiA(const char *a, const char *b) { return ::strcasecmp(a, b); }
int wsprintf(TCHAR *buffer, const TCHAR *format, ...);
int wsprintfA(char *buffer, const char *format, ...);
double _tcstod(const TCHAR *str, TCHAR **end);  // Always uses '.', independent of the locale
int _ecvt_s(char *buffer, size_t size, double value, int count, int *dec, int *sign);
int _fcvt_s(char *buffer, size_t size, double value, int count, int *dec, int *sign);
template <size_t N>
int _ecvt_s(char (&buffer)[N], double value, int count, int *dec, int *sign) { return _ecvt_s(buffer, N, value, count, dec, sign); }
template <size_t N>
int _fcvt_s(char (&buffer)[N], double value, int count, int *dec, int *sign) { return _fcvt_s(buffer, N, value, count, dec, sign); }

////////////////////////////////////////////////////////////////////////////////
// Taskbar progress, shortcuts: not available

struct IShellLink { HRESULT SetPath(const char *) { return E_NOTIMPL; } HRESULT SetDescription(LPCTSTR) { return E_NOTIMPL; } HRESULT QueryInterface(REFIID, void **) { return E_NOINTERFACE; } ULONG Release() { return 0; } };
struct IPersistFile { HRESULT Save(LPCTSTR, BOOL) { return E_NOTIMPL; } ULONG Release() { return 0; } };
struct ITaskbarList3 { ULONG Release() { return 0; } HRESULT SetProgressValue(HWND, ULONGLONG, ULONGLONG) { return E_NOTIMPL; } HRESULT SetProgressState(HWND, int) { return E_NOTIMPL; } };
inline HRESULT CoCreateInstance(const CLSID &, void *, DWORD, REFIID, void **out) { *out = nullptr; return E_NOINTERFACE; }
inline constexpr GUID CLSID_FolderShortcut{}, CLSID_ShellLink{}, IID_IShellLink{}, IID_IPersistFile{}, CLSID_TaskbarList{}, IID_ITaskbarList3{};
#define TVI_ROOT (reinterpret_cast<HTREEITEM>(intptr_t(-0x10000)))
#define TVI_FIRST (reinterpret_cast<HTREEITEM>(intptr_t(-0x0FFFF)))
#define TVI_LAST (reinterpret_cast<HTREEITEM>(intptr_t(-0x0FFFE)))
#define TVI_SORT (reinterpret_cast<HTREEITEM>(intptr_t(-0x0FFFD)))

// There is no registry
using HKEY = HANDLE;
#define HKEY_LOCAL_MACHINE (static_cast<HKEY>(nullptr))
#define HKEY_CURRENT_USER (static_cast<HKEY>(nullptr))
// The registry only knows the sound bank of the system for MIDI files, which is a SoundFont on Linux
LONG RegOpenKeyEx(HKEY root, LPCTSTR path, DWORD options, DWORD access, HKEY *key);
LONG RegQueryValueEx(HKEY key, LPCTSTR name, DWORD *reserved, DWORD *type, BYTE *data, DWORD *size);
inline LONG RegCloseKey(HKEY) { return 0; }
#define RT_BITMAP MAKEINTRESOURCE(RT_BITMAP_)
#define RT_DIALOG_LAYOUT L"DIALOG_LAYOUT"
