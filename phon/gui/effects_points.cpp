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
 * Purpose: See header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <tuple>
#include <phon/statistics/predict.hpp>
#include <phon/gui/eda_logistic.hpp>
#include <phon/gui/effects_points.hpp>

namespace phonometrica {

static QString qstr(const String &s) { return QString::fromUtf8(s.data(), (int) s.size()); }

static bool is_binary(const stats::Model &m) { return m.family == "binomial"; }

static bool has_offset(const stats::Model &m) { return stats::Formula::parse(m.formula).has_offset(); }

QStringList EffectsPoints::groupingFactors(const stats::Model &m)
{
	QStringList names;
	auto add = [&](const String &name) {
		if (!name.empty() && !names.contains(qstr(name))) names << qstr(name);
	};
	for (intptr_t g = 0; g < m.random_effects.size(); g++) add(m.random_effects[g].group_name);
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		auto key = stats::smooth_term_key(m.smooth_terms[i]);
		if (key.is_random()) add(key.factor_smooth ? key.factor : key.variable);
	}
	return names;
}

QString EffectsPoints::unavailable(const stats::Model &m, EffectsData kind)
{
	if (kind == EffectsData::None) return QString();
	if (m.nobs == 0 || (intptr_t) m.source_rows.size() != m.nobs || m.y.size() != m.nobs || m.residuals.size() != m.nobs)
		return tr("The observations of this model were not saved (it was fitted by an earlier version): refit the model.");
	const bool offset = has_offset(m);
	if (offset && m.offset.size() != m.nobs)
		return tr("The values of the offset of this model were not saved (it was fitted by an earlier version): refit the model.");
	switch (kind)
	{
	case EffectsData::PartialResiduals:
		if (!(m.family == "gaussian" || m.family == "student"))
			return tr("Partial residuals are only available for Gaussian and Student t models, whose residuals have the unit of the response.");
		break;
	case EffectsData::Means:
		if (groupingFactors(m).isEmpty()) return tr("The model has no grouping factor over which to average the observations.");
		[[fallthrough]];
	case EffectsData::Observations:
		// Zeros and ones cannot be converted to another offset.
		if (offset && is_binary(m)) return tr("The observations of a binary model with an offset cannot be compared with its predictions.");
		break;
	case EffectsData::None:
		break;
	}
	return QString();
}

void EffectsPoints::setFocal(const String &name, bool numeric, const Array<String> &levels)
{
	m_focal = name;
	m_numeric = numeric;
	m_focal_levels = levels;
}

void EffectsPoints::setCurves(const String &name, const Array<String> &levels, bool grouping_factor)
{
	m_curve_name = name;
	m_curve_levels = levels;
	m_curves_grouped = grouping_factor;
}

// The distance between two curves with a categorical focal; levels are at a distance of 1.
static double curve_gap(size_t count)
{
	return count > 1 ? std::min(0.3, 0.75 / double(count - 1)) : 0.0;
}

double EffectsPoints::dodge(size_t curve) const
{
	const size_t count = size_t(m_curve_levels.size());
	if (m_numeric || count <= 1) return 0.0;
	return curve_gap(count) * (double(curve) - double(count - 1) / 2);
}

std::vector<int> EffectsPoints::groupingIndex(const String &name, std::vector<QString> &names) const
{
	const size_t n = size_t(m_model.nobs);
	for (intptr_t g = 0; g < m_model.random_effects.size(); g++)
	{
		auto &group = m_model.random_effects[g];
		if (group.group_name != name || group.indices.size() != n) continue;
		for (intptr_t l = 0; l < group.level_names.size(); l++) names.push_back(qstr(group.level_names[l]));
		return std::vector<int>(group.indices.begin(), group.indices.end());
	}
	const intptr_t col = m_data.find_column(name);
	if (col < 0) throw error("Column \"%\" was not found in the data", name);
	std::map<QString, int> seen;
	std::vector<int> index;
	for (size_t i = 0; i < n; i++)
	{
		auto [it, added] = seen.emplace(qstr(m_data.get_cell(row(i), col)), int(names.size()));
		if (added) names.push_back(it->first);
		index.push_back(it->second);
	}
	return index;
}

std::vector<double> EffectsPoints::responses() const
{
	const size_t n = size_t(m_model.nobs);
	std::vector<double> y(n);
	for (size_t i = 0; i < n; i++) y[i] = m_model.y[(intptr_t) i];
	if (!has_offset(m_model)) return y;

	// The curves are drawn at the mean offset: each response is converted to it, on the scale of the linear predictor.
	const double reference = stats::offset_reference_value(m_model);
	for (size_t i = 0; i < n; i++)
	{
		const double shift = reference - m_model.offset[(intptr_t) i];
		if (m_model.link == "log") y[i] *= std::exp(shift);
		else if (m_model.link == "logit") y[i] = 1 / (1 + std::exp(-(std::log(y[i] / (1 - y[i])) + shift)));
		else y[i] += shift;
	}
	return y;
}

