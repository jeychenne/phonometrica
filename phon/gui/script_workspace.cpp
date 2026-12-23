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
 * Purpose: see script_workspace.hpp.                                                                                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <functional>
#include <set>
#include <unordered_map>
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <phon/runtime.hpp>
#include <phon/application/api_index.hpp>
#include <phon/application/project.hpp>
#include <phon/application/script.hpp>
#include <phon/application/settings.hpp>
#include <phon/engine/object/generic.hpp>
#include <phon/engine/types/atom.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/script_workspace.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

namespace {

constexpr int MAX_FILES = 2000;
constexpr qint64 MAX_SIZE = 4 << 20;

QString tr(const char *text) { return QCoreApplication::translate("ScriptWorkspace", text); }

QString qstr(std::string_view s) { return QString::fromUtf8(s.data(), (qsizetype) s.size()); }

String to_string(const QString &s)
{
	const QByteArray utf8 = s.toUtf8();
	return String(utf8.constData(), intptr_t(utf8.size()));
}

bool isSaved(const QString &file) { return !file.isEmpty() && !file.startsWith(QLatin1String("untitled:")); }

// Methods that the language calls itself.
bool isProtocol(std::string_view name)
{
	static constexpr std::string_view NAMES[] = { "init", "get_item", "set_item", "iterate", "next" };
	return std::find(std::begin(NAMES), std::end(NAMES), name) != std::end(NAMES);
}

bool isBuiltin(std::string_view name) { return ApiIndex::instance().find(name) != nullptr; }

// Whether the uses of a text are linked in the same way after some of them were given another name. `kept` are uses of
// `renamed` that were not.
bool sameLinks(const ScriptNames &before, const ScriptNames &after, int renamed, const std::set<intptr_t> &edited)
{
	if (!after.complete || before.uses.size() != after.uses.size())
		return false;
	std::unordered_map<int, int> forward, backward;
	for (size_t i = 0; i < before.uses.size(); i++)
	{
		auto &a = before.uses[i], &b = after.uses[i];
		if (a.name == renamed && !edited.count(a.pos))
			continue;
		if (forward.try_emplace(a.name, b.name).first->second != b.name || backward.try_emplace(b.name, a.name).first->second != a.name)
			return false;
	}
	return true;
}

} // namespace

bool RenamePlan::severalFiles() const
{
	return std::any_of(locations.begin(), locations.end(), [this](const ScriptLocation &l) { return l.file != locations.first().file; });
}

bool RenamePlan::hasUncertain() const
{
	return std::any_of(locations.begin(), locations.end(), [](const ScriptLocation &l) { return l.uncertain; });
}

ScriptWorkspace &ScriptWorkspace::instance()
{
	static ScriptWorkspace workspace;
	return workspace;
}

void ScriptWorkspace::add(ScriptEditor *editor)
{
	m_editors.emplace_back(editor);
}

void ScriptWorkspace::remove(ScriptEditor *editor)
{
	m_editors.erase(std::remove_if(m_editors.begin(), m_editors.end(), [editor](auto &e) { return !e || e == editor; }), m_editors.end());
}

QString ScriptWorkspace::canonical(const QString &path)
{
	if (!isSaved(path))
		return path;
	const QString result = QFileInfo(path).canonicalFilePath();
	return result.isEmpty() ? path : result;
}

ScriptEditor *ScriptWorkspace::editor(const QString &file) const
{
	const QString path = canonical(file);
	for (auto &e : m_editors)
		if (e && !path.isEmpty() && canonical(e->file()) == path)
			return e;
	return nullptr;
}

QString ScriptWorkspace::label(const QString &file)
{
	return isSaved(file) ? QFileInfo(file).fileName() : tr("Untitled script");
}

bool ScriptWorkspace::isStandard(const QString &file)
{
	const QString standard = QFileInfo(QString(Settings::get_std_script("initialize"))).absolutePath();
	return isSaved(file) && canonical(QFileInfo(file).absolutePath()) == canonical(standard);
}

