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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <phon/gui/run_function_dialog.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

QVector<ScriptParameter> script_parameters(const QString &declaration)
{
	QVector<ScriptParameter> result;
	if (!declaration.startsWith(QLatin1Char('(')))
		return result;

	// The texts between the commas, and the place of `=` in each.
	int depth = 0, start = 1, equals = -1;
	QChar quote;
	auto add = [&](int end) {
		QString text = declaration.mid(start, (equals < 0 ? end : equals) - start).trimmed();
		if (text.startsWith(QLatin1String("ref ")))
			text = text.mid(4).trimmed();
		if (!text.isEmpty())
		{
			ScriptParameter p;
			const auto as = text.indexOf(QLatin1String(" as "));
			p.name = text.left(as).trimmed();
			if (as >= 0)
				p.type = text.mid(as + 4).trimmed();
			if (equals >= 0)
				p.default_value = declaration.mid(equals + 1, end - equals - 1).trimmed();
			result.append(p);
		}
		start = end + 1;
		equals = -1;
	};
	for (int i = 0; i < declaration.size(); i++)
	{
		const QChar c = declaration[i];
		if (!quote.isNull())
		{
			if (c == QLatin1Char('\\'))
				i++;
			else if (c == quote)
				quote = QChar();
		}
		else if (c == QLatin1Char('"') || c == QLatin1Char('\''))
			quote = c;
		else if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{'))
			depth++;
		else if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}'))
		{
			if (--depth == 0)
			{
				add(i);
				break;
			}
		}
		else if (depth == 1 && c == QLatin1Char(','))
			add(i);
		else if (depth == 1 && c == QLatin1Char('=') && equals < 0)
			equals = i;
	}
	return result;
}

RunFunctionDialog::RunFunctionDialog(const QString &name, const QString &declaration, const QStringList &arguments, QWidget *parent) :
	QDialog(parent), m_name(name), m_parameters(script_parameters(declaration))
{
	setWindowTitle(tr("Run function"));
	setMinimumWidth(440);
	auto *layout = new QVBoxLayout(this);

	auto *title = new QLabel(name + declaration, this);
	title->setFont(SignalPainter::monoFont(12.5));
	title->setTextInteractionFlags(Qt::TextSelectableByMouse);
	title->setWordWrap(true);
	layout->addWidget(title);

	auto *intro = new QLabel(m_parameters.isEmpty()
		? tr("This function has no parameters.")
		: tr("Write each value as in the script, for example \"text\", 1.5 or get_annotations()[1]. The variables of the last run can be used."), this);
	intro->setWordWrap(true);
	Theme::setTone(intro, TextTone::Hint);
	layout->addWidget(intro);

	auto *form = new QFormLayout;
	for (int i = 0; i < m_parameters.size(); i++)
	{
		const auto &p = m_parameters[i];
		auto *edit = new QLineEdit(this);
		edit->setFont(SignalPainter::monoFont(12.5));
		edit->setPlaceholderText(p.default_value.isEmpty() ? p.type : p.default_value);
		if (i < arguments.size())
			edit->setText(arguments[i]);
		connect(edit, &QLineEdit::textChanged, this, &RunFunctionDialog::validate);
		form->addRow(p.name + QLatin1Char(':'), edit);
		m_edits.append(edit);
	}
	layout->addLayout(form);
	layout->addStretch();

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
	m_run_button = buttons->addButton(tr("Run"), QDialogButtonBox::AcceptRole);
	m_run_button->setDefault(true);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);
	validate();
	if (!m_edits.isEmpty())
	{
		m_edits.first()->setFocus();
		m_edits.first()->selectAll();
	}
}

QStringList RunFunctionDialog::arguments() const
{
	QStringList result;
	for (auto *edit : m_edits)
		result << edit->text().trimmed();
	return result;
}

QString RunFunctionDialog::call() const
{
	QStringList values;
	const auto texts = arguments();
	for (int i = 0; i < texts.size(); i++)
	{
		if (m_parameters[i].default_value.isEmpty())
			values << texts[i];
		else if (!texts[i].isEmpty())
			values << m_parameters[i].name + QStringLiteral(" = ") + texts[i];
	}
	return m_name + QLatin1Char('(') + values.join(QStringLiteral(", ")) + QLatin1Char(')');
}

void RunFunctionDialog::validate()
{
	bool complete = true;
	for (int i = 0; i < m_edits.size(); i++)
		complete = complete && (!m_parameters[i].default_value.isEmpty() || !m_edits[i]->text().trimmed().isEmpty());
	m_run_button->setEnabled(complete);
}

} // namespace phonometrica
