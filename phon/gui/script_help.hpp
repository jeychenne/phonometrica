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
 * Purpose: description of a name of a script in the interface: the card under the outline, and the tooltips.          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_HELP_HPP
#define PHONOMETRICA_SCRIPT_HELP_HPP

#include <QTextBrowser>
#include <phon/gui/script_completion.hpp>

namespace phonometrica {

// Turns a description into HTML, with the parts between grave accents in the font of the code.
QString markCode(const QString &text);

// The paragraphs and the lists of a description (see ScriptComment), with `suffix` (HTML) after the last one and `bottom`
// pixels below it.
QString descriptionHtml(const QString &text, int bottom, const QString &suffix = QString());

// The text of a tooltip: the signature and the description, without the options.
QString helpToolTip(const NameHelp &help);

class ScriptHelpCard final : public QTextBrowser
{
	Q_OBJECT

public:

	explicit ScriptHelpCard(QWidget *parent = nullptr);

	// An empty description leaves the card as it is, so that the last function can still be read while its arguments are
	// written.
	void setHelp(const NameHelp &help);

	const NameHelp &help() const { return m_help; }

private:

	void updateText();

	NameHelp m_help;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_HELP_HPP