QString ScriptWorkspace::pluginFolder(const QString &file)
{
	if (!isSaved(file))
		return {};
	QDir dir = QFileInfo(file).absoluteDir();
	for (int i = 0; i < 4; i++)
	{
		if (dir.exists(QStringLiteral("description.phon")))
			return dir.absolutePath();
		if (!dir.cdUp())
			break;
	}
	return {};
}

QStringList ScriptWorkspace::context(const QString &file) const
{
	const QString folder = pluginFolder(file);
	if (folder.isEmpty())
		return {};
	const QString path = QDir(folder).filePath(QStringLiteral("initialize.phon"));
	return QFile::exists(path) && canonical(path) != canonical(file) ? QStringList{ canonical(path) } : QStringList();
}

QStringList ScriptWorkspace::scripts(const QString &file) const
{
	QStringList result;
	std::set<QString> seen;
	auto add = [&](const QString &path) {
		const QString key = canonical(path);
		if (!key.isEmpty() && result.size() < MAX_FILES && seen.insert(key).second)
			result << key;
	};
	add(file);
	const qsizetype first = result.size();
	for (auto &e : m_editors)
		if (e)
			add(e->file());
	if (auto *project = Project::get(); project && project->scripts())
	{
		std::function<void(const Directory *)> walk = [&](const Directory *dir) {
			for (auto &child : *dir)
			{
				if (auto *sub = dynamic_cast<const Directory *>(child.get()))
					walk(sub);
				else if (auto *script = dynamic_cast<const Script *>(child.get()); script && script->has_path())
					add(QString(script->path()));
			}
		};
		walk(project->scripts().get());
	}
	if (isSaved(file))
	{
		// The modules that a script imports are next to it.
		const QFileInfo info(file);
		for (auto &e : info.absoluteDir().entryInfoList({ QStringLiteral("*.phon") }, QDir::Files))
			add(e.filePath());
		if (const QString plugin = pluginFolder(file); !plugin.isEmpty())
		{
			QDirIterator it(plugin, { QStringLiteral("*.phon") }, QDir::Files, QDirIterator::Subdirectories);
			while (it.hasNext())
				add(it.next());
		}
	}
	std::sort(result.begin() + first, result.end(), [](const QString &a, const QString &b) {
		const int order = label(a).compare(label(b), Qt::CaseInsensitive);
		return order != 0 ? order < 0 : a < b;
	});
	return result;
}

ScriptWorkspace::File &ScriptWorkspace::file(const QString &path)
{
	const QString key = canonical(path);
	auto &entry = m_files[key];
	if (!entry)
	{
		entry = std::make_unique<File>();
		entry->path = key;
	}
	File &f = *entry;
	if (auto *e = editor(key))
	{
		if (f.revision != e->revision() || !f.found)
		{
			f.text = e->text().toStdString();
			f.scan = scan_script(f.text);
			f.names = e->names();
			f.revision = e->revision();
			f.found = true;
		}
		f.size = -1;
		return f;
	}
	const QFileInfo info(key);
	if (f.revision >= 0 || f.size != info.size() || f.modified != info.lastModified())
	{
		f.revision = -1;
		f.size = info.size();
		f.modified = info.lastModified();
		f.text.clear();
		QFile in(key);
		f.found = isSaved(key) && info.size() <= MAX_SIZE && in.open(QIODevice::ReadOnly);
		if (f.found)
			f.text = in.readAll().toStdString();
		f.scan = scan_script(f.text);
		f.names = resolve_names(f.text, f.scan);
	}
	return f;
}

ScriptWorkspace::File *ScriptWorkspace::module(const QString &importer, const std::string &name)
{
	if (!m_runtime)
		return nullptr;
	const QString dir = isSaved(importer) ? QFileInfo(importer).absolutePath() : QString();
	const String path = m_runtime->find_module(String(name.data(), intptr_t(name.size())), to_string(dir));
	if (path.empty())
		return nullptr;
	File &f = file(QString(path));
	return f.found ? &f : nullptr;
}

