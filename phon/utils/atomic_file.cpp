/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne <jeychenne@gmail.com>                                                       *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see atomic_file.hpp.                                                                                       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <phon/engine/base/file_system.hpp>
#include <phon/utils/atomic_file.hpp>

#if PHON_WINDOWS
#	ifndef NOMINMAX
#		define NOMINMAX
#	endif
#	include <windows.h>
#	include <fcntl.h>
#	include <io.h>
#else
#	include <climits>
#	include <cstdlib>
#	include <fcntl.h>
#	include <sys/stat.h>
#	include <unistd.h>
#endif

namespace phonometrica {

namespace {

std::string to_std(const String &s)
{
	return std::string(s.data(), size_t(s.size()));
}

// A short random-looking suffix for the temporary file. Uniqueness is guaranteed by the exclusive creation of the
// file (we retry on a collision), so this only has to make collisions unlikely.
std::string random_suffix()
{
	static std::atomic<uint64_t> counter{0};
	uint64_t x = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
	x ^= (counter.fetch_add(1) + 1) * 0x9E3779B97F4A7C15ull;
	x ^= uint64_t(reinterpret_cast<uintptr_t>(&counter)) << 7;
	// splitmix64 finaliser
	x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
	x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
	x ^= x >> 31;

	static const char digits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
	std::string s;
	for (int i = 0; i < 8; i++)
	{
		s.push_back(digits[x % 36]);
		x /= 36;
	}
	return s;
}

// Split a path into its directory (with a trailing separator, or empty) and its file name.
void split_path(const std::string &path, std::string &dir, std::string &name)
{
#if PHON_WINDOWS
	auto pos = path.find_last_of("/\\");
#else
	auto pos = path.find_last_of('/');
#endif
	if (pos == std::string::npos)
	{
		dir.clear();
		name = path;
	}
	else
	{
		dir = path.substr(0, pos + 1);
		name = path.substr(pos + 1);
	}
}

#if PHON_WINDOWS

std::wstring wide(const std::string &s)
{
	return String::to_wide(std::string_view(s));
}

std::string windows_error(DWORD code)
{
	wchar_t *buffer = nullptr;
	DWORD len = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
	                           nullptr, code, 0, reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
	std::string msg;
	if (len && buffer)
	{
		std::wstring w(buffer, len);
		while (!w.empty() && (w.back() == L'\n' || w.back() == L'\r' || w.back() == L' ' || w.back() == L'.'))
			w.pop_back();
		msg = to_std(String(w));
	}
	if (buffer)
		LocalFree(buffer);
	if (msg.empty())
		msg = "system error " + std::to_string(code);
	return msg;
}

#endif

} // namespace


AtomicFile::AtomicFile(const String &path) :
	m_path(path), m_file(nullptr, true)
{
	if (path.empty())
		throw SaveError("Cannot save a file with an empty path");

	m_target = to_std(path);

#if PHON_WINDOWS
	auto wtarget = wide(m_target);
	DWORD attributes = GetFileAttributesW(wtarget.c_str());
	if (attributes != INVALID_FILE_ATTRIBUTES)
	{
		if (attributes & FILE_ATTRIBUTE_DIRECTORY)
			fail("it is a directory");
		if (attributes & FILE_ATTRIBUTE_READONLY)
			fail("the file is read-only");
	}
#else
	// Replace the file a symbolic link points to, not the link itself.
	struct stat st;
	if (lstat(m_target.c_str(), &st) == 0 && S_ISLNK(st.st_mode))
	{
		char resolved[PATH_MAX];
		if (realpath(m_target.c_str(), resolved))
			m_target = resolved;
	}

	bool exists = (stat(m_target.c_str(), &st) == 0);
	if (exists)
	{
		if (S_ISDIR(st.st_mode))
			fail("it is a directory");
		if (access(m_target.c_str(), W_OK) != 0)
			fail(errno == EACCES || errno == EPERM || errno == EROFS ? "the file is read-only" : std::strerror(errno));
	}
#endif

	std::string dir, name;
	split_path(m_target, dir, name);
	std::FILE *fp = nullptr;

	for (int attempt = 0; attempt < 100 && !fp; attempt++)
	{
#if PHON_WINDOWS
		// Not hidden with a leading dot (that means nothing on Windows), but obviously temporary.
		std::string temp = dir + "~" + name + "." + random_suffix() + ".tmp";
		HANDLE h = CreateFileW(wide(temp).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (h == INVALID_HANDLE_VALUE)
		{
			DWORD code = GetLastError();
			if (code == ERROR_FILE_EXISTS || code == ERROR_ALREADY_EXISTS)
				continue;
			fail("cannot create a temporary file in the destination directory (" + windows_error(code) + ")");
		}
		int fd = _open_osfhandle(reinterpret_cast<intptr_t>(h), _O_BINARY | _O_WRONLY);
		if (fd < 0)
		{
			CloseHandle(h);
			DeleteFileW(wide(temp).c_str());
			fail("cannot open a temporary file");
		}
		fp = _fdopen(fd, "wb");
		if (!fp)
		{
			_close(fd);
			DeleteFileW(wide(temp).c_str());
			fail("cannot open a temporary file");
		}
		m_temp = std::move(temp);
#else
		std::string temp = dir + "." + name + "." + random_suffix() + ".tmp";
		int fd = open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
		if (fd < 0)
		{
			if (errno == EEXIST)
				continue;
			int code = errno;
			if (code == EACCES || code == EPERM || code == EROFS)
				fail("the directory is not writable");
			fail(std::string("cannot create a temporary file in the destination directory (") + std::strerror(code) + ")");
		}
		if (exists)
		{
			// Carry the original's permissions, owner and group over to the new file (best effort: only the
			// superuser may give a file away, and the owner and group are usually already right).
			if (st.st_uid != geteuid() || st.st_gid != getegid())
			{
				if (fchown(fd, st.st_uid, st.st_gid) != 0) { /* not allowed: the file stays ours */ }
			}
			if (fchmod(fd, st.st_mode & 07777) != 0) { /* keep the default permissions */ }
		}
		fp = fdopen(fd, "wb");
		if (!fp)
		{
			int code = errno;
			::close(fd);
			unlink(temp.c_str());
			fail(std::string("cannot open a temporary file (") + std::strerror(code) + ")");
		}
		m_temp = std::move(temp);
#endif
	}

	if (!fp)
		fail("cannot create a temporary file in the destination directory");

	m_file.handle = fp;
}

AtomicFile::~AtomicFile()
{
	discard();
}

void AtomicFile::write(std::string_view text)
{
	if (m_file.handle && !text.empty())
		std::fwrite(text.data(), 1, text.size(), m_file.handle);
}

void AtomicFile::discard() noexcept
{
	if (m_file.handle)
	{
		std::fclose(m_file.handle);
		m_file.handle = nullptr;
	}
	if (!m_temp.empty())
	{
#if PHON_WINDOWS
		DeleteFileW(wide(m_temp).c_str());
#else
		unlink(m_temp.c_str());
#endif
		m_temp.clear();
	}
}

void AtomicFile::fail(const std::string &reason)
{
	discard();
	throw SaveError("Cannot save \"" + to_std(m_path) + "\": " + reason);
}

void AtomicFile::commit()
{
	std::FILE *fp = m_file.handle;
	if (!fp || m_temp.empty())
		throw SaveError("Cannot save \"" + to_std(m_path) + "\": the file was already saved or discarded");

	// Write errors are sticky on a stdio stream: ferror() reports any failed fwrite/fprintf since the file was opened.
	errno = 0;
	if (std::fflush(fp) != 0 || std::ferror(fp))
	{
		int code = errno;
		fail(code ? std::strerror(code) : "write error");
	}

	// Make sure the data is on disk before the rename makes it visible: otherwise a power cut shortly after the save
	// could leave an empty file in place of the document.
#if PHON_WINDOWS
	if (_commit(_fileno(fp)) != 0)
		fail(std::string("cannot flush the file to disk (") + std::strerror(errno) + ")");
#else
	int fd = fileno(fp);
#	if defined(__APPLE__) && defined(F_FULLFSYNC)
	if (fcntl(fd, F_FULLFSYNC) != 0 && fsync(fd) != 0 && errno != EINVAL && errno != ENOTSUP)
#	else
	if (fsync(fd) != 0 && errno != EINVAL && errno != ENOTSUP)
#	endif
		fail(std::string("cannot flush the file to disk (") + std::strerror(errno) + ")");
#endif

	m_file.handle = nullptr;
	if (std::fclose(fp) != 0)
		fail(std::strerror(errno));

#if PHON_WINDOWS
	auto wtemp = wide(m_temp);
	auto wtarget = wide(m_target);
	DWORD code = 0;
	// Antivirus scanners, indexers and cloud-sync clients briefly open files they see change: retry for a moment
	// before giving up on a sharing violation.
	for (int attempt = 0; attempt < 20; attempt++)
	{
		if (MoveFileExW(wtemp.c_str(), wtarget.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		{
			code = 0;
			break;
		}
		code = GetLastError();
		if (code != ERROR_ACCESS_DENIED && code != ERROR_SHARING_VIOLATION && code != ERROR_LOCK_VIOLATION)
			break;
		Sleep(50);
	}
	if (code != 0)
	{
		if (code == ERROR_ACCESS_DENIED || code == ERROR_SHARING_VIOLATION || code == ERROR_LOCK_VIOLATION)
			fail("the file is locked by another program or is not writable (" + windows_error(code) + ")");
		fail(windows_error(code));
	}
#else
	if (std::rename(m_temp.c_str(), m_target.c_str()) != 0)
		fail(std::strerror(errno));

	// Persist the directory entry too (best effort).
	std::string dir, name;
	split_path(m_target, dir, name);
	if (dir.empty()) dir = ".";
	int dfd = open(dir.c_str(), O_RDONLY | O_CLOEXEC);
	if (dfd >= 0)
	{
		fsync(dfd);
		::close(dfd);
	}
#endif

	m_temp.clear();
}


void write_file_atomically(const String &path, std::string_view content)
{
	AtomicFile file(path);
	file.write(content);
	file.commit();
}

} // namespace phonometrica
