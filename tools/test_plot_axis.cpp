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
 * Purpose: headless test of the axes of the plots (phon/gui/plot_axis.cpp): their scales, their ticks and the         *
 * positions of the values.                                                                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <string>
#include <QStringList>
#include <phon/gui/plot_axis.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static bool close(double a, double b) { return std::abs(a - b) < 1e-9 * std::max(1.0, std::abs(b)); }

// The labels of the ticks of an axis whose limits are in the original unit.
static std::string labels(double lo, double hi, AxisScale scale)
{
	QStringList out;
	for (auto &tick : Axis::across(toAxisScale(scale, lo), toAxisScale(scale, hi), 0, 100, false, scale).ticks()) out << tick.label;
	return out.join(' ').toStdString();
}

int main()
{
	// ── Scales ──
	check(close(toAxisScale(AxisScale::Log, 1000), 3) && close(toAxisScale(AxisScale::Semitones, 200), 12)
	      && close(toAxisScale(AxisScale::Semitones, 100), 0) && toAxisScale(AxisScale::Linear, -3) == -3, "values on the scales");
	bool back = true;
	for (auto scale : { AxisScale::Linear, AxisScale::Log, AxisScale::Semitones })
		for (double v : { 1e-4, 0.5, 87.3, 440.0, 1e6 }) back = back && close(fromAxisScale(scale, toAxisScale(scale, v)), v);
	check(back, "back to the original unit");
	bool none = true;
	for (auto scale : { AxisScale::Log, AxisScale::Semitones })
		for (double v : { 0.0, -12.0, std::nan("") }) none = none && std::isnan(toAxisScale(scale, v));
	check(none, "zero, negative and missing values have no place on a logarithmic scale");

	// ── Ticks ──
	struct Case { double lo, hi; AxisScale scale; const char *ticks; };
	for (auto &c : { Case{ 0, 10, AxisScale::Linear, "0 2 4 6 8 10" }, Case{ -0.32, 0.32, AxisScale::Linear, "-0.3 -0.2 -0.1 0 0.1 0.2 0.3" },
	                 Case{ 10, 1000, AxisScale::Log, "10 20 50 100 200 500 1000" }, Case{ 0.004, 0.3, AxisScale::Log, "0.005 0.01 0.02 0.05 0.1 0.2" },
	                 Case{ 1, 1e7, AxisScale::Log, "1 10 100 1000 10000 100000" } })
	{
		const std::string found = labels(c.lo, c.hi, c.scale);
		check(found.rfind(c.ticks, 0) == 0, "ticks from " + QString::number(c.lo).toStdString() + " to " + QString::number(c.hi).toStdString()
		      + ": " + found);
	}
	// A range of less than a decade has the ticks of a linear axis.
	const auto narrow = Axis::across(std::log10(410), std::log10(490), 0, 100, false, AxisScale::Log).ticks();
	bool inside = narrow.size() >= 3;
	for (auto &tick : narrow)
		inside = inside && close(std::pow(10.0, tick.value), tick.label.toDouble()) && tick.label.toDouble() >= 410 && tick.label.toDouble() <= 490;
	check(inside, "a narrow logarithmic axis has several ticks, where their labels say");
	check(labels(100, 200, AxisScale::Semitones) == "0 2 4 6 8 10 12", "semitones: " + labels(100, 200, AxisScale::Semitones));

	// ── Positions ──
	const auto x = Axis::across(0, 10, 50, 200), rx = Axis::across(0, 10, 50, 200, true);
	const auto y = Axis::up(0, 10, 20, 100), ry = Axis::up(0, 10, 20, 100, true);
	check(x(0) == 50 && x(10) == 250 && rx(0) == 250 && rx(10) == 50 && close(x(2.5), 100), "positions across the frame");
	check(y(0) == 120 && y(10) == 20 && ry(0) == 20 && ry(10) == 120, "positions up the frame");
	const auto log = Axis::across(1, 3, 0, 100, false, AxisScale::Log);
	check(close(log(std::log10(100)), 50), "a factor has the same length everywhere on a logarithmic axis");

	std::printf("\n%s\n", g_failures == 0 ? "All tests passed." : (std::to_string(g_failures) + " test(s) FAILED.").c_str());
	return g_failures == 0 ? 0 : 1;
}
