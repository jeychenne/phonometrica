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
 * Purpose: lets the user choose the order in which plots show the levels of categorical variables, by dragging or     *
 *          sorting them. Every change is shown in the plots at once (ordersChanged); canceling restores the orders that*
 *          the plots had.                                                                                             *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_LEVEL_ORDER_DIALOG_HPP
#define PHONOMETRICA_LEVEL_ORDER_DIALOG_HPP

#include <vector>
#include <QDialog>
#include <phon/gui/level_order.hpp>

class QComboBox;
class QListWidget;
class QPushButton;

namespace phonometrica {

class DataTable;

class LevelOrderDialog final : public QDialog
{
	Q_OBJECT

public:

	// A categorical variable, with its levels in the default order of the plot.
	struct Variable
	{
		QString name;
		QStringList levels;
	};

	// The number of observations and the median of Y for each level are read from the data. `y` is the name of a numeric
	// column, or empty if there is none.
	LevelOrderDialog(std::vector<Variable> variables, const LevelOrders &orders, const DataTable *data, const QString &y,
	                 QWidget *parent = nullptr);

	const LevelOrders &orders() const { return m_orders; }

	// The non-empty values of a column, in the order of the data.
	static QStringList levelsOf(const DataTable &data, const QString &column);

	void reject() override;

signals:

	void ordersChanged(const LevelOrders &orders);

private:

	const Variable &current() const;
	void showLevels();                       // of the current variable
	void setLevels(const QStringList &levels);
	QStringList shownLevels() const;
	void storeLevels();                      // those of the list, as the order of the current variable
	void move(int offset);
	void sortByCount();
	void sortByMedian();
	void updateButtons();

	std::vector<Variable> m_variables;
	LevelOrders m_initial, m_orders;
	const DataTable *m_data;
	QString m_y;
	QComboBox *m_variable_combo = nullptr;
	QListWidget *m_list = nullptr;
	QPushButton *m_up_button = nullptr, *m_down_button = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_LEVEL_ORDER_DIALOG_HPP
