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
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <phon/gui/plot_axis.hpp>

namespace phonometrica {

static constexpr double REFERENCE_FREQUENCY = 100;   // of the semitones, in Hz

double toAxisScale(AxisScale scale, double value)
{
	if (scale == AxisScale::Linear) return value;
	if (!std::isfinite(value) || value <= 0) return std::nan("");
	return (scale == AxisScale::Log) ? std::log10(value) : 12 * std::log2(value / REFERENCE_FREQUENCY);
}

double fromAxisScale(AxisScale scale, double value)
{
	switch (scale)
	{
	case AxisScale::Log:       return std::pow(10.0, value);
	case AxisScale::Semitones: return REFERENCE_FREQUENCY * std::exp2(value / 12);
	case AxisScale::Linear:    break;
	}
	return value;
}

double niceTick(double range)
{
	if (range <= 0) return 1;
	double rough = range / 5.0;
	double mag = std::pow(10.0, std::floor(std::log10(rough)));
	double frac = rough / mag;

	if (frac <= 1.5) return mag;
	if (frac <= 3.5) return 2 * mag;
	if (frac <= 7.5) return 5 * mag;
	return 10 * mag;
}

QString tickNumber(double value, double spacing)
{
	return QString::number(std::abs(value) < spacing * 1e-9 ? 0.0 : value, 'g', 4);
}

Axis Axis::across(double lo, double hi, int left, int width, bool reversed, AxisScale scale)
{
	Axis axis;
	axis.lo = lo;
	axis.hi = hi;
	axis.reversed = reversed;
	axis.scale = scale;
	axis.m_start = left;
	axis.m_length = width;
	return axis;
}

Axis Axis::up(double lo, double hi, int top, int height, bool reversed, AxisScale scale)
{
	Axis axis = across(lo, hi, reversed ? top : top + height, height, reversed, scale);
	axis.m_vertical = true;
	return axis;
}

double Axis::operator()(double value) const
{
	if (!m_vertical)
		return m_start + ((reversed ? hi - value : value - lo) / range()) * m_length;
	// The pixels are counted from the top.
	const double distance = ((value - lo) / range()) * m_length;
	return reversed ? m_start + distance : m_start - distance;
}

double Axis::spacing() const
{
	return (scale == AxisScale::Log || !fixed_ticks.empty()) ? 0 : niceTick(range());
}

QString Axis::label(double value, double spacing) const
{
	switch (format)
	{
	case Format::Count:
		return QString::number((int) std::lround(value));
	case Format::Long:
		value = std::round(value / spacing) * spacing;
		return QString::number(std::abs(value) < spacing * 1e-9 ? 0.0 : value, 'g', 6);
	case Format::Number:
		break;
	}
	return tickNumber(value, spacing);
}

std::vector<Axis::Tick> Axis::ticks() const
{
	if (!fixed_ticks.empty())
	{
		std::vector<Tick> ticks;
		for (double v : fixed_ticks)
			if (v >= lo && v <= hi) ticks.push_back({ v, QString::number(v, 'g', 4) });
		return ticks;
	}
	return (scale == AxisScale::Log) ? logTicks() : linearTicks();
}

std::vector<Axis::Tick> Axis::linearTicks() const
{
	std::vector<Tick> ticks;
	const double step = niceTick(range()), margin = inclusive ? 1e-9 : 0;
	for (double v = std::ceil(lo / step - margin) * step; v <= hi + step * margin; v += step)
		ticks.push_back({ v, label(v, step) });
	return ticks;
}

std::vector<Axis::Tick> Axis::logTicks() const
{
	std::vector<Tick> ticks;
	const double range = this->range();
	const int first = int(std::floor(lo)), last = int(std::ceil(hi));
	auto add = [&](double value, int rank) {
		const double v = std::log10(value);
		if (v >= lo - range * 1e-9 && v <= hi + range * 1e-9) ticks.push_back({ v, QString::number(value, 'g', 6), rank });
	};
	// 1, 2 and 5 times the powers of 10, or the powers of 10 alone over a very wide range.
	const bool wide = range > 5;
	const int step = std::max(1, int(std::ceil(range / 10)));
	for (int power = first; power <= last; power++)
	{
		if (wide && power % step != 0) continue;
		const double unit = std::pow(10.0, power);
		add(unit, 0);
		if (wide) continue;
		add(2 * unit, 2);
		add(5 * unit, 1);
	}
	if (ticks.size() >= 3) return ticks;

	// Less than a decade: the ticks of a linear axis, at their place on this one.
	ticks.clear();
	const double from = std::pow(10.0, lo), to = std::pow(10.0, hi), spacing = niceTick(to - from);
	for (double k = std::ceil(from / spacing - 1e-9); k * spacing <= to + spacing * 1e-9; k++)
		if (k > 0) add(k * spacing, std::fmod(k, 5) == 0 ? 0 : std::fmod(k, 2) == 0 ? 1 : 2);
	return ticks;
}

int Axis::labelWidth(const std::function<int(const QString &)> &width) const
{
	int widest = 0;
	for (auto &tick : ticks()) widest = std::max(widest, width(tick.label));
	return widest;
}

} // namespace phonometrica
