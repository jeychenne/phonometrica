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
#include <vector>
#include <QCoreApplication>
#include <QStringList>
#include <phon/engine/types/atom.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/object/instance.hpp>
#include <phon/engine/types/array.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/regex.hpp>
#include <phon/engine/types/set.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/engine/vm/function.hpp>
#include <phon/engine/vm/interpreter.hpp> // stringify()
#include <phon/application/data_table.hpp>
#include <phon/application/vfs.hpp>
#include <phon/gui/value_inspector.hpp>

namespace phonometrica {

namespace {

constexpr int MaxLength = 120; // of a summary
constexpr intptr_t MaxSorted = 10000; // keys

QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

QString tr(const char *text, int n = -1)
{
	return QCoreApplication::translate("ValueInspector", text, nullptr, n);
}

QString quoted(const String &text)
{
	// Only the beginning of a long text is converted. The cut may fall inside a character.
	const bool cut = text.size() > 4 * MaxLength;
	QString s = QString::fromUtf8(text.data(), int(cut ? 4 * MaxLength : text.size()));
	if (cut)
		s.chop(1);
	s.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('"'), QLatin1String("\\\""));
	s.replace(QLatin1Char('\n'), QLatin1String("\\n")).replace(QLatin1Char('\t'), QLatin1String("\\t")).remove(QLatin1Char('\r'));
	if (cut || s.size() > MaxLength)
		return QLatin1Char('"') + s.left(MaxLength) + QStringLiteral("\u2026\"");
	return QLatin1Char('"') + s + QLatin1Char('"');
}

// The keys of a table, sorted unless there are too many: numbers, then texts.
std::vector<Variant> sorted_keys(const Table &table)
{
	const List keys = table.keys();
	std::vector<std::pair<QString, Variant>> items;
	items.reserve(size_t(keys.size()));
	const bool sort = keys.size() <= MaxSorted;
	for (intptr_t i = 1; i <= keys.size(); i++)
	{
		Variant key = keys.get(i);
		items.emplace_back(sort ? qstr(stringify(key.value())) : QString(), key);
	}
	if (sort)
	{
		std::sort(items.begin(), items.end(), [](const auto &a, const auto &b) {
			const bool na = a.second.template is<double>(), nb = b.second.template is<double>();
			if (na != nb)
				return na;
			if (na)
				return a.second.template to<double>() < b.second.template to<double>();
			return a.first < b.first;
		});
	}
	std::vector<Variant> result;
	result.reserve(items.size());
	for (auto &item : items)
		result.push_back(std::move(item.second));
	return result;
}

QString summary(const Variant &variant, int budget, int depth);

// `open` + the first elements + `close`. `next(i)` gives the text of the element `i`.
template<class F>
QString enumerate(QChar open, QChar close, intptr_t size, int budget, F &&next)
{
	QString s(open);
	for (intptr_t i = 0; i < size; i++)
	{
		if (i > 0)
			s += QLatin1String(", ");
		if (s.size() > budget)
			return s + QStringLiteral("\u2026") + close;
		s += next(i, budget - int(s.size()));
	}
	return s + close;
}

QString number(double x)
{
	return qstr(stringify(Value::make(x)));
}

QString array_row(const NumArray &a, intptr_t row, int budget)
{
	return enumerate(QLatin1Char('['), QLatin1Char(']'), a.dim(1), budget, [&](intptr_t j, int) {
		const intptr_t index[2] = { row, j };
		return number(a.get(index));
	});
}

// The fields of a class of the application (Regex, Match, File, Event...) are functions: its instances have no slots to read.
bool is_script_class(const Class *c)
{
	return c && c->field_count > 0 && c->fields && !(c->flags & CLASS_FOREIGN);
}

QString summary(const Variant &variant, int budget, int depth)
{
	const Value v = deref(variant.value());
	if (variant.is<String>() && !v.is_null())
		return quoted(variant.to<String>());
	if (!v.is_cell() || v.is_null())
		return qstr(stringify(v));
	if (class_denoted_by(v) || is_callable(v))
		return is_closure(v) || is_native(v) ? tr("function") : qstr(stringify(v));

	const bool nested = depth > 0;
	if (variant.is<List>())
	{
		const List list = variant.to<List>();
		if (nested && depth > 2)
			return list.empty() ? QStringLiteral("[]") : QStringLiteral("[\u2026]");
		return enumerate(QLatin1Char('['), QLatin1Char(']'), list.size(), budget, [&](intptr_t i, int left) {
			return summary(list.get(i + 1), left, depth + 1);
		});
	}
	if (variant.is<Table>())
	{
		const Table table = variant.to<Table>();
		if (table.empty())
			return QStringLiteral("{}");
		if (nested && depth > 2)
			return QStringLiteral("{\u2026}");
		const auto keys = sorted_keys(table);
		return enumerate(QLatin1Char('{'), QLatin1Char('}'), intptr_t(keys.size()), budget, [&](intptr_t i, int left) {
			return summary(keys[size_t(i)], left, depth + 1) + QLatin1String(": ") + summary(table.get(keys[size_t(i)]), left, depth + 1);
		});
	}
	if (class_of(v) == CID_SET)
	{
		const List items = Set::from_value(v).to_list();
		return enumerate(QLatin1Char('{'), QLatin1Char('}'), items.size(), budget, [&](intptr_t i, int left) {
			return summary(items.get(i + 1), left, depth + 1);
		});
	}
	if (variant.is<NumArray>())
	{
		const NumArray a = variant.to<NumArray>();
		if (a.rank() == 1)
		{
			return enumerate(QLatin1Char('['), QLatin1Char(']'), a.size(), budget, [&](intptr_t i, int) {
				return number(a.get(&i));
			});
		}
		QStringList size;
		for (int k = 0; k < a.rank(); k++)
			size << QString::number(a.dim(k));
		return size.join(QStringLiteral(" \u00D7 "));
	}
	if (auto *document = value_document(variant))
	{
		const QString label = qstr(document->label());
		if (auto *table = dynamic_cast<DataTable *>(document); table && (table->loaded() || table->row_count() > 0))
			return tr("%1 (%2 rows, %3 columns)").arg(label).arg(table->row_count()).arg(table->column_count());
		return label;
	}
	if (variant.is<Handle<Regex>>())
		return quoted(variant.to<Handle<Regex>>()->pattern());
	if (variant.is<Handle<Match>>())
	{
		const auto match = variant.to<Handle<Match>>();
		return match->has_match() ? quoted(match->group(0)) : qstr(stringify(v));
	}
	const Class *c = class_of_desc(v);
	if (is_script_class(c))
	{
		if (nested)
			return QString::fromUtf8(c->name) + QStringLiteral("(\u2026)");
		return enumerate(QLatin1Char('('), QLatin1Char(')'), c->field_count, budget, [&](intptr_t i, int left) {
			return QString::fromUtf8(std::string(symbol_name(c->fields[i].name)).c_str()) + QLatin1String(": ")
			       + summary(Variant(deref(instance_fields(v.as_cell())[i])), left, depth + 1);
		});
	}
	const QString text = qstr(stringify(v)).simplified();
	return text.size() > MaxLength ? text.left(MaxLength) + QStringLiteral("\u2026") : text;
}

ValueElement make_element(const QString &name, const Variant &value)
{
	return { name, value_type(value), value_summary(value), value };
}

} // namespace

