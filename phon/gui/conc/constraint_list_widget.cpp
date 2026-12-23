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
 * Created: 02/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see constraint_list_widget.hpp.                                                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QHBoxLayout>
#include <QDrag>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <phon/application/conc/query.hpp>
#include <phon/gui/conc/constraint_list_widget.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static const char *row_mime_type = "application/x-phonometrica-constraint-row";

ConstraintListWidget::ConstraintListWidget(QWidget *parent) :
	QWidget(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(2);

	m_rows_layout = new QVBoxLayout;
	m_rows_layout->setContentsMargins(0, 0, 0, 0);
	m_rows_layout->setSpacing(2);
	outer->addLayout(m_rows_layout);

	auto *btn_layout = new QHBoxLayout;
	// Room below the buttons so they are not pressed against the "Reference constraint" row.
	btn_layout->setContentsMargins(0, 2, 0, 6);
	m_ipa_btn = new QPushButton(Theme::icon(QStringLiteral(":/icons/keyboard.svg")), QString());
	m_ipa_btn->setObjectName(QStringLiteral("ipaKeyboardButton"));
	m_ipa_btn->setFixedSize(28, 28);
	m_ipa_btn->setToolTip(tr("Show or hide the IPA keyboard"));
	m_ipa_btn->setCheckable(true);
	// The search field in use keeps the focus: the symbols go there.
	m_ipa_btn->setFocusPolicy(Qt::NoFocus);
	btn_layout->addWidget(m_ipa_btn);
	btn_layout->addStretch();
	m_add_btn = new QPushButton(Theme::icon(QStringLiteral(":/icons/circle-plus.svg")), QString());
	m_add_btn->setFixedSize(28, 28);
	m_add_btn->setToolTip(tr("Add constraint at the end"));
	m_remove_btn = new QPushButton(Theme::icon(QStringLiteral(":/icons/circle-minus.svg")), QString());
	m_remove_btn->setFixedSize(28, 28);
	m_remove_btn->setToolTip(tr("Remove last constraint"));
	btn_layout->addWidget(m_add_btn);
	btn_layout->addWidget(m_remove_btn);
	outer->addLayout(btn_layout);

	connect(m_ipa_btn, &QPushButton::toggled, this, &ConstraintListWidget::ipaKeyboardToggled);
	connect(m_add_btn, &QPushButton::clicked, this, [this]() {
		insertRow(count())->focusSearch();
	});
	connect(m_remove_btn, &QPushButton::clicked, this, [this]() {
		removeRow(count() - 1);
	});

	// Line showing where a dragged row will be dropped.
	m_drop_indicator = new QFrame(this);
	m_drop_indicator->setFrameShape(QFrame::NoFrame);
	m_drop_indicator->setAutoFillBackground(true);
	auto pal = m_drop_indicator->palette();
	pal.setColor(QPalette::Window, pal.color(QPalette::Highlight));
	m_drop_indicator->setPalette(pal);
	m_drop_indicator->setFixedHeight(2);
	m_drop_indicator->hide();

	setAcceptDrops(true);

	// There is always at least one constraint.
	auto *first = createRow();
	m_rows.append(first);
	m_rows_layout->addWidget(first);
	refresh();
}

