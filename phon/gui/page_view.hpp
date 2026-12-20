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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: what plugin authors need: create a plugin from a template, list its files, check it, and write the ZIP     *
 * Purpose: view that shows a Markdown page of the documentation of a plugin, read-only, in the widget of the research *
 * notes. Links to other pages open in the same view. The page is read again when its file changes, so that the view   *
 * shows the result while the page is edited elsewhere.                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/


#ifndef PHONOMETRICA_PAGE_VIEW_HPP
#define PHONOMETRICA_PAGE_VIEW_HPP

#include <vector>
#include <QFileSystemWatcher>
#include <QTimer>
#include <phon/gui/view.hpp>

class QAction;

namespace phonometrica {

class NoteEditor;
class SearchBar;

class PageView final : public View
{
	Q_OBJECT

public:

	// Throws if the page cannot be read. `editable` shows the button Edit (see editRequested).
	PageView(const QString &path, bool editable, QWidget *parent = nullptr);

	// The title of the page: its first heading, or the name of its file. The page is not a document of the project, so
	// that path() and document() are empty: see pagePath().
	QString label() const override { return m_title; }

	void find() override;
	bool supportsFind() const override { return true; }
	void escape() override;

	QString pagePath() const { return m_path; }

signals:

	// The button Edit was clicked. `keeps_everything` is false if the notes editor cannot keep the whole page (tables,
	// images...).
	void editRequested(const QString &path, bool keeps_everything);

private:

	struct Place
	{
		QString path;
		int scroll;
	};

	void setupUi(bool editable);

	// Show the page in the file `path`. Throws if it cannot be read.
	void showPage(const QString &path);

	void followLink(const QString &address);

	void goBack();

	void findNext();

	// The file of the page changed on disk.
	void reload();

	QString m_path;
	QString m_title;
	std::vector<Place> m_history;

	NoteEditor *m_editor = nullptr;
	SearchBar *m_searchbar = nullptr;
	QAction *m_back_action = nullptr;

	QFileSystemWatcher m_watcher;
	QTimer m_reload_timer;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PAGE_VIEW_HPP
