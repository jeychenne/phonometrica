// Phonometrica — application preferences dialog with General and Appearance tabs.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_PREFERENCES_DIALOG_HPP
#define PHONOMETRICA_PREFERENCES_DIALOG_HPP

#include <QDialog>
#include <QListWidget>
#include <QStackedWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QFontComboBox>
#include <QLineEdit>
#include <QRadioButton>
#include <QSpinBox>

namespace phonometrica {

class ShortcutsPage;

class PreferencesDialog : public QDialog
{
	Q_OBJECT

public:

	explicit PreferencesDialog(QWidget *parent = nullptr);

	// Returns true if the Praat path was changed (caller may need to rewire callbacks).
	bool praatPathChanged() const { return m_praat_path_changed; }

private:

	QWidget *createGeneralPage();
	QWidget *createMeasurementPage();
	QWidget *createStatisticsPage();
	QWidget *createAppearancePage();

	void accept() override;
	void reset();

	// Navigation between the pages.
	QListWidget *m_nav = nullptr;
	QStackedWidget *m_pages = nullptr;

	// General
	QCheckBox *m_autoload = nullptr;
	QCheckBox *m_restore_views = nullptr;
	QCheckBox *m_autosave = nullptr;
	QCheckBox *m_textgrid_metadata = nullptr;
	QComboBox *m_table_format = nullptr;
	QCheckBox *m_autohints = nullptr;
	QCheckBox *m_close_pairs = nullptr;
	QCheckBox *m_discard_empty = nullptr;
	QCheckBox *m_whisper_log = nullptr;
	QCheckBox *m_check_for_updates = nullptr;
	QCheckBox *m_check_plugin_updates = nullptr;
	QLineEdit *m_praat_path = nullptr;

	// Statistics
	QComboBox *m_estimation_combo = nullptr;
	QComboBox *m_results_combo = nullptr;   // model results shown as a report or as R-style text

	// Measurement — display
	QSpinBox *m_hz_decimals = nullptr;

	// Measurement — queries on several files at once
	QCheckBox *m_parallel_queries = nullptr;
	QSpinBox *m_query_threads = nullptr;       // 0 = automatic

	// Measurement — default query context
	QRadioButton *m_ctx_none = nullptr;
	QRadioButton *m_ctx_labels = nullptr;
	QRadioButton *m_ctx_kwic = nullptr;
	QSpinBox *m_ctx_length = nullptr;

	// Appearance
	QComboBox *m_theme_combo = nullptr;
	QComboBox *m_colormap_combo = nullptr;
	QComboBox *m_accent_combo = nullptr;
	QString m_custom_accent;   // "#rrggbb" picked with "Custom..." (kept while the dialog is open)

	void fillAccentCombo(const QString &current);
	QFontComboBox *m_font_combo = nullptr;
	QSpinBox *m_font_size = nullptr;

	ShortcutsPage *m_shortcuts = nullptr;

	// Track initial font state to avoid spurious "font changed" messages.
	QString m_initial_font_name;
	int m_initial_font_size = 0;

	// Track initial Praat path to detect changes.
	QString m_initial_praat_path;
	bool m_praat_path_changed = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PREFERENCES_DIALOG_HPP
