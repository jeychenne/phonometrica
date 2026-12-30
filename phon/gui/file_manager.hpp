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
 * Created: 21/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the file manager is the project browser panel. It displays the project's virtual file system as a tree    *
 * and provides context menus for common operations (add/remove files, create subfolders, etc.) as well as             *
 * drag-and-drop for reorganizing elements. A search bar at the top filters the tree in real time.                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FILE_MANAGER_HPP
#define PHONOMETRICA_FILE_MANAGER_HPP

#include <QWidget>
#include <QTreeView>
#include <QLineEdit>
#include <QMenu>
#include <QSortFilterProxyModel>
#include <QVBoxLayout>
#include <unordered_set>
#include <vector>

namespace phonometrica {

class Project;
class ProjectModel;
class Element;
class Directory;
class Document;
class DataTable;
class TimeStamp;
class PropertiesCard;


// A proxy model that filters the project tree using the VFS's quick_search mechanism.
// When a document matches, its ancestor directories are kept visible. When filtering is
// active, all visible directories are automatically expanded.
class ProjectFilterModel : public QSortFilterProxyModel
{
	Q_OBJECT

public:

	explicit ProjectFilterModel(QObject *parent = nullptr);

	void setFilterText(const QString &text);

	const QString &filterText() const { return m_filterText; }

protected:

	bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:

	// Recursively check whether any descendant of the given source index matches.
	bool hasMatchingDescendant(const QModelIndex &sourceIndex) const;

	QString m_filterText;
};


class Annotation;
class Dataset;
class Sound;
class Directory;
class MissingFile;

class FileManager : public QWidget
{
	Q_OBJECT

public:

	// The expand/collapse buttons, for the dock's title bar. Taking them removes them from the panel's own header row.
	QWidget *headerButtons() const { return m_header_buttons; }

	explicit FileManager(Project *project, QWidget *parent = nullptr);

	// Full refresh of the tree. The user's expanded/collapsed folders are preserved, except
	// right after a project is opened, when the default expansion is applied.
	void refresh();

	// Default expansion (on project open): expand the root directories, plus any folder
	// flagged for expansion in the VFS.
	void expandRoots();

	// Expand (and reveal) folders flagged for expansion in the VFS because their content was
	// modified, then clear the flag so they are not forcibly re-expanded on later refreshes.
	void expandPendingDirectories();

	// Expand all visible items (used when filtering).
	void expandAll();

	// Collapse a subtree fully: collapses every descendant as well as the
	// node itself (QTreeView::collapse() only folds the node).
	void collapseRecursively(const QModelIndex &proxyIndex);

	// Access the underlying model for external use.
	ProjectModel *model() const { return m_model; }

	// The properties of the current view's file, at the bottom of the panel.
	PropertiesCard *propertiesCard() const { return m_properties_card; }

	// Export an annotation to an ELAN file, asking where to save it (with the sound it is bound to as media).
	static void exportToElan(QWidget *parent, Annotation *annot);

	// If a file that was just added to the project is an XLSX file with several sheets, ask which one the dataset represents.
	static void chooseSheet(QWidget *parent, const String &path);

	// Write some layers of an annotation to a new annotation file, chosen in a dialog, and add it to the project next
	// to the annotation. `preselect` gives the 0-based layers ticked in the dialog (all of them if it is empty).
	void extractLayers(Annotation *annot, const std::vector<intptr_t> &preselect = {});

signals:

	// Emitted when the user requests to open a document (double-click or context menu).
	void documentRequested(Document *doc);

	// The open views of `doc` must read it again (its separator changed).
	void documentReloadRequested(Document *doc);

	// An annotation was bound to a sound file from the context menu.
	void soundBound(Annotation *annot);

	// Emitted when the user requests to create a new analysis from a data table.
	void analysisRequested(DataTable *dt);

	// Emitted when the user double-clicks a bookmark.
	void bookmarkRequested(TimeStamp *bookmark);

	// Emitted when the selection changes.
	void selectionChanged(QList<Document*> docs);

	// Emitted when the user requests to create a new note in a directory.
	void noteRequested(Directory *dir);

	// Emitted when the user requests to create a new script in a directory.
	void scriptRequested(Directory *dir);
	void scriptTemplateRequested(Directory *dir, const QString &text);

	// Emitted when the user requests to run a script from the context menu.
	void scriptRunRequested(const QString &path);

	// "Edit protocol..." was chosen in the context menu of a coding protocol.
	void protocolEditRequested(const QString &path);

	// ELAN files (.eaf) were chosen in "Add files...": they are imported (converted), not added as they are. `dir`
	// is the folder they were added to.
	void elanImportRequested(const QStringList &paths, Directory *dir);

	// A missing file was double-clicked, or "Locate..." was chosen in its context menu.
	void locateMissingRequested(MissingFile *file);

	// Commands of the Speech menu chosen in the context menu of sounds or annotations: the receiver runs them on the
	// given files (preselected in their dialog).
	void transcribeRequested(Sound *sound);
	void findSilencesRequested(Sound *sound);
	void tagRequested(QList<Annotation *> annots);
	void phonetizeRequested(QList<Annotation *> annots);
	void alignRequested(QList<Annotation *> annots);

protected:

	bool eventFilter(QObject *obj, QEvent *event) override;

private slots:

	void onDoubleClicked(const QModelIndex &proxyIndex);
	void onContextMenu(const QPoint &pos);
	void onSelectionChanged();
	void onFilterTextChanged(const QString &text);

private:

	void setupUi();
	void setupKeyboardShortcuts();

	// Map between proxy and source indexes.
	QModelIndex toSource(const QModelIndex &proxyIndex) const;
	QModelIndex toProxy(const QModelIndex &sourceIndex) const;

	// --- Context menu builders ---

	void buildRootContextMenu(QMenu &menu, const QModelIndex &sourceIndex);
	void buildDirectoryContextMenu(QMenu &menu, const QModelIndex &sourceIndex);
	void buildDocumentContextMenu(QMenu &menu, const QModelIndex &sourceIndex);
	void buildBookmarkContextMenu(QMenu &menu, const QModelIndex &sourceIndex);

	// The menu to choose the sheet of an XLSX file, if there are several.
	void addSheetMenu(QMenu &menu, Dataset *ds);

	// --- Actions ---

	void addFilesToDirectory(const QModelIndex &sourceParent);
	void addSubfolder(const QModelIndex &sourceParent);
	void removeSelectedElements();
	void openDocument(const QModelIndex &sourceIndex);
	void renameElement(const QModelIndex &sourceIndex);

	// Expanded-state preservation across model resets.
	void saveExpandedState(const QModelIndex &proxyParent);
	void restoreExpandedState(const QModelIndex &proxyParent);

	Project *m_project;
	ProjectModel *m_model;
	ProjectFilterModel *m_proxy;
	QTreeView *m_tree;
	QLineEdit *m_search;
	PropertiesCard *m_properties_card = nullptr;

	// Temporarily stores expanded elements during a model reset.
	std::unordered_set<Element *> m_expanded_save;

	// Expanded elements before a search filter was entered, restored when the filter is cleared.
	std::unordered_set<Element *> m_expanded_before_filter;

	// Whether the next refresh should apply the default expansion (set when a project is closed,
	// i.e. before a project is opened or created).
	bool m_default_expansion = true;
	QWidget *m_header_buttons = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_FILE_MANAGER_HPP
