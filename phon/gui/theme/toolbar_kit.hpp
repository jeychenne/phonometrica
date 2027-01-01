// Phonometrica — building blocks shared by the views' toolbars: labelled menu buttons (Edit, Display...), text toggles
// (Filter), the primary button (Analyze), the count chip and gaps.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Their look comes from the stylesheet. See README.md in this folder, section 7.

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
	// Height of every view's toolbar (README.md in this folder, section 8).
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

	// Give a label the look of a rounded "chip" (e.g. "148 of 412 rows"), as in the strip above a data table.
	static void styleChip(QLabel *label);
};

} // namespace phonometrica

#endif // PHONOMETRICA_TOOLBAR_KIT_HPP
