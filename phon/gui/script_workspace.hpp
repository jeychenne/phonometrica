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
 * Purpose: the scripts of a project or a plugin seen as a whole: definition and uses of a name in all of them,        *
 * renaming, and search for a text.                                                                                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_WORKSPACE_HPP
#define PHONOMETRICA_SCRIPT_WORKSPACE_HPP

#include <functional>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>
#include <QDateTime>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVector>
#include <phon/engine/language/name_resolver.hpp>

namespace phonometrica {

class Runtime;
class ScriptEditor;

// A part of a script. Lines are counted from 0, positions, columns and lengths in bytes.
struct ScriptLocation
{
	QString file;             // its path, or the key of a script that was never saved (see ScriptView::runKey)
	long pos = 0;
	int length = 0;
	int line = 0;
	int column = 0;
	QString text;             // the whole line
	bool declaration = false;
	bool uncertain = false;   // it may be another thing with the same name
	bool alias = false;       // the script gives another name to the same thing: `import M for x as y`
};

// Replaces the uses of a name (see ScriptWorkspace::planRename).
struct RenamePlan
{
	QString name;
	QString problem;                      // why it cannot be renamed, or empty
	QVector<ScriptLocation> locations;    // without the aliases
	bool is_public = false;               // other scripts can use it
	bool is_field = false;                // a field, which can have the name of a constant

	bool severalFiles() const;
	bool hasUncertain() const;
};

// The scripts that belong together: those of the project, of the folder and of the plugin that a script is in. The text of a
// script that is open is that of its editor, saved or not.
class ScriptWorkspace final
{
public:

	static ScriptWorkspace &instance();

	void setRuntime(const Runtime *runtime) { m_runtime = runtime; }

	// The names and folders of the loaded plugins, whose public functions can be called in all the scripts.
	using Plugins = std::vector<std::pair<std::string, std::string>>;
	void setPlugins(std::function<Plugins()> provider) { m_plugins = std::move(provider); }
	Plugins plugins() const { return m_plugins ? m_plugins() : Plugins(); }

	// Called by the editors.
	void add(ScriptEditor *editor);
	void remove(ScriptEditor *editor);

	ScriptEditor *editor(const QString &file) const;

	// The scripts that a search from `file` goes through (which can be empty), `file` first.
	QStringList scripts(const QString &file) const;

	// The places where the name at `pos` is declared: several for the versions of a function. For a module, the start of its file.
	QVector<ScriptLocation> definitions(const QString &file, long pos);

	// The uses of the name at `pos` in all the scripts, declarations included. `name` is set to the name.
	QVector<ScriptLocation> uses(const QString &file, long pos, QString *name = nullptr);

	RenamePlan planRename(const QString &file, long pos);

	// Replace the name at the given places, which are some of those of the plan. Returns an error, or an empty text: nothing is
	// changed if a use would then stand for something else. The scripts that are not open are saved.
	QString rename(const RenamePlan &plan, const QVector<ScriptLocation> &locations, const QString &name);

	// The lines that contain a text. `error` is set if the regular expression is invalid.
	QVector<ScriptLocation> search(const QString &file, const QString &text, bool case_sensitive, bool regex, QString *error = nullptr);

	// The versions of the function called `name` that a script can call, besides those of Phonometrica: those of the script and of the
	// modules that it imports. `known` is set to false if a module could not be read.
	struct Function
	{
		const ScriptNames *names;
		const FunctionVersion *version;
	};
	std::vector<Function> functions(const ScriptNames &names, const QString &file, int name, bool *known);

	// The arguments that a class accepts by name when an object is created. The class and those that it is based on can be in
	// several files.
	struct ClassArguments
	{
		bool found = false;          // it is a class of a script
		bool known = false;          // so are all those that it is based on, or they belong to Phonometrica
		bool has_init = false;       // the names are those of the parameters of `init`, or else of the fields
		bool takes_table = false;    // a final table of `init` can also gather them
		bool is_error = false;       // it is based on Error
		std::set<std::string> names;
		std::set<std::string> hidden; // private fields
	};
	ClassArguments classArguments(const ScriptNames &names, const QString &file, int name);

	// The places that the user left by going to a definition or a use, the last one at the end.
	std::vector<ScriptLocation> &history() { return m_history; }

	// The name of a script, for the user.
	static QString label(const QString &file);

	// One of the scripts of the std/ folder of Phonometrica.
	static bool isStandard(const QString &file);

	// The folder of the plugin that contains a file, or an empty text.
	static QString pluginFolder(const QString &file);

private:

	struct File
	{
		QString path;
		std::string text;
		TokenScan scan;
		ScriptNames names;
		QDateTime modified;
		qint64 size = -1;
		long revision = -1;     // of the text of the editor
		bool found = false;
	};

	// A name of a file.
	struct Meaning
	{
		QString file;
		int name = -1;
		bool uncertain = false;
	};

	// Not kept by the caller: it may be read again by the next call for the same file.
	File &file(const QString &path);

	// The file of a module that `importer` imports, or null.
	File *module(const QString &importer, const std::string &name);

	// The modules whose names can be used in a script of a plugin.
	QStringList context(const QString &file) const;

	// The declarations that a name of a file stands for.
	std::vector<Meaning> meaning(const QString &path, const ScriptNames &names, int name);

	// A class and those that it is based on, as long as they are found. `end` is the name of the first one that is not in a
	// script ("?" if it cannot be told), or an empty text.
	struct ClassPlace
	{
		const ScriptNames *names;
		QString file;
		const ScriptClass *klass;
	};
	std::vector<ClassPlace> classChain(const QString &path, const ScriptNames &names, int name, std::string *end);

	ScriptLocation location(const File &f, const NameUse &use) const;

	static QString canonical(const QString &path);

	const Runtime *m_runtime = nullptr;
	std::function<Plugins()> m_plugins;
	std::vector<QPointer<ScriptEditor>> m_editors;
	std::map<QString, std::unique_ptr<File>> m_files;
	std::vector<ScriptLocation> m_history;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_WORKSPACE_HPP
