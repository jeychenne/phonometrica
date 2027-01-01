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
 * Created: 03/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <QComboBox>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <phon/gui/transform_dialog.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/statistics/formula_engine.hpp>
#include <phon/application/dataset.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static QString formatValue(double value)
{
	return std::isnan(value) ? QStringLiteral("NaN") : QString::number(value, 'g', 6);
}

TransformDialog::TransformDialog(const QStringList &column_names, const QVector<QVector<double>> &samples,
                                 const QList<int> &bound, QWidget *parent) :
	QDialog(parent), m_column_names(column_names), m_samples(samples), m_bound(bound)
{
	if (m_bound.isEmpty() && !m_column_names.isEmpty()) m_bound.append(0);
	while (m_bound.size() > FormulaEngine::max_columns) m_bound.removeLast();
	for (auto &s : m_samples) m_sample_count = std::max(m_sample_count, int(s.size()));

	if (m_bound.size() == 1)
		setWindowTitle(tr("Transform \"%1\"").arg(m_column_names.value(m_bound.first())));
	else
		setWindowTitle(tr("Formula column"));
	setMinimumWidth(480);

	auto *layout = new QVBoxLayout(this);

	// ── Columns bound to the variables ─────────────────
	layout->addWidget(new QLabel(tr("Columns:")));
	m_binding_grid = new QGridLayout;
	m_binding_grid->setColumnStretch(1, 1);
	layout->addLayout(m_binding_grid);

	auto *add_row = new QHBoxLayout;
	m_add_button = new QPushButton(Theme::icon(":/icons/circle-plus.svg"), tr("Add column"));
	m_add_button->setToolTip(tr("Use one more column in the formula (up to %1)").arg(FormulaEngine::max_columns));
	add_row->addWidget(m_add_button);
	add_row->addStretch(1);
	layout->addLayout(add_row);

	connect(m_add_button, &QPushButton::clicked, this, [this]() {
		if (m_bound.size() >= FormulaEngine::max_columns) return;
		// The first column that is not used yet, or else the first one.
		int next = 0;
		for (int c = 0; c < m_column_names.size(); c++)
		{
			if (!m_bound.contains(c)) { next = c; break; }
		}
		m_bound.append(next);
		rebuildBindings();
	});

	// ── Formula input ──────────────────────────────────
	auto *formula_row = new QHBoxLayout;
	formula_row->addWidget(new QLabel(tr("Formula:")));
	m_formula_edit = new QLineEdit;
	formula_row->addWidget(m_formula_edit);
	layout->addLayout(formula_row);

	// ── Help text ──────────────────────────────────────
	m_variables_label = new QLabel;
	m_variables_label->setWordWrap(true);
	Theme::setTone(m_variables_label, TextTone::Hint);
	layout->addWidget(m_variables_label);

	auto *help = new QLabel(tr(
		"<small>"
		"Constants: <b>pi</b>, <b>e</b> &nbsp; "
		"Operators: + - * / ^<br>"
		"Math: log, log10, log2, sqrt, abs, exp, pow, round, floor, ceil<br>"
		"Several values: min, max, mean, sum, hypot &nbsp; (e.g. <i>mean(x, y, z)</i>)<br>"
		"Scales: bark, erb, mel, st &nbsp; "
		"(<i>st(x)</i> uses ref=100 Hz; <i>st(x, ref)</i> for custom)"
		"</small>"));
	help->setWordWrap(true);
	Theme::setTone(help, TextTone::Hint);
	layout->addWidget(help);

	// ── Error label ────────────────────────────────────
	m_error_label = new QLabel;
	Theme::setTone(m_error_label, TextTone::Error);
	{
		QFont bold = m_error_label->font();
		bold.setBold(true);
		m_error_label->setFont(bold);
	}
	m_error_label->hide();
	layout->addWidget(m_error_label);

	m_unused_label = new QLabel;
	m_unused_label->setWordWrap(true);
	Theme::setTone(m_unused_label, TextTone::Warning);
	m_unused_label->hide();
	layout->addWidget(m_unused_label);

	// ── Column name ────────────────────────────────────
	auto *name_row = new QHBoxLayout;
	name_row->addWidget(new QLabel(tr("New column name:")));
	m_name_edit = new QLineEdit;
	name_row->addWidget(m_name_edit);
	layout->addLayout(name_row);

	// ── Preview table ──────────────────────────────────
	layout->addWidget(new QLabel(tr("Preview:")));
	m_preview = new QTableWidget(m_sample_count, 2, this);
	m_preview->horizontalHeader()->setStretchLastSection(true);
	m_preview->verticalHeader()->hide();
	m_preview->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_preview->setMaximumHeight(230);
	layout->addWidget(m_preview);

	// ── Buttons ────────────────────────────────────────
	m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Help);
	m_buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
	connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_buttons, &QDialogButtonBox::helpRequested, this, [this]() {
		HelpBrowser::showPage(QStringLiteral("transform"), this);
	});
	layout->addWidget(m_buttons);

	// ── Connections ────────────────────────────────────
	connect(m_formula_edit, &QLineEdit::textChanged, this, &TransformDialog::updatePreview);

	// Stop auto-naming once the user manually edits the name.
	connect(m_name_edit, &QLineEdit::textEdited, this, [this]() {
		m_auto_name = false;
	});

	rebuildBindings();
	m_formula_edit->setFocus();
}

