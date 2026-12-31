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
 * Purpose: Checks the bins, the proportions and the logistic curves of the plots of proportions with a numeric X      *
 * (eda_logistic.hpp) against R: ranks for the bins, prop.test(), aggregate() by unit, glm(family = binomial) and      *
 * predict(se.fit = TRUE). No GUI: ctest -R eda_logistic.                                                              *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <phon/gui/eda_logistic.hpp>

using namespace phonometrica::eda;

static int g_failures = 0;
static const double NaN = std::numeric_limits<double>::quiet_NaN();

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static bool close(double a, double b, double eps = 1e-9)
{
	return std::abs(a - b) <= eps * std::max(1.0, std::abs(b));
}

static bool same(const std::vector<double> &a, const std::vector<double> &b, double eps = 1e-9)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); i++)
		if (!close(a[i], b[i], eps)) return false;
	return true;
}

int main()
{
	using Status = LogisticCurve::Status;

	// Bins.
	{
		auto b = numeric_bins({3, 1, NaN, 2, 1, 3}, 0);
		check(!b.binned && b.index == std::vector<int>({2, 0, -1, 1, 0, 2}) && same(b.from, {1, 2, 3}) && same(b.to, {1, 2, 3}),
		      "one bin per value if there are few of them");
		std::vector<double> x;
		for (int i = 0; i < 40; i++) x.push_back((i * 7) % 40);
		b = numeric_bins(x, 0);
		std::vector<int> n(size_t(b.count()), 0);
		for (int i : b.index) n[size_t(i)]++;
		check(b.binned && n == std::vector<int>(10, 4), "ten bins of the same size if there are many values");
		check(numeric_bins(x, 7).count() == 7 && numeric_bins({1, 2, 3, 4}, 2).count() == 2, "chosen number of bins");
		// 1 has 6 of the 10 observations.
		b = numeric_bins({1, 1, 1, 1, 1, 1, 2, 3, 4, 5}, 5);
		check(b.index[0] == b.index[5] && b.index[6] != b.index[5] && b.count() == 3, "equal values are in the same bin");
		check(numeric_bins({}, 0).count() == 0 && numeric_bins({NaN}, 3).count() == 0, "no value");
	}

	// Proportions per bin, by group and by unit, and curves. (R: b = floor(6 * (rank(x) - 0.5) / n) over the complete rows.)
	RateInput in;
	in.x = {8.4, 3.2, NaN, 4.4, 3.5, 3.6, 6.1, 4.8, 5.2, 8.3, 5.5, 9.1, 8.4, 5.5, 7.8, 5.7, 3.7, 4.5, 5.0, 6.5, 6.3, 6.1,
	        7.0, 2.9, 6.9, 5.3, 6.1, 5.9, 3.5, 4.6, 4.7, 7.1, 6.2, 5.9, 5.4, 5.2, 7.5, 4.3, 5.8, NaN, 7.8, 5.0, 5.6, 4.0,
	        5.4, 5.4, 8.0, 6.9, 6.2, 7.4, 5.6, 6.0, 6.6, 8.6, 7.1, 6.7, 3.6, 6.5, 6.2, 4.7};
	in.y = {1, 0, 0, 0, 1, 0, 0, 0, 1, NaN, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 1,
	        0, 1, 1, 1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0};
	in.group = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1,
	            1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
	in.group_count = 2;
	in.bins = 6;
	in.logistic = true;
	const std::vector<int> unit = {2, 1, 0, 1, 0, 0, 2, 0, 3, 2, 3, 4, 3, 0, 1, 2, 1, 4, 1, 4, 2, 1, 3, 1, 1, 4, 0, 4, 0, 3, 2, 2, 4, 1, 3, 4, 1,
	                               3, 0, 4, 3, 1, 3, 4, 3, 1, 2, 3, 1, 0, 2, 1, 3, 1, 4, 1, 2, 0, 0, 2};
	struct Expected { int g, b, n, k; double x, lower, upper; int units; double unit_x, unit_p; };
	const Expected expected[] = {
		{ 0, 0, 6, 3, 3.4, 0.187616306482651, 0.812383693517349, 2, 3.4, 0.5 },
		{ 0, 1, 6, 2, 4.75, 0.0967714111057805, 0.700006684861608, 4, 4.725, 0.25 },
		{ 0, 2, 4, 3, 5.5, 0.300641842582402, 0.954412739190299, 4, 5.5, 0.75 },
		{ 0, 3, 4, 1, 6.05, 0.0455872608097006, 0.699358157417598, 4, 6.05, 0.25 },
		{ 0, 4, 4, 3, 6.675, 0.300641842582402, 0.954412739190299, 4, 6.675, 0.75 },
		{ 0, 5, 4, 4, 8.425, 0.510109163545403, 1, 4, 8.425, 1.0 },
		{ 1, 0, 3, 1, 3.966666666666667, 0.0614919447203963, 0.7923403991979523, 3, 3.966666666666667, 0.333333333333333 },
		{ 1, 1, 4, 1, 4.9, 0.0455872608097006, 0.699358157417598, 3, 4.966666666666667, 0.166666666666667 },
		{ 1, 2, 5, 0, 5.48, 0, 0.434482464783175, 3, 5.48888888888889, 0.0 },
		{ 1, 3, 6, 6, 6.05, 0.609665712097835, 1, 3, 6.07777777777778, 1.0 },
		{ 1, 4, 6, 6, 6.816666666666666, 0.609665712097835, 1, 5, 6.83, 1.0 },
		{ 1, 5, 5, 5, 7.86, 0.565517535216825, 1, 4, 7.8125, 1.0 },
	};
	{
		auto res = compute_rates(in);
		check(res.bins.binned && same(res.bins.from, {2.9, 4.4, 5.3, 5.8, 6.3, 7.4}) && same(res.bins.to, {4.3, 5.2, 5.7, 6.2, 7.1, 9.1}),
		      "bins over the rows that are drawn, common to the groups");
		bool ok = true;
		for (auto &e : expected)
		{
			auto &cell = res.proportions.cells[0][size_t(e.g)][size_t(e.b)];
			ok = ok && cell.n == e.n && cell.k == e.k && close(cell.lower, e.lower) && close(cell.upper, e.upper)
			     && close(res.x[0][size_t(e.g)][size_t(e.b)], e.x);
		}
		check(ok, "position, proportion and Wilson interval of each bin, as in R");

		struct Curve { double a, b; std::vector<double> x, p, lower, upper; };
		const Curve curves[] = {
			{ -2.1941304848579453, 0.4549633120939526,
			  { 2.9, 4.449999999999999, 6.0, 7.549999999999999, 9.1 },
			  { 0.2942696126974683, 0.4577153047489184, 0.6307997753170036, 0.7757106332733772, 0.8750137265881924 },
			  { 0.08090310745311248, 0.24932281628131275, 0.4180525137432465, 0.4514037378616094, 0.43893464698986334 },
			  { 0.6638872262925449, 0.682035010544808, 0.8025124672989405, 0.9356368203068482, 0.984288995664928 } },
			{ -9.190759593796212, 1.70106746042373,
			  { 3.6, 4.85, 6.1, 7.35, 8.6 },
			  { 0.04449272281202036, 0.2807827133413954, 0.765980436814629, 0.9648411204393321, 0.9956724663296721 },
			  { 0.00273139975684076, 0.08613568439711887, 0.5079679127589852, 0.7047959782909822, 0.8098873455731229 },
			  { 0.4418573358951333, 0.617888013538687, 0.9121063857526501, 0.9968397246152616, 0.9999195313797093 } },
		};
		// glm() computes the standard errors from the weights of its last step but one, hence relative differences of 4e-9.
		constexpr double BAND = 1e-8;
		for (size_t g = 0; g < 2; g++)
		{
			auto &c = res.curves[0][g];
			auto &e = curves[g];
			check(c.fitted() && close(c.intercept, e.a) && close(c.slope, e.b) && close(c.midpoint(), -e.a / e.b),
			      "logistic regression, as in R (group " + std::to_string(g) + ")");
			bool ok = c.x.size() == 100;
			for (size_t i = 0; ok && i < 5; i++)
			{
				// The reference has 5 points over the same range; those of the ends are on the grid of 100.
				if (i != 0 && i != 4) continue;
				const size_t k = i == 0 ? 0 : 99;
				ok = close(c.x[k], e.x[i]) && close(c.p[k], e.p[i]) && close(c.lower[k], e.lower[i], BAND) && close(c.upper[k], e.upper[i], BAND);
			}
			check(ok, "probabilities and 95% band at both ends, as in R");
			std::vector<double> xs;
			std::vector<bool> ys;
			for (size_t r = 0; r < in.x.size(); r++)
				if (in.group[r] == int(g) && std::isfinite(in.x[r]) && std::isfinite(in.y[r])) { xs.push_back(in.x[r]); ys.push_back(in.y[r] == 1); }
			auto five = fit_logistic(xs, ys, 0.95, 5);
			check(same(five.x, e.x) && same(five.p, e.p) && same(five.lower, e.lower, BAND) && same(five.upper, e.upper, BAND), "and along the range");
		}
	}
	{
		auto pooled = in;
		pooled.unit = unit;
		auto res = compute_rates(pooled);
		bool ok = true;
		for (auto &e : expected)
		{
			auto &cell = res.proportions.cells[0][size_t(e.g)][size_t(e.b)];
			ok = ok && cell.units == e.units && close(cell.p, e.unit_p) && close(res.x[0][size_t(e.g)][size_t(e.b)], e.unit_x);
		}
		check(ok, "units: means of their proportions and positions, as in R");
		auto &tracks = res.proportions.tracks[0][1];
		auto &positions = res.track_x[0][1];
		ok = tracks.size() == positions.size() && tracks.size() == 5;
		for (size_t t = 0; ok && t < tracks.size(); t++)
			for (size_t b = 0; b < 6; b++)
				ok = ok && tracks[t].unit == positions[t].unit && std::isnan(tracks[t].y[b]) == std::isnan(positions[t].y[b]);
		check(ok, "units: a line for each, with its own positions");
		check(close(res.curves[0][1].slope, compute_rates(in).curves[0][1].slope), "units: the curve is that of the observations");
	}
	{
		// The second panel only has failures.
		auto facets = in;
		facets.facet.assign(in.x.size(), 0);
		facets.facet[7] = 1;
		facets.facet_count = 2;
		facets.logistic = false;
		auto res = compute_rates(facets);
		check(res.curves.empty() && res.proportions.cells[1][0][1].n == 1 && std::isnan(res.x[1][1][1]), "panels; no curve if there is none to draw");
		facets.logistic = true;
		res = compute_rates(facets);
		check(res.curves[1][0].status == Status::OneOutcome && res.curves[1][1].status == Status::Empty, "a curve per panel and group");
	}

	// Conditioning, and cases without a finite estimate.
	{
		std::vector<double> hz, x10;
		std::vector<bool> y, y10;
		for (size_t r = 0; r < in.x.size(); r++)
			if (std::isfinite(in.x[r]) && std::isfinite(in.y[r])) { hz.push_back(2000 + in.x[r] * 150); y.push_back(in.y[r] == 1); }
		auto c = fit_logistic(hz, y);
		check(close(c.intercept, -14.454220629013498) && close(c.slope, 0.005242033218681014), "values in Hz, as in R");
		x10 = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
		y10 = {0, 0, 0, 0, 1, 0, 1, 1, 1, 1};
		c = fit_logistic(x10, y10);
		check(close(c.intercept, -7.159010680415864) && close(c.slope, 1.301638305530157), "steep curve, as in R");
		check(fit_logistic({1, 2, 3, 4}, {0, 0, 1, 1}).status == Status::Separated && fit_logistic({1, 2, 3, 4}, {1, 1, 0, 0}).status == Status::Separated,
		      "complete separation, in both directions");
		check(fit_logistic({1, 2, 2, 3}, {0, 0, 1, 1}).status == Status::Separated, "quasi-complete separation");
		check(fit_logistic({1, 3, 2}, {0, 0, 1}).fitted() && fit_logistic({1, 1, 2, 2}, {0, 1, 0, 1}).fitted(), "overlapping values");
		check(fit_logistic({1, 2}, {1, 1}).status == Status::OneOutcome && fit_logistic({2, 2}, {0, 1}).status == Status::Constant
		      && fit_logistic({}, {}).status == Status::Empty, "a single outcome, a single value, no value");
	}

	if (g_failures)
		std::printf("\n%d check(s) FAILED\n", g_failures);
	else
		std::printf("\nAll checks passed\n");
	return g_failures ? 1 : 0;
}
