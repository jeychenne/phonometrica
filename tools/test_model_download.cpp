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
 * Purpose: test of ModelDownloadDialog (phon/gui/model_download.cpp) against a small HTTP server running in the same  *
 * process: complete download, cancel and resume, retry after a dropped connection, a server that ignores range        *
 * requests, wrong checksum, wrong size and a missing file. Runs offscreen; the data and settings folders point to a   *
 * temporary directory. The test stops if the models folder is not there, rather than write to the user's.             *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_model_download                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <filesystem>
#include <functional>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <phon/gui/model_download.hpp>

using namespace phonometrica;

static int failures = 0;

static void check(bool ok, const char *what)
{
	std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok) failures++;
}

// Minimal HTTP/1.1 server with range requests. Paths: /file (normal), /norange (ignores Range), /flaky (drops the
// connection after 1 MB on its first request), anything else: 404.
class TestServer : public QObject
{
public:

	QByteArray data;
	QStringList ranges;   // Range header of each request ("" if none)
	QString lastRange() const { return ranges.isEmpty() ? QString() : ranges.last(); }
	int requests = 0;
	bool flaky_dropped = false;

	explicit TestServer(QByteArray d) : data(std::move(d))
	{
		connect(&m_server, &QTcpServer::newConnection, this, [this]() {
			while (auto *sock = m_server.nextPendingConnection())
				connect(sock, &QTcpSocket::readyRead, this, [this, sock]() { onRequest(sock); });
		});
		m_server.listen(QHostAddress::LocalHost);
	}

	QUrl url(const char *path) const
	{
		return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(QString::fromLatin1(path)));
	}

private:

	void onRequest(QTcpSocket *sock)
	{
		auto buffer = sock->property("buffer").toByteArray() + sock->readAll();
		sock->setProperty("buffer", buffer);
		if (!buffer.contains("\r\n\r\n") || sock->property("handled").toBool()) return;
		sock->setProperty("handled", true);
		requests++;

		auto lines = buffer.left(buffer.indexOf("\r\n\r\n")).split('\n');
		auto path = lines.value(0).split(' ').value(1);
		qint64 from = -1;
		QString range;
		for (auto &line : lines)
			if (line.toLower().startsWith("range:"))
			{
				range = QString::fromLatin1(line.mid(6).trimmed());
				from = line.mid(line.indexOf('=') + 1).split('-').value(0).toLongLong();
			}
		ranges << range;

		qint64 size = data.size();
		QByteArray head;
		qint64 begin = 0, end = size;
		if (path != "/file" && path != "/norange" && path != "/flaky")
		{
			sock->write("HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\nConnection: close\r\n\r\nnot found");
			sock->disconnectFromHost();
			return;
		}
		if (from >= 0 && path != "/norange")
		{
			if (from >= size)
			{
				sock->write("HTTP/1.1 416 Range Not Satisfiable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
				sock->disconnectFromHost();
				return;
			}
			begin = from;
			head = "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes " + QByteArray::number(begin) + "-" +
			       QByteArray::number(size - 1) + "/" + QByteArray::number(size) + "\r\n";
		}
		else
		{
			head = "HTTP/1.1 200 OK\r\n";
		}
		if (path == "/flaky" && !flaky_dropped)
		{
			flaky_dropped = true;
			end = begin + (1 << 20);
		}
		head += "Content-Type: application/octet-stream\r\nContent-Length: " + QByteArray::number(size - begin) +
		        "\r\nConnection: close\r\n\r\n";
		sock->write(head);

		// Send 64 KB every 4 ms (about 16 MB/s), so that there is time to cancel.
		auto *timer = new QTimer(sock);
		auto pos = std::make_shared<qint64>(begin);
		connect(timer, &QTimer::timeout, sock, [this, sock, timer, pos, end]() {
			if (sock->bytesToWrite() > (256 << 10)) return;
			auto n = std::min<qint64>(64 << 10, end - *pos);
			sock->write(data.constData() + *pos, n);
			*pos += n;
			if (*pos >= end)
			{
				timer->stop();
				sock->disconnectFromHost(); // for /flaky, before the end of the file
			}
		});
		connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
		timer->start(4);
	}

	QTcpServer m_server;
};

