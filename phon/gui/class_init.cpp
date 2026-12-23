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
 * Created: 23/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <set>
#include <QHash>
#include <phon/gui/class_init.hpp>

namespace phonometrica {

namespace {

struct Field
{
	QString name;
	QString type;
	bool needs_value = false;
	bool settable = false; // from outside of the class
	QString default_value;
	const OutlineItem *item = nullptr;
};

class Reader final
{
public:
	Reader(const TokenScan &scan, std::string_view text) : m_scan(scan), m_text(text) {}

	std::string_view word(int i) const
	{
		if (i < 0 || i >= count())
			return {};
		const auto &t = m_scan.tokens[size_t(i)];
		return m_text.substr(size_t(t.pos), size_t(t.length));
	}

	QString name(int i) const { return QString::fromUtf8(word(i).data(), qsizetype(word(i).size())); }

	int count() const { return int(m_scan.tokens.size()); }

	int line(int i) const { return m_scan.tokens[size_t(i)].line; }

	bool isComment(int i) const
	{
		const auto style = m_scan.tokens[size_t(i)].style;
		return style == ScanStyle::Comment || style == ScanStyle::Section;
	}

	// The next token that is not a comment (count() if there is none).
	int next(int i) const
	{
		for (i++; i < count() && isComment(i); i++) {}
		return i;
	}

	int tokenOf(const OutlineItem &item) const
	{
		return int(std::partition_point(m_scan.tokens.begin(), m_scan.tokens.end(), [&item](const ScanToken &t) {
			return t.line < item.line || (t.line == item.line && t.column < item.column);
		}) - m_scan.tokens.begin());
	}

	// The class around a line (an item of the outline), or -1.
	int classAt(int where) const
	{
		for (int i = 0; i < int(m_scan.outline.size()); i++)
			if (auto &c = m_scan.outline[size_t(i)]; c.kind == OutlineKind::Class && c.line <= where && where <= c.end_line)
				return i;
		return -1;
	}

	int classNamed(std::string_view name) const
	{
		for (int i = 0; i < int(m_scan.outline.size()); i++)
			if (m_scan.outline[size_t(i)].kind == OutlineKind::Class && m_scan.outline[size_t(i)].name == name)
				return i;
		return -1;
	}

	// The class that another one is based on (an item of the outline), or -1. `name` is its name, or empty.
	int baseOf(int klass, QString *base_name) const
	{
		// `class A is B`, or `class A is M.B`.
		const int is = next(tokenOf(m_scan.outline[size_t(klass)]));
		if (word(is) != "is")
			return -1;
		int base = next(is);
		*base_name = name(base);
		while (word(next(base)) == ".")
		{
			base = next(next(base));
			*base_name += QLatin1Char('.') + name(base);
		}
		return base_name->contains(QLatin1Char('.')) ? -1 : classNamed(word(base));
	}

	// The items of a class of some kind.
	std::vector<const OutlineItem *> members(int klass, OutlineKind kind) const
	{
		std::vector<const OutlineItem *> result;
		for (auto &item : m_scan.outline)
			if (item.kind == kind && item.parent == klass && !item.name.empty())
				result.push_back(&item);
		return result;
	}

	// The block of some kind that starts on a line, or null.
	const ScanBlock *blockAt(BlockKind kind, int where) const
	{
		for (auto &b : m_scan.blocks)
			if (b.kind == kind && b.line == where)
				return &b;
		return nullptr;
	}

	// The last line of the declaration of a field, whose default value may go on after the first one.
	int lastLine(const OutlineItem &field) const
	{
		if (const auto *b = blockAt(BlockKind::Field, field.line))
			return b->end_line;
		int last = field.line, depth = 0;
		for (int i = tokenOf(field); i < count(); i = next(i))
		{
			if (m_scan.tokens[size_t(i)].first && depth <= 0 && line(i) > last && !m_scan.lines[size_t(last)].continued)
				break;
			last = line(i);
			const auto w = word(i);
			if (m_scan.tokens[size_t(i)].style == ScanStyle::Operator)
				depth += w == "(" || w == "[" || w == "{" ? 1 : w == ")" || w == "]" || w == "}" ? -1 : 0;
		}
		return last;
	}

