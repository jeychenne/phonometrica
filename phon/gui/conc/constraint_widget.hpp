// Phonometrica — widget representing a single search constraint in the query editor.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Each constraint allows the user to specify a layer (by index or pattern), a search operator
// (equals/contains/matches), a target text, and optionally a relation to the previous constraint (for complex queries).
// Rows can be reordered with the drag handle, the row menu or keyboard shortcuts; the list itself is managed by
// ConstraintListWidget.

#ifndef PHONOMETRICA_CONSTRAINT_WIDGET_HPP
#define PHONOMETRICA_CONSTRAINT_WIDGET_HPP

#include <QWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QToolButton>
#include <QAction>
#include <phon/application/conc/constraint.hpp>

namespace phonometrica {

// Grip shown at the left of a constraint row. Pressing and dragging it starts a drag of the whole row; the actual
// QDrag is run by the ConstraintListWidget that owns the row.
class ConstraintDragHandle final : public QLabel
{
	Q_OBJECT

public:

	explicit ConstraintDragHandle(QWidget *parent = nullptr);

signals:

	void dragStarted();

protected:

	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;

private:

	QPoint m_press_pos;
	bool m_pressed = false;
};

class ConstraintWidget final : public QWidget
{
	Q_OBJECT

public:

	explicit ConstraintWidget(int index, QWidget *parent = nullptr);

	// Build a Constraint from the current UI state.
	Constraint parseConstraint() const;

	// Load values from an existing constraint (for re-editing a saved query).
	void loadConstraint(const Constraint &c);

	// Update the row for its position in the list: the first row has no relation (but gets an alignment spacer
	// when it has siblings), and the drag handle is only shown when there is something to reorder.
	void setPosition(bool first, bool has_siblings);

	// Set the 1-based index shown in the "#n" label.
	void setIndex(int index);

	// Enable/disable the reordering and removal actions according to the row's position.
	void setActionsEnabled(bool can_move_up, bool can_move_down, bool can_remove);

	// Move keyboard focus to the search field.
	void focusSearch();

	// Focusable widgets of the row in tab order, used to rebuild the tab order after a reordering.
	QList<QWidget*> focusChain() const;

	int index() const { return m_index; }

signals:

	// Emitted when any field in the constraint changes.
	void modified();

	// Emitted when Enter is pressed in the search field.
	void searchRequested();

	// Row actions (from the row menu, keyboard shortcuts or the drag handle).
	void insertAboveRequested();
	void insertBelowRequested();
	void duplicateRequested();
	void moveUpRequested();
	void moveDownRequested();
	void removeRequested();
	void dragStarted();

private:

	void setupUi();

	int m_index;
	bool m_first = true;

	ConstraintDragHandle *m_handle;
	QLabel *m_index_label;
	QLineEdit *m_layer_edit;      // layer index or pattern
	QComboBox *m_operator_combo;  // equals, contains, matches
	QLineEdit *m_search_edit;     // target text
	QCheckBox *m_case_checkbox;
	QComboBox *m_relation_combo;  // relation to the previous constraint
	QWidget *m_spacer;            // alignment placeholder for first constraint
	QToolButton *m_menu_button;

	QAction *m_move_up_action;
	QAction *m_move_down_action;
	QAction *m_remove_action;
};

} // namespace phonometrica

#endif // PHONOMETRICA_CONSTRAINT_WIDGET_HPP
