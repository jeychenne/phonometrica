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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QEvent>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QScrollArea>
#include <QShortcut>
#include <QVBoxLayout>
#include <map>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/info_panel.hpp>
#include <phon/gui/csv_dialog.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/application/project.hpp>
#include <phon/application/protocol_file.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/bookmark.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// A one-line label that elides its text to fit its width; the full text is in the tooltip.
class ElidedLabel : public QLabel
{
public:

	explicit ElidedLabel(QWidget *parent = nullptr, Qt::TextElideMode mode = Qt::ElideMiddle) :
			QLabel(parent), m_mode(mode)
	{
		setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	}

	void setFullText(const QString &text, const QString &tooltip = QString())
	{
		m_text = text;
		setToolTip(tooltip.isEmpty() ? text : tooltip);
		elide();
	}

	QSize minimumSizeHint() const override
	{
		return {16, QLabel::minimumSizeHint().height()};
	}

protected:

	void resizeEvent(QResizeEvent *event) override
	{
		QLabel::resizeEvent(event);
		elide();
	}

	void changeEvent(QEvent *event) override
	{
		QLabel::changeEvent(event);
		if (event->type() == QEvent::FontChange)
			elide();
	}

private:

	void elide()
	{
		QLabel::setText(fontMetrics().elidedText(m_text, m_mode, std::max(width(), 16)));
	}

	QString m_text;
	Qt::TextElideMode m_mode;
};

namespace {

// Height of a row of the properties table.
constexpr int ROW_HEIGHT = 28;

QString fromString(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

// Small titled box holding one value, as in the Selection tab.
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

// A heading in small capitals, with room for buttons on its right.
QHBoxLayout *makeSectionRow(const QString &title, QWidget *parent)
{
	auto *row = new QHBoxLayout;
	row->setContentsMargins(0, 0, 0, 0);
	row->setSpacing(2);
	auto *label = new QLabel(title, parent);
	Theme::makeSectionLabel(label);
	// Spare height goes to the page's stretch, not to headings.
	label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	row->addWidget(label);
	return row;
}

QToolButton *makeIconButton(const QString &icon, const QString &tip, QWidget *parent)
{
	auto *button = new QToolButton(parent);
	button->setIcon(Theme::icon(icon));
	button->setToolTip(tip);
	button->setAutoRaise(true);
	return button;
}

// The icon and the name of a kind of file, in the singular and the plural.
struct FileKind
{
	QString icon;
	QString singular;
	QString plural;
};

FileKind fileKind(Document *doc)
{
	if (dynamic_cast<Sound *>(doc))
		return {QStringLiteral(":/icons/waveform.svg"), InfoPanel::tr("Sound"), InfoPanel::tr("sounds")};
	if (dynamic_cast<Annotation *>(doc))
		return {QStringLiteral(":/icons/annotation.svg"), InfoPanel::tr("Annotation"), InfoPanel::tr("annotations")};
	if (dynamic_cast<Script *>(doc))
		return {QStringLiteral(":/icons/file-terminal.svg"), InfoPanel::tr("Script"), InfoPanel::tr("scripts")};
	if (dynamic_cast<Note *>(doc))
		return {QStringLiteral(":/icons/file-text.svg"), InfoPanel::tr("Note"), InfoPanel::tr("notes")};
	if (dynamic_cast<Bookmark *>(doc))
		return {QStringLiteral(":/icons/file-bookmarked.svg"), InfoPanel::tr("Bookmark"), InfoPanel::tr("bookmarks")};
	if (dynamic_cast<Concordance *>(doc))
		return {QStringLiteral(":/icons/concordance.svg"), InfoPanel::tr("Concordance"), InfoPanel::tr("concordances")};
	if (dynamic_cast<Dataset *>(doc))
		return {QStringLiteral(":/icons/file-spreadsheet.svg"), InfoPanel::tr("Dataset"), InfoPanel::tr("datasets")};
	if (dynamic_cast<Analysis *>(doc))
		return {QStringLiteral(":/icons/statistics.svg"), InfoPanel::tr("Analysis"), InfoPanel::tr("analyses")};
	if (dynamic_cast<Query *>(doc))
		return {QStringLiteral(":/icons/file-search-corner.svg"), InfoPanel::tr("Query"), InfoPanel::tr("queries")};
	if (dynamic_cast<ProtocolFile *>(doc))
		return {QStringLiteral(":/icons/clipboard-list.svg"), InfoPanel::tr("Coding protocol"),
		        InfoPanel::tr("coding protocols")};
	return {QStringLiteral(":/icons/file-text.svg"), InfoPanel::tr("File"), InfoPanel::tr("files")};
}

int typeIndex(const Property &prop)
{
	if (prop.type() == typeid(double)) return 1;
	if (prop.type() == typeid(bool)) return 2;
	return 0;
}

} // namespace

InfoPanel::InfoPanel(Project *project, QWidget *parent) :
	QWidget(parent), m_project(project)
{
	setupUi();
	onSelectionChanged({});

	// Icons drawn into labels and the colours of the table's items are set when the page is filled.
	connect(&Theme::instance(), &Theme::themeChanged, this, [this]() {
		if (!m_selected_docs.isEmpty())
		{
			refreshHeading();
			refreshDetails();
			refreshProperties();
		}
	});
}


// ─────────────────────────────────────────────────
//  UI setup
// ─────────────────────────────────────────────────

void InfoPanel::setupUi()
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);

	m_stack = new QStackedWidget(this);
	layout->addWidget(m_stack);

	auto *empty = new QLabel(tr("Select a file in the project to see its properties."));
	empty->setAlignment(Qt::AlignCenter);
	empty->setWordWrap(true);
	empty->setContentsMargins(14, 14, 14, 14);
	Theme::setTone(empty, TextTone::Hint);
	m_empty_page_index = m_stack->addWidget(empty);
	m_file_page_index = m_stack->addWidget(createFilePage());

	m_description_timer = new QTimer(this);
	m_description_timer->setSingleShot(true);
	m_description_timer->setInterval(400);
	connect(m_description_timer, &QTimer::timeout, this, &InfoPanel::commitDescription);
}

