// Phonometrica — the match of the current row of a concordance, in the inspector: its target, context, file and times,
// its measurements, and buttons to play it, open it in its annotation and bookmark it.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
