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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cmath>
#include <functional>
#include <type_traits>
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <phon/gui/annotation_view.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/formant_settings_dialog.hpp>
#include <phon/gui/inspector_panel.hpp>
#include <phon/gui/column_summary.hpp>
#include <phon/gui/conc/match_panel.hpp>
#include <phon/gui/conc/concordance_view.hpp>
#include <QTableView>
#include <phon/gui/intensity_settings_dialog.hpp>
#include <phon/gui/pitch_settings_dialog.hpp>
#include <phon/gui/sound_view.hpp>
#include <phon/gui/spectrogram_settings_dialog.hpp>
#include <phon/gui/time_model.hpp>
#include <phon/gui/theme/segmented_control.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// Measurements are not computed live over longer selections: tracking pitch and formants over many seconds would
// make every click wait.
static constexpr double MAX_LIVE_SPAN = 5.0;

// Pause after a selection change before measuring, so that dragging a selection does not measure at every step.
static constexpr int MEASURE_DELAY_MS = 300;

// The label field grows with its content up to this many lines, then scrolls.
static constexpr int MAX_LABEL_LINES = 8;

namespace {

// A heading that shows or hides the widget below it.
QWidget *makeSection(const QString &title, QWidget *body, bool open)
{
	auto *section = new QWidget;
	auto *layout = new QVBoxLayout(section);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	auto *header = new QToolButton(section);
	header->setProperty("sectionHeader", true);
	header->setText(title);
	header->setFont(SignalPainter::labelFont());
	header->setCheckable(true);
	header->setChecked(open);
	header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	header->setIconSize(QSize(12, 12));
	header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	auto setIcon = [header](bool expanded) {
		header->setIcon(Theme::icon(expanded ? QStringLiteral(":/icons/chevron-down.svg")
		                                     : QStringLiteral(":/icons/chevron-right.svg")));
	};
	setIcon(open);
	layout->addWidget(header);

	body->setParent(section);
	body->setVisible(open);
	layout->addWidget(body);

	QObject::connect(header, &QToolButton::toggled, body, [body, setIcon](bool on) {
		body->setVisible(on);
		setIcon(on);
	});

	return section;
}

// Small titled box holding one value (Start, End, Duration).
QWidget *makeCard(const QString &title, QLabel *value)
{
	auto *card = new QWidget;
	card->setObjectName(QStringLiteral("inspectorCard"));
	card->setAttribute(Qt::WA_StyledBackground, true);
	auto *layout = new QVBoxLayout(card);
	layout->setContentsMargins(10, 6, 10, 7);
	layout->setSpacing(2);

	auto *label = new QLabel(title, card);
	QFont small = SignalPainter::labelFont();
	small.setPixelSize(10);
	label->setFont(small);
	Theme::setTone(label, TextTone::Hint);
	layout->addWidget(label);

	value->setParent(card);
	value->setFont(SignalPainter::monoFont(12.5));
	value->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(value);
	return card;
}

QString hertz(double value)
{
	return std::isfinite(value) ? QObject::tr("%1 Hz").arg(qRound(value)) : QStringLiteral("—");
}

// Host one of the analysis settings dialogs in the inspector: no window, no OK/Cancel buttons. Choices made with the
// mouse (lists, boxes, spin boxes) apply after a short pause, and Reset to defaults applies at once. Typed values apply
// when Enter is pressed or Apply is clicked: applying them while they are typed would check half-typed numbers (an
// emptied field, "1" on the way to "100") and complain about them. Apply stays visible, and is enabled while a typed
// value has not been applied, so that it is clear when a change is pending. Everything goes through the dialog's own
// onApply(), so that validation and saving stay in one place. Returns the Apply button, which the caller disables when
// the dialog reports that its settings were applied (null if the buttons could not be found).
QPushButton *embedSettingsDialog(QDialog *dialog, QObject *receiver)
{
	dialog->setWindowFlags(Qt::Widget);
	dialog->setSizeGripEnabled(false);
	// As a window the dialog has a comfortable minimum width; in the panel it follows the panel's width.
	dialog->setMinimumSize(0, 0);
	dialog->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	// Escape and Enter would reject or accept the dialog, i.e. hide it and revert changes: ignore them here.
	dialog->installEventFilter(receiver);

	QPushButton *apply = nullptr, *reset = nullptr;
	for (auto *button : dialog->findChildren<QPushButton *>())
	{
		QString text = button->text().remove(QLatin1Char('&'));
		if (text == QLatin1String("Apply"))
			apply = button;
		else if (text == QLatin1String("Reset to defaults"))
			reset = button;
		else if (text == QLatin1String("OK") || text == QLatin1String("Cancel"))
			button->hide();
		button->setAutoDefault(false);
		button->setDefault(false);
	}
	if (!apply)
		return nullptr; // translated button texts: keep the buttons and let the user apply

	apply->setProperty("primary", true);
	apply->setToolTip(QObject::tr("Apply the values you typed (or press Enter in a field)"));
	apply->setEnabled(false);

	auto apply_now = [dialog]() { QMetaObject::invokeMethod(dialog, "onApply"); };

	auto *timer = new QTimer(dialog);
	timer->setSingleShot(true);
	timer->setInterval(350);
	QObject::connect(timer, &QTimer::timeout, dialog, apply_now);
	auto later = [timer]() { timer->start(); };

	for (auto *w : dialog->findChildren<QSpinBox *>())
		QObject::connect(w, &QSpinBox::valueChanged, timer, later);
	for (auto *w : dialog->findChildren<QDoubleSpinBox *>())
		QObject::connect(w, &QDoubleSpinBox::valueChanged, timer, later);
	for (auto *w : dialog->findChildren<QComboBox *>())
		QObject::connect(w, &QComboBox::currentIndexChanged, timer, later);
	for (auto *w : dialog->findChildren<QCheckBox *>())
		QObject::connect(w, &QCheckBox::toggled, timer, later);
	// A radio button may enable an empty field that must be filled first (Custom window size): applying would complain
	// about the empty field, so the change waits for Enter or Apply, with the field focused.
	auto empty_field = [dialog]() -> QLineEdit * {
		for (auto *w : dialog->findChildren<QLineEdit *>())
		{
			if (qobject_cast<QAbstractSpinBox *>(w->parentWidget()) || qobject_cast<QComboBox *>(w->parentWidget()))
				continue;
			if (w->isEnabled() && w->text().trimmed().isEmpty())
				return w;
		}
		return nullptr;
	};
	for (auto *w : dialog->findChildren<QRadioButton *>())
	{
		// The dialog's own handler, which enables the field, is connected first and runs before this one.
		QObject::connect(w, &QRadioButton::toggled, timer, [timer, apply, empty_field]() {
			if (auto *field = empty_field())
			{
				timer->stop();
				apply->setEnabled(true);
				field->setFocus();
			}
			else
			{
				timer->start();
			}
		});
	}
	for (auto *w : dialog->findChildren<QSlider *>())
		QObject::connect(w, &QSlider::valueChanged, timer, later);
	for (auto *w : dialog->findChildren<QLineEdit *>())
	{
		// The line edits inside spin and combo boxes are covered above.
		if (qobject_cast<QAbstractSpinBox *>(w->parentWidget()) || qobject_cast<QComboBox *>(w->parentWidget()))
			continue;
		// Typing marks the section as pending (textEdited is not sent when the dialog fills the field itself);
		// Enter applies.
		QObject::connect(w, &QLineEdit::textEdited, apply, [apply]() { apply->setEnabled(true); });
		QObject::connect(w, &QLineEdit::returnPressed, dialog, apply_now);
	}

	// Reset to defaults only fills the fields in a dialog (to be confirmed with Apply or OK); here it applies them.
	if (reset)
	{
		reset->setToolTip(QObject::tr("Go back to the default values and apply them"));
		QObject::connect(reset, &QPushButton::clicked, dialog, apply_now);
	}

	return apply;
}

} // namespace