QWidget *InfoPanel::createFilePage()
{
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	auto *page = new QWidget(scroll);
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(14, 6, 14, 14);
	layout->setSpacing(12);

	// ── Heading: the kind of file, its name and type ──
	auto *heading = new QHBoxLayout;
	heading->setSpacing(12);
	m_glyph = new QLabel(page);
	m_glyph->setObjectName(QStringLiteral("inspectorGlyph"));
	m_glyph->setFixedSize(44, 44);
	m_glyph->setAlignment(Qt::AlignCenter);
	heading->addWidget(m_glyph);

	auto *titles = new QVBoxLayout;
	titles->setSpacing(2);
	m_title = new ElidedLabel(page);
	QFont title_font = font();
	title_font.setWeight(QFont::DemiBold);
	m_title->setFont(title_font);
	m_subtitle = new QLabel(page);
	m_subtitle->setWordWrap(true);
	Theme::setTone(m_subtitle, TextTone::Hint);
	titles->addWidget(m_title);
	titles->addWidget(m_subtitle);
	heading->addLayout(titles, 1);
	heading->setAlignment(titles, Qt::AlignVCenter);
	layout->addLayout(heading);

	// ── Sound: duration, sample rate, channels ──
	m_sound_cards = new QWidget(page);
	auto *cards = new QGridLayout(m_sound_cards);
	cards->setContentsMargins(0, 0, 0, 0);
	cards->setSpacing(8);
	m_duration = new QLabel;
	m_rate = new QLabel;
	m_channels = new QLabel;
	cards->addWidget(makeCard(tr("Duration"), m_duration), 0, 0);
	cards->addWidget(makeCard(tr("Sample rate"), m_rate), 0, 1);
	cards->addWidget(makeCard(tr("Channels"), m_channels), 0, 2);
	layout->addWidget(m_sound_cards);

	m_status = new QLabel(page);
	m_status->setWordWrap(true);
	Theme::setTone(m_status, TextTone::Error);
	layout->addWidget(m_status);

	// ── Annotation: its sound file ──
	m_binding = new QWidget(page);
	auto *binding = new QVBoxLayout(m_binding);
	binding->setContentsMargins(0, 0, 0, 0);
	binding->setSpacing(5);
	binding->addLayout(makeSectionRow(tr("Sound file"), m_binding));
	auto *sound_card = new QWidget(m_binding);
	sound_card->setObjectName(QStringLiteral("inspectorCard"));
	sound_card->setAttribute(Qt::WA_StyledBackground, true);
	auto *sound_row = new QHBoxLayout(sound_card);
	sound_row->setContentsMargins(10, 5, 5, 5);
	sound_row->setSpacing(8);
	m_binding_icon = new QLabel(sound_card);
	m_binding_icon->setFixedSize(16, 16);
	sound_row->addWidget(m_binding_icon);
	m_sound_label = new ElidedLabel(sound_card);
	sound_row->addWidget(m_sound_label, 1);
	m_bind_button = new QPushButton(tr("Bind..."), sound_card);
	m_bind_button->setToolTip(tr("Bind the annotation to another sound file"));
	sound_row->addWidget(m_bind_button);
	binding->addWidget(sound_card);
	connect(m_bind_button, &QPushButton::clicked, this, &InfoPanel::onBindSound);
	layout->addWidget(m_binding);

	// ── Properties ──
	auto *props = new QVBoxLayout;
	props->setSpacing(5);
	auto *props_row = makeSectionRow(tr("Properties"), page);
	m_prop_count = new QLabel(page);
	Theme::setTone(m_prop_count, TextTone::Hint);
	props_row->addSpacing(4);
	props_row->addWidget(m_prop_count);
	props_row->addStretch();
	m_add_prop_btn = makeIconButton(QStringLiteral(":/icons/plus.svg"), tr("Add a property"), page);
	m_remove_prop_btn = makeIconButton(QStringLiteral(":/icons/trash-2.svg"), tr("Remove the selected property"), page);
	m_remove_prop_btn->setEnabled(false);
	props_row->addWidget(m_add_prop_btn);
	props_row->addWidget(m_remove_prop_btn);
	props->addLayout(props_row);
	connect(m_add_prop_btn, &QToolButton::clicked, this, &InfoPanel::onAddProperty);
	connect(m_remove_prop_btn, &QToolButton::clicked, this, &InfoPanel::onRemoveProperty);

	m_prop_table = new QTableWidget(0, 3, page);
	m_prop_table->setObjectName(QStringLiteral("inspectorTable"));
	m_prop_table->horizontalHeader()->hide();
	m_prop_table->verticalHeader()->hide();
	m_prop_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
	m_prop_table->verticalHeader()->setDefaultSectionSize(ROW_HEIGHT);
	m_prop_table->setShowGrid(false);
	m_prop_table->setFrameShape(QFrame::NoFrame);
	m_prop_table->setWordWrap(false);
	m_prop_table->setTextElideMode(Qt::ElideRight);
	m_prop_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_prop_table->setSelectionMode(QAbstractItemView::SingleSelection);
	m_prop_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_prop_table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_prop_table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_prop_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	m_prop_table->setToolTip(tr("Double-click a property to edit it"));
	m_prop_table->installEventFilter(this);
	props->addWidget(m_prop_table);
	connect(m_prop_table, &QTableWidget::itemSelectionChanged, this, [this]() {
		m_remove_prop_btn->setEnabled(!m_prop_table->selectedItems().isEmpty());
	});
	connect(m_prop_table, &QTableWidget::cellDoubleClicked, this, &InfoPanel::onEditProperty);

	m_no_props = new QLabel(tr("No properties yet. Click + to add one."), page);
	m_no_props->setWordWrap(true);
	Theme::setTone(m_no_props, TextTone::Hint);
	props->addWidget(m_no_props);

	// ── Property editor ──
	m_editor = new QWidget(page);
	m_editor->setObjectName(QStringLiteral("inspectorCard"));
	m_editor->setAttribute(Qt::WA_StyledBackground, true);
	auto *editor = new QVBoxLayout(m_editor);
	editor->setContentsMargins(12, 10, 12, 12);
	editor->setSpacing(8);
	m_editor_title = new QLabel(m_editor);
	m_editor_title->setFont(title_font);
	editor->addWidget(m_editor_title);
	m_editor_hint = new QLabel(m_editor);
	m_editor_hint->setWordWrap(true);
	Theme::setTone(m_editor_hint, TextTone::Hint);
	editor->addWidget(m_editor_hint);

	auto *form = new QFormLayout;
	form->setContentsMargins(0, 0, 0, 0);
	form->setHorizontalSpacing(10);
	form->setVerticalSpacing(6);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	auto addField = [&](const QString &name, QComboBox *combo) {
		combo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		combo->setMinimumContentsLength(4);
		auto *label = new QLabel(name, m_editor);
		Theme::setTone(label, TextTone::Hint);
		form->addRow(label, combo);
	};
	m_type_combo = new QComboBox(m_editor);
	m_type_combo->addItems({tr("Text"), tr("Number"), tr("Boolean")});
	addField(tr("Type"), m_type_combo);
	connect(m_type_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &InfoPanel::onTypeChanged);
	m_category_combo = new QComboBox(m_editor);
	m_category_combo->setEditable(true);
	m_category_combo->lineEdit()->setPlaceholderText(tr("e.g. Speaker"));
	addField(tr("Category"), m_category_combo);
	connect(m_category_combo, &QComboBox::currentTextChanged, this, &InfoPanel::onCategoryChanged);
	m_value_combo = new QComboBox(m_editor);
	m_value_combo->setEditable(true);
	addField(tr("Value"), m_value_combo);
	editor->addLayout(form);

	auto *buttons = new QHBoxLayout;
	buttons->setSpacing(6);
	buttons->addStretch();
	m_cancel_btn = new QPushButton(tr("Cancel"), m_editor);
	m_validate_btn = new QPushButton(m_editor);
	m_validate_btn->setProperty("primary", true);
	buttons->addWidget(m_cancel_btn);
	buttons->addWidget(m_validate_btn);
	editor->addLayout(buttons);
	connect(m_validate_btn, &QPushButton::clicked, this, &InfoPanel::onValidateProperty);
	connect(m_cancel_btn, &QPushButton::clicked, this, &InfoPanel::onCancelProperty);
	auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), m_editor);
	escape->setContext(Qt::WidgetWithChildrenShortcut);
	connect(escape, &QShortcut::activated, this, &InfoPanel::onCancelProperty);
	setupEnterKeys();
	m_editor->hide();
	props->addWidget(m_editor);
	layout->addLayout(props);

	// ── Description ──
	auto *desc = new QVBoxLayout;
	desc->setSpacing(5);
	desc->addLayout(makeSectionRow(tr("Description"), page));
	m_description_edit = new QPlainTextEdit(page);
	m_description_edit->setObjectName(QStringLiteral("inspectorText"));
	m_description_edit->setTabChangesFocus(true);
	m_description_edit->setFixedHeight(84);
	m_description_edit->setToolTip(tr("Saved as you type"));
	m_description_edit->installEventFilter(this);
	desc->addWidget(m_description_edit);
	// textChanged is also emitted without any edit (e.g. when the field restyles itself as it gains focus): only a
	// text that differs from the file's description counts.
	connect(m_description_edit, &QPlainTextEdit::textChanged, this, [this]() {
		m_description_dirty = m_description_edit->toPlainText() != m_description_original;
		if (m_description_dirty)
			m_description_timer->start();
		else
			m_description_timer->stop();
	});
	layout->addLayout(desc);

	layout->addStretch();

	// ── Metadata of the whole project ──
	auto *meta = new QVBoxLayout;
	meta->setSpacing(5);
	meta->addLayout(makeSectionRow(tr("Project metadata"), page));
	auto *meta_hint = new QLabel(tr("Read or write the properties of all the files in an Excel workbook or a CSV file."), page);
	meta_hint->setWordWrap(true);
	Theme::setTone(meta_hint, TextTone::Hint);
	meta->addWidget(meta_hint);
	auto *meta_row = new QHBoxLayout;
	meta_row->setSpacing(6);
	auto *import_btn = new QPushButton(tr("Import..."), page);
	import_btn->setToolTip(tr("Import metadata from an Excel workbook or a CSV file"));
	auto *export_btn = new QPushButton(tr("Export..."), page);
	export_btn->setToolTip(tr("Export the metadata of all the files to an Excel workbook or a CSV file"));
	meta_row->addWidget(import_btn);
	meta_row->addWidget(export_btn);
	meta_row->addStretch();
	meta->addLayout(meta_row);
	connect(import_btn, &QPushButton::clicked, this, &InfoPanel::onImportMetadata);
	connect(export_btn, &QPushButton::clicked, this, &InfoPanel::onExportMetadata);
	layout->addLayout(meta);

	scroll->setWidget(page);
	return scroll;
}


