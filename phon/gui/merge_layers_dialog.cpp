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
 * Created: 11/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/merge_layers_dialog.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

MergeLayersDialog::MergeLayersDialog(QWidget *parent, const Annotation &annot, intptr_t first) :
	QDialog(parent), m_annot(annot)
{
	setWindowTitle(tr("Merge layers"));
	setMinimumWidth(460);
	DialogSettings settings;

	auto *layout = new QVBoxLayout(this);
	auto *intro = new QLabel(tr("Creates a new layer with the labelled events of two layers. The two layers are "
	                            "left as they are."), this);
	intro->setWordWrap(true);
	layout->addWidget(intro);

	auto *form = new QFormLayout;
	m_first_combo = new QComboBox(this);
	m_second_combo = new QComboBox(this);
	for (intptr_t i = 0; i < annot.layer_count(); i++)
	{
		auto label = qstr(annot.get_layer_label(i));
		if (label.isEmpty()) label = tr("(unnamed)");
		auto kind = annot.layer_has_instants(i) ? tr("instants") : tr("intervals");
		auto text = QString("%1. %2 (%3)").arg(i + 1).arg(label, kind);
		m_first_combo->addItem(text);
		m_second_combo->addItem(text);
	}
	if (first < 0 || first >= annot.layer_count()) first = 0;
	m_first_combo->setCurrentIndex(int(first));
	// The second layer: the next layer of the same kind, if there is one.
	intptr_t second = -1;
	for (intptr_t k = 1; k < annot.layer_count() && second < 0; k++)
	{
		intptr_t i = (first + k) % annot.layer_count();
		if (annot.layer_has_instants(i) == annot.layer_has_instants(first)) second = i;
	}
	if (second < 0) second = (annot.layer_count() > 1) ? (first + 1) % annot.layer_count() : first;
	m_second_combo->setCurrentIndex(int(second));
	form->addRow(tr("First layer:"), m_first_combo);
	form->addRow(tr("Second layer:"), m_second_combo);

	m_name_edit = new QLineEdit(this);
	form->addRow(tr("New layer:"), m_name_edit);

	m_separator_edit = new QLineEdit(this);
	m_separator_edit->setText(settings.value("merge_layers/separator", QStringLiteral(" ")).toString());
	m_separator_edit->setPlaceholderText(tr("nothing"));
	m_separator_edit->setToolTip(tr("Text put between the labels of events that overlap (a space by default)"));
	m_separator_edit->setMaximumWidth(120);
	form->addRow(tr("Separator:"), m_separator_edit);
	layout->addLayout(form);

	m_overlap_box = new QGroupBox(tr("Overlapping intervals"), this);
	auto *overlap_layout = new QVBoxLayout(m_overlap_box);
	m_split_radio = new QRadioButton(tr("Keep every boundary: cut the intervals where either of them starts or ends"),
	                                 m_overlap_box);
	m_fuse_radio = new QRadioButton(tr("Fuse them into a single interval"), m_overlap_box);
	overlap_layout->addWidget(m_split_radio);
	overlap_layout->addWidget(m_fuse_radio);
	if (settings.value("merge_layers/fuse", false).toBool())
		m_fuse_radio->setChecked(true);
	else
		m_split_radio->setChecked(true);
	layout->addWidget(m_overlap_box);

	m_problem_label = new QLabel(this);
	m_problem_label->setWordWrap(true);
	Theme::setTone(m_problem_label, TextTone::Warning);
	layout->addWidget(m_problem_label);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	m_ok_button = buttons->button(QDialogButtonBox::Ok);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);

	connect(m_first_combo, &QComboBox::currentIndexChanged, this, &MergeLayersDialog::updateState);
	connect(m_second_combo, &QComboBox::currentIndexChanged, this, &MergeLayersDialog::updateState);
	connect(m_name_edit, &QLineEdit::textEdited, this, [this]() { m_suggested_name = false; updateState(); });
	updateState();
}

void MergeLayersDialog::updateState()
{
	intptr_t i = firstLayer(), j = secondLayer();
	if (i < 0 || j < 0)
	{
		m_ok_button->setEnabled(false);
		return;
	}

	if (m_suggested_name)
	{
		auto a = qstr(m_annot.get_layer_label(i)), b = qstr(m_annot.get_layer_label(j));
		m_name_edit->setText(tr("%1 + %2").arg(a, b));
	}

	QString problem;
	if (i == j)
		problem = tr("Choose two different layers.");
	else if (m_annot.layer_has_instants(i) != m_annot.layer_has_instants(j))
		problem = tr("An interval layer cannot be merged with an instant layer.");
	else if (m_name_edit->text().trimmed().isEmpty())
		problem = tr("Give the new layer a name.");
	m_problem_label->setText(problem);
	m_problem_label->setVisible(!problem.isEmpty());

	// Instants at the same time are always fused: the choice only applies to intervals.
	m_overlap_box->setEnabled(!m_annot.layer_has_instants(i));
	m_ok_button->setEnabled(problem.isEmpty());
}

void MergeLayersDialog::accept()
{
	DialogSettings settings;
	settings.setValue("merge_layers/separator", m_separator_edit->text());
	settings.setValue("merge_layers/fuse", m_fuse_radio->isChecked());
	QDialog::accept();
}

intptr_t MergeLayersDialog::firstLayer() const
{
	return m_first_combo->currentIndex();
}

intptr_t MergeLayersDialog::secondLayer() const
{
	return m_second_combo->currentIndex();
}

String MergeLayersDialog::layerName() const
{
	return String(m_name_edit->text().trimmed().toUtf8().constData());
}

LayerMergeMode MergeLayersDialog::mode() const
{
	return m_fuse_radio->isChecked() ? LayerMergeMode::FuseOverlaps : LayerMergeMode::SplitOverlaps;
}

String MergeLayersDialog::separator() const
{
	return String(m_separator_edit->text().toUtf8().constData());
}

} // namespace phonometrica
