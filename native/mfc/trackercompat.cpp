// Windows-only parts of OpenMPT's own support library, for Linux.

#include "stdafx.h"

#include <QFile>
#include <QStandardPaths>

#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <strings.h>
#include <system_error>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace stdfs = std::filesystem;

namespace mpt
{

static std::string Native(const mpt::PathString &path)
{
	const auto native = path.AsNative();
	return {native.begin(), native.end()};
}
static mpt::PathString FromStd(const stdfs::path &path) { return mpt::PathString::FromNative(mpt::RawPathString{path.string().c_str()}); }

mpt::PathString AbsolutePathToRelative(const mpt::PathString &p, const mpt::PathString &relativeTo)
{
	const std::string path = Native(p), base = Native(relativeTo);
	if(path.empty() || base.empty() || path.compare(0, base.size(), base))
		return p;
	return FromStd("./" + path.substr(base.size() + (path.size() > base.size() && path[base.size()] == '/')));
}
mpt::PathString RelativePathToAbsolute(const mpt::PathString &p, const mpt::PathString &relativeTo)
{
	const std::string path = Native(p);
	if(path.compare(0, 2, "./"))
		return p;
	return FromStd(stdfs::path{Native(relativeTo)} / path.substr(2));
}
int PathCompareNoCase(const mpt::PathString &a, const mpt::PathString &b) { return ::strcasecmp(Native(a).c_str(), Native(b).c_str()); }

bool native_fs::is_directory(const mpt::PathString &path) { std::error_code e; return stdfs::is_directory(Native(path), e); }
bool native_fs::is_file(const mpt::PathString &path) { std::error_code e; return stdfs::is_regular_file(Native(path), e); }
bool native_fs::exists(const mpt::PathString &path) { std::error_code e; return stdfs::exists(Native(path), e); }
mpt::PathString native_fs::absolute(const mpt::PathString &path)
{
	std::error_code e;
	const stdfs::path result = stdfs::absolute(Native(path), e);
	return e ? path : FromStd(result.lexically_normal());
}
bool native_fs::delete_tree(const mpt::PathString &path)
{
	const std::string name = Native(path);
	if(name.empty() || !stdfs::path{name}.is_absolute())
		return false;
	std::error_code e;
	stdfs::remove_all(name, e);
	return !e;
}

mpt::PathString common_directories::get_application_directory()
{
	std::error_code e;
#ifdef __ANDROID__
	return FromStd(QFile::encodeName(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/program/").toStdString());  // Filled by SetUpAndroid
#endif
	return FromStd(stdfs::read_symlink("/proc/self/exe", e).parent_path().string() + "/");
}
mpt::PathString common_directories::get_temp_directory()
{
	std::error_code e;
	const stdfs::path path = stdfs::temp_directory_path(e);
	return FromStd((e ? stdfs::path{"/tmp"} : path) / "");
}

TemporaryPathname::TemporaryPathname(const mpt::PathString &extension)
{
	// The file is created right away so that no other program can take the name
	const std::string suffix = "." + Native(extension);
	std::string name = Native(common_directories::get_temp_directory()) + "OpenMPT_XXXXXX" + suffix;
	const int file = ::mkstemps(name.data(), static_cast<int>(suffix.size()));
	if(file < 0)
		throw std::system_error{errno, std::generic_category(), "Cannot create a temporary file"};
	::close(file);
	m_path = FromStd(name);
}

namespace IO
{
static void Check(bool ok, const char *what)
{
	if(!ok)
		throw std::system_error{errno, std::generic_category(), what};
}
atomic_shared_file_ref::atomic_shared_file_ref(mpt::PathString filename)
	: m_filename{std::move(filename)}
{
	m_file = ::open(Native(m_filename).c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0666);
	if(m_file < 0)
		m_file = ::open(Native(m_filename).c_str(), O_RDONLY | O_CLOEXEC);
}
atomic_shared_file_ref::~atomic_shared_file_ref()
{
	if(m_file >= 0)
		::close(m_file);
}
bool atomic_shared_file_ref::is_readonly() const { return m_file < 0 || (::fcntl(m_file, F_GETFL) & O_ACCMODE) == O_RDONLY; }
void atomic_shared_file_ref::lock() { if(m_file >= 0) ::flock(m_file, LOCK_EX); }
void atomic_shared_file_ref::unlock() { if(m_file >= 0) ::flock(m_file, LOCK_UN); }
void atomic_shared_file_ref::lock_shared() { if(m_file >= 0) ::flock(m_file, LOCK_SH); }
void atomic_shared_file_ref::unlock_shared() { unlock(); }
std::vector<std::byte> atomic_shared_file_ref::read()
{
	std::vector<std::byte> data;
	if(m_file < 0)
		return data;
	struct stat info;
	Check(!::fstat(m_file, &info), "Cannot read settings");
	data.resize(static_cast<size_t>(info.st_size));
	size_t pos = 0;
	while(pos < data.size())
	{
		const ssize_t count = ::pread(m_file, data.data() + pos, data.size() - pos, static_cast<off_t>(pos));
		if(count < 0 && errno == EINTR)
			continue;
		Check(count >= 0, "Cannot read settings");
		if(!count)
			break;
		pos += static_cast<size_t>(count);
	}
	data.resize(pos);
	return data;
}
void atomic_shared_file_ref::write(mpt::const_byte_span data, bool doSync)
{
	if(is_readonly())
		throw std::runtime_error{"The settings file cannot be written"};
	size_t pos = 0;
	while(pos < data.size())
	{
		const ssize_t count = ::pwrite(m_file, data.data() + pos, data.size() - pos, static_cast<off_t>(pos));
		if(count < 0 && errno == EINTR)
			continue;
		Check(count > 0, "Cannot write settings");
		pos += static_cast<size_t>(count);
	}
	// Only now, so that a full disk does not destroy the old contents completely
	Check(!::ftruncate(m_file, static_cast<off_t>(data.size())), "Cannot write settings");
	if(doSync)
		sync();
}
void atomic_shared_file_ref::sync() { if(m_file >= 0) ::fsync(m_file); }
}  // namespace IO

}  // namespace mpt
