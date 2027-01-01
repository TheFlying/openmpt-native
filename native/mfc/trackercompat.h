// Windows-only parts of OpenMPT's own support library, for Linux.
#pragma once

#include "afxwin.h"

namespace mpt
{
using tstring = std::wstring;
using tstring_view = std::wstring_view;
using winstring = std::wstring;
using winstring_view = std::wstring_view;

// Win32 API strings are wide, but native paths are not
struct WinString : std::wstring
{
	WinString(std::wstring s) : std::wstring{std::move(s)} {}
	mpt::ustring ToUString() const { return mpt::transcode<mpt::ustring>(static_cast<const std::wstring &>(*this)); }
	operator mpt::RawPathString() const { return mpt::PathString::FromWide(*this).AsNative(); }
};

template <typename Tsrc>
inline WinString ToWin(Tsrc &&str) { return mpt::transcode<mpt::winstring>(std::forward<Tsrc>(str)); }
template <typename Tencoding, typename Tsrc>
inline WinString ToWin(Tencoding &&from, Tsrc &&str) { return mpt::transcode<mpt::winstring>(std::forward<Tencoding>(from), std::forward<Tsrc>(str)); }

mpt::PathString AbsolutePathToRelative(const mpt::PathString &p, const mpt::PathString &relativeTo);
mpt::PathString RelativePathToAbsolute(const mpt::PathString &p, const mpt::PathString &relativeTo);
using tfmt = fmtT<mpt::tstring>;

// Counterparts of what src/mpt only provides for Windows
class native_fs
{
public:
	bool is_directory(const mpt::PathString &path);
	bool is_file(const mpt::PathString &path);
	bool exists(const mpt::PathString &path);
	mpt::PathString absolute(const mpt::PathString &path);
	bool delete_tree(const mpt::PathString &path);
};

class common_directories
{
public:
	static mpt::PathString get_application_directory();
	static mpt::PathString get_temp_directory();
};

class TemporaryPathname
{
public:
	TemporaryPathname(const mpt::PathString &extension = mpt::PathString::FromUTF8("tmp"));
	mpt::PathString GetPathname() const { return m_path; }
private:
	mpt::PathString m_path;
};

int PathCompareNoCase(const mpt::PathString &a, const mpt::PathString &b);

namespace IO
{
// Locked against other instances of the program
class atomic_shared_file_ref
{
public:
	atomic_shared_file_ref(mpt::PathString filename);
	~atomic_shared_file_ref();
	atomic_shared_file_ref(const atomic_shared_file_ref &) = delete;
	bool is_readonly() const;
	void lock();
	void unlock();
	void lock_shared();
	void unlock_shared();
	std::vector<std::byte> read();
	void write(mpt::const_byte_span data, bool sync = false);
	void sync();
private:
	mpt::PathString m_filename;
	int m_file = -1;
};
}  // namespace IO

namespace OS::Windows
{
enum class Architecture { x86, amd64, arm, arm64 };
#if defined(__aarch64__)
inline Architecture GetProcessArchitecture() { return Architecture::arm64; }
inline mpt::ustring Name(Architecture) { return U_("arm64"); }
#else
inline Architecture GetProcessArchitecture() { return Architecture::amd64; }
inline mpt::ustring Name(Architecture) { return U_("amd64"); }
#endif
}

template <size_t N> auto ReadWinBuf(const wchar_t (&buf)[N]) { return mpt::StringBufRefImpl<std::wstring, const wchar_t>(buf, N); }
template <size_t N> auto WriteWinBuf(wchar_t (&buf)[N]) { return mpt::StringBufRefImpl<std::wstring, wchar_t>(buf, N); }
inline auto ReadWinBuf(const wchar_t *buf, size_t size) { return mpt::StringBufRefImpl<std::wstring, const wchar_t>(buf, size); }
inline auto WriteWinBuf(wchar_t *buf, size_t size) { return mpt::StringBufRefImpl<std::wstring, wchar_t>(buf, size); }

namespace String
{
using mpt::ReadWinBuf;
using mpt::WriteWinBuf;
using mpt::ReadCStringBuf;
using mpt::WriteCStringBuf;
}  // namespace String

namespace log::Trace
{
inline bool Enable(std::size_t) { return false; }
enum class ThreadKind { GUI, Audio, Notify, WatchDir };
inline constexpr auto ThreadKindGUI = ThreadKind::GUI, ThreadKindAudio = ThreadKind::Audio, ThreadKindNotify = ThreadKind::Notify, ThreadKindWatchdir = ThreadKind::WatchDir;
inline void SetThreadId(ThreadKind, uint32) {}
}
}  // namespace mpt

#define MPT_TFORMAT(f) mpt::format_message_typed<mpt::default_formatter, mpt::parse_format_string_argument_count(TEXT(f)), mpt::tstring>(TEXT(f))

namespace Util
{
class MultimediaClock
{
public:
	MultimediaClock() = default;
	MultimediaClock(uint32) {}
	uint32 SetResolution(uint32) { return 1; }
	uint32 GetResolution() const { return 1; }
	uint32 Now() const { return static_cast<uint32>(NowNanoseconds() / 1000000); }
	uint64 NowNanoseconds() const { return static_cast<uint64>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
};
}  // namespace Util

template <typename Tstring>
inline Tstring ParseMaybeNullTerminatedStringFromBufferWithSizeInBytes(const wchar_t *str, size_t size) { return Tstring(str, ::wcsnlen(str, size / sizeof(wchar_t))); }
