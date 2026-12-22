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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: index of the script API: the names that scripts can use without importing anything (keywords, functions,   *
 * types and constants) with their description, for completion, the help card and the tooltips of the script editor.   *
 * The names, the types and the results come from the engine, where the functions are registered; the names of the     *
 * parameters and the descriptions from phon/include/function_declarations.hpp; the options, the fields and the pages  *
 * of the manual from the manual itself (tools/generate_api_manual.py). The test api_index verifies that they agree.   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_API_INDEX_HPP
#define PHONOMETRICA_API_INDEX_HPP

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace phonometrica {

struct ApiParameter
{
	std::string name;
	std::string type;       // "Object" if it accepts any value
	bool is_ref = false;
	int optional = 0;       // 0 if it is mandatory; otherwise, the parameters that have the same number are given together
};

// A version of a function.
struct ApiVersion
{
	std::string signature;   // "left(string as String, n as Integer)"
	std::vector<ApiParameter> parameters;
	bool variadic = false;
	std::string description;
	std::string result;      // name of the type of the result, "Null" if there is none, or empty if it is not known
	bool nullable = false;   // the result can also be null
	std::string element;     // type of the elements of a list, if it is known
	std::string page;        // its place in the manual, for HelpBrowser::showPage(), or empty
};

struct ApiOption
{
	std::string name;
	std::string description; // may be empty
};

struct ApiField
{
	std::string name;
	std::string type;        // empty if it is not known
	std::string description; // may be empty
};

enum class ApiKind
{
	Keyword, Function, Type, Constant
};

struct ApiEntry
{
	ApiKind kind = ApiKind::Function;
	std::string name;
	std::string description;          // that of the first version for a function
	std::string page;
	std::vector<ApiVersion> versions; // functions only
	std::vector<ApiOption> options;   // functions only
};

class ApiIndex final
{
public:

	// Made the first time that it is needed, when all the functions have been registered.
	static const ApiIndex &instance();

	ApiIndex();

	const std::vector<ApiEntry> &entries() const { return m_entries; }

	// True for the types that scripts have no use for, which are not described.
	static bool isInternalType(std::string_view name);

	const ApiEntry *find(std::string_view name) const;

	// The fields of a type of the application, including those of the types it is based on.
	std::vector<ApiField> fields(const std::string &type) const;

	// True if values of the type `name` are also of the type `base`. False if one of them is not known.
	static bool isA(const std::string &name, const std::string &base);

	// The differences between the descriptions and the registered functions, one per line (for the test).
	std::vector<std::string> mismatches() const;

private:

	std::vector<ApiEntry> m_entries; // in alphabetical order, regardless of the case
	std::unordered_map<std::string, size_t> m_positions;
};

} // namespace phonometrica

#endif // PHONOMETRICA_API_INDEX_HPP
