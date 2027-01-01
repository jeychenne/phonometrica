// Phonometrica — implementation of level_order.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
