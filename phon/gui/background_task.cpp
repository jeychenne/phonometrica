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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QThreadPool>
#include <phon/gui/background_task.hpp>

namespace phonometrica {

BackgroundTask::BackgroundTask(QObject *parent) :
	QObject(parent), m_state(std::make_shared<State>())
{
}

BackgroundTask::~BackgroundTask()
{
	wait();
}

void BackgroundTask::run(std::function<void()> work, std::function<void()> done)
{
	if (m_running)
	{
		// Latest request wins.
		m_next_work = std::move(work);
		m_next_done = std::move(done);
		m_has_next = true;
		return;
	}

	start(std::move(work), std::move(done));
}

void BackgroundTask::start(std::function<void()> work, std::function<void()> done)
{
	m_running = true;
	{
		std::lock_guard<std::mutex> lock(m_state->mutex);
		m_state->working = true;
	}

	QThreadPool::globalInstance()->start([this, state = m_state, work = std::move(work), done = std::move(done)]() {
		try
		{
			work();
		}
		catch (...)
		{
			// Work is expected to report its own failures through whatever it shares with `done`.
		}

		// `this` is still alive here: its destructor waits for `working` to be cleared, which only happens below.
		// Once it is cleared the object may go at any time, so nothing after that touches it. If it is destroyed
		// before the event loop delivers this call, Qt drops the call.
		QMetaObject::invokeMethod(this, [this, done]() { finished(done); }, Qt::QueuedConnection);

		{
			std::lock_guard<std::mutex> lock(state->mutex);
			state->working = false;
		}
		state->idle.notify_all();
	});
}

void BackgroundTask::finished(const std::function<void()> &done)
{
	m_running = false;

	// Take the waiting request out first: `done` may submit a newer one, which then takes precedence.
	const bool has_next = m_has_next;
	auto next_work = std::move(m_next_work);
	auto next_done = std::move(m_next_done);
	m_has_next = false;
	m_next_work = nullptr;
	m_next_done = nullptr;

	if (done)
		done();

	if (has_next && !m_running)
		start(std::move(next_work), std::move(next_done));
}

void BackgroundTask::wait()
{
	m_has_next = false;
	m_next_work = nullptr;
	m_next_done = nullptr;

	std::unique_lock<std::mutex> lock(m_state->mutex);
	m_state->idle.wait(lock, [this]() { return !m_state->working; });
}

} // namespace phonometrica
