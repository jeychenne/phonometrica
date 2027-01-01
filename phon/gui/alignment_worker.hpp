// Phonometrica — forced alignment from the user interface.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
//   - PronunciationDialog asks for the pronunciation of words missing from the dictionary.
//   - AlignmentWorker runs ForcedAligner::align() on a list of jobs off the GUI thread.
//   - runForcedAlignment() ties them together: load the model and dictionary, ask for missing pronunciations, then
//     align in the background with a progress dialog that can cancel.

#ifndef PHONOMETRICA_ALIGNMENT_WORKER_HPP
#define PHONOMETRICA_ALIGNMENT_WORKER_HPP

#include <atomic>
#include <vector>
#include <QDialog>
#include <QObject>
#include <QString>
#include <QTableWidget>
#include <QCheckBox>
#include <QStringList>
#include <phon/application/annotation.hpp>
#include <phon/application/forced_aligner.hpp>

namespace phonometrica {

struct AlignmentJob
{
	Handle<Sound> sound;
	Layer source;
	QString label;      // shown in progress and error messages

	// Phonemic input: orthographic layer whose words label the word layer (see ForcedAligner::align()).
	Layer word_labels;
	bool has_word_labels = false;

	// Layers with one item per word, whose items are copied onto the aligned words (see ForcedAligner::align()).
	std::vector<Layer> tags;

	// Filled by the worker.
	ForcedAligner::Result result;
	QString error;
	bool done = false;
};


class PronunciationDialog final : public QDialog
{
	Q_OBJECT

public:

	// `suggestions` (espeak-ng's pronunciation of each word, possibly empty) pre-fill the table. `language` is the name
	// of espeak-ng's language, empty if it is not used; `espeak_failed` says that the words are those espeak-ng could
	// not pronounce (rather than words missing from the dictionary).
	PronunciationDialog(QWidget *parent, ForcedAligner &aligner, const std::vector<String> &words,
	                    const std::vector<String> &suggestions, bool espeak_failed, const QString &language,
	                    bool can_save);

	void accept() override;

	// Number of words given a pronunciation.
	int added() const { return m_added; }

private:

	ForcedAligner &m_aligner;
	QTableWidget *m_table;
	QCheckBox *m_save_check;
	int m_added = 0;
};


class AlignmentWorker final : public QObject
{
	Q_OBJECT

public:

	// The jobs, aligner and options must outlive the worker; the GUI thread must not touch them until finished().
	AlignmentWorker(ForcedAligner &aligner, ForcedAligner::Options opts, std::vector<AlignmentJob> &jobs,
	                QObject *parent = nullptr);

	void cancel() { m_cancel = true; }
	bool cancelled() const { return m_cancel; }

public slots:

	void run();

signals:

	void progress(int percent);
	void status(const QString &message);
	void finished();

private:

	ForcedAligner &m_aligner;
	ForcedAligner::Options m_opts;
	std::vector<AlignmentJob> &m_jobs;
	std::atomic<bool> m_cancel{ false };
};


// Align the jobs, asking for missing pronunciations first. Returns false if the user cancelled or nothing could be
// done (an error message has then been shown). On success, each job has either a result or an error.
bool runForcedAlignment(QWidget *parent, ForcedAligner &aligner, const ForcedAligner::Options &opts,
                        std::vector<AlignmentJob> &jobs);

// One-paragraph summary of the jobs' results, for a message box.
QString alignmentSummary(const std::vector<AlignmentJob> &jobs);

// The interval layers of `annot` named in `names` (in that order), for AlignmentJob::tags. The names that are missing
// are added to `missing` if it is not null.
std::vector<Layer> findTagLayers(const Annotation &annot, const std::vector<String> &names, QStringList *missing = nullptr);

} // namespace phonometrica

#endif // PHONOMETRICA_ALIGNMENT_WORKER_HPP
