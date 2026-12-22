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
 * Purpose: hints about a script: probable mistakes that are not errors.                                               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_HINTS_HPP
#define PHONOMETRICA_SCRIPT_HINTS_HPP

#include <string_view>
#include <QString>
#include <QVector>
#include <phon/engine/language/name_resolver.hpp>

namespace phonometrica {

class ScriptWorkspace;

struct ScriptHint
{
	long pos = 0;        // in bytes
	long length = 0;
	QString message;
};

// Parts of a script that are most likely mistakes, although it can be run: a call that no version of the function accepts, the
// result of a function that has none, a variable that is never used, a statement that is never run, a function that replaces one of
// Phonometrica's. There is none if the script has syntax errors.
QVector<ScriptHint> script_hints(ScriptWorkspace &workspace, const ScriptNames &names, std::string_view text, const QString &file);

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_HINTS_HPP
