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
 * Purpose: see script_hints.hpp.                                                                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <unordered_map>
#include <QCoreApplication>
#include <QStringList>
#include <phon/application/api_index.hpp>
#include <phon/gui/script_hints.hpp>
#include <phon/gui/script_workspace.hpp>

namespace phonometrica {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("ScriptHints", text); }

QString qstr(std::string_view s) { return QString::fromUtf8(s.data(), (qsizetype) s.size()); }

// The versions of a function: how many arguments they accept, and their options.
struct Versions
{
	struct Count
	{
		int least = 0;
		int most = 0; // -1: no limit
		bool table = false; // the last one is a table, which the arguments that have a name may stand for
	};
	std::vector<Count> counts;
	std::vector<std::string> options;
	bool any_option = false;  // the names of the options are not all known
	bool known = false;       // all the versions are known
	bool gives_value = false; // one of them does, or it is not known
};

Versions versions_of(ScriptWorkspace &workspace, const ScriptNames &names, const QString &file, int name)
{
	Versions result;
	const ScriptName n = names.names[size_t(name)];
	if (n.sort != NameSort::Function && n.sort != NameSort::External && n.sort != NameSort::Imported)
		return result;

	for (auto &f : workspace.functions(names, file, name, &result.known))
	{
		auto &v = *f.version;
		const int count = int(v.parameters.size()) + (v.is_method ? 1 : 0);
		// A function that has no option gets the arguments that have a name as a table.
		const bool table = v.options.empty() && !v.parameters.empty() && v.parameters.back().type == "Table";
		result.counts.push_back({ v.variadic ? count - 1 : count, v.variadic ? -1 : count, table });
		result.any_option = result.any_option || table;
		for (auto &o : v.options)
			result.options.push_back(o.name);
		result.gives_value = result.gives_value || v.gives_value;
	}
	if (!n.local && !n.is_private)
		if (auto *e = ApiIndex::instance().find(n.name))
		{
			if (e->kind != ApiKind::Function && e->versions.empty())
				result.known = false;
			for (auto &v : e->versions)
			{
				const int count = int(v.parameters.size());
				int least = 0;
				for (auto &p : v.parameters)
					least += p.optional == 0;
				// The first arguments of "print(arg1, arg2, ...)" are not required either. The manual does not list all the
				// options of the functions that have some.
				const bool table = !v.parameters.empty() && v.parameters.back().type == "Table";
				result.counts.push_back({ v.variadic ? 0 : least, v.variadic ? -1 : count, table });
				result.any_option = result.any_option || table;
				result.gives_value = result.gives_value || v.result != "Null";
			}
		}
	result.known = result.known && !result.counts.empty();
	return result;
}

// "1 or 2 arguments", "1 to 3 arguments", "at least 2 arguments".
QString expected(const Versions &v)
{
	std::vector<int> counts;
	int open = -1;
	for (auto &c : v.counts)
	{
		if (c.most < 0)
			open = open < 0 ? c.least : std::min(open, c.least);
		for (int i = c.least; i <= c.most; i++)
			counts.push_back(i);
	}
	std::sort(counts.begin(), counts.end());
	counts.erase(std::unique(counts.begin(), counts.end()), counts.end());
	if (open >= 0)
		{
		const int least = counts.empty() ? open : std::min(open, counts.front());
		return least == 1 ? tr("at least 1 argument") : tr("at least %1 arguments").arg(least);
	}
	if (counts.size() > 2 && counts.back() - counts.front() == int(counts.size()) - 1)
		return tr("%1 to %2 arguments").arg(counts.front()).arg(counts.back());
	QStringList list;
	for (int c : counts)
		list << QString::number(c);
	const QString last = list.takeLast();
	if (list.isEmpty())
		return last == QLatin1String("0") ? tr("no argument") : last == QLatin1String("1") ? tr("1 argument") : tr("%1 arguments").arg(last);
	return tr("%1 or %2 arguments").arg(list.join(QStringLiteral(", ")), last);
}

} // namespace