std::vector<ScriptWorkspace::Meaning> ScriptWorkspace::meaning(const QString &path, const ScriptNames &names, int name)
{
	std::vector<Meaning> result;
	const ScriptName n = names.names[size_t(name)];

	auto add = [&](File *f, const std::string &text, bool functions_only) {
		if (!f || f->path == path)
			return;
		const int i = f->names.public_name(text);
		if (i < 0 || (functions_only && f->names.names[size_t(i)].sort != NameSort::Function && !f->names.names[size_t(i)].is_global))
			return;
		// A module may be imported twice, under two names.
		for (auto &m : result)
			if (m.file == f->path && m.name == i)
				return;
		result.push_back({ f->path, i, false });
	};
	auto from_modules = [&](bool functions_only) {
		for (auto &m : names.modules)
		{
			const bool opened = std::find(names.opened.begin(), names.opened.end(), m) != names.opened.end();
			add(module(path, m), n.name, functions_only || !opened);
		}
		for (auto &m : context(path))
			add(&file(m), n.name, functions_only);
	};

	switch (n.sort)
	{
	case NameSort::Module:
		break;
	case NameSort::Imported:
		add(module(path, n.module), n.member, false);
		break;
	case NameSort::External:
		from_modules(false);
		break;
	case NameSort::Function:
		result.push_back({ path, name, false });
		if (!n.local && !n.is_private)
			from_modules(true);
		break;
	case NameSort::Option:
		// An option of a function of another script.
		if (n.parent >= 0)
			for (auto &m : meaning(path, names, n.parent))
			{
				const ScriptNames &from = file(m.file).names;
				if (from.class_of(m.name)) // `Vowel(label = "i")`
				{
					std::string end;
					const auto chain = classChain(m.file, from, m.name, &end);
					const bool has_init = std::any_of(chain.begin(), chain.end(), [](const ClassPlace &c) { return c.klass->has_init; });
					for (auto &c : chain)
						if (const int i = has_init ? c.names->init_argument(c.klass->name, n.name) : c.names->own_field(c.klass->name, n.name); i >= 0)
						{
							result.push_back({ c.file, i, false });
							break;
						}
					continue;
				}
				for (auto &v : from.functions)
					for (auto &o : v.options)
						if (v.name == m.name && o.name == n.name)
							result.push_back({ m.file, o.id, false });
			}
		break;
	case NameSort::Field:
		if (n.parent >= 0)
			result.push_back({ path, name, false });
		else
		{
			// The type of the object is not known.
			auto fields = [&](const QString &p, const ScriptNames &from) {
				for (size_t i = 0; i < from.names.size(); i++)
					if (from.names[i].sort == NameSort::Field && from.names[i].parent >= 0 && !from.names[i].is_private && from.names[i].name == n.name)
						result.push_back({ p, int(i), true });
			};
			fields(path, names);
			QStringList done;
			for (auto &m : names.modules)
				if (auto *f = module(path, m); f && f->path != path && !done.contains(f->path))
				{
					done << f->path;
					fields(f->path, f->names);
				}
			for (auto &m : context(path))
				if (!done.contains(m))
					fields(m, file(m).names);
		}
		break;
	default:
		result.push_back({ path, name, false });
	}
	return result;
}

ScriptLocation ScriptWorkspace::location(const File &f, const NameUse &use) const
{
	ScriptLocation l;
	l.file = f.path;
	l.pos = long(use.pos);
	l.length = int(use.length);
	l.line = use.line;
	l.column = use.column;
	l.declaration = use.declaration;
	l.uncertain = use.uncertain;
	if (size_t(use.pos) <= f.text.size())
	{
		const size_t start = size_t(use.pos - use.column), end = f.text.find('\n', size_t(use.pos));
		l.text = qstr(std::string_view(f.text).substr(start, end == std::string::npos ? end : end - start));
		if (l.text.endsWith(QLatin1Char('\r')))
			l.text.chop(1);
	}
	return l;
}

