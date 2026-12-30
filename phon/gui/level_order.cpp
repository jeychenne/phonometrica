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
#include <QCollator>
#include <phon/gui/level_order.hpp>

namespace phonometrica {

std::vector<size_t> levelPositions(const QStringList &order, const std::vector<QString> &levels)
{
	QMap<QString, qsizetype> rank;
	for (auto &level : order)
		if (!rank.contains(level)) rank[level] = rank.size();
	std::vector<size_t> positions(levels.size());
	for (size_t i = 0; i < positions.size(); i++) positions[i] = i;
	std::stable_sort(positions.begin(), positions.end(), [&](size_t a, size_t b) {
		return rank.value(levels[a], order.size()) < rank.value(levels[b], order.size());
	});
	return positions;
}

std::vector<QString> arrangeLevels(const LevelOrders &orders, const QString &variable, const std::vector<QString> &levels)
{
	auto it = orders.find(variable);
	return (it == orders.end()) ? levels : permuted(levels, levelPositions(*it, levels));
}

void sortLevels(QStringList &levels)
{
	QCollator collator;
	collator.setNumericMode(true);
	std::stable_sort(levels.begin(), levels.end(), [&](const QString &a, const QString &b) {
		const int c = collator.compare(a, b);
		return c != 0 ? c < 0 : a < b;   // symbols that the language of the system does not tell apart
	});
}

LevelOrders restrictedTo(const LevelOrders &orders, const QStringList &variables)
{
	LevelOrders result;
	for (auto it = orders.begin(); it != orders.end(); ++it)
		if (variables.contains(it.key())) result[it.key()] = it.value();
	return result;
}

LevelOrders fromAnalysis(const Analysis::LevelOrders &orders)
{
	auto qstr = [](const String &s) { return QString::fromUtf8(s.data(), (int) s.size()); };
	LevelOrders result;
	for (auto &[variable, levels] : orders)
		for (auto &level : levels) result[qstr(variable)] << qstr(level);
	return result;
}

Analysis::LevelOrders toAnalysis(const LevelOrders &orders)
{
	Analysis::LevelOrders result;
	for (auto it = orders.begin(); it != orders.end(); ++it)
	{
		Array<String> levels;
		for (auto &level : it.value()) levels.append(String(level.toUtf8().constData()));
		if (!levels.empty()) result[String(it.key().toUtf8().constData())] = std::move(levels);
	}
	return result;
}

} // namespace phonometrica
