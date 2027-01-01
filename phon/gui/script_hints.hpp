// Phonometrica — hints about a script: probable mistakes that are not errors.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