QVector<ScriptLocation> ScriptWorkspace::definitions(const QString &path, long pos)
{
	QVector<ScriptLocation> result;
	const File &f = file(path);
	const NameUse *use = f.names.at(pos);
	if (!use)
		return result;
	const ScriptName name = f.names.names[size_t(use->name)];

	auto declarations = [&](const File &g, int id) {
		const bool versions = g.names.names[size_t(id)].sort == NameSort::Function;
		for (auto &u : g.names.uses)
			if (u.name == id && u.declaration)
			{
				result << location(g, u);
				if (!versions)
					break;
			}
	};

	if (name.sort == NameSort::Module)
	{
		if (auto *m = module(f.path, name.module))
		{
			ScriptLocation l;
			l.file = m->path;
			l.text = qstr(std::string_view(m->text).substr(0, m->text.find('\n')));
			result << l;
		}
		return result;
	}
	for (auto &m : meaning(f.path, f.names, use->name))
		declarations(file(m.file), m.name);
	if (!result.isEmpty() || (name.sort != NameSort::External && name.sort != NameSort::Option))
		return result;
	const std::string text = name.sort == NameSort::Option ? f.names.names[size_t(name.parent)].name : name.name;

	// Some functions of Phonometrica are written in the language.
	const QString standard = QFileInfo(QString(Settings::get_std_script("initialize"))).absolutePath();
	for (auto &e : QDir(standard).entryInfoList({ QStringLiteral("*.phon") }, QDir::Files))
	{
		const File &g = file(e.filePath());
		if (int id = g.names.public_name(text); id >= 0 && g.names.names[size_t(id)].sort == NameSort::Function)
			declarations(g, id);
	}
	// A script that is run before this one.
	if (result.isEmpty() && !isBuiltin(text))
		for (auto &s : scripts(f.path))
		{
			const File &g = file(s);
			if (int id = g.names.public_name(text); g.path != f.path && id >= 0)
				if (auto &n = g.names.names[size_t(id)]; n.sort == NameSort::Function || n.is_global)
					declarations(g, id);
		}
	return result;
}

QVector<ScriptLocation> ScriptWorkspace::uses(const QString &path, long pos, QString *text)
{
	QVector<ScriptLocation> result;
	const QString start = canonical(path);
	const File &f = file(start);
	const NameUse *use = f.names.at(pos);
	if (!use)
		return result;
	const int id = use->name;
	const ScriptName name = f.names.names[size_t(id)];
	if (text)
		*text = qstr(name.name);

	auto collect = [&](const File &g, int n, bool uncertain, bool only_uncertain, bool alias) {
		for (auto &u : g.names.uses)
			if (u.name == n && (!only_uncertain || u.uncertain))
			{
				ScriptLocation l = location(g, u);
				l.uncertain = l.uncertain || uncertain;
				l.alias = alias;
				result << l;
			}
	};

	const auto targets = meaning(start, f.names, id);
	// A name that no other script can use.
	if (name.sort == NameSort::Module || name.local || name.is_private ||
	    (name.sort == NameSort::Parameter && targets.size() == 1))
	{
		bool option = f.names.is_init_parameter(id); // `Vowel(label = "i")`
		for (auto &v : f.names.functions)
			for (auto &o : v.options)
				option = option || (o.id == id && !f.names.names[size_t(v.name)].local && !f.names.names[size_t(v.name)].is_private);
		if (!option)
		{
			collect(f, id, false, false, false);
			return result;
		}
	}

	auto is_target = [&](const std::vector<Meaning> &meanings, bool *uncertain) {
		for (auto &m : meanings)
			for (auto &t : targets)
				if (m.file == t.file && m.name == t.name)
				{
					*uncertain = m.uncertain;
					return true;
				}
		return false;
	};
	QStringList files = scripts(start);
	std::string known = name.name; // the name in the script that declares it
	bool shared = false;           // it is known in the scripts that do not import the one that declares it
	for (auto &t : targets)
	{
		if (!files.contains(t.file))
			files << t.file;
		auto &n = file(t.file).names.names[size_t(t.name)];
		known = n.name;
		shared = shared || (n.sort == NameSort::Function && !n.local && !n.is_private) || n.is_global;
	}
	shared = shared && !isBuiltin(known);

	for (auto &path : files)
	{
		const File &g = file(path);
		if (!g.found)
			continue;
		const qsizetype first = result.size();
		for (int i = 0; i < int(g.names.names.size()); i++)
		{
			const ScriptName n = g.names.names[size_t(i)];
			if (n.name != known && n.member != known)
				continue;
			const bool same = g.path == start && i == id;
			const auto meanings = same ? targets : meaning(g.path, g.names, i);
			bool uncertain = false;
			if (is_target(meanings, &uncertain) || (same && targets.empty()))
				collect(g, i, false, uncertain && n.parent < 0 && n.sort == NameSort::Field && !same, n.alias);
			else if (targets.empty() && meanings.empty() && n.sort == name.sort && n.name == name.name)
			{
				if (n.sort != NameSort::Option || g.names.names[size_t(n.parent)].name == f.names.names[size_t(name.parent)].name)
					collect(g, i, false, false, false);
			}
			else if (shared && meanings.empty() && n.sort == NameSort::External)
				collect(g, i, true, false, false);
		}
		// By place, not by name.
		std::stable_sort(result.begin() + first, result.end(), [](const ScriptLocation &a, const ScriptLocation &b) { return a.pos < b.pos; });
	}
	return result;
}

