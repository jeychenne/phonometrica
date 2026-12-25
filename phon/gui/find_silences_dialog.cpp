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
 * Created: 19/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QVBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QToolButton>
#include <QFileInfo>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/find_silences_dialog.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/dialog_scroll.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/application/project.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

FindSilencesDialog::FindSilencesDialog(QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Find silences"));

	// The content scrolls when the dialog is too small for it; the buttons stay visible below it.
	auto *dialog_layout = new QVBoxLayout(this);
	auto *layout = addScrollingContent(this, dialog_layout);
	auto *top_form = new QFormLayout;

	// --- Sound selection ---
	m_sound_combo = new QComboBox(this);
	m_sounds = Project::get()->get_sounds();
	for (intptr_t i = 0; i < m_sounds.size(); i++)
	{
		auto lbl = m_sounds[i]->browser_label();
		m_sound_combo->addItem(QString::fromUtf8(lbl.data(), (int) lbl.size()));
	}
	top_form->addRow(tr("Sound file:"), m_sound_combo);

	// --- Layer name ---
	m_layer_edit = new QLineEdit(this);
	m_layer_edit->setText(tr("silences"));
	top_form->addRow(tr("Layer name:"), m_layer_edit);

	layout->addLayout(top_form);

	// --- Detection settings (shared with the Transcribe dialog) ---
	auto *detection_group = new QGroupBox(tr("Pause detection"), this);
	auto *detection_layout = new QVBoxLayout(detection_group);
	m_detection = new PauseDetectionWidget(detection_group);
	detection_layout->addWidget(m_detection);
	layout->addWidget(detection_group);

	// --- Optional text to fill the speech intervals with ---
	auto *fill_group = new QGroupBox(tr("Fill speech intervals (optional)"), this);
	auto *fill_layout = new QVBoxLayout(fill_group);
	auto *fill_row = new QHBoxLayout;
	m_fill_edit = new QLineEdit(fill_group);
	m_fill_edit->setPlaceholderText(tr("Text file with one word or sentence per line"));
	m_fill_edit->setClearButtonEnabled(true);
	auto *fill_browse = new QPushButton(tr("Browse..."), fill_group);
	auto *fill_help = new QToolButton(fill_group);
	fill_help->setIcon(Theme::icon(":/icons/circle-help.svg"));
	fill_help->setToolTip(tr("Each line of the file goes into the next speech interval. Click for help."));
	fill_help->setAutoRaise(true);
	fill_row->addWidget(m_fill_edit);
	fill_row->addWidget(fill_browse);
	fill_row->addWidget(fill_help);
	fill_layout->addLayout(fill_row);
	layout->addWidget(fill_group);

	connect(fill_help, &QToolButton::clicked, this, [this]() {
		HelpBrowser::showPage(QStringLiteral("speech/pauses#fill-intervals"), this);
	});

	connect(fill_browse, &QPushButton::clicked, this, [this]() {
		auto path = getOpenFileName(this, tr("Select text file"), tr("Text files (*.txt);;All files (*)"));
		if (!path.isEmpty())
			m_fill_edit->setText(path);
	});

	// --- Info ---
	auto *info = new QLabel(
		tr("A new annotation will be created with one interval layer covering the whole sound. "
		   "Silent and speech regions alternate, so you can review and adjust anchors before "
		   "filling in labels or running transcription."),
		this);
	info->setWordWrap(true);
	Theme::setTone(info, TextTone::Hint);
	layout->addWidget(info);

	// --- Buttons ---
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
		if (m_sounds.empty())
		{
			QMessageBox::warning(this, tr("Find silences"),
				tr("There are no sound files in the project."));
			return;
		}
		if (m_layer_edit->text().trimmed().isEmpty())
		{
			QMessageBox::warning(this, tr("Find silences"),
				tr("Please provide a layer name."));
			return;
		}
		if (!m_detection->validate(this))
			return;
		if (!fillTextFile().isEmpty() && !QFileInfo::exists(fillTextFile()))
		{
			QMessageBox::warning(this, tr("Find silences"),
				tr("The text file does not exist:\n%1").arg(fillTextFile()));
			return;
		}

		// Persist for next time.
		DialogSettings settings;
		settings.setValue("find_silences/layer_name", m_layer_edit->text());
		m_detection->save();

		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	dialog_layout->addWidget(buttons);

	// Restore previous choices.
	DialogSettings settings;
	auto saved_layer = settings.value("find_silences/layer_name").toString();
	if (!saved_layer.isEmpty())
		m_layer_edit->setText(saved_layer);

	fitDialogToContent(this, 500);
}

void FindSilencesDialog::setSound(const Handle<Sound> &sound)
{
	for (intptr_t i = 0; i < m_sounds.size(); i++)
	{
		if (m_sounds[i].get() == sound.get())
		{
			m_sound_combo->setCurrentIndex(int(i));
			return;
		}
	}

	// The sound of an open view may no longer be in the project: offer it anyway, rather than another sound.
	auto lbl = sound->browser_label();
	m_sounds.append(sound);
	m_sound_combo->addItem(QString::fromUtf8(lbl.data(), (int) lbl.size()));
	m_sound_combo->setCurrentIndex(m_sound_combo->count() - 1);
	// Its name may be longer than the others.
	fitDialogToContent(this, 500);
}

Handle<Sound> FindSilencesDialog::sound() const
{
	int idx = m_sound_combo->currentIndex();
	if (idx < 0 || m_sounds.empty())
		return Handle<Sound>();
	return m_sounds[idx];
}

SpeechDetector::Options FindSilencesDialog::options() const
{
	return m_detection->options();
}

QString FindSilencesDialog::fillTextFile() const
{
	return m_fill_edit->text().trimmed();
}

QString FindSilencesDialog::layerName() const
{
	auto t = m_layer_edit->text().trimmed();
	return t.isEmpty() ? QStringLiteral("silences") : t;
}

} // namespace phonometrica
