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
 * Created: 26/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: converts columns of a table from Hz to semitones, with a reference that can depend on the speaker.         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SEMITONE_COLUMNS_HPP
#define PHONOMETRICA_SEMITONE_COLUMNS_HPP

#include <map>
#include <string>
#include <vector>
#include <phon/application/data_table.hpp>

namespace phonometrica {

/// The frequency that corresponds to 0 semitones.
struct SemitoneReference
{
	enum class Kind
	{
		Value,   // the same frequency for all the rows
		Groups,  // one frequency for each value of a column, for example one for women and one for men
		Median   // the median of each group, usually each speaker (of the whole table without groups)
	};

	Kind kind = Kind::Value;
	double value = 100;                     // Kind::Value (Hz)
	std::map<std::string, double> levels;   // Kind::Groups (Hz)
};

/// Add to `table` (a dataset or a concordance) one column in semitones for each of `columns`, which contain frequencies in
/// Hz. The groups are the values of the columns `groups`, taken together. The median is that of all the positive values of
/// a group in `columns`, so that several measurement points of a vowel have the same reference. A value that is missing or
/// not positive has no result, nor does a row whose group is blank. Returns the names of the new columns, made with
/// `suffix` ("F0_st"). Throws, without adding anything, if a name is already used or if a group has no reference.
Array<String> add_semitone_columns(DataTable &table, const std::vector<intptr_t> &columns, const std::vector<intptr_t> &groups,
                                   const SemitoneReference &reference, const String &suffix);

} // namespace phonometrica

#endif // PHONOMETRICA_SEMITONE_COLUMNS_HPP
