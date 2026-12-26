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
 * Created: 27/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QHBoxLayout>
#include <QApplication>
#include <QMouseEvent>
#include <QMenu>
#include <QShortcut>
#include <phon/gui/conc/constraint_widget.hpp>
#include <phon/gui/data_table_display.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

ConstraintDragHandle::ConstraintDragHandle(QWidget *parent) :
	QLabel(parent)
{
	setPixmap(Theme::icon(QStringLiteral(":/icons/grip-vertical.svg")).pixmap(16, 16));
	setFixedWidth(16);
	setCursor(Qt::OpenHandCursor);
	setToolTip(tr("Drag to reorder"));
}

void ConstraintDragHandle::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton)
	{
		m_pressed = true;
		m_press_pos = event->position().toPoint();
		setCursor(Qt::ClosedHandCursor);
		event->accept();
		return;
	}
	QLabel::mousePressEvent(event);
}

void ConstraintDragHandle::mouseMoveEvent(QMouseEvent *event)
{
	if (m_pressed && (event->position().toPoint() - m_press_pos).manhattanLength() >= QApplication::startDragDistance())
	{
		m_pressed = false;
		setCursor(Qt::OpenHandCursor);
		emit dragStarted(); // runs a modal QDrag loop
		return;
	}
	QLabel::mouseMoveEvent(event);
}

void ConstraintDragHandle::mouseReleaseEvent(QMouseEvent *event)
{
	m_pressed = false;
	setCursor(Qt::OpenHandCursor);
	QLabel::mouseReleaseEvent(event);
}

ConstraintWidget::ConstraintWidget(int index, QWidget *parent) :
	QWidget(parent), m_index(index)
{
	setupUi();
}

