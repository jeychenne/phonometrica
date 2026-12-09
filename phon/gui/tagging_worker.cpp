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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QApplication>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QThread>
#include <phon/gui/tagging_worker.hpp>

namespace phonometrica {

TaggingWorker::TaggingWorker(Tagger &tagger, Tagger::Options opts, std::vector<TaggingJob> &jobs, QObject *parent) :
	QObject(parent), m_tagger(tagger), m_opts(std::move(opts)), m_jobs(jobs)
{ }

void TaggingWorker::run()
{
	const int n = int(m_jobs.size());
	for (int i = 0; i < n && !m_cancel; i++)
	{
		auto &job = m_jobs[size_t(i)];
		emit status(n > 1 ? tr("Tagging %1 (%2 of %3)...").arg(job.label).arg(i + 1).arg(n)
		                  : tr("Tagging %1...").arg(job.label));
		try
		{
			job.result = m_tagger.tag(job.source, m_opts,
			                          [this, i, n](int pct) { emit progress((100 * i + pct) / n); },
			                          [this]() { return m_cancel.load(); });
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

bool runTagging(QWidget *parent, const QString &title, Tagger &tagger, const Tagger::Options &opts,
                std::vector<TaggingJob> &jobs)
{
	QApplication::setOverrideCursor(Qt::WaitCursor);
	try
	{
		tagger.prepare(opts);
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		QMessageBox::critical(parent, title, QString::fromUtf8(e.what()));
		return false;
	}
	QApplication::restoreOverrideCursor();

	QThread thread;
	TaggingWorker worker(tagger, opts, jobs);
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

	QObject::connect(&thread, &QThread::started, &worker, &TaggingWorker::run);
	QObject::connect(&worker, &TaggingWorker::progress, &progress, &QProgressDialog::setValue);
	QObject::connect(&worker, &TaggingWorker::status, &progress, [&progress, &worker](const QString &msg) {
		if (!worker.cancelled()) progress.setLabelText(msg);
	});
	QObject::connect(&worker, &TaggingWorker::finished, &progress, &QProgressDialog::accept, Qt::QueuedConnection);

	thread.start();
	progress.exec();
	thread.quit();
	thread.wait();

	return !worker.cancelled();
}

QString taggingSummary(const std::vector<TaggingJob> &jobs)
{
	int words = 0, tagged = 0, failed = 0;
	QStringList details;
	for (auto &job : jobs)
	{
		if (!job.done)
		{
			failed++;
			details << QString("%1: %2").arg(job.label, job.error);
			continue;
		}
		tagged++;
		words += job.result.words;
	}
	QString msg = QObject::tr("%n word(s) tagged", nullptr, words);
	if (jobs.size() > 1)
		msg += QObject::tr(" in %n annotation(s)", nullptr, tagged);
	msg += ".";
	if (failed > 0)
		msg += QObject::tr("\n%n annotation(s) could not be tagged.", nullptr, failed);
	if (!details.isEmpty())
		msg += "\n\n" + details.join('\n');
	return msg;
}

} // namespace phonometrica
