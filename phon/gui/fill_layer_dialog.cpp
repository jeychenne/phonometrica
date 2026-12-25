/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/fill_layer_dialog.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/theme/theme.hpp>
#include <QToolButton>

namespace phonometrica {

static QString to_qstring(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

static String from_qstring(const QString &s)
{
	auto bytes = s.toUtf8();
	return String(bytes.constData(), bytes.size());
}

FillLayerDialog::FillLayerDialog(QWidget *parent, const Layer &layer, const QString &text_file, ShowInterval show) :
	QDialog(parent), m_layer(layer), m_show(std::move(show))
{
	setWindowTitle(tr("Fill intervals from text"));
	setMinimumSize(620, 520);

	auto *layout = new QVBoxLayout(this);

	auto *intro_row = new QHBoxLayout;
	auto *intro = new QLabel(
		tr("Put the lines of a text file into the intervals of layer \"%1\", one line per interval. "
		   "Double-click a row of the preview to show that interval.").arg(to_qstring(layer.label)),
		this);
	intro->setWordWrap(true);
	auto *help = new QToolButton(this);
	help->setIcon(Theme::icon(":/icons/circle-help.svg"));
	help->setToolTip(tr("Help"));
	help->setAutoRaise(true);
	connect(help, &QToolButton::clicked, this, [this]() {
		HelpBrowser::showPage(QStringLiteral("speech/pauses#fill-intervals"), this);
	});
	intro_row->addWidget(intro, 1);
	intro_row->addWidget(help, 0, Qt::AlignTop);
	layout->addLayout(intro_row);

	// --- Text file ---
	auto *form = new QFormLayout;
	auto *file_row = new QHBoxLayout;
	m_file_edit = new QLineEdit(this);
	m_file_edit->setPlaceholderText(tr("Text file with one item per line"));
	auto *browse = new QPushButton(tr("Browse..."), this);
	file_row->addWidget(m_file_edit);
	file_row->addWidget(browse);
	form->addRow(tr("Text file:"), file_row);

	m_skip_empty_check = new QCheckBox(tr("Skip empty lines"), this);
	form->addRow(QString(), m_skip_empty_check);
	layout->addLayout(form);

	// --- Target intervals ---
	auto *target_group = new QGroupBox(tr("Intervals to fill"), this);
	auto *target_form = new QFormLayout(target_group);

	m_labelled_radio = new QRadioButton(tr("Intervals labelled:"), target_group);
	m_labelled_edit = new QLineEdit(target_group);
	target_form->addRow(m_labelled_radio, m_labelled_edit);

	m_all_except_radio = new QRadioButton(tr("All intervals except those labelled:"), target_group);
	m_all_except_edit = new QLineEdit(target_group);
	m_all_except_edit->setPlaceholderText(tr("(empty)"));
	target_form->addRow(m_all_except_radio, m_all_except_edit);

	m_empty_radio = new QRadioButton(tr("Empty intervals"), target_group);
	target_form->addRow(m_empty_radio);
	layout->addWidget(target_group);

	// --- Counts and preview ---
	m_count_label = new QLabel(this);
	m_count_label->setWordWrap(true);
	layout->addWidget(m_count_label);

	m_table = new QTableWidget(this);
	m_table->setColumnCount(5);
	m_table->setHorizontalHeaderLabels({ tr("#"), tr("Start"), tr("End"), tr("Current text"), tr("New text") });
	m_table->verticalHeader()->hide();
	m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
	m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
	layout->addWidget(m_table, 1);

	// --- Buttons ---
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
	m_fill_button = buttons->addButton(tr("Fill"), QDialogButtonBox::AcceptRole);
	layout->addWidget(buttons);

	// --- Restore settings ---
	DialogSettings settings;
	m_skip_empty_check->setChecked(settings.value("fill_layer/skip_empty", true).toBool());
	m_file_edit->setText(text_file.isEmpty() ? settings.value("fill_layer/text_file").toString() : text_file);

	// Pick the intervals to fill from the pause detection labels: right after "Find silences",
	// the speech intervals carry the speech label; once filled (or if that label is empty),
	// everything but the silences is the natural target.
	auto speech_label  = settings.value("pause_detection/speech_label", QStringLiteral("speech")).toString();
	auto silence_label = settings.value("pause_detection/silence_label", QString()).toString();
	m_labelled_edit->setText(speech_label.isEmpty() ? QStringLiteral("speech") : speech_label);
	m_all_except_edit->setText(silence_label);

	bool has_speech_label = !speech_label.isEmpty() &&
		!layer_fill::find_targets(layer, layer_fill::Target::Labelled, from_qstring(speech_label)).empty();
	if (has_speech_label)
		m_labelled_radio->setChecked(true);
	else
		m_all_except_radio->setChecked(true);

	// --- Connections ---
	connect(browse, &QPushButton::clicked, this, &FillLayerDialog::onBrowse);
	connect(m_file_edit, &QLineEdit::editingFinished, this, &FillLayerDialog::reloadText);
	connect(m_skip_empty_check, &QCheckBox::toggled, this, &FillLayerDialog::reloadText);
	for (auto *radio : { m_labelled_radio, m_all_except_radio, m_empty_radio })
		connect(radio, &QRadioButton::toggled, this, &FillLayerDialog::updatePreview);
	connect(m_labelled_edit, &QLineEdit::textChanged, this, &FillLayerDialog::updatePreview);
	connect(m_all_except_edit, &QLineEdit::textChanged, this, &FillLayerDialog::updatePreview);

	connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
		if (m_show && row < m_targets.size())
		{
			const auto &ev = m_layer.events[m_targets[row]];
			m_show(ev.start, ev.end);
		}
	});

	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
		const intptr_t n = std::min(m_targets.size(), m_lines.size());
		m_fill_indices.clear();
		m_fill_texts.clear();
		for (intptr_t i = 0; i < n; i++)
		{
			m_fill_indices.append(m_targets[i]);
			m_fill_texts.append(m_lines[i]);
		}

