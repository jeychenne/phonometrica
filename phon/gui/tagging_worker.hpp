// Phonometrica — part-of-speech tagging from the user interface, as forced alignment does it (alignment_worker.hpp).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
//   - TaggingWorker runs Tagger::tag() on a list of jobs off the GUI thread;
//   - runTagging() loads the model, then tags in the background with a progress dialog that can cancel. The caller
//     adds the resulting layers to the annotations, in the GUI thread.

#ifndef PHONOMETRICA_TAGGING_WORKER_HPP
#define PHONOMETRICA_TAGGING_WORKER_HPP

#include <atomic>
#include <vector>
#include <QObject>
#include <QString>
#include <phon/application/tagger.hpp>

class QWidget;

namespace phonometrica {

struct TaggingJob
{
	Layer source;
	QString label;      // shown in progress and error messages

	// Filled by the worker.
	Tagger::Result result;
	QString error;
	bool done = false;
};


class TaggingWorker final : public QObject
{
	Q_OBJECT

public:

	// The jobs, tagger and options must outlive the worker; the GUI thread must not touch them until finished().
	TaggingWorker(Tagger &tagger, Tagger::Options opts, std::vector<TaggingJob> &jobs, QObject *parent = nullptr);

	void cancel() { m_cancel = true; }
	bool cancelled() const { return m_cancel; }

public slots:

	void run();

signals:

	void progress(int percent);
	void status(const QString &message);
	void finished();

private:

	Tagger &m_tagger;
	Tagger::Options m_opts;
	std::vector<TaggingJob> &m_jobs;
	std::atomic<bool> m_cancel{ false };
};


// Tag the jobs. Returns false if the user cancelled or the model could not be loaded (an error message has then been
// shown). Otherwise, each job has either a result or an error.
bool runTagging(QWidget *parent, const QString &title, Tagger &tagger, const Tagger::Options &opts,
                std::vector<TaggingJob> &jobs);

// One-paragraph summary of the jobs' results, for a message box.
QString taggingSummary(const std::vector<TaggingJob> &jobs);

} // namespace phonometrica

#endif // PHONOMETRICA_TAGGING_WORKER_HPP
