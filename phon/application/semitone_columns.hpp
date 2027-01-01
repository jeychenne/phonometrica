// Phonometrica — converts columns of a table from Hz to semitones, with a reference that can depend on the speaker.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