InspectorPanel::InspectorPanel(QWidget *file_page, QWidget *parent) :
		QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	auto *tab_row = new QHBoxLayout;
	tab_row->setContentsMargins(10, 14, 10, 10);
	m_tabs = new SegmentedControl(this);
	m_tabs->addSegment(QIcon(), tr("Selection"));
	m_tabs->addSegment(QIcon(), tr("File"));
	m_tabs->addSegment(QIcon(), tr("Signal"));
	tab_row->addWidget(m_tabs);
	tab_row->addStretch();
	layout->addLayout(tab_row);

	m_pages = new QStackedWidget(this);
	m_pages->addWidget(createSelectionPage());
	m_pages->addWidget(file_page);
	// The Signal page is built when first shown: the settings dialogs it hosts read the settings when they are
	// created, and at startup the defaults may not have been filled in yet.
	m_pages->addWidget(new QWidget(this));
	layout->addWidget(m_pages, 1);

	// A tab chosen by the user stays.
	connect(m_tabs, &SegmentedControl::currentIndexChanged, this, [this](int page) {
		m_auto_file = false;
		showPage(page);
	});

	// Focus moving into the view (a click in a plot or a layer) counts as working in it again.
	connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
		if (now && m_view && m_view->isAncestorOf(now))
			onViewActivity();
	});

	m_measure_timer = new QTimer(this);
	m_measure_timer->setSingleShot(true);
	m_measure_timer->setInterval(MEASURE_DELAY_MS);
	connect(m_measure_timer, &QTimer::timeout, this, &InspectorPanel::measure);

	// The coloured dots of the measurements are drawn from the theme.
	connect(&Theme::instance(), &Theme::themeChanged, this, &InspectorPanel::refreshSelection);

	setView(nullptr);
}

