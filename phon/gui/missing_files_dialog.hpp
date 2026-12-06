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
 * Purpose: the "Locate missing files" dialog. It lists the files of the project that were not found, and finds them  *
 * again (Project::relink): locate one file and the others that moved with it are found by the same folder move, or   *
 * search a folder for them by name. Files can also be removed from the project.                                       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_MISSING_FILES_DIALOG_HPP
#define PHONOMETRICA_MISSING_FILES_DIALOG_HPP

#include <QDialog>
#include <phon/application/vfs.hpp>

class QLabel;
class QListWidget;
class QPushButton;

namespace phonometrica {

class MissingFilesDialog final : public QDialog
{
	Q_OBJECT

public:

	// `selected`: the missing file to select first (the one the user asked to locate), if any.
	explicit MissingFilesDialog(QWidget *parent, MissingFile *selected = nullptr);

	// Files found while the dialog was open.
	intptr_t foundCount() const { return m_found; }

private:

	void refresh(const MissingFile *select = nullptr);
	void locateSelected();
	void searchFolder();
	void removeSelected();

	// Report the result of a search: how many files were found and how many are still missing.
	void report(intptr_t found);

	MissingFile *selectedFile() const;

	QLabel *m_intro = nullptr;
	QListWidget *m_list = nullptr;
	QLabel *m_summary = nullptr;
	QPushButton *m_locate = nullptr;
	QPushButton *m_search = nullptr;
	QPushButton *m_remove = nullptr;

	Array<Handle<MissingFile>> m_files;
	intptr_t m_found = 0;
	QString m_last_directory;
};

} // namespace phonometrica

#endif // PHONOMETRICA_MISSING_FILES_DIALOG_HPP
