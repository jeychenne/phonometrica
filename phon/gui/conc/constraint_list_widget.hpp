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
 * Purpose: Ordered list of search constraints shared by all the query editors. It owns the constraint rows and lets   *
 *          the user insert, duplicate, remove and reorder them (row menu, keyboard shortcuts, drag and drop). Rows    *
 *          are renumbered after each change, and the reference constraint selector follows the constraint it points  *
 *          to.                                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_CONSTRAINT_LIST_WIDGET_HPP
#define PHONOMETRICA_CONSTRAINT_LIST_WIDGET_HPP

#include <vector>
#include <QWidget>
#include <QList>
#include <QVBoxLayout>
#include <QPushButton>
#include <QSpinBox>
#include <QFrame>
#include <phon/gui/conc/constraint_widget.hpp>

namespace phonometrica {

class Query;

class ConstraintListWidget final : public QWidget
{
	Q_OBJECT

public:

	explicit ConstraintListWidget(QWidget *parent = nullptr);

	int count() const { return (int) m_rows.size(); }

	// Constraints in display order, as they should be added to the query.
	std::vector<Constraint> parseConstraints() const;

	// Replace the current rows with the constraints of the query (at least one row is always kept).
	void loadConstraints(const Query &query);

	// True if any row has an empty search field.
	bool hasEmptyTarget() const;

	// Spin box selecting the reference constraint. Its range follows the number of rows, it is disabled when there
	// is a single row, and its value is remapped when rows are inserted, removed or moved.
	void setReferenceSelector(QSpinBox *spin);

	void focusFirst();

	// Row operations (positions are 0-based).
	ConstraintWidget *insertRow(int pos);
	void removeRow(int pos);
	void moveRow(int from, int to);
	void duplicateRow(int pos);

signals:

	void modified();

	void searchRequested();

	// The IPA keyboard was switched on or off.
	void ipaKeyboardToggled(bool on);

protected:

	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:

	ConstraintWidget *createRow();

	void startDrag(ConstraintWidget *row);

	// Insertion slot (0..count) for a drop at vertical position y, in this widget's coordinates.
	int dropSlot(int y) const;

	void showDropIndicator(int slot);

	// Renumber rows, update their position-dependent state and rebuild the tab order.
	void refresh();

	// Set the reference selector's range and value (value is 1-based).
	void updateReference(int value);

	int referenceValue() const;

	QList<ConstraintWidget*> m_rows;
	QVBoxLayout *m_rows_layout;
	QPushButton *m_ipa_btn;
	QPushButton *m_add_btn;
	QPushButton *m_remove_btn;
	QSpinBox *m_ref_spin = nullptr;
	QFrame *m_drop_indicator;
	ConstraintWidget *m_dragged_row = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_CONSTRAINT_LIST_WIDGET_HPP