QString TransformDialog::variableName(int k) const
{
	// x, y, z for up to three columns, x1 ... x9 beyond (x, y, z are still accepted then).
	if (m_bound.size() <= 3) return QString(QChar('x' + k));
	return QStringLiteral("x%1").arg(k + 1);
}

void TransformDialog::rebuildBindings()
{
	// Remove the rows of the previous layout.
	while (auto *item = m_binding_grid->takeAt(0))
	{
		if (auto *w = item->widget())
		{
			w->hide();
			w->deleteLater();
		}
		delete item;
	}

	const int n = int(m_bound.size());
	for (int k = 0; k < n; k++)
	{
		auto *label = new QLabel(QStringLiteral("<b>%1</b> =").arg(variableName(k)));
		auto *combo = new QComboBox;
		combo->addItems(m_column_names);
		combo->setCurrentIndex(m_bound[k]);
		connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, k](int index) {
			if (k < m_bound.size() && index >= 0)
			{
				m_bound[k] = index;
				rebuildPreview();
			}
		});
		m_binding_grid->addWidget(label, k, 0);
		m_binding_grid->addWidget(combo, k, 1);

		if (n > 1)
		{
			auto *remove = new QToolButton;
			remove->setIcon(Theme::icon(":/icons/x.svg"));
			remove->setToolTip(tr("Remove this column from the formula"));
			remove->setAutoRaise(true);
			connect(remove, &QToolButton::clicked, this, [this, k]() {
				if (k < m_bound.size() && m_bound.size() > 1)
				{
					m_bound.removeAt(k);
					rebuildBindings();
				}
			});
			m_binding_grid->addWidget(remove, k, 2);
		}
	}

	m_add_button->setEnabled(n < FormulaEngine::max_columns);

	QStringList names;
	for (int k = 0; k < n; k++) names << QStringLiteral("<b>%1</b>").arg(variableName(k));
	QString text = (n == 1) ? tr("Variable: %1").arg(names.first()) : tr("Variables: %1").arg(names.join(QStringLiteral(", ")));
	if (n > 3) text += tr(" (x, y, z also stand for x1, x2, x3)");
	m_variables_label->setText(QStringLiteral("<small>%1</small>").arg(text));

	if (n == 1)
		m_formula_edit->setPlaceholderText(tr("e.g. log(x), bark(x), x/1000, st(x, 200)"));
	else if (n == 2)
		m_formula_edit->setPlaceholderText(tr("e.g. y - x, x / y, bark(y) - bark(x)"));
	else
		m_formula_edit->setPlaceholderText(tr("e.g. mean(%1), %2 - %3").arg(
			n == 3 ? QStringLiteral("x, y, z") : QStringLiteral("x1, x2, x3, x4"), variableName(1), variableName(0)));

	rebuildPreview();
}

void TransformDialog::rebuildPreview()
{
	const int n = int(m_bound.size());
	m_preview->clear();
	m_preview->setRowCount(m_sample_count);
	m_preview->setColumnCount(n + 1);

	QStringList headers;
	for (int k = 0; k < n; k++)
		headers << QStringLiteral("%1 (%2)").arg(variableName(k), m_column_names.value(m_bound[k]));
	headers << tr("Result");
	m_preview->setHorizontalHeaderLabels(headers);
	for (int k = 0; k < n; k++)
		m_preview->horizontalHeader()->setSectionResizeMode(k, QHeaderView::ResizeToContents);

	for (int i = 0; i < m_sample_count; i++)
	{
		for (int k = 0; k < n; k++)
		{
			auto &col = m_samples[m_bound[k]];
			m_preview->setItem(i, k, new QTableWidgetItem(i < col.size() ? formatValue(col[i]) : QString()));
		}
		m_preview->setItem(i, n, new QTableWidgetItem(QStringLiteral("—")));
	}

	updatePreview();
}