// ─────────────────────────────────────────────────
//  Filling the page
// ─────────────────────────────────────────────────

void InfoPanel::onSelectionChanged(QList<Document*> docs)
{
	commitDescription();
	closeEditor();
	m_selected_docs = docs;

	if (docs.isEmpty())
	{
		m_stack->setCurrentIndex(m_empty_page_index);
		return;
	}
	refresh();
	m_stack->setCurrentIndex(m_file_page_index);
}

void InfoPanel::refresh()
{
	refreshHeading();
	refreshDetails();
	refreshProperties();
	refreshDescription();
}

void InfoPanel::refreshMetadata()
{
	if (m_selected_docs.isEmpty() || m_stack->currentIndex() != m_file_page_index)
		return;
	refreshProperties();
	if (!m_description_dirty)
		refreshDescription();
}

void InfoPanel::refreshHeading()
{
	QString icon;
	if (isMulti())
	{
		// "3 files selected", then what they are: "2 annotations · 1 sound".
		std::map<QString, std::pair<int, FileKind>> kinds;
		for (auto *doc : m_selected_docs)
		{
			auto kind = fileKind(doc);
			auto &entry = kinds[kind.plural];
			entry.first++;
			entry.second = kind;
		}
		QStringList parts;
		for (auto &[plural, entry] : kinds)
			parts.append(QStringLiteral("%1 %2").arg(entry.first).arg(entry.first == 1 ? entry.second.singular.toLower() : plural));
		icon = kinds.size() == 1 ? kinds.begin()->second.second.icon : QStringLiteral(":/icons/layers.svg");
		m_title->setFullText(tr("%1 files selected").arg(m_selected_docs.size()));
		m_subtitle->setText(parts.join(QStringLiteral(" · ")));
	}
	else
	{
		auto *doc = m_selected_docs.first();
		auto kind = fileKind(doc);
		icon = kind.icon;
		QString path = doc->has_path() ? fromString(doc->path()) : QString();
		m_title->setFullText(fromString(doc->browser_label()), path);
		QString subtitle = kind.singular;
		if (!path.isEmpty())
		{
			QString suffix = QFileInfo(path).suffix();
			if (!suffix.isEmpty())
				subtitle = QStringLiteral("%1 · %2").arg(subtitle, suffix.toUpper());
		}
		m_subtitle->setText(subtitle);
	}
	m_glyph_icon = icon;
	m_glyph->setPixmap(Theme::icon(icon).pixmap(QSize(22, 22), devicePixelRatioF(), QIcon::Active));
}