ConstraintWidget *ConstraintListWidget::createRow()
{
	auto *row = new ConstraintWidget(1, this);

	connect(row, &ConstraintWidget::modified, this, &ConstraintListWidget::modified);
	connect(row, &ConstraintWidget::searchRequested, this, &ConstraintListWidget::searchRequested);

	// Positions are looked up when the action fires, since the row may have moved since it was created.
	connect(row, &ConstraintWidget::insertAboveRequested, this, [this, row]() {
		insertRow(m_rows.indexOf(row))->focusSearch();
	});
	connect(row, &ConstraintWidget::insertBelowRequested, this, [this, row]() {
		insertRow(m_rows.indexOf(row) + 1)->focusSearch();
	});
	connect(row, &ConstraintWidget::duplicateRequested, this, [this, row]() {
		duplicateRow(m_rows.indexOf(row));
	});
	connect(row, &ConstraintWidget::moveUpRequested, this, [this, row]() {
		int i = m_rows.indexOf(row);
		moveRow(i, i - 1);
	});
	connect(row, &ConstraintWidget::moveDownRequested, this, [this, row]() {
		int i = m_rows.indexOf(row);
		moveRow(i, i + 1);
	});
	connect(row, &ConstraintWidget::removeRequested, this, [this, row]() {
		removeRow(m_rows.indexOf(row));
	});
	connect(row, &ConstraintWidget::dragStarted, this, [this, row]() {
		startDrag(row);
	});

	return row;
}

std::vector<Constraint> ConstraintListWidget::parseConstraints() const
{
	std::vector<Constraint> result;
	result.reserve(m_rows.size());
	for (auto *row : m_rows) {
		result.push_back(row->parseConstraint());
	}
	return result;
}

void ConstraintListWidget::loadConstraints(const Query &query)
{
	int n = std::max(1, (int) query.constraint_count());
	while (count() < n) insertRow(count());
	while (count() > n) removeRow(count() - 1);

	for (int i = 0; i < (int) query.constraint_count(); i++) {
		m_rows[i]->loadConstraint(query.get_constraint(i));
	}
}

bool ConstraintListWidget::hasEmptyTarget() const
{
	for (auto *row : m_rows)
	{
		if (row->parseConstraint().target.empty()) {
			return true;
		}
	}
	return false;
}

void ConstraintListWidget::setReferenceSelector(QSpinBox *spin)
{
	m_ref_spin = spin;
	updateReference(spin ? spin->value() : 1);
}

void ConstraintListWidget::focusFirst()
{
	if (!m_rows.empty()) m_rows.first()->focusSearch();
}

ConstraintWidget *ConstraintListWidget::insertRow(int pos)
{
	pos = std::clamp(pos, 0, count());
	int ref = referenceValue();

	auto *row = createRow();
	m_rows.insert(pos, row);
	m_rows_layout->insertWidget(pos, row);
	refresh();

	// Constraints at or after the insertion point shift down by one.
	if (ref - 1 >= pos) ref++;
	updateReference(ref);

	emit modified();
	return row;
}

void ConstraintListWidget::removeRow(int pos)
{
	if (count() <= 1 || pos < 0 || pos >= count()) return;
	int ref = referenceValue();

	auto *row = m_rows.takeAt(pos);
	m_rows_layout->removeWidget(row);
	row->hide();
	// The removal may have been triggered from the row's own menu or shortcut: don't delete it while it's in use.
	row->deleteLater();
	refresh();

	// If the reference constraint is removed, fall back to the first one.
	if (ref - 1 == pos) ref = 1;
	else if (ref - 1 > pos) ref--;
	updateReference(ref);

	m_rows[std::min(pos, count() - 1)]->focusSearch();
	emit modified();
}

void ConstraintListWidget::moveRow(int from, int to)
{
	if (from < 0 || from >= count() || to < 0 || to >= count() || from == to) return;

	// The reference selector follows the constraint it points to.
	int ref = referenceValue() - 1;
	if (ref == from) ref = to;
	else if (from < ref && ref <= to) ref--;
	else if (to <= ref && ref < from) ref++;

	auto *row = m_rows[from];
	m_rows.move(from, to);
	m_rows_layout->removeWidget(row);
	m_rows_layout->insertWidget(to, row);
	refresh();
	updateReference(ref + 1);

	emit modified();
}

void ConstraintListWidget::duplicateRow(int pos)
{
	if (pos < 0 || pos >= count()) return;
	auto c = m_rows[pos]->parseConstraint();
	auto *row = insertRow(pos + 1);
	row->loadConstraint(c);
	row->focusSearch();
}