void TransformDialog::updatePreview()
{
	const int n = int(m_bound.size());
	auto formula_text = m_formula_edit->text().trimmed();

	auto clearResults = [this, n]() {
		for (int i = 0; i < m_sample_count; i++)
			m_preview->item(i, n)->setText(QStringLiteral("—"));
		m_unused_label->hide();
		m_buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
	};

	if (formula_text.isEmpty())
	{
		m_error_label->hide();
		clearResults();
		if (m_auto_name) m_name_edit->clear();
		return;
	}

	auto err = FormulaEngine::validate_columns(formula_text.toStdString(), n);
	if (!err.empty())
	{
		m_error_label->setText(QString::fromStdString(err));
		m_error_label->show();
		clearResults();
		return;
	}

	m_error_label->hide();

	FormulaEngine engine;
	engine.parse_columns(formula_text.toStdString(), n);

	std::vector<double> values(static_cast<size_t>(n));
	for (int i = 0; i < m_sample_count; i++)
	{
		bool missing = false;
		for (int k = 0; k < n; k++)
		{
			auto &col = m_samples[m_bound[k]];
			values[size_t(k)] = i < col.size() ? col[i] : std::nan("");
			missing = missing || std::isnan(values[size_t(k)]);
		}
		m_preview->item(i, n)->setText(formatValue(missing ? std::nan("") : engine.evaluate(values)));
	}

	// Columns bound to a variable that the formula does not read.
	auto used = engine.used_columns();
	QStringList unused;
	for (int k = 0; k < n; k++)
	{
		if (std::find(used.begin(), used.end(), k) == used.end())
			unused << QStringLiteral("%1 (%2)").arg(variableName(k), m_column_names.value(m_bound[k]));
	}
	if (unused.isEmpty())
		m_unused_label->hide();
	else
	{
		m_unused_label->setText(tr("Not used in the formula: %1").arg(unused.join(QStringLiteral(", "))));
		m_unused_label->show();
	}

	// Auto-generate the column name: the formula with the column names in place of the variables.
	if (m_auto_name)
	{
		std::vector<std::string> names;
		for (int k = 0; k < n; k++) names.push_back(m_column_names.value(m_bound[k]).toStdString());
		m_name_edit->setText(QString::fromStdString(
			FormulaEngine::substitute_columns(formula_text.toStdString(), names, false)));
	}

	m_buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
}

QString TransformDialog::formula() const
{
	return m_formula_edit->text().trimmed();
}

QString TransformDialog::newColumnName() const
{
	return m_name_edit->text().trimmed();
}

// Whether a column can be used in a formula. The columns of a concordance have no type: their first cells are examined.
static bool isNumericColumn(const DataTable &table, intptr_t j)
{
	if (auto *ds = dynamic_cast<const Dataset *>(&table))
		return ds->is_numeric(j);

	const intptr_t limit = std::min(table.row_count(), (intptr_t) 20);
	bool found_any = false;
	for (intptr_t i = 0; i < limit; i++)
	{
		auto cell = table.get_cell(i, j);
		if (cell.empty() || cell == "nan") continue;
		found_any = true;
		bool ok;
		cell.to_float(&ok);
		if (!ok) return false;
	}
	return found_any;
}

std::optional<FormulaColumnResult> addFormulaColumn(DataTable &table, const QList<int> &initial, QWidget *parent)
{
	QStringList names;
	QVector<int> indices;
	QVector<QVector<double>> samples;
	const intptr_t sample_count = std::min(table.row_count(), (intptr_t) 8);

	for (intptr_t j = 0; j < table.column_count(); j++)
	{
		if (!initial.contains(int(j)) && !isNumericColumn(table, j)) continue;
		auto h = table.get_header(j);
		names << QString::fromUtf8(h.data(), (int) h.size());
		indices << int(j);
		// Values as stored (get_number()), not rounded to the display precision.
		QVector<double> values;
		for (intptr_t i = 0; i < sample_count; i++)
			values.append(table.get_number(i, j));
		samples.append(values);
	}

	if (names.isEmpty())
	{
		QMessageBox::information(parent, TransformDialog::tr("Information"),
		                         TransformDialog::tr("No numeric columns available."));
		return std::nullopt;
	}

	QList<int> bound;
	for (int c : initial)
	{
		int k = int(indices.indexOf(c));
		if (k >= 0) bound << k;
	}

	TransformDialog dlg(names, samples, bound, parent);
	if (dlg.exec() != QDialog::Accepted || dlg.newColumnName().isEmpty()) return std::nullopt;

	try
	{
		Array<intptr_t> columns;
		for (int k : dlg.boundColumns())
			columns.append(indices[k]);
		return compute_formula_column(table, String(dlg.formula().toUtf8().constData()), columns,
		                              String(dlg.newColumnName().toUtf8().constData()));
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(parent, TransformDialog::tr("Error"), QString::fromUtf8(e.what()));
		return std::nullopt;
	}
}

void reportMissingResults(const FormulaColumnResult &result, QWidget *parent)
{
	if (result.nan_count > 0)
	{
		QMessageBox::information(parent, TransformDialog::tr("Transform"),
			TransformDialog::tr("%1 value(s) produced NaN (non-positive input, division by zero, etc.).")
				.arg(result.nan_count));
	}
}

} // namespace phonometrica