QString value_type(const Variant &value)
{
	const Value v = deref(value.value());
	if (is_callable(v))
		return QStringLiteral("Function");
	return QString::fromUtf8(class_of_desc(v)->name);
}

QString value_summary(const Variant &value)
{
	const Value v = deref(value.value());
	const QString text = summary(value, MaxLength, 0);
	if (!v.is_cell() || v.is_null())
		return text;
	// The number of elements is what one looks for first.
	intptr_t size = -1;
	if (value.is<List>())
		size = value.to<List>().size();
	else if (value.is<Table>())
		size = value.to<Table>().size();
	else if (class_of(v) == CID_SET)
		size = Set::from_value(v).size();
	else if (value.is<NumArray>() && value.to<NumArray>().rank() == 1)
		size = value.to<NumArray>().size();
	if (size < 0)
		return text;
	return (size == 1 ? tr("1 item") : tr("%1 items").arg(size)) + QStringLiteral("  ") + text;
}

intptr_t element_count(const Variant &value)
{
	const Value v = deref(value.value());
	if (v.is_null() || !v.is_cell() || value.is<String>() || is_callable(v) || class_denoted_by(v))
		return 0;
	if (value.is<List>())
		return value.to<List>().size();
	if (value.is<Table>())
		return value.to<Table>().size();
	if (class_of(v) == CID_SET)
		return Set::from_value(v).size();
	if (value.is<NumArray>())
	{
		const NumArray a = value.to<NumArray>();
		return a.rank() <= 2 ? a.dim(0) : 0;
	}
	if (auto *document = value_document(value))
	{
		auto *table = dynamic_cast<DataTable *>(document);
		return table ? table->column_count() : 0;
	}
	const Class *c = class_of_desc(v);
	return is_script_class(c) ? c->field_count : 0;
}

