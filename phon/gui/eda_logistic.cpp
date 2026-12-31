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
#include <cstddef>
#include <map>

#include <boost/math/distributions/normal.hpp>

#include <phon/gui/eda_logistic.hpp>

namespace phonometrica::eda {

NumericBins numeric_bins(const std::vector<double> &x, int bins)
{
	NumericBins result;
	std::map<double, int> counts;
	int total = 0;
	for (double v : x)
	{
		if (!std::isfinite(v)) continue;
		counts[v]++;
		total++;
	}
	result.binned = bins > 0 || int(counts.size()) > BIN_MAX_VALUES;
	if (bins <= 0) bins = BIN_DEFAULT_COUNT;

	// The bin of a value depends on the middle rank of its observations.
	std::map<double, int> bin_of;
	int before = 0, last = -1;
	for (auto &[v, n] : counts)
	{
		const int wanted = result.binned ? int((2 * std::ptrdiff_t(before) + n) * bins / (2 * std::ptrdiff_t(total))) : result.count();
		if (result.from.empty() || wanted != last)
		{
			result.from.push_back(v);
			result.to.push_back(v);
			last = wanted;
		}
		result.to.back() = v;
		bin_of[v] = result.count() - 1;
		before += n;
	}
	result.index.reserve(x.size());
	for (double v : x) result.index.push_back(std::isfinite(v) ? bin_of[v] : -1);
	return result;
}

static double inverse_logit(double eta) { return 1.0 / (1.0 + std::exp(-eta)); }

// log(1 + exp(v)), without overflow.
static double log1p_exp(double v) { return v > 0 ? v + std::log1p(std::exp(-v)) : std::log1p(std::exp(v)); }

LogisticCurve fit_logistic(const std::vector<double> &x, const std::vector<bool> &success, double level, int grid_size)
{
	LogisticCurve curve;
	curve.n = int(x.size());
	if (x.empty()) return curve;

	constexpr double inf = std::numeric_limits<double>::infinity();
	double lo[2] = { inf, inf }, hi[2] = { -inf, -inf };   // the range of x for the failures and the successes
	double mean = 0;
	for (size_t i = 0; i < x.size(); i++)
	{
		lo[success[i]] = std::min(lo[success[i]], x[i]);
		hi[success[i]] = std::max(hi[success[i]], x[i]);
		mean += x[i];
	}
	mean /= double(x.size());
	const double x_min = std::min(lo[0], lo[1]), x_max = std::max(hi[0], hi[1]);
	if (hi[0] < lo[0] || hi[1] < lo[1]) { curve.status = LogisticCurve::Status::OneOutcome; return curve; }
	if (x_max <= x_min) { curve.status = LogisticCurve::Status::Constant; return curve; }
	// The estimate is finite if and only if the two ranges have more than one point in common, whatever the direction.
	if (hi[0] <= lo[1] || hi[1] <= lo[0]) { curve.status = LogisticCurve::Status::Separated; return curve; }

	// Newton's method with x centered, and divided by its range.
	const double scale = x_max - x_min;
	auto loglik = [&](double a, double b) {
		double sum = 0;
		for (size_t i = 0; i < x.size(); i++)
		{
			const double eta = a + b * (x[i] - mean) / scale;
			sum -= log1p_exp(success[i] ? -eta : eta);
		}
		return sum;
	};
	double a = 0, b = 0, value = loglik(a, b);
	double i00 = 0, i01 = 0, i11 = 0;   // information matrix
	for (int iteration = 0; iteration < 100; iteration++)
	{
		double g0 = 0, g1 = 0;
		i00 = i01 = i11 = 0;
		for (size_t i = 0; i < x.size(); i++)
		{
			const double z = (x[i] - mean) / scale;
			const double p = inverse_logit(a + b * z), w = p * (1 - p);
			const double r = (success[i] ? 1.0 : 0.0) - p;
			g0 += r;
			g1 += r * z;
			i00 += w;
			i01 += w * z;
			i11 += w * z * z;
		}
		const double det = i00 * i11 - i01 * i01;
		double da = (i11 * g0 - i01 * g1) / det, db = (i00 * g1 - i01 * g0) / det;
		if (std::max(std::abs(da), std::abs(db)) < 1e-10 * (1 + std::abs(a) + std::abs(b))) break;
		double next = loglik(a + da, b + db);
		for (int k = 0; k < 30 && !(next >= value); k++)
		{
			da /= 2;
			db /= 2;
			next = loglik(a + da, b + db);
		}
		if (!(next >= value)) break;   // no progress beyond rounding errors
		a += da;
		b += db;
		value = next;
	}
	curve.status = LogisticCurve::Status::Fitted;
	curve.slope = b / scale;
	curve.intercept = a - curve.slope * mean;

	const double q = boost::math::quantile(boost::math::normal(), 0.5 + std::clamp(level, 0.0, 0.9999) / 2.0);
	const double det = i00 * i11 - i01 * i01;
	grid_size = std::max(2, grid_size);
	for (int k = 0; k < grid_size; k++)
	{
		const double v = x_min + scale * k / (grid_size - 1);
		const double z = (v - mean) / scale;
		const double eta = a + b * z;
		const double half = q * std::sqrt((i11 - 2 * z * i01 + z * z * i00) / det);
		curve.x.push_back(v);
		curve.p.push_back(inverse_logit(eta));
		curve.lower.push_back(inverse_logit(eta - half));
		curve.upper.push_back(inverse_logit(eta + half));
	}
	return curve;
}

RateResult compute_rates(const RateInput &input, double level)
{
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	RateResult result;
	const size_t nrow = std::min(input.x.size(), input.y.size());
	const int nf = input.facet.empty() ? 1 : std::max(1, input.facet_count);
	const int ng = input.group.empty() ? 1 : std::max(1, input.group_count);
	const bool pooled = !input.unit.empty();
	auto at = [](const std::vector<int> &index, size_t r) { return index.empty() ? 0 : r < index.size() ? index[r] : -1; };

	// Only the rows that are drawn count in the bins.
	std::vector<double> x(input.x.begin(), input.x.begin() + std::ptrdiff_t(nrow));
	for (size_t r = 0; r < nrow; r++)
	{
		const int f = at(input.facet, r), g = at(input.group, r);
		if (!std::isfinite(input.y[r]) || f < 0 || f >= nf || g < 0 || g >= ng || at(input.unit, r) < 0) x[r] = NaN;
	}
	result.bins = numeric_bins(x, input.bins);

	ProportionInput in;
	in.category = result.bins.index;
	in.category_count = result.bins.count();
	in.group = input.group;
	in.facet = input.facet;
	in.group_count = input.group_count;
	in.facet_count = input.facet_count;
	in.y = input.y;
	in.success = input.success;
	in.unit = input.unit;
	result.proportions = compute_proportions(in, level);

	// The mean position of each cell. Without units, all the rows of a cell belong to unit 0.
	UnitMeans positions(result.bins.count());
	for (size_t r = 0; r < nrow; r++)
		if (std::isfinite(x[r])) positions.add(at(input.facet, r), at(input.group, r), at(input.unit, r), result.bins.index[r], x[r]);
	result.x.assign(size_t(nf), std::vector<std::vector<double>>(size_t(ng), std::vector<double>(size_t(result.bins.count()), NaN)));
	result.track_x.assign(size_t(nf), std::vector<std::vector<UnitTrack>>(size_t(ng)));
	for (int f = 0; f < nf; f++)
		for (int g = 0; g < ng; g++)
		{
			auto tracks = positions.tracks(f, g);
			for (size_t b = 0; b < size_t(result.bins.count()); b++)
				result.x[size_t(f)][size_t(g)][b] = mean_statistics(unit_values(tracks, b), level).mean;
			if (pooled) result.track_x[size_t(f)][size_t(g)] = std::move(tracks);
		}

	if (input.logistic)
	{
		std::vector<std::vector<double>> xs(size_t(nf * ng));
		std::vector<std::vector<bool>> successes(size_t(nf * ng));
		for (size_t r = 0; r < nrow; r++)
		{
			if (!std::isfinite(x[r])) continue;
			const size_t c = size_t(at(input.facet, r) * ng + at(input.group, r));
			xs[c].push_back(x[r]);
			successes[c].push_back(input.y[r] == input.success);
		}
		result.curves.resize(size_t(nf));
		for (int f = 0; f < nf; f++)
			for (int g = 0; g < ng; g++)
				result.curves[size_t(f)].push_back(fit_logistic(xs[size_t(f * ng + g)], successes[size_t(f * ng + g)], level));
	}
	return result;
}

} // namespace phonometrica::eda
