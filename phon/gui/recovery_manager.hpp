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
 * Purpose: crash recovery. Every minute, the annotations, scripts, notes, concordances and analyses that have unsaved *
 * changes are copied to a folder of this session, under the settings directory (Recovery/session-...). The folder is  *
 * held by a lock file and deleted when the application closes normally. At the next start, a folder whose lock is no  *
 * longer held (its process has died) is a session that crashed: its copies are offered for restoration                *
 * (MainWindow::offerRecovery).                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_RECOVERY_MANAGER_HPP
#define PHONOMETRICA_RECOVERY_MANAGER_HPP

#include <map>
#include <memory>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

class QLockFile;
class QWidget;

namespace phonometrica {

class View;

// A copy of a document's unsaved changes, kept by a session.
struct RecoveredFile
{
	QString kind;     // "annotation", "script", "note", "concordance" or "analysis"
	QString path;     // the document's file, or empty if it was never saved
	QString label;    // the document's name
	QString copy;     // the copy, a full path
	QString sound;    // for an annotation: the sound it is bound to (needed for one that was never saved)
	QString source;   // for an analysis of data that were never saved: the copy of those data (a concordance)
	QDateTime saved;  // when the copy was written
};

// The copies kept by a session that did not end normally.
struct RecoveredSession
{
	QString directory;
	QString project;  // the project that was open, or empty
	QList<RecoveredFile> files;
};

class RecoveryManager final : public QObject
{
	Q_OBJECT

public:

	// Interval between two updates of the copies.
	static constexpr int IntervalMs = 60 * 1000;

	// Start this session's folder and lock, and the timer. `window` holds the views to copy.
	explicit RecoveryManager(QWidget *window);

	~RecoveryManager() override;

	// The application closes normally: delete this session's folder.
	void finish();

	// Update the copies shortly (a document was saved or modified), rather than at the next tick.
	void scheduleUpdate();

	// Update the copies now.
	void update();

	// The sessions that crashed and kept copies. Their folders are locked by this session until release().
	// Copies older than their file on disk (the file was saved after the copy) are left out.
	QList<RecoveredSession> takeCrashedSessions();

	// Done with a crashed session: delete its folder (restored or discarded), or leave it for the next start.
	void release(const RecoveredSession &session, bool remove);

private:

	int idFor(const View *view);

	QWidget *m_window;
	QString m_root;
	QString m_dir;
	std::unique_ptr<QLockFile> m_lock;
	QTimer m_timer;
	QTimer m_soon;

	// A number per view, for the names of its copies, and what was last written for the views copied as text
	// (scripts, notes): a hash of the text and the time, so that an unchanged copy is not written again.
	QHash<const View *, int> m_ids;
	int m_next_id = 1;
	struct Written { QByteArray hash; QDateTime time; };
	QHash<int, Written> m_written;

	// The copies of documents written in their own format (concordances, analyses), by file name: their change count
	// and the time, so that an unchanged document is not written again.
	QHash<QString, Written> m_document_copies;

	// Locks of the crashed sessions taken by takeCrashedSessions().
	std::map<QString, std::unique_ptr<QLockFile>> m_held;
};

} // namespace phonometrica

#endif // PHONOMETRICA_RECOVERY_MANAGER_HPP
