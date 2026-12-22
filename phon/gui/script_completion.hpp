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
 * Purpose: completion and help of the script editor and of the console, without the interface: the names that can be  *
 * written at a place of a script, and the description of a name. They are found from the tokens of the script, so     *
 * that a script that is not finished has them too, and from the index of the script API. The types of the values are  *
 * known in the simple cases (literals, constructors, parameters with a type, functions whose result is known); when   *
 * they are not, nothing is excluded.                                                                                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_COMPLETION_HPP
#define PHONOMETRICA_SCRIPT_COMPLETION_HPP

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <QString>
#include <QVector>
#include <phon/application/api_index.hpp>
#include <phon/engine/language/token_scan.hpp>

namespace phonometrica {

class Runtime;

enum class CompletionKind
{
	Keyword, Template, Function, Method, Class, Type, Constant, Variable, Parameter, Field, Option, Module
};

struct CompletionItem
{
	CompletionKind kind = CompletionKind::Variable;
	QString name;
	QString detail;      // after the name: the parameters of a function, the type of a variable…
	QString description; // `code` is between grave accents
	QString insert;      // the text to insert if it is not the name; in a template, ${text} is a field to fill in
	int rank = 0;        // the names that are closest to the caret come first
};

// The names that can be written at some place, and the part of the text that they replace (positions in bytes).
struct Completion
{
	long start = 0;
	long end = 0;
	QString prefix;
	QVector<CompletionItem> items;
};

// The description of a name, for the help card and the tooltips.
struct NameHelp
{
	struct Version
	{
		QString signature;
		QString result;      // "Sound, or null"; empty if it is not known or if there is none
		QString description;
		QString page;        // see HelpBrowser::showPage()
	};

	QString name;
	QString kind;            // "Function", "Field of Annotation"…
	QVector<Version> versions;
	QVector<QPair<QString, QString>> options;

	bool isEmpty() const { return versions.isEmpty(); }
};

// Reads a script around a position. Made for each request, from the text and its scan, and the sources, which must outlive it.
class ScriptCompleter final
{
public:

	// Where the names that the script does not declare come from.
	struct Sources
	{
		const Runtime *runtime = nullptr;
		std::string file;                                            // the script (see ScriptView::runKey)
		std::string directory;                                       // the folder of the script, for its modules
		std::vector<std::pair<std::string, std::string>> variables;  // predefined variables with their types
		std::vector<std::pair<std::string, std::string>> values;     // variables of the script with their types, after a run
		std::vector<std::string> modules;                            // files of the modules whose names are all visible
		bool console = false;                                        // the names declared in the console are visible
	};

	ScriptCompleter(const TokenScan &scan, std::string_view text, const Sources &sources);

	// The names that begin with the word before `pos` or, after them, that contain it. If the user did not ask for them
	// (`on_demand`), there is none where the list would be in the way: in a name that is being declared, after a number…
	Completion complete(long pos, bool on_demand) const;

	// The name at `pos`, or directly before it.
	NameHelp help(long pos) const;

	// The function whose call contains `pos`, or an empty text if it is not directly in a call. `open` is the position of
	// the parenthesis, and `argument` the number of the argument, from 0.
	std::string enclosingCall(long pos, long *open = nullptr, int *argument = nullptr) const;

	NameHelp helpOnCall(long pos) const;

	// The signatures of the function called at the parenthesis `open`, with those that accept the first argument first.
	QStringList signatures(long open) const;

	// The type of the value of the expression that ends directly before the token `end` (see typeOfRange), or "".
	std::string typeBefore(int end) const;

	static QVector<CompletionItem> templates();

private:

	struct Import
	{
		std::string module;
		std::string alias;                                       // the name to write
		bool all = false;                                        // `for *`
		std::vector<std::pair<std::string, std::string>> names;  // imported name, name in the script
	};

	// A name that the script declares.
	struct Name
	{
		CompletionKind kind = CompletionKind::Variable;
		std::string name;
		std::string detail;
		std::string type;         // if it is written (`x as T`)
		int token = -1;           // index of its token
		int first_line = 0;       // the lines where it is visible
		int last_line = 0;
		int value = -1;           // index of the first token of its initial value
		bool element = false;     // the variable goes through the value (`for x in list`)
		bool local = false;       // declared in a function
	};

	struct Module;

	std::string_view word(int token) const;
	bool isWord(int token, std::string_view text) const;
	bool isName(int token) const;

	// The last token that starts before `pos`, or -1.
	int tokenBefore(long pos) const;

	// The next or previous token that is not a comment, or -1.
	int next(int token) const;
	int previous(int token) const;

	// The bracket that corresponds to one, or -1.
	int closing(int token) const;
	int opening(int token) const;

	void readNames();
	void readImports();

	// The parameters of a function, given its opening parenthesis.
	void readParameters(int open);

	const Name *find(std::string_view name, int line) const;
	const OutlineItem *outlineItem(std::string_view name, OutlineKind kind, int parent = -1) const;

	// The names that a module declares, read from its file, which is only read again if it has changed.
	const Module *module(const std::string &name) const;
	const Module *moduleAt(const std::string &path) const;

	// The type of the expression made of the tokens from `start`; `end` is set to the token that follows it. With
	// `element`, the type of the elements of the list that it gives.
	std::string typeOf(int start, int *end, bool element, int depth) const;
	std::string typeOfName(int token, bool element, int depth) const;
	std::string declaredTypeOfName(int token, bool element, int depth) const;
	std::string typeOfField(const std::string &type, std::string_view field) const;
	std::string resultOf(std::string_view function, int open, bool element, int depth) const;

	QVector<CompletionItem> fieldsOf(const std::string &type) const;
	NameHelp helpOnToken(int token) const;

	// The position of each line of a text.
	static std::vector<size_t> lineStarts(std::string_view text);

	// The comment above a line, without its number signs.
	static QString commentAbove(std::string_view text, const std::vector<size_t> &lines, int line);
	QString commentAbove(int line) const { return commentAbove(m_text, m_lines, line); }

	const TokenScan &m_scan;
	std::string_view m_text;
	const Sources &m_sources;
	std::vector<size_t> m_lines;
	std::vector<Name> m_names;
	std::vector<Import> m_imports;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_COMPLETION_HPP
