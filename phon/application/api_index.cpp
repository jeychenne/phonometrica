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
#include <cctype>
#include <set>
#include <phon/application/api_index.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/object/generic.hpp>
#include <phon/engine/types/atom.hpp>
#include <phon/include/api_manual.hpp>
#include <phon/include/function_declarations.hpp>

namespace phonometrica {

namespace {

struct Declaration
{
	const char *name;
	const char *description;
	const char *page;
};

const Declaration keyword_declarations[] = {
	{ "and", "True if both conditions are true. The second one is only evaluated if the first one is true.", "scripting/tutorial/language#conditions" },
	{ "as", "Indicates the type of a parameter, a field, an option or a result, or gives another name to a module.", "scripting/tutorial/functions#types-of-the-parameters" },
	{ "break", "Leaves the loop.", "scripting/tutorial/language#loops" },
	{ "cast", "Checks that a value has a given type, and raises an error otherwise: `cast x as Number`. The value is not converted.", "scripting/tutorial/language" },
	{ "catch", "Introduces the instructions that are executed if an error occurs after `try`.", "scripting/tutorial/errors#handling-errors" },
	{ "class", "Creates a type with its own fields and methods.", "scripting/tutorial/classes" },
	{ "const", "Creates a variable whose value cannot be replaced.", "scripting/tutorial/language#variables" },
	{ "continue", "Goes on to the next iteration of the loop.", "scripting/tutorial/language#loops" },
	{ "debug", "Introduces instructions that are only executed when the script is debugged (F5).", "scripting/tutorial/errors#debugging" },
	{ "div", "Integer division, rounded toward zero: `7 div 2` is 3.", "scripting/tutorial/language#numbers" },
	{ "do", "Introduces the instructions of a loop.", "scripting/tutorial/language#loops" },
	{ "else", "Introduces the instructions that are executed if no condition is true.", "scripting/tutorial/language#conditions" },
	{ "elsif", "Introduces another condition, which is tested if the previous ones are false.", "scripting/tutorial/language#conditions" },
	{ "end", "Marks the end of a block.", "scripting/tutorial/language" },
	{ "false", "The Boolean value that represents a condition that is not satisfied.", "scripting/tutorial/language#conditions" },
	{ "field", "Declares a field of a class.", "scripting/tutorial/classes#fields" },
	{ "finally", "Introduces instructions that are always executed after `try`, whether there was an error or not.", "scripting/tutorial/errors#handling-errors" },
	{ "for", "Repeats instructions for each element of a collection, or for each number between two limits.", "scripting/tutorial/language#loops" },
	{ "function", "Creates a function.", "scripting/tutorial/functions#creation" },
	{ "global", "Declares a variable that is visible in all the scripts of the session.", "scripting/tutorial/language#scope-of-variables" },
	{ "if", "Executes instructions if a condition is true.", "scripting/tutorial/language#conditions" },
	{ "import", "Gives access to the content of a module, i.e. of another script.", "scripting/tutorial/modules" },
	{ "in", "Introduces the collection that a `for` loop goes through.", "scripting/tutorial/language#loops" },
	{ "is", "Tests the type of a value: `x is String`. After the name of a new class, indicates the class it is based on.", "scripting/tutorial/language#other-types" },
	{ "local", "Declares a private element, which the other scripts cannot use.", "scripting/tutorial/modules#private-elements" },
	{ "method", "Creates a method of a class.", "scripting/tutorial/classes#functions-and-methods" },
	{ "mod", "Remainder of the integer division: `7 mod 2` is 1.", "scripting/tutorial/language#numbers" },
	{ "not", "True if the condition is false.", "scripting/tutorial/language#conditions" },
	{ "null", "The absence of a value.", "scripting/tutorial/language#other-types" },
	{ "or", "True if at least one of the conditions is true. The second one is only evaluated if the first one is false.", "scripting/tutorial/language#conditions" },
	{ "ref", "Gives access to a variable instead of a copy of its value.", "scripting/tutorial/values_references" },
	{ "repeat", "Repeats instructions until a condition is true. They are executed at least once.", "scripting/tutorial/language#loops" },
	{ "return", "Leaves a function, and gives its result.", "scripting/tutorial/functions#creation" },
	{ "spawn", "Executes a function in a thread, at the same time as the rest of the script.", "scripting/api/threads" },
	{ "step", "Difference between two successive values of a `for` loop.", "scripting/tutorial/language#loops" },
	{ "then", "Introduces the instructions that are executed if a condition is true.", "scripting/tutorial/language#conditions" },
	{ "this", "The instance on which a method is applied.", "scripting/tutorial/classes#functions-and-methods" },
	{ "throw", "Raises an error.", "scripting/tutorial/errors#signaling-errors" },
	{ "to", "Precedes the last value of a `for` loop.", "scripting/tutorial/language#loops" },
	{ "true", "The Boolean value that represents a condition that is satisfied.", "scripting/tutorial/language#conditions" },
	{ "try", "Executes instructions that can cause an error, which is handled after `catch`.", "scripting/tutorial/errors#handling-errors" },
	{ "until", "Introduces the condition that ends a `repeat` loop.", "scripting/tutorial/language#loops" },
	{ "var", "Creates a variable.", "scripting/tutorial/language#variables" },
	{ "while", "Repeats instructions as long as a condition is true.", "scripting/tutorial/language#loops" },
};

const Declaration type_declarations[] = {
	{ "Analysis", "Analysis, i.e. a data set and the models that were fitted to it.", "scripting/api/statistics" },
	{ "Annotation", "Annotation, whose layers contain intervals or instants.", "scripting/api/annotation" },
	{ "Array", "Table of numbers with one or two dimensions, for calculations.", "scripting/api/array" },
	{ "Bookmark", "Bookmark, i.e. a place in a file of the project.", "scripting/api/annotation" },
	{ "Boolean", "`true` or `false`.", "scripting/tutorial/language#conditions" },
	{ "Channel", "Queue through which threads exchange values.", "scripting/api/threads" },
	{ "CodingProtocol", "Coding protocol, which describes the codes used in a layer.", "scripting/api/query" },
	{ "Concordance", "Result of a query, with one row per match.", "scripting/api/concordance" },
	{ "DataTable", "Table of data: a dataset or a concordance.", "scripting/api/dataset" },
	{ "Dataset", "Table of data, whose columns contain numbers or text.", "scripting/api/dataset" },
	{ "Document", "File of the project, whatever its type.", "scripting/api/document" },
	{ "Error", "Error that was caught, with its message and the functions that were being executed.", "scripting/tutorial/errors#handling-errors" },
	{ "Event", "Event of an annotation: an interval or an instant.", "scripting/api/annotation" },
	{ "File", "Text file that is open for reading or writing.", "scripting/api/file" },
	{ "Float", "Number with decimals.", "scripting/tutorial/language#numbers" },
	{ "FormantQuery", "Query that measures formants.", "scripting/api/query" },
	{ "Function", "Function, as a value that can be stored in a variable.", "scripting/tutorial/functions#functions-as-values" },
	{ "Integer", "Whole number.", "scripting/tutorial/language#numbers" },
	{ "IntensityQuery", "Query that measures the intensity.", "scripting/api/query" },
	{ "List", "Ordered collection of values of any type.", "scripting/api/list" },
	{ "Match", "Match of a regular expression.", "scripting/api/regex" },
	{ "Model", "Statistical model that was fitted to data.", "scripting/api/statistics#fields-of-a-model" },
	{ "Note", "Note of the project, written in Markdown.", "scripting/api/document" },
	{ "Number", "Any number, with or without decimals.", "scripting/tutorial/language#numbers" },
	{ "Object", "Any value: all the types are based on this one.", "scripting/tutorial/functions#types-of-the-parameters" },
	{ "PitchQuery", "Query that measures the pitch.", "scripting/api/query" },
	{ "Plot", "Plot of data or of a model.", "scripting/api/plotting" },
	{ "PriorSpec", "Prior distributions of a Bayesian model.", "scripting/api/statistics" },
	{ "Query", "Query on the annotations of the project.", "scripting/api/query" },
	{ "QueryMatch", "Match of a query, i.e. a row of a concordance with its events.", "scripting/api/concordance#get_match" },
	{ "Regex", "Regular expression.", "scripting/api/regex" },
	{ "Script", "Script of the project.", "scripting/api/document" },
	{ "Set", "Collection of distinct values.", "scripting/api/set" },
	{ "Sound", "Sound file.", "scripting/api/sound" },
	{ "SpectralMomentsQuery", "Query that measures the spectral moments.", "scripting/api/query" },
	{ "Spectrum", "Spectrum of a part of a sound.", "scripting/api/sound#get_spectrum" },
	{ "String", "Text.", "scripting/api/string" },
	{ "Table", "Collection of values that are identified by keys.", "scripting/api/table" },
	{ "Thread", "Function that is executed at the same time as the rest of the script.", "scripting/api/threads" },
	{ "TimeStamp", "Bookmark on a part of a sound or of an annotation.", "scripting/api/annotation" },
	{ "VoiceQualityQuery", "Query that measures the voice quality.", "scripting/api/query" },
};

const Declaration constant_declarations[] = {
	{ "E", "The base of natural logarithms (2.71828...).", "scripting/api/math#constants" },
	{ "inf", "Infinity, a Float: the result of `1 / 0`. `-inf` is negative infinity.", "scripting/api/math#special-values" },
	{ "nan", "An undefined number or a missing value, a Float. It is different from all values, including itself: use `is_nan(x)` to detect it.", "scripting/api/math#special-values" },
	{ "PI", "The ratio of the circumference of a circle to its diameter (3.14159...).", "scripting/api/math#constants" },
	{ "phon", "Table that contains the settings of the application.", "scripting/api/system" },
	{ "SIGNAL_ANNOTATION_IMPORTED", "Signal that is emitted when an annotation is added to the open project, after SIGNAL_ANNOTATION_LOADED.", "scripting/plugins" },
	{ "SIGNAL_ANNOTATION_LOADED", "Signal that is emitted for each annotation of a project that is opened, and when an annotation is added.", "scripting/plugins" },
	{ "SIGNAL_DATASET_LOADED", "Signal that is emitted for each dataset of a project that is opened, and when a dataset is added.", "scripting/plugins" },
	{ "SIGNAL_PROJECT_LOADED", "Signal that is emitted when a project is opened.", "scripting/plugins" },
	{ "SIGNAL_SCRIPT_LOADED", "Signal that is emitted for each script of a project that is opened, and when a script is added.", "scripting/plugins" },
	{ "SIGNAL_SOUND_IMPORTED", "Signal that is emitted when a sound is added to the open project, after SIGNAL_SOUND_LOADED.", "scripting/plugins" },
	{ "SIGNAL_SOUND_LOADED", "Signal that is emitted for each sound of a project that is opened, and when a sound is added.", "scripting/plugins" },
};

// The results that the registered functions do not tell, because the value has several possible types in C++, or because the
// function is written in Phonometrica. "?" after a type: the result can also be null. The type of an element of a list, of a
// message from a thread, etc. cannot be known.
const struct { const char *name, *result; } result_declarations[] = {
	{ "collect_garbage", "Null" }, { "connect", "Null" }, { "create_dialog", "Table?" }, { "create_signal", "String" },
	{ "disconnect", "Null" }, { "emit", "List" }, { "get_annotation", "Annotation?" }, { "get_concordance", "Concordance?" },
	{ "get_current_annotation", "Annotation?" }, { "get_current_layer", "Integer?" }, { "get_current_sound", "Sound?" },
	{ "get_dataset", "Dataset?" }, { "get_group", "String?" }, { "get_input", "String?" }, { "get_next", "Event?" },
	{ "get_plugin_version", "String?" }, { "get_previous", "Event?" }, { "get_protocol", "CodingProtocol?" },
	{ "get_query", "Query?" }, { "get_selected_event", "Event?" }, { "get_selection", "List?" }, { "get_sound", "Sound?" },
	{ "get_window", "List?" }, { "intersect", "DataTable" }, { "merge", "DataTable" }, { "open_directory_dialog", "String?" },
	{ "open_file_dialog", "String?" }, { "open_files_dialog", "List?" }, { "read_line", "String" }, { "report_formants", "Null" },
	{ "report_intensity", "Null" }, { "report_mean_formants", "Null" }, { "report_mean_intensity", "Null" },
	{ "report_mean_pitch", "Null" }, { "report_pitch", "Null" }, { "save_file_dialog", "String?" }, { "subset", "DataTable" },
	{ "subtract", "DataTable" }, { "unite", "DataTable" }, { "update_progress_dialog", "Null" },
};

// The fields that are not in a table of the manual, or whose type is not known.
const struct { const char *type, *name, *field_type, *description; } field_declarations[] = {
	{ "Annotation", "sound", "Sound", "Sound that is associated with the annotation, or `null`" },
	{ "Concordance", "target_count", "Integer", "Number of events in each match" },
	{ "Error", "message", "String", "Text of the message" },
	{ "Error", "trace", "String", "List of the functions that were being executed, as a text" },
	{ "Error", "frames", "List", "The same list, as a list of tables whose keys are `function`, `line` and `file`" },
	{ "Event", "annotation", "Annotation", "Annotation that contains the event" },
	{ "Event", "layer", "Integer", "Number of the layer" },
	{ "Event", "index", "Integer", "Number of the event in its layer" },
	{ "Event", "start_time", "Float", "Start, in seconds" },
	{ "Event", "end_time", "Float", "End, in seconds (equal to the start for an instant)" },
	{ "Event", "text", "String", "Label" },
	{ "File", "encoding", "String", "Encoding of the file" },
	{ "QueryMatch", "sound", "Sound", "Sound of the annotation, or `null`" },
	{ "Regex", "pattern", "String", "Regular expression, as a text" },
};

// The types of the elements of the lists that some functions return.
const struct { const char *name, *type; } element_declarations[] = {
	{ "get_analyses", "Analysis" }, { "get_annotations", "Annotation" }, { "get_concordances", "Concordance" },
	{ "get_datasets", "Dataset" }, { "get_events", "Event" }, { "get_models", "Model" }, { "get_protocols", "CodingProtocol" },
	{ "get_queries", "Query" }, { "get_sounds", "Sound" }, { "split", "String" }, { "read_lines", "String" },
	{ "list_directory", "String" }, { "open_files_dialog", "String" }, { "get_arguments", "String" },
};

std::string_view trimmed(std::string_view s)
{
	while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
	while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
	return s;
}

// The parameters of "name(a, ref b as String [, c as Number, d as Number] [, options as Table])".
void read_parameters(ApiVersion &version)
{
	const std::string &s = version.signature;
	size_t start = s.find('('), stop = s.rfind(')');
	if (start == std::string::npos || stop == std::string::npos)
		return;
	std::string word;
	int group = 0, groups = 0;
	auto flush = [&]() {
		std::string_view text = trimmed(word);
		if (text == "...")
			version.variadic = true;
		else if (!text.empty())
		{
			ApiParameter p;
			p.optional = group;
			if (text.substr(0, 4) == "ref ")
			{
				p.is_ref = true;
				text.remove_prefix(4);
			}
			size_t as = text.find(" as ");
			p.name = std::string(text.substr(0, as));
			p.type = as == std::string_view::npos ? "Object" : std::string(text.substr(as + 4));
			version.parameters.push_back(std::move(p));
		}
		word.clear();
	};
	for (size_t i = start + 1; i < stop; i++)
	{
		switch (s[i])
		{
			case ',': flush(); break;
			case '[': flush(); group = ++groups; break;
			case ']': flush(); group = 0; break;
			default:  word += s[i];
		}
	}
	flush();
}

// The lists of parameters that a version accepts, according to its optional parameters.
std::vector<std::vector<const ApiParameter *>> variants(const ApiVersion &version)
{
	int groups = 0;
	for (const auto &p : version.parameters)
		groups = std::max(groups, p.optional);
	std::vector<std::vector<const ApiParameter *>> result;
	for (int mask = (1 << groups) - 1; mask >= 0; mask--)
	{
		std::vector<const ApiParameter *> list;
		for (const auto &p : version.parameters)
			if (p.optional == 0 || (mask & (1 << (p.optional - 1))))
				list.push_back(&p);
		result.push_back(std::move(list));
	}
	return result;
}

std::string type_name(const Class *c)
{
	if (!c || !c->name)
		return "";
	// Real only exists in the engine.
	return std::string_view(c->name) == "Real" ? "Number" : c->name;
}

Class *type_named(const std::string &name)
{
	return find_class(name == "Number" ? "Real" : name.c_str());
}

bool derives(const Class *c, const Class *base)
{
	for (; c; c = c->base)
		if (c == base)
			return true;
	return false;
}

// How well a registered version corresponds to a described one: 0 if it does not, and at most 2 per parameter.
int similarity(const Method &method, const std::vector<const ApiParameter *> &parameters)
{
	if (method.arity() != int(parameters.size()))
		return 0;
	int score = 1;
	for (size_t i = 0; i < parameters.size(); i++)
	{
		const Class *type = type_named(parameters[i]->type);
		const Class *actual = method.sig[intptr_t(i)];
		if (type == actual)
			score += 2;
		else if (type && (derives(actual, type) || derives(type, actual)))
			score += 1;
		else
			return 0;
	}
	return score;
}

const GenericFunction *generic_named(const std::string &name)
{
	return find_generic(intern(std::string_view(name)));
}

// The type of the result, if all the variants of the version give the same one.
std::string result_of(const std::string &name, const ApiVersion &version)
{
	const GenericFunction *g = generic_named(name);
	if (!g)
		return "";
	std::set<std::string> results;
	if (version.variadic)
	{
		for (intptr_t i = 0; i < g->methods.size(); i++)
			results.insert(type_name(g->methods[i].result));
	}
	else
	{
		for (const auto &parameters : variants(version))
		{
			const Method *best = nullptr;
			int best_score = 0;
			for (intptr_t i = 0; i < g->methods.size(); i++)
			{
				int score = similarity(g->methods[i], parameters);
				if (score > best_score)
				{
					best_score = score;
					best = &g->methods[i];
				}
			}
			if (best)
				results.insert(type_name(best->result));
		}
	}
	return results.size() == 1 ? *results.begin() : std::string();
}

std::string lower(std::string s)
{
	for (char &c : s)
		c = char(std::tolower((unsigned char) c));
	return s;
}

} // namespace

const ApiIndex &ApiIndex::instance()
{
	static const ApiIndex index;
	return index;
}

ApiIndex::ApiIndex()
{
	auto add = [this](const Declaration &d, ApiKind kind) {
		ApiEntry e;
		e.kind = kind;
		e.name = d.name;
		e.description = d.description;
		e.page = d.page;
		m_entries.push_back(std::move(e));
	};
	for (const auto &d : keyword_declarations) add(d, ApiKind::Keyword);
	for (const auto &d : constant_declarations) add(d, ApiKind::Constant);
	for (const auto &d : type_declarations) add(d, ApiKind::Type);

	std::unordered_multimap<std::string, std::pair<std::string, std::string>> pages; // name -> (first type, page)
	for (const auto &p : api_manual_pages)
		pages.insert({ p.name, { p.type, p.page } });

	for (const auto &declaration : function_declarations)
	{
		ApiEntry e;
		e.name = declaration.first;
		// Several pages describe versions of the same function: the best one has the same first parameter.
		auto [first, last] = pages.equal_range(e.name);
		for (const char *text : declaration.second)
		{
			ApiVersion v;
			std::string_view s(text);
			size_t end = s.find('\n');
			v.signature = std::string(s.substr(0, end));
			if (end != std::string_view::npos)
				v.description = std::string(s.substr(end + 1));
			std::replace(v.description.begin(), v.description.end(), '\n', ' ');
			read_parameters(v);
			for (const auto &r : result_declarations)
				if (e.name == r.name)
					v.result = r.result;
			if (!v.result.empty() && v.result.back() == '?')
			{
				v.nullable = true;
				v.result.pop_back();
			}
			else if (v.result.empty())
				v.result = result_of(e.name, v);
			for (const auto &r : element_declarations)
				if (e.name == r.name)
					v.element = r.type;
			const std::string type = v.parameters.empty() ? "" : v.parameters[0].type;
			int best = 0;
			for (auto it = first; it != last; ++it)
			{
				const std::string &t = it->second.first;
				int score = t == type ? 4 : t.empty() ? 2 : isA(type, t) || isA(t, type) ? 3 : 1;
				if (score > best)
				{
					best = score;
					v.page = it->second.second;
				}
			}
			e.versions.push_back(std::move(v));
		}
		e.description = e.versions.front().description;
		e.page = e.versions.front().page;
		for (const auto &o : api_manual_options)
			if (e.name == o.function)
				e.options.push_back({ o.name, o.description });

		// Some types are created by a function of the same name: one entry describes both.
		auto same = std::find_if(m_entries.begin(), m_entries.end(), [&e](const ApiEntry &x) { return x.name == e.name; });
		if (same != m_entries.end())
		{
			same->versions = std::move(e.versions);
			same->options = std::move(e.options);
			for (auto &v : same->versions)
				if (v.result.empty())
					v.result = e.name;
			continue;
		}
		m_entries.push_back(std::move(e));
	}

	std::sort(m_entries.begin(), m_entries.end(), [](const ApiEntry &a, const ApiEntry &b) {
		std::string x = lower(a.name), y = lower(b.name);
		return x != y ? x < y : a.name < b.name;
	});
	for (size_t i = 0; i < m_entries.size(); i++)
		m_positions[m_entries[i].name] = i;
}

const ApiEntry *ApiIndex::find(std::string_view name) const
{
	auto it = m_positions.find(std::string(name));
	return it == m_positions.end() ? nullptr : &m_entries[it->second];
}

std::vector<ApiField> ApiIndex::fields(const std::string &type) const
{
	std::vector<ApiField> result;
	auto add = [&result](const std::string &name, const std::string &field_type, const std::string &description) {
		for (auto &f : result)
		{
			if (f.name == name)
			{
				if (f.type.empty())
					f.type = field_type;
				if (f.description.empty())
					f.description = description;
				return;
			}
		}
		result.push_back({ name, field_type, description });
	};
	for (const Class *c = type_named(type); c; c = c->base)
	{
		for (int32_t i = 0; i < c->field_count; i++)
		{
			std::string name(symbol_name(c->fields[i].name));
			if (!c->fields[i].is_private && name.compare(0, 2, "__") != 0)
				add(name, type_name(c->fields[i].result), "");
		}
		for (const auto &f : api_manual_fields)
			if (std::string_view(f.type) == c->name)
				for (auto &known : result)
					if (known.name == f.name)
						add(f.name, "", f.description);
		for (const auto &f : field_declarations)
			if (std::string_view(f.type) == c->name)
				add(f.name, f.field_type, f.description);
	}
	// `length` only makes sense for the containers that some classes are based on.
	result.erase(std::remove_if(result.begin(), result.end(), [](const ApiField &f) { return f.name == "length"; }), result.end());
	return result;
}

bool ApiIndex::isInternalType(std::string_view name)
{
	static const std::set<std::string_view> names = { "ArrayBuffer", "Class", "Directory", "Element", "MissingFile", "NativeEnv",
	                                                  "Null", "Real", "Symbol", "Upvalue" };
	return names.count(name) != 0;
}

bool ApiIndex::isA(const std::string &name, const std::string &base)
{
	const Class *b = type_named(base);
	return b && derives(type_named(name), b);
}

std::vector<std::string> ApiIndex::mismatches() const
{
	std::vector<std::string> result;
	std::vector<const GenericFunction *> generics;
	for_each_generic([](GenericFunction *g, void *ctx) {
		if (!g->methods.empty())
			static_cast<std::vector<const GenericFunction *> *>(ctx)->push_back(g);
	}, &generics);

	auto signature = [](const Method &m) {
		std::string s = "(";
		for (int i = 0; i < m.arity(); i++)
			s += (i ? ", " : "") + type_name(m.sig[i]);
		return s + ")";
	};

	for (const GenericFunction *g : generics)
	{
		std::string name(symbol_name(g->name));
		// Internal functions, operators, and the functions that the language calls by itself.
		static const std::set<std::string> implicit = { "init", "get_item", "set_item", "iterate", "next", "cast" };
		if (name.compare(0, 2, "__") == 0 || implicit.count(name) || !(std::isalpha((unsigned char) name[0]) || name[0] == '_'))
			continue;
		const ApiEntry *e = find(name);
		if (!e || e->versions.empty())
		{
			result.push_back(name + ": no description");
			continue;
		}
		for (intptr_t i = 0; i < g->methods.size(); i++)
		{
			bool found = false;
			for (const auto &v : e->versions)
			{
				if (v.variadic && g->methods[i].is_vararg)
					found = true;
				for (const auto &parameters : variants(v))
					found = found || similarity(g->methods[i], parameters) > 0;
			}
			if (!found)
				result.push_back(name + signature(g->methods[i]) + ": no description");
		}
	}
	for (const auto &e : m_entries)
	{
		if (e.versions.empty())
			continue;
		const GenericFunction *g = generic_named(e.name);
		if (!g || g->methods.empty())
		{
			result.push_back(e.name + ": described, but does not exist");
			continue;
		}
		for (const auto &v : e.versions)
		{
			if (v.variadic)
				continue;
			for (const auto &parameters : variants(v))
			{
				bool found = false;
				for (intptr_t i = 0; i < g->methods.size(); i++)
					found = found || similarity(g->methods[i], parameters) > 0;
				if (!found)
				{
					std::string s;
					for (auto *p : parameters)
						s += (s.empty() ? "" : ", ") + p->type;
					result.push_back(e.name + "(" + s + "): described, but does not exist");
				}
			}
			for (size_t i = 0; i < v.parameters.size(); i++)
				if (v.parameters[i].is_ref != bool(g->ref_mask & (uint64_t(1) << i)))
					result.push_back(v.signature + ": `ref` is not correct for " + v.parameters[i].name);
		}
	}
	for (const auto &e : m_entries)
		if (e.kind == ApiKind::Type && !type_named(e.name))
			result.push_back(e.name + ": this type does not exist");
	for (const auto &e : m_entries)
		if (e.kind == ApiKind::Type)
			for (const auto &f : fields(e.name))
				if (f.description.empty() || f.type.empty())
					result.push_back(e.name + "." + f.name + ": field without description or type");
	for (intptr_t i = 0; i < class_count(); i++)
	{
		if (!has_class(uint32_t(i)))
			continue;
		const Class *c = get_class(uint32_t(i));
		if (!c->name || !(c->flags & CLASS_BUILTIN) || (c->flags & CLASS_META) || find(c->name)
		    || isInternalType(c->name))
			continue;
		result.push_back(std::string(c->name) + ": type without description");
	}
	return result;
}

} // namespace phonometrica
