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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <limits>
#include <memory>
#include <span>
#include <phon/gui/pitch_contour.hpp>
#include <phon/gui/background_task.hpp>
#include <phon/gui/theme/signal_painter.hpp>

namespace phonometrica {

PitchContour::PitchContour(TimeModel *model, const Handle<Sound> &sound, int channel, QObject *parent) :
	QObject(parent), m_model(model), m_sound(sound), m_channel(channel)
{
	// The pitch is computed on a worker thread: see request().
	m_task = new BackgroundTask(this);
}

PitchContour::~PitchContour()
{
	// The worker reads the sound, which this object keeps alive: do not let go of it while it is still at work.
	m_task->wait();
}

void PitchContour::readSettings()
{
	m_params = PitchParams::from_settings();

	// What was computed (or is being computed) with the previous settings is void.
	m_settings_generation++;
	m_contour = Contour();
}

PitchContour::Range PitchContour::viewRange(int width) const
{
	auto window_duration = m_model->windowDuration();
	auto time_step = m_params.time_step;

	// At least 2 measurements per window.
	if (window_duration <= 2 * time_step)
		return Range::TooShort;

	// At most 2 measurements per pixel.
	if (window_duration / time_step > width * 2)
		return Range::TooLong;

	return Range::Ok;
}

void PitchContour::request(int width)
{
	if (width <= 0 || viewRange(width) != Range::Ok)
		return;

	const double start = m_model->windowStart();
	const double end = m_model->windowEnd();

	// Nothing to do if we have the contour of this view, or have already asked for it.
	if (m_contour.valid && m_contour.generation == m_settings_generation && m_contour.start == start
	    && m_contour.end == end)
	{
		return;
	}
	if (m_task->busy() && m_requested_generation == m_settings_generation && m_requested_start == start
	    && m_requested_end == end)
	{
		return;
	}
	m_requested_start = start;
	m_requested_end = end;
	m_requested_generation = m_settings_generation;

	// Everything the worker needs, by value: it must not read this object, which keeps changing on the GUI thread.
	// The sound itself is only read, and its samples do not change while a view shows it.
	struct Job
	{
		Sound *sound;
		int channel;
		intptr_t first_sample, last_sample;
		PitchParams params;
		Contour result;
	};
	auto job = std::make_shared<Job>();
	job->sound = m_sound.get();
	job->channel = m_channel;
	job->first_sample = m_sound->time_to_frame(start);
	job->last_sample = m_sound->time_to_frame(end);
	job->params = m_params;
	// Value k lies at the centre of the tracker's frame k, not at the start of the stretch plus k time steps: the first
	// frame is centred half a window in.
	auto timing = speech::get_pitch_frame_timing(m_params.algorithm, m_sound->sample_rate(), m_params.min_pitch,
	                                             m_params.time_step, m_params.use_gaussian);
	job->result.first_time = m_sound->frame_to_time(job->first_sample) + timing.first_offset;
	job->result.time_step = timing.step;
	job->result.start = start;
	job->result.end = end;
	job->result.generation = m_settings_generation;

	m_task->run([job]() {
		try
		{
			job->result.values = compute_pitch(*job->sound, job->channel, job->first_sample, job->last_sample,
			                                   job->params);
		}
		catch (std::exception &e)
		{
			job->result.error = QString::fromUtf8(e.what());
		}
		catch (...)
		{
			job->result.error = QStringLiteral("?");
		}
	}, [this, job]() {
		// Back on the GUI thread. A result computed with settings that have changed since is of no use.
		if (job->result.generation == m_settings_generation)
		{
			m_contour = std::move(job->result);
			m_contour.valid = true;
		}
		// Whoever shows the contour repaints, and asks for the next one if the view has moved in the meantime.
		emit changed();
	});
}

QString PitchContour::error() const
{
	// A failure is only reported on the view it is about.
	if (m_contour.valid && m_contour.start == m_model->windowStart() && m_contour.end == m_model->windowEnd())
		return m_contour.error;
	return QString();
}

void PitchContour::draw(QImage &image, double pen_width, QRgb colour, double halo_width, QRgb halo) const
{
	if (image.isNull() || !m_contour.valid || !m_contour.error.isEmpty())
		return;
	if (m_contour.values.empty() || !(m_contour.time_step > 0) || !(m_model->windowDuration() > 0))
		return;

	const double min_pitch = m_params.min_pitch, max_pitch = m_params.max_pitch;
	if (!(max_pitch > min_pitch))
		return;

	// Pitch only exists where speech is voiced: the other frames break the line.
	std::vector<float> samples(m_contour.values.size());
	for (size_t i = 0; i < samples.size(); i++)
	{
		double f = m_contour.values[i];
		samples[i] = (std::isfinite(f) && f > 0) ? float(f) : std::numeric_limits<float>::quiet_NaN();
	}

	// Value k of the contour is at time first_time + k * time_step.
	std::span<const float> channel(samples);
	const double first_pos = (m_model->windowStart() - m_contour.first_time) / m_contour.time_step;
	const double per_pixel = m_model->windowDuration() / m_contour.time_step / image.width();
	TraceRaster raster;
	raster.reduce(std::span<const std::span<const float>>(&channel, 1), first_pos, per_pixel, image.width());

	// The minimum pitch at the bottom row, the maximum at the top row.
	const double height_px = image.height();
	const double per_unit = -height_px / (max_pitch - min_pitch);
	const double y_at_zero = height_px - min_pitch * per_unit;
	if (halo_width > pen_width)
		raster.draw(image, y_at_zero, per_unit, halo_width, halo);
	raster.draw(image, y_at_zero, per_unit, pen_width, colour);
}

} // namespace phonometrica
