/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 17/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: runs Transcriber::transcribe() on a thread of its own while the interface stays usable. The object lives on*
 * the GUI thread, which starts it, may cancel it, and reads the results once finished() has been emitted.             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TRANSCRIPTION_WORKER_HPP
#define PHONOMETRICA_TRANSCRIPTION_WORKER_HPP

#include <atomic>
#include <memory>
#include <vector>
#include <QObject>
#include <QString>
#include <QThread>
#include <phon/application/sound.hpp>
#include <phon/application/annotation_data.hpp>
#include <phon/application/transcriber.hpp>

namespace phonometrica {

// The user keeps working while the transcription runs, so its thread must not share anything that the GUI thread may
// change:
//   - the sound is loaded by the constructor, on the GUI thread. The worker thread only reads its samples, which do not
//     change once loaded;
//   - Handle<Sound> has a non-atomic reference count: the handle is copied and released on the GUI thread only, and run()
//     only dereferences it;
//   - strings have non-atomic reference counts too: the worker has its own copy of the options (Options::detached());
//   - the settings and the project belong to the GUI thread: nothing called from run() may read them.
class TranscriptionWorker final : public QObject
{
	Q_OBJECT

public:

	// Loads the sound if needed: throws if it cannot be read.
	TranscriptionWorker(const Handle<Sound> &sound, const Transcriber::Options &opts, QObject *parent = nullptr);

	// Cancels the transcription if it is running, and waits for it to stop.
	~TranscriptionWorker() override;

	void start();

	// Ask the transcription to stop. finished() is emitted once it has, which can take a few seconds with a large model.
	void cancel();

	const Handle<Sound> &sound() const { return m_sound; }

	// The rest is only valid after finished().

	// cancel() was called: whatever the outcome, the user does not want it.
	bool cancelled() const { return m_cancel.load(std::memory_order_relaxed); }
	bool succeeded() const { return m_succeeded; }
	const QString &errorMessage() const { return m_error; }

	const Transcriber::Options &options() const { return m_opts; }
	const Layer &result() const { return m_layer; }
	const Transcriber::Stats &stats() const { return m_stats; }
	bool hasPauseLayer() const { return m_has_pause_layer; }
	const Layer &pauseLayer() const { return m_pause_layer; }
	// With several speakers: one transcription layer per speaker, speaker 1 first (empty otherwise).
	const std::vector<Layer> &speakerLayers() const { return m_speaker_layers; }

signals:

	// 0 to 100 percent.
	void progress(int percent);

	// Emitted once, on the GUI thread, when the thread has ended.
	void finished();

private:

	// Runs on the worker thread.
	void run();

	Handle<Sound>        m_sound;
	Transcriber::Options m_opts;
	std::atomic<bool>    m_cancel{false};
	std::unique_ptr<QThread> m_thread;

	// Results: written by run(), read once the thread has ended.
	Layer   m_layer;
	Transcriber::Stats m_stats;
	Layer   m_pause_layer;
	bool    m_has_pause_layer = false;
	std::vector<Layer> m_speaker_layers;
	QString m_error;
	bool    m_succeeded = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TRANSCRIPTION_WORKER_HPP