	// The fields of a class, after those of the class it is based on.
	QVector<Field> fields(int klass, QString *unknown_base) const
	{
		std::set<int> seen;
		return fields(klass, unknown_base, seen);
	}

	// From the parenthesis that opens the parameters to the one that closes it, or -1.
	int closing(int open) const
	{
		int depth = 0;
		for (int i = open; i < count(); i = next(i))
		{
			if (m_scan.tokens[size_t(i)].style != ScanStyle::Operator)
				continue;
			const auto w = word(i);
			depth += w == "(" || w == "[" || w == "{" ? 1 : w == ")" || w == "]" || w == "}" ? -1 : 0;
			if (depth == 0)
				return i;
		}
		return -1;
	}

	// The end of a line, without its end-of-line characters.
	long endOfLine(int where) const
	{
		size_t pos = 0;
		for (int i = 0; i <= where && pos != std::string_view::npos; i++)
			pos = m_text.find('\n', i ? pos + 1 : pos);
		if (pos == std::string_view::npos)
			return long(m_text.size());
		return long(pos > 0 && m_text[pos - 1] == '\r' ? pos - 1 : pos);
	}

	QString lineText(int where) const
	{
		const long end = endOfLine(where);
		const size_t start = where == 0 ? 0 : size_t(endOfLine(where - 1));
		return QString::fromUtf8(m_text.data() + start, qsizetype(size_t(end) - start)).remove(QLatin1Char('\n')).remove(QLatin1Char('\r'));
	}

private:

	bool hasSetter(const ScanBlock &accessors) const
	{
		for (int i = 0; i < count(); i++)
			if (line(i) > accessors.line && line(i) < accessors.end_line && m_scan.tokens[size_t(i)].first && word(i) == "set"
			    && blockAt(BlockKind::Accessor, line(i)))
				return true;
		return false;
	}

	QVector<Field> fields(int klass, QString *unknown_base, std::set<int> &seen) const
	{
		QVector<Field> result;
		if (!seen.insert(klass).second)
			return result;
		auto add = [&result](const Field &f) {
			for (auto &known : result)
				if (known.name == f.name)
				{
					known = f; // declared again, for example with a default value
					return;
				}
			result.append(f);
		};

		QString base_name;
		if (const int base = baseOf(klass, &base_name); base >= 0)
			result = fields(base, unknown_base, seen);
		else if (base_name == QLatin1String("Error"))
			add({ QStringLiteral("message"), QStringLiteral("String"), true, true }); // the text that is displayed
		else if (!base_name.isEmpty() && base_name != QLatin1String("Object"))
			*unknown_base = base_name;

		for (auto &f : ownFields(klass))
			add(f);
		return result;
	}

public:

	QVector<Field> ownFields(int klass) const
	{
		QVector<Field> result;
		for (const auto *item : members(klass, OutlineKind::Field))
		{
			Field f;
			int i = tokenOf(*item);
			f.name = name(i);
			i = next(i);
			if (word(i) == "as" && line(i) == item->line)
			{
				i = next(i);
				f.type = name(i);
				i = next(i);
				while (word(i) == ".")
				{
					i = next(i);
					f.type += QLatin1Char('.') + name(i);
					i = next(i);
				}
			}
			const bool has_default = word(i) == "=" && line(i) <= lastLine(*item);
			const auto *accessors = blockAt(BlockKind::Field, item->line);
			f.needs_value = !has_default && !item->is_local && !accessors;
			f.settable = !item->is_local && (!accessors || hasSetter(*accessors));
			f.item = item;
			if (has_default)
			{
				const int first = next(i);
				int last = first;
				for (int k = first; k < count() && line(k) <= lastLine(*item); k = next(k))
				{
					if (accessors && line(k) > item->line)
						break;
					last = k;
				}
				if (last < count())
				{
					const auto &a = m_scan.tokens[size_t(first)], &b = m_scan.tokens[size_t(last)];
					f.default_value = QString::fromUtf8(m_text.data() + a.pos, qsizetype(b.pos + b.length - a.pos)).simplified();
				}
			}
			result.append(f);
		}
		return result;
	}

private:

