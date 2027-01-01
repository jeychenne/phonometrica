// Phonometrica — title bar for dock widgets: the dock's name in small capitals, optional extra widgets (buttons, tabs)
// and a button that hides the panel.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Dragging and double-clicking still move or float the dock.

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