		DialogSettings settings;
		settings.setValue("fill_layer/text_file", m_file_edit->text());
		settings.setValue("fill_layer/skip_empty", m_skip_empty_check->isChecked());
		accept();
	});

	reloadText();
}

void FillLayerDialog::onBrowse()
{
	auto path = getOpenFileName(this, tr("Select text file"), tr("Text files (*.txt);;All files (*)"));
	if (!path.isEmpty())
	{
		m_file_edit->setText(path);
		reloadText();
	}
}

void FillLayerDialog::reloadText()
{
	m_lines.clear();
	m_read_error.clear();

	auto path = m_file_edit->text().trimmed();
	if (!path.isEmpty())
	{
		if (!QFileInfo::exists(path))
		{
			m_read_error = tr("The file does not exist.");
		}
		else
		{
			try
			{
				m_lines = layer_fill::read_lines(from_qstring(path), m_skip_empty_check->isChecked());
			}
			catch (std::exception &e)
			{
				m_read_error = QString::fromUtf8(e.what());
			}
		}
	}

	updatePreview();
}

layer_fill::Target FillLayerDialog::target() const
{
	if (m_labelled_radio->isChecked())
		return layer_fill::Target::Labelled;
	if (m_all_except_radio->isChecked())
		return layer_fill::Target::AllExcept;
	return layer_fill::Target::Empty;
}

String FillLayerDialog::targetLabel() const
{
	if (m_labelled_radio->isChecked())
		return from_qstring(m_labelled_edit->text());
	if (m_all_except_radio->isChecked())
		return from_qstring(m_all_except_edit->text());
	return String();
}

void FillLayerDialog::updatePreview()
{
	m_labelled_edit->setEnabled(m_labelled_radio->isChecked());
	m_all_except_edit->setEnabled(m_all_except_radio->isChecked());

	m_targets = layer_fill::find_targets(m_layer, target(), targetLabel());
	const intptr_t n_targets = m_targets.size();
	const intptr_t n_lines = m_lines.size();

	// --- Counts ---
	QString msg;
	bool ok = false;
	if (!m_read_error.isEmpty())
	{
		msg = tr("Cannot read the text file: %1").arg(m_read_error);
	}
	else if (m_file_edit->text().trimmed().isEmpty())
	{
		msg = tr("Choose a text file.");
	}
	else if (n_targets == 0)
	{
		msg = tr("No interval matches the selection above.");
	}
	else if (n_lines == 0)
	{
		msg = tr("The text file is empty.");
	}
	else if (n_lines == n_targets)
	{
		msg = tr("Text: %1 lines — intervals to fill: %2. The numbers match.").arg(n_lines).arg(n_targets);
		ok = true;
	}
	else
	{
		msg = tr("Text: %1 lines — intervals to fill: %2. The numbers do not match: some intervals were "
		         "probably missed or wrongly detected. Look for the first row where the text no longer "
		         "fits, fix the anchors in the editor, and fill again. ").arg(n_lines).arg(n_targets);
		msg += (n_lines > n_targets) ? tr("If you fill anyway, the last %1 line(s) will not be used.").arg(n_lines - n_targets)
		                             : tr("If you fill anyway, the last %1 interval(s) will be left unchanged.").arg(n_targets - n_lines);
	}

	m_count_label->setText(msg);
	Theme::setTone(m_count_label, ok || n_targets == 0 || n_lines == 0 ? TextTone::Normal : TextTone::Warning);

	const bool can_fill = m_read_error.isEmpty() && n_targets > 0 && n_lines > 0;
	m_fill_button->setEnabled(can_fill);
	m_fill_button->setText(can_fill && n_lines != n_targets ? tr("Fill anyway") : tr("Fill"));

	// --- Preview ---
	const intptr_t n_rows = std::max(n_targets, n_lines);
	m_table->setRowCount(int(n_rows));

	auto set = [this](int row, int col, const QString &text, bool dim = false) {
		auto *item = new QTableWidgetItem(text);
		if (dim) item->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
		m_table->setItem(row, col, item);
	};

	for (intptr_t row = 0; row < n_rows; row++)
	{
		int r = int(row);
		set(r, 0, QString::number(row + 1));

		if (row < n_targets)
		{
			const auto &ev = m_layer.events[m_targets[row]];
			set(r, 1, QString::number(ev.start, 'f', 3));
			set(r, 2, QString::number(ev.end, 'f', 3));
			set(r, 3, to_qstring(ev.text));
		}
		else
		{
			set(r, 1, QString());
			set(r, 2, QString());
			set(r, 3, tr("(no interval)"), true);
		}

		if (row < n_lines)
			set(r, 4, to_qstring(m_lines[row]), row >= n_targets);
		else
			set(r, 4, tr("(unchanged)"), true);
	}

	m_table->resizeColumnToContents(0);
	m_table->resizeColumnToContents(1);
	m_table->resizeColumnToContents(2);
}

} // namespace phonometrica
