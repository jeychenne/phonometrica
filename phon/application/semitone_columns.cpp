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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <phon/application/semitone_columns.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/analysis/speech_utils.hpp>
#include <phon/error.hpp>

namespace phonometrica {

static bool is_frequency(double hz)
{
	return std::isfinite(hz) && hz > 0;
}

static double median(std::vector<double> &values)
{
	const size_t half = values.size() / 2;
	std::nth_element(values.begin(), values.begin() + half, values.end());
	const double upper = values[half];
	if (values.size() % 2 == 1) return upper;
	return (*std::max_element(values.begin(), values.begin() + half) + upper) / 2;
}

Array<String> add_semitone_columns(DataTable &table, const std::vector<intptr_t> &columns, const std::vector<intptr_t> &groups,
                                   const SemitoneReference &reference, const String &suffix)
{
	using Kind = SemitoneReference::Kind;

	if (columns.empty()) throw error("Cannot convert to semitones: no column was chosen");
	if (reference.kind == Kind::Value && !is_frequency(reference.value))
		throw error("Cannot convert to semitones: the reference must be a positive frequency");
	if (reference.kind == Kind::Groups && groups.empty())
		throw error("Cannot convert to semitones: references by group need the column of the groups");
	for (auto &entry : reference.levels)
	{
		if (!is_frequency(entry.second))
			throw error("Cannot convert to semitones: the reference of \"%\" must be a positive frequency", String(entry.first.c_str()));
	}

	Array<String> names;
	for (auto j : columns) names.append(table.get_header(j) + "_" + suffix);
	table.check_new_column_names(names, "Cannot convert to semitones");

	const auto nrow = table.row_count();
	std::vector<std::vector<double>> values;
	for (auto j : columns)
	{
		std::vector<double> data(static_cast<size_t>(nrow));
		bool any = nrow == 0;
		for (intptr_t i = 0; i < nrow; i++)
		{
			data[size_t(i)] = table.get_number(i, j);
			any = any || std::isfinite(data[size_t(i)]);
		}
		if (!any) throw error("Cannot convert to semitones: column \"%\" is not numeric", table.get_header(j));
		values.push_back(std::move(data));
	}

	// The group of each row; a blank cell has no group.
	std::vector<std::string> labels(static_cast<size_t>(nrow));
	std::vector<bool> blank(static_cast<size_t>(nrow), false);
	for (intptr_t i = 0; i < nrow; i++)
	{
		for (auto j : groups)
		{
			auto cell = table.get_cell(i, j);
			if (DataTable::is_missing_value_token(cell.view())) blank[size_t(i)] = true;
			if (j != groups.front()) labels[size_t(i)] += '|';
			labels[size_t(i)].append(cell.data(), size_t(cell.size()));
		}
	}

	std::map<std::string, double> levels = reference.levels;
	if (reference.kind == Kind::Median)
	{
		std::map<std::string, std::vector<double>> by_group;
		for (auto &data : values)
		{
			for (size_t i = 0; i < data.size(); i++)
				if (!blank[i] && is_frequency(data[i])) by_group[labels[i]].push_back(data[i]);
		}
		levels.clear();
		for (auto &entry : by_group) levels[entry.first] = median(entry.second);
	}

	std::vector<double> refs(static_cast<size_t>(nrow), std::nan(""));
	for (size_t i = 0; i < refs.size(); i++)
	{
		if (reference.kind == Kind::Value)
		{
			refs[i] = reference.value;
			continue;
		}
		if (blank[i]) continue;
		auto it = levels.find(labels[i]);
		if (it != levels.end())
			refs[i] = it->second;
		else if (reference.kind == Kind::Groups)
			throw error("Cannot convert to semitones: there is no reference for the group \"%\"", String(labels[i].c_str()));
		// Otherwise the group has no frequency at all, and its results are missing.
	}

	for (size_t k = 0; k < values.size(); k++)
	{
		auto &data = values[k];
		for (size_t i = 0; i < data.size(); i++)
			data[i] = is_frequency(refs[i]) ? speech::hertz_to_semitones(data[i], refs[i]) : std::nan("");

		const String &name = names[intptr_t(k)];
		if (auto *ds = dynamic_cast<Dataset *>(&table)) ds->add_numeric_column(name, data);
		else if (auto *conc = dynamic_cast<Concordance *>(&table)) conc->add_numeric_column(name, data);
		else throw error("Cannot add a column to this kind of table");

		auto column = table.find_column(name);
		if (column >= 0) table.set_unit(column, "st");
	}
	return names;
}

} // namespace phonometrica
