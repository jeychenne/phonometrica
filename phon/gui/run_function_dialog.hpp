// Phonometrica — dialog that asks for the arguments of a function of the script, to run it alone.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_RUN_FUNCTION_DIALOG_HPP
#define PHONOMETRICA_RUN_FUNCTION_DIALOG_HPP

#include <QDialog>
#include <QStringList>
#include <QVector>
#include <phon/gui/script_comment.hpp>

class QLineEdit;
class QPushButton;

namespace phonometrica {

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
