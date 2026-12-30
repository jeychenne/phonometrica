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
 * Created: 30/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <limits>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <phon/application/data_table.hpp>
#include <phon/gui/level_order_dialog.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static QString cellText(const DataTable &data, intptr_t row, intptr_t column)
{
	const String cell = data.get_cell(row, column);
	return QString::fromUtf8(cell.data(), (int) cell.size());
}

LevelOrderDialog::LevelOrderDialog(std::vector<Variable> variables, const LevelOrders &orders, const DataTable *data,
                                   const QString &y, QWidget *parent) :
	QDialog(parent), m_variables(std::move(variables)), m_initial(orders), m_orders(orders), m_data(data), m_y(y)
{
	setWindowTitle(tr("Order of the levels"));

	m_variable_combo = new QComboBox;
	m_variable_combo->setObjectName(QStringLiteral("variable"));
	for (auto &v : m_variables) m_variable_combo->addItem(v.name);
	connect(m_variable_combo, &QComboBox::currentIndexChanged, this, [this]() { showLevels(); });

	m_list = new QListWidget;
	m_list->setObjectName(QStringLiteral("levels"));
	m_list->setDragDropMode(QAbstractItemView::InternalMove);
	m_list->setDefaultDropAction(Qt::MoveAction);
	m_list->setSelectionMode(QAbstractItemView::SingleSelection);
	m_list->setToolTip(tr("Drag the levels to change their order"));
	connect(m_list->model(), &QAbstractItemModel::rowsMoved, this, [this]() { storeLevels(); });
	connect(m_list, &QListWidget::currentRowChanged, this, [this]() { updateButtons(); });

	m_up_button = new QPushButton(Theme::icon(QStringLiteral(":/icons/arrow-up.svg")), tr("Up"));
	m_up_button->setObjectName(QStringLiteral("up"));
	m_up_button->setAutoDefault(false);
	connect(m_up_button, &QPushButton::clicked, this, [this]() { move(-1); });
	m_down_button = new QPushButton(Theme::icon(QStringLiteral(":/icons/arrow-down.svg")), tr("Down"));
	m_down_button->setObjectName(QStringLiteral("down"));
	m_down_button->setAutoDefault(false);
	connect(m_down_button, &QPushButton::clicked, this, [this]() { move(1); });

	auto *sort_button = new QPushButton(tr("Sort"));
	sort_button->setAutoDefault(false);
	auto *menu = new QMenu(sort_button);
	menu->setToolTipsVisible(true);
	auto *default_action = menu->addAction(tr("Default order"), this, [this]() {
		m_orders.remove(current().name);
		showLevels();
		emit ordersChanged(m_orders);
	});
	default_action->setObjectName(QStringLiteral("default"));
	default_action->setToolTip(tr("Order of the data in the Explore tab; reference level, then alphabetical order in the Effects tab"));
	menu->addSeparator();
	menu->addAction(tr("Alphabetical"), this, [this]() {
		auto levels = shownLevels();
		sortLevels(levels);
		setLevels(levels);
	})->setObjectName(QStringLiteral("alphabetical"));
	menu->addAction(tr("Number of observations"), this, [this]() { sortByCount(); })->setObjectName(QStringLiteral("count"));
	auto *median_action = menu->addAction(m_y.isEmpty() ? tr("Median of Y") : tr("Median of %1").arg(m_y), this,
	                                      [this]() { sortByMedian(); });
	median_action->setObjectName(QStringLiteral("median"));
	median_action->setEnabled(!m_y.isEmpty());
	menu->addSeparator();
	menu->addAction(tr("Reverse"), this, [this]() {
		auto levels = shownLevels();
		std::reverse(levels.begin(), levels.end());
		setLevels(levels);
	})->setObjectName(QStringLiteral("reverse"));
	sort_button->setMenu(menu);

	auto *form = new QFormLayout;
	form->addRow(tr("Variable:"), m_variable_combo);

	auto *tools = new QVBoxLayout;
	tools->addWidget(m_up_button);
	tools->addWidget(m_down_button);
	tools->addWidget(sort_button);
	tools->addStretch();
	auto *levels = new QHBoxLayout;
	levels->addWidget(m_list, 1);
	levels->addLayout(tools);

	auto *note = new QLabel(tr("The plots of the analysis share this order. It does not change the models."));
	note->setWordWrap(true);
	Theme::setTone(note, TextTone::Hint);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	auto *layout = new QVBoxLayout(this);
	layout->addLayout(form);
	layout->addLayout(levels, 1);
	layout->addWidget(note);
	layout->addWidget(buttons);
	resize(360, 420);
	showLevels();
}