void ConstraintWidget::setupUi()
{
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 2, 0, 2);

	// Invisible spacer: same width as the relation combo, shown only on the first
	// constraint when there are 2+ constraints, so that fields align across rows.
	m_spacer = new QWidget;
	m_spacer->setFixedWidth(130);
	m_spacer->setVisible(false);

	// Relation combo (hidden for the first constraint).
	m_relation_combo = new QComboBox;
	m_relation_combo->addItem(tr("dominates"), static_cast<int>(Constraint::Relation::Dominance));
	m_relation_combo->addItem(tr("strictly dominates"), static_cast<int>(Constraint::Relation::StrictDominance));
	m_relation_combo->addItem(tr("overlaps with"), static_cast<int>(Constraint::Relation::Overlap));
	m_relation_combo->addItem(tr("is aligned with"), static_cast<int>(Constraint::Relation::Alignment));
	m_relation_combo->addItem(tr("is left aligned with"), static_cast<int>(Constraint::Relation::LeftAlignment));
	m_relation_combo->addItem(tr("is right aligned with"), static_cast<int>(Constraint::Relation::RightAlignment));
	m_relation_combo->addItem(tr("precedes"), static_cast<int>(Constraint::Relation::Subsequence));
	m_relation_combo->addItem(tr("follows"), static_cast<int>(Constraint::Relation::Precedence));
	m_relation_combo->setToolTip(tr("Temporal relation between the previous constraint and this one"));
	m_relation_combo->setVisible(false);
	m_relation_combo->setFixedWidth(130);

	// Drag handle (only shown when there are several constraints).
	m_handle = new ConstraintDragHandle;
	m_handle->setVisible(false);

	// Index label.
	m_index_label = new QLabel(QStringLiteral("#%1").arg(m_index));
	m_index_label->setFixedWidth(24);

	// Layer field.
	m_layer_edit = new QLineEdit;
	m_layer_edit->setPlaceholderText(tr("Layer"));
	m_layer_edit->setToolTip(tr("Number of the layer (0 = all), or its name: a regular expression, which must match the whole name"));
	m_layer_edit->setFixedWidth(80);

	// Operator combo.
	m_operator_combo = new QComboBox;
	m_operator_combo->addItem(tr("equals"), static_cast<int>(Constraint::Operator::Equals));
	m_operator_combo->addItem(tr("contains"), static_cast<int>(Constraint::Operator::Contains));
	m_operator_combo->addItem(tr("matches"), static_cast<int>(Constraint::Operator::Matches));
	m_operator_combo->setCurrentIndex(1); // "contains" by default
	m_operator_combo->setToolTip(tr("Search operator"));

	// Search field.
	m_search_edit = new QLineEdit;
	// The font of the data tables: it draws the diacritics of the IPA properly, unlike the interface font, and has much the
	// same look and height as the fields next to this one.
	m_search_edit->setFont(ColumnDisplay::cellFont());
	m_search_edit->setPlaceholderText(tr("Search text or pattern..."));
	m_search_edit->setClearButtonEnabled(true);

	// Case-sensitive checkbox.
	m_case_checkbox = new QCheckBox(tr("Aa"));
	m_case_checkbox->setToolTip(tr("Case sensitive"));

	// Row menu: insertion, duplication, reordering and removal.
	auto *menu = new QMenu(this);
	auto *insert_above = menu->addAction(tr("Insert constraint above"));
	auto *insert_below = menu->addAction(tr("Insert constraint below"));
	insert_below->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Insert));
	auto *duplicate = menu->addAction(tr("Duplicate constraint"));
	menu->addSeparator();
	m_move_up_action = menu->addAction(tr("Move up"));
	m_move_up_action->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Up));
	m_move_down_action = menu->addAction(tr("Move down"));
	m_move_down_action->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Down));
	menu->addSeparator();
	m_remove_action = menu->addAction(Theme::icon(QStringLiteral(":/icons/trash-2.svg")), tr("Remove constraint"));
	m_remove_action->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Delete));
	m_move_up_action->setEnabled(false);
	m_move_down_action->setEnabled(false);
	m_remove_action->setEnabled(false);

	// The shortcuts above are only displayed in the menu; the actual shortcuts are scoped to the row so that they
	// act on the row that has keyboard focus.
	for (auto *action : {insert_below, m_move_up_action, m_move_down_action, m_remove_action}) {
		action->setShortcutVisibleInContextMenu(true);
	}
	auto add_shortcut = [this](QKeySequence key, QAction *action) {
		auto *sc = new QShortcut(key, this);
		sc->setContext(Qt::WidgetWithChildrenShortcut);
		connect(sc, &QShortcut::activated, this, [action]() {
			if (action->isEnabled()) action->trigger();
		});
	};
	add_shortcut(QKeySequence(Qt::ALT | Qt::Key_Insert), insert_below);
	add_shortcut(QKeySequence(Qt::ALT | Qt::Key_Up), m_move_up_action);
	add_shortcut(QKeySequence(Qt::ALT | Qt::Key_Down), m_move_down_action);
	add_shortcut(QKeySequence(Qt::ALT | Qt::Key_Delete), m_remove_action);

	m_menu_button = new QToolButton;
	m_menu_button->setIcon(Theme::icon(QStringLiteral(":/icons/ellipsis-vertical.svg")));
	m_menu_button->setToolTip(tr("Insert, duplicate, move or remove this constraint"));
	m_menu_button->setPopupMode(QToolButton::InstantPopup);
	m_menu_button->setAutoRaise(true);
	m_menu_button->setProperty("noMenuIndicator", true);
	m_menu_button->setMenu(menu);

	connect(insert_above, &QAction::triggered, this, &ConstraintWidget::insertAboveRequested);
	connect(insert_below, &QAction::triggered, this, &ConstraintWidget::insertBelowRequested);
	connect(duplicate, &QAction::triggered, this, &ConstraintWidget::duplicateRequested);
	connect(m_move_up_action, &QAction::triggered, this, &ConstraintWidget::moveUpRequested);
	connect(m_move_down_action, &QAction::triggered, this, &ConstraintWidget::moveDownRequested);
	connect(m_remove_action, &QAction::triggered, this, &ConstraintWidget::removeRequested);
	connect(m_handle, &ConstraintDragHandle::dragStarted, this, &ConstraintWidget::dragStarted);

	layout->addWidget(m_handle);
	layout->addWidget(m_spacer);
	layout->addWidget(m_relation_combo);
	layout->addWidget(m_index_label);
	layout->addWidget(m_layer_edit);
	layout->addWidget(m_operator_combo);
	layout->addWidget(m_search_edit, 1); // stretch
	layout->addWidget(m_case_checkbox);
	layout->addWidget(m_menu_button);

	// Forward modification signals.
	connect(m_layer_edit, &QLineEdit::textChanged, this, &ConstraintWidget::modified);
	connect(m_operator_combo, qOverload<int>(&QComboBox::currentIndexChanged), this, &ConstraintWidget::modified);
	connect(m_search_edit, &QLineEdit::textChanged, this, &ConstraintWidget::modified);
	connect(m_case_checkbox, &QCheckBox::toggled, this, &ConstraintWidget::modified);
	connect(m_relation_combo, qOverload<int>(&QComboBox::currentIndexChanged), this, &ConstraintWidget::modified);

	// Enter in search field triggers execution.
	connect(m_search_edit, &QLineEdit::returnPressed, this, &ConstraintWidget::searchRequested);
}

