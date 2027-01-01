// Phonometrica — summary of a column of a data table (dataset, concordance) for the inspector: its type, unit and
// origin, descriptive statistics and a histogram for numbers, the frequency of each level for text.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_COLUMN_SUMMARY_HPP
#define PHONOMETRICA_COLUMN_SUMMARY_HPP

#include <QList>
#include <QMetaObject>
#include <QPointer>
#include <QWidget>

class QLabel;
class QTableView;
class QTimer;

namespace phonometrica {

class HistogramWidget;
class LevelBarsWidget;
class TypeBadge;

// The current column of a table view, summarized over the rows it shows (so a filter applies): it follows the
// current cell, the selection and the data. With several rows selected, the selection is summarized too.
class ColumnSummary final : public QWidget
{
	Q_OBJECT

public:

	explicit ColumnSummary(QWidget *parent = nullptr);

	// Follow this table view (nullptr: nothing to show).
	void setTable(QTableView *table);

private:

	// Summarize again after a short pause (edits and selections come in bursts).
	void schedule();

	void refresh();

	QPointer<QTableView> m_table;
	QList<QMetaObject::Connection> m_connections;
	QTimer *m_timer = nullptr;

	QLabel *m_empty = nullptr;
	QWidget *m_content = nullptr;

	TypeBadge *m_badge = nullptr;
	QLabel *m_name = nullptr;
	QLabel *m_subtitle = nullptr;
	QLabel *m_origin = nullptr;

	QLabel *m_count = nullptr;
	QLabel *m_missing = nullptr;

	// Numbers.
	QWidget *m_numeric = nullptr;
	QLabel *m_mean = nullptr;
	QLabel *m_sd = nullptr;
	QLabel *m_min = nullptr;
	QLabel *m_median = nullptr;
	QLabel *m_max = nullptr;
	HistogramWidget *m_histogram = nullptr;

	// Text.
	QWidget *m_text = nullptr;
	QLabel *m_levels_title = nullptr;
	LevelBarsWidget *m_levels = nullptr;
	QLabel *m_more_levels = nullptr;

	// Selected rows.
	QWidget *m_selection = nullptr;
	QLabel *m_selection_title = nullptr;
	QLabel *m_selection_keys[3] = {};
	QLabel *m_selection_values[3] = {};
};

} // namespace phonometrica

#endif // PHONOMETRICA_COLUMN_SUMMARY_HPP
