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
 * Created: 12/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Welcome / start view displayed in the first tab when no document is open.                                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_START_VIEW_HPP
#define PHONOMETRICA_START_VIEW_HPP

#include <QWidget>
#include <QVBoxLayout>
#include <QLabel>
#include <QList>
#include <QPair>
#include <QPushButton>
#include <phon/string.hpp>

namespace phonometrica {

class StartView : public QWidget
{
	Q_OBJECT

public:

	explicit StartView(QWidget *parent = nullptr);

	// Rebuild the recent-projects list (call after a project is opened/closed).
	void refreshRecentProjects();

protected:

	void showEvent(QShowEvent *event) override;

	// Side by side when there is room, one below the other otherwise.
	void resizeEvent(QResizeEvent *event) override;

signals:

	void openProjectRequested();
	void addFilesRequested();
	void newAnnotationRequested();
	void analyzeDataRequested();
	void documentationRequested();
	void recentProjectRequested(const String &path);

	// A project was removed from the recent list.
	void recentProjectsChanged();

private:

	// A row of the page: an icon, a title with a detail line below it, and an optional shortcut on the right.
	QPushButton *makeRow(const QString &icon, const QString &title, const QString &detail, const QString &shortcut,
	                     bool tile, QWidget *parent);

	// Remove a project from the recent list (not from the disk).
	void removeRecentProject(const String &path);

	// Draw the rows' icons again (they are pixmaps in the theme's colours).
	void refreshIcons();

	// Layout container for the recent-project entries.
	QVBoxLayout *m_recent_layout = nullptr;

	// Shown instead of the list when there are no recent projects.
	QWidget *m_no_recent = nullptr;

	// The two columns (Start, Recent projects).
	QBoxLayout *m_columns = nullptr;

	// Icons drawn into labels, with their resource path.
	QList<QPair<QLabel *, QString>> m_icons;
};

} // namespace phonometrica

#endif // PHONOMETRICA_START_VIEW_HPP
