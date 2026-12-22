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
 * Purpose: list of the names that can be written at the caret, with the description of the current one, for the       *
 * script editor and the console. It never takes the focus: the editor sends it the keys (see handleKey).              *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_COMPLETION_POPUP_HPP
#define PHONOMETRICA_COMPLETION_POPUP_HPP

#include <QFrame>
#include <phon/gui/script_completion.hpp>

class QKeyEvent;
class QLabel;
class QListView;

namespace phonometrica {

class CompletionModel;

class CompletionPopup final : public QFrame
{
	Q_OBJECT

public:

	explicit CompletionPopup(QWidget *editor);

	// Show the names under a line of text, or above it if there is no room. `line` is the rectangle of the line in global
	// coordinates, and its left edge that of the word. The popup is hidden if there is nothing to show.
	void showItems(const Completion &completion, const QRect &line);

	// The keys that move in the list, accept a name or close the popup. The others are for the editor.
	bool handleKey(QKeyEvent *e);

	const Completion &completion() const { return m_completion; }

	int count() const { return (int) m_completion.items.size(); }

	const CompletionItem *current() const;

	void setCurrent(int row);

	// True if the popup is above the line.
	bool isAbove() const { return m_above; }

signals:

	void accepted(const phonometrica::CompletionItem &item);

private:

	void updateDescription();

	Completion m_completion;
	CompletionModel *m_model = nullptr;
	QListView *m_list = nullptr;
	QLabel *m_description = nullptr;
	bool m_moved = false; // the user has chosen a name with the arrow keys
	bool m_above = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_COMPLETION_POPUP_HPP
