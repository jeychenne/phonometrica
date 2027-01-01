// Phonometrica — runs a computation on a worker thread on behalf of a widget and hands its result back on the GUI
// thread.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Used by the signal views (pitch, intensity, formants) so that an analysis that takes a tenth of a second or more
// never freezes the interface: the view keeps showing what it has, and the new result replaces it when ready.

#ifndef PHONOMETRICA_BACKGROUND_TASK_HPP
#define PHONOMETRICA_BACKGROUND_TASK_HPP

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <QObject>

namespace phonometrica {

// One stream of background work for one owner.
//
// At most one piece of work runs at a time. Work submitted meanwhile waits, and only the latest one is kept: when the
// view has moved three times while an analysis was running, the two intermediate requests are of no use to anyone.
//
// Threading contract:
//   - run(), wait() and the destructor are called from the owner's thread (the GUI thread);
//   - `work` runs on a pool thread. A running computation cannot be interrupted, so it must only touch data that
//     stays valid and unchanged until it returns: values it captured, and objects the owner keeps alive. The owner
//     guarantees the latter by calling wait() before releasing them (see the destructors of the signal widgets);
//   - `done` runs on the owner's thread, after `work` has returned. It is not called if this object is destroyed
//     first. It may call run() again.
class BackgroundTask final : public QObject
{
public:

	explicit BackgroundTask(QObject *parent = nullptr);

	// Waits for the work in progress, if any.
	~BackgroundTask() override;

	void run(std::function<void()> work, std::function<void()> done);

	// True while work is running or waiting to run.
	bool busy() const { return m_running || m_has_next; }

	// Forget the work that is waiting to run and block until the work in progress has returned. Its `done` is still
	// delivered later (through the event loop), unless this object is destroyed before that.
	void wait();

private:

	void start(std::function<void()> work, std::function<void()> done);
	void finished(const std::function<void()> &done);

	// Shared with the worker, which may outlive this object by a few instructions.
	struct State
	{
		std::mutex mutex;
		std::condition_variable idle;
		bool working = false;
	};

	std::shared_ptr<State> m_state;

	// Owner's thread only.
	bool m_running = false; // work was started and its `done` has not been delivered yet
	bool m_has_next = false;
	std::function<void()> m_next_work, m_next_done;
};

} // namespace phonometrica

#endif // PHONOMETRICA_BACKGROUND_TASK_HPP