void InfoPanel::refreshDetails()
{
	Document *doc = isMulti() ? nullptr : m_selected_docs.first();
	auto *sound = dynamic_cast<Sound *>(doc);
	auto *annot = dynamic_cast<Annotation *>(doc);

	m_sound_cards->setVisible(false);
	m_status->setVisible(false);
	if (sound)
	{
		// Opening reads the audio file, which can fail if it is missing or corrupt (e.g. a cloud-synced file that
		// is not available locally): say so rather than letting the exception escape.
		try
		{
			sound->open();
			m_duration->setText(tr("%1 s").arg(sound->duration(), 0, 'f', 2));
			m_duration->setToolTip(tr("%1 seconds").arg(sound->duration(), 0, 'f', 4));
			m_rate->setText(tr("%1 Hz").arg(sound->sample_rate()));
			int n = int(sound->nchannel());
			m_channels->setText(n == 1 ? tr("mono") : n == 2 ? tr("stereo") : QString::number(n));
			m_sound_cards->setVisible(true);
		}
		catch (std::exception &e)
		{
			m_status->setText(tr("The sound file is unavailable."));
			m_status->setToolTip(QString::fromUtf8(e.what()));
			m_status->setVisible(true);
		}
	}

	m_binding->setVisible(annot != nullptr);
	if (annot)
	{
		bool bound = annot->has_sound();
		m_sound_label->setFullText(bound ? fromString(annot->sound()->browser_label()) : tr("None"),
		                           bound ? fromString(annot->sound()->path()) : tr("The annotation is not bound to a sound file"));
		Theme::setTone(m_sound_label, bound ? TextTone::Normal : TextTone::Hint);
		m_binding_icon->setPixmap(Theme::icon(QStringLiteral(":/icons/waveform.svg")).pixmap(QSize(16, 16), devicePixelRatioF()));
	}
}