Constraint ConstraintWidget::parseConstraint() const
{
	Constraint c;

	// Operator
	c.op = static_cast<Constraint::Operator>(m_operator_combo->currentData().toInt());

	// Case
	c.case_sensitive = m_case_checkbox->isChecked();

	// Layer
	auto layer_text = m_layer_edit->text().trimmed();
	if (layer_text.isEmpty())
	{
		c.layer_index = 0; // all layers
	}
	else
	{
		bool ok;
		int idx = layer_text.toInt(&ok);
		if (ok)
		{
			c.layer_index = idx;
		}
		else
		{
			c.layer_index = -1; // use pattern
			c.layer_pattern = String(layer_text.toUtf8().constData());
		}
	}

	// Target
	c.target = String(m_search_edit->text().toUtf8().constData());

	// Relation (only meaningful for constraints after the first)
	if (!m_first)
	{
		c.relation = static_cast<Constraint::Relation>(m_relation_combo->currentData().toInt());
	}
	else
	{
		c.relation = Constraint::Relation::None;
	}

	return c;
}

void ConstraintWidget::loadConstraint(const Constraint &c)
{
	// Operator
	for (int i = 0; i < m_operator_combo->count(); i++)
	{
		if (m_operator_combo->itemData(i).toInt() == static_cast<int>(c.op))
		{
			m_operator_combo->setCurrentIndex(i);
			break;
		}
	}

	// Case
	m_case_checkbox->setChecked(c.case_sensitive);

	// Layer
	if (c.layer_index == 0)
	{
		m_layer_edit->clear();
	}
	else if (c.layer_index > 0)
	{
		m_layer_edit->setText(QString::number(c.layer_index));
	}
	else
	{
		m_layer_edit->setText(QString::fromUtf8(c.layer_pattern.data(), (int) c.layer_pattern.size()));
	}

	// Target
	m_search_edit->setText(QString::fromUtf8(c.target.data(), (int) c.target.size()));

	// Relation
	if (c.relation != Constraint::Relation::None)
	{
		for (int i = 0; i < m_relation_combo->count(); i++)
		{
			if (m_relation_combo->itemData(i).toInt() == static_cast<int>(c.relation))
			{
				m_relation_combo->setCurrentIndex(i);
				break;
			}
		}
	}
}

void ConstraintWidget::setPosition(bool first, bool has_siblings)
{
	// The relation combo keeps its value while hidden, so a constraint that moves back to a non-initial position
	// recovers the relation it had.
	m_first = first;
	m_relation_combo->setVisible(!first);
	m_spacer->setVisible(first && has_siblings);
	m_handle->setVisible(has_siblings);
}

void ConstraintWidget::setIndex(int index)
{
	m_index = index;
	m_index_label->setText(QStringLiteral("#%1").arg(index));
	if (index > 1) {
		m_relation_combo->setToolTip(tr("Temporal relation between constraint #%1 and this one").arg(index - 1));
	}
}

void ConstraintWidget::setActionsEnabled(bool can_move_up, bool can_move_down, bool can_remove)
{
	m_move_up_action->setEnabled(can_move_up);
	m_move_down_action->setEnabled(can_move_down);
	m_remove_action->setEnabled(can_remove);
}

QList<QWidget*> ConstraintWidget::focusChain() const
{
	return { m_relation_combo, m_layer_edit, m_operator_combo, m_search_edit, m_case_checkbox, m_menu_button };
}

void ConstraintWidget::focusSearch()
{
	m_search_edit->setFocus();
}

} // namespace phonometrica
