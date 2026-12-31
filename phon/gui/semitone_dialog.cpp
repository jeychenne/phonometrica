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
 * Created: 26/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <set>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QVBoxLayout>
#include <phon/gui/semitone_dialog.hpp>
#include <phon/gui/checkable_combo_box.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// The usual references: 100 Hz for men and 150 Hz for women.
static constexpr double DEFAULT_REFERENCE = 100;
static constexpr double FEMALE_REFERENCE = 150;

static QString toQString(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

// Whether a column looks like a pitch measurement in Hz, from its name: F0, F0(50%), F0_mean, Pitch... but not F0(st).
static bool looksLikePitch(const QString &name)
{
	static const QRegularExpression pitch(QStringLiteral("^(F0|pitch)(?![0-9])"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression converted(QStringLiteral("(\\b|_)(st|erb|bark|mel|semitones?)\\b"),
	                                          QRegularExpression::CaseInsensitiveOption);
	return pitch.match(name.trimmed()).hasMatch() && !converted.match(name).hasMatch();
}

static bool isFemale(const QString &level)
{
	static const QStringList names { QStringLiteral("f"), QStringLiteral("female"), QStringLiteral("females"),
		QStringLiteral("woman"), QStringLiteral("women"), QStringLiteral("w"), QStringLiteral("femme"),
		QStringLiteral("féminin") };
	return names.contains(level.trimmed(), Qt::CaseInsensitive);
}

// The first group column whose name contains one of `words`.
static int findGroup(const QStringList &names, const QStringList &words)
{
	for (auto &word : words)
	{
		for (int i = 0; i < names.size(); i++)
			if (names[i].contains(word, Qt::CaseInsensitive)) return i;
	}
	return -1;
}

SemitoneDialog::SemitoneDialog(const DataTable &table, QWidget *parent) :
	QDialog(parent), m_table(table)
{
	setWindowTitle(tr("Convert to semitones"));
	setMinimumWidth(450);

	const auto nrow = table.row_count();
	for (intptr_t j = 0; j < table.column_count(); j++)
	{
		// The first cells that are not empty. Codes such as speaker numbers can be groups too.
		bool numeric = true, integers = true;
		int found = 0;
		for (intptr_t i = 0; i < nrow && found < 20; i++)
		{
			const double value = table.get_number(i, j);
			if (!std::isnan(value)) {
				found++;
				if (value != std::floor(value)) integers = false;
				continue;
			}
			if (DataTable::is_missing_value_token(table.get_cell(i, j).view())) continue;
			found++;
			numeric = false;
			break;
		}
		if (found == 0) continue;
		if (numeric) {
			m_numeric_columns.push_back(j);
			m_numeric_names << toQString(table.get_header(j));
		}
		if (!numeric || (integers && table.get_unit(j).empty())) {
			m_group_columns.push_back(j);
			m_group_names << toQString(table.get_header(j));
		}
	}
	setupUi();
}

void SemitoneDialog::setupUi()
{
	auto *layout = new QVBoxLayout(this);
	auto *form = new QFormLayout;
	form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

	m_column_combo = new CheckableComboBox;
	m_column_combo->setObjectName(QStringLiteral("semitone_columns"));
	m_column_combo->setEmptyText(tr("(choose columns)"));
	m_column_combo->setItems(m_numeric_names);
	QStringList checked;
	std::copy_if(m_numeric_names.begin(), m_numeric_names.end(), std::back_inserter(checked), looksLikePitch);
	m_column_combo->setCheckedItems(checked);
	form->addRow(tr("Pitch column(s):"), m_column_combo);

	using Kind = SemitoneReference::Kind;
	m_kind_combo = new QComboBox;
	m_kind_combo->setObjectName(QStringLiteral("semitone_reference"));
	m_kind_combo->addItem(tr("Same frequency for all"), int(Kind::Value));
	if (!m_group_names.isEmpty())
	{
		m_kind_combo->addItem(tr("One frequency per group (e.g. gender)"), int(Kind::Groups));
		m_kind_combo->addItem(tr("Median of each speaker"), int(Kind::Median));
	}
	form->addRow(tr("Reference:"), m_kind_combo);

	m_value_label = new QLabel(tr("Frequency:"));
	m_value_spin = new QDoubleSpinBox;
	m_value_spin->setRange(1, 10000);
	m_value_spin->setDecimals(1);
	m_value_spin->setValue(DEFAULT_REFERENCE);
	m_value_spin->setSuffix(tr(" Hz"));
	form->addRow(m_value_label, m_value_spin);

	m_group_label = new QLabel;
	m_group_combo = new QComboBox;
	m_group_combo->setObjectName(QStringLiteral("semitone_group"));
	m_group_combo->addItems(m_group_names);
	form->addRow(m_group_label, m_group_combo);
	layout->addLayout(form);

	m_level_table = new QTableWidget(0, 2);
	m_level_table->setHorizontalHeaderLabels({ tr("Group"), tr("Reference (Hz)") });
	m_level_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	m_level_table->verticalHeader()->setVisible(false);
	m_level_table->setMinimumHeight(140);
	layout->addWidget(m_level_table);

	m_hint = new QLabel;
	m_hint->setWordWrap(true);
	Theme::setTone(m_hint, TextTone::Hint);
	layout->addWidget(m_hint);

	auto *out_form = new QFormLayout;
	out_form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
	m_suffix_edit = new QLineEdit(QStringLiteral("st"));
	out_form->addRow(tr("Suffix:"), m_suffix_edit);
	m_preview = new QLabel;
	m_preview->setWordWrap(true);
	Theme::setTone(m_preview, TextTone::Hint);
	out_form->addRow(tr("Output columns:"), m_preview);
	layout->addSpacing(8);
	layout->addLayout(out_form);
	layout->addStretch();

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	m_ok_button = buttons->button(QDialogButtonBox::Ok);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addSpacing(8);
	layout->addWidget(buttons);

	connect(m_column_combo, &CheckableComboBox::checkedItemsChanged, this, [this](const QStringList &) { updateOutputNames(); });
	connect(m_suffix_edit, &QLineEdit::textChanged, this, [this](const QString &) { updateOutputNames(); });
	connect(m_kind_combo, &QComboBox::currentIndexChanged, this, [this](int) {
		// Propose the column that usually has this role.
		const int column = kind() == SemitoneReference::Kind::Groups
			? findGroup(m_group_names, { QStringLiteral("gender"), QStringLiteral("sex"), QStringLiteral("genre") })
			: findGroup(m_group_names, { QStringLiteral("speaker"), QStringLiteral("locuteur"), QStringLiteral("subject"),
			                             QStringLiteral("participant"), QStringLiteral("talker") });
		if (column >= 0) m_group_combo->setCurrentIndex(column);
		updateReference();
	});
	connect(m_group_combo, &QComboBox::currentIndexChanged, this, [this](int) { updateReference(); });

	updateReference();
	updateOutputNames();
}

SemitoneReference::Kind SemitoneDialog::kind() const
{
	return SemitoneReference::Kind(m_kind_combo->currentData().toInt());
}

void SemitoneDialog::updateReference()
{
	using Kind = SemitoneReference::Kind;
	const auto k = kind();
	m_value_label->setVisible(k == Kind::Value);
	m_value_spin->setVisible(k == Kind::Value);
	m_group_label->setVisible(k != Kind::Value);
	m_group_combo->setVisible(k != Kind::Value);
	m_group_label->setText(k == Kind::Median ? tr("Speaker column:") : tr("Group column:"));
	m_level_table->setVisible(k == Kind::Groups);
	m_hint->setVisible(k == Kind::Median);
	m_hint->setText(tr("0 semitones is the median of all the values of the speaker in the selected columns."));
	if (k == Kind::Groups) loadLevels();
}

void SemitoneDialog::loadLevels()
{
	m_level_table->setRowCount(0);
	const int index = m_group_combo->currentIndex();
	if (index < 0) return;
	const auto column = m_group_columns[size_t(index)];

	std::set<QString> levels;
	for (intptr_t i = 0; i < m_table.row_count(); i++)
	{
		auto cell = m_table.get_cell(i, column);
		if (!DataTable::is_missing_value_token(cell.view())) levels.insert(toQString(cell));
	}
	m_level_table->setRowCount(int(levels.size()));
	int row = 0;
	for (auto &level : levels)
	{
		auto *item = new QTableWidgetItem(level);
		item->setFlags(Qt::ItemIsEnabled);
		m_level_table->setItem(row, 0, item);
		auto *spin = new QDoubleSpinBox;
		spin->setRange(1, 10000);
		spin->setDecimals(1);
		spin->setFrame(false);
		spin->setValue(isFemale(level) ? FEMALE_REFERENCE : DEFAULT_REFERENCE);
		m_level_table->setCellWidget(row, 1, spin);
		row++;
	}
}

void SemitoneDialog::updateOutputNames()
{
	QStringList names;
	const auto suffix = m_suffix_edit->text().trimmed();
	for (auto &name : m_column_combo->checkedItems())
		names << name + QLatin1Char('_') + suffix;
	m_preview->setText(names.join(QStringLiteral(", ")));
	m_ok_button->setEnabled(!names.isEmpty() && !suffix.isEmpty());
}

std::vector<intptr_t> SemitoneDialog::columns() const
{
	std::vector<intptr_t> result;
	for (auto &name : m_column_combo->checkedItems())
	{
		const auto index = m_numeric_names.indexOf(name);
		if (index >= 0) result.push_back(m_numeric_columns[size_t(index)]);
	}
	return result;
}

std::vector<intptr_t> SemitoneDialog::groups() const
{
	const int index = m_group_combo->currentIndex();
	if (kind() == SemitoneReference::Kind::Value || index < 0) return {};
	return { m_group_columns[size_t(index)] };
}

SemitoneReference SemitoneDialog::reference() const
{
	SemitoneReference result;
	result.kind = kind();
	result.value = m_value_spin->value();
	if (result.kind == SemitoneReference::Kind::Groups)
	{
		for (int i = 0; i < m_level_table->rowCount(); i++)
		{
			auto *spin = static_cast<QDoubleSpinBox *>(m_level_table->cellWidget(i, 1));
			result.levels[m_level_table->item(i, 0)->text().toStdString()] = spin->value();
		}
	}
	return result;
}

String SemitoneDialog::suffix() const
{
	return String(m_suffix_edit->text().trimmed().toUtf8().constData());
}

} // namespace phonometrica