void InfoPanel::refreshProperties()
{
	const bool multi = isMulti();
	const int total = int(m_selected_docs.size());

	// One row per category: its type and value, and with several files how many have it and whether they agree.
	struct Row
	{
		QString type;
		QString value;
		int count = 0;
		bool uniform = true;
	};
	std::map<QString, Row> rows;
	for (auto *doc : m_selected_docs)
	{
		for (auto &prop : doc->properties())
		{
			QString category = fromString(prop.category());
			QString value = fromString(prop.value());
			auto it = rows.find(category);
			if (it == rows.end())
			{
				rows[category] = {fromString(prop.type_name()), value, 1, true};
			}
			else
			{
				it->second.count++;
				if (it->second.value != value)
					it->second.uniform = false;
			}
		}
	}

	QSignalBlocker blocker(m_prop_table);
	m_prop_table->clearContents();
	m_prop_table->setRowCount(0);
	m_prop_table->setColumnCount(multi ? 3 : 2);
	const QColor key_colour = Theme::color(ThemeRole::Text2);
	const QColor hint_colour = Theme::color(ThemeRole::Text3);
	int row = 0;
	for (auto &[category, info] : rows)
	{
		m_prop_table->insertRow(row);
		QString tip = tr("%1: %2 (%3)").arg(category, info.uniform ? info.value : tr("mixed values"), info.type);
		if (multi)
			tip += QLatin1Char('\n') + tr("%1 of the %2 selected files").arg(info.count).arg(total);

		auto *cat_item = new QTableWidgetItem(category);
		cat_item->setForeground(key_colour);
		cat_item->setToolTip(tip);
		m_prop_table->setItem(row, 0, cat_item);

		auto *val_item = new QTableWidgetItem(info.uniform ? info.value : tr("mixed"));
		val_item->setToolTip(tip);
		if (!info.uniform)
		{
			QFont italic = val_item->font();
			italic.setItalic(true);
			val_item->setFont(italic);
			val_item->setForeground(hint_colour);
		}
		m_prop_table->setItem(row, 1, val_item);

		if (multi)
		{
			auto *count_item = new QTableWidgetItem(QStringLiteral("%1/%2").arg(info.count).arg(total));
			count_item->setForeground(hint_colour);
			count_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
			count_item->setToolTip(tip);
			m_prop_table->setItem(row, 2, count_item);
		}
		row++;
	}

	m_prop_count->setText(row > 0 ? QString::number(row) : QString());
	m_prop_table->setVisible(row > 0);
	m_no_props->setVisible(row == 0 && !m_editor->isVisible());
	m_no_props->setText(multi ? tr("None of the selected files has properties. Click + to add one to all of them.")
	                          : tr("No properties yet. Click + to add one."));
	m_add_prop_btn->setToolTip(multi ? tr("Add a property to all the selected files") : tr("Add a property"));
	m_remove_prop_btn->setToolTip(multi ? tr("Remove the selected property from all the selected files")
	                                    : tr("Remove the selected property"));
	m_remove_prop_btn->setEnabled(false);
	fitTable();
}

