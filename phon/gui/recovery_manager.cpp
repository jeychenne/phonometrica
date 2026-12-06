/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>
#include <QWidget>
#include <phon/gui/recovery_manager.hpp>
#include <phon/gui/annotation_view.hpp>
#include <phon/gui/note_view.hpp>
#include <phon/gui/script_view.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/conc/concordance_view.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/conc/concordance.hpp>
#include <algorithm>
#include <phon/application/project.hpp>
#include <phon/application/sound.hpp>
#include <phon/application/settings.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

static const QString lock_name = QStringLiteral("session.lock");
static const QString index_name = QStringLiteral("index.json");

static QString toQString(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

static String toString(const QString &s)
{
	auto bytes = s.toUtf8();
	return String(bytes.constData(), bytes.size());
}

// A lock that a live session holds forever, and that a dead session's lock never blocks: no staleness by age, only
// by the death of the process that holds it.
static std::unique_ptr<QLockFile> makeLock(const QString &dir)
{
	auto lock = std::make_unique<QLockFile>(QDir(dir).filePath(lock_name));
	lock->setStaleLockTime(0);
	return lock;
}


RecoveryManager::RecoveryManager(QWidget *window) :
	QObject(window), m_window(window)
{
	m_root = QDir(toQString(Settings::settings_directory())).filePath(QStringLiteral("Recovery"));
	QString name = QStringLiteral("session-%1-%2").arg(QCoreApplication::applicationPid())
	                                              .arg(QDateTime::currentMSecsSinceEpoch());
	QString dir = QDir(m_root).filePath(name);

	// Without a folder of its own (read-only settings directory...), the session keeps no copies.
	if (QDir().mkpath(dir))
	{
		m_lock = makeLock(dir);
		if (m_lock->tryLock(0))
			m_dir = dir;
		else
			m_lock.reset();
	}

	m_timer.setInterval(IntervalMs);
	connect(&m_timer, &QTimer::timeout, this, &RecoveryManager::update);
	if (!m_dir.isEmpty())
		m_timer.start();

	m_soon.setSingleShot(true);
	m_soon.setInterval(2000);
	connect(&m_soon, &QTimer::timeout, this, &RecoveryManager::update);
}

RecoveryManager::~RecoveryManager()
{
	finish();
}

void RecoveryManager::finish()
{
	m_timer.stop();
	m_soon.stop();
	for (auto &held : m_held)
		held.second->unlock();
	m_held.clear();

	if (!m_dir.isEmpty())
	{
		m_lock->unlock();
		m_lock.reset();
		QDir(m_dir).removeRecursively();
		m_dir.clear();
	}
}

void RecoveryManager::scheduleUpdate()
{
	if (!m_dir.isEmpty() && !m_soon.isActive())
		m_soon.start();
}

int RecoveryManager::idFor(const View *view)
{
	auto it = m_ids.find(view);
	if (it != m_ids.end())
		return it.value();
	int id = m_next_id++;
	m_ids.insert(view, id);
	return id;
}

void RecoveryManager::update()
{
	if (m_dir.isEmpty())
		return;

	QDir dir(m_dir);
	QJsonArray entries;
	QSet<QString> keep;
	auto views = m_window->findChildren<View *>();

	// Views closed since the last update.
	QSet<const View *> alive(views.begin(), views.end());
	for (auto it = m_ids.begin(); it != m_ids.end();)
	{
		if (!alive.contains(it.key()))
		{
			m_written.remove(it.value());
			it = m_ids.erase(it);
		}
		else
		{
			++it;
		}
	}

	// Analyses last: one whose data is an unsaved concordance refers to the copy of that concordance.
	std::stable_partition(views.begin(), views.end(), [](View *v) { return !qobject_cast<AnalysisView *>(v); });
	std::map<const Concordance *, QString> concordance_copies;

	// A document copied in its own format, only when it changed since its last copy (its change count, `revision`,
	// is different). Written next to the copy, then renamed over it: a crash while writing leaves the previous copy.
	auto copyDocument = [&](Document *doc, const QString &name, const QByteArray &revision, QDateTime &saved) -> bool {
		QString file = dir.filePath(name);
		auto written = m_document_copies.find(name);
		if (written != m_document_copies.end() && written->hash == revision && QFile::exists(file))
		{
			saved = written->time;
			return true;
		}
		QString temp = file + QStringLiteral(".tmp");
		doc->write_recovery_copy(toString(temp));
		QFile::remove(file);
		if (!QFile::rename(temp, file))
			return false;
		m_document_copies[name] = { revision, saved };
		return true;
	};

	for (View *view : views)
	{
		if (!view->isModified())
			continue;

		QJsonObject entry;
		QString name;
		QDateTime saved = QDateTime::currentDateTimeUtc();

		try
		{
			if (auto *av = qobject_cast<AnnotationView *>(view))
			{
				auto annot = av->annotation();
				if (!annot)
					continue;
				name = QStringLiteral("%1.phon-annot").arg(idFor(view));
				entry[QStringLiteral("kind")] = QStringLiteral("annotation");
				entry[QStringLiteral("path")] = toQString(annot->path());
				entry[QStringLiteral("label")] = toQString(annot->label());
				if (annot->has_sound())
					entry[QStringLiteral("sound")] = toQString(annot->sound()->path());

				// Written next to the copy, then renamed over it: a crash while writing leaves the previous copy.
				QString file = dir.filePath(name);
				QString temp = file + QStringLiteral(".tmp");
				annot->write_recovery_copy(toString(temp));
				QFile::remove(file);
				if (!QFile::rename(temp, file))
					continue;
			}
			else if (auto *cv = qobject_cast<ConcordanceView *>(view))
			{
				auto conc = cv->concordance();
				if (!conc)
					continue;
				name = QStringLiteral("%1.phon-conc").arg(idFor(view));
				entry[QStringLiteral("kind")] = QStringLiteral("concordance");
				entry[QStringLiteral("path")] = toQString(conc->path());
				entry[QStringLiteral("label")] = toQString(conc->label());
				if (!copyDocument(conc.get(), name, QByteArray::number(qulonglong(conc->content_revision())), saved))
					continue;
				concordance_copies[conc.get()] = name;
			}
			else if (auto *anv = qobject_cast<AnalysisView *>(view))
			{
				auto analysis = anv->analysis();
				if (!analysis)
					continue;
				int id = idFor(view);
				name = QStringLiteral("%1.phon-analysis").arg(id);
				entry[QStringLiteral("kind")] = QStringLiteral("analysis");
				entry[QStringLiteral("path")] = toQString(analysis->path());
				// An unsaved analysis is named after its data, as in its tab.
				QString label = analysis->has_path() ? toQString(analysis->label()) : view->label();
				if (label.endsWith(QLatin1String(" *")))
					label.chop(2);
				entry[QStringLiteral("label")] = label;

				// Data that were never saved (the results of a query): the analysis is restored with them. A
				// concordance copied for its own view is shared; otherwise it is copied with the analysis. An
				// unsaved dataset is not kept, nor is its analysis.
				auto source = analysis->source();
				if (source && !source->has_path())
				{
					auto *conc = dynamic_cast<Concordance *>(source.get());
					if (!conc)
						continue;
					QString source_name;
					auto it = concordance_copies.find(conc);
					if (it != concordance_copies.end())
					{
						source_name = it->second;
					}
					else
					{
						source_name = QStringLiteral("%1-source.phon-conc").arg(id);
						QDateTime source_saved = saved;
						if (!copyDocument(conc, source_name, QByteArray::number(qulonglong(conc->content_revision())),
						                  source_saved))
							continue;
						keep.insert(source_name);
					}
					entry[QStringLiteral("source")] = source_name;
				}

				if (!copyDocument(analysis.get(), name, QByteArray::number(qulonglong(analysis->content_revision())),
				                  saved))
					continue;
			}
			else
			{
				QString text, kind, ext;
				String path, label;
				if (auto *sv = qobject_cast<ScriptView *>(view))
				{
					text = sv->text();
					kind = QStringLiteral("script");
					ext = QStringLiteral(".phon");
					path = sv->script()->path();
					label = sv->script()->label();
				}
				else if (auto *nv = qobject_cast<NoteView *>(view))
				{
					text = nv->html();
					kind = QStringLiteral("note");
					ext = QStringLiteral(".phon-note");
					path = nv->note()->path();
					label = nv->note()->label();
				}
				else
				{
					continue;
				}

				int id = idFor(view);
				name = QString::number(id) + ext;
				entry[QStringLiteral("kind")] = kind;
				entry[QStringLiteral("path")] = toQString(path);
				entry[QStringLiteral("label")] = toQString(label);

				QByteArray data = text.toUtf8();
				QByteArray hash = QCryptographicHash::hash(data, QCryptographicHash::Sha1);
				auto written = m_written.find(id);
				if (written != m_written.end() && written->hash == hash && QFile::exists(dir.filePath(name)))
				{
					// Unchanged: the copy dates from when it was written.
					saved = written->time;
				}
				else
				{
					QSaveFile file(dir.filePath(name));
					if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
						continue;
					m_written[id] = { hash, saved };
				}
			}
		}
		catch (std::exception &)
		{
			// This document is not copied this time; the others are.
			continue;
		}

		entry[QStringLiteral("copy")] = name;
		entry[QStringLiteral("saved")] = saved.toString(Qt::ISODateWithMs);
		entries.append(entry);
		keep.insert(name);
	}

	// Copies of documents that have been saved or closed since.
	for (auto it = m_document_copies.begin(); it != m_document_copies.end();)
		it = keep.contains(it.key()) ? std::next(it) : m_document_copies.erase(it);
	for (const auto &file : dir.entryList(QDir::Files))
	{
		if (file != lock_name && file != index_name && !keep.contains(file))
			dir.remove(file);
	}

	if (entries.isEmpty())
	{
		dir.remove(index_name);
		return;
	}

	auto *project = Project::get();
	QJsonObject index;
	index[QStringLiteral("project")] = (project && project->has_path()) ? toQString(project->path()) : QString();
	index[QStringLiteral("files")] = entries;
	QSaveFile file(dir.filePath(index_name));
	if (file.open(QIODevice::WriteOnly))
	{
		file.write(QJsonDocument(index).toJson());
		file.commit();
	}
}

QList<RecoveredSession> RecoveryManager::takeCrashedSessions()
{
	QList<RecoveredSession> sessions;
	QDir root(m_root);
	if (!root.exists())
		return sessions;

	for (const auto &name : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
	{
		QString path = root.filePath(name);
		if (path == m_dir || m_held.count(path))
			continue;

		// A live session (another instance of Phonometrica) holds its lock.
		auto lock = makeLock(path);
		if (!lock->tryLock(0))
			continue;

		RecoveredSession session;
		session.directory = path;
		QFile index(QDir(path).filePath(index_name));
		if (index.open(QIODevice::ReadOnly))
		{
			auto object = QJsonDocument::fromJson(index.readAll()).object();
			session.project = object.value(QStringLiteral("project")).toString();
			for (const auto &value : object.value(QStringLiteral("files")).toArray())
			{
				auto entry = value.toObject();
				RecoveredFile file;
				file.kind = entry.value(QStringLiteral("kind")).toString();
				file.path = entry.value(QStringLiteral("path")).toString();
				file.label = entry.value(QStringLiteral("label")).toString();
				file.copy = QDir(path).filePath(entry.value(QStringLiteral("copy")).toString());
				file.sound = entry.value(QStringLiteral("sound")).toString();
				auto source = entry.value(QStringLiteral("source")).toString();
				if (!source.isEmpty())
					file.source = QDir(path).filePath(source);
				file.saved = QDateTime::fromString(entry.value(QStringLiteral("saved")).toString(), Qt::ISODateWithMs);
				if (!QFileInfo::exists(file.copy))
					continue;

				// The file was saved (or changed) after the copy was made: the copy is out of date.
				if (!file.path.isEmpty())
				{
					QFileInfo info(file.path);
					if (info.exists() && file.saved.isValid() && info.lastModified() > file.saved)
						continue;
				}
				session.files.append(file);
			}
		}

		if (session.files.isEmpty())
		{
			// Nothing to restore (a session that crashed with nothing unsaved).
			lock->unlock();
			QDir(path).removeRecursively();
			continue;
		}

		m_held[path] = std::move(lock);
		sessions.append(session);
	}

	return sessions;
}

void RecoveryManager::release(const RecoveredSession &session, bool remove)
{
	auto it = m_held.find(session.directory);
	if (it != m_held.end())
	{
		it->second->unlock();
		m_held.erase(it);
	}
	if (remove)
		QDir(session.directory).removeRecursively();
}

} // namespace phonometrica
