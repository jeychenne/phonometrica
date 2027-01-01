// Phonometrica — the order in which plots show the levels of categorical variables.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// An order is a list of levels chosen by the user; levels that are not in the list keep their default order, after the
// others.

#ifndef PHONOMETRICA_GUI_LEVEL_ORDER_HPP
#define PHONOMETRICA_GUI_LEVEL_ORDER_HPP

#include <vector>
#include <QMap>
#include <QString>
#include <QStringList>
#include <phon/application/analysis.hpp>

namespace phonometrica {

// The order chosen for each variable. A variable that is not in the map has the default order.
using LevelOrders = QMap<QString, QStringList>;

// The positions of `levels` in the order in which they are shown: the levels listed in `order` first, then the others
// as they are. Listed levels that are not in `levels` are ignored.
std::vector<size_t> levelPositions(const QStringList &order, const std::vector<QString> &levels);

// The elements of `items` at these positions.
template<class V>
V permuted(const V &items, const std::vector<size_t> &positions)
{
	V result;
	for (size_t i : positions) result.push_back(items[i]);
	return result;
}

// The levels in the order chosen for the variable.
std::vector<QString> arrangeLevels(const LevelOrders &orders, const QString &variable, const std::vector<QString> &levels);

// Sort levels alphabetically, with numbers in numerical order (s2 before s10).
void sortLevels(QStringList &levels);

// The orders without those of variables that are not in the list.
LevelOrders restrictedTo(const LevelOrders &orders, const QStringList &variables);

// Conversion from and to the orders saved in an analysis.
LevelOrders fromAnalysis(const Analysis::LevelOrders &orders);
Analysis::LevelOrders toAnalysis(const LevelOrders &orders);

} // namespace phonometrica

#endif // PHONOMETRICA_GUI_LEVEL_ORDER_HPP