void InfoPanel::fitTable()
{
	const int rows = m_prop_table->rowCount();
	m_prop_table->setFixedHeight(rows * ROW_HEIGHT + 2 * m_prop_table->frameWidth() + 4);

	// The category takes what it needs up to 45% of the width, the count what it needs, the value the rest.
	const int width = m_prop_table->viewport()->width();
	if (width <= 0)
		return;
	const QFontMetrics fm(m_prop_table->font());
	// The item's padding (8 px each side in the stylesheet) and the style's own text margins.
	const int pad = 32;
	int cat_w = 0;
	int count_w = 0;
	for (int i = 0; i < rows; i++)
	{
		if (auto *item = m_prop_table->item(i, 0))
			cat_w = std::max(cat_w, fm.horizontalAdvance(item->text()) + pad);
		if (m_prop_table->columnCount() > 2)
		{
			if (auto *item = m_prop_table->item(i, 2))
				count_w = std::max(count_w, fm.horizontalAdvance(item->text()) + pad);
		}
	}
	cat_w = std::min(cat_w, int(width * 0.45));
	m_prop_table->setColumnWidth(0, cat_w);
	if (m_prop_table->columnCount() > 2)
	{
		m_prop_table->setColumnWidth(2, count_w);
		m_prop_table->setColumnWidth(1, std::max(20, width - cat_w - count_w));
	}
	else
	{
		m_prop_table->setColumnWidth(1, std::max(20, width - cat_w));
	}
}

void InfoPanel::refreshDescription()
{
	QSignalBlocker blocker(m_description_edit);
	m_description_dirty = false;

	QString first = fromString(m_selected_docs.first()->description());
	bool uniform = true;
	for (auto *doc : m_selected_docs)
	{
		if (fromString(doc->description()) != first)
		{
			uniform = false;
			break;
		}
	}
	// When the files' descriptions differ, nothing is shown, and typing replaces all of them.
	m_description_edit->setPlainText(uniform ? first : QString());
	// What the field holds, not the raw description: it normalises line breaks (\r\n), which is not an edit.
	m_description_original = m_description_edit->toPlainText();
	if (!uniform)
		m_description_edit->setPlaceholderText(tr("The files have different descriptions. Type here to replace them all."));
	else if (isMulti())
		m_description_edit->setPlaceholderText(tr("Describe the selected files..."));
	else
		m_description_edit->setPlaceholderText(tr("Describe the file..."));
}

void InfoPanel::commitDescription()
{
	m_description_timer->stop();
	if (!m_description_dirty)
		return;
	m_description_dirty = false;
	QString text = m_description_edit->toPlainText();
	if (text == m_description_original)
		return;
	m_description_original = text;
	String desc(text.toUtf8().constData());
	for (auto *doc : m_selected_docs)
		doc->set_description(desc);
	emit propertiesChanged();
}

bool InfoPanel::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_description_edit && event->type() == QEvent::FocusOut)
	{
		commitDescription();
	}
	else if (watched == m_prop_table)
	{
		if (event->type() == QEvent::Resize)
		{
			fitTable();
		}
		else if (event->type() == QEvent::KeyPress)
		{
			auto key = static_cast<QKeyEvent *>(event)->key();
			if ((key == Qt::Key_Delete || key == Qt::Key_Backspace) && m_remove_prop_btn->isEnabled())
			{
				onRemoveProperty();
				return true;
			}
			if ((key == Qt::Key_Return || key == Qt::Key_Enter) && m_prop_table->currentRow() >= 0)
			{
				onEditProperty();
				return true;
			}
		}
	}
	return QWidget::eventFilter(watched, event);
}


