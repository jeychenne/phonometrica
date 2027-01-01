// Phonometrica — dialog for computing distance metrics (z-score, modified z-score, etc.) on a numeric column with
// optional group-by, and optionally auto-creating a filter rule on the result.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_OUTLIER_DIALOG_HPP
#define PHONOMETRICA_OUTLIER_DIALOG_HPP

#include <QDialog>
#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <phon/statistics/column_metrics.hpp>
#include <phon/gui/checkable_combo_box.hpp>

class QPushButton;
class QStackedWidget;

namespace phonometrica {

class OutlierDialog final : public QDialog
{
	Q_OBJECT

public:

	/// @param numericColumns   Display names of numeric columns (for the column combo).
	/// @param numericIndices   Corresponding 0-based column indices in the dataset.
	/// @param textColumns      Display names of text/factor columns (for group-by combo).
	/// @param textIndices      Corresponding 0-based column indices in the dataset.
	OutlierDialog(const QStringList &numericColumns, const QVector<int> &numericIndices,
	              const QStringList &textColumns, const QVector<int> &textIndices,
	              QWidget *parent = nullptr);

	// Results (valid after accept).
	int selectedColumn() const;                  // 0-based dataset column (univariate)
	QVector<int> selectedColumns() const;        // 0-based dataset columns (multivariate)
	stats::ColumnMetric selectedMetric() const;
	QVector<int> groupByColumns() const;         // 0-based dataset columns (empty = no grouping)
	QString columnName() const;                  // name for the new column
	bool addFilter() const;                      // whether to auto-add a filter rule
	double filterThreshold() const;              // threshold value

private slots:

	void onColumnChanged(int index);
	void onMetricChanged(int index);

private:

	void setupUi(const QStringList &numericColumns, const QStringList &textColumns);
	void updateColumnName();

	QComboBox *m_column_combo = nullptr;
	CheckableComboBox *m_multi_column_combo = nullptr;
	QStackedWidget *m_column_stack = nullptr;
	QComboBox *m_metric_combo = nullptr;
	CheckableComboBox *m_group_combo = nullptr;
	QLineEdit *m_name_edit = nullptr;
	QPushButton *m_ok_button = nullptr;
	QCheckBox *m_filter_check = nullptr;
	QDoubleSpinBox *m_threshold_spin = nullptr;

	QStringList m_numeric_names;
	QStringList m_text_names;
	QVector<int> m_numeric_indices;
	QVector<int> m_text_indices;
};

} // namespace phonometrica

#endif // PHONOMETRICA_OUTLIER_DIALOG_HPP
