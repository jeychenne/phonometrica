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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: building blocks shared by the views' toolbars: labelled menu buttons (Edit, Display...), text toggles        *
 * (Filter), the primary button (Analyze), the count chip and gaps. Their look comes from the stylesheet. See SPEC-ui- *
 * theme.md, section 7.4.                                                                                              *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_TOOLBAR_KIT_HPP
#define PHONOMETRICA_TOOLBAR_KIT_HPP

#include <QString>

class QAction;
class QLabel;
class QMenu;
class QToolBar;
class QToolButton;

namespace phonometrica {

struct ToolbarKit
{
	// Height of every view's toolbar (SPEC-ui-theme.md, §8).
	static constexpr int ViewToolbarHeight = 52;

	// Common setup of a view's main toolbar: fixed height, icon size, not movable. Groups of buttons are separated
	// with addGap(), not with separators.
	static void setupViewToolbar(QToolBar *toolbar);

	// Fixed space between two groups of buttons.
	static void addGap(QToolBar *toolbar, int width = 10);

	// Space that pushes what follows to the right edge.
	static void addSpacer(QToolBar *toolbar);

	// Button with an icon, a label and a drop-down menu.
	static QToolButton *addMenuButton(QToolBar *toolbar, const QString &icon, const QString &text,
	                                  const QString &tooltip, QMenu *menu);

	// Show a (checkable) action as a button with its label, e.g. Filter.
	static QToolButton *addTextToggle(QToolBar *toolbar, QAction *action);

	// Show an action as the toolbar's main command: accent background, icon and label.
	static QToolButton *addPrimary(QToolBar *toolbar, QAction *action, const QString &icon, QAction *before = nullptr);

	// Turn a label into a rounded "chip" (e.g. "148 of 412 rows") and insert it before `before` (or at the end).
	static void addChip(QToolBar *toolbar, QLabel *label, QAction *before = nullptr);

	// Give a label the look of a chip, to place it in a layout (the concordance view's strip).
	static void styleChip(QLabel *label);
};

} // namespace phonometrica

#endif // PHONOMETRICA_TOOLBAR_KIT_HPP
