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
 * Created: 19/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: a layer given by a script, by number or by label (I2 of PLAN-script-api-gaps.md), for every binding that   *
 * takes a layer (annotation.cpp, forced_aligner.cpp, phonetizer.cpp, tagger.cpp).                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_LAYERS_HPP
#define PHONOMETRICA_SCRIPT_LAYERS_HPP

#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>

namespace phonometrica {

// The 0-based index of a layer: a number (1-based, negative from the end; with `allow_end`, one past the last layer
// too, to append) or a label, which must name exactly one layer. Raises a script error that says what is wrong.
intptr_t script_layer_index(Isolate &iso, Annotation &annot, const Variant &layer, bool allow_end = false);

// The same layer as text, for messages: its number or its label in quotes.
String script_layer_name(const Variant &layer);

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_LAYERS_HPP
