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
 * Purpose: Widget to display time information between the toolbar and the plots in sound and annotation views.        *
 *          Shows the current viewport boundaries (left/right) and selection times in a contrasting colour.             *
 *          Clicking the widget clears the current selection, except over a time-span selection when a sound can be    *
 *          played: the band is then a play button (darker on hover, with a play or stop icon), as in Praat.           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TIME_AXIS_WIDGET_HPP
#define PHONOMETRICA_TIME_AXIS_WIDGET_HPP

#include <QWidget>
#include <phon/gui/time_model.hpp>

namespace phonometrica {

class TimeAxisWidget final : public QWidget
{
	Q_OBJECT

public:

	TimeAxisWidget(TimeModel *model, QWidget *parent = nullptr);

	// Whether the selection can be played. Without a sound, the selection band is not a play button.
	void setPlayable(bool value);

	// Whether the selection is being played: hovering the band then offers to stop it rather than to play it.
	void setPlayingSelection(bool value);

	// Whether the pointer is over the selection band and a click there plays (or stops) the selection.
	bool isOverSelectionBand() const { return m_over_band; }

signals:

	// A left click on the selection band (when it is playable): play the selection, or stop playing it.
	void selectionBandClicked();

protected:

	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;

private slots:

	void onViewportChanged(double start, double end);
	void onSelectionChanged(double t1, double t2);
	void onSelectionCleared();
	void onCursorChanged(double time);
	void onCursorCleared();

private:

	double timeToX(double t) const;

	// Visible part of the time-span selection, or an empty rectangle if there is none in the window.
	QRectF selectionBand() const;

	// Whether a pointer at x is over a playable selection band.
	bool bandContains(double x) const;

	// Recompute whether the pointer is over the band (the pointer or the selection moved), and update the cursor and
	// the tooltip accordingly.
	void updateHover();

	TimeModel *m_model;

	// Pointer position while it is over the widget, or a negative value.
	double m_pointer_x = -1;

	bool m_over_band = false;
	bool m_playable = false;
	bool m_playing_selection = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TIME_AXIS_WIDGET_HPP
