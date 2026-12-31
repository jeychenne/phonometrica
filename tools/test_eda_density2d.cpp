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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of the density contours of the Explore tab (phon/gui/eda_density2d.cpp), against kde2d() and *
 * bandwidth.nrd() of the MASS package, and contourLines(), in R 4.                                                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <string>
#include <phon/gui/eda_density2d.hpp>

using namespace phonometrica::eda;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static bool near(double value, double expected, double tolerance = 1e-9)
{
	const bool ok = std::abs(value - expected) <= tolerance * std::abs(expected);
	if (!ok) std::printf("  found %.12g, expected %.12g\n", value, expected);
	return ok;
}

// The area inside closed lines.
static double area(const std::vector<ContourLine> &lines)
{
	double sum = 0;
	for (auto &line : lines)
	{
		double a = 0;
		for (size_t i = 0, n = line.x.size(); i < n; i++)
			a += line.x[i] * line.y[(i + 1) % n] - line.x[(i + 1) % n] * line.y[i];
		sum += std::abs(a) / 2;
	}
	return sum;
}

// Whether a point is inside the lines (even-odd rule, as they are filled).
static bool inside(const std::vector<ContourLine> &lines, double x, double y)
{
	bool in = false;
	for (auto &line : lines)
		for (size_t i = 0, n = line.x.size(), j = n - 1; i < n; j = i++)
			if ((line.y[i] > y) != (line.y[j] > y)
			    && x < (line.x[j] - line.x[i]) * (y - line.y[i]) / (line.y[j] - line.y[i]) + line.x[i])
				in = !in;
	return in;
}

