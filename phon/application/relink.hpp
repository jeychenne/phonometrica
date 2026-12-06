/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: finding the files of a project that were moved (see Project::relink). Two ways: from one file that the    *
 * user located, infer how its folder moved and apply the same move to the other files (a corpus moved or renamed as   *
 * a whole); or index a folder and find each file by name, choosing among files of the same name the one whose path    *
 * ends like the old one.                                                                                              *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_RELINK_HPP
#define PHONOMETRICA_RELINK_HPP

#include <string>
#include <unordered_map>
#include <vector>
#include <phon/string.hpp>

namespace phonometrica {

// A folder that moved: files that were under `from` are now under `to`.
struct FolderMove
{
	String from, to;

	bool empty() const { return from.empty(); }
};

// How the folder of a file moved, from its old and new paths. The folders the two paths end with in common are part of
// what moved: /data/corpus/speaker1/a.wav found at /mnt/disk/corpus/speaker1/a.wav means that /data moved to /mnt/disk.
FolderMove infer_folder_move(const String &old_path, const String &new_path);

// Where a file that was under the moved folder is now (whether it exists or not), or an empty string if it was not
// under it.
String apply_folder_move(const FolderMove &move, const String &path);

// The files of a folder and its subfolders, by name.
class FileIndex
{
public:

	explicit FileIndex(const String &folder);

	// Where a file is now: the only file of the folder with its name, or among several the one whose path ends with
	// the most folders in common with `old_path`. An empty string if there is none, or if several match equally well.
	String find(const String &old_path) const;

	intptr_t size() const { return m_count; }

private:

	std::unordered_map<std::string, std::vector<std::string>> m_by_name;
	intptr_t m_count = 0;
};

} // namespace phonometrica

#endif // PHONOMETRICA_RELINK_HPP
