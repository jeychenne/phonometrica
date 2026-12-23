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
 * Created: 22/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Syntax colours of the script editor, taken from the token scan of the script (see token_scan.hpp).         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <iterator>
#include <phon/engine/object/class.hpp>
#include <phon/gui/phon_lexer.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

PhonLexer::PhonLexer(Source source, QObject *parent) :
	QsciLexerCustom(parent), m_source(std::move(source))
{
	applyTheme();

	// Note: fonts are set by ScriptEditor::setupEditor() after the lexer is attached.
}

QString PhonLexer::description(int style) const
{
	switch (style)
	{
		case Default:       return tr("Default");
		case Comment:       return tr("Comment");
		case Section:       return tr("Section title");
		case Keyword:       return tr("Keyword");
		case Identifier:    return tr("Name");
		case Number:        return tr("Number");
		case String:        return tr("String");
		case Escape:        return tr("Escape sequence");
		case Interpolation: return tr("Braces of an expression in a string");
		case Operator:      return tr("Operator");
		case Type:          return tr("Class");
		case SpecialNumber: return tr("Special number (nan, inf)");
		default:            return {};
	}
}

void PhonLexer::applyTheme()
{
	const QColor text = Theme::color(ThemeRole::Text);
	const QColor paper = Theme::color(ThemeRole::Surface);
	setDefaultColor(text);
	setDefaultPaper(paper);
	for (int style = 0; style < StyleCount; style++)
	{
		setColor(text, style);
		setPaper(paper, style);
	}

	setColor(Theme::color(ThemeRole::SyntaxKeyword), Keyword);
	setColor(Theme::color(ThemeRole::SyntaxType), Type);
	setColor(Theme::color(ThemeRole::SyntaxString), String);
	setColor(Theme::color(ThemeRole::SyntaxNumber), Escape);
	setColor(Theme::color(ThemeRole::SyntaxKeyword), Interpolation);
	setColor(Theme::color(ThemeRole::SyntaxNumber), Number);
	setColor(Theme::color(ThemeRole::SyntaxSpecialNumber), SpecialNumber);
	setColor(Theme::color(ThemeRole::SyntaxComment), Comment);
	setColor(Theme::color(ThemeRole::SyntaxComment), Section);
}

bool PhonLexer::setDeclaredClasses(const TokenScan &scan)
{
	std::unordered_set<std::string> names;
	for (const auto &item : scan.outline)
		if (item.kind == OutlineKind::Class)
			names.insert(item.name);
	if (names == m_declared)
		return false;
	m_declared = std::move(names);
	return true;
}

bool PhonLexer::isType(std::string_view name)
{
	// The `phon` table is a module of the application, and is coloured like its classes.
	std::string key(name);
	if (key == "phon" || m_declared.count(key))
		return true;
	// Classes begin with a capital letter, so other names are not looked up.
	if (key.empty() || key[0] < 'A' || key[0] > 'Z')
		return false;
	auto [it, inserted] = m_known.try_emplace(std::move(key), false);
	if (inserted)
		it->second = find_class(it->first.c_str()) != nullptr;
	return it->second;
}

void PhonLexer::styleText(int start, int end)
{
	std::string_view text;
	const TokenScan &scan = m_source(text);
	end = std::min(end, (int) text.size());
	if (start >= end)
		return;

	auto token = std::partition_point(scan.tokens.begin(), scan.tokens.end(),
	                                  [start](const ScanToken &t) { return t.pos + t.length <= start; });
	startStyling(start);
	int pos = start;
	for (; token != scan.tokens.end() && token->pos < end; ++token)
	{
		int from = std::max(pos, (int) token->pos);
		int to = std::min(end, (int) (token->pos + token->length));
		if (from > pos)
			setStyling(from - pos, Default);
		int style = static_cast<int>(token->style);
		if (token->style == ScanStyle::Identifier)
		{
			const std::string_view name = text.substr(size_t(token->pos), size_t(token->length));
			if (isType(name))
				style = Type;
			else if ((name == "nan" || name == "inf") && !(token != scan.tokens.begin() && std::prev(token)->id == Lexeme::Dot))
				style = SpecialNumber; // unless it is a field
		}
		setStyling(to - from, style);
		pos = to;
	}
	if (pos < end)
		setStyling(end - pos, Default);
}

} // namespace phonometrica