// ─────────────────────────────────────────────────
//  Adding, editing and removing properties
// ─────────────────────────────────────────────────

void InfoPanel::onAddProperty()
{
	openEditor(-1);
}

void InfoPanel::onEditProperty()
{
	int row = m_prop_table->currentRow();
	if (row >= 0)
		openEditor(row);
}

void InfoPanel::openEditor(int row)
{
	const bool multi = isMulti();
	QString category, value;
	int type = 0;
	if (row >= 0)
	{
		category = m_prop_table->item(row, 0)->text();
		// The property itself, from the first file that has it (its value, unless the files disagree).
		String cat(category.toUtf8().constData());
		bool mixed = m_prop_table->item(row, 1)->font().italic();
		auto find = [&]() {
			for (auto *doc : m_selected_docs)
			{
				for (auto &prop : doc->properties())
				{
					if (prop.category() == cat)
					{
						type = typeIndex(prop);
						if (!mixed) value = fromString(prop.value());
						return;
					}
				}
			}
		};
		find();
	}
	m_edited_category = category;

	m_editor_title->setText(row >= 0 ? tr("Edit property") : tr("New property"));
	m_editor_hint->setText(tr("Applies to the %1 selected files.").arg(m_selected_docs.size()));
	m_editor_hint->setVisible(multi);
	m_validate_btn->setText(row >= 0 ? tr("Save") : tr("Add"));

	// A new property is text unless the user picks another type: onTypeChanged() lists the categories of that
	// type (a combo already showing it would not call it), but none is chosen.
	if (m_type_combo->currentIndex() == type)
		onTypeChanged(type);
	else
		m_type_combo->setCurrentIndex(type);
	if (category.isEmpty())
	{
		m_category_combo->setCurrentIndex(-1);
		m_category_combo->clearEditText();
	}
	else
	{
		m_category_combo->setCurrentText(category);
	}
	if (value.isEmpty())
	{
		m_value_combo->setCurrentIndex(-1);
		m_value_combo->clearEditText();
	}
	else
	{
		m_value_combo->setCurrentText(value);
	}

	m_no_props->hide();
	m_editor->show();
	// Most new properties are text: the user starts with the category. An edited property usually changes value.
	if (row >= 0)
	{
		m_value_combo->setFocus();
		m_value_combo->lineEdit()->selectAll();
	}
	else
	{
		m_category_combo->setFocus();
	}
}

void InfoPanel::closeEditor()
{
	m_editor->hide();
	m_edited_category.clear();
	m_no_props->setVisible(m_prop_table->rowCount() == 0 && !m_selected_docs.isEmpty());
}

void InfoPanel::onCancelProperty()
{
	closeEditor();
	m_prop_table->setFocus();
}

void InfoPanel::onRemoveProperty()
{
	int row = m_prop_table->currentRow();
	if (row < 0)
		return;
	auto *item = m_prop_table->item(row, 0);
	if (!item)
		return;
	String category(item->text().toUtf8().constData());
	for (auto *doc : m_selected_docs)
		doc->remove_property(category);
	if (m_edited_category == item->text())
		closeEditor();
	refreshProperties();
	emit propertiesChanged();
}

void InfoPanel::setupEnterKeys()
{
	// Typed text is only used for the property: Enter must not add it to the combo boxes' lists.
	m_category_combo->setInsertPolicy(QComboBox::NoInsert);
	m_value_combo->setInsertPolicy(QComboBox::NoInsert);

	// Enter moves from the category to the value, and validates in the value (like the Add button).
	connect(m_category_combo->lineEdit(), &QLineEdit::returnPressed, m_value_combo, [this]() {
		m_value_combo->setFocus();
		m_value_combo->lineEdit()->selectAll();
	});
	connect(m_value_combo->lineEdit(), &QLineEdit::returnPressed, this, &InfoPanel::onValidateProperty);
}

void InfoPanel::onTypeChanged(int index)
{
	m_category_combo->clear();
	m_value_combo->clear();

	if (index == 0) // Text
	{
		for (auto &cat : Property::get_categories_by_type(typeid(String)))
			m_category_combo->addItem(cat);
	}
	else if (index == 1) // Number
	{
		for (auto &cat : Property::get_categories_by_type(typeid(double)))
			m_category_combo->addItem(cat);
	}
	else if (index == 2) // Boolean
	{
		for (auto &cat : Property::get_categories_by_type(typeid(bool)))
			m_category_combo->addItem(cat);
		m_value_combo->addItem("true");
		m_value_combo->addItem("false");
	}
}

void InfoPanel::onCategoryChanged()
{
	updateValueCombo();
}

