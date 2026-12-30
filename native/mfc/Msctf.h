// Text Services Framework: Windows uses it to tell about keyboard layout changes.
#pragma once
#include "win32.h"
#define TF_INVALID_COOKIE 0xFFFFFFFFu
struct IUnknown { virtual ~IUnknown() = default; virtual HRESULT QueryInterface(REFIID, void **) = 0; virtual ULONG AddRef() = 0; virtual ULONG Release() = 0; };
struct ITfLanguageProfileNotifySink : IUnknown { virtual HRESULT OnLanguageChange(LANGID, BOOL *) = 0; virtual HRESULT OnLanguageChanged() = 0; };
struct ITfInputProcessorProfiles : IUnknown { };
struct ITfSource : IUnknown { virtual HRESULT AdviseSink(REFIID, IUnknown *, DWORD *) = 0; virtual HRESULT UnadviseSink(DWORD) = 0; };
inline constexpr GUID CLSID_TF_InputProcessorProfiles{}, IID_ITfInputProcessorProfiles{}, IID_ITfSource{}, IID_ITfLanguageProfileNotifySink{1, 0, 0, {}}, IID_IUnknown{2, 0, 0, {}};
