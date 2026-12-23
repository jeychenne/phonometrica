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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <map>
#include <set>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <phon/gui/class_init.hpp>
#include <phon/gui/script_completion.hpp>
#include <phon/runtime.hpp>

namespace phonometrica {

namespace {

constexpr int MAX_DEPTH = 12; // of the inference of a type

QString qstr(std::string_view s)
{
	return QString::fromUtf8(s.data(), (qsizetype) s.size());
}

String to_string(const std::string &s)
{
	return String(s.data(), (intptr_t) s.size());
}

QString tr(const char *text)
{
	return QCoreApplication::translate("ScriptCompleter", text);
}

bool isComment(const ScanToken &t)
{
	return t.style == ScanStyle::Comment || t.style == ScanStyle::Section;
}

bool isText(const ScanToken &t)
{
	return t.style == ScanStyle::String || t.style == ScanStyle::Escape;
}

bool isWordByte(char c)
{
	auto u = (unsigned char) c;
	return u >= 0x80 || u == '_' || std::isalnum(u);
}

std::string lower(std::string_view s)
{
	std::string result(s);
	for (char &c : result)
		c = char(std::tolower((unsigned char) c));
	return result;
}

// The parameters of a signature, without its name.
QString parametersOf(const std::string &signature)
{
	auto open = signature.find('(');
	return open == std::string::npos ? QString() : qstr(std::string_view(signature).substr(open));
}

QString resultText(const std::string &type, bool nullable)
{
	if (type.empty() || type == "Null")
		return {};
	return nullable ? tr("%1, or null").arg(qstr(type)) : qstr(type);
}

QString kindText(CompletionKind kind)
{
	switch (kind)
	{
		case CompletionKind::Keyword:   return tr("Keyword");
		case CompletionKind::Template:  return tr("Template");
		case CompletionKind::Function:  return tr("Function");
		case CompletionKind::Method:    return tr("Method");
		case CompletionKind::Class:     return tr("Class");
		case CompletionKind::Type:      return tr("Type");
		case CompletionKind::Constant:  return tr("Constant");
		case CompletionKind::Variable:  return tr("Variable");
		case CompletionKind::Parameter: return tr("Parameter");
		case CompletionKind::Field:     return tr("Field");
		case CompletionKind::Option:    return tr("Option");
		case CompletionKind::Module:    return tr("Module");
	}
	return {};
}

CompletionKind kindOf(OutlineKind kind)
{
	switch (kind)
	{
		case OutlineKind::Function: return CompletionKind::Function;
		case OutlineKind::Class:    return CompletionKind::Class;
		case OutlineKind::Method:   return CompletionKind::Method;
		case OutlineKind::Field:    return CompletionKind::Field;
		case OutlineKind::Constant: return CompletionKind::Constant;
		default:                    return CompletionKind::Variable;
	}
}

// Whether the item is at the top level of its file, where other files can use it.
bool isPublic(const TokenScan &scan, const OutlineItem &item)
{
	return !item.is_local && item.kind != OutlineKind::Section && item.kind != OutlineKind::Import
	    && (item.parent < 0 || scan.outline[size_t(item.parent)].kind == OutlineKind::Section);
}

// The description of an option: `"ms" or "s" ("ms" by default)`.
QString optionText(const ScriptComment &comment, const ScriptParameter &option)
{
	const QString value = tr("%1 by default").arg(option.default_value);
	const QString text = comment.parameter(option.name);
	return text.isEmpty() ? value : QStringLiteral("%1 (%2)").arg(text, value);
}

NameHelp describe(const ApiEntry &e)
{
	NameHelp help;
	help.name = qstr(e.name);
	switch (e.kind)
	{
		case ApiKind::Keyword:  help.kind = kindText(CompletionKind::Keyword); break;
		case ApiKind::Function: help.kind = kindText(CompletionKind::Function); break;
		case ApiKind::Type:     help.kind = kindText(CompletionKind::Type); break;
		case ApiKind::Constant: help.kind = kindText(CompletionKind::Constant); break;
	}
	if (e.kind != ApiKind::Function)
		help.versions.append({ qstr(e.name), {}, qstr(e.description), qstr(e.page) });
	for (const auto &v : e.versions)
		help.versions.append({ qstr(v.signature), resultText(v.result, v.nullable), qstr(v.description), qstr(v.page) });
	for (const auto &o : e.options)
		help.options.append({ qstr(o.name), qstr(o.description) });
	return help;
}

} // namespace

struct ScriptCompleter::Module
{
	std::string path;
	std::string text;
	TokenScan scan;
	std::vector<size_t> lines;
	std::vector<Import> imports;
	QDateTime modified;
	qint64 size = 0;
};

ScriptCompleter::ScriptCompleter(const TokenScan &scan, std::string_view text, const Sources &sources) :
	m_scan(scan), m_text(text), m_sources(sources), m_lines(lineStarts(text))
{
	readImports();
	readNames();
}

// ─────────────────────────────────────────────────
//  Tokens
// ─────────────────────────────────────────────────

std::string_view ScriptCompleter::word(int token) const
{
	if (token < 0 || token >= (int) m_scan.tokens.size())
		return {};
	const auto &t = m_scan.tokens[size_t(token)];
	return m_text.substr(size_t(t.pos), size_t(t.length));
}

bool ScriptCompleter::isWord(int token, std::string_view text) const
{
	if (token < 0 || token >= (int) m_scan.tokens.size() || word(token) != text)
		return false;
	const auto &t = m_scan.tokens[size_t(token)];
	return !isComment(t) && !isText(t) && t.style != ScanStyle::Interpolation;
}

bool ScriptCompleter::isName(int token) const
{
	return token >= 0 && token < (int) m_scan.tokens.size() && m_scan.tokens[size_t(token)].style == ScanStyle::Identifier;
}

int ScriptCompleter::tokenBefore(long pos) const
{
	auto it = std::partition_point(m_scan.tokens.begin(), m_scan.tokens.end(), [pos](const ScanToken &t) { return t.pos < pos; });
	return int(it - m_scan.tokens.begin()) - 1;
}

int ScriptCompleter::next(int token) const
{
	for (int i = token + 1; i < (int) m_scan.tokens.size(); i++)
		if (!isComment(m_scan.tokens[size_t(i)]))
			return i;
	return -1;
}

int ScriptCompleter::previous(int token) const
{
	for (int i = token - 1; i >= 0; i--)
		if (!isComment(m_scan.tokens[size_t(i)]))
			return i;
	return -1;
}

int ScriptCompleter::closing(int token) const
{
	int depth = 0;
	for (int i = token; i >= 0; i = next(i))
	{
		if (isWord(i, "(") || isWord(i, "[") || isWord(i, "{"))
			depth++;
		else if ((isWord(i, ")") || isWord(i, "]") || isWord(i, "}")) && --depth <= 0)
			return i;
	}
	return -1;
}

int ScriptCompleter::opening(int token) const
{
	int depth = 0;
	for (int i = token; i >= 0; i = previous(i))
	{
		if (isWord(i, ")") || isWord(i, "]") || isWord(i, "}"))
			depth++;
		else if ((isWord(i, "(") || isWord(i, "[") || isWord(i, "{")) && --depth <= 0)
			return i;
	}
	return -1;
}

// ─────────────────────────────────────────────────
//  Names of the script
// ─────────────────────────────────────────────────

void ScriptCompleter::readImports()
{
	const int count = (int) m_scan.tokens.size();
	for (int i = 0; i < count; i++)
	{
		if (!isWord(i, "import"))
			continue;
		const int line = m_scan.tokens[size_t(i)].line;
		auto same_line = [&](int k) { return k >= 0 && k < count && m_scan.tokens[size_t(k)].line == line; };
		int k = next(i);
		while (same_line(k) && isName(k))
		{
			Import import;
			import.module = import.alias = std::string(word(k));
			k = next(k);
			if (same_line(k) && isWord(k, "as"))
			{
				k = next(k);
				if (same_line(k) && isName(k))
				{
					import.alias = std::string(word(k));
					k = next(k);
				}
			}
			if (same_line(k) && isWord(k, "for"))
			{
				k = next(k);
				import.all = same_line(k) && isWord(k, "*");
				while (same_line(k) && isName(k))
				{
					std::string name(word(k)), alias = name;
					k = next(k);
					if (same_line(k) && isWord(k, "as"))
					{
						k = next(k);
						if (same_line(k) && isName(k))
						{
							alias = std::string(word(k));
							k = next(k);
						}
					}
					import.names.emplace_back(std::move(name), std::move(alias));
					if (!same_line(k) || !isWord(k, ","))
						break;
					k = next(k);
				}
				k = -1; // the names after `for` are the end of the statement
			}
			m_imports.push_back(std::move(import));
			if (!same_line(k) || !isWord(k, ","))
				break;
			k = next(k);
		}
	}
}

void ScriptCompleter::readNames()
{
	const auto &tokens = m_scan.tokens;
	const int last_line = std::max(0, (int) m_scan.lines.size() - 1);

	// The innermost block that contains a line. The blocks are in the order in which they are opened, so that it is the
	// last one. `strict`: a block that starts on this line does not count.
	auto scope = [&](Name &name, int line, bool strict) {
		name.first_line = 0;
		name.last_line = last_line;
		for (const auto &b : m_scan.blocks)
		{
			if (b.first_line > line)
				break;
			if (b.kind == BlockKind::Bracket || b.kind == BlockKind::Class || b.kind == BlockKind::Field || b.end_line < line
			    || (strict && b.first_line == line))
				continue;
			name.first_line = b.first_line;
			name.last_line = b.end_line;
		}
		for (const auto &b : m_scan.blocks)
			if ((b.kind == BlockKind::Function || b.kind == BlockKind::Method || b.kind == BlockKind::Accessor)
			    && b.first_line <= name.first_line && name.last_line <= b.end_line)
				name.local = true;
	};
	auto add = [&](int token, CompletionKind kind, bool strict) -> Name & {
		Name n;
		n.kind = kind;
		n.name = std::string(word(token));
		n.token = token;
		scope(n, tokens[size_t(token)].line, strict);
		m_names.push_back(std::move(n));
		return m_names.back();
	};
	auto read_type = [&](Name &name, int k) {
		if (isWord(k, "as") && isName(next(k)))
		{
			k = next(k);
			name.type = readType(&k);
		}
		return k;
	};

	for (int i = 0; i < (int) tokens.size(); i++)
	{
		if (tokens[size_t(i)].style != ScanStyle::Keyword)
			continue;
		std::string_view keyword = word(i);
		if (keyword == "var" || keyword == "const")
		{
			int k = next(i);
			if (isWord(k, "ref"))
				k = next(k);
			if (!isName(k))
				continue;
			Name &name = add(k, keyword == "const" ? CompletionKind::Constant : CompletionKind::Variable, true);
			k = read_type(name, next(k));
			if (isWord(k, "="))
				name.value = next(k);
		}
		else if (keyword == "for")
		{
			// Not the names of an import.
			bool is_import = false;
			for (int k = i - 1; k >= 0 && tokens[size_t(k)].line == tokens[size_t(i)].line; k--)
				is_import = is_import || isWord(k, "import");
			int k = next(i);
			if (is_import)
				continue;
			if (isWord(k, "ref"))
				k = next(k);
			if (!isName(k))
				continue;
			int second = isWord(next(k), ",") ? next(next(k)) : -1;
			size_t first = m_names.size();
			add(k, CompletionKind::Variable, false);
			if (isName(second))
				add(second, CompletionKind::Variable, false);
			k = next(isName(second) ? second : k);
			if (isWord(k, "in"))
			{
				if (isName(second))
					m_names[first].type = "Integer";
				m_names.back().value = next(k);
				m_names.back().element = true;
			}
			else if (isWord(k, "="))
				m_names[first].type = "Integer";
		}
		else if (keyword == "catch")
		{
			int k = next(i);
			if (isName(k) && tokens[size_t(k)].line == tokens[size_t(i)].line)
			{
				Name &name = add(k, CompletionKind::Variable, false);
				name.type = "Error";
				read_type(name, next(k));
			}
		}
		else if (keyword == "function" || keyword == "method" || keyword == "set")
		{
			int k = next(i);
			if (isName(k))
				k = next(k);
			if (isWord(k, "("))
				readParameters(k);
		}
	}
}

void ScriptCompleter::readParameters(int open)
{
	const int close = closing(open);
	int depth = 0;
	bool start = true;
	for (int k = next(open); k >= 0 && k != close; k = next(k))
	{
		if (isWord(k, "(") || isWord(k, "[") || isWord(k, "{"))
			depth++;
		else if (isWord(k, ")") || isWord(k, "]") || isWord(k, "}"))
			depth--;
		else if (isWord(k, ",") && depth == 0)
		{
			start = true;
			continue;
		}
		if (isWord(k, "ref"))
			continue;
		if (start && isName(k))
		{
			Name n;
			n.kind = CompletionKind::Parameter;
			n.name = std::string(word(k));
			n.token = k;
			n.local = true;
			const int line = m_scan.tokens[size_t(open)].line;
			n.first_line = n.last_line = line;
			for (const auto &b : m_scan.blocks)
				if ((b.kind == BlockKind::Function || b.kind == BlockKind::Method || b.kind == BlockKind::Accessor)
				    && b.first_line <= line && line <= b.end_line)
				{
					n.first_line = b.first_line;
					n.last_line = b.end_line;
				}
			int t = next(k);
			if (isWord(t, "as") && isName(next(t)))
			{
				t = next(t);
				n.type = readType(&t);
			}
			if (isWord(t, "="))
				n.value = next(t);
			m_names.push_back(std::move(n));
		}
		start = false;
	}
}

const ScriptCompleter::Name *ScriptCompleter::find(std::string_view name, int line) const
{
	// The innermost declaration; among those of the same block, the last one before the line.
	const Name *best = nullptr;
	for (const auto &n : m_names)
	{
		if (n.name != name || line < n.first_line || line > n.last_line)
			continue;
		const bool after = m_scan.tokens[size_t(n.token)].line > line;
		if (!best || n.first_line > best->first_line || (n.first_line == best->first_line && !after))
			best = &n;
	}
	return best;
}

const OutlineItem *ScriptCompleter::outlineItem(std::string_view name, OutlineKind kind, int parent) const
{
	for (const auto &item : m_scan.outline)
		if (item.kind == kind && item.name == name && (parent < 0 || item.parent == parent))
			return &item;
	return nullptr;
}

const ScriptCompleter::Module *ScriptCompleter::module(const std::string &name, const std::string &directory) const
{
	if (!m_sources.runtime)
		return nullptr;
	auto [it, added] = m_module_paths.try_emplace({ directory, name });
	if (added)
	{
		const String found = m_sources.runtime->find_module(to_string(name), to_string(directory));
		it->second = std::string(found.data(), size_t(found.size()));
	}
	return it->second.empty() ? nullptr : moduleAt(it->second);
}

const ScriptCompleter::Module *ScriptCompleter::moduleAt(const std::string &path) const
{
	if (auto it = m_modules.find(path); it != m_modules.end())
		return it->second.get();
	static std::map<std::string, std::shared_ptr<Module>> cache;
	auto &entry = cache[path];
	const QFileInfo info(qstr(path));
	if (!entry || entry->modified != info.lastModified() || entry->size != info.size())
	{
		entry = std::make_shared<Module>();
		entry->path = path;
		entry->modified = info.lastModified();
		entry->size = info.size();
		QFile file(info.filePath());
		if (file.open(QIODevice::ReadOnly))
			entry->text = file.readAll().toStdString();
		entry->scan = scan_script(entry->text);
		entry->lines = lineStarts(entry->text);
		const Sources none;
		entry->imports = ScriptCompleter(entry->scan, entry->text, none).m_imports;
	}
	m_modules[path] = entry;
	return entry.get();
}

// ─────────────────────────────────────────────────
//  Classes
// ─────────────────────────────────────────────────

std::string ScriptCompleter::shown(const std::string &type)
{
	const auto pos = type.rfind('#');
	return pos == std::string::npos ? type : type.substr(pos + 1);
}

ScriptCompleter::ClassPlace ScriptCompleter::placeOf(const Module &m)
{
	return { &m.scan, m.text, &m.lines, &m.imports, QFileInfo(qstr(m.path)).absolutePath().toStdString(), m.path, nullptr };
}

ScriptCompleter::ClassPlace ScriptCompleter::classNamed(const ClassPlace &from, const std::string &type) const
{
	auto look = [](ClassPlace place, std::string_view name, bool only_public) {
		for (const auto &item : place.scan->outline)
			if (item.kind == OutlineKind::Class && item.name == name && (!only_public || isPublic(*place.scan, item)))
			{
				place.item = &item;
				return place;
			}
		return ClassPlace();
	};
	if (type.empty())
		return {};
	if (const auto pos = type.rfind('#'); pos != std::string::npos)
		return look(placeOf(*moduleAt(type.substr(0, pos))), std::string_view(type).substr(pos + 1), false);
	if (const auto dot = type.find('.'); dot != std::string::npos)
	{
		for (const auto &i : *from.imports)
			if (type.compare(0, dot, i.alias) == 0)
				if (const Module *m = module(i.module, from.directory))
					return look(placeOf(*m), std::string_view(type).substr(dot + 1), true);
		return {};
	}
	if (auto found = look(from, type, false); found.item)
		return found;
	for (const auto &i : *from.imports)
	{
		std::string imported = i.all ? type : std::string();
		for (const auto &x : i.names)
			if (x.second == type)
				imported = x.first;
		if (const Module *m = imported.empty() ? nullptr : module(i.module, from.directory))
			if (auto found = look(placeOf(*m), imported, true); found.item)
				return found;
	}
	if (from.file.empty())
		for (const auto &path : m_sources.modules)
			if (auto found = look(placeOf(*moduleAt(path)), type, true); found.item)
				return found;
	return {};
}

std::vector<ScriptCompleter::ClassPlace> ScriptCompleter::classChain(const std::string &type, std::string *rest) const
{
	std::vector<ClassPlace> chain;
	ClassPlace from = script();
	*rest = type;
	for (int i = 0; i < MAX_DEPTH && !rest->empty(); i++)
	{
		from = classNamed(from, *rest);
		if (!from.item)
			break;
		chain.push_back(from);
		*rest = class_base(*from.scan, from.text, *from.item);
	}
	return chain;
}

std::vector<ScriptCompleter::ClassPlace> ScriptCompleter::classAt(int token, std::string *rest) const
{
	rest->clear();
	if (!isName(token))
		return {};
	std::string type(word(token));
	if (const int dot = previous(token); isWord(dot, "."))
	{
		const int owner = previous(dot);
		if (!isName(owner) || isWord(previous(owner), ".") || find(word(owner), m_scan.tokens[size_t(token)].line))
			return {};
		type = std::string(word(owner)) + "." + type;
	}
	return classChain(type, rest);
}

std::vector<ScriptCompleter::Declaration> ScriptCompleter::initsOf(const std::vector<ClassPlace> &chain)
{
	std::vector<Declaration> result;
	for (const auto &c : chain)
		for (const auto *m : class_inits(*c.scan, c.text, *c.item))
			result.push_back(c.declaration(m));
	return result;
}

std::vector<ScriptCompleter::ClassField> ScriptCompleter::namedFields(const std::vector<ClassPlace> &chain, const std::string &rest)
{
	std::vector<ClassField> result;
	if (chain.empty() || !initsOf(chain).empty())
		return result;
	if (rest == "Error")
		result.push_back({ { QStringLiteral("message"), QStringLiteral("String"), QStringLiteral("null"), nullptr, true }, {} });
	// The fields of the base class come first; one that is declared again takes the place of the first one.
	for (auto c = chain.rbegin(); c != chain.rend(); ++c)
		for (const auto &f : class_fields(*c->scan, c->text, *c->item))
		{
			ClassField field{ f, commentOf(c->declaration(f.item)).description };
			auto it = std::find_if(result.begin(), result.end(), [&f](const ClassField &known) { return known.field.name == f.name; });
			if (it != result.end())
			{
				if (!f.has_default) // the first declaration still gives the value
					field.field.default_value = it->field.default_value;
				*it = field;
			}
			else
				result.push_back(field);
		}
	std::erase_if(result, [](const ClassField &f) { return !f.field.settable; });
	return result;
}

std::string ScriptCompleter::typeOfValue(const std::string &name) const
{
	if (name.empty() || classNamed(script(), name).item || ApiIndex::instance().find(name))
		return name;
	for (const auto &i : m_imports)
		if (const Module *m = module(i.module))
			for (const auto &item : m->scan.outline)
				if (item.kind == OutlineKind::Class && item.name == name)
					return m->path + "#" + name;
	return name;
}

std::string ScriptCompleter::readType(int *token) const
{
	std::string type(word(*token));
	int k = next(*token);
	while (isWord(k, ".") && isName(next(k)))
	{
		type += "." + std::string(word(next(k)));
		k = next(next(k));
	}
	*token = k;
	return type;
}

// ─────────────────────────────────────────────────
//  Types
// ─────────────────────────────────────────────────

std::string ScriptCompleter::typeOf(int start, int *end, bool element, int depth) const
{
	if (end)
		*end = -1;
	if (start < 0 || depth > MAX_DEPTH)
		return {};
	const auto &t = m_scan.tokens[size_t(start)];
	std::string type, element_type;
	int k = next(start);

	if (isText(t) || t.style == ScanStyle::Interpolation)
	{
		// The parts of the text, and the expressions between braces.
		int braces = 0;
		k = start;
		while (k >= 0 && (braces > 0 || isText(m_scan.tokens[size_t(k)]) || m_scan.tokens[size_t(k)].style == ScanStyle::Interpolation))
		{
			if (m_scan.tokens[size_t(k)].style == ScanStyle::Interpolation)
				braces += word(k) == "{" ? 1 : -1;
			k = next(k);
		}
		type = "String";
	}
	else if (t.style == ScanStyle::Number)
		type = word(start).find_first_of(".eE") == std::string_view::npos ? "Integer" : "Float";
	else if (isWord(start, "true") || isWord(start, "false"))
		type = "Boolean";
	else if (isWord(start, "["))
	{
		type = "List";
		// The type of the elements, if they all have the same one.
		const int close = closing(start);
		bool same = true;
		for (int i = next(start); same && i >= 0 && i != close;)
		{
			int after = -1;
			std::string one = typeOf(i, &after, false, depth + 1);
			same = !one.empty() && (element_type.empty() || one == element_type) && (after == close || isWord(after, ","));
			element_type = one;
			i = after == close ? close : next(after);
		}
		if (!same)
			element_type.clear();
		k = close < 0 ? -1 : next(close);
	}
	else if (isWord(start, "{"))
	{
		const int close = closing(start);
		type = "Table";
		// A set has no colons.
		if (int first = next(start); first >= 0 && first != close)
		{
			int after = -1;
			typeOf(first, &after, false, depth + 1);
			if (after >= 0 && (after == close || isWord(after, ",")))
				type = "Set";
		}
		k = close < 0 ? -1 : next(close);
	}
	else if (isWord(start, "@"))
	{
		type = "Array";
		k = closing(next(start));
		k = k < 0 ? -1 : next(k);
	}
	else if (isWord(start, "("))
	{
		const int close = closing(start);
		int after = -1;
		type = typeOf(next(start), &after, false, depth + 1);
		if (after != close)
			type.clear();
		k = close < 0 ? -1 : next(close);
	}
	else if (isWord(start, "cast"))
	{
		for (k = next(start); k >= 0 && !isWord(k, "as") && m_scan.tokens[size_t(k)].line == t.line; k = next(k)) { }
		if (isWord(k, "as") && isName(next(k)))
		{
			k = next(k);
			type = readType(&k);
		}
	}
	else if (isWord(start, "this"))
	{
		for (const auto &item : m_scan.outline)
			if (item.kind == OutlineKind::Class && item.line <= t.line && t.line <= item.end_line)
				type = item.name;
	}
	else if (isName(start))
	{
		if (isWord(k, "("))
		{
			const int close = closing(k);
			type = resultOf(word(start), k, false, depth + 1);
			element_type = resultOf(word(start), k, true, depth + 1);
			k = close < 0 ? -1 : next(close);
		}
		else if (const int name = isWord(k, ".") ? next(k) : -1; isName(name) && isWord(next(name), "(") && !find(word(start), t.line)
		         && classNamed(script(), std::string(word(start)) + "." + std::string(word(name))).item)
		{
			type = std::string(word(start)) + "." + std::string(word(name)); // `module.Vowel(...)`
			const int close = closing(next(name));
			k = close < 0 ? -1 : next(close);
		}
		else
		{
			type = typeOfName(start, false, depth + 1);
			element_type = typeOfName(start, true, depth + 1);
		}
	}
	else
		return {};

	// Fields and elements.
	while (k >= 0)
	{
		if (isWord(k, "."))
		{
			int field = next(k);
			if (field < 0)
				break;
			type = typeOfField(type, word(field));
			element_type.clear();
			k = next(field);
		}
		else if (isWord(k, "[") && m_scan.tokens[size_t(k)].pos == m_scan.tokens[size_t(k - 1)].pos + m_scan.tokens[size_t(k - 1)].length)
		{
			const int close = closing(k);
			type = type == "String" ? type : element_type;
			element_type.clear();
			k = close < 0 ? -1 : next(close);
		}
		else
			break;
	}
	if (end)
		*end = k;
	return element ? element_type : type;
}

std::string ScriptCompleter::typeOfName(int token, bool element, int depth) const
{
	auto type = declaredTypeOfName(token, element, depth);
	if (!type.empty() || element)
		return type;
	// The value of the variable after the last run.
	const std::string_view name = word(token);
	const Name *n = find(name, m_scan.tokens[size_t(token)].line);
	if (n && !n->local && n->kind == CompletionKind::Variable)
		for (const auto &v : m_sources.values)
			if (v.first == name)
				return typeOfValue(v.second);
	return type;
}

std::string ScriptCompleter::declaredTypeOfName(int token, bool element, int depth) const
{
	const std::string_view name = word(token);
	const auto &t = m_scan.tokens[size_t(token)];
	if (const Name *n = find(name, t.line))
	{
		if (!n->type.empty())
			return element ? std::string() : n->type;
		if (n->value < 0 || n->value >= token)
			return {};
		// The value must be a whole expression: `x = get_sounds()[1]`, but not `x = a + b`.
		int end = -1;
		std::string type = typeOf(n->value, &end, n->element || element, depth + 1);
		if (n->element && element)
			return {};
		if (end >= 0 && m_scan.tokens[size_t(end)].line == m_scan.tokens[size_t(n->value)].line && !isWord(end, "do")
		    && !isWord(end, ";") && !isWord(end, ",") && !isWord(end, ")") && !isWord(end, "end"))
			return {};
		return type;
	}
	if (element)
		return {};
	for (const auto &v : m_sources.variables)
		if (v.first == name)
			return v.second;
	if (m_sources.console && m_sources.runtime)
		for (const auto &v : m_sources.runtime->session_names())
			if (std::string_view(v.first.data(), size_t(v.first.size())) == name)
				return std::string(v.second.data(), size_t(v.second.size()));
	if (name == "PI" || name == "E" || name == "nan" || name == "inf")
		return "Float";
	return name == "phon" ? "Table" : std::string();
}

std::string ScriptCompleter::typeOfField(const std::string &type, std::string_view field) const
{
	std::string rest;
	for (const auto &c : classChain(type, &rest))
		for (const auto &f : class_fields(*c.scan, c.text, *c.item))
		{
			if (f.name.toStdString() != field)
				continue;
			// The name of the type is that of the file that declares the field.
			const std::string name = f.type.toStdString();
			const ClassPlace place = c.file.empty() ? ClassPlace() : classNamed(c, name);
			return !place.item ? name : place.file.empty() ? place.item->name : place.file + "#" + place.item->name;
		}
	if (!rest.empty())
		for (const auto &f : ApiIndex::instance().fields(rest))
			if (f.name == field)
				return f.type;
	return {};
}

std::string ScriptCompleter::resultOf(std::string_view function, int open, bool element, int depth) const
{
	if (classNamed(script(), std::string(function)).item)
		return element ? std::string() : std::string(function);
	if (outlineItem(function, OutlineKind::Function))
	{
		// The type written after the parameters.
		for (int i = 0; i < (int) m_scan.tokens.size() && !element; i++)
		{
			if (!isWord(i, "function") || word(next(i)) != function || !isWord(next(next(i)), "("))
				continue;
			int k = next(closing(next(next(i))));
			return isWord(k, "as") && isName(next(k)) ? std::string(word(next(k))) : std::string();
		}
		return {};
	}
	const ApiEntry *e = ApiIndex::instance().find(function);
	if (!e || e->versions.empty())
		return {};
	std::string first;
	if (int k = next(open); k >= 0 && !isWord(k, ")"))
		first = typeOf(k, nullptr, false, depth + 1);
	std::set<std::string> results;
	for (const auto &v : e->versions)
		if (first.empty() || v.parameters.empty() || v.parameters[0].type == "Object" || first == v.parameters[0].type
		    || ApiIndex::isA(first, v.parameters[0].type))
			results.insert(element ? v.element : v.result);
	return results.size() == 1 && *results.begin() != "Null" ? *results.begin() : std::string();
}

std::string ScriptCompleter::typeBefore(int end) const
{
	// Go back to the start of the expression: `get_sounds()[1].path`.
	int start = previous(end);
	while (start >= 0)
	{
		if (isWord(start, ")") || isWord(start, "]") || isWord(start, "}"))
		{
			start = opening(start);
			int before = previous(start);
			const bool attached = before >= 0 && start >= 0
			    && m_scan.tokens[size_t(before)].pos + m_scan.tokens[size_t(before)].length == m_scan.tokens[size_t(start)].pos;
			if (attached && (isName(before) || isWord(before, "]") || isWord(before, ")") || isWord(before, "this")))
			{
				start = before;
				continue;
			}
		}
		if (isWord(previous(start), "."))
			start = previous(previous(start));
		else
			break;
	}
	int after = -1;
	std::string type = typeOf(start, &after, false, 0);
	// typeOf() goes on through the fields that follow: stop at `end`.
	if (after == end || !isWord(end, "."))
		return type;

	// The expression goes on after `end` (`sound.pa|th`): the same expression with the rest of the text cut off.
	const auto &stop = m_scan.tokens[size_t(end)];
	const std::string_view text = m_text.substr(0, size_t(stop.pos));
	const TokenScan scan = scan_script(text);
	return ScriptCompleter(scan, text, m_sources).typeBefore((int) scan.tokens.size());
}

// ─────────────────────────────────────────────────
//  Completion
// ─────────────────────────────────────────────────

QVector<CompletionItem> ScriptCompleter::templates()
{
	auto make = [](const char *name, const QString &detail, const char *text) {
		CompletionItem item;
		item.kind = CompletionKind::Template;
		item.name = QString::fromLatin1(name);
		item.detail = detail;
		item.insert = QString::fromLatin1(text);
		item.description = tr("Inserts the structure. Press Tab to go to the next part.");
		return item;
	};
	return {
		make("for", tr("each element"), "for ${item} in ${list} do\n\t${}\nend"),
		make("for", tr("numbers"), "for ${i} = ${1} to ${n} do\n\t${}\nend"),
		make("if", tr("condition"), "if ${condition} then\n\t${}\nend"),
		make("if", tr("two cases"), "if ${condition} then\n\t${}\nelse\n\t${}\nend"),
		make("while", tr("loop"), "while ${condition} do\n\t${}\nend"),
		make("repeat", tr("loop"), "repeat\n\t${}\nuntil ${condition}"),
		make("function", tr("definition"), "function ${name}(${parameters})\n\t${}\nend"),
		make("class", tr("definition"), "class ${Name}\n\tfield ${name} as ${Type}\nend"),
		make("try", tr("with catch"), "try\n\t${}\ncatch e\n\t${}\nend"),
	};
}

QVector<CompletionItem> ScriptCompleter::fieldsOf(const std::string &type) const
{
	QVector<CompletionItem> items;
	if (type.empty())
		return items;
	auto add = [&items](const std::string &name, const QString &field_type, const QString &description) {
		for (const auto &item : items)
			if (item.name == qstr(name))
				return;
		CompletionItem item;
		item.kind = CompletionKind::Field;
		item.name = qstr(name);
		item.detail = field_type;
		item.description = description;
		items.append(item);
	};
	std::string rest;
	for (const auto &c : classChain(type, &rest))
	{
		const int index = int(c.item - c.scan->outline.data());
		for (const auto &f : c.scan->outline)
			if (f.kind == OutlineKind::Field && f.parent == index && !f.name.empty() && !(f.is_local && !c.file.empty()))
				add(f.name, qstr(f.detail), commentOf(c.declaration(&f)).description);
	}
	if (!rest.empty())
		for (const auto &f : ApiIndex::instance().fields(rest))
			add(f.name, qstr(f.type), qstr(f.description));
	return items;
}

std::string ScriptCompleter::argumentName(long pos) const
{
	for (int i = tokenBefore(pos); i >= 0; i = previous(i))
	{
		if (isWord(i, ")") || isWord(i, "]") || isWord(i, "}"))
		{
			i = opening(i);
			if (i < 0)
				break;
		}
		else if (isWord(i, ",") || isWord(i, "("))
		{
			const int first = next(i);
			return isName(first) && isWord(next(first), "=") ? std::string(word(first)) : std::string();
		}
		else if (isWord(i, "[") || isWord(i, "{"))
			break;
	}
	return {};
}

std::string ScriptCompleter::enclosingCall(long pos, long *open, int *argument) const
{
	int commas = 0;
	for (int i = tokenBefore(pos); i >= 0; i = previous(i))
	{
		if (isComment(m_scan.tokens[size_t(i)]))
			continue;
		if (isWord(i, ")") || isWord(i, "]") || isWord(i, "}"))
		{
			i = opening(i);
			if (i < 0)
				break;
		}
		else if (isWord(i, ","))
			commas++;
		else if (isWord(i, "[") || isWord(i, "{"))
			break;
		else if (isWord(i, "("))
		{
			const int name = previous(i);
			if (!isName(name) || isWord(previous(name), "function") || isWord(previous(name), "method"))
				break;
			if (open)
				*open = long(m_scan.tokens[size_t(i)].pos);
			if (argument)
				*argument = commas;
			return std::string(word(name));
		}
		else if (m_scan.tokens[size_t(i)].style == ScanStyle::Keyword && m_scan.tokens[size_t(i)].first)
			break; // a statement
	}
	return {};
}

Completion ScriptCompleter::complete(long pos, bool on_demand) const
{
	Completion result;
	result.start = result.end = pos;
	const auto size = (long) m_text.size();
	while (result.start > 0 && isWordByte(m_text[size_t(result.start) - 1]))
		result.start--;
	while (result.end < size && isWordByte(m_text[size_t(result.end)]))
		result.end++;
	const std::string prefix(m_text.substr(size_t(result.start), size_t(pos - result.start)));
	result.prefix = qstr(prefix);
	if (!prefix.empty() && std::isdigit((unsigned char) prefix[0]))
		return result;
	// In the middle of a word, only if the user asks.
	if (!on_demand && result.end > pos)
		return result;

	auto lineAt = [this](long where) {
		return int(std::upper_bound(m_lines.begin(), m_lines.end(), size_t(where)) - m_lines.begin()) - 1;
	};

	// The token that contains the caret, or that ends at it.
	int current = tokenBefore(pos);
	if (current >= 0)
	{
		const auto &t = m_scan.tokens[size_t(current)];
		const bool inside = pos < t.pos + t.length;
		if (isComment(t) && (inside || t.line == lineAt(pos)))
			return result;
		if (isText(t))
		{
			// After the last quotation mark, the text is over.
			const char last = m_text[size_t(t.pos + t.length) - 1];
			if (inside || (last != '"' && last != '\'') || t.length == 1)
				return result;
		}
		if (t.style == ScanStyle::Number && !inside && t.pos + t.length == pos)
			return result;
	}
	const bool at_word = !prefix.empty();
	const int before = at_word ? previous(current) : (current >= 0 && isComment(m_scan.tokens[size_t(current)]) ? previous(current) : current);
	const int line = lineAt(result.start);
	const bool same_line = before >= 0 && m_scan.tokens[size_t(before)].line == line;

	QVector<CompletionItem> items;
	auto add = [&items](CompletionKind kind, const QString &name, const QString &detail, const QString &description, int rank) -> CompletionItem & {
		CompletionItem item;
		item.kind = kind;
		item.name = name;
		item.detail = detail;
		item.description = description;
		item.rank = rank;
		items.append(item);
		return items.last();
	};
	auto add_type_names = [&]() {
		for (const auto &item : m_scan.outline)
			if (item.kind == OutlineKind::Class)
				add(CompletionKind::Class, qstr(item.name), {}, commentOf(item).description, 1);
		for (const auto &i : m_imports)
		{
			// Those that the script can name directly, and the modules that have some.
			const Module *m = module(i.module);
			bool has_class = false;
			for (size_t k = 0; m && k < m->scan.outline.size(); k++)
			{
				const auto &item = m->scan.outline[k];
				if (item.kind != OutlineKind::Class || !isPublic(m->scan, item))
					continue;
				has_class = true;
				const QString description = commentOf({ &m->scan, m->text, &m->lines, &item, {} }).description;
				if (i.all)
					add(CompletionKind::Class, qstr(item.name), {}, description, 1);
				for (const auto &x : i.names)
					if (x.first == item.name)
						add(CompletionKind::Class, qstr(x.second), {}, description, 1);
			}
			if (has_class)
				add(CompletionKind::Module, qstr(i.alias), {}, {}, 1);
		}
		for (const auto &e : ApiIndex::instance().entries())
			if (e.kind == ApiKind::Type)
				add(CompletionKind::Type, qstr(e.name), {}, qstr(e.description), 4);
	};
	auto add_module_names = [&](const Module *m, int rank, bool only_functions = false) {
		if (!m)
			return;
		for (const auto &item : m->scan.outline)
			if (isPublic(m->scan, item) && (!only_functions || item.kind == OutlineKind::Function))
				add(kindOf(item.kind), qstr(item.name), qstr(item.detail),
				    commentOf({ &m->scan, m->text, &m->lines, &item, {} }).description, rank);
	};

	int minimum = 2; // number of letters before the list appears by itself

	// In a class: the method that initializes its fields.
	auto add_init = [&](const QString &keyword) {
		if (m_sources.console)
			return;
		const QString text = class_init_template(m_scan, m_text, line);
		if (!text.isEmpty())
			add(CompletionKind::Template, QStringLiteral("init"), tr("from the fields"),
			    tr("Inserts the method init, with a parameter for each field that has no default value."), 0).insert = keyword + text;
	};

	// `import`: which part of the statement is it?
	int import = -1;
	for (int k = before; k >= 0 && m_scan.tokens[size_t(k)].line == line; k--)
		if (isWord(k, "import"))
			import = k;

	if (same_line && isWord(before, "."))
	{
		const int name = previous(before);
		const Import *imported = nullptr;
		if (isName(name) && !isWord(previous(name), ".") && !find(word(name), line))
			for (const auto &i : m_imports)
				if (i.alias == word(name))
					imported = &i;
		minimum = 0;
		if (imported)
			add_module_names(module(imported->module), 0);
		else
		{
			const std::string type = typeBefore(before);
			items = fieldsOf(type);
			if (type.empty() && (on_demand || prefix.size() >= 2))
			{
				// Not known: the fields of all the types.
				std::set<QString> seen;
				auto add_fields = [&](const std::string &owner) {
					for (auto &item : fieldsOf(owner))
					{
						if (!seen.insert(item.name).second)
							continue;
						item.detail = tr("field of %1").arg(qstr(shown(owner)));
						items.append(item);
					}
				};
				for (const auto &item : m_scan.outline)
					if (item.kind == OutlineKind::Class)
						add_fields(item.name);
				for (const auto &i : m_imports)
					if (const Module *m = module(i.module))
						for (const auto &item : m->scan.outline)
							if (item.kind == OutlineKind::Class && isPublic(m->scan, item))
								add_fields(m->path + "#" + item.name);
				for (const auto &e : ApiIndex::instance().entries())
					if (e.kind == ApiKind::Type)
						add_fields(e.name);
			}
		}
	}
	else if (import >= 0)
	{
		minimum = 0;
		int introducer = before;
		while (introducer > import && !isWord(introducer, "for"))
			introducer--;
		if (isWord(before, "as"))
			return result;
		if (introducer > import)
		{
			// The names of the module.
			if (isWord(before, "for") || isWord(before, ","))
				add_module_names(module(std::string(word(previous(introducer)))), 0);
		}
		else if (before == import || isWord(before, ","))
		{
			if (m_sources.runtime)
				for (const auto &name : m_sources.runtime->find_modules(to_string(m_sources.directory)))
					add(CompletionKind::Module, QString::fromUtf8(name.data(), (qsizetype) name.size()), {}, {}, 0);
		}
		else
			add(CompletionKind::Keyword, QStringLiteral("for"), {}, tr("Imports names of the module, or * for all of them."), 0),
			add(CompletionKind::Keyword, QStringLiteral("as"), {}, tr("Gives another name to the module."), 0);
	}
	else if (same_line && (isWord(before, "as") || isWord(before, "is")))
	{
		add_type_names();
	}
	else if (same_line && isWord(before, "method"))
	{
		minimum = 0;
		add_init({});
	}
	else if (same_line && (isWord(before, "var") || isWord(before, "const") || isWord(before, "function")
	                       || isWord(before, "class") || isWord(before, "field") || isWord(before, "catch") || isWord(before, "for")))
	{
		return result; // a new name
	}
	else
	{
		// The options of the function, at the start of an argument.
		long open = -1;
		const std::string function = enclosingCall(result.start, &open);
		if (!function.empty() && (isWord(before, "(") || isWord(before, ",")))
		{
			std::set<std::string> given;
			for (int k = tokenBefore(open) + 1; k >= 0 && k < (int) m_scan.tokens.size() && m_scan.tokens[size_t(k)].pos < result.start; k++)
				if (isWord(k, "=") && isName(previous(k)))
					given.insert(std::string(word(previous(k))));
			auto add_option = [&](const std::string &name, const QString &description) {
				if (!given.count(name))
					add(CompletionKind::Option, qstr(name), QStringLiteral("="), description, 0).insert = qstr(name) + QStringLiteral(" = ");
			};
			auto described = [](const QString &type, const QString &description) {
				return type.isEmpty() || description.isEmpty() ? type + description : type + QStringLiteral(". ") + description;
			};
			const int callee = previous(tokenBefore(open + 1));
			const auto functions = functionsAt(callee);
			std::string rest;
			const auto chain = classAt(callee, &rest);
			// The parameters of `init` that are not given by their places.
			int argument = 0;
			enclosingCall(result.start, &open, &argument);
			const int placed = argument - (int) given.size();
			for (const auto &m : initsOf(chain))
			{
				const ScriptComment comment = commentOf(m);
				int place = 0;
				for (const auto &p : script_parameters(qstr(m.item->detail)))
				{
					if (!p.default_value.isEmpty())
						add_option(p.name.toStdString(), optionText(comment, p));
					else if (place++ >= placed && !p.type.endsWith(QLatin1String("...")) && !p.name.endsWith(QLatin1String("...")))
						add_option(p.name.toStdString(), described(p.type, comment.parameter(p.name)));
				}
			}
			for (const auto &f : namedFields(chain, rest)) // a class without `init`
				add_option(f.field.name.toStdString(), described(f.field.type, f.description));
			for (const auto &d : functions)
			{
				const ScriptComment comment = commentOf(d);
				for (const auto &p : script_parameters(qstr(d.item->detail)))
					if (!p.default_value.isEmpty())
						add_option(p.name.toStdString(), optionText(comment, p));
			}
			const ApiEntry *e = functions.empty() || functions[0].scan != &m_scan ? ApiIndex::instance().find(function) : nullptr;
			if (e)
				for (const auto &o : e->options)
					add_option(o.name, qstr(o.description));
		}

		// The names of the script. The one that is being typed does not count as a declaration.
		std::set<std::string> seen;
		for (const auto &n : m_names)
		{
			if (line < n.first_line || line > n.last_line || n.token == current || !seen.insert(n.name).second)
				continue;
			const Name *declared = find(n.name, line);
			std::string type = declared ? typeOfName(declared->token, false, 0) : std::string();
			if (type.empty() && declared && declared->value >= 0)
			{
				int end = -1;
				type = typeOf(declared->value, &end, declared->element, 0);
				if (end >= 0 && m_scan.tokens[size_t(end)].line == m_scan.tokens[size_t(declared->value)].line && !isWord(end, "do"))
					type.clear();
			}
			const Name &shown = declared ? *declared : n;
			add(shown.kind, qstr(n.name), qstr(ScriptCompleter::shown(type)), shown.kind == CompletionKind::Parameter ? parameterHelp(shown.token)
			    : commentAbove(m_scan.tokens[size_t(shown.token)].line), n.local ? 0 : 1);
		}
		for (const auto &item : m_scan.outline)
		{
			if (item.kind == OutlineKind::Function)
				add(CompletionKind::Function, qstr(item.name), qstr(item.detail), commentOf(item).description, 1);
			else if (item.kind == OutlineKind::Class)
				add(CompletionKind::Class, qstr(item.name), {}, commentOf(item).description, 1);
		}
		for (const auto &i : m_imports)
		{
			if (i.all)
				add_module_names(module(i.module), 2);
			else if (i.names.empty())
				add(CompletionKind::Module, qstr(i.alias), {}, {}, 2);
			for (const auto &name : i.names)
			{
				const int first = (int) items.size();
				add_module_names(module(i.module), 2);
				CompletionItem found;
				for (int k = first; k < items.size(); k++)
					if (items[k].name == qstr(name.first))
						found = items[k];
				items.resize(first);
				found.name = qstr(name.second);
				found.rank = 2;
				items.append(found);
			}
			// The functions of a module do not need its name.
			if (!i.all)
				add_module_names(module(i.module), 2, true);
		}
		for (const auto &path : m_sources.modules)
			add_module_names(moduleAt(path), 2);
		for (const auto &v : m_sources.variables)
			add(CompletionKind::Variable, qstr(v.first), qstr(v.second), {}, 3);
		if (m_sources.runtime && m_sources.console)
		{
			for (const auto &v : m_sources.runtime->session_names())
			{
				std::string name(v.first.data(), size_t(v.first.size()));
				const std::string_view type(v.second.data(), size_t(v.second.size()));
				if (ApiIndex::instance().find(name) || name.compare(0, 2, "__") == 0 || !seen.insert(name).second)
					continue; // the scripts of the application are run in the console when it starts
				const bool is_function = type == "Function", is_class = type == name;
				add(is_function ? CompletionKind::Function : is_class ? CompletionKind::Class : CompletionKind::Variable, qstr(name),
				    is_function || is_class ? QString() : qstr(type), {}, 1);
			}
		}
		if (m_sources.runtime)
		{
			for (const auto &name : m_sources.runtime->global_names())
			{
				std::string s(name.data(), size_t(name.size()));
				if (s.compare(0, 2, "__") != 0 && !ApiIndex::instance().find(s))
					add(CompletionKind::Variable, qstr(s), {}, {}, 3);
			}
		}

		for (const auto &e : ApiIndex::instance().entries())
		{
			switch (e.kind)
			{
				case ApiKind::Keyword:  add(CompletionKind::Keyword, qstr(e.name), {}, qstr(e.description), 3); break;
				case ApiKind::Constant: add(CompletionKind::Constant, qstr(e.name), {}, qstr(e.description), 4); break;
				case ApiKind::Type:     add(CompletionKind::Type, qstr(e.name), e.versions.empty() ? QString() : parametersOf(e.versions[0].signature), qstr(e.description), 4); break;
				case ApiKind::Function: add(CompletionKind::Function, qstr(e.name), parametersOf(e.versions[0].signature), qstr(e.description), 4); break;
			}
		}
		// After the functions of Phonometrica, to which a plugin can add versions.
		for (const auto &d : pluginFunctions({}))
		{
			const QString description = commentOf(d).description, plugin = tr("plugin %1").arg(d.plugin);
			add(CompletionKind::Function, qstr(d.item->name), qstr(d.item->detail),
			    description.isEmpty() ? plugin : QStringLiteral("%1 (%2)").arg(description, plugin), 3);
		}
		// The templates replace whole statements.
		if (!same_line && !m_sources.console)
		{
			for (auto &item : templates())
			{
				item.rank = 3;
				items.append(item);
			}
			add_init(QStringLiteral("method "));
		}
	}

	if (!on_demand && (int) result.prefix.size() < minimum)
		return result;

	// The names that begin with the prefix, then those that have a word that does (`text` in `get_event_text`), then those
	// that contain it.
	const std::string wanted = lower(prefix);
	struct Ranked { int match; int rank; std::string key; int index; };
	std::vector<Ranked> ranked;
	std::set<std::pair<QString, int>> known;
	for (int i = 0; i < items.size(); i++)
	{
		const auto &item = items[i];
		const std::string name = item.name.toStdString();
		const std::string key = lower(name);
		int match = 3;
		if (name == prefix && !prefix.empty())
			match = -1; // Enter must not replace a word that is complete, such as `end`
		else if (name.compare(0, prefix.size(), prefix) == 0 || key.compare(0, wanted.size(), wanted) == 0)
			match = 0;
		else if (wanted.size() >= 2 && key.find("_" + wanted) != std::string::npos)
			match = 1;
		else if (wanted.size() >= 3 && key.find(wanted) != std::string::npos)
			match = 2;
		if (match == 3)
			continue;
		// A name of the script hides the function of the same name.
		const int variant = item.kind == CompletionKind::Template ? i + 1 : 0;
		if (!known.insert({ item.name, variant }).second)
			continue;
		ranked.push_back({ match, item.rank, key, i });
	}
	std::stable_sort(ranked.begin(), ranked.end(), [](const Ranked &a, const Ranked &b) {
		if (a.match != b.match) return a.match < b.match;
		if (a.rank != b.rank) return a.rank < b.rank;
		return a.key < b.key;
	});
	for (const auto &r : ranked)
		result.items.append(items[r.index]);
	return result;
}

// ─────────────────────────────────────────────────
//  Help
// ─────────────────────────────────────────────────

std::vector<size_t> ScriptCompleter::lineStarts(std::string_view text)
{
	std::vector<size_t> starts = { 0 };
	for (size_t i = text.find('\n'); i != std::string_view::npos; i = text.find('\n', i + 1))
		starts.push_back(i + 1);
	return starts;
}

ScriptComment ScriptCompleter::commentOf(const Declaration &d)
{
	const bool has_parameters = d.item->kind == OutlineKind::Function || d.item->kind == OutlineKind::Method;
	return readComment(linesOfCommentAbove(*d.scan, d.text, *d.lines, d.item->line),
	                   has_parameters ? script_parameters(qstr(d.item->detail)) : QVector<ScriptParameter>());
}

QString ScriptCompleter::commentAbove(int line) const
{
	return readComment(linesOfCommentAbove(m_scan, m_text, m_lines, line), {}).description;
}

QString ScriptCompleter::parameterHelp(int token) const
{
	const int line = m_scan.tokens[size_t(token)].line;
	const OutlineItem *function = nullptr;
	for (const auto &item : m_scan.outline)
		if ((item.kind == OutlineKind::Function || item.kind == OutlineKind::Method) && item.line <= line && line <= item.end_line)
			function = &item; // the innermost one is the last
	return function ? commentOf(*function).parameter(qstr(word(token))) : QString();
}

std::vector<ScriptCompleter::Declaration> ScriptCompleter::pluginFunctions(const std::string &name) const
{
	std::vector<Declaration> result;
	if (!m_sources.runtime || m_sources.plugins.empty())
		return result;
	const QString own = QFileInfo(qstr(m_sources.file)).canonicalFilePath();
	std::set<std::pair<std::string, QString>> seen;
	for (const auto &f : m_sources.runtime->file_functions())
	{
		const std::string function(f.first.data(), size_t(f.first.size()));
		if (name.empty() ? function.compare(0, 2, "__") == 0 : function != name)
			continue;
		const QString path = QDir::fromNativeSeparators(QString::fromUtf8(f.second.data(), (qsizetype) f.second.size()));
		if (path == own || !seen.insert({ function, path }).second)
			continue;
		for (const auto &plugin : m_sources.plugins)
		{
			if (!path.startsWith(qstr(plugin.second) + QLatin1Char('/')))
				continue;
			// The versions of a file are found together.
			const Module *m = moduleAt(path.toStdString());
			for (const auto &item : m->scan.outline)
				if (item.kind == OutlineKind::Function && item.name == function && isPublic(m->scan, item))
					result.push_back({ &m->scan, m->text, &m->lines, &item, qstr(plugin.first) });
			break;
		}
	}
	return result;
}

std::vector<ScriptCompleter::Declaration> ScriptCompleter::functionsAt(int token) const
{
	std::vector<Declaration> result;
	if (!isName(token))
		return result;
	const std::string name(word(token));
	auto add = [&result](const Module *m, const std::string &wanted) {
		if (!m)
			return;
		for (const auto &item : m->scan.outline)
			if (item.kind == OutlineKind::Function && item.name == wanted && isPublic(m->scan, item))
				result.push_back({ &m->scan, m->text, &m->lines, &item, {} });
	};
	if (const int dot = previous(token); isWord(dot, "."))
	{
		const int owner = previous(dot);
		if (isName(owner) && !isWord(previous(owner), ".") && !find(word(owner), m_scan.tokens[size_t(token)].line))
			for (const auto &i : m_imports)
				if (i.alias == word(owner))
					add(module(i.module), name);
		return result;
	}
	for (const auto &item : m_scan.outline)
		if (item.kind == OutlineKind::Function && item.name == name)
			result.push_back({ &m_scan, m_text, &m_lines, &item, {} });
	if (!result.empty())
		return result;
	for (const auto &i : m_imports)
	{
		// The functions of a module do not need its name, but they can be given another one.
		std::string imported = name;
		for (const auto &x : i.names)
			if (x.second == name)
				imported = x.first;
		add(module(i.module), imported);
	}
	for (const auto &path : m_sources.modules)
		add(moduleAt(path), name);
	return result.empty() ? pluginFunctions(name) : result;
}

NameHelp ScriptCompleter::help(long pos) const
{
	int token = tokenBefore(pos);
	// At the start of a name, the token starts at `pos`.
	const int at = token + 1;
	if (at < (int) m_scan.tokens.size() && m_scan.tokens[size_t(at)].pos == pos
	    && (isName(at) || m_scan.tokens[size_t(at)].style == ScanStyle::Keyword))
		token = at;
	if (token < 0)
		return {};
	const auto &t = m_scan.tokens[size_t(token)];
	if (pos > t.pos + t.length)
		return {};
	return helpOnToken(token);
}

NameHelp ScriptCompleter::helpOnToken(int token) const
{
	NameHelp help;
	const auto &t = m_scan.tokens[size_t(token)];
	const std::string name(word(token));
	const ApiIndex &index = ApiIndex::instance();
	if (t.style == ScanStyle::Keyword)
	{
		if (const ApiEntry *e = index.find(name))
			help = describe(*e);
		return help;
	}
	if (t.style != ScanStyle::Identifier)
		return help;
	help.name = qstr(name);

	auto from_items = [&help](const TokenScan &scan, std::string_view text, const std::vector<size_t> &lines, const std::string &wanted) {
		for (const auto &item : scan.outline)
		{
			if (item.name != wanted || item.kind == OutlineKind::Section || item.kind == OutlineKind::Import
			    || (item.parent >= 0 && scan.outline[size_t(item.parent)].kind == OutlineKind::Class))
				continue;
			const bool is_function = item.kind == OutlineKind::Function;
			const QString type = is_function || item.detail.empty() ? qstr(item.detail) : QStringLiteral(" ") + qstr(item.detail);
			help.kind = kindText(kindOf(item.kind));
			const ScriptComment comment = commentOf({ &scan, text, &lines, &item, {} });
			help.versions.append({ qstr(item.name) + type, {}, comment.description, {}, comment.parameters });
		}
	};

	// After a period.
	if (const int dot = previous(token); isWord(dot, "."))
	{
		const int owner = previous(dot);
		if (isName(owner) && !isWord(previous(owner), ".") && !find(word(owner), t.line))
		{
			for (const auto &i : m_imports)
			{
				if (i.alias != word(owner))
					continue;
				if (const Module *m = module(i.module))
					from_items(m->scan, m->text, m->lines, name);
				return help;
			}
		}
		const std::string type = typeBefore(dot);
		for (const auto &item : fieldsOf(type))
		{
			if (item.name != help.name)
				continue;
			help.kind = tr("Field of %1").arg(qstr(shown(type)));
			const QString field_type = item.detail.startsWith(QLatin1String("as ")) ? item.detail.mid(3) : item.detail;
			QString page;
			if (const ApiEntry *e = index.find(type))
				page = qstr(e->page);
			help.versions.append({ item.name, field_type, item.description, page });
		}
		return help;
	}

	// The name of an option.
	const long start = long(t.pos);
	if (isWord(next(token), "="))
	{
		long open = -1;
		const std::string function = enclosingCall(start, &open);
		if (!function.empty())
		{
			std::string rest;
			const auto chain = classAt(previous(tokenBefore(open + 1)), &rest);
			for (const auto &m : initsOf(chain))
			{
				const ScriptComment comment = commentOf(m);
				for (const auto &p : script_parameters(qstr(m.item->detail)))
					if (p.name == help.name)
					{
						help.kind = tr("Parameter of %1").arg(qstr(function));
						help.versions.append({ help.name, p.type, p.default_value.isEmpty() ? comment.parameter(p.name) : optionText(comment, p), {} });
						return help;
					}
			}
			for (const auto &f : namedFields(chain, rest))
				if (f.field.name == help.name)
				{
					help.kind = tr("Field of %1").arg(qstr(function));
					help.versions.append({ help.name, f.field.type, f.description, {} });
					return help;
				}
		}
		const auto functions = function.empty() ? std::vector<Declaration>() : functionsAt(previous(tokenBefore(open + 1)));
		for (const auto &d : functions)
		{
			for (const auto &p : script_parameters(qstr(d.item->detail)))
			{
				if (p.name != help.name || p.default_value.isEmpty())
					continue;
				help.kind = tr("Option of %1()").arg(qstr(function));
				help.versions.append({ help.name, {}, optionText(commentOf(d), p), {}, {}, d.plugin });
				return help;
			}
		}
		if (const ApiEntry *e = function.empty() ? nullptr : index.find(function))
		{
			for (const auto &o : e->options)
			{
				if (o.name != name)
					continue;
				help.kind = tr("Option of %1()").arg(qstr(function));
				help.versions.append({ help.name, {}, qstr(o.description), qstr(e->page) });
				return help;
			}
		}
	}

	const bool is_call = isWord(next(token), "(");
	const Name *n = find(name, t.line);
	if (n && !(is_call && !n->local && outlineItem(name, OutlineKind::Function)))
	{
		const std::string type = typeOfName(token > n->token ? token : n->token, false, 0);
		std::string own = n->type;
		if (own.empty() && n->value >= 0)
		{
			int end = -1;
			own = typeOf(n->value, &end, n->element, 0);
			if (end >= 0 && m_scan.tokens[size_t(end)].line == m_scan.tokens[size_t(n->value)].line && !isWord(end, "do")
			    && !isWord(end, ",") && !isWord(end, ")"))
				own.clear();
		}
		help.kind = kindText(n->kind);
		const QString comment = n->kind == CompletionKind::Parameter ? parameterHelp(n->token)
		                                                             : commentAbove(m_scan.tokens[size_t(n->token)].line);
		help.versions.append({ help.name, qstr(shown(type.empty() ? own : type)), comment, {} });
		return help;
	}
	from_items(m_scan, m_text, m_lines, name);
	if (!help.isEmpty())
		return help;
	const auto functions = functionsAt(token);
	const bool imported_function = !functions.empty() && functions[0].plugin.isEmpty() && !isWord(next(token), ".");
	for (const auto &i : imported_function ? std::vector<Import>() : m_imports)
	{
		std::string imported = i.all ? name : std::string();
		for (const auto &x : i.names)
			if (x.second == name)
				imported = x.first;
		const Module *m = imported.empty() ? nullptr : module(i.module);
		if (m)
			from_items(m->scan, m->text, m->lines, imported);
		if (!help.isEmpty())
			return help;
		if (i.alias == name && !i.all && i.names.empty())
		{
			help.kind = kindText(CompletionKind::Module);
			help.versions.append({ help.name, {}, m ? qstr(m->path) : QString(), {} });
			return help;
		}
	}
	for (const auto &path : imported_function ? std::vector<std::string>() : m_sources.modules)
	{
		if (const Module *m = moduleAt(path))
			from_items(m->scan, m->text, m->lines, name);
		if (!help.isEmpty())
			return help;
	}
	// Those of the modules and of the plugins add versions to the functions of Phonometrica.
	for (const auto &d : functions)
	{
		const ScriptComment comment = commentOf(d);
		help.kind = kindText(CompletionKind::Function);
		help.versions.append({ qstr(name + d.item->detail), {}, comment.description, {}, comment.parameters, d.plugin });
	}
	if (const ApiEntry *e = index.find(name))
	{
		const auto added = std::move(help.versions);
		help = describe(*e);
		help.versions += added;
		// The versions that accept the first argument come first.
		const int open = next(token);
		if (is_call && help.versions.size() > 1)
		{
			const QStringList order = signatures(long(m_scan.tokens[size_t(open)].pos));
			std::stable_sort(help.versions.begin(), help.versions.end(), [&order](const auto &a, const auto &b) {
				auto rank = [&order](const QString &signature) {
					for (int i = 0; i < order.size(); i++)
						if (order[i].startsWith(signature))
							return i;
					return (int) order.size();
				};
				return rank(a.signature) < rank(b.signature);
			});
		}
		return help;
	}
	if (!help.isEmpty())
		return help;
	for (const auto &v : m_sources.variables)
	{
		if (v.first == name)
		{
			help.kind = kindText(CompletionKind::Variable);
			help.versions.append({ help.name, qstr(v.second), {}, {} });
			return help;
		}
	}
	return help;
}

NameHelp ScriptCompleter::helpOnCall(long pos) const
{
	long open = -1;
	if (enclosingCall(pos, &open).empty())
		return {};
	return helpOnToken(previous(tokenBefore(open + 1)));
}

QStringList ScriptCompleter::signatures(long open) const
{
	const int bracket = tokenBefore(open + 1);
	const int token = previous(bracket);
	const std::string name(word(token));
	QStringList result;
	std::string rest;
	const auto chain = classAt(token, &rest);
	const bool of_module = isWord(previous(token), ".");
	if (of_module && chain.empty())
	{
		for (const auto &v : helpOnToken(token).versions)
			result << v.signature;
		return result;
	}
	const auto functions = of_module ? std::vector<Declaration>() : functionsAt(token);
	if (!functions.empty() && functions[0].scan == &m_scan)
		for (const auto &d : functions)
			result << qstr(name + d.item->detail);
	// A new instance takes the parameters of the methods `init`, or those of the class that it is based on.
	for (const auto &m : initsOf(chain))
		result << qstr(name + m.item->detail);
	// Without `init`, it takes the fields as options.
	if (const auto fields = result.isEmpty() ? namedFields(chain, rest) : std::vector<ClassField>(); !fields.empty())
	{
		QStringList list;
		for (const auto &[f, description] : fields)
			list << f.name + (f.type.isEmpty() ? QString() : QStringLiteral(" as ") + f.type) + QStringLiteral(" = ") + f.default_value;
		result << qstr(name) + QLatin1Char('(') + list.join(QStringLiteral(", ")) + QLatin1Char(')');
	}
	if (!result.isEmpty())
		return result;
	const ApiEntry *e = ApiIndex::instance().find(name);

	std::string first;
	if (int k = next(bracket); k >= 0 && !isWord(k, ")"))
		first = typeOf(k, nullptr, false, 0);
	auto accepts = [&first](const ApiVersion &v) {
		return !first.empty() && !v.parameters.empty() && (v.parameters[0].type == first || ApiIndex::isA(first, v.parameters[0].type));
	};
	for (int pass = 0; e && pass < 2; pass++)
	{
		for (const auto &v : e->versions)
		{
			if (accepts(v) != (pass == 0))
				continue;
			const QString type = resultText(v.result, v.nullable);
			result << qstr(v.signature) + (type.isEmpty() ? QString() : QStringLiteral(" \u2192 ") + type);
		}
	}
	for (const auto &d : functions)
		result << qstr(name + d.item->detail);
	return result;
}

} // namespace phonometrica
