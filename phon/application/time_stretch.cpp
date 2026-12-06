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
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <limits>
#include <phon/application/time_stretch.hpp>
#include <phon/application/sound.hpp>

namespace phonometrica {

void TimeStretcher::prepare(const Sound *sound)
{
	m_sound = sound;
	m_stereo = !sound->is_mono();
	double rate = sound->sample_rate();

	m_hop = std::max<intptr_t>(16, (intptr_t) std::lround(0.015 * rate));
	m_frame = 2 * m_hop;
	m_tolerance = std::max<intptr_t>(4, (intptr_t) std::lround(0.010 * rate));

	// Periodic Hann window: two windows half a frame apart sum to 1, so the overlap-add keeps the level.
	m_window.resize(m_frame);
	for (intptr_t i = 0; i < m_frame; i++)
		m_window[i] = 0.5 - 0.5 * std::cos(2.0 * M_PI * double(i) / double(m_frame));

	m_acc_left.assign(m_frame, 0.0);
	m_acc_right.assign(m_frame, 0.0);
	m_ready_left.assign(m_hop, 0.0);
	m_ready_right.assign(m_hop, 0.0);
	m_target.assign(m_hop, 0.0);
	m_region.assign(m_hop + 2 * m_tolerance + 1, 0.0);
	m_frame_mix.assign(m_frame, 0.0);
	m_frame_left.assign(m_frame, 0.0);
	m_frame_right.assign(m_frame, 0.0);
}

void TimeStretcher::start(int64_t start, int64_t end)
{
	m_start = start;
	m_end = std::max(start, end);
	m_nominal = double(start);
	m_previous = -1;
	m_finished = false;
	std::fill(m_acc_left.begin(), m_acc_left.end(), 0.0);
	std::fill(m_acc_right.begin(), m_acc_right.end(), 0.0);
	m_ready_begin = m_ready_end = 0;
	m_ready_position = double(start);
	m_ready_step = speed();
}

void TimeStretcher::set_speed(double speed)
{
	m_speed.store(std::clamp(speed, MinSpeed, MaxSpeed), std::memory_order_relaxed);
}

void TimeStretcher::read(int64_t from, intptr_t count, double *mix, double *left, double *right) const
{
	// Only the source range is played: zeros outside it.
	int64_t first = std::max(from, m_start);
	int64_t last = std::min<int64_t>(from + count, m_end);
	for (intptr_t i = 0; i < count; i++)
	{
		if (mix) mix[i] = 0.0;
		if (left) left[i] = 0.0;
		if (right) right[i] = 0.0;
	}
	if (last <= first)
		return;

	auto l = m_sound->channel_view(1, (intptr_t) first, (intptr_t) last - 1);
	intptr_t offset = (intptr_t) (first - from);
	if (m_stereo)
	{
		auto r = m_sound->channel_view(2, (intptr_t) first, (intptr_t) last - 1);
		for (size_t i = 0; i < l.size(); i++)
		{
			double a = l[i], b = r[i];
			if (mix) mix[offset + i] = 0.5 * (a + b);
			if (left) left[offset + i] = a;
			if (right) right[offset + i] = b;
		}
	}
	else
	{
		for (size_t i = 0; i < l.size(); i++)
		{
			double a = l[i];
			if (mix) mix[offset + i] = a;
			if (left) left[offset + i] = a;
			if (right) right[offset + i] = a;
		}
	}
}

void TimeStretcher::synthesize()
{
	double speed = this->speed();
	auto nominal = (int64_t) std::llround(m_nominal);

	m_ready_begin = 0;
	m_ready_end = m_hop;

	// Past the end: the second half of the last frame is still in the accumulator.
	if (nominal >= m_end)
	{
		std::copy(m_acc_left.begin(), m_acc_left.begin() + m_hop, m_ready_left.begin());
		std::copy(m_acc_right.begin(), m_acc_right.begin() + m_hop, m_ready_right.begin());
		m_ready_position = double(m_end);
		m_ready_step = 0;
		m_finished = true;
		return;
	}

	// Where to take the frame: near its nominal position, where it best continues the previous frame, which is the
	// source half a frame after where the previous frame was taken.
	int64_t position = nominal;
	if (m_previous >= 0)
	{
		read(m_previous + m_hop, m_hop, m_target.data(), nullptr, nullptr);
		int64_t lo = std::max<int64_t>(m_start, nominal - m_tolerance);
		int64_t hi = std::max<int64_t>(lo, nominal + m_tolerance);
		intptr_t lags = (intptr_t) (hi - lo);
		read(lo, lags + m_hop, m_region.data(), nullptr, nullptr);

		auto correlation = [this](intptr_t lag, intptr_t stride) {
			double sum = 0;
			for (intptr_t i = 0; i < m_hop; i += stride)
				sum += m_target[i] * m_region[lag + i];
			return sum;
		};

		// A coarse search every other lag and sample, then a fine one around the best lag.
		intptr_t best = lags / 2;
		double best_value = -std::numeric_limits<double>::infinity();
		for (intptr_t lag = 0; lag <= lags; lag += 2)
		{
			double value = correlation(lag, 2);
			if (value > best_value)
			{
				best_value = value;
				best = lag;
			}
		}
		intptr_t coarse = best;
		best_value = -std::numeric_limits<double>::infinity();
		for (intptr_t lag = std::max<intptr_t>(0, coarse - 2); lag <= std::min(lags, coarse + 2); lag++)
		{
			double value = correlation(lag, 1);
			if (value > best_value)
			{
				best_value = value;
				best = lag;
			}
		}
		position = lo + best;
	}

	read(position, m_frame, nullptr, m_frame_left.data(), m_frame_right.data());
	for (intptr_t i = 0; i < m_frame; i++)
	{
		m_acc_left[i] += m_window[i] * m_frame_left[i];
		m_acc_right[i] += m_window[i] * m_frame_right[i];
	}

	// The first half is complete: it becomes the output, and the accumulator moves on by half a frame.
	std::copy(m_acc_left.begin(), m_acc_left.begin() + m_hop, m_ready_left.begin());
	std::copy(m_acc_right.begin(), m_acc_right.begin() + m_hop, m_ready_right.begin());
	std::copy(m_acc_left.begin() + m_hop, m_acc_left.end(), m_acc_left.begin());
	std::copy(m_acc_right.begin() + m_hop, m_acc_right.end(), m_acc_right.begin());
	std::fill(m_acc_left.begin() + m_hop, m_acc_left.end(), 0.0);
	std::fill(m_acc_right.begin() + m_hop, m_acc_right.end(), 0.0);

	m_ready_position = m_nominal;
	m_ready_step = speed;
	m_previous = position;
	m_nominal += double(m_hop) * speed;
}

intptr_t TimeStretcher::render(double *left, double *right, intptr_t count)
{
	intptr_t written = 0;
	while (written < count)
	{
		if (m_ready_begin == m_ready_end)
		{
			if (m_finished)
				break;
			synthesize();
			continue;
		}
		intptr_t n = std::min(count - written, m_ready_end - m_ready_begin);
		std::copy_n(m_ready_left.begin() + m_ready_begin, n, left + written);
		std::copy_n(m_ready_right.begin() + m_ready_begin, n, right + written);
		m_ready_begin += n;
		written += n;
	}
	return written;
}

int64_t TimeStretcher::position() const
{
	double p = m_ready_position + double(m_ready_begin) * m_ready_step;
	return std::clamp<int64_t>((int64_t) std::llround(p), m_start, m_end);
}

} // namespace phonometrica
