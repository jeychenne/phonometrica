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
 * Created: 28/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <thread>
#include <algorithm>
#include <QScreen>
#include <QScrollArea>
#include <QListWidget>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QPixmap>
#include <QPainter>
#include <QColorDialog>
#include <phon/application/annotation.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/preferences_dialog.hpp>
#include <phon/gui/shortcuts_page.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/application/settings.hpp>

namespace phonometrica {

namespace {

// The page shown when the dialog was last closed, during this session.
int s_last_page = 0;

// A page of settings: scrolls vertically, sections one below the other.
QScrollArea *makePage(QVBoxLayout *&layout)
{
	auto *scroll = new QScrollArea;
	scroll->setObjectName(QStringLiteral("prefsPage"));
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *content = new QWidget;
	content->setObjectName(QStringLiteral("prefsPageContent"));
	layout = new QVBoxLayout(content);
	layout->setContentsMargins(20, 16, 20, 16);
	layout->setSpacing(6);
	scroll->setWidget(content);
	return scroll;
}

// A section: a heading in small capitals above a card. Returns the card's layout.
QVBoxLayout *addSection(QVBoxLayout *page, const QString &title)
{
	if (page->count() > 0)
		page->addSpacing(14);
	auto *heading = new QLabel(title);
	Theme::makeSectionLabel(heading);
	heading->setContentsMargins(2, 0, 0, 0);
	page->addWidget(heading);

	auto *card = new QWidget;
	card->setObjectName(QStringLiteral("settingsCard"));
	card->setAttribute(Qt::WA_StyledBackground, true);
	auto *layout = new QVBoxLayout(card);
	layout->setContentsMargins(14, 12, 14, 12);
	layout->setSpacing(10);
	page->addWidget(card);
	return layout;
}

// A short explanation under a setting, in the secondary text colour.
QLabel *makeHint(const QString &text, int indent = 0)
{
	auto *hint = new QLabel(text);
	hint->setWordWrap(true);
	hint->setContentsMargins(indent, 0, 0, 0);
	Theme::setTone(hint, TextTone::Hint);
	return hint;
}

// A check box, with an optional hint below its text.
void addCheck(QVBoxLayout *card, QCheckBox *box, const QString &hint = QString())
{
	if (hint.isEmpty())
	{
		card->addWidget(box);
		return;
	}
	auto *block = new QVBoxLayout;
	block->setSpacing(2);
	block->addWidget(box);
	// Aligned with the check box's text.
	block->addWidget(makeHint(hint, 22));
	card->addLayout(block);
}

// A setting with its name on the left and its control on the right, and an optional hint below the name.
void addField(QVBoxLayout *card, const QString &name, QWidget *field, const QString &hint = QString())
{
	auto *row = new QHBoxLayout;
	row->setSpacing(16);
	auto *text = new QVBoxLayout;
	text->setSpacing(2);
	auto *label = new QLabel(name);
	label->setBuddy(field);
	text->addWidget(label);
	if (!hint.isEmpty())
		text->addWidget(makeHint(hint));
	row->addLayout(text, 1);
	row->addWidget(field, 0, Qt::AlignRight | Qt::AlignVCenter);
	card->addLayout(row);
}

// A setting whose control is too wide to share a line with its name: the name above, the control below.
void addWideField(QVBoxLayout *card, const QString &name, QLayout *field, const QString &hint = QString())
{
	auto *block = new QVBoxLayout;
	block->setSpacing(5);
	block->addWidget(new QLabel(name));
	block->addLayout(field);
	if (!hint.isEmpty())
		block->addWidget(makeHint(hint));
	card->addLayout(block);
}

} // namespace

PreferencesDialog::PreferencesDialog(QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Preferences"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	// Pages, chosen in a list on the left.
	auto *body = new QHBoxLayout;
	body->setContentsMargins(0, 0, 0, 0);
	body->setSpacing(0);

	m_nav = new QListWidget;
	m_nav->setObjectName(QStringLiteral("prefsNav"));
	m_nav->setFrameShape(QFrame::NoFrame);
	m_nav->setIconSize(QSize(16, 16));
	m_nav->setFixedWidth(176);
	m_nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	body->addWidget(m_nav);

	m_pages = new QStackedWidget;
	body->addWidget(m_pages, 1);
	layout->addLayout(body, 1);

	auto addPage = [this](const QString &icon, const QString &name, QWidget *page) {
		auto *item = new QListWidgetItem(Theme::icon(icon), name, m_nav);
		item->setSizeHint(QSize(0, 34));
		m_pages->addWidget(page);
	};
	addPage(QStringLiteral(":/icons/settings.svg"), tr("General"), createGeneralPage());
	addPage(QStringLiteral(":/icons/ruler.svg"), tr("Measurement"), createMeasurementPage());
	addPage(QStringLiteral(":/icons/statistics.svg"), tr("Statistics"), createStatisticsPage());
	addPage(QStringLiteral(":/icons/display.svg"), tr("Appearance"), createAppearancePage());
	m_shortcuts = new ShortcutsPage;
	addPage(QStringLiteral(":/icons/keyboard.svg"), tr("Shortcuts"), m_shortcuts);
	connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
	m_nav->setCurrentRow(std::clamp(s_last_page, 0, m_pages->count() - 1));
	connect(this, &QDialog::finished, this, [this]() { s_last_page = m_nav->currentRow(); });

	// Buttons, below a rule.
	auto *footer = new QWidget;
	footer->setObjectName(QStringLiteral("prefsFooter"));
	footer->setAttribute(Qt::WA_StyledBackground, true);
	auto *btn_layout = new QHBoxLayout(footer);
	btn_layout->setContentsMargins(16, 12, 16, 12);
	btn_layout->setSpacing(8);
	auto *reset_btn = new QPushButton(tr("Reset to defaults"));
	reset_btn->setToolTip(tr("Set every option, on all the pages, back to its default value"));
	auto *cancel_btn = new QPushButton(tr("Cancel"));
	auto *ok_btn = new QPushButton(tr("OK"));
	ok_btn->setProperty("primary", true);
	ok_btn->setDefault(true);

	btn_layout->addWidget(reset_btn);
	btn_layout->addStretch();
	btn_layout->addWidget(cancel_btn);
	btn_layout->addWidget(ok_btn);
	layout->addWidget(footer);

	connect(ok_btn, &QPushButton::clicked, this, &PreferencesDialog::accept);
	connect(cancel_btn, &QPushButton::clicked, this, &QDialog::reject);
	connect(reset_btn, &QPushButton::clicked, this, &PreferencesDialog::reset);

	// Tall enough for the longest page (General) without scrolling, if the screen allows it.
	resize(780, std::min(830, screen()->availableSize().height() - 60));
}

QWidget *PreferencesDialog::createGeneralPage()
{
	QVBoxLayout *page;
	auto *scroll = makePage(page);

	// ── Startup ───────────────────────────────────────────────────────────
	auto *card = addSection(page, tr("Startup"));

	m_autoload = new QCheckBox(tr("Load most recent project on startup"));
	m_autoload->setChecked(Settings::get_boolean("autoload"));
	addCheck(card, m_autoload);

	m_restore_views = new QCheckBox(tr("Restore open views on startup"));
	m_restore_views->setChecked(Settings::get_boolean("restore_views"));
	m_restore_views->setEnabled(m_autoload->isChecked());
	connect(m_autoload, &QCheckBox::toggled, m_restore_views, &QCheckBox::setEnabled);
	addCheck(card, m_restore_views, tr("Reopens the views that were open when you quit. Needs the option above."));

	m_check_for_updates = new QCheckBox(tr("Check for updates automatically on startup"));
	m_check_for_updates->setChecked(Settings::get_boolean("check_for_updates"));
	addCheck(card, m_check_for_updates);

	m_check_plugin_updates = new QCheckBox(tr("Check for plugin updates automatically on startup"));
	m_check_plugin_updates->setChecked(Settings::get_boolean("check_plugin_updates"));
	addCheck(card, m_check_plugin_updates, tr("Looks for new versions of the plugins installed from GitHub, at most once a day."));

	// ── Project ───────────────────────────────────────────────────────────
	card = addSection(page, tr("Project"));
	m_autosave = new QCheckBox(tr("Automatically save project on exit"));
	m_autosave->setChecked(Settings::get_boolean("autosave"));
	addCheck(card, m_autosave, tr("Saves the project and the modified files without asking when you quit."));

	// ── Data tables ───────────────────────────────────────────────────────
	card = addSection(page, tr("Data tables"));
	m_table_format = new QComboBox;
	m_table_format->setObjectName(QStringLiteral("table_format"));
	m_table_format->addItem(tr("Excel workbook (XLSX)"), QStringLiteral("xlsx"));
	m_table_format->addItem(tr("CSV"), QStringLiteral("csv"));
	m_table_format->setCurrentIndex(prefersCsvTables() ? 1 : 0);
	addField(card, tr("Default format"), m_table_format,
	         tr("Proposed first for new datasets and for exports. Existing files keep their format."));

	// ── Scripts ───────────────────────────────────────────────────────────
	card = addSection(page, tr("Scripts"));
	m_autohints = new QCheckBox(tr("Activate syntax hints in script views by default"));
	m_autohints->setChecked(Settings::get_boolean("autohints"));
	addCheck(card, m_autohints);

	// ── Speech recognition ────────────────────────────────────────────────
	card = addSection(page, tr("Speech recognition"));
	m_whisper_log = new QCheckBox(tr("Show whisper transcription logs in output panel"));
	m_whisper_log->setChecked(Settings::get_boolean("whisper_log"));
	addCheck(card, m_whisper_log);

	// ── Praat path ────────────────────────────────────────────────────────
	card = addSection(page, tr("Praat integration"));

	m_praat_path = new QLineEdit;
	m_praat_path->setPlaceholderText(tr("(not configured)"));
	try {
		auto p = Settings::get_string("praat_path");
		m_praat_path->setText(QString::fromUtf8(p.data(), (int) p.size()));
	} catch (...) {}
	m_initial_praat_path = m_praat_path->text();

	auto *browse_btn = new QPushButton(tr("Browse..."));
	connect(browse_btn, &QPushButton::clicked, this, [this]() {
#ifdef Q_OS_WIN
		QString filter = tr("Praat (Praat.exe);;All files (*.*)");
#else
		QString filter = tr("All files (*)");
#endif
		auto path = QFileDialog::getOpenFileName(this, tr("Select Praat executable"), m_praat_path->text(), filter);
		if (!path.isEmpty())
			m_praat_path->setText(path);
	});

	auto *praat_row = new QHBoxLayout;
	praat_row->setSpacing(8);
	praat_row->addWidget(m_praat_path, 1);
	praat_row->addWidget(browse_btn);
	addWideField(card, tr("Path to Praat"), praat_row, tr("Used by \"Open in Praat\"."));

	m_textgrid_metadata = new QCheckBox(tr("Store metadata in TextGrids"));
	m_textgrid_metadata->setObjectName(QStringLiteral("textgrid_metadata"));
	m_textgrid_metadata->setChecked(Settings::value_or(String(Annotation::METADATA_SETTING[0]), String(Annotation::METADATA_SETTING[1]), false));
	addCheck(card, m_textgrid_metadata, tr("Adds a tier with the properties, description and sound when you save a project."));

	page->addStretch();
	return scroll;
}

QWidget *PreferencesDialog::createMeasurementPage()
{
	QVBoxLayout *page;
	auto *scroll = makePage(page);

	// ── Default query context ────────────────────────────────────────────
	auto *card = addSection(page, tr("Queries"));
	card->addWidget(new QLabel(tr("Default context of the matches")));

	m_ctx_none = new QRadioButton(tr("No context"));
	m_ctx_labels = new QRadioButton(tr("Surrounding labels"));
	m_ctx_kwic = new QRadioButton(tr("Number of characters"));

	m_ctx_length = new QSpinBox;
	m_ctx_length->setRange(1, 1000);
	m_ctx_length->setValue(Settings::get_int("concordance", "context_length"));
	m_ctx_length->setToolTip(tr("Number of characters in left/right context"));

	// Read current default
	try {
		auto ctx = Settings::get_string("concordance", "default_context");
		if (ctx == "none") {
			m_ctx_none->setChecked(true);
			m_ctx_length->setEnabled(false);
		} else if (ctx == "labels") {
			m_ctx_labels->setChecked(true);
			m_ctx_length->setEnabled(false);
		} else {
			m_ctx_kwic->setChecked(true);
		}
	} catch (...) {
		m_ctx_kwic->setChecked(true);
	}

	connect(m_ctx_none, &QRadioButton::toggled, this, [this](bool on) {
		if (on) m_ctx_length->setEnabled(false);
	});
	connect(m_ctx_labels, &QRadioButton::toggled, this, [this](bool on) {
		if (on) m_ctx_length->setEnabled(false);
	});
	connect(m_ctx_kwic, &QRadioButton::toggled, this, [this](bool on) {
		if (on) m_ctx_length->setEnabled(true);
	});

	auto *choices = new QVBoxLayout;
	choices->setContentsMargins(0, 0, 0, 0);
	choices->setSpacing(6);
	choices->addWidget(m_ctx_none);
	choices->addWidget(m_ctx_labels);
	auto *kwic_row = new QHBoxLayout;
	kwic_row->addWidget(m_ctx_kwic);
	kwic_row->addWidget(m_ctx_length);
	kwic_row->addStretch();
	choices->addLayout(kwic_row);
	card->addLayout(choices);
	card->addWidget(makeHint(tr("Each query editor can still choose another context.")));

	m_discard_empty = new QCheckBox(tr("Discard empty queries"));
	m_discard_empty->setChecked(Settings::get_boolean("concordance", "discard_empty"));
	addCheck(card, m_discard_empty, tr("A query that finds nothing does not create an empty concordance."));

	m_parallel_queries = new QCheckBox(tr("Search several files at the same time"));
	m_parallel_queries->setChecked(Settings::value_or(String("query"), String("parallel"), true));
	addCheck(card, m_parallel_queries, tr("Queries are faster on large projects. The results are the same."));

	// 0 stands for the machine's own number (see query_pool.cpp), which also limits larger values.
	const int processors = std::max(1, int(std::thread::hardware_concurrency()));
	m_query_threads = new QSpinBox;
	m_query_threads->setRange(0, processors);
	m_query_threads->setSpecialValueText(tr("Automatic"));
	m_query_threads->setValue(Settings::value_or(String("query"), String("threads"), 0));
	m_query_threads->setEnabled(m_parallel_queries->isChecked());
	connect(m_parallel_queries, &QCheckBox::toggled, m_query_threads, &QWidget::setEnabled);
	addField(card, tr("Number of threads"), m_query_threads,
	         tr("Automatic uses all the processor's threads but one. Choose fewer to keep the computer available for other programs."));

	// ── Display ──────────────────────────────────────────────────────────
	card = addSection(page, tr("Display"));
	m_hz_decimals = new QSpinBox;
	m_hz_decimals->setRange(0, 6);
	m_hz_decimals->setToolTip(tr("Number of decimal places for frequency values (formants, pitch, bandwidth).\n"
	                              "0 = round to nearest Hz.\n"
	                              "ERB and Bark values automatically use 2 additional decimal places."));
	try {
		m_hz_decimals->setValue(Settings::get_int("display", "hz_decimals"));
	} catch (...) {
		m_hz_decimals->setValue(0);
	}
	addField(card, tr("Decimal places for Hz values"), m_hz_decimals,
	         tr("Formants, pitch and bandwidths. ERB and Bark values get two more."));

	page->addStretch();
	return scroll;
}

QWidget *PreferencesDialog::createStatisticsPage()
{
	QVBoxLayout *page;
	auto *scroll = makePage(page);
	auto *card = addSection(page, tr("New analyses"));

	m_estimation_combo = new QComboBox;
	m_estimation_combo->addItem(tr("Frequentist"), QStringLiteral("frequentist"));
	m_estimation_combo->addItem(tr("Bayesian"), QStringLiteral("bayesian"));

	QString current;
	try {
		auto s = Settings::get_string("statistics", "estimation");
		current = QString::fromUtf8(s.data(), (int)s.size());
	} catch (...) {
		current = QStringLiteral("frequentist");
	}
	m_estimation_combo->setCurrentIndex(current == QStringLiteral("bayesian") ? 1 : 0);
	addField(card, tr("Default estimation method"), m_estimation_combo,
	         tr("Pre-selected when you open a new analysis."));

	// How the Summary and Comparison tabs of new analysis views show results.
	m_results_combo = new QComboBox;
	m_results_combo->addItem(tr("Report (tables and plots)"), false);
	m_results_combo->addItem(tr("R-style text"), true);
	m_results_combo->setToolTip(tr("How the Summary and Comparison tabs show results when an analysis is opened. "
	                               "Each analysis view can still switch between the two."));
	bool text_summary = false;
	try { text_summary = Settings::get_boolean("analysis", "text_summary"); } catch (...) { }
	m_results_combo->setCurrentIndex(text_summary ? 1 : 0);
	addField(card, tr("Show model results as"), m_results_combo,
	         tr("Each analysis view can still switch between the two."));

	page->addStretch();
	return scroll;
}

QWidget *PreferencesDialog::createAppearancePage()
{
	QVBoxLayout *page;
	auto *scroll = makePage(page);

	// ── Colours ───────────────────────────────────────────────────────────
	auto *card = addSection(page, tr("Colors"));

	m_theme_combo = new QComboBox;
	m_theme_combo->addItem(tr("Follow system"), Theme::modeToString(ThemeMode::System));
	m_theme_combo->addItem(tr("Light"), Theme::modeToString(ThemeMode::Light));
	m_theme_combo->addItem(tr("Dark"), Theme::modeToString(ThemeMode::Dark));
	m_theme_combo->setCurrentIndex(m_theme_combo->findData(Theme::modeToString(Theme::instance().mode())));
	addField(card, tr("Theme"), m_theme_combo);

	m_accent_combo = new QComboBox;
	m_accent_combo->setToolTip(tr("Color of selections, the play button and other highlights"));
	fillAccentCombo(Theme::instance().accentSetting());
	connect(m_accent_combo, &QComboBox::activated, this, [this](int index) {
		if (m_accent_combo->itemData(index).toString() != QLatin1String("custom"))
			return;
		QColor initial(m_custom_accent.isEmpty() ? QStringLiteral("#F59E0B") : m_custom_accent);
		QColor c = QColorDialog::getColor(initial, this, tr("Accent color"));
		if (c.isValid())
			m_custom_accent = c.name();
		// Show the chosen colour as its own entry and select it.
		fillAccentCombo(m_custom_accent.isEmpty() ? Theme::instance().accentSetting() : m_custom_accent);
	});
	addField(card, tr("Accent color"), m_accent_combo, tr("Selections, the play button and other highlights."));

	m_colormap_combo = new QComboBox;
	m_colormap_combo->addItem(tr("Automatic (follows the theme)"), QStringLiteral("auto"));
	m_colormap_combo->addItem(tr("Ice"), QStringLiteral("ice"));
	m_colormap_combo->addItem(tr("Gray"), QStringLiteral("grey"));
	m_colormap_combo->addItem(tr("Magma"), QStringLiteral("magma"));
	int cm_index = m_colormap_combo->findData(Theme::instance().spectrogramColormapSetting());
	m_colormap_combo->setCurrentIndex(cm_index < 0 ? 0 : cm_index);
	addField(card, tr("Spectrogram colors"), m_colormap_combo);

	// ── Code font ─────────────────────────────────────────────────────────
	card = addSection(page, tr("Code font"));

	m_font_combo = new QFontComboBox;
	m_font_combo->setFontFilters(QFontComboBox::MonospacedFonts);

	m_font_size = new QSpinBox;
	m_font_size->setRange(6, 36);
	m_font_size->setSuffix(tr(" pt"));

	// The code font (console, output, script editor). Its size is in points; the default follows the interface.
	auto code_font = codeFont();
	m_font_combo->setCurrentFont(code_font);
	m_font_size->setValue(qRound(code_font.pointSizeF()));

	auto *font_row = new QHBoxLayout;
	font_row->setSpacing(8);
	font_row->addWidget(m_font_combo, 1);
	font_row->addWidget(m_font_size);
	addWideField(card, tr("Font of the console, the Output panel and scripts"), font_row,
	             tr("Script views opened from then on use the new font; the console and the Output panel use it after a "
	                "restart."));

	// Capture the initial state so accept() can detect actual changes.
	m_initial_font_name = m_font_combo->currentFont().family();
	m_initial_font_size = m_font_size->value();

	page->addStretch();
	return scroll;
}

void PreferencesDialog::fillAccentCombo(const QString &current)
{
	// Each entry shows a swatch of its colour.
	auto swatch = [](const QColor &c) {
		QPixmap pm(14, 14);
		pm.fill(Qt::transparent);
		QPainter p(&pm);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(c);
		p.drawEllipse(QRectF(1, 1, 12, 12));
		return QIcon(pm);
	};

	QSignalBlocker blocker(m_accent_combo);
	m_accent_combo->clear();

	QColor automatic = accentPreset(QStringLiteral("amber"));
#if PHON_MACOS
	if (Theme::instance().systemAccent().isValid())
		automatic = Theme::instance().systemAccent();
	m_accent_combo->addItem(swatch(automatic), tr("Automatic (system accent)"), QStringLiteral("auto"));
#else
	m_accent_combo->addItem(swatch(automatic), tr("Automatic (amber)"), QStringLiteral("auto"));
#endif
	const std::pair<const char *, QString> presets[] = {
		{"amber", tr("Amber")}, {"blue", tr("Blue")}, {"teal", tr("Teal")}, {"violet", tr("Violet")}, {"rose", tr("Rose")}
	};
	for (auto &[key, label] : presets)
		m_accent_combo->addItem(swatch(accentPreset(QString::fromLatin1(key))), label, QString::fromLatin1(key));

	if (current.startsWith(QLatin1Char('#')))
	{
		m_custom_accent = current;
		m_accent_combo->addItem(swatch(QColor(current)), tr("Custom (%1)").arg(current.toUpper()), current);
	}
	m_accent_combo->addItem(tr("Custom..."), QStringLiteral("custom"));

	int index = m_accent_combo->findData(current);
	m_accent_combo->setCurrentIndex(index < 0 ? 0 : index);
}

void PreferencesDialog::accept()
{
	// General
	Settings::set_value("autoload", m_autoload->isChecked());
	Settings::set_value("autosave", m_autosave->isChecked());
	Settings::set_value(Annotation::METADATA_SETTING[0], Annotation::METADATA_SETTING[1], m_textgrid_metadata->isChecked());
	Settings::set_value(TABLE_FORMAT_SETTING[0], TABLE_FORMAT_SETTING[1], String(m_table_format->currentData().toString().toUtf8().constData()));
	Settings::set_value("autohints", m_autohints->isChecked());
	Settings::set_value("restore_views", m_restore_views->isChecked());
	Settings::set_value("concordance", "discard_empty", m_discard_empty->isChecked());
	Settings::set_value("whisper_log", m_whisper_log->isChecked());
	Settings::set_value("check_for_updates", m_check_for_updates->isChecked());
	Settings::set_value("check_plugin_updates", m_check_plugin_updates->isChecked());

	// Praat path
	auto praat_text = m_praat_path->text().trimmed();
#if PHON_MACOS
	if (praat_text.endsWith(".app"))
	{
		praat_text.append("/Contents/MacOS/Praat");
	}
	else if (praat_text.endsWith(".app/"))
	{
		praat_text.append("Contents/MacOS/Praat");
	}
#endif
	Settings::set_value("praat_path", String(praat_text));
	m_praat_path_changed = (praat_text != m_initial_praat_path);

	// Statistics
	Settings::set_value("statistics", "estimation",
	                     String(m_estimation_combo->currentData().toString().toUtf8().constData()));
	Settings::set_value("analysis", "text_summary", m_results_combo->currentData().toBool());

	// Measurement — default query context
	if (m_ctx_none->isChecked())
		Settings::set_value("concordance", "default_context", String("none"));
	else if (m_ctx_labels->isChecked())
		Settings::set_value("concordance", "default_context", String("labels"));
	else
		Settings::set_value("concordance", "default_context", String("kwic"));
	Settings::set_value("concordance", "context_length", intptr_t(m_ctx_length->value()));

	Settings::set_value("query", "parallel", m_parallel_queries->isChecked());
	Settings::set_value("query", "threads", intptr_t(m_query_threads->value()));

	// Measurement — display
	Settings::set_value("display", "hz_decimals", intptr_t(m_hz_decimals->value()));

	// Appearance — theme, applied right away
	auto theme_value = m_theme_combo->currentData().toString();
	Settings::set_value("appearance", "theme", String(theme_value.toUtf8().constData()));
	Theme::instance().setMode(Theme::modeFromString(theme_value));

	auto accent_value = m_accent_combo->currentData().toString();
	if (accent_value != QLatin1String("custom"))
	{
		Settings::set_value("appearance", "accent", String(accent_value.toUtf8().constData()));
		Theme::instance().setAccent(accent_value);
	}

	auto colormap_value = m_colormap_combo->currentData().toString();
	Settings::set_value("appearance", "spectrogram_colormap", String(colormap_value.toUtf8().constData()));
	Theme::instance().setSpectrogramColormap(colormap_value);

	// Appearance: the code font is only stored once the user changes it, so that it otherwise follows the default (the
	// bundled font at the interface's size). Going back to the default clears the preference.
	auto font_name = m_font_combo->currentFont().family();
	auto font_size = m_font_size->value();

	if (font_name != m_initial_font_name || font_size != m_initial_font_size)
	{
		auto default_font = defaultCodeFont();
		bool is_default = (font_name == default_font.family() && font_size == qRound(default_font.pointSizeF()));
		Settings::set_value("code_font", "name", is_default ? String() : String(font_name.toUtf8().constData()));
		Settings::set_value("code_font", "size", (intptr_t) (is_default ? 0 : font_size));

		QMessageBox::information(this, tr("Font changed"),
			tr("The new font will be used in script views opened from now on, and in the console and output panels "
			   "after a restart."));
	}

	m_shortcuts->apply();

	Settings::save();
	QDialog::accept();
}

void PreferencesDialog::reset()
{
	// General
	m_autoload->setChecked(false);
	m_restore_views->setChecked(false);
	m_autosave->setChecked(false);
	m_textgrid_metadata->setChecked(false);
	m_table_format->setCurrentIndex(0);
	m_autohints->setChecked(true);
	m_discard_empty->setChecked(true);
	m_check_for_updates->setChecked(true);
	m_check_plugin_updates->setChecked(true);
	m_whisper_log->setChecked(false);
	m_praat_path->clear();

	// Statistics
	m_estimation_combo->setCurrentIndex(0);  // Frequentist
	m_results_combo->setCurrentIndex(0);     // Report

	// Measurement
	m_ctx_kwic->setChecked(true);
	m_ctx_length->setValue(40);
	m_parallel_queries->setChecked(true);
	m_query_threads->setValue(0);
	m_hz_decimals->setValue(0);

	// Appearance — platform defaults
	m_theme_combo->setCurrentIndex(m_theme_combo->findData(Theme::modeToString(ThemeMode::System)));
	m_colormap_combo->setCurrentIndex(0);
	m_custom_accent.clear();
	fillAccentCombo(QStringLiteral("auto"));
	auto font = defaultCodeFont();
	m_font_combo->setCurrentFont(font);
	m_font_size->setValue(qRound(font.pointSizeF()));

	m_shortcuts->reset();
}

} // namespace phonometrica
