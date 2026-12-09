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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QApplication>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QThread>
#include <QVBoxLayout>
#include <phon/application/g2p.hpp>
#include <phon/gui/alignment_worker.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static QString qstr(const String &s) { return QString::fromUtf8(s.data(), int(s.size())); }
static String pstr(const QString &s) { return String(s.toUtf8().constData()); }

//----------------------------------------------------------------------------------------------------------------------
// PronunciationDialog
//----------------------------------------------------------------------------------------------------------------------

PronunciationDialog::PronunciationDialog(QWidget *parent, ForcedAligner &aligner, const std::vector<String> &words,
                                         const std::vector<String> &suggestions, bool espeak_failed,
                                         const QString &language, bool can_save) :
	QDialog(parent), m_aligner(aligner)
{
	setWindowTitle(tr("Unknown words"));
	setMinimumSize(520, 460);
	auto *layout = new QVBoxLayout(this);

	const QString how = tr("Pronunciations are written in IPA, with or without spaces between phones; put optional "
	                       "phones in parentheses, as in <i>p(ə)ti</i>.");
	QString text;
	if (espeak_failed)
		text = tr("espeak-ng (%1) could not pronounce these words. Type their pronunciation. %2 Intervals with words "
		          "left empty are not aligned.").arg(language.toHtmlEscaped(), how);
	else if (!language.isEmpty())
		text = tr("These words are not in the pronunciation dictionary. The pronunciations suggested by espeak-ng (%1) "
		          "are filled in: check them and correct them if needed. %2 Intervals with words left empty are not "
		          "aligned.").arg(language.toHtmlEscaped(), how);
	else
		text = tr("These words are not in the pronunciation dictionary. Type their pronunciation. %1 Intervals with "
		          "words left empty are not aligned.").arg(how);
	auto *intro = new QLabel(text, this);
	intro->setWordWrap(true);
	layout->addWidget(intro);

	m_table = new QTableWidget(int(words.size()), 2, this);
	m_table->setHorizontalHeaderLabels({ tr("Word"), tr("Pronunciation") });
	m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	m_table->horizontalHeader()->setStretchLastSection(true);
	m_table->verticalHeader()->setVisible(false);
	for (int i = 0; i < int(words.size()); i++)
	{
		auto *w = new QTableWidgetItem(qstr(words[size_t(i)]));
		w->setFlags(w->flags() & ~Qt::ItemIsEditable);
		m_table->setItem(i, 0, w);
		auto *pron = new QTableWidgetItem();
		if (size_t(i) < suggestions.size() && !suggestions[size_t(i)].empty())
		{
			pron->setText(qstr(suggestions[size_t(i)]));
			pron->setToolTip(tr("Suggested by espeak-ng"));
		}
		m_table->setItem(i, 1, pron);
	}
	layout->addWidget(m_table, 1);

	auto *inv_label = new QLabel(tr("Symbols known to the model:"), this);
	layout->addWidget(inv_label);
	auto *inventory = new QPlainTextEdit(this);
	inventory->setReadOnly(true);
	inventory->setMaximumHeight(70);
	QStringList symbols;
	for (auto &s : aligner.inventory()) symbols << qstr(s);
	inventory->setPlainText(symbols.join(QStringLiteral("  ")));
	layout->addWidget(inventory);

	m_save_check = new QCheckBox(tr("Remember these pronunciations"), this);
	m_save_check->setChecked(can_save);
	m_save_check->setEnabled(can_save);
	layout->addWidget(m_save_check);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Continue"));
	connect(buttons, &QDialogButtonBox::accepted, this, &PronunciationDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);
	m_table->setFocus();
	if (m_table->rowCount() > 0) m_table->setCurrentCell(0, 1);
}

void PronunciationDialog::accept()
{
	// Check every entry before saving any, so that a mistake does not leave half of them in the user dictionary.
	// Valid entries are added to the aligner's memory in this pass, and written to the file in the second one.
	QStringList problems;
	for (int i = 0; i < m_table->rowCount(); i++)
	{
		auto pron = m_table->item(i, 1)->text().trimmed();
		m_table->item(i, 1)->setBackground(QBrush());
		if (pron.isEmpty()) continue;
		std::vector<String> unknown;
		if (!m_aligner.add_pronunciation(pstr(m_table->item(i, 0)->text()), pstr(pron), false, &unknown))
		{
			QStringList u;
			for (auto &s : unknown) u << qstr(s);
			problems << QString("%1: %2").arg(m_table->item(i, 0)->text(), u.join(", "));
			// The theme's error colour, faded so that the text stays readable.
			QColor error = Theme::color(ThemeRole::Error);
			error.setAlphaF(0.35);
			m_table->item(i, 1)->setBackground(error);
		}
	}
	if (!problems.isEmpty())
	{
		QMessageBox::warning(this, windowTitle(),
			tr("Some symbols are not known to the model:\n%1").arg(problems.join('\n')));
		return;
	}

	m_added = 0;
	for (int i = 0; i < m_table->rowCount(); i++)
	{
		auto pron = m_table->item(i, 1)->text().trimmed();
		if (pron.isEmpty()) continue;
		if (m_save_check->isChecked())
			m_aligner.add_pronunciation(pstr(m_table->item(i, 0)->text()), pstr(pron), true);
		m_added++;
	}
	QDialog::accept();
}