QWidget *InspectorPanel::createSelectionPage()
{
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	auto *page = new QWidget(scroll);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(14, 6, 14, 14);
	layout->setSpacing(12);

	m_empty = new QLabel(tr("Select an event or a portion of the signal."), page);
	m_empty->setWordWrap(true);
	m_empty->setAlignment(Qt::AlignCenter);
	Theme::setTone(m_empty, TextTone::Hint);
	layout->addWidget(m_empty);

	m_selection = new QWidget(page);
	auto *sel = new QVBoxLayout(m_selection);
	sel->setContentsMargins(0, 0, 0, 0);
	sel->setSpacing(12);

	// Heading: a large glyph for short labels (phones), then what is selected and where.
	auto *heading = new QHBoxLayout;
	heading->setSpacing(12);
	m_glyph = new QLabel(m_selection);
	m_glyph->setObjectName(QStringLiteral("inspectorGlyph"));
	m_glyph->setFixedSize(54, 54);
	m_glyph->setAlignment(Qt::AlignCenter);
	QFont glyph_font = ipaFont();
	glyph_font.setPixelSize(26);
	m_glyph->setFont(glyph_font);
	heading->addWidget(m_glyph);

	auto *titles = new QVBoxLayout;
	titles->setSpacing(2);
	m_event_title = new QLabel(m_selection);
	QFont title_font = font();
	title_font.setWeight(QFont::DemiBold);
	m_event_title->setFont(title_font);
	m_event_subtitle = new QLabel(m_selection);
	Theme::setTone(m_event_subtitle, TextTone::Hint);
	m_event_subtitle->setWordWrap(true);
	titles->addWidget(m_event_title);
	titles->addWidget(m_event_subtitle);
	heading->addLayout(titles, 1);
	heading->setAlignment(titles, Qt::AlignVCenter);
	sel->addLayout(heading);

	// Label editor.
	m_label_block = new QWidget(m_selection);
	auto *label_layout = new QVBoxLayout(m_label_block);
	label_layout->setContentsMargins(0, 0, 0, 0);
	label_layout->setSpacing(5);
	auto *label_row = new QHBoxLayout;
	auto *label_title = new QLabel(tr("Label"), m_label_block);
	Theme::makeSectionLabel(label_title);
	label_row->addWidget(label_title);
	label_row->addStretch();
	auto *ipa_button = new QToolButton(m_label_block);
	ipa_button->setIcon(Theme::icon(QStringLiteral(":/icons/keyboard.svg")));
	ipa_button->setToolTip(tr("Show the IPA keyboard"));
	ipa_button->setAutoRaise(true);
	ipa_button->setFocusPolicy(Qt::NoFocus);
	connect(ipa_button, &QToolButton::clicked, this, &InspectorPanel::ipaKeyboardRequested);
	label_row->addWidget(ipa_button);
	label_layout->addLayout(label_row);

	m_label_edit = new QPlainTextEdit(m_label_block);
	m_label_edit->setObjectName(QStringLiteral("inspectorLabel"));
	m_label_edit->setFont(ipaFont(13));
	m_label_edit->setTabChangesFocus(true);
	m_label_edit->setLineWrapMode(QPlainTextEdit::WidgetWidth);
	// Its height is set from its content (adjustLabelHeight): it must not claim the spare space of the page.
	m_label_edit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_label_edit->setToolTip(tr("Enter applies the change, Shift+Enter starts a new line, Escape reverts"));
	m_label_edit->installEventFilter(this);
	connect(m_label_edit, &QPlainTextEdit::textChanged, this, &InspectorPanel::adjustLabelHeight);
	label_layout->addWidget(m_label_edit);
	sel->addWidget(m_label_block);

	// Times.
	auto *cards = new QGridLayout;
	cards->setSpacing(8);
	m_start = new QLabel;
	m_end = new QLabel;
	m_duration = new QLabel;
	cards->addWidget(makeCard(tr("Start"), m_start), 0, 0);
	cards->addWidget(makeCard(tr("End"), m_end), 0, 1);
	cards->addWidget(makeCard(tr("Duration"), m_duration), 0, 2);
	sel->addLayout(cards);

	// Measurements.
	auto *measures = new QWidget(m_selection);
	auto *mlayout = new QVBoxLayout(measures);
	mlayout->setContentsMargins(0, 4, 0, 0);
	mlayout->setSpacing(6);

	m_measure_title = new QLabel(tr("Measurements"), measures);
	Theme::makeSectionLabel(m_measure_title);
	mlayout->addWidget(m_measure_title);

	m_measure_status = new QLabel(measures);
	m_measure_status->setWordWrap(true);
	Theme::setTone(m_measure_status, TextTone::Hint, true);
	mlayout->addWidget(m_measure_status);

	auto *grid = new QGridLayout;
	grid->setHorizontalSpacing(8);
	grid->setVerticalSpacing(4);
	auto addRow = [&](int row, const QString &name, ThemeRole colour) {
		auto *key = new QLabel(measures);
		key->setProperty("role", static_cast<int>(colour));
		key->setProperty("name", name);
		auto *value = new QLabel(QStringLiteral("—"), measures);
		value->setFont(SignalPainter::monoFont(12.5));
		value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		value->setTextInteractionFlags(Qt::TextSelectableByMouse);
		grid->addWidget(key, row, 0);
		grid->addWidget(value, row, 1);
		return value;
	};
	m_pitch = addRow(0, tr("Pitch"), ThemeRole::Pitch);
	for (int i = 0; i < 3; i++)
		m_formants.append(addRow(1 + i, QStringLiteral("F%1").arg(i + 1), i % 2 ? ThemeRole::FormantAlt : ThemeRole::Formant));
	m_intensity = addRow(4, tr("Intensity"), ThemeRole::Intensity);
	grid->setColumnStretch(0, 1);
	mlayout->addLayout(grid);

	m_copy = new QPushButton(tr("Copy values"), measures);
	m_copy->setToolTip(tr("Copy the times and measurements, tab-separated, to paste them in a spreadsheet"));
	connect(m_copy, &QPushButton::clicked, this, &InspectorPanel::copyValues);
	mlayout->addWidget(m_copy, 0, Qt::AlignLeft);

	sel->addWidget(measures);
	layout->addWidget(m_selection);
	layout->addStretch();

	scroll->setWidget(page);

	// For a dataset or a concordance, the summary of the current column takes the place of the selection.
	auto *summary_scroll = new QScrollArea(this);
	summary_scroll->setWidgetResizable(true);
	summary_scroll->setFrameShape(QFrame::NoFrame);
	summary_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	// In a concordance, the match of the current row comes first.
	auto *summary_page = new QWidget(summary_scroll);
	auto *summary_layout = new QVBoxLayout(summary_page);
	summary_layout->setContentsMargins(0, 0, 0, 0);
	summary_layout->setSpacing(6);
	m_match_panel = new MatchPanel(summary_page);
	summary_layout->addWidget(m_match_panel);
	m_column_summary = new ColumnSummary(summary_page);
	summary_layout->addWidget(m_column_summary, 1);
	summary_scroll->setWidget(summary_page);

	m_selection_stack = new QStackedWidget(this);
	m_selection_stack->addWidget(scroll);
	m_selection_stack->addWidget(summary_scroll);
	return m_selection_stack;
}

