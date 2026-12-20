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
 * Purpose: download a model file (acoustic model for forced alignment, whisper models) into the user's models folder, *
 * with progress, cancel, resume after a cancel or a network error, and a SHA-256 check. The data is first written to  *
 * "<file>.part", which is renamed once the checksum matches, so a model file in the folder is always complete. A      *
 * licence notice can be written next to the model.                                                                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_MODEL_DOWNLOAD_HPP
#define PHONOMETRICA_MODEL_DOWNLOAD_HPP

#include <QDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QPointer>
#include <QUrl>

class QLabel;
class QNetworkAccessManager;
class QNetworkReply;
class QProgressBar;
class QPushButton;

namespace phonometrica {

struct DownloadableModel
{
	QString name;              // shown to the user, e.g. "wav2vec2 XLSR-53 espeak (f16)"
	QString file_name;         // name of the file in the models folder
	QUrl url;                  // where the file is fetched from
	QByteArray sha256;         // expected digest in hexadecimal (lower case); empty: no check
	qint64 size = 0;           // expected size in bytes; 0 if unknown

	// Licence notice, written to "<file_name without extension>-LICENSE.txt" next to the model. Nothing is written if
	// both notice and licence_resource are empty.
	QString source_url;        // where the original model comes from
	QString notice;            // attribution and description of the changes, written before the licence text
	QString licence_resource;  // Qt resource with the full licence text, e.g. ":/licenses/Apache-2.0.txt"
};

class ModelDownloadDialog final : public QDialog
{
	Q_OBJECT

public:

	// Download `model` into modelDirectory() and return the path of the file, or an empty string if the user cancelled
	// or the download failed (the user has seen the error). A file that is already there and complete is not
	// downloaded again.
	static QString download(QWidget *parent, const DownloadableModel &model);

	// Folder where downloaded models are stored (created on demand).
	static QString modelDirectory();

	// Path of `model` in modelDirectory() if it has been downloaded, otherwise an empty string.
	static QString installedPath(const DownloadableModel &model);

	// Size in human-readable form ("658 MB").
	static QString formatSize(qint64 bytes);

	ModelDownloadDialog(QWidget *parent, DownloadableModel model);
	~ModelDownloadDialog() override;

	QString resultPath() const { return m_result; }

	void reject() override;

private slots:

	void start();
	void onReadyRead();
	void onFinished();
	void onProgress(qint64 received, qint64 total);

private:

	enum class State { Idle, Downloading, Verifying, Failed, Done };

	QString finalPath() const;
	QString partialPath() const;
	void fail(const QString &message, bool discard_partial);
	void verify();
	void onVerified(const QByteArray &digest);
	void setState(State s);

	DownloadableModel m_model;
	State m_state = State::Idle;
	QNetworkAccessManager *m_network;
	QPointer<QNetworkReply> m_reply;
	QFile m_file;
	qint64 m_offset = 0;        // bytes already on disk when the request was sent
	qint64 m_expected = 0;      // total size of the file, once known
	bool m_cancelled = false;
	QElapsedTimer m_clock;
	qint64 m_clock_bytes = 0;   // bytes received when the speed was last measured
	double m_speed = 0;         // bytes per second, smoothed
	QString m_result;

	QLabel *m_status;
	QProgressBar *m_bar;
	QPushButton *m_retry_button;
	QPushButton *m_cancel_button;
};

} // namespace phonometrica

#endif // PHONOMETRICA_MODEL_DOWNLOAD_HPP