void ConstraintListWidget::refresh()
{
	int n = count();

	for (int i = 0; i < n; i++)
	{
		auto *row = m_rows[i];
		row->setIndex(i + 1);
		row->setPosition(i == 0, n > 1);
		row->setActionsEnabled(i > 0, i < n - 1, n > 1);
	}
	m_remove_btn->setEnabled(n > 1);

	// Widgets get their tab order from their creation order: rebuild it so that it follows the display order.
	QList<QWidget*> chain;
	for (auto *row : m_rows) chain.append(row->focusChain());
	chain.append(m_add_btn);
	chain.append(m_remove_btn);
	for (int i = 1; i < chain.size(); i++) {
		QWidget::setTabOrder(chain[i - 1], chain[i]);
	}
}

int ConstraintListWidget::referenceValue() const
{
	return m_ref_spin ? m_ref_spin->value() : 1;
}

void ConstraintListWidget::updateReference(int value)
{
	if (!m_ref_spin) return;
	int n = count();
	m_ref_spin->setRange(1, n);
	m_ref_spin->setValue(std::clamp(value, 1, n));
	m_ref_spin->setEnabled(n > 1);
}

void ConstraintListWidget::startDrag(ConstraintWidget *row)
{
	if (count() < 2) return;
	m_dragged_row = row;

	auto *mime = new QMimeData;
	mime->setData(QString::fromLatin1(row_mime_type), QByteArray::number(m_rows.indexOf(row)));

	auto *drag = new QDrag(this);
	drag->setMimeData(mime);
	auto pixmap = row->grab();
	drag->setPixmap(pixmap);
	drag->setHotSpot(QPoint(8, pixmap.height() / 2));

	drag->exec(Qt::MoveAction);

	m_dragged_row = nullptr;
	m_drop_indicator->hide();
}

int ConstraintListWidget::dropSlot(int y) const
{
	for (int i = 0; i < count(); i++)
	{
		if (y < m_rows[i]->geometry().center().y()) {
			return i;
		}
	}
	return count();
}

void ConstraintListWidget::showDropIndicator(int slot)
{
	int from = m_rows.indexOf(m_dragged_row);

	// Dropping right above or below the dragged row would not move it.
	if (slot == from || slot == from + 1)
	{
		m_drop_indicator->hide();
		return;
	}

	int half_gap = std::max(1, m_rows_layout->spacing() / 2);
	int y = (slot < count()) ? m_rows[slot]->geometry().top() - half_gap : m_rows.last()->geometry().bottom() + half_gap;
	m_drop_indicator->setGeometry(0, std::max(0, y - 1), width(), 2);
	m_drop_indicator->show();
	m_drop_indicator->raise();
}

void ConstraintListWidget::dragEnterEvent(QDragEnterEvent *event)
{
	if (m_dragged_row && event->source() == this && event->mimeData()->hasFormat(QString::fromLatin1(row_mime_type))) {
		event->acceptProposedAction();
	}
	else {
		event->ignore();
	}
}

void ConstraintListWidget::dragMoveEvent(QDragMoveEvent *event)
{
	if (!m_dragged_row || event->source() != this)
	{
		event->ignore();
		return;
	}
	showDropIndicator(dropSlot(event->position().toPoint().y()));
	event->acceptProposedAction();
}

void ConstraintListWidget::dragLeaveEvent(QDragLeaveEvent *event)
{
	m_drop_indicator->hide();
	QWidget::dragLeaveEvent(event);
}

void ConstraintListWidget::dropEvent(QDropEvent *event)
{
	m_drop_indicator->hide();
	if (!m_dragged_row || event->source() != this)
	{
		event->ignore();
		return;
	}

	int from = m_rows.indexOf(m_dragged_row);
	int slot = dropSlot(event->position().toPoint().y());
	int to = (slot > from) ? slot - 1 : slot;
	event->acceptProposedAction();

	if (to != from)
	{
		moveRow(from, to);
		m_rows[to]->focusSearch();
	}
}

} // namespace phonometrica