QWidget *InspectorPanel::createSignalPage()
{
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	auto *page = new QWidget(scroll);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(8, 4, 8, 12);
	layout->setSpacing(4);

	auto *hint = new QLabel(tr("Changes apply to the open views right away. Typed values apply when you press Enter "
	                           "or click Apply."), page);
	hint->setWordWrap(true);
	hint->setContentsMargins(6, 0, 6, 4);
	Theme::setTone(hint, TextTone::Hint);
	layout->addWidget(hint);

	// The settings are shared by all views: redraw every open sound and annotation view, then measure again.
	auto applied = [this]() {
		for (auto *top : QApplication::topLevelWidgets())
		{
			for (auto *view : top->findChildren<SoundView *>())
				view->applyAnalysisSettings();
		}
		if (m_sound_view)
			m_measure_timer->start();
	};

	// Once a section's settings are applied, nothing is pending in it any more.
	auto addSection = [&](auto *dialog, const QString &title, bool expanded) {
		auto *apply = embedSettingsDialog(dialog, this);
		using Dialog = std::remove_pointer_t<decltype(dialog)>;
		connect(dialog, &Dialog::settingsApplied, this, [apply, applied]() {
			if (apply)
				apply->setEnabled(false);
			applied();
		});
		m_signal_sections.append(makeSection(title, dialog, expanded));
		layout->addWidget(m_signal_sections.last());
	};
	addSection(new SpectrogramSettingsDialog(page), tr("Spectrogram"), true);
	addSection(new PitchSettingsDialog(page), tr("Pitch"), false);
	addSection(new FormantSettingsDialog(page), tr("Formants"), false);
	addSection(new IntensitySettingsDialog(page), tr("Intensity"), false);

	layout->addStretch();
	scroll->setWidget(page);
	m_signal_scroll = scroll;
	return scroll;
}

