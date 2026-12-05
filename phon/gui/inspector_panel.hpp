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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the inspector, in the right dock. Three tabs: Selection (the selected event or time span of a sound or     *
 * annotation view, its label, live measurements), File (the former information panel) and Signal (spectrogram, pitch, *
 * formant and intensity settings, applied live).                                                                      *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_INSPECTOR_PANEL_HPP
#define PHONOMETRICA_INSPECTOR_PANEL_HPP

#include <QPointer>
#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QScrollArea;
class QTimer;
class QVBoxLayout;

namespace phonometrica {

class View;
class SoundView;
class AnnotationView;
class SegmentedControl;
class ColumnSummary;
class MatchPanel;

class InspectorPanel final : public QWidget
{
	Q_OBJECT

public:

	// `file_page` is the information panel shown in the File tab.
	InspectorPanel(QWidget *file_page, QWidget *parent = nullptr);

	// Follow the view of the current tab (nullptr when it is not a view).
	void setView(View *view);

	// Show a tab: 0 = Selection, 1 = File, 2 = Signal.
	void showPage(int page);

	// Sections of the Signal tab.
	enum SignalSection { AllSignalSettings = -1, SpectrogramSection = 0, PitchSection, FormantSection, IntensitySection };

	// Show the Signal tab; with a section, open it and scroll to it.
	void showSignalSettings(int section);

	// A file was picked elsewhere (project tree): show the File tab. If this hides the Selection tab of a sound or
	// annotation view, the inspector goes back to it as soon as the user works in that view again.
	void showFileForSelection();

signals:

	// The user asked for the IPA keyboard (to type in the label field).
	void ipaKeyboardRequested();

	// The inspector went back from a file picked in the project tree to the current view (the File tab should show
	// the view's document again).
	void returnedToView();

protected:

	bool eventFilter(QObject *watched, QEvent *event) override;

private:

	enum Page { SelectionPage = 0, FilePage = 1, SignalPage = 2 };

	QWidget *createSelectionPage();

	QWidget *createSignalPage();

	// Refresh the Selection tab from the view; measurements follow after a short pause.
	void refreshSelection();

	void measure();

	void commitLabel();

	void revertLabel();

	void adjustLabelHeight();

	void copyValues();

	// The view of the current tab, and the sound view or data table among the views the inspector knows.
	QPointer<View> m_view;
	QPointer<SoundView> m_sound_view;

	QPointer<AnnotationView> m_annot_view;

	QList<QMetaObject::Connection> m_view_connections;

	SegmentedControl *m_tabs = nullptr;

	QStackedWidget *m_pages = nullptr;

	// Selection tab: the selection of a sound or annotation view, or the summary of a data table's current column.
	QStackedWidget *m_selection_stack = nullptr;
	ColumnSummary *m_column_summary = nullptr;
	MatchPanel *m_match_panel = nullptr;     // above the column summary, for a concordance
	QLabel *m_empty = nullptr;
	QWidget *m_selection = nullptr;
	QLabel *m_glyph = nullptr;
	QLabel *m_event_title = nullptr;
	QLabel *m_event_subtitle = nullptr;
	QWidget *m_label_block = nullptr;
	QPlainTextEdit *m_label_edit = nullptr;
	QLabel *m_start = nullptr;
	QLabel *m_end = nullptr;
	QLabel *m_duration = nullptr;
	QLabel *m_measure_title = nullptr;
	QLabel *m_measure_status = nullptr;
	QLabel *m_pitch = nullptr;
	QList<QLabel *> m_formants;
	QLabel *m_intensity = nullptr;
	QPushButton *m_copy = nullptr;
	QTimer *m_measure_timer = nullptr;

	// Text of the label as last shown, to detect edits and revert them.
	QString m_shown_label;
	bool m_has_event = false;

	bool m_signal_built = false;

	// Signal tab: its scroll area and its sections, in SignalSection order.
	QScrollArea *m_signal_scroll = nullptr;
	QList<QWidget *> m_signal_sections;

	// The File tab was shown because a file was picked in the project tree, not by the user's choice of tab.
	bool m_auto_file = false;

	// The user works in the view again: leave a File tab shown automatically.
	void onViewActivity();
};

} // namespace phonometrica

#endif // PHONOMETRICA_INSPECTOR_PANEL_HPP