void InfoPanel::updateValueCombo()
{
	QString typed = m_value_combo->currentText();
	m_value_combo->clear();

	if (m_type_combo->currentIndex() == 0) // Text
	{
		String category(m_category_combo->currentText().toUtf8().constData());
		for (auto &val : Property::get_values(category))
			m_value_combo->addItem(val);
	}
	else if (m_type_combo->currentIndex() == 2) // Boolean
	{
		m_value_combo->addItem("true");
		m_value_combo->addItem("false");
	}
	// Changing the category must not lose a value the user has already typed.
	m_value_combo->setCurrentIndex(-1);
	m_value_combo->setEditText(typed);
}

void InfoPanel::onValidateProperty()
{
	int type_index = m_type_combo->currentIndex();
	if (type_index < 0)
	{
		QMessageBox::warning(this, tr("Invalid property"), tr("You must first select a type."));
		return;
	}

	String type_str;
	if (type_index == 0) type_str = "Text";
	else if (type_index == 1) type_str = "Number";
	else type_str = "Boolean";

	String category(m_category_combo->currentText().trimmed().toUtf8().constData());
	String value(m_value_combo->currentText().trimmed().toUtf8().constData());

	if (category.empty())
	{
		QMessageBox::warning(this, tr("Invalid property"), tr("The category cannot be empty."));
		m_category_combo->setFocus();
		return;
	}

	try
	{
		auto prop = Property::parse(type_str, category, value);
		// Renaming the category of an edited property replaces it.
		String old_category(m_edited_category.toUtf8().constData());
		for (auto *doc : m_selected_docs)
		{
			if (!old_category.empty() && old_category != category)
				doc->remove_property(old_category);
			doc->add_property(prop);
		}
		closeEditor();
		refreshProperties();
		emit propertiesChanged();

		// Select the property that was just added or changed.
		QString name = fromString(category);
		for (int row = 0; row < m_prop_table->rowCount(); row++)
		{
			if (m_prop_table->item(row, 0)->text() == name)
			{
				m_prop_table->selectRow(row);
				break;
			}
		}
		m_prop_table->setFocus();
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Invalid property"), e.what());
	}
}


// ─────────────────────────────────────────────────
//  Bind sound (one annotation)
// ─────────────────────────────────────────────────

void InfoPanel::onBindSound()
{
	if (m_selected_docs.size() != 1)
		return;

	auto *annot = dynamic_cast<Annotation *>(m_selected_docs.first());
	if (!annot)
		return;

	auto path = getOpenFileName(this, tr("Bind annotation to sound file..."), tr("Sound files (*.wav *.aiff *.flac *.ogg *.mp3);;All files (*)"));

	if (path.isEmpty())
		return;

	try
	{
		String spath(path.toUtf8().constData());
		m_project->import_file(spath);
		auto doc = m_project->get(spath);
		auto sound = handle_cast<Sound>(doc);

		if (sound)
		{
			annot->set_sound(sound);
			refreshDetails();
			emit soundBound(annot);
		}
		else
		{
			QMessageBox::warning(this, tr("Error"), tr("Could not find the sound file in the project."));
		}
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Error"), e.what());
	}
}


// ─────────────────────────────────────────────────
//  Import/Export
// ─────────────────────────────────────────────────

void InfoPanel::onImportMetadata()
{
	CsvDialog dlg(tr("Import metadata..."), true, this);

	if (dlg.exec() == QDialog::Accepted)
	{
		auto path = dlg.filePath();
		auto sep = dlg.separator();

		if (path.empty())
		{
			QMessageBox::warning(this, tr("Import metadata"), tr("No file selected."));
			return;
		}

		try
		{
			auto notes = m_project->import_metadata(path, sep, dlg.sheet());
			if (!m_selected_docs.isEmpty())
				refresh();
			emit propertiesChanged();
			if (!notes.empty())
				QMessageBox::information(this, tr("Import metadata"), tr("The metadata were imported.\n\n%1")
					.arg(QString::fromUtf8(notes.data(), (int) notes.size())));
		}
		catch (std::exception &e)
		{
			QMessageBox::critical(this, tr("Import error"), e.what());
		}
	}
}

void InfoPanel::onExportMetadata()
{
	commitDescription();
	CsvDialog dlg(tr("Export metadata..."), false, this, QStringLiteral("metadata"));

	if (dlg.exec() == QDialog::Accepted)
	{
		auto path = dlg.filePath();

		if (path.empty())
		{
			QMessageBox::warning(this, tr("Export metadata"), tr("No file selected."));
			return;
		}

		try
		{
			m_project->export_metadata(path, dlg.separator());
			MainWindow::addExportedFile(this, QString(), path);
		}
		catch (std::exception &e)
		{
			QMessageBox::critical(this, tr("Export error"), e.what());
		}
	}
}

} // namespace phonometrica