std::vector<PlotWidget::EffectsPoints> EffectsPoints::compute(EffectsData kind, const QString &unit, const Predictions &predict)
{
	using Kind = PlotWidget::EffectsPoints::Kind;
	const size_t ncurve = std::max<size_t>(1, size_t(m_curve_levels.size()));
	std::vector<PlotWidget::EffectsPoints> result(ncurve);
	m_description.clear();
	if (kind == EffectsData::None) return result;

	const size_t n = size_t(m_model.nobs);
	for (intptr_t r : m_model.source_rows)
		if (r < 0 || r >= m_data.row_count()) throw error("The data have fewer rows than when the model was fitted: refit the model");

	// The position of each observation: a value of the focal, or a level (NaN: not in the plot).
	const intptr_t focal_col = m_data.find_column(m_focal);
	if (focal_col < 0) throw error("Column \"%\" was not found in the data", m_focal);
	std::vector<double> x(n, std::nan(""));
	for (size_t i = 0; i < n; i++)
	{
		if (m_numeric) x[i] = m_data.get_number(row(i), focal_col);
		else
		{
			const String level = m_data.get_cell(row(i), focal_col);
			for (intptr_t l = 0; l < m_focal_levels.size(); l++)
				if (m_focal_levels[l] == level) { x[i] = double(l); break; }
		}
	}

	// Its curve, or -1.
	std::vector<int> curve(n, 0);
	if (!m_curve_levels.empty())
	{
		std::map<QString, int> position;
		for (intptr_t l = 0; l < m_curve_levels.size(); l++) position[qstr(m_curve_levels[l])] = int(l);
		auto find = [&](const QString &level) { auto it = position.find(level); return it == position.end() ? -1 : it->second; };
		if (m_curves_grouped)
		{
			std::vector<QString> names;
			const auto index = groupingIndex(m_curve_name, names);
			for (size_t i = 0; i < n; i++) curve[i] = find(names[size_t(index[i])]);
		}
		else
		{
			const intptr_t col = m_data.find_column(m_curve_name);
			if (col < 0) throw error("Column \"%\" was not found in the data", m_curve_name);
			for (size_t i = 0; i < n; i++) curve[i] = find(qstr(m_data.get_cell(row(i), col)));
		}
	}
	for (size_t i = 0; i < n; i++)
		if (curve[i] < 0) x[i] = std::nan("");

	// Points of a level are spread sideways, without reaching those of the next curve.
	const double spread = ncurve > 1 ? 0.35 * curve_gap(ncurve) : 0.2;
	auto place = [&](double position, size_t c, uint64_t key) {
		return m_numeric ? position : position + dodge(c) + spread * eda::jitter(key);
	};

	if (kind == EffectsData::PartialResiduals)
	{
		// Predictions at the values of the data, or if there are too many of them, on a grid fine enough to interpolate.
		std::vector<double> grid;
		for (double v : x) if (std::isfinite(v)) grid.push_back(v);
		std::sort(grid.begin(), grid.end());
		grid.erase(std::unique(grid.begin(), grid.end()), grid.end());
		if (!m_numeric)
		{
			grid.resize(size_t(m_focal_levels.size()));
			std::iota(grid.begin(), grid.end(), 0.0);
		}
		constexpr size_t max_grid = 500;
		if (grid.size() > max_grid)
		{
			const double lo = grid.front(), step = (grid.back() - lo) / double(max_grid - 1);
			grid.resize(max_grid);
			for (size_t k = 0; k < max_grid; k++) grid[k] = lo + step * double(k);
		}
		if (grid.empty()) return result;
		const auto fits = predict(grid);
		for (size_t i = 0; i < n; i++)
		{
			if (!std::isfinite(x[i])) continue;
			const auto &fit = fits.at(size_t(curve[i]));
			const size_t k = std::min(size_t(std::lower_bound(grid.begin(), grid.end(), x[i]) - grid.begin()), grid.size() - 1);
			double value = fit.at(k);
			if (k > 0 && x[i] < grid[k])
			{
				const double t = (x[i] - grid[k - 1]) / (grid[k] - grid[k - 1]);
				value = fit[k - 1] + t * (fit[k] - fit[k - 1]);
			}
			auto &points = result[size_t(curve[i])];
			points.x.push_back(place(x[i], size_t(curve[i]), uint64_t(row(i))));
			points.y.push_back(value + m_model.residuals[(intptr_t) i]);
			points.source_rows.push_back(row(i));
		}
		m_description = tr("Points: partial residuals");
		return result;
	}

	const auto y = responses();
	const QString at_offset = has_offset(m_model) ? tr(" at the mean offset") : QString();
	if (kind == EffectsData::Observations && !is_binary(m_model))
	{
		for (size_t i = 0; i < n; i++)
		{
			if (!std::isfinite(x[i])) continue;
			auto &points = result[size_t(curve[i])];
			points.x.push_back(place(x[i], size_t(curve[i]), uint64_t(row(i))));
			points.y.push_back(y[i]);
			points.source_rows.push_back(row(i));
		}
		m_description = tr("Points: observations") + at_offset;
		return result;
	}

	// Statistics at each level of the focal, or at each of its values or in bins.
	eda::NumericBins bins;
	int count = int(m_focal_levels.size());
	std::vector<int> index(n, -1);
	if (m_numeric)
	{
		bins = eda::numeric_bins(x, 0);
		index = bins.index;
		count = bins.count();
	}
	else
	{
		for (size_t i = 0; i < n; i++)
			if (std::isfinite(x[i])) index[i] = int(x[i]);
	}
	const QString in_bins = bins.binned ? tr(" in %1 bins").arg(count) : QString();

	if (kind == EffectsData::Observations)
	{
		eda::ProportionInput pr;
		pr.category = index;
		pr.category_count = count;
		pr.group = curve;
		pr.group_count = int(ncurve);
		pr.y = y;
		const auto cells = eda::compute_proportions(pr).cells[0];
		eda::UnitMeans positions(count);
		for (size_t i = 0; i < n; i++)
			if (index[i] >= 0) positions.add(0, curve[i], 0, index[i], x[i]);
		for (size_t c = 0; c < ncurve; c++)
		{
			auto &points = result[c];
			points.kind = Kind::Statistics;
			points.hollow = true;
			const auto mean = positions.tracks(0, int(c));
			// Beside the prediction, whose interval would hide that of the proportion.
			const double aside = m_numeric ? 0.0 : ncurve > 1 ? 0.35 * curve_gap(ncurve) : 0.12;
			for (size_t k = 0; k < size_t(count); k++)
			{
				if (cells[c][k].n == 0) continue;
				points.x.push_back(mean[0].y[k] + dodge(c) + aside);
				points.y.push_back(cells[c][k].p);
				points.lower.push_back(cells[c][k].lower);
				points.upper.push_back(cells[c][k].upper);
			}
		}
		m_description = tr("Hollow points: observed proportions%1, 95% Wilson intervals").arg(in_bins);
		return result;
	}

	// Means of the levels of a grouping factor.
	std::vector<QString> names;
	const auto units = groupingIndex(String(unit.toUtf8().constData()), names);
	eda::UnitMeans means(count), positions(count);
	std::vector<bool> drawn(names.size(), false);
	for (size_t i = 0; i < n; i++)
	{
		if (index[i] < 0) continue;
		means.add(0, curve[i], units[i], index[i], y[i]);
		positions.add(0, curve[i], units[i], index[i], x[i]);
		drawn[size_t(units[i])] = true;
	}
	for (size_t c = 0; c < ncurve; c++)
	{
		auto &points = result[c];
		points.kind = Kind::Units;
		const auto values = means.tracks(0, int(c)), at = positions.tracks(0, int(c));
		for (size_t t = 0; t < values.size(); t++)
		{
			QString label = QStringLiteral("%1: %2").arg(unit, names[size_t(values[t].unit)]);
			if (!m_curve_levels.empty() && qstr(m_curve_name) != unit)
				label += QStringLiteral("\n%1: %2").arg(qstr(m_curve_name), qstr(m_curve_levels[(intptr_t) c]));
			for (size_t k = 0; k < size_t(count); k++)
			{
				if (std::isnan(values[t].y[k])) continue;
				points.x.push_back(place(at[t].y[k], c, uint64_t(values[t].unit)));
				points.y.push_back(values[t].y[k]);
				points.labels.push_back(label);
			}
		}
	}
	const auto ndrawn = std::count(drawn.begin(), drawn.end(), true);
	m_description = (is_binary(m_model) ? tr("Points: proportions of %1 levels of %2") : tr("Points: means of %1 levels of %2"))
	                    .arg(ndrawn).arg(unit) + in_bins + at_offset;
	return result;
}

} // namespace phonometrica