void InspectorPanel::showPage(int page)
{
	if (page == SignalPage && !m_signal_built)
	{
		m_signal_built = true;
		auto *placeholder = m_pages->widget(SignalPage);
		m_pages->insertWidget(SignalPage, createSignalPage());
		m_pages->removeWidget(placeholder);
		placeholder->deleteLater();
	}
	m_pages->setCurrentIndex(page);
	m_tabs->setCurrentIndex(page);
}

void InspectorPanel::showSignalSettings(int section)
{
	// No signal settings for an annotation shown without a sound.
	if (m_sound_view && !m_sound_view->hasSound())
		return;
	m_auto_file = false;
	showPage(SignalPage);
	if (section < 0 || section >= m_signal_sections.size())
		return;

	// Open the section (its header is a checkable button) and bring it into view once the layout has settled.
	auto *target = m_signal_sections[section];
	if (auto *header = target->findChild<QToolButton *>(QString(), Qt::FindDirectChildrenOnly))
		header->setChecked(true);
	QTimer::singleShot(0, this, [this, target]() {
		if (m_signal_scroll)
			m_signal_scroll->verticalScrollBar()->setValue(target->y());
	});
}

void InspectorPanel::showFileForSelection()
{
	if (m_pages->currentIndex() != FilePage)
	{
		m_auto_file = true;
		showPage(FilePage);
	}
}

void InspectorPanel::onViewActivity()
{
	// Only views with something to show in the Selection tab: sound and annotation views, data tables, scripts.
	if (!m_auto_file || !m_view || (!m_sound_view && !m_view->dataTableView() && !m_view->inspectorPage()))
		return;
	m_auto_file = false;
	showPage(SelectionPage);
	emit returnedToView();
}