static ModelDownloadDialog *currentDialog()
{
	for (auto *w : QApplication::topLevelWidgets())
		if (auto *d = qobject_cast<ModelDownloadDialog *>(w); d && d->isVisible())
			return d;
	return nullptr;
}

static QPushButton *button(QWidget *w, const QString &text)
{
	for (auto *b : w->findChildren<QPushButton *>())
		if (b->text() == text) return b;
	return nullptr;
}

static QString dialogText(QWidget *w)
{
	QStringList texts;
	for (auto *l : w->findChildren<QLabel *>()) texts << l->text();
	return texts.join(QStringLiteral(" | "));
}

// Call `step` every 10 ms while a download dialog is open, until it returns true. Delete the returned timer to stop
// earlier.
static QPointer<QTimer> drive(std::function<bool(ModelDownloadDialog *)> step)
{
	auto *timer = new QTimer;
	QObject::connect(timer, &QTimer::timeout, [timer, step]() {
		if (auto *d = currentDialog(); d && step(d))
		{
			timer->stop();
			timer->deleteLater();
		}
	});
	timer->start(10);
	return timer;
}

// Wait until the dialog shows an error (Retry button visible), keep its text in `message`, then run `then`.
static void onFailure(QString *message, std::function<void(ModelDownloadDialog *)> then)
{
	drive([message, then](ModelDownloadDialog *d) {
		auto *retry = button(d, QObject::tr("Retry"));
		if (!retry || !retry->isVisible()) return false;
		*message = dialogText(d);
		then(d);
		return true;
	});
}

