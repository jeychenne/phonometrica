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
 * Purpose: an error of a script as the script editor shows it (Runtime::check), and the corrections it can apply.     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_PROBLEM_HPP
#define PHONOMETRICA_SCRIPT_PROBLEM_HPP

#include <QString>
#include <QStringList>
#include <QVector>

namespace phonometrica {

struct ScriptProblem
{
	int line = 0;       // from 0
	int column = 0;     // in bytes
	int length = 0;     // in bytes
	QString category;   // "Syntax error", "Name error"...
	QString message;
	QString name;       // the text at that place
	QString suggestion; // the known name closest to `name`, or an empty string
	bool hint = false;  // probably a mistake, but the script can be run (see script_hints.hpp): there is no category
	bool undeclared = false; // `name` is assigned but never declared

	QString module_file; // for an import, the file that does not compile
	int module_line = 0; // from 1

	bool operator==(const ScriptProblem &) const = default;

	QString text() const { return hint ? message : category + QStringLiteral(": ") + message; }
};

// A correction: `text` replaces the name, or is inserted before it.
struct ScriptCorrection
{
	QString label;
	QString text;
	bool insert = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_PROBLEM_HPP
