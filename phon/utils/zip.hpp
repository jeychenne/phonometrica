// Phonometrica — zip utilities.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_ZIP_HPP
#define PHONOMETRICA_ZIP_HPP

#include <vector>
#include <phon/string.hpp>

namespace phonometrica::utils {

// Unpack `archive` in the folder `dest_dir`. Throws if the archive cannot be read or a file cannot be written.
void unzip(const String &archive, const String &dest_dir);

// A file to put in an archive: `name` is its name in the archive, with forward slashes, and `path` the file on disk.
struct ZipEntry
{
	String name;
	String path;
};

// Write `entries` to the ZIP file `archive`, which is replaced if it exists. The archive holds these files and nothing
// else. Throws on failure; an incomplete archive is then removed.
void zip(const String &archive, const std::vector<ZipEntry> &entries);

} // namespace phonometrica

#endif // PHONOMETRICA_ZIP_HPP
