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
 * Created: 11/04/2026                                                                                                 *
 * Created: 23/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: signal processing functions of the script API, which work on arrays of samples.                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SIGNAL_FUNCTIONS_HPP
#define PHONOMETRICA_SIGNAL_FUNCTIONS_HPP

#include <phon/runtime.hpp>
#include <phon/application/annotation_ops.hpp>

namespace phonometrica {

void initialize_signal_functions(Runtime &rt);

// Print a warning in the console if samples were clipped in the sound that a script wrote to `path`.
void warn_if_clipped(Isolate &iso, const SoundProcessingReport &report, const String &path);

} // namespace phonometrica

#endif // PHONOMETRICA_SIGNAL_FUNCTIONS_HPP