//----------------------------------------------------------------------------------------------------------------------
// AlignmentWorker
//----------------------------------------------------------------------------------------------------------------------

AlignmentWorker::AlignmentWorker(ForcedAligner &aligner, ForcedAligner::Options opts, std::vector<AlignmentJob> &jobs,
                                 QObject *parent) :
	QObject(parent), m_aligner(aligner), m_opts(std::move(opts)), m_jobs(jobs)
{ }

void AlignmentWorker::run()
{
	const int n = int(m_jobs.size());
	for (int i = 0; i < n && !m_cancel; i++)
	{
		auto &job = m_jobs[size_t(i)];
		emit status(n > 1 ? tr("Aligning %1 (%2 of %3)...").arg(job.label).arg(i + 1).arg(n)
		                  : tr("Aligning %1...").arg(job.label));
		try
		{
			std::vector<const Layer *> tags;
			for (auto &t : job.tags) tags.push_back(&t);
			job.result = m_aligner.align(*job.sound, job.source, m_opts, [this, i, n](int pct, const String &) {
				emit progress((100 * i + pct) / n);
				return !m_cancel.load();
			}, job.has_word_labels ? &job.word_labels : nullptr, tags);
			job.done = true;
		}
		catch (std::exception &e)
		{
			if (m_cancel) break;
			job.error = QString::fromUtf8(e.what());
		}
	}
	emit finished();
}


//----------------------------------------------------------------------------------------------------------------------
// Running alignment
//----------------------------------------------------------------------------------------------------------------------

bool runForcedAlignment(QWidget *parent, ForcedAligner &aligner, const ForcedAligner::Options &opts,
                        std::vector<AlignmentJob> &jobs)
{
	const QString title = QObject::tr("Align transcription");

	QApplication::setOverrideCursor(Qt::WaitCursor);
	try
	{
		aligner.prepare(opts);
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		QMessageBox::critical(parent, title, QString::fromUtf8(e.what()));
		return false;
	}

	std::vector<String> texts;
	for (auto &job : jobs)
		for (auto &ev : job.source.events)
			if (!ev.text.empty()) texts.push_back(ev.text);
	auto missing = aligner.find_missing(texts);
	QApplication::restoreOverrideCursor();

	if (!missing.symbols.empty())
	{
		QStringList s;
		for (auto &x : missing.symbols) s << qstr(x);
		auto answer = QMessageBox::question(parent, title,
			QObject::tr("These phone symbols are not known to the acoustic model: %1\n\n"
			            "Intervals that contain them will not be aligned. Continue?").arg(s.join("  ")),
			QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Yes);
		if (answer != QMessageBox::Yes)
			return false;
	}

	if (!missing.words.empty())
	{
		auto language = opts.language.empty() || opts.input == ForcedAligner::Input::Phones
		                ? QString() : QString::fromStdString(g2p::language_name(std::string(opts.language.data(), size_t(opts.language.size()))));
		const bool espeak_failed = opts.input == ForcedAligner::Input::Espeak ||
		                           (opts.input == ForcedAligner::Input::Dictionary && !opts.language.empty() && opts.espeak_fallback);
		PronunciationDialog dlg(parent, aligner, missing.words, missing.suggestions, espeak_failed, language,
		                        !opts.user_dictionary_path.empty());
		if (dlg.exec() != QDialog::Accepted)
			return false;
	}

	QThread thread;
	AlignmentWorker worker(aligner, opts, jobs);
	worker.moveToThread(&thread);

	QProgressDialog progress(QObject::tr("Loading..."), QString(), 0, 100, parent);
	progress.setWindowTitle(title);
	progress.setWindowModality(Qt::ApplicationModal);
	progress.setMinimumDuration(0);
	progress.setAutoClose(false);
	progress.setAutoReset(false);
	progress.setMinimumWidth(420);
	progress.setValue(0);

	auto *cancel = new QPushButton(QObject::tr("Cancel"));
	progress.setCancelButton(cancel);
	QObject::disconnect(cancel, &QPushButton::clicked, &progress, &QProgressDialog::cancel);
	QObject::connect(cancel, &QPushButton::clicked, &progress, [&worker, &progress, cancel]() {
		worker.cancel();
		cancel->setEnabled(false);
		progress.setLabelText(QObject::tr("Canceling..."));
	});

	QObject::connect(&thread, &QThread::started, &worker, &AlignmentWorker::run);
	QObject::connect(&worker, &AlignmentWorker::progress, &progress, &QProgressDialog::setValue);
	QObject::connect(&worker, &AlignmentWorker::status, &progress, [&progress, &worker](const QString &msg) {
		if (!worker.cancelled()) progress.setLabelText(msg);
	});
	QObject::connect(&worker, &AlignmentWorker::finished, &progress, &QProgressDialog::accept, Qt::QueuedConnection);

	thread.start();
	progress.exec();
	thread.quit();
	thread.wait();

	return !worker.cancelled();
}

