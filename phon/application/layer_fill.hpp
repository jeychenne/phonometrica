/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Fill the intervals of a layer with the lines of a text file, one line per interval (e.g. the words of a    *
 * word list after "Find silences"). Used by the annotation editor and by the Find silences action.                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_LAYER_FILL_HPP
#define PHONOMETRICA_LAYER_FILL_HPP

#include <phon/string.hpp>
#include <phon/array.hpp>
#include <phon/application/annotation_data.hpp>

namespace phonometrica::layer_fill {

// Which intervals of a layer receive the lines of the text.
enum class Target
{
	Labelled,   // intervals whose text is exactly `label` (e.g. "speech" after Find silences)
	AllExcept,  // all intervals except those whose text is exactly `label` (e.g. the silence label)
	Empty       // intervals with no text
};

// Read a text file (encoding detected from its BOM, UTF-8 otherwise) and return its lines,
// with surrounding white space removed. Empty lines are dropped if `skip_empty` is true.
// Throws if the file cannot be read.
Array<String> read_lines(const String &path, bool skip_empty);

// 0-based indices of the intervals of `layer` that `target` selects, in time order. Instants
// layers have no intervals and yield nothing.
Array<intptr_t> find_targets(const Layer &layer, Target target, const String &label);

} // namespace phonometrica::layer_fill

#endif // PHONOMETRICA_LAYER_FILL_HPP
