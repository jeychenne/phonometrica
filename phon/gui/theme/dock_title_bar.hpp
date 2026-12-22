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
 * Purpose: title bar for dock widgets: the dock's name in small capitals, optional extra widgets (buttons, tabs) and  *
 * a button that hides the panel. Dragging and double-clicking still move or float the dock.                           *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_DOCK_TITLE_BAR_HPP
#define PHONOMETRICA_DOCK_TITLE_BAR_HPP

#include <QWidget>

class QDockWidget;
class QHBoxLayout;
class QLabel;

namespace phonometrica {

class DockTitleBar final : public QWidget
{
	Q_OBJECT

public:

	// With `show_title` false, the name is hidden and the bar holds only the widgets added to it (e.g. tabs).
	explicit DockTitleBar(QDockWidget *dock, bool show_title = true);

	// Add a widget between the title and the close button.
	void addWidget(QWidget *widget, int stretch = 0);

	void addStretch();

	// QDockWidget places its content below the height given by these hints, whatever the actual height of the bar.
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

private:

	static constexpr int HEIGHT = 38;

	QHBoxLayout *m_layout;

	QLabel *m_label;

	int m_insert_pos;
};

} // namespace phonometrica

#endif // PHONOMETRICA_DOCK_TITLE_BAR_HPP