RenamePlan ScriptWorkspace::planRename(const QString &path, long pos)
{
	RenamePlan plan;
	const File &f = file(path);
	const NameUse *use = f.names.at(pos);
	if (!f.names.complete || !f.names.valid)
	{
		plan.problem = tr("The script has syntax errors, which must be corrected before a name is changed.");
		return plan;
	}
	if (!use)
	{
		plan.problem = tr("There is no name at the caret");
		return plan;
	}
	const ScriptName name = f.names.names[size_t(use->name)];
	plan.name = qstr(name.name);
	if (name.sort == NameSort::Module && !name.alias)
	{
		plan.problem = tr("\u201C%1\u201D is the name of a file.").arg(plan.name);
		return plan;
	}
	auto targets = meaning(f.path, f.names, use->name);
	const bool own = name.alias || name.sort == NameSort::Module;
	if (!own && targets.empty())
	{
		plan.problem = isBuiltin(name.name) || name.sort == NameSort::Option
		                   ? tr("\u201C%1\u201D belongs to Phonometrica.").arg(plan.name)
		                   : tr("The declaration of \u201C%1\u201D was not found.").arg(plan.name);
		return plan;
	}
	if (name.sort == NameSort::Field && name.parent < 0 && targets.size() > 1)
	{
		plan.problem = tr("Several classes have a field called \u201C%1\u201D, and the type of this object is not known.").arg(plan.name);
		return plan;
	}
	plan.is_field = name.sort == NameSort::Field;
	const QString standard = canonical(QFileInfo(QString(Settings::get_std_script("initialize"))).absolutePath());
	if (!own)
		for (auto &t : targets)
		{
			const File &g = file(t.file);
			const ScriptName n = g.names.names[size_t(t.name)];
			plan.is_public = plan.is_public || (!n.local && !n.is_private && n.sort != NameSort::Field && n.sort != NameSort::Parameter);
			if (n.sort == NameSort::Function && !n.local && !n.is_private && (isBuiltin(n.name) || isProtocol(n.name)))
				plan.problem = tr("\u201C%1\u201D is also a function of Phonometrica: a call may use either of them.").arg(plan.name);
			else if (!g.names.valid)
				plan.problem = tr("%1 has syntax errors, which must be corrected before a name is changed.").arg(label(g.path));
			else if (g.path.startsWith(standard + QLatin1Char('/')) || (isSaved(g.path) && !QFileInfo(g.path).isWritable()))
				plan.problem = tr("%1 cannot be modified.").arg(label(g.path));
			if (!plan.problem.isEmpty())
				return plan;
		}
	if (own)
	{
		for (auto &u : f.names.uses)
			if (u.name == use->name)
				plan.locations << location(f, u);
		return plan;
	}
	for (auto &l : uses(path, pos))
		if (!l.alias && (!isSaved(l.file) || QFileInfo(l.file).isWritable()))
			plan.locations << l;
	return plan;
}