	const TokenScan &m_scan;
	std::string_view m_text;
};

QString parameter(const Field &f)
{
	return f.type.isEmpty() ? f.name : f.name + QStringLiteral(" as ") + f.type;
}

QVector<Field> without_value(const QVector<Field> &fields)
{
	QVector<Field> result;
	for (auto &f : fields)
		if (f.needs_value)
			result.append(f);
	return result;
}

QString parameters(const QVector<Field> &fields)
{
	QStringList list;
	for (auto &f : fields)
		list << parameter(f);
	return list.join(QStringLiteral(", "));
}

// The value of a field without default value, which depends on its type (as in the interpreter: see initial_value() there).
QString initial_value(const QString &type)
{
	static const QHash<QString, QString> values = {
		{ QStringLiteral("Boolean"), QStringLiteral("false") }, { QStringLiteral("Integer"), QStringLiteral("0") },
		{ QStringLiteral("Float"), QStringLiteral("0.0") },     { QStringLiteral("Real"), QStringLiteral("0.0") },
		{ QStringLiteral("Number"), QStringLiteral("0.0") },    { QStringLiteral("String"), QStringLiteral("\"\"") },
		{ QStringLiteral("List"), QStringLiteral("[]") },       { QStringLiteral("Table"), QStringLiteral("{}") },
		{ QStringLiteral("Set"), QStringLiteral("Set()") },     { QStringLiteral("Array"), QStringLiteral("@[]") },
	};
	return values.value(type, QStringLiteral("null"));
}

} // namespace

QVector<const OutlineItem *> class_inits(const TokenScan &scan, std::string_view text, const OutlineItem &klass)
{
	QVector<const OutlineItem *> result;
	for (const auto *m : Reader(scan, text).members(int(&klass - scan.outline.data()), OutlineKind::Method))
		if (m->name == "init")
			result.append(m);
	return result;
}

QVector<NamedField> class_fields(const TokenScan &scan, std::string_view text, const OutlineItem &klass)
{
	const Reader reader(scan, text);
	QVector<NamedField> result;
	for (auto &f : reader.ownFields(int(&klass - scan.outline.data())))
	{
		const bool has_default = !f.default_value.isEmpty();
		// A class of the script can have the name of a basic type.
		const bool declared = !has_default && reader.classNamed(f.type.toStdString()) >= 0;
		const QString value = has_default ? f.default_value : declared ? QStringLiteral("null") : initial_value(f.type);
		result.append({ f.name, f.type, value, f.item, f.settable, has_default });
	}
	return result;
}

std::string class_base(const TokenScan &scan, std::string_view text, const OutlineItem &klass)
{
	QString name;
	Reader(scan, text).baseOf(int(&klass - scan.outline.data()), &name);
	return name.toStdString();
}

QString class_init_template(const TokenScan &scan, std::string_view text, int line)
{
	const Reader reader(scan, text);
	const int klass = reader.classAt(line);
	if (klass < 0 || scan.outline[size_t(klass)].line == line)
		return {};
	// In a method or in the accessors of a field.
	for (const auto &b : scan.blocks)
		if (b.kind != BlockKind::Class && b.line < line && line <= b.end_line)
			return {};
	for (const auto *m : reader.members(klass, OutlineKind::Method))
		if (m->name == "init" && m->line != line)
			return {};
	QString unknown_base;
	const auto fields = without_value(reader.fields(klass, &unknown_base));
	if (fields.isEmpty())
		return {};
	QString result = QStringLiteral("init(%1)").arg(parameters(fields));
	for (auto &f : fields)
		result += QStringLiteral("\n\tthis.%1 = %1").arg(f.name);
	return result + QStringLiteral("${}\nend");
}

ClassInit plan_class_init(const TokenScan &scan, std::string_view text, int line, const QString &unit)
{
	ClassInit result;
	const Reader reader(scan, text);
	const int klass = reader.classAt(line);
	if (klass < 0)
		return result;
	const auto &item = scan.outline[size_t(klass)];
	result.class_name = QString::fromStdString(item.name);
	auto fields = without_value(reader.fields(klass, &result.unknown_base));

	std::vector<const OutlineItem *> inits;
	for (const auto *m : reader.members(klass, OutlineKind::Method))
		if (m->name == "init")
			inits.push_back(m);
	if (fields.isEmpty() || inits.size() > 1)
	{
		result.status = fields.isEmpty() ? ClassInit::NoField : ClassInit::Several;
		return result;
	}
	const QString header = reader.lineText(item.line);
	QString space;
	for (int i = 0; i < header.size() && header[i].isSpace(); i++)
		space += header[i];
	space += unit; // that of the members of the class

	if (inits.empty())
	{
		// After the last field.
		const auto own = reader.members(klass, OutlineKind::Field);
		const int last = own.empty() ? item.line : reader.lastLine(*own.back());
		QString s = QStringLiteral("%1\n%2method init(%3)").arg(own.empty() ? QString() : QStringLiteral("\n"), space, parameters(fields));
		for (auto &f : fields)
		{
			s += QStringLiteral("\n%1%2this.%3 = %3").arg(space, unit, f.name);
			result.fields << f.name;
		}
		result.caret = int(s.size());
		s += QLatin1Char('\n') + space + QStringLiteral("end");
		// An empty line before the method that follows.
		if (last + 1 < int(scan.lines.size()) && last + 1 != item.end_line && !reader.lineText(last + 1).trimmed().isEmpty())
			s += QLatin1Char('\n');
		result.edits.append({ reader.endOfLine(last), s });
		result.status = ClassInit::Create;
		return result;
	}

	// The fields that the method does not set.
	const auto &init = *inits[0];
	const auto *block = reader.blockAt(BlockKind::Method, init.line);
	const int open = reader.next(reader.tokenOf(init)), close = reader.word(open) == "(" ? reader.closing(open) : -1;
	if (!block || !block->closed || close < 0 || block->end_line == item.end_line)
	{
		result.status = ClassInit::Unfinished;
		return result;
	}
	int end = -1; // the word that closes the method
	std::set<QString> set;
	for (int i = close; i < reader.count() && reader.line(i) <= block->end_line; i = reader.next(i))
	{
		if (reader.word(i) == "end")
			end = i;
		if (reader.word(i) == "this" && reader.word(i + 1) == "." && reader.word(i + 3) == "=")
			set.insert(reader.name(i + 2));
	}
	fields.removeIf([&set](const Field &f) { return set.count(f.name) > 0; });
	if (fields.isEmpty() || end < 0)
	{
		result.status = fields.isEmpty() ? ClassInit::Complete : ClassInit::Unfinished;
		return result;
	}

	// The parameters: the new ones come before the options, which must be the last ones, and before `rest...`.
	std::set<QString> known;
	int before = -1, start = reader.next(open), depth = 0;
	for (int i = start; i <= close; i = reader.next(i))
	{
		const auto w = reader.word(i);
		if (i == start)
			known.insert(reader.name(w == "ref" ? reader.next(i) : i));
		if (depth == 0 && before < 0 && (w == "=" || w == "..."))
			before = start;
		if (depth == 0 && w == ",")
			start = reader.next(i);
		if (scan.tokens[size_t(i)].style == ScanStyle::Operator)
			depth += w == "(" || w == "[" || w == "{" ? 1 : w == ")" || w == "]" || w == "}" ? -1 : 0;
	}
	QVector<Field> added;
	for (auto &f : fields)
	{
		result.fields << f.name;
		if (!known.count(f.name))
			added.append(f);
	}
	if (!added.isEmpty())
	{
		const bool alone = reader.next(open) == close;
		if (before >= 0)
			result.edits.append({ long(scan.tokens[size_t(before)].pos), parameters(added) + QStringLiteral(", ") });
		else
			result.edits.append({ long(scan.tokens[size_t(close)].pos), (alone ? QString() : QStringLiteral(", ")) + parameters(added) });
	}

	// The values, at the end of the method.
	QString s;
	for (auto &f : fields)
		s += QStringLiteral("\n%1%2this.%3 = %3").arg(space, unit, f.name);
	const auto &t = scan.tokens[size_t(end)];
	if (t.first)
	{
		result.caret = int(s.size());
		result.edits.append({ reader.endOfLine(t.line - 1), s });
	}
	else
	{
		result.caret = int(s.size());
		result.edits.append({ long(t.pos), s + QLatin1Char('\n') + space });
	}
	result.status = ClassInit::Extend;
	return result;
}

} // namespace phonometrica
