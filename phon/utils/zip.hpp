/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2025 Julien Eychenne <jeychenne@gmail.com>                                                       *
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
 * Created: 18/09/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: zip utilities.                                                                                             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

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
