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
 * Created: 01/01/2027                                                                                                 *
 *                                                                                                                     *
 * Purpose: width and padding of the labels in the tables printed as text (summary of a model, marginal means,         *
 * contrasts, tests of the terms, variance inflation factors...). The labels are names and values of the user's data,  *
 * often IPA: they are measured in characters as they are displayed, not in bytes.                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TEXT_TABLE_HPP
#define PHONOMETRICA_TEXT_TABLE_HPP

#include <algorithm>
#include <string>
#include <string_view>
#include <phon/array.hpp>
#include <phon/string.hpp>
#include <phon/engine/base/unicode.hpp>

namespace phonometrica::stats {

// The number of columns that a label (UTF-8) takes in a fixed-width font: its
// grapheme clusters, so that a letter with its combining marks counts as one
// ("œ̃" = 1). East Asian wide characters, which take two columns in most fonts,
// also count as one.
inline size_t display_width(std::string_view label)
{
	return unicode::grapheme_count(label.data(), label.size());
}

// The label followed by the spaces that bring it to `width` columns (none if
// it is as wide or wider). Replaces printf's "%-*s", which counts bytes.
inline std::string pad_label(std::string_view label, size_t width)
{
	std::string s(label);
	const size_t w = display_width(label);
	if (w < width) s.append(width - w, ' ');
	return s;
}

// The width of a column of labels: that of the longest one plus `pad`
// columns, and `min_width` at least.
inline size_t label_column_width(const Array<String> &labels, size_t min_width, size_t pad = 0)
{
	size_t width = min_width;
	for (intptr_t i = 0; i < labels.size(); i++) width = std::max(width, display_width(labels[i]) + pad);
	return width;
}

} // namespace phonometrica::stats

#endif // PHONOMETRICA_TEXT_TABLE_HPP