static QByteArray fileContents(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// The path without symbolic links, whether it exists or not (macOS gives /tmp for /private/tmp).
static QString canonical(const QString &path)
{
	return QString::fromStdU16String(std::filesystem::weakly_canonical(path.toStdU16String()).generic_u16string());
}

int main(int argc, char *argv[])
{
	QTemporaryDir tmp;
	qputenv("XDG_DATA_HOME", QDir(tmp.path()).filePath("data").toUtf8());
	qputenv("XDG_CONFIG_HOME", QDir(tmp.path()).filePath("config").toUtf8());
#ifdef Q_OS_MACOS
	// macOS ignores these variables, and HOME as well: only this one moves the user's Library folder. The test mode of
	// QStandardPaths would not do: it has no effect if HOME is not the user's real home folder.
	qputenv("CFFIXED_USER_HOME", tmp.path().toUtf8());
#endif
	QApplication app(argc, argv);

	QByteArray data(16 << 20, Qt::Uninitialized);
	QRandomGenerator rng(42);
	rng.fillRange(reinterpret_cast<quint32 *>(data.data()), data.size() / 4);
	auto sha = QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
	TestServer server(data);

	QFile licence(QDir(tmp.path()).filePath("LICENSE-TEST.txt"));
	licence.open(QIODevice::WriteOnly);
	licence.write("TEST LICENCE TEXT\n");
	licence.close();

	auto model = [&](const char *file, const char *path) {
		DownloadableModel m;
		m.name = QStringLiteral("Test model");
		m.file_name = QString::fromLatin1(file);
		m.url = server.url(path);
		m.sha256 = sha;
		m.size = data.size();
		m.source_url = QStringLiteral("https://example.org/original");
		m.notice = QStringLiteral("Converted for testing.");
		m.licence_resource = licence.fileName();
		return m;
	};
	auto dir = ModelDownloadDialog::modelDirectory();
	const bool isolated = canonical(dir).startsWith(canonical(tmp.path()) + '/');
	check(isolated, "models folder is under the data folder");
	if (!isolated)
	{
		std::printf("Stopped: the test would write to %s\n", qPrintable(dir));
		return 1;
	}

	// 1. Complete download.
	{
		auto m = model("a.gguf", "/file");
		auto path = ModelDownloadDialog::download(nullptr, m);
		check(!path.isEmpty() && fileContents(path) == data, "complete download");
		check(!QFile::exists(path + ".part"), "no partial file left");
		auto notice = fileContents(QDir(dir).filePath("a-LICENSE.txt"));
		check(notice.contains("TEST LICENCE TEXT") && notice.contains("https://example.org/original") &&
		      notice.contains("Converted for testing."), "licence notice written next to the model");
		check(ModelDownloadDialog::installedPath(m) == path, "installedPath finds the model");
		int before = server.requests;
		check(ModelDownloadDialog::download(nullptr, m) == path && server.requests == before,
		      "a downloaded model is not fetched again");
	}

	// 2. Cancel, then resume with a range request.
	{
		auto m = model("b.gguf", "/file");
		auto part = QDir(dir).filePath("b.gguf.part");
		drive([part](ModelDownloadDialog *d) {
			if (QFileInfo(part).size() < (3 << 20)) return false;
			d->reject();
			return true;
		});
		auto path = ModelDownloadDialog::download(nullptr, m);
		auto kept = QFileInfo(part).size();
		check(path.isEmpty(), "cancel returns no path");
		check(kept > 0 && kept < data.size(), "cancel keeps the partial file");
		path = ModelDownloadDialog::download(nullptr, m);
		check(server.lastRange().startsWith("bytes=") && server.lastRange().mid(6).split('-').value(0).toLongLong() > 0,
		      "the next download resumes with a range request");
		check(!path.isEmpty() && fileContents(path) == data, "resumed download is complete and intact");
	}

	// 3. Dropped connection, then Retry, which resumes.
	{
		auto m = model("c.gguf", "/flaky");
		QString message;
		onFailure(&message, [](ModelDownloadDialog *d) { button(d, QObject::tr("Retry"))->click(); });
		auto path = ModelDownloadDialog::download(nullptr, m);
		check(message.contains("Retry resumes"), qPrintable("dropped connection reported: " + message));
		check(server.lastRange() == "bytes=1048576-", qPrintable("Retry resumes after 1 MB: " + server.lastRange()));
		check(!path.isEmpty() && fileContents(path) == data, "download completed after Retry");
	}

	// 4. A server that ignores range requests: the partial file is discarded.
	{
		auto m = model("d.gguf", "/norange");
		QDir().mkpath(dir);
		QFile part(QDir(dir).filePath("d.gguf.part"));
		part.open(QIODevice::WriteOnly);
		part.write(QByteArray(1 << 20, 'x'));
		part.close();
		auto path = ModelDownloadDialog::download(nullptr, m);
		check(!path.isEmpty() && fileContents(path) == data, "server without range support: whole file downloaded");
	}

	// 5. Wrong checksum.
	{
		auto m = model("e.gguf", "/file");
		m.sha256 = QByteArray(64, '0');
		QString message;
		onFailure(&message, [](ModelDownloadDialog *d) { d->reject(); });
		auto path = ModelDownloadDialog::download(nullptr, m);
		check(path.isEmpty() && message.contains("checksum"), qPrintable("wrong checksum reported: " + message));
		check(!QFile::exists(QDir(dir).filePath("e.gguf")) && !QFile::exists(QDir(dir).filePath("e.gguf.part")),
		      "damaged file removed");
	}

	// 6. Wrong size.
	{
		auto m = model("f.gguf", "/file");
		m.size = data.size() + 1;
		QString message;
		onFailure(&message, [](ModelDownloadDialog *d) { d->reject(); });
		auto path = ModelDownloadDialog::download(nullptr, m);
		check(path.isEmpty() && message.contains("expected size"), qPrintable("wrong size reported: " + message));
	}

	// 7. Missing file.
	{
		auto m = model("g.gguf", "/missing");
		QString message;
		onFailure(&message, [](ModelDownloadDialog *d) { d->reject(); });
		auto path = ModelDownloadDialog::download(nullptr, m);
		check(path.isEmpty() && message.contains("stopped"), qPrintable("missing file reported: " + message));
	}

	// 8. Cancel while the checksum is being computed (large file not needed: just make sure nothing breaks).
	{
		auto m = model("h.gguf", "/file");
		auto driver = drive([](ModelDownloadDialog *d) {
			if (!dialogText(d).contains("Checking")) return false;
			d->reject();
			return true;
		});
		auto path = ModelDownloadDialog::download(nullptr, m);
		delete driver.data();
		// The check can finish before the dialog is closed: either outcome is fine, as long as a later download works.
		path = ModelDownloadDialog::download(nullptr, m);
		check(!path.isEmpty() && fileContents(path) == data, "download after cancelling the check");
	}

	std::printf(failures ? "%d FAILED\n" : "ALL OK\n", failures);
	return failures ? 1 : 0;
}
