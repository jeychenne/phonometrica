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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: change of the name of a variable, a function... in the scripts that use it.                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_RENAME_DIALOG_HPP
#define PHONOMETRICA_RENAME_DIALOG_HPP

#include <QDialog>
#include <QFrame>
#include <phon/gui/script_workspace.hpp>

class QLabel;
class QLineEdit;

namespace phonometrica {

class MatchList;

// A small field over the script, where the new name is typed. It goes away when it loses the focus.
class RenameField final : public QFrame
{
	Q_OBJECT

public:

	RenameField(const QString &name, QWidget *parent);

	// Show it with its top left corner at `pos`, or as close to it as the parent allows.
	void show(const QPoint &pos);

	void showError(const QString &message);

signals:

	void accepted(const QString &name);

protected:

	bool eventFilter(QObject *watched, QEvent *event) override;

private:

	void place();

	QLineEdit *m_edit;
	QLabel *m_message;
	QPoint m_pos;
	bool m_busy = false;   // a dialog may take the focus
};

// The places where a name is about to change. Accepted once this is done.
class RenameDialog final : public QDialog
{
	Q_OBJECT

public:

	RenameDialog(const RenamePlan &plan, const QString &name, QWidget *parent = nullptr);

	void accept() override;

private:

	RenamePlan m_plan;
	QString m_name;
	MatchList *m_list;
	QLabel *m_error;
};

} // namespace phonometrica

#endif // PHONOMETRICA_RENAME_DIALOG_HPP