QStringList LevelOrderDialog::levelsOf(const DataTable &data, const QString &column)
{
	QStringList levels;
	const intptr_t col = data.find_column(String(column.toUtf8().constData()));
	if (col < 0) return levels;
	QSet<QString> seen;
	for (intptr_t r = 0; r < data.row_count(); r++)
	{
		const QString level = cellText(data, r, col);
		if (level.isEmpty() || seen.contains(level)) continue;
		seen.insert(level);
		levels << level;
	}
	return levels;
}

void LevelOrderDialog::reject()
{
	if (m_orders != m_initial)
	{
		m_orders = m_initial;
		emit ordersChanged(m_orders);
	}
	QDialog::reject();
}

const LevelOrderDialog::Variable &LevelOrderDialog::current() const
{
	return m_variables[size_t(std::max(m_variable_combo->currentIndex(), 0))];
}

void LevelOrderDialog::showLevels()
{
	QSignalBlocker blocker(m_list);
	m_list->clear();
	if (!m_variables.empty())
	{
		const auto &v = current();
		for (auto &level : arrangeLevels(m_orders, v.name, { v.levels.begin(), v.levels.end() })) m_list->addItem(level);
		m_list->setCurrentRow(0);
	}
	updateButtons();
}

QStringList LevelOrderDialog::shownLevels() const
{
	QStringList levels;
	for (int i = 0; i < m_list->count(); i++) levels << m_list->item(i)->text();
	return levels;
}

void LevelOrderDialog::storeLevels()
{
	auto levels = shownLevels();
	// Levels that the data does not have at the moment keep a place, after the others.
	const QSet<QString> shown(levels.begin(), levels.end());
	for (auto &level : m_orders.value(current().name))
		if (!shown.contains(level)) levels << level;
	m_orders[current().name] = levels;
	updateButtons();
	emit ordersChanged(m_orders);
}

void LevelOrderDialog::setLevels(const QStringList &levels)
{
	{
		QSignalBlocker blocker(m_list);
		m_list->clear();
		m_list->addItems(levels);
		m_list->setCurrentRow(0);
	}
	storeLevels();
}

void LevelOrderDialog::move(int offset)
{
	const int row = m_list->currentRow(), target = row + offset;
	if (row < 0 || target < 0 || target >= m_list->count()) return;
	{
		QSignalBlocker blocker(m_list);
		auto *item = m_list->takeItem(row);
		m_list->insertItem(target, item);
		m_list->setCurrentRow(target);
	}
	storeLevels();
}

void LevelOrderDialog::sortByCount()
{
	const intptr_t col = m_data ? m_data->find_column(String(current().name.toUtf8().constData())) : -1;
	if (col < 0) return;
	QMap<QString, int> counts;
	for (intptr_t r = 0; r < m_data->row_count(); r++) counts[cellText(*m_data, r, col)]++;
	auto levels = shownLevels();
	std::stable_sort(levels.begin(), levels.end(), [&](const QString &a, const QString &b) { return counts.value(a) > counts.value(b); });
	setLevels(levels);
}

void LevelOrderDialog::sortByMedian()
{
	const intptr_t col = m_data ? m_data->find_column(String(current().name.toUtf8().constData())) : -1;
	const intptr_t y_col = m_data ? m_data->find_column(String(m_y.toUtf8().constData())) : -1;
	if (col < 0 || y_col < 0) return;
	QMap<QString, std::vector<double>> values;
	for (intptr_t r = 0; r < m_data->row_count(); r++)
	{
		const double y = m_data->get_number(r, y_col);
		if (std::isfinite(y)) values[cellText(*m_data, r, col)].push_back(y);
	}
	QMap<QString, double> medians;
	for (auto it = values.begin(); it != values.end(); ++it)
	{
		auto &v = it.value();
		std::sort(v.begin(), v.end());
		const size_t n = v.size();
		medians[it.key()] = (n % 2 == 1) ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
	}
	// Levels without a value come last.
	const double none = std::numeric_limits<double>::infinity();
	auto levels = shownLevels();
	std::stable_sort(levels.begin(), levels.end(), [&](const QString &a, const QString &b) {
		return medians.value(a, none) < medians.value(b, none);
	});
	setLevels(levels);
}

void LevelOrderDialog::updateButtons()
{
	const int row = m_list->currentRow();
	m_up_button->setEnabled(row > 0);
	m_down_button->setEnabled(row >= 0 && row + 1 < m_list->count());
}

} // namespace phonometrica
