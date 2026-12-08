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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <atomic>
#include <memory>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <phon/gui/model_download.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// Give up when no data arrives for this long (the partial file is kept, so Retry resumes).
static constexpr int TRANSFER_TIMEOUT_MS = 60000;

static QString licencePath(const DownloadableModel &model)
{
	QFileInfo info(QDir(ModelDownloadDialog::modelDirectory()).filePath(model.file_name));
	return info.dir().filePath(info.completeBaseName() + QStringLiteral("-LICENSE.txt"));
}

// Write the licence notice next to the model if it is not there yet.
static bool ensureLicence(const DownloadableModel &model, QString &error)
{
	if (model.licence_resource.isEmpty()) return true;
	auto path = licencePath(model);
	if (QFileInfo::exists(path)) return true;

	QFile res(model.licence_resource);
	if (!res.open(QIODevice::ReadOnly))
	{
		error = QObject::tr("Cannot read the licence text %1").arg(model.licence_resource);
		return false;
	}
	QFile out(path);
	if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
	{
		error = QObject::tr("Cannot write %1: %2").arg(path, out.errorString());
		return false;
	}
	QByteArray text;
	text += model.name.toUtf8() + "\n\n";
	if (!model.notice.isEmpty()) text += model.notice.toUtf8() + "\n\n";
	if (!model.source_url.isEmpty()) text += "Source: " + model.source_url.toUtf8() + "\n";
	text += "Downloaded from: " + model.url.toString().toUtf8() + "\n\n";
	text += QByteArray(80, '-') + "\n\n";
	text += res.readAll();
	if (out.write(text) != text.size())
	{
		error = QObject::tr("Cannot write %1: %2").arg(path, out.errorString());
		return false;
	}
	return true;
}

QString ModelDownloadDialog::modelDirectory()
{
	// Models are large: keep them out of the settings folder (~/.config on Linux, the roaming profile on Windows).
	auto base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
#ifdef Q_OS_LINUX
	auto name = QStringLiteral("phonometrica");
#else
	auto name = QStringLiteral("Phonometrica");
#endif
	return QDir(base).filePath(name + QStringLiteral("/Models"));
}

QString ModelDownloadDialog::installedPath(const DownloadableModel &model)
{
	QFileInfo info(QDir(modelDirectory()).filePath(model.file_name));
	if (!info.isFile()) return QString();
	if (model.size > 0 && info.size() != model.size) return QString();
	return info.absoluteFilePath();
}

QString ModelDownloadDialog::formatSize(qint64 bytes)
{
	return QLocale().formattedDataSize(bytes, bytes < 1000000 ? 0 : 1, QLocale::DataSizeSIFormat);
}

QString ModelDownloadDialog::download(QWidget *parent, const DownloadableModel &model)
{
	if (auto path = installedPath(model); !path.isEmpty())
	{
		QString error;
		if (!ensureLicence(model, error))
			QMessageBox::warning(parent, tr("Download model"), error);
		return path;
	}
	ModelDownloadDialog dlg(parent, model);
	dlg.exec();
	return dlg.resultPath();
}

ModelDownloadDialog::ModelDownloadDialog(QWidget *parent, DownloadableModel model) :
	QDialog(parent), m_model(std::move(model)), m_network(new QNetworkAccessManager(this))
{
	setWindowTitle(tr("Download model"));
	setMinimumWidth(480);

	auto *layout = new QVBoxLayout(this);
	auto size = m_model.size > 0 ? QStringLiteral(" (%1)").arg(formatSize(m_model.size)) : QString();
	auto *title = new QLabel(tr("<b>%1</b>%2<br><small>From %3 to %4</small>")
		.arg(m_model.name.toHtmlEscaped(), size, m_model.url.host().toHtmlEscaped(),
		     QDir::toNativeSeparators(modelDirectory()).toHtmlEscaped()), this);
	title->setTextInteractionFlags(Qt::TextSelectableByMouse);
	title->setWordWrap(true);
	layout->addWidget(title);

	m_bar = new QProgressBar(this);
	m_bar->setRange(0, 1000);
	m_bar->setTextVisible(false);
	layout->addWidget(m_bar);

	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(m_status);

	auto *buttons = new QDialogButtonBox(this);
	m_retry_button = buttons->addButton(tr("Retry"), QDialogButtonBox::ActionRole);
	m_cancel_button = buttons->addButton(QDialogButtonBox::Cancel);
	m_retry_button->hide();
	connect(m_retry_button, &QPushButton::clicked, this, &ModelDownloadDialog::start);
	connect(buttons, &QDialogButtonBox::rejected, this, &ModelDownloadDialog::reject);
	layout->addWidget(buttons);

	QTimer::singleShot(0, this, &ModelDownloadDialog::start);
}