int main()
{
	// i <- 0:59; x <- 10 + ((i*37) %% 61)/10 + ifelse(i %% 3 == 0, 8, 0); y <- 200 + ((i*23) %% 53)*2 + 1.5*((i*37) %% 61)
	// s <- c(bandwidth.nrd(x), bandwidth.nrd(y))/4; d <- kde2d(x, y, n = 100, lims = c(range(x) + c(-4,4)*s[1], range(y) + c(-4,4)*s[2]))
	std::vector<double> x, y;
	for (int i = 0; i < 60; i++)
	{
		x.push_back(10 + ((i * 37) % 61) / 10.0 + (i % 3 == 0 ? 8 : 0));
		y.push_back(200 + ((i * 23) % 53) * 2 + 1.5 * ((i * 37) % 61));
	}
	auto d = density_2d(x, y);
	check(d.valid() && d.n == 60 && d.x.size() == 100 && d.y.size() == 100, "a grid of 100 x 100 points");
	check(near(d.bandwidth_x, 1.95215233292) && near(d.bandwidth_y, 20.7097301228), "bandwidths of bandwidth.nrd()");
	check(near(d.x.front(), 2.39139066832) && near(d.x.back(), 31.5086093317) && near(d.y.front(), 117.161079509)
	      && near(d.y.back(), 473.838920491), "limits of the grid");
	auto z = [&](size_t i, size_t j) { return d.z[(j - 1) * d.x.size() + i - 1]; };
	check(near(z(20, 30), 0.000123627966807) && near(z(50, 50), 0.000365508888766) && near(z(70, 40), 0.00014269986489),
	      "density of kde2d()");
	check(d.regions.size() == 2 && d.regions[0].share == 0.95 && d.regions[1].share == 0.5, "the largest region comes first");
	const auto &outer = d.regions[0], &inner = d.regions[1];
	check(near(inner.level, 0.000358528055557, 1e-8) && near(outer.level, 6.28249922563e-05, 1e-8), "levels of the regions");
	check(inner.lines.size() == 2 && outer.lines.size() == 1 && inner.lines[0].closed && inner.lines[1].closed && outer.lines[0].closed,
	      "two peaks: two closed lines");
	check(near(area(inner.lines), 933.534778857, 1e-6) && near(area(outer.lines), 3330.11581989, 1e-6), "areas of contourLines()");
	double lo = 1e9, hi = -1e9;
	for (double v : outer.lines[0].x) { lo = std::min(lo, v); hi = std::max(hi, v); }
	check(near(lo, 6.94404165071, 1e-8) && near(hi, 26.4124248412, 1e-8), "extent of contourLines()");

	Density2DOptions smooth;
	smooth.adjust = 2;
	auto wide = density_2d(x, y, smooth);
	check(near(wide.regions[1].level, 0.000230240246866, 1e-8) && near(area(wide.regions[1].lines), 1550.31662409, 1e-6), "twice the bandwidths");

	// The lines join the segments.
	{
		double from_segments = 0, from_lines = 0;
		for (auto &s : contour_segments(d.x, d.y, d.z, outer.level)) from_segments += std::hypot(s.x2 - s.x1, s.y2 - s.y1);
		for (auto &line : outer.lines)
			for (size_t i = 0, n = line.x.size(); i < n; i++)
				from_lines += std::hypot(line.x[(i + 1) % n] - line.x[i], line.y[(i + 1) % n] - line.y[i]);
		check(near(from_lines, from_segments), "the lines are made of the segments");
		// A field that slopes from left to right: a line from one border to the other; one that has a hole.
		std::vector<double> gx{ 0, 1, 2, 3, 4 }, slope, ring;
		for (int j = 0; j < 5; j++)
			for (int i = 0; i < 5; i++) { slope.push_back(i); ring.push_back(i == 2 && j == 2 ? 0 : (i % 4 && j % 4) ? 1 : 0); }
		auto open = contour_lines(gx, gx, slope, 1.5);
		check(open.size() == 1 && !open[0].closed && open[0].x.size() == 5, "a line that ends at the borders");
		auto rings = contour_lines(gx, gx, ring, 0.5);
		check(rings.size() == 2 && rings[0].closed && rings[1].closed && !inside(rings, 2, 2) && inside(rings, 1.2, 1.2), "a ring has two lines");
		ring[12] = std::numeric_limits<double>::quiet_NaN();
		check(!contour_lines(gx, gx, ring, 0.5).empty(), "missing values");
	}

	// The share of the points inside the regions, and their area, for a normal distribution: that of the ellipse with the same share.
	{
		std::mt19937_64 rng(1);
		std::normal_distribution<double> normal;
		std::vector<double> a, b;
		for (int i = 0; i < 20000; i++)
		{
			const double u = normal(rng), v = normal(rng);
			a.push_back(500 + 80 * u);
			b.push_back(1500 + 200 * (0.6 * u + 0.8 * v));
		}
		const auto start = std::chrono::steady_clock::now();
		auto big = density_2d(a, b);
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		std::printf("  20000 points on a grid of %zu x %zu: %.0f ms\n", big.x.size(), big.y.size(), ms);
		for (auto &region : big.regions)
		{
			int count = 0;
			for (size_t i = 0; i < a.size(); i++) count += inside(region.lines, a[i], b[i]);
			const double share = count / 20000.0, ellipse = -2 * std::log(1 - region.share) * M_PI * 80 * 200 * 0.8;
			std::printf("  region of %.0f%%: %.1f%% of the points, area %.3f times that of the ellipse\n", 100 * region.share, 100 * share,
			            area(region.lines) / ellipse);
			check(std::abs(share - region.share) < 0.02 && std::abs(area(region.lines) / ellipse - 1) < 0.08, "normal data: the regions are those of the ellipses");
		}
	}

	// Points that cannot have a density.
	check(density_2d({ x.begin(), x.begin() + 19 }, y).status == Density2D::Status::TooFew, "fewer than 20 points");
	check(density_2d({ x.begin(), x.begin() + 20 }, y).valid(), "20 points");
	auto missing = x;
	missing[3] = std::numeric_limits<double>::quiet_NaN();
	check(density_2d(missing, y).n == 59, "missing values are left out");
	check(density_2d(std::vector<double>(60, 0.1), y).status == Density2D::Status::Constant, "no variation in one direction");
	std::vector<double> mostly(60, 5.0);
	mostly[0] = 4; mostly[59] = 7;
	check(density_2d(mostly, y).valid(), "most of the values are the same");
	// Outliers far away: the grid is finer, and every line is closed.
	auto far = x;
	far[10] = 900;
	auto spread = density_2d(far, y);
	bool closed = spread.x.size() == 300;
	for (auto &region : spread.regions)
		for (auto &line : region.lines) closed = closed && line.closed;
	check(closed, "an outlier: a finer grid, and closed lines");

	if (g_failures)
	{
		std::printf("%d test(s) FAILED.\n", g_failures);
		return 1;
	}
	std::printf("All tests passed.\n");
	return 0;
}
