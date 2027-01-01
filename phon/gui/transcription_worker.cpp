// Phonometrica — implementation of transcription_worker.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <new>
#include <phon/gui/transcription_worker.hpp>

namespace phonometrica {

TranscriptionWorker::TranscriptionWorker(const Handle<Sound> &sound, const Transcriber::Options &opts, QObject *parent) :
	QObject(parent), m_sound(sound), m_opts(opts.detached())
{
	m_sound->open();
}

TranscriptionWorker::~TranscriptionWorker()
{
	cancel();
	if (m_thread)
		m_thread->wait();
}

void TranscriptionWorker::start()
{
	if (m_thread)
		return;
	m_thread.reset(QThread::create([this]() { run(); }));
	// Queued: QThread emits it from the thread that ends.
	connect(m_thread.get(), &QThread::finished, this, [this]() {
		m_thread->wait();
		emit finished();
	}, Qt::QueuedConnection);
	m_thread->start();
}

void TranscriptionWorker::cancel()
{
	m_cancel.store(true, std::memory_order_relaxed);
}

void TranscriptionWorker::run()
{
	try
	{
		Transcriber transcriber;
		transcriber.set_cancel_flag(&m_cancel);

		m_layer = transcriber.transcribe(*m_sound, m_opts,
			[this](int percent, const String &) -> bool {
				emit progress(percent);
				return !m_cancel.load(std::memory_order_relaxed);
			});

		m_stats = transcriber.last_stats();
		m_has_pause_layer = transcriber.has_pause_layer();
		if (m_has_pause_layer)
			m_pause_layer = transcriber.pause_layer();
		if (transcriber.has_speaker_layers())
			m_speaker_layers = transcriber.speaker_layers();
		m_succeeded = true;
	}
	catch (std::bad_alloc &)
	{
		m_error = tr("There is not enough memory. Try a smaller model, or close other programs.");
	}
	catch (std::exception &e)
	{
		m_error = QString::fromUtf8(e.what());
	}
}

} // namespace phonometrica
