// Phonometrica — implementation of field_widget.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <phon/gui/conc/field_widget.hpp>

namespace phonometrica {

FieldWidget::FieldWidget(const SearchField &field, QWidget *parent) :
	QWidget(parent)
{
	m_match_all = QString::fromUtf8(field.match_all.data(), (int) field.match_all.size());
	m_layer_pattern = QString::fromUtf8(field.layer_pattern.data(), (int) field.layer_pattern.size());

	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);

	outer->setSpacing(4);

	auto name = QString::fromUtf8(field.name.data(), (int) field.name.size());
	auto *heading = new QLabel(name, this);
	QFont font = heading->font();
	font.setWeight(QFont::DemiBold);
	heading->setFont(font);
	outer->addWidget(heading);

	// "All values", then the values, indented below it.
	auto *all_box = new QCheckBox(tr("All values"), this);
	m_all_box = all_box;
	outer->addWidget(all_box);
	auto *layout = new QVBoxLayout;
	layout->setContentsMargins(20, 0, 0, 0);
	layout->setSpacing(4);

	connect(all_box, &QCheckBox::toggled, this, &FieldWidget::onToggleAll);

	// One checkbox per value
	for (auto &v : field.values)
	{
		ValueEntry entry;
		entry.match = QString::fromUtf8(v.match.data(), (int) v.match.size());
		entry.layer_name = QString::fromUtf8(v.layer_name.data(), (int) v.layer_name.size());

		auto text = QString::fromUtf8(v.text.data(), (int) v.text.size());
		entry.checkbox = new QCheckBox(text);
		layout->addWidget(entry.checkbox);

		m_values.append(entry);
	}

	outer->addLayout(layout);
	outer->addStretch();
}

void FieldWidget::onToggleAll(bool checked)
{
	for (auto &v : m_values) {
		v.checkbox->setChecked(checked);
	}
}

QList<bool> FieldWidget::checkedValues() const
{
	QList<bool> checked;
	for (auto &v : m_values)
		checked.append(v.checkbox->isChecked());
	return checked;
}

void FieldWidget::setCheckedValues(const QList<bool> &checked)
{
	bool valid = checked.size() == m_values.size();
	bool all = valid && !m_values.isEmpty();
	for (int i = 0; i < m_values.size(); i++)
	{
		bool on = valid && checked[i];
		m_values[i].checkbox->setChecked(on);
		all = all && on;
	}
	// Without its signal, which would check or uncheck every value.
	QSignalBlocker blocker(m_all_box);
	m_all_box->setChecked(all);
}

bool FieldWidget::allChecked() const
{
	// If there's only one value (which may contain sub-choices), treat it as "not all"
	// so that we use the value's own match pattern rather than match_all.
	if (m_values.size() == 1)
		return false;

	for (auto &v : m_values) {
		if (!v.checkbox->isChecked())
			return false;
	}
	return true;
}

bool FieldWidget::noneChecked() const
{
	for (auto &v : m_values) {
		if (v.checkbox->isChecked())
			return false;
	}
	return true;
}

QString FieldWidget::pattern() const
{
	if (allChecked() || noneChecked())
		return QStringLiteral("(%1)").arg(m_match_all);

	QStringList parts;
	for (auto &v : m_values) {
		if (v.checkbox->isChecked())
			parts << v.match;
	}

	if (parts.size() == 1)
		return parts.first();

	return QStringLiteral("(%1)").arg(parts.join(QStringLiteral("|")));
}

QString FieldWidget::layerNamePattern() const
{
	if (allChecked() || noneChecked())
		return m_layer_pattern;

	// Each name is a pattern of its own: grouped, so that an anchor or an alternative in one does not reach the others.
	QStringList names;
	for (auto &v : m_values) {
		if (v.checkbox->isChecked() && !v.layer_name.isEmpty())
			names << QStringLiteral("(?:%1)").arg(v.layer_name);
	}

	return names.join(QStringLiteral("|"));
}

} // namespace phonometrica
