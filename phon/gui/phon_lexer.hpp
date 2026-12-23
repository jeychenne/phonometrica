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

#ifndef PHONOMETRICA_PHON_LEXER_HPP
#define PHONOMETRICA_PHON_LEXER_HPP

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <Qsci/qscilexercustom.h>
#include <phon/engine/language/token_scan.hpp>

namespace phonometrica {

// Colours a script from its token scan, which splits the text by the rules of the compiler: the words of the language are
// not listed here.
class PhonLexer final : public QsciLexerCustom
{
	Q_OBJECT

public:

	// The styles are those of the scan (see ScanStyle), one for the names of classes, and one for `nan` and `inf`.
	enum Style
	{
		Default = static_cast<int>(ScanStyle::Default),
		Comment = static_cast<int>(ScanStyle::Comment),
		Section = static_cast<int>(ScanStyle::Section),
		Keyword = static_cast<int>(ScanStyle::Keyword),
		Identifier = static_cast<int>(ScanStyle::Identifier),
		Number = static_cast<int>(ScanStyle::Number),
		String = static_cast<int>(ScanStyle::String),
		Escape = static_cast<int>(ScanStyle::Escape),
		Interpolation = static_cast<int>(ScanStyle::Interpolation),
		Operator = static_cast<int>(ScanStyle::Operator),
		Type,
		SpecialNumber,
		StyleCount
	};

	// `source` gives the text and the scan of the current document, up to date.
	using Source = std::function<const TokenScan &(std::string_view &text)>;

	explicit PhonLexer(Source source, QObject *parent = nullptr);

	const char *language() const override { return "Phonometrica"; }

	QString description(int style) const override;

	void styleText(int start, int end) override;

	QStringList autoCompletionWordSeparators() const override { return { QStringLiteral(".") }; }

	// Only the brackets of the code are matched, not those in strings and comments.
	int braceStyle() const override { return Operator; }

	// Set the text, background and syntax colours from the active theme.
	void applyTheme();

	// Take note of the classes that the script declares. Returns true if they have changed: names that are already
	// coloured must then be coloured again.
	bool setDeclaredClasses(const TokenScan &scan);

private:

	bool isType(std::string_view name);

	Source m_source;

	std::unordered_set<std::string> m_declared;

	// Whether a name is that of a class of the engine or of the application, among the names met so far.
	std::unordered_map<std::string, bool> m_known;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PHON_LEXER_HPP
