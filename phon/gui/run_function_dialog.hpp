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
 * Purpose: Dialog that asks for the arguments of a function of the script, to run it alone.                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_RUN_FUNCTION_DIALOG_HPP
#define PHONOMETRICA_RUN_FUNCTION_DIALOG_HPP

#include <QDialog>
#include <QStringList>
#include <QVector>

class QLineEdit;
class QPushButton;

namespace phonometrica {

// A parameter of a function, as it is written in its declaration.
struct ScriptParameter
{
	QString name;
	QString type;          // empty if it is not declared
	QString default_value; // of an option, which is given by its name
};

// The parameters in the text of a declaration, such as `(annot as Annotation, layer = 1) as List`.
QVector<ScriptParameter> script_parameters(const QString &declaration);

class RunFunctionDialog final : public QDialog
{
	Q_OBJECT

public:

	// `arguments` are those of the last call of this function, if there is one.
	RunFunctionDialog(const QString &name, const QString &declaration, const QStringList &arguments, QWidget *parent = nullptr);

	// The text of the call.
	QString call() const;

	// The texts of the arguments, to be given to the next dialog. An option that keeps its default value is empty.
	QStringList arguments() const;

private:

	// All the arguments that are not options are needed.
	void validate();

	QString m_name;
	QVector<ScriptParameter> m_parameters;
	QVector<QLineEdit *> m_edits;
	QPushButton *m_run_button = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_RUN_FUNCTION_DIALOG_HPP
