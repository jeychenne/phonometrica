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
#include <QRegularExpression>
#include <phon/gui/script_comment.hpp>

namespace phonometrica {

QVector<ScriptParameter> script_parameters(const QString &declaration)
{
	QVector<ScriptParameter> result;
	if (!declaration.startsWith(QLatin1Char('(')))
		return result;

	// The texts between the commas, and the place of `=` in each.
	int depth = 0, start = 1, equals = -1;
	QChar quote;
	auto add = [&](int end) {
		QString text = declaration.mid(start, (equals < 0 ? end : equals) - start).trimmed();
		if (text.startsWith(QLatin1String("ref ")))
			text = text.mid(4).trimmed();
		if (!text.isEmpty())
		{
			ScriptParameter p;
			const auto as = text.indexOf(QLatin1String(" as "));
			p.name = text.left(as).trimmed();
			if (as >= 0)
				p.type = text.mid(as + 4).trimmed();
			if (equals >= 0)
				p.default_value = declaration.mid(equals + 1, end - equals - 1).trimmed();
			result.append(p);
		}
		start = end + 1;
		equals = -1;
	};
	for (int i = 0; i < declaration.size(); i++)
	{
		const QChar c = declaration[i];
		if (!quote.isNull())
		{
			if (c == QLatin1Char('\\'))
				i++;
			else if (c == quote)
				quote = QChar();
		}
		else if (c == QLatin1Char('"') || c == QLatin1Char('\''))
			quote = c;
		else if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{'))
			depth++;
		else if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}'))
		{
			if (--depth == 0)
			{
				add(i);
				break;
			}
		}
		else if (depth == 1 && c == QLatin1Char(','))
			add(i);
		else if (depth == 1 && c == QLatin1Char('=') && equals < 0)
			equals = i;
	}
	return result;
}

QString ScriptComment::parameter(const QString &name) const
{
	for (const auto &p : parameters)
		if (p.first == name)
			return p.second;
	return {};
}

QStringList linesOfCommentAbove(const TokenScan &scan, std::string_view text, const std::vector<size_t> &lines, int line)
{
	QStringList result;
	auto blank = [](std::string_view s) { return s.find_first_not_of(" \t\r\n") == std::string_view::npos; };
	auto it = std::partition_point(scan.tokens.begin(), scan.tokens.end(), [line](const ScanToken &t) { return t.line < line; });
	// The start of the line below the comment.
	int below = line;
	while (it != scan.tokens.begin() && below > 0 && below < (int) lines.size())
	{
		const ScanToken &t = *--it;
		const std::string_view comment = text.substr(size_t(t.pos), size_t(t.length));
		if (t.style != ScanStyle::Comment || comment.substr(0, 2) == "##")
			break;
		// It is alone on its lines, and ends on the previous one.
		const size_t end = size_t(t.pos + t.length);
		if (end < lines[size_t(below) - 1] || end >= lines[size_t(below)] || !blank(text.substr(end, lines[size_t(below)] - end))
		    || !blank(text.substr(lines[size_t(t.line)], size_t(t.pos) - lines[size_t(t.line)])))
			break;
		if (comment.substr(0, 2) == "#*")
		{
			if (!result.isEmpty())
				break; // another comment
			std::string_view inside = comment.substr(2);
			if (inside.size() >= 2 && inside.substr(inside.size() - 2) == "*#")
				inside.remove_suffix(2);
			for (const QString &s : QString::fromUtf8(inside.data(), (qsizetype) inside.size()).split(QLatin1Char('\n')))
				result << s.trimmed();
			break;
		}
		result.prepend(QString::fromUtf8(comment.data() + 1, (qsizetype) comment.size() - 1).trimmed());
		below = t.line;
	}
	return result;
}

ScriptComment readComment(const QStringList &lines, const QVector<ScriptParameter> &parameters)
{
	// Lines of signs, as decoration.
	static const QRegularExpression RULE(QStringLiteral("^[-=*_~]{3,}$"));
	static const QRegularExpression ITEM(QStringLiteral("^- +(?:`(\\w+)`|(\\w+)) ?: *(.*)$"), QRegularExpression::UseUnicodePropertiesOption);
	static const QRegularExpression TITLE(QStringLiteral("^(?:parameters|arguments|options) ?:?$"), QRegularExpression::CaseInsensitiveOption);

	QStringList blocks;
	bool open = false;
	for (const QString &s : lines)
	{
		if (s.isEmpty() || RULE.match(s).hasMatch())
			open = false;
		else if (!open || s.startsWith(QLatin1String("- ")))
		{
			blocks << s;
			open = true;
		}
		else
			blocks.last() += QLatin1Char(' ') + s;
	}

	ScriptComment result;
	QStringList description;
	for (const QString &block : blocks)
	{
		if (const auto match = ITEM.match(block); match.hasMatch())
		{
			const QString name = match.captured(1) + match.captured(2);
			if (std::any_of(parameters.begin(), parameters.end(), [&name](const auto &p) { return p.name == name; }))
			{
				// The title of the list is not needed anymore.
				if (!description.isEmpty() && TITLE.match(description.last()).hasMatch())
					description.removeLast();
				if (result.parameter(name).isEmpty())
					result.parameters.append({ name, match.captured(3) });
				continue;
			}
		}
		description << block;
	}
	result.description = description.join(QLatin1Char('\n'));
	return result;
}

} // namespace phonometrica
