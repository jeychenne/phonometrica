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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numeric>
#include <unordered_map>
#include <phon/gui/eda_density2d.hpp>

namespace phonometrica::eda {

namespace {

struct Point { double x, y; };

// Call `emit(edge_a, a, edge_b, b)` for each segment of the contour. An edge of the grid has the same number in the two
// cells that it separates, and at most one point of the contour.
template<class Emit>
void marching_squares(const std::vector<double> &x, const std::vector<double> &y, const std::vector<double> &z,
                      double level, Emit emit)
{
	const size_t nx = x.size(), ny = y.size();
	auto Z = [&](size_t i, size_t j) { return z[j * nx + i]; };
	for (size_t j = 0; j + 1 < ny; j++)
	{
		for (size_t i = 0; i + 1 < nx; i++)
		{
			// Corners counter-clockwise: 0 (i, j), 1 (i+1, j), 2 (i+1, j+1), 3 (i, j+1). Edge k joins corners k and k + 1.
			const double c[4] = { Z(i, j), Z(i + 1, j), Z(i + 1, j + 1), Z(i, j + 1) };
			if (std::isnan(c[0]) || std::isnan(c[1]) || std::isnan(c[2]) || std::isnan(c[3])) continue;
			int code = 0;
			for (int k = 0; k < 4; k++) if (c[k] > level) code |= (1 << k);
			if (code == 0 || code == 15) continue;
			const double cx[4] = { x[i], x[i + 1], x[i + 1], x[i] };
			const double cy[4] = { y[j], y[j], y[j + 1], y[j + 1] };
			const size_t id[4] = { 2 * (j * nx + i), 2 * (j * nx + i + 1) + 1, 2 * ((j + 1) * nx + i), 2 * (j * nx + i) + 1 };
			Point e[4];
			int edges[4], count = 0;
			for (int k = 0; k < 4; k++)
			{
				const int a = k, b = (k + 1) % 4;
				if ((c[a] > level) == (c[b] > level)) continue;
				const double t = (level - c[a]) / (c[b] - c[a]);
				e[k] = { cx[a] + t * (cx[b] - cx[a]), cy[a] + t * (cy[b] - cy[a]) };
				edges[count++] = k;
			}
			auto join = [&](int a, int b) { emit(id[a], e[a], id[b], e[b]); };
			if (count == 2)
			{
				join(edges[0], edges[1]);
			}
			else if (count == 4)
			{
				// Saddle: pair the edges according to the centre value.
				const bool centre_high = 0.25 * (c[0] + c[1] + c[2] + c[3]) > level;
				if (centre_high == (c[0] > level)) { join(0, 1); join(2, 3); }
				else                               { join(3, 0); join(1, 2); }
			}
		}
	}
}

// The standard deviation of the kernel: that of MASS::bandwidth.nrd(), which gives 4 times this value.
double kernel_sd(std::vector<double> values)
{
	const size_t n = values.size();
	const double mean = std::accumulate(values.begin(), values.end(), 0.0) / double(n);
	double ss = 0;
	for (double v : values) ss += (v - mean) * (v - mean);
	if (!(ss > 1e-28 * mean * mean * double(n))) return 0;   // no variation, beyond the rounding of the mean
	const double sd = std::sqrt(ss / double(n - 1));
	std::sort(values.begin(), values.end());
	auto quantile = [&](double p) {
		const double at = p * double(n - 1);
		const size_t k = std::min(size_t(at), n - 2);
		return values[k] + (at - double(k)) * (values[k + 1] - values[k]);
	};
	const double spread = (quantile(0.75) - quantile(0.25)) / 1.34;
	// If most of the values are the same, the quartiles say nothing about the others.
	return 1.06 * (spread > 1e-9 * sd ? std::min(sd, spread) : sd) * std::pow(double(n), -0.2);
}

std::vector<double> make_grid(const std::vector<double> &values, double bandwidth, const Density2DOptions &options)
{
	const auto [min, max] = std::minmax_element(values.begin(), values.end());
	const double lo = *min - 4 * bandwidth, hi = *max + 4 * bandwidth;
	const double needed = std::ceil((hi - lo) / (bandwidth / 2)) + 1;
	const int least = std::max(options.grid, 2);
	const int n = int(std::clamp(needed, double(least), double(std::max(options.max_grid, least))));
	std::vector<double> grid(static_cast<size_t>(n));
	for (int i = 0; i < n; i++) grid[size_t(i)] = lo + (hi - lo) * i / (n - 1);
	return grid;
}

// The kernel of a value at the points of a grid, from the first one to which it contributes. Beyond 8 standard
// deviations, its contribution is lost to rounding.
size_t fill_kernel(const std::vector<double> &grid, double value, double bandwidth, std::vector<double> &kernel)
{
	const double step = grid[1] - grid[0];
	const double from = std::ceil((value - 8 * bandwidth - grid[0]) / step), to = std::floor((value + 8 * bandwidth - grid[0]) / step);
	const size_t first = from > 0 ? size_t(from) : 0;
	const size_t last = std::min(size_t(std::max(to, 0.0)), grid.size() - 1);
	kernel.clear();
	for (size_t i = first; i <= last; i++)
	{
		const double u = (grid[i] - value) / bandwidth;
		kernel.push_back(std::exp(-0.5 * u * u));
	}
	return first;
}

} // anonymous namespace

std::vector<ContourSegment> contour_segments(const std::vector<double> &x, const std::vector<double> &y,
                                             const std::vector<double> &z, double level)
{
	std::vector<ContourSegment> segments;
	marching_squares(x, y, z, level, [&](size_t, Point a, size_t, Point b) { segments.push_back({ a.x, a.y, b.x, b.y }); });
	return segments;
}

std::vector<ContourLine> contour_lines(const std::vector<double> &x, const std::vector<double> &y,
                                       const std::vector<double> &z, double level)
{
	// The points of the contour, and the one or two others to which each is joined.
	constexpr size_t NONE = size_t(-1);
	std::unordered_map<size_t, size_t> index;   // edge of the grid -> point
	std::vector<Point> points;
	std::vector<std::array<size_t, 2>> joined;
	auto point = [&](size_t edge, Point p) {
		auto [it, added] = index.emplace(edge, points.size());
		if (added) { points.push_back(p); joined.push_back({ NONE, NONE }); }
		return it->second;
	};
	marching_squares(x, y, z, level, [&](size_t edge_a, Point a, size_t edge_b, Point b) {
		const size_t i = point(edge_a, a), j = point(edge_b, b);
		joined[i][joined[i][0] == NONE ? 0 : 1] = j;
		joined[j][joined[j][0] == NONE ? 0 : 1] = i;
	});

	std::vector<ContourLine> lines;
	std::vector<bool> used(points.size(), false);
	auto follow = [&](size_t start, bool closed) {
		ContourLine line;
		line.closed = closed;
		for (size_t i = start; i != NONE && !used[i]; )
		{
			used[i] = true;
			line.x.push_back(points[i].x);
			line.y.push_back(points[i].y);
			size_t next = NONE;
			for (size_t j : joined[i])
				if (j != NONE && !used[j]) { next = j; break; }
			i = next;
		}
		lines.push_back(std::move(line));
	};
	// The lines that end at the border of the grid from one of their ends, then those that are closed.
	for (size_t i = 0; i < points.size(); i++)
		if (!used[i] && joined[i][1] == NONE) follow(i, false);
	for (size_t i = 0; i < points.size(); i++)
		if (!used[i]) follow(i, true);
	return lines;
}

void extend_range(const std::vector<DensityRegion> &regions, double &x_min, double &x_max, double &y_min, double &y_max)
{
	for (auto &region : regions)
		for (auto &line : region.lines)
		{
			for (double v : line.x) { x_min = std::min(x_min, v); x_max = std::max(x_max, v); }
			for (double v : line.y) { y_min = std::min(y_min, v); y_max = std::max(y_max, v); }
		}
}

double region_level(const std::vector<double> &z, double share)
{
	std::vector<double> sorted = z;
	std::sort(sorted.begin(), sorted.end(), std::greater<>());
	const double wanted = share * std::accumulate(sorted.begin(), sorted.end(), 0.0);
	double sum = 0;
	for (size_t k = 0; k < sorted.size(); k++)
	{
		const double previous = sum;
		sum += sorted[k];
		if (sum < wanted) continue;
		if (k == 0) return sorted[0];
		return sorted[k - 1] + (wanted - previous) / (sum - previous) * (sorted[k] - sorted[k - 1]);
	}
	return sorted.empty() ? 0 : sorted.back();
}

Density2D density_2d(const std::vector<double> &x, const std::vector<double> &y, const Density2DOptions &options)
{
	Density2D result;
	std::vector<double> xs, ys;
	for (size_t i = 0; i < std::min(x.size(), y.size()); i++)
	{
		if (!std::isfinite(x[i]) || !std::isfinite(y[i])) continue;
		xs.push_back(x[i]);
		ys.push_back(y[i]);
	}
	const size_t n = result.n = xs.size();
	if (n < std::max<size_t>(options.min_points, 2)) return result;

	const double hx = result.bandwidth_x = options.adjust * kernel_sd(xs);
	const double hy = result.bandwidth_y = options.adjust * kernel_sd(ys);
	if (!(hx > 0) || !(hy > 0))
	{
		result.status = Density2D::Status::Constant;
		return result;
	}
	result.status = Density2D::Status::Valid;
	result.x = make_grid(xs, hx, options);
	result.y = make_grid(ys, hy, options);
	const size_t nx = result.x.size();
	result.z.assign(nx * result.y.size(), 0.0);
	std::vector<double> kx, ky;
	for (size_t i = 0; i < n; i++)
	{
		const size_t first_x = fill_kernel(result.x, xs[i], hx, kx), first_y = fill_kernel(result.y, ys[i], hy, ky);
		for (size_t j = 0; j < ky.size(); j++)
		{
			double *row = &result.z[(first_y + j) * nx + first_x];
			const double k = ky[j];
			for (size_t c = 0; c < kx.size(); c++) row[c] += k * kx[c];
		}
	}
	const double norm = 1.0 / (2 * M_PI * hx * hy * double(n));
	for (double &v : result.z) v *= norm;

	std::vector<double> shares = options.regions;
	std::sort(shares.begin(), shares.end(), std::greater<>());
	for (double share : shares)
	{
		DensityRegion region;
		region.share = share;
		region.level = region_level(result.z, share);
		region.lines = contour_lines(result.x, result.y, result.z, region.level);
		result.regions.push_back(std::move(region));
	}
	return result;
}

} // namespace phonometrica::eda