QString ScriptWorkspace::rename(const RenamePlan &plan, const QVector<ScriptLocation> &locations, const QString &name)
{
	const std::string to = name.toStdString();
	const TokenScan scan = scan_script(to);
	if (scan.tokens.size() != 1 || scan.tokens[0].style != ScanStyle::Identifier || size_t(scan.tokens[0].length) != to.size())
		return tr("A name is made of letters, digits and underscores, and is not a keyword.");
	if (name == plan.name)
		return {};
	if (Value constant; !plan.is_field && find_constant(intern(to), constant))
		return tr("\u201C%1\u201D is a predefined constant.").arg(name);
	if (plan.is_public && isBuiltin(to))
		return tr("\u201C%1\u201D is already the name of a function or a type of Phonometrica.").arg(name);

	// Check the result before anything is changed.
	std::map<QString, std::vector<ScriptLocation>> places;
	for (auto &l : locations)
		places[l.file].push_back(l);
	std::map<QString, std::string> texts;
	for (auto &[path, list] : places)
	{
		const File &f = file(path);
		std::sort(list.begin(), list.end(), [](auto &a, auto &b) { return a.pos < b.pos; });
		std::string text = f.text;
		std::set<intptr_t> edited;
		const std::string from = plan.name.toStdString();
		int id = -1;
		for (auto it = list.rbegin(); it != list.rend(); ++it)
		{
			const NameUse *u = f.names.at(it->pos);
			if (!u || u->pos != it->pos || f.text.compare(size_t(it->pos), size_t(it->length), from) != 0)
				return tr("%1 has changed in the meantime.").arg(label(path));
			id = u->name;
			text.replace(size_t(it->pos), size_t(it->length), to);
			edited.insert(it->pos);
		}
		if (!sameLinks(f.names, resolve_names(text, scan_script(text)), id, edited))
			return tr("\u201C%1\u201D already has another meaning in %2.").arg(name, label(path));
		texts[path] = std::move(text);
	}

	for (auto &[path, list] : places)
	{
		if (auto *e = editor(path))
		{
			std::vector<std::pair<long, long>> ranges;
			for (auto &l : list)
				ranges.emplace_back(l.pos, l.length);
			e->replaceRanges(ranges, name);
			continue;
		}
		try
		{
			write_file_atomically(to_string(path), texts[path]);
		}
		catch (std::exception &error)
		{
			return tr("%1 could not be saved: %2").arg(label(path), QString::fromUtf8(error.what()));
		}
	}
	return {};
}

QVector<ScriptLocation> ScriptWorkspace::search(const QString &path, const QString &text, bool case_sensitive, bool regex, QString *error)
{
	QVector<ScriptLocation> result;
	if (text.isEmpty())
		return result;
	const QRegularExpression pattern(regex ? text : QRegularExpression::escape(text),
	                                 (case_sensitive ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption)
	                                     | QRegularExpression::UseUnicodePropertiesOption);
	if (!pattern.isValid())
	{
		if (error)
			*error = pattern.errorString();
		return result;
	}
	for (auto &s : scripts(path))
	{
		const File &f = file(s);
		size_t start = 0;
		for (int line = 0; start <= f.text.size(); line++)
		{
			size_t end = f.text.find('\n', start);
			if (end == std::string::npos)
				end = f.text.size();
			QString content = qstr(std::string_view(f.text).substr(start, end - start));
			if (content.endsWith(QLatin1Char('\r')))
				content.chop(1);
			for (auto it = pattern.globalMatch(content); it.hasNext();)
			{
				const auto match = it.next();
				if (match.capturedLength() == 0)
					continue;
				ScriptLocation l;
				l.file = f.path;
				l.line = line;
				l.column = int(content.left(match.capturedStart()).toUtf8().size());
				l.length = int(match.captured().toUtf8().size());
				l.pos = long(start) + l.column;
				l.text = content;
				result << l;
			}
			start = end + 1;
		}
	}
	return result;
}

