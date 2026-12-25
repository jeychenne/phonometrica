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
 * Created: 25/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: The File tab of the inspector. Shows the file(s) selected in the project or the current view: details      *
 *          (duration of a sound, sound file of an annotation), properties and description, and edits them. Several    *
 *          files can be selected to edit their properties at once.                                                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_INFO_PANEL_HPP
#define PHONOMETRICA_INFO_PANEL_HPP

#include <QWidget>
#include <QStackedWidget>
#include <QTableWidget>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QTimer>
#include <phon/application/vfs.hpp>

class QGridLayout;
class QVBoxLayout;

namespace phonometrica {

class Annotation;

class Project;
class ElidedLabel;

class InfoPanel : public QWidget
{
	Q_OBJECT

public:

	explicit InfoPanel(Project *project, QWidget *parent = nullptr);

signals:

	// Properties were added to or removed from the selected file(s), or their description changed.
	void propertiesChanged();

	// An annotation was bound to a sound file (Bind...): a view of it that has no sound needs to be reopened.
	void soundBound(Annotation *annot);

public slots:

	// Called when the file manager selection changes.
	void onSelectionChanged(QList<Document*> docs);
	void onImportMetadata();
	void onExportMetadata();

	// Show the current metadata of the selected files, unless some are being typed.
	void refreshMetadata();

protected:

	bool eventFilter(QObject *watched, QEvent *event) override;

private slots:

	void onAddProperty();
	void onEditProperty();
	void onRemoveProperty();
	void onTypeChanged(int index);
	void onCategoryChanged();
	void onValidateProperty();
	void onCancelProperty();
	void onBindSound();

private:

	void setupUi();
	QWidget *createFilePage();

	// Fill the page for the selected files.
	void refresh();
	void refreshHeading();
	void refreshDetails();
	void refreshProperties();
	void refreshDescription();

	// Fit the properties table to its rows (the page scrolls, not the table) and its columns to the panel's width.
	void fitTable();

	// Show the property editor, empty or filled with the property of `row`; hide it.
	void openEditor(int row);
	void closeEditor();

	void updateValueCombo();

	// Enter in the property editor: from the category to the value, then validate.
	void setupEnterKeys();

	// Save the description being typed into the selected file(s).
	void commitDescription();

	bool isMulti() const { return m_selected_docs.size() > 1; }

	Project *m_project;

	QStackedWidget *m_stack = nullptr;
	int m_empty_page_index = -1;
	int m_file_page_index = -1;

	// Currently selected documents.
	QList<Document*> m_selected_docs;

	// Heading.
	QLabel *m_glyph = nullptr;
	QString m_glyph_icon;
	ElidedLabel *m_title = nullptr;
	QLabel *m_subtitle = nullptr;

	// Details of a sound: duration, sample rate, channels.
	QWidget *m_sound_cards = nullptr;
	QLabel *m_duration = nullptr;
	QLabel *m_rate = nullptr;
	QLabel *m_channels = nullptr;
	QLabel *m_status = nullptr;

	// Sound file of an annotation.
	QWidget *m_binding = nullptr;
	QLabel *m_binding_icon = nullptr;
	ElidedLabel *m_sound_label = nullptr;
	QPushButton *m_bind_button = nullptr;

	// Properties.
	QLabel *m_prop_count = nullptr;
	QToolButton *m_add_prop_btn = nullptr;
	QToolButton *m_remove_prop_btn = nullptr;
	QTableWidget *m_prop_table = nullptr;
	QLabel *m_no_props = nullptr;

	// Property editor: a card shown below the properties to add or edit one.
	QWidget *m_editor = nullptr;
	QLabel *m_editor_title = nullptr;
	QLabel *m_editor_hint = nullptr;
	QComboBox *m_type_combo = nullptr;
	QComboBox *m_category_combo = nullptr;
	QComboBox *m_value_combo = nullptr;
	QPushButton *m_validate_btn = nullptr;
	QPushButton *m_cancel_btn = nullptr;
	// Category of the property being edited (empty when adding one).
	QString m_edited_category;

	// Description, saved as it is typed.
	QPlainTextEdit *m_description_edit = nullptr;
	QTimer *m_description_timer = nullptr;
	bool m_description_dirty = false;
	// The description as it is in the file(s), to tell a real edit from a mere change of the field.
	QString m_description_original;
};

} // namespace phonometrica

#endif // PHONOMETRICA_INFO_PANEL_HPP