ModelDownloadDialog::~ModelDownloadDialog()
{
	if (m_reply)
	{
		m_cancelled = true;
		m_reply->abort();
	}
}

QString ModelDownloadDialog::finalPath() const
{
	return QDir(modelDirectory()).filePath(m_model.file_name);
}

QString ModelDownloadDialog::partialPath() const
{
	return finalPath() + QStringLiteral(".part");
}

void ModelDownloadDialog::setState(State s)
{
	m_state = s;
	m_retry_button->setVisible(s == State::Failed);
	m_cancel_button->setText(s == State::Failed ? tr("Close") : tr("Cancel"));
}

void ModelDownloadDialog::start()
{
	m_cancelled = false;
	Theme::setTone(m_status, TextTone::Normal);
	m_bar->setRange(0, 1000);
	setState(State::Downloading);

	if (!m_model.url.isValid() || m_model.url.isEmpty())
	{
		fail(tr("No download location is set for this model."), false);
		return;
	}
	auto dir = modelDirectory();
	if (!QDir().mkpath(dir))
	{
		fail(tr("Cannot create the folder %1").arg(QDir::toNativeSeparators(dir)), false);
		return;
	}

	m_file.setFileName(partialPath());
	if (!m_file.open(QIODevice::ReadWrite | QIODevice::Append))
	{
		fail(tr("Cannot write %1: %2").arg(QDir::toNativeSeparators(partialPath()), m_file.errorString()), false);
		return;
	}
	m_offset = m_file.size();
	m_expected = m_model.size;
	if (m_model.size > 0 && m_offset > m_model.size)
	{
		m_file.resize(0);
		m_offset = 0;
	}
	if (m_model.size > 0 && m_offset == m_model.size)
	{
		// A previous download was complete but not verified (e.g. cancelled while checking).
		m_file.close();
		verify();
		return;
	}

	if (m_model.size > 0)
	{
		QStorageInfo storage(dir);
		auto needed = m_model.size - m_offset;
		if (storage.isValid() && storage.bytesAvailable() >= 0 && storage.bytesAvailable() < needed)
		{
			m_file.close();
			fail(tr("Not enough disk space in %1: %2 needed, %3 available.")
				.arg(QDir::toNativeSeparators(dir), formatSize(needed), formatSize(storage.bytesAvailable())), false);
			return;
		}
	}

	QNetworkRequest request(m_model.url);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Phonometrica"));
	request.setTransferTimeout(TRANSFER_TIMEOUT_MS);
	if (m_offset > 0)
		request.setRawHeader("Range", "bytes=" + QByteArray::number(m_offset) + "-");

	m_reply = m_network->get(request);
	connect(m_reply, &QNetworkReply::readyRead, this, &ModelDownloadDialog::onReadyRead);
	connect(m_reply, &QNetworkReply::finished, this, &ModelDownloadDialog::onFinished);
	connect(m_reply, &QNetworkReply::downloadProgress, this, &ModelDownloadDialog::onProgress);

	m_clock.start();
	m_clock_bytes = 0;
	m_speed = 0;
	if (m_offset > 0)
	{
		m_status->setText(tr("Resuming after %1...").arg(formatSize(m_offset)));
		onProgress(0, -1);
	}
	else
	{
		m_status->setText(tr("Connecting..."));
		m_bar->setValue(0);
	}
}

