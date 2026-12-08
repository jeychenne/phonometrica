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
 * Purpose: atomic file saves. The new content is written to a temporary file in the destination's directory, flushed *
 * to disk, and only then renamed over the destination, so that the previous version of a document stays intact until *
 * the new one is complete: a crash, a full disk or a locked file in the middle of a save never leaves a truncated     *
 * document behind. Every failure throws a SaveError that names the file and the reason. This is the application      *
 * layer's equivalent of QSaveFile, which it cannot use because it does not link Qt.                                   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_ATOMIC_FILE_HPP
#define PHONOMETRICA_ATOMIC_FILE_HPP

#include <stdexcept>
#include <string>
#include <string_view>
#include <phon/file.hpp>

namespace phonometrica {

// A document could not be saved. The message names the file and says why ("Cannot save "x": Permission denied").
class SaveError final : public std::runtime_error
{
public:
	explicit SaveError(const std::string &msg) : std::runtime_error(msg) {}
};


// Writes a file atomically. Write the content through file() (or handle()), then call commit(): the destination is
// replaced only if every byte was written and flushed to disk. If the object is destroyed without a successful
// commit (an exception was thrown while writing, say), the temporary file is removed and the destination is left
// untouched.
//
// When the destination already exists, it must be writable: a read-only file is not replaced (as with QSaveFile),
// and its permissions (and on POSIX its owner and group, where allowed) are carried over to the new file. When the
// destination is a symbolic link, the file it points to is replaced and the link is kept.
class AtomicFile final
{
public:

	// Creates the temporary file. Throws SaveError if the destination is read-only or is a directory, or if the
	// temporary file cannot be created (read-only directory, missing directory...).
	explicit AtomicFile(const String &path);

	AtomicFile(const AtomicFile &) = delete;
	AtomicFile &operator=(const AtomicFile &) = delete;

	~AtomicFile();

	// The stream to write to (binary, UTF-8 text is written as is).
	File &file() { return m_file; }
	std::FILE *handle() { return m_file.handle; }

	void write(std::string_view text);

	// Flushes the data to disk and renames the temporary file over the destination. Throws SaveError on any write,
	// flush, close or rename error; the temporary file is then removed and the destination is untouched.
	void commit();

	// Removes the temporary file without touching the destination. Called by the destructor if commit() was not.
	void discard() noexcept;

	// The path the caller asked to save to.
	const String &path() const { return m_path; }

	// The temporary file (for tests and diagnostics). Empty after commit() or discard().
	const std::string &temp_path() const { return m_temp; }

private:

	[[noreturn]] void fail(const std::string &reason);

	String m_path;       // path given by the caller (used in error messages)
	std::string m_target; // file actually replaced (the target of a symbolic link)
	std::string m_temp;   // temporary file, empty once committed or discarded
	File m_file;
};


// Write `content` to `path` atomically. Throws SaveError on failure.
void write_file_atomically(const String &path, std::string_view content);

// Create an AtomicFile for `path`, pass its File to `writer`, and commit. If `writer` throws, nothing is written
// and the exception propagates.
template<class Writer>
void write_atomically(const String &path, Writer &&writer)
{
	AtomicFile file(path);
	writer(file.file());
	file.commit();
}

} // namespace phonometrica

#endif // PHONOMETRICA_ATOMIC_FILE_HPP