void InspectorPanel::setView(View *view)
{
	for (auto &c : m_view_connections)
		disconnect(c);
	m_view_connections.clear();

	m_view = view;
	m_sound_view = qobject_cast<SoundView *>(view);
	m_annot_view = qobject_cast<AnnotationView *>(view);
	QTableView *table = view ? view->dataTableView() : nullptr;

	bool has_signal = !m_sound_view.isNull();
	// A page of the view itself (the outline of a script) takes the place of the selection, under its own name.
	QWidget *view_page = view ? view->inspectorPage() : nullptr;
	bool has_selection = has_signal || table || view_page;
	// The Signal settings only concern a sound: not an annotation shown without one.
	bool has_sound = has_signal && m_sound_view->hasSound();
	m_tabs->setSegmentText(SelectionPage, view_page ? view->inspectorPageTitle() : tr("Selection"));
	m_tabs->setSegmentVisible(SignalPage, !view_page);
	m_tabs->setSegmentEnabled(SelectionPage, has_selection);
	m_tabs->setSegmentEnabled(SignalPage, has_sound);
	m_tabs->setSegmentToolTip(SignalPage, has_signal && !has_sound
		? tr("Not available: no sound file is bound to this annotation") : QString());
	if (has_signal && !has_sound && m_pages->currentIndex() == SignalPage)
		showPage(SelectionPage);

	// A data table: the Selection tab summarizes its current column.
	if (view_page)
	{
		// It stays in the stack until the view deletes it.
		if (m_selection_stack->indexOf(view_page) < 0)
			m_selection_stack->addWidget(view_page);
		m_selection_stack->setCurrentWidget(view_page);
	}
	else
	{
		m_selection_stack->setCurrentIndex(table ? 1 : 0);
	}
	m_column_summary->setTable(table);
	m_match_panel->setView(qobject_cast<ConcordanceView *>(view));

	if (table || view_page)
	{
		// Back to Selection if File was only shown for another document or for a picked file.
		if (m_pages->currentIndex() == FilePage && (property("forcedFile").toBool() || m_auto_file))
			showPage(SelectionPage);
		if (m_pages->currentIndex() == SignalPage)
			showPage(SelectionPage);
		setProperty("forcedFile", false);
		m_auto_file = false;
	}
	else if (has_signal)
	{
		auto *model = m_sound_view->timeModel();
		auto refresh = [this]() { refreshSelection(); };
		auto activity = [this]() { onViewActivity(); refreshSelection(); };
		m_view_connections << connect(model, &TimeModel::selectionChanged, this, activity);
		m_view_connections << connect(model, &TimeModel::selectionCleared, this, activity);
		m_view_connections << connect(m_sound_view.data(), &View::undoRedoChanged, this, refresh);
		if (m_annot_view)
			m_view_connections << connect(m_annot_view.data(), &AnnotationView::eventSelectionChanged, this, activity);

		// Back to Selection if File was only shown for another document or for a picked file.
		if (m_pages->currentIndex() == FilePage && (property("forcedFile").toBool() || m_auto_file))
			showPage(SelectionPage);
		setProperty("forcedFile", false);
		m_auto_file = false;
	}
	else if (m_pages->currentIndex() != FilePage)
	{
		// Other documents only have file information.
		showPage(FilePage);
		setProperty("forcedFile", true);
	}

	refreshSelection();
}