void ModelDownloadDialog::onReadyRead()
{
	if (!m_reply || m_state != State::Downloading) return;
	int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

	if (status != 200 && status != 206)
	{
		m_reply->readAll(); // error page: the error is reported when the reply finishes
		return;
	}

	if (m_reply->property("phon_checked").isNull())
	{
		// First data of this reply: check that it fits with what is already on disk.
		m_reply->setProperty("phon_checked", true);
		qint64 total = -1;
		if (status == 206)
		{
			// "Content-Range: bytes <first>-<last>/<total>"
			auto range = m_reply->rawHeader("Content-Range");
			auto space = range.indexOf(' '), dash = range.indexOf('-'), slash = range.indexOf('/');
			bool ok = space > 0 && dash > space && slash > dash;
			qint64 first = ok ? range.mid(space + 1, dash - space - 1).toLongLong(&ok) : -1;
			if (!ok || first != m_offset)
			{
				fail(tr("The server sent an unexpected part of the file. Please try again."), true);
				return;
			}
			bool ok_total;
			total = range.mid(slash + 1).toLongLong(&ok_total);
			if (!ok_total) total = -1;
		}
		else
		{
			// The server ignored the range request and sends the whole file.
			if (m_offset > 0)
			{
				m_file.resize(0);
				m_offset = 0;
			}
			total = m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
			if (total <= 0) total = -1;
		}
		if (total > 0)
		{
			if (m_model.size > 0 && total != m_model.size)
			{
				fail(tr("The file on the server does not have the expected size (%1 bytes instead of %2). "
				        "It may have been moved or replaced.").arg(QLocale().toString(total),
				                                                   QLocale().toString(m_model.size)), true);
				return;
			}
			m_expected = total;
		}
	}

	auto data = m_reply->readAll();
	if (m_file.write(data) != data.size())
		fail(tr("Cannot write %1: %2").arg(QDir::toNativeSeparators(partialPath()), m_file.errorString()), false);
}

void ModelDownloadDialog::onProgress(qint64 received, qint64)
{
	if (m_state != State::Downloading) return;
	if (received < 0) received = 0;
	qint64 have = m_offset + received;

	// Refresh about twice a second.
	auto ms = m_clock.elapsed();
	if (received > 0 && ms < 500 && have != m_expected) return;
	if (ms >= 500)
	{
		double speed = double(received - m_clock_bytes) * 1000.0 / double(ms);
		m_speed = m_speed > 0 ? 0.8 * m_speed + 0.2 * speed : speed;
		m_clock_bytes = received;
		m_clock.restart();
	}

	if (m_expected > 0)
	{
		m_bar->setRange(0, 1000);
		m_bar->setValue(int(1000.0 * double(have) / double(m_expected)));
		auto text = tr("%1 of %2").arg(formatSize(have), formatSize(m_expected));
		if (m_speed > 0)
		{
			auto left = qint64(double(m_expected - have) / m_speed);
			if (left >= 5)
				text += tr(" (%1/s, about %2 left)").arg(formatSize(qint64(m_speed)),
					left >= 120 ? tr("%1 min").arg((left + 30) / 60) : tr("%1 s").arg(left));
			else
				text += tr(" (%1/s)").arg(formatSize(qint64(m_speed)));
		}
		m_status->setText(text);
	}
	else if (received > 0)
	{
		m_bar->setRange(0, 0);
		m_status->setText(formatSize(have));
	}
}

