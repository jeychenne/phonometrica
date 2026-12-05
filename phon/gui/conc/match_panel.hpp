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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: The match of the current row of a concordance, in the inspector: its target, context, file and times,      *
 *          its measurements, and buttons to play it, open it in its annotation and bookmark it.                       *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_MATCH_PANEL_HPP
#define PHONOMETRICA_MATCH_PANEL_HPP

#include <QList>
#include <QMetaObject>
#include <QPointer>
#include <QWidget>

class QGridLayout;
class QLabel;
class QPushButton;
class QTimer;

namespace phonometrica {

class ConcordanceView;

class MatchPanel final : public QWidget
{
	Q_OBJECT

public:

	explicit MatchPanel(QWidget *parent = nullptr);

	// Follow this concordance view (nullptr: hidden).
	void setView(ConcordanceView *view);

private:

	void refresh();

	QPointer<ConcordanceView> m_view;
	QList<QMetaObject::Connection> m_connections;
	QTimer *m_timer = nullptr;

	QLabel *m_heading = nullptr;
	QLabel *m_glyph = nullptr;
	QLabel *m_target = nullptr;
	QLabel *m_file = nullptr;      // elided to the panel's width
	QLabel *m_where = nullptr;     // times, then layer
	QLabel *m_context = nullptr;
	QLabel *m_other_targets = nullptr;
	QWidget *m_values_box = nullptr;
	QGridLayout *m_values = nullptr;
	QPushButton *m_play = nullptr;
	QPushButton *m_open = nullptr;
	QPushButton *m_bookmark = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_MATCH_PANEL_HPP