std::vector<ValueElement> value_elements(const Variant &value, intptr_t first, intptr_t count)
{
	std::vector<ValueElement> result;
	const intptr_t last = std::min(first + count, element_count(value)); // excluded
	if (first >= last)
		return result;
	const Value v = deref(value.value());
	result.reserve(size_t(last - first));

	if (value.is<List>())
	{
		const List list = value.to<List>();
		for (intptr_t i = first; i < last; i++)
			result.push_back(make_element(QStringLiteral("[%1]").arg(i + 1), list.get(i + 1)));
	}
	else if (value.is<Table>())
	{
		const Table table = value.to<Table>();
		const auto keys = sorted_keys(table);
		for (intptr_t i = first; i < last; i++)
			result.push_back(make_element(summary(keys[size_t(i)], 60, 1), table.get(keys[size_t(i)])));
	}
	else if (class_of(v) == CID_SET)
	{
		const List items = Set::from_value(v).to_list();
		for (intptr_t i = first; i < last; i++)
			result.push_back(make_element(QString(), items.get(i + 1)));
	}
	else if (value.is<NumArray>())
	{
		const NumArray a = value.to<NumArray>();
		for (intptr_t i = first; i < last; i++)
		{
			if (a.rank() == 1)
				result.push_back(make_element(QStringLiteral("[%1]").arg(i + 1), Variant::from_double(a.get(&i))));
			else
				result.push_back({ tr("Row %1").arg(i + 1), QString(), array_row(a, i, MaxLength), Variant() });
		}
	}
	else if (auto *document = value_document(value))
	{
		auto *table = dynamic_cast<DataTable *>(document);
		for (intptr_t j = first; table && j < last; j++)
		{
			const intptr_t rows = table->row_count();
			QString text = enumerate(QLatin1Char('['), QLatin1Char(']'), rows, MaxLength, [&](intptr_t i, int) {
				const QString cell = qstr(table->get_cell(i, j));
				return cell == QLatin1String("nan") ? QStringLiteral("null") : cell; // a missing number
			});
			result.push_back({ qstr(table->get_header(j)), tr("Column"), text, Variant() });
		}
	}
	else
	{
		const Class *c = class_of_desc(v);
		for (intptr_t i = first; i < last; i++)
		{
			const auto name = symbol_name(c->fields[i].name);
			result.push_back(make_element(QString::fromUtf8(name.data(), int(name.size())), Variant(deref(instance_fields(v.as_cell())[i]))));
		}
	}
	return result;
}

Document *value_document(const Variant &value)
{
	if (value.is_null() || !value.is<Handle<Document>>())
		return nullptr;
	return value.to<Handle<Document>>().get();
}

} // namespace phonometrica