void ModelDownloadDialog::onFinished()
{
	auto *reply = m_reply.data();
	if (!reply) return;
	reply->deleteLater();
	m_reply.clear();
	if (m_state != State::Downloading || m_cancelled)
	{
		m_file.close();
		return;
	}

	// Collect any data that arrived with the end of the reply.
	if (reply->bytesAvailable() > 0)
	{
		m_reply = reply;
		onReadyRead();
		m_reply.clear();
		if (m_state != State::Downloading) return;
	}
	m_file.flush();
	auto have = m_file.size();
	m_file.close();

	if (reply->error() != QNetworkReply::NoError)
	{
		int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		if (status == 416)
		{
			// What is on disk does not fit the file on the server: start again from the beginning.
			fail(tr("The partial download does not match the file on the server. Please try again."), true);
			return;
		}
		auto msg = reply->error() == QNetworkReply::OperationCanceledError ? tr("no data received for a minute")
		                                                                    : reply->errorString();
		fail(tr("The download stopped: %1").arg(msg) + (have > 0 ? QStringLiteral("\n") +
		     tr("Retry resumes from %1.").arg(formatSize(have)) : QString()), false);
		return;
	}
	if (m_expected > 0 && have != m_expected)
	{
		fail(tr("The download is incomplete (%1 of %2). Retry resumes it.").arg(formatSize(have), formatSize(m_expected)),
		     false);
		return;
	}
	verify();
}

void ModelDownloadDialog::verify()
{
	setState(State::Verifying);
	m_bar->setRange(0, 0);
	m_status->setText(tr("Checking the file..."));

	if (m_model.sha256.isEmpty())
	{
		onVerified(QByteArray());
		return;
	}

	// Hashing a large file takes a few seconds: do it in a thread. The thread owns copies of everything it uses and
	// deletes itself, so the dialog can be closed while it runs.
	auto result = std::make_shared<QByteArray>();
	auto path = partialPath();
	auto *thread = QThread::create([path, result]() {
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly)) return;
		QCryptographicHash hash(QCryptographicHash::Sha256);
		if (hash.addData(&file)) *result = hash.result().toHex();
	});
	connect(thread, &QThread::finished, thread, &QObject::deleteLater);
	connect(thread, &QThread::finished, this, [this, result]() {
		if (m_state == State::Verifying) onVerified(*result);
	});
	thread->start();
}

void ModelDownloadDialog::onVerified(const QByteArray &digest)
{
	if (!m_model.sha256.isEmpty() && digest.compare(m_model.sha256, Qt::CaseInsensitive) != 0)
	{
		fail(digest.isEmpty() ? tr("Cannot read the downloaded file %1.").arg(QDir::toNativeSeparators(partialPath()))
		                      : tr("The downloaded file is damaged (its checksum is wrong). Please try again."), true);
		return;
	}

	auto target = finalPath();
	if (QFileInfo::exists(target)) QFile::remove(target);
	if (!QFile::rename(partialPath(), target))
	{
		fail(tr("Cannot rename %1 to %2").arg(QDir::toNativeSeparators(partialPath()),
		                                      QDir::toNativeSeparators(target)), false);
		return;
	}
	QString error;
	if (!ensureLicence(m_model, error))
		QMessageBox::warning(this, windowTitle(), error);

	m_result = target;
	setState(State::Done);
	QDialog::accept();
}

void ModelDownloadDialog::fail(const QString &message, bool discard_partial)
{
	setState(State::Failed);
	if (m_reply)
	{
		auto *reply = m_reply.data();
		m_reply.clear();
		reply->disconnect(this);
		reply->abort();
		reply->deleteLater();
	}
	if (m_file.isOpen()) m_file.close();
	if (discard_partial) QFile::remove(partialPath());

	m_bar->setRange(0, 1000);
	m_bar->setValue(0);
	Theme::setTone(m_status, TextTone::Error);
	m_status->setText(message);
}

void ModelDownloadDialog::reject()
{
	if (m_state == State::Downloading && m_reply)
	{
		// The partial file is kept: the next download resumes from it.
		m_cancelled = true;
		auto *reply = m_reply.data();
		m_reply.clear();
		reply->disconnect(this);
		reply->abort();
		reply->deleteLater();
		m_file.close();
	}
	setState(State::Idle);
	QDialog::reject();
}

} // namespace phonometrica
