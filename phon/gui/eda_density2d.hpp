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
 * Purpose: density of a cloud of points in two dimensions, for the contours of the scatter plots and formant charts of *
 * the Explore tab. The density is the sum of a product of normal kernels at each point, evaluated on a grid: the values *
 * are those of MASS::kde2d() in R, with the bandwidths of MASS::bandwidth.nrd(). Each contour is the outline of the   *
 * smallest region that contains a given share of the estimated distribution (a highest density region), so that it can *
 * be compared with a confidence ellipse, whatever the shape of the cloud.                                             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_EDA_DENSITY2D_HPP
#define PHONOMETRICA_GUI_EDA_DENSITY2D_HPP

#include <cstddef>
#include <vector>

namespace phonometrica::eda {

struct ContourSegment { double x1, y1, x2, y2; };

// The points of a contour, in order. The last one is not repeated if the line is closed.
struct ContourLine
{
	std::vector<double> x, y;
	bool closed = false;
};

// The contour at `level` of a field on a grid (z[j * nx + i] is its value at (x[i], y[j])), by marching squares: as
// separate segments, or as lines. A cell with a NaN corner is skipped; saddle cells are resolved with the average of the cell.
std::vector<ContourSegment> contour_segments(const std::vector<double> &x, const std::vector<double> &y,
                                             const std::vector<double> &z, double level);
std::vector<ContourLine> contour_lines(const std::vector<double> &x, const std::vector<double> &y,
                                       const std::vector<double> &z, double level);

struct Density2DOptions
{
	std::vector<double> regions = { 0.5, 0.95 };   // the shares of the distribution that the regions contain, in (0, 1)
	double adjust = 1;            // factor of the bandwidths
	size_t min_points = 20;       // below this number of points, a contour would mostly show the points themselves
	int grid = 100;               // the least number of points of the grid in each direction...
	int max_grid = 300;           // ... which is larger if the bandwidth is small for the range of the data
};

struct DensityRegion
{
	double share = 0;                  // of the distribution
	double level = 0;                  // the density at the outline
	std::vector<ContourLine> lines;    // the outline, which has several parts if the distribution has several peaks
};

struct Density2D
{
	enum class Status { Valid, TooFew, Constant };   // too few points, or no variation in one of the directions

	Status status = Status::TooFew;
	size_t n = 0;                             // the points used
	double bandwidth_x = 0, bandwidth_y = 0;  // the standard deviations of the kernels
	std::vector<double> x, y;                 // the grid, which extends beyond the points so that the contours are closed
	std::vector<double> z;                    // z[j * x.size() + i]
	std::vector<DensityRegion> regions;       // from the largest share to the smallest one

	bool valid() const { return status == Status::Valid; }
};

// Non-finite pairs are left out.
Density2D density_2d(const std::vector<double> &x, const std::vector<double> &y, const Density2DOptions &options = {});

// Extend an interval in each direction so that it covers the regions.
void extend_range(const std::vector<DensityRegion> &regions, double &x_min, double &x_max, double &y_min, double &y_max);

// The density at the outline of the smallest region that contains a share of the total of the values of a regular grid.
double region_level(const std::vector<double> &z, double share);

} // namespace phonometrica::eda

#endif // PHONOMETRICA_GUI_EDA_DENSITY2D_HPP