QVector<ScriptHint> script_hints(ScriptWorkspace &workspace, const ScriptNames &names, std::string_view text, const QString &file)
{
	QVector<ScriptHint> hints;
	if (!names.complete || !names.valid)
		return hints;
	auto &api = ApiIndex::instance();

	// Calls.
	std::unordered_map<int, Versions> known;
	for (auto &call : names.calls)
	{
		if (call.name < 0)
			continue;
		if (names.fields_by_name(call.name))
		{
			// `Vowel(label = "i")`: a class without `init`. The text of an error can be given alone.
			const QString name = qstr(names.names[size_t(call.name)].name);
			auto *c = names.class_of(call.name);
			while (c->parent >= 0)
				c = names.class_of(c->parent);
			if (!call.splat && call.arguments > (c->is_error ? 1 : 0))
				hints.push_back({ long(call.pos), long(call.length), tr("%1 has no method init: its fields are given by name").arg(name) });
			for (auto &o : call.options)
			{
				auto &field = names.names[size_t(o.name)];
				if (field.sort == NameSort::Option)
					hints.push_back({ long(o.pos), long(o.length), tr("%1 has no field called %2").arg(name, qstr(field.name)) });
				else if (field.is_private)
					hints.push_back({ long(o.pos), long(o.length), tr("The field %2 of %1 is private").arg(name, qstr(field.name)) });
			}
			continue;
		}
		if (names.class_of(call.name))
		{
			// With `init`, the names are those of its parameters, which a final table can also gather.
			bool table = false, complete = true;
			for (auto *c = names.class_of(call.name); c; c = c->parent < 0 ? nullptr : names.class_of(c->parent))
			{
				complete = complete && !c->unknown_base;
				for (auto &f : names.functions)
					table = table || (f.klass == c->name && !f.parameters.empty() && f.parameters.back().type == "Table");
			}
			for (auto &o : call.options)
				if (auto &n = names.names[size_t(o.name)]; complete && !table && n.sort == NameSort::Option)
					hints.push_back({ long(o.pos), long(o.length),
					                  tr("The method init of %1 has no parameter called %2").arg(qstr(names.names[size_t(call.name)].name), qstr(n.name)) });
			continue;
		}
		auto it = known.find(call.name);
		if (it == known.end())
			it = known.emplace(call.name, versions_of(workspace, names, file, call.name)).first;
		const Versions &v = it->second;
		if (!v.known)
			continue;
		const QString name = qstr(names.names[size_t(call.name)].name);
		const bool accepted = std::any_of(v.counts.begin(), v.counts.end(), [&call](const Versions::Count &c) {
			const int count = call.arguments + (c.table && !call.options.empty() ? 1 : 0);
			return (count >= c.least || call.arguments >= c.least) && (c.most < 0 || call.arguments <= c.most);
		});
		if (!call.splat && !accepted)
			hints.push_back({ long(call.pos), long(call.length),
			                  tr("%1 takes %2, not %3").arg(name, expected(v)).arg(call.arguments) });
		else if (call.value_used && !v.gives_value)
			hints.push_back({ long(call.pos), long(call.length), tr("%1 does not return a value").arg(name) });
		for (auto &o : call.options)
		{
			const std::string &option = names.names[size_t(o.name)].name;
			if (!v.any_option && std::find(v.options.begin(), v.options.end(), option) == v.options.end())
				hints.push_back({ long(o.pos), long(o.length), tr("%1 has no option called %2").arg(name, qstr(option)) });
		}
	}

	// Variables of a function that are only given a value.
	std::vector<bool> used(names.names.size(), false);
	for (auto &u : names.uses)
		if (!u.declaration && !u.write)
			used[size_t(u.name)] = true;
	for (auto &u : names.uses)
	{
		auto &n = names.names[size_t(u.name)];
		if (u.declaration && n.plain && !used[size_t(u.name)] && n.name[0] != '_')
			hints.push_back({ long(u.pos), long(u.length), tr("The variable %1 is never used").arg(qstr(n.name)) });
	}

	for (auto &[pos, length] : names.unreachable)
	{
		const size_t end = text.substr(size_t(pos), size_t(length)).find('\n');
		hints.push_back({ long(pos), long(end == std::string_view::npos ? length : intptr_t(end)), tr("This code is never run") });
	}

	// A function that replaces one of Phonometrica's, for all the scripts.
	const bool standard = ScriptWorkspace::isStandard(file); // it is one of Phonometrica's
	for (auto &f : names.functions)
	{
		auto &n = names.names[size_t(f.name)];
		if (standard || n.local || n.is_private || f.is_method)
			continue;
		auto *e = api.find(n.name);
		if (!e)
			continue;
		for (auto &v : e->versions)
		{
			if (v.variadic != f.variadic || v.parameters.size() != f.parameters.size())
				continue;
			bool same = true;
			for (size_t i = 0; i < f.parameters.size() && same; i++)
			{
				const std::string type = f.parameters[i].type.empty() ? "Object" : f.parameters[i].type;
				same = type == v.parameters[i].type && names.public_name(type) < 0;
			}
			if (same)
			{
				hints.push_back({ long(f.pos), long(n.name.size()),
				                  tr("This function replaces %1, also for the other scripts").arg(qstr(v.signature)) });
				break;
			}
		}
	}

	std::stable_sort(hints.begin(), hints.end(), [](const ScriptHint &a, const ScriptHint &b) { return a.pos < b.pos; });
	return hints;
}

} // namespace phonometrica