void InspectorPanel::refreshSelection()
{
	TimeModel *model = m_sound_view ? m_sound_view->timeModel() : nullptr;

	// Over a span the values are means, said once in the heading; at a point they are not.
	const bool span = model && model->hasSpanSelection();
	m_measure_title->setText(span ? tr("Measurements (mean)") : tr("Measurements"));

	// Measurement rows: names with a dot in the series colour (rebuilt so that a theme change recolours them).
	for (auto *key : m_selection->findChildren<QLabel *>())
	{
		QVariant role = key->property("role");
		if (!role.isValid())
			continue;
		QString colour = Theme::color(static_cast<ThemeRole>(role.toInt())).name();
		QString name = key->property("name").toString();
		key->setText(QStringLiteral("<span style=\"color:%1\">●</span>&nbsp;&nbsp;%2").arg(colour, name.toHtmlEscaped()));
	}

	if (!model || !model->hasSelection())
	{
		m_empty->setVisible(true);
		m_selection->setVisible(false);
		m_has_event = false;
		return;
	}
	m_empty->setVisible(false);
	m_selection->setVisible(true);

	double t1 = model->selectionStart();
	double t2 = model->selectionEnd();
	bool point = model->hasPointSelection();

	AnnotationView::SelectedEvent event;
	m_has_event = m_annot_view && m_annot_view->selectedEvent(event);

	if (m_has_event)
	{
		QString kind = event.instant ? tr("Instant %1 of %2") : tr("Interval %1 of %2");
		m_event_title->setText(kind.arg(event.index + 1).arg(event.count));
		m_event_subtitle->setText(event.layer_name.isEmpty() ? tr("Layer %1").arg(event.layer + 1)
		                                                       : event.layer_name);

		// Do not overwrite a label being typed.
		if (!m_label_edit->hasFocus() || m_shown_label != event.text)
		{
			if (m_label_edit->toPlainText() != event.text)
				m_label_edit->setPlainText(event.text);
			m_shown_label = event.text;
		}
		m_label_block->setVisible(true);

		// A large glyph only for short labels, such as phones.
		QString trimmed = event.text.trimmed();
		bool short_label = !trimmed.isEmpty() && trimmed.size() <= 4 && !trimmed.contains(QLatin1Char(' '));
		m_glyph->setText(trimmed);
		m_glyph->setVisible(short_label);
	}
	else
	{
		m_event_title->setText(point ? tr("Cursor") : tr("Time selection"));
		m_event_subtitle->setText(m_annot_view ? tr("Click an event in a layer to see and edit its label.")
		                                       : QString());
		m_label_block->setVisible(false);
		m_glyph->setVisible(false);
		m_shown_label.clear();
	}

	m_start->setText(tr("%1 s").arg(t1, 0, 'f', 3));
	m_end->setText(point ? QStringLiteral("—") : tr("%1 s").arg(t2, 0, 'f', 3));
	m_duration->setText(point ? QStringLiteral("—") : tr("%1 ms").arg(qRound64((t2 - t1) * 1000)));

	// Measurements follow after a pause, if there is a sound to measure.
	if (m_sound_view && !m_sound_view->hasSound())
	{
		m_measure_timer->stop();
		m_measure_status->setText(tr("No sound file is bound to this annotation: nothing to measure."));
		m_measure_status->setVisible(true);
		m_pitch->setText(QStringLiteral("—"));
		m_intensity->setText(QStringLiteral("—"));
		for (auto *f : m_formants)
			f->setText(QStringLiteral("—"));
		m_copy->setEnabled(false);
		return;
	}
	if (t2 - t1 > MAX_LIVE_SPAN)
	{
		m_measure_timer->stop();
		m_measure_status->setText(tr("Select %1 s or less to measure.").arg(MAX_LIVE_SPAN, 0, 'f', 0));
		m_measure_status->setVisible(true);
		m_pitch->setText(QStringLiteral("—"));
		m_intensity->setText(QStringLiteral("—"));
		for (auto *f : m_formants)
			f->setText(QStringLiteral("—"));
		m_copy->setEnabled(false);
		return;
	}

	m_measure_status->setText(tr("Measuring…"));
	m_measure_status->setVisible(true);
	m_measure_timer->start();
}

