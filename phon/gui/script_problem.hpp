// Phonometrica — an error of a script as the script editor shows it (Runtime::check), and the corrections it can apply.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