std::vector<ScriptWorkspace::Function> ScriptWorkspace::functions(const ScriptNames &names, const QString &path, int name, bool *known)
{
	std::vector<Function> result;
	*known = names.valid;
	const ScriptName &n = names.names[size_t(name)];
	auto add = [&](const ScriptNames &from, int id) {
		for (auto &v : from.functions)
			if (v.name == id)
				result.push_back({ &from, &v });
	};
	if (n.local || n.is_private)
	{
		add(names, name);
		return result;
	}
	if (n.sort == NameSort::Imported && (n.alias || n.module.empty()))
		*known = false; // the name of the function in the module is another one
	const QString file_path = canonical(path);
	for (auto &m : names.modules)
	{
		File *f = module(file_path, m);
		if (!f || !f->names.valid)
			*known = false;
	}
	for (auto &m : meaning(file_path, names, name))
	{
		if (m.file == file_path)
			add(names, m.name);
		else
			add(file(m.file).names, m.name);
	}
	return result;
}

std::vector<ScriptWorkspace::ClassPlace> ScriptWorkspace::classChain(const QString &path, const ScriptNames &names, int name, std::string *end)
{
	std::vector<ClassPlace> chain;
	QString where = path;
	const ScriptNames *from = &names;
	while (name >= 0 && chain.size() < 100)
	{
		if (!from->class_of(name))
		{
			// In a module.
			bool found = false;
			for (auto &m : meaning(where, *from, name))
			{
				const ScriptNames &other = m.file == where ? *from : file(m.file).names;
				if (!other.valid || !other.class_of(m.name))
					continue;
				where = m.file;
				from = &other;
				name = m.name;
				found = true;
				break;
			}
			if (!found)
			{
				*end = from->names[size_t(name)].name;
				return chain;
			}
		}
		const ScriptClass *c = from->class_of(name);
		chain.push_back({ from, where, c });
		name = c->parent >= 0 ? c->parent : c->base;
		if (name < 0 && c->unknown_base) // `is module.Class`, where the module is not imported
		{
			*end = "?";
			return chain;
		}
	}
	end->clear();
	return chain;
}

ScriptWorkspace::ClassArguments ScriptWorkspace::classArguments(const ScriptNames &names, const QString &path, int name)
{
	ClassArguments result;
	std::string end;
	const auto chain = classChain(canonical(path), names, name, &end);
	result.found = !chain.empty();
	result.is_error = end == "Error";
	result.known = end.empty() || result.is_error || end == "Object";
	for (auto &c : chain)
		result.has_init = result.has_init || c.klass->has_init;
	if (result.is_error && !result.has_init)
		result.names.insert("message");
	for (auto &c : chain)
	{
		if (!result.has_init)
		{
			for (auto &n : c.names->names)
				if (n.sort == NameSort::Field && n.parent == c.klass->name)
					(n.is_private ? result.hidden : result.names).insert(n.name);
			continue;
		}
		for (auto &f : c.names->functions)
		{
			if (f.klass != c.klass->name || c.names->names[size_t(f.name)].name != "init")
				continue;
			for (size_t i = 0; i < f.parameters.size(); i++)
				if (!(f.variadic && i + 1 == f.parameters.size()))
					result.names.insert(f.parameters[i].name);
			for (auto &o : f.options)
				result.names.insert(o.name);
			result.takes_table = result.takes_table || (!f.parameters.empty() && f.parameters.back().type == "Table");
		}
	}
	return result;
}

} // namespace phonometrica