QString alignmentSummary(const std::vector<AlignmentJob> &jobs)
{
	int aligned = 0, problems = 0, review = 0, failed = 0, labelled = 0, mismatches = 0, tagged = 0, untagged = 0;
	bool tags = false;
	double audio = 0, compute = 0;
	QStringList details;
	for (auto &job : jobs)
	{
		if (!job.done)
		{
			failed++;
			details << QString("%1: %2").arg(job.label, job.error);
			continue;
		}
		aligned += job.result.aligned;
		problems += int(job.result.problems.size());
		labelled += job.result.labelled;
		mismatches += int(job.result.label_mismatches.size());
		tagged += job.result.tagged;
		untagged += int(job.result.tag_mismatches.size());
		tags = tags || !job.result.tags.empty();
		review += job.result.low_confidence;
		audio += job.result.audio_seconds;
		compute += job.result.compute_seconds;
		for (auto &p : job.result.problems)
		{
			if (details.size() >= 12) break;
			details << QString("%1 [%2–%3 s] %4: %5").arg(job.label).arg(p.start, 0, 'f', 2).arg(p.end, 0, 'f', 2)
			                                     .arg(qstr(p.text).left(40), qstr(p.message));
		}
		for (auto &p : job.result.label_mismatches)
		{
			if (details.size() >= 12) break;
			details << QObject::tr("%1 [%2–%3 s] IPA words kept: %4").arg(job.label).arg(p.start, 0, 'f', 2)
			               .arg(p.end, 0, 'f', 2).arg(qstr(p.message));
		}
		for (auto &p : job.result.tag_mismatches)
		{
			if (details.size() >= 12) break;
			details << QObject::tr("%1 [%2–%3 s] words not tagged: %4").arg(job.label).arg(p.start, 0, 'f', 2)
			               .arg(p.end, 0, 'f', 2).arg(qstr(p.message));
		}
	}

	QString msg = QObject::tr("%n interval(s) aligned", nullptr, aligned);
	if (audio > 0)
		msg += QObject::tr(" (%1 s of speech in %2 s)").arg(audio, 0, 'f', 1).arg(compute, 0, 'f', 1);
	msg += ".";
	if (review > 0)
		msg += QObject::tr("\n%n phone(s) marked for checking.", nullptr, review);
	if (problems > 0)
		msg += QObject::tr("\n%n interval(s) could not be aligned.", nullptr, problems);
	if (labelled > 0 || mismatches > 0)
		msg += QObject::tr("\nOrthographic word labels in %1 interval(s).").arg(labelled);
	if (mismatches > 0)
		msg += QObject::tr("\n%n interval(s) kept their IPA words: their number of words differs from the "
		                   "orthographic layer.", nullptr, mismatches);
	if (tags)
		msg += QObject::tr("\nWords tagged in %1 interval(s).").arg(tagged);
	if (untagged > 0)
		msg += QObject::tr("\n%n interval(s) without tags: the number of items differs from the number of words.",
		                   nullptr, untagged);
	if (failed > 0)
		msg += QObject::tr("\n%n file(s) failed.", nullptr, failed);
	if (!details.isEmpty())
		msg += "\n\n" + details.join('\n');
	return msg;
}

std::vector<Layer> findTagLayers(const Annotation &annot, const std::vector<String> &names, QStringList *missing)
{
	std::vector<Layer> out;
	for (auto &name : names)
	{
		bool found = false;
		for (intptr_t i = 0; i < annot.layer_count() && !found; i++)
		{
			if (!annot.layer_has_instants(i) && annot.get_layer_label(i) == name)
			{
				out.push_back(annot.layers()[i]);
				found = true;
			}
		}
		if (!found && missing) *missing << qstr(name);
	}
	return out;
}

} // namespace phonometrica
