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
 ***********************************************************************************************************************/

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <phon/application/relink.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

namespace {

// Paths are compared with '/' separators (Windows paths use '\').
std::string generic(const String &path)
{
	std::string s(path.data(), size_t(path.size()));
	std::replace(s.begin(), s.end(), '\\', '/');
	while (s.size() > 1 && s.back() == '/')
		s.pop_back();
	return s;
}

std::vector<std::string> components(const std::string &path)
{
	std::vector<std::string> parts;
	size_t start = 0;
	while (start <= path.size())
	{
		size_t end = path.find('/', start);
		if (end == std::string::npos)
			end = path.size();
		parts.push_back(path.substr(start, end - start));
		start = end + 1;
	}
	return parts;
}

std::string join(const std::vector<std::string> &parts, size_t count)
{
	std::string s;
	for (size_t i = 0; i < count; i++)
	{
		if (i > 0)
			s += '/';
		s += parts[i];
	}
	// "/x" splits into "", "x": keep the root.
	return s.empty() && count > 0 ? "/" : s;
}

String native(const std::string &path)
{
	return filesystem::nativize(String(path.c_str()));
}

std::string utf8(const std::u8string &s)
{
	return std::string(reinterpret_cast<const char *>(s.data()), s.size());
}

// The number of path components two paths end with in common, file names excluded.
size_t commonFolders(const std::string &a, const std::string &b)
{
	auto x = components(a), y = components(b);
	size_t n = 0;
	while (n + 1 < x.size() && n + 1 < y.size() && x[x.size() - 2 - n] == y[y.size() - 2 - n])
		n++;
	return n;
}

} // namespace


FolderMove infer_folder_move(const String &old_path, const String &new_path)
{
	auto from = components(generic(old_path));
	auto to = components(generic(new_path));
	if (from.size() < 2 || to.size() < 2)
		return {};

	// The folders (not the file names, which may differ) that both paths end with.
	size_t i = from.size() - 1, j = to.size() - 1;
	while (i > 1 && j > 1 && from[i - 1] == to[j - 1])
	{
		i--;
		j--;
	}
	return { native(join(from, i)), native(join(to, j)) };
}

String apply_folder_move(const FolderMove &move, const String &path)
{
	if (move.empty())
		return String();
	std::string from = generic(move.from), file = generic(path);
	if (file.size() <= from.size() || file.compare(0, from.size(), from) != 0
	    || (from != "/" && file[from.size()] != '/'))
		return String();
	std::string to = generic(move.to);
	std::string rest = file.substr(from.size());
	if (to == "/" && !rest.empty() && rest[0] == '/')
		rest.erase(0, 1);
	return native(to + rest);
}

FileIndex::FileIndex(const String &folder)
{
	std::error_code ec;
	auto root = std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(folder.data()), size_t(folder.size())));
	auto options = std::filesystem::directory_options::skip_permission_denied;
	for (auto it = std::filesystem::recursive_directory_iterator(root, options, ec);
	     !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec))
	{
		if (!it->is_regular_file(ec))
			continue;
		m_by_name[utf8(it->path().filename().u8string())].push_back(utf8(it->path().generic_u8string()));
		m_count++;
	}
}

String FileIndex::find(const String &old_path) const
{
	auto old_generic = generic(old_path);
	auto name = components(old_generic).back();
	auto it = m_by_name.find(name);
	if (it == m_by_name.end())
		return String();
	if (it->second.size() == 1)
		return native(it->second.front());

	// Several files of that name: the one whose folders match the old path best, if there is a single best one.
	size_t best = 0, count = 0;
	const std::string *choice = nullptr;
	for (auto &candidate : it->second)
	{
		size_t n = commonFolders(old_generic, candidate);
		if (n > best)
		{
			best = n;
			count = 1;
			choice = &candidate;
		}
		else if (n == best)
		{
			count++;
		}
	}
	return (choice && count == 1) ? native(*choice) : String();
}

} // namespace phonometrica
