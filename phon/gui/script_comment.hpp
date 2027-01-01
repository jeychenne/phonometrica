// Phonometrica — the comment above a function of a script, which is its help: its layout (paragraphs and lists), and
// the items of its lists that describe the parameters.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
