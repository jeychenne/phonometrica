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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <optional>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMenu>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <phon/gui/plot_references_editor.hpp>

namespace phonometrica {

static QString etr(const char *text)
{
	return QCoreApplication::translate("phonometrica::PlotReferencesEditor", text);
}

static std::optional<double> parseNumber(QString text)
{
	// A decimal comma is accepted too.
	text.replace(QLatin1Char(','), QLatin1Char('.'));
	bool ok = false;
	const double value = text.toDouble(&ok);
	return ok && std::isfinite(value) ? std::optional(value) : std::nullopt;
}

PlotReferencesEditor::PlotReferencesEditor(bool numeric_x, bool numeric_y, bool log_x, bool log_y, QWidget *parent) :
	QWidget(parent), m_table(new QTableWidget(0, 4)), m_numeric_x(numeric_x), m_numeric_y(numeric_y), m_log_x(log_x), m_log_y(log_y)
{
	m_table->setHorizontalHeaderLabels({ etr("Type"), etr("X"), etr("Y"), etr("Text") });
	m_table->verticalHeader()->hide();
	m_table->horizontalHeader()->setSectionResizeMode(KindColumn, QHeaderView::ResizeToContents);
	m_table->horizontalHeader()->setSectionResizeMode(TextColumn, QHeaderView::Stretch);
	m_table->setColumnWidth(XColumn, 70);
	m_table->setColumnWidth(YColumn, 70);
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->setEditTriggers(QAbstractItemView::AllEditTriggers);
	m_table->setMinimumSize(380, 110);
	m_table->setToolTip(etr("Lines at a value of an axis, such as chance level, with an optional label, and notes at a position of the "
	                        "plot. They are drawn in every panel."));

	auto *add = new QPushButton(etr("Add"));
	auto *menu = new QMenu(add);
	auto action = [&](Kind kind, const QString &name) {
		menu->addAction(name, this, [this, kind]() {
			const int row = addRow(kind, QString(), QString(), QString());
			m_table->setCurrentCell(row, kind == Horizontal ? YColumn : XColumn);
			m_table->editItem(m_table->currentItem());
		});
	};
	if (numeric_y) action(Horizontal, etr("Horizontal line"));
	if (numeric_x) action(Vertical, etr("Vertical line"));
	if (numeric_x && numeric_y) action(Note, etr("Note"));
	add->setMenu(menu);
	auto *remove = new QPushButton(etr("Remove"));
	remove->setEnabled(false);
	connect(remove, &QPushButton::clicked, this, [this]() { m_table->removeRow(m_table->currentRow()); });
	connect(m_table, &QTableWidget::currentCellChanged, remove, [remove](int row) { remove->setEnabled(row >= 0); });

	auto *buttons = new QHBoxLayout;
	buttons->addWidget(add);
	buttons->addWidget(remove);
	buttons->addStretch(1);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(m_table);
	layout->addLayout(buttons);
}

int PlotReferencesEditor::addRow(Kind kind, const QString &x, const QString &y, const QString &text)
{
	const int row = m_table->rowCount();
	m_table->insertRow(row);
	const QString names[] = { etr("Horizontal line"), etr("Vertical line"), etr("Note") };
	auto *name = new QTableWidgetItem(names[kind]);
	name->setData(Qt::UserRole, int(kind));
	name->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
	m_table->setItem(row, KindColumn, name);
	auto set = [&](int column, const QString &value, bool used) {
		auto *item = new QTableWidgetItem(value);
		if (!used) item->setFlags(Qt::NoItemFlags);
		m_table->setItem(row, column, item);
	};
	set(XColumn, x, kind != Horizontal);
	set(YColumn, y, kind != Vertical);
	set(TextColumn, text, true);
	return row;
}

PlotReferencesEditor::Kind PlotReferencesEditor::kind(int row) const
{
	return Kind(m_table->item(row, KindColumn)->data(Qt::UserRole).toInt());
}

QString PlotReferencesEditor::text(int row, int column) const
{
	const auto *item = m_table->item(row, column);
	return item ? item->text().trimmed() : QString();
}

void PlotReferencesEditor::setReferences(const PlotReferences &references)
{
	const auto shown = references.restrictedTo(m_numeric_x, m_numeric_y);
	m_hidden = PlotReferences();
	if (shown.horizontal.empty()) m_hidden.horizontal = references.horizontal;
	if (shown.vertical.empty()) m_hidden.vertical = references.vertical;
	if (shown.notes.empty()) m_hidden.notes = references.notes;

	auto number = [](double value) { return QString::number(value, 'g', 10); };
	m_table->setRowCount(0);
	for (auto &line : shown.horizontal) addRow(Horizontal, QString(), number(line.value), line.label);
	for (auto &line : shown.vertical) addRow(Vertical, number(line.value), QString(), line.label);
	for (auto &note : shown.notes) addRow(Note, number(note.x), number(note.y), note.text);
}

PlotReferences PlotReferencesEditor::references() const
{
	PlotReferences out = m_hidden;
	for (int row = 0; row < m_table->rowCount(); row++)
	{
		const auto x = parseNumber(text(row, XColumn)), y = parseNumber(text(row, YColumn));
		const QString label = text(row, TextColumn);
		switch (kind(row))
		{
		case Horizontal: if (y) out.horizontal.push_back({ *y, label }); break;
		case Vertical:   if (x) out.vertical.push_back({ *x, label }); break;
		case Note:       if (x && y && !label.isEmpty()) out.notes.push_back({ *x, *y, label }); break;
		}
	}
	return out;
}

QString PlotReferencesEditor::error() const
{
	for (int row = 0; row < m_table->rowCount(); row++)
	{
		const auto type = kind(row);
		const auto x = parseNumber(text(row, XColumn)), y = parseNumber(text(row, YColumn));
		const bool use_x = type != Horizontal, use_y = type != Vertical;
		if ((use_x && !x) || (use_y && !y))
			return type == Note ? etr("Row %1: a note needs two numbers, its position on the X axis and on the Y axis.").arg(row + 1)
			                    : etr("Row %1: a line needs a number, its position on the axis.").arg(row + 1);
		if ((use_x && m_log_x && *x <= 0) || (use_y && m_log_y && *y <= 0))
			return etr("Row %1: a position on a logarithmic axis must be greater than zero.").arg(row + 1);
		if (type == Note && text(row, TextColumn).isEmpty()) return etr("Row %1: a note needs a text.").arg(row + 1);
	}
	return QString();
}

} // namespace phonometrica
