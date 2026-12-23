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
 * Created: 23/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the comment above a function of a script, which is its help: its layout (paragraphs and lists), and the    *
 * items of its lists that describe the parameters.                                                                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_COMMENT_HPP
#define PHONOMETRICA_SCRIPT_COMMENT_HPP

#include <string_view>
#include <vector>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>
#include <phon/engine/language/token_scan.hpp>

namespace phonometrica {

// A parameter of a function, as it is written in its declaration.
struct ScriptParameter
{
	QString name;
	QString type;          // empty if it is not declared
	QString default_value; // of an option, which is given by its name
};

// The parameters in the text of a declaration, such as `(annot as Annotation, layer = 1) as List`.
QVector<ScriptParameter> script_parameters(const QString &declaration);

struct ScriptComment
{
	QString description; // one block per line: a paragraph, or an item of a list, which starts with "- "
	QVector<QPair<QString, QString>> parameters; // name, description

	// The description of a parameter, or an empty text.
	QString parameter(const QString &name) const;
};

// The lines of the comment that ends directly above `line`, without its signs. `lines` are the positions of the lines.
QStringList linesOfCommentAbove(const TokenScan &scan, std::string_view text, const std::vector<size_t> &lines, int line);

// A line without text separates two paragraphs, and a line that starts with "- " is an item of a list. The items that start
// with the name of a parameter (`- unit: "ms" or "s"`) describe it, and are not in the description.
ScriptComment readComment(const QStringList &lines, const QVector<ScriptParameter> &parameters);

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_COMMENT_HPP