void InspectorPanel::measure()
{
	TimeModel *model = m_sound_view ? m_sound_view->timeModel() : nullptr;
	if (!model || !model->hasSelection())
		return;

	double t1 = model->selectionStart();
	double t2 = model->selectionEnd();
	if (t2 - t1 > MAX_LIVE_SPAN)
		return;

	QApplication::setOverrideCursor(Qt::BusyCursor);
	auto m = m_sound_view->measure(t1, t2);
	QApplication::restoreOverrideCursor();

	m_pitch->setText(hertz(m.pitch));
	for (int i = 0; i < m_formants.size(); i++)
		m_formants[i]->setText(i < (int) m.formants.size() ? hertz(m.formants[i]) : QStringLiteral("—"));
	m_intensity->setText(std::isfinite(m.intensity) ? tr("%1 dB").arg(m.intensity, 0, 'f', 1)
	                                                : QStringLiteral("—"));

	// Say what was measured when it is not exactly the selection.
	QString note;
	if (!m.point && (t2 - t1) < 0.03)
		note = tr("Means over 30 ms around the centre of the selection.");
	if (m.channel == 0)
		note += (note.isEmpty() ? QString() : QStringLiteral(" ")) + tr("Average of all channels.");
	else if (m_sound_view->visibleChannels().size() > 1)
		note += (note.isEmpty() ? QString() : QStringLiteral(" ")) + tr("Channel %1.").arg(m.channel);
	m_measure_status->setText(note);
	m_measure_status->setVisible(!note.isEmpty());
	m_copy->setEnabled(true);
}

void InspectorPanel::copyValues()
{
	QStringList header{tr("start"), tr("end"), tr("pitch"), QStringLiteral("F1"), QStringLiteral("F2"),
	                   QStringLiteral("F3"), tr("intensity")};
	auto strip = [](QLabel *l) {
		QString t = l->text();
		t.remove(QStringLiteral(" Hz")).remove(QStringLiteral(" dB")).remove(QStringLiteral(" s"));
		return t == QStringLiteral("—") ? QString() : t;
	};
	QStringList values{strip(m_start), strip(m_end), strip(m_pitch)};
	for (auto *f : m_formants)
		values << strip(f);
	values << strip(m_intensity);
	QApplication::clipboard()->setText(header.join(QLatin1Char('\t')) + QLatin1Char('\n') +
	                                   values.join(QLatin1Char('\t')) + QLatin1Char('\n'));
}

void InspectorPanel::commitLabel()
{
	if (!m_annot_view || !m_has_event)
		return;
	QString text = m_label_edit->toPlainText();
	if (text == m_shown_label)
		return;
	m_shown_label = text;
	m_annot_view->setSelectedEventText(text);
}

void InspectorPanel::revertLabel()
{
	m_label_edit->setPlainText(m_shown_label);
	m_label_edit->moveCursor(QTextCursor::End);
}

void InspectorPanel::adjustLabelHeight()
{
	// One line minimum, MAX_LABEL_LINES maximum, then a scroll bar.
	int lines = std::max(1, (int) m_label_edit->document()->documentLayout()->documentSize().height());
	lines = std::min(lines, MAX_LABEL_LINES);
	QFontMetrics fm(m_label_edit->font());
	int frame = m_label_edit->frameWidth() * 2;
	auto margins = m_label_edit->contentsMargins();
	int h = lines * fm.lineSpacing() + int(2 * m_label_edit->document()->documentMargin()) + frame
	        + margins.top() + margins.bottom() + 4;
	m_label_edit->setFixedHeight(h);
}

bool InspectorPanel::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_label_edit)
	{
		if (event->type() == QEvent::ShortcutOverride)
		{
			// Keep window-level shortcuts (Escape, Enter) from stealing the keys the field handles.
			auto *ke = static_cast<QKeyEvent *>(event);
			if (ke->key() == Qt::Key_Escape || ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
			{
				ke->accept();
				return true;
			}
		}
		else if (event->type() == QEvent::KeyPress)
		{
			auto *ke = static_cast<QKeyEvent *>(event);
			if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && !(ke->modifiers() & Qt::ShiftModifier))
			{
				commitLabel();
				return true;
			}
			if (ke->key() == Qt::Key_Escape)
			{
				revertLabel();
				return true;
			}
		}
		else if (event->type() == QEvent::FocusOut)
		{
			commitLabel();
		}
		return QWidget::eventFilter(watched, event);
	}

	// Embedded settings dialogs: Escape and Enter would close them (and Escape revert their changes).
	if (qobject_cast<QDialog *>(watched) && event->type() == QEvent::KeyPress)
	{
		auto *ke = static_cast<QKeyEvent *>(event);
		if (ke->key() == Qt::Key_Escape || ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
			return true;
	}

	return QWidget::eventFilter(watched, event);
}

} // namespace phonometrica
