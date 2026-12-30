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
 * Created: 26/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <phon/gui/file_dialog.hpp>
#include <QDialogButtonBox>
#include <phon/gui/csv_dialog.hpp>

namespace phonometrica {

CsvDialog::CsvDialog(const QString &title, bool read, QWidget *parent, const QString &base) :
	QDialog(parent), m_read(read)
{
	setWindowTitle(title);
	setMinimumWidth(400);

	auto *layout = new QVBoxLayout(this);

	// File path row.
	auto *path_row = new QHBoxLayout;
	m_path_edit = new QLineEdit(this);
	m_path_edit->setObjectName(QStringLiteral("path"));
	m_path_edit->setPlaceholderText(tr("XLSX or CSV file path..."));
	auto *browse_btn = new QPushButton(tr("Browse..."), this);
	path_row->addWidget(m_path_edit, 1);
	path_row->addWidget(browse_btn);
	layout->addLayout(path_row);

	// Separator or sheet.
	m_form = new QFormLayout;
	m_sep_combo = new QComboBox(this);
	m_sep_combo->setObjectName(QStringLiteral("separator"));
	m_sep_combo->addItem(tr("Tab"), QStringLiteral("\t"));
	m_sep_combo->addItem(tr("Comma"), QStringLiteral(","));
	m_sep_combo->addItem(tr("Semicolon"), QStringLiteral(";"));
	m_sep_combo->setCurrentIndex(0);
	m_form->addRow(tr("Separator:"), m_sep_combo);
	m_sheet_combo = new QComboBox(this);
	m_sheet_combo->setObjectName(QStringLiteral("sheet"));
	m_form->addRow(tr("Sheet:"), m_sheet_combo);
	layout->addLayout(m_form);

	connect(browse_btn, &QPushButton::clicked, this, [this, base]() {
		auto path = m_read ? getOpenFileName(this, tr("Select file"), tableFileFilter())
		                   : getSaveTableName(this, windowTitle(), base, true);
		if (path.isEmpty()) return;
		m_confirmed_path = path;
		m_path_edit->setText(path);
		readSheets();
	});
	connect(m_path_edit, &QLineEdit::textChanged, this, &CsvDialog::updateFormat);
	// Only if the file exists: the user may leave the field before the path is complete.
	connect(m_path_edit, &QLineEdit::editingFinished, this, [this]() {
		if (QFileInfo::exists(m_path_edit->text().trimmed())) readSheets();
	});

	// Buttons.
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, &CsvDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);

	updateFormat();
}

void CsvDialog::updateFormat()
{
	auto path = m_path_edit->text().trimmed();
	const bool xlsx = isXlsxPath(path);
	m_form->setRowVisible(m_sep_combo, !xlsx);
	m_form->setRowVisible(m_sheet_combo, xlsx && m_read);
	if (path != m_sheet_path)
	{
		m_sheet_combo->clear();
		m_sheet_path.clear();
	}
}

bool CsvDialog::readSheets()
{
	auto path = m_path_edit->text().trimmed();
	if (!m_read || !isXlsxPath(path) || path == m_sheet_path) return true;
	// Before the message, which takes the focus from the field.
	m_sheet_path = path;
	try
	{
		fillSheetList(m_sheet_combo, path);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, windowTitle(), QString::fromUtf8(e.what()));
		m_sheet_path.clear();
		return false;
	}
	return true;
}

void CsvDialog::accept()
{
	auto path = m_path_edit->text().trimmed();
	if (m_read)
	{
		if (!readSheets()) return;
	}
	else if (!path.isEmpty())
	{
		auto has = [&](const char *ext) { return path.endsWith(QLatin1String(ext), Qt::CaseInsensitive); };
		if (!has(".xlsx") && !has(".csv") && !has(".tsv") && !has(".txt"))
			path += prefersCsvTables() ? QStringLiteral(".csv") : QStringLiteral(".xlsx");
		if (path != m_confirmed_path && QFileInfo::exists(path) &&
		    QMessageBox::question(this, windowTitle(), tr("\"%1\" already exists. Do you want to replace it?")
		                          .arg(QFileInfo(path).fileName())) != QMessageBox::Yes)
			return;
		m_confirmed_path = path;
		m_path_edit->setText(path);
	}
	QDialog::accept();
}

String CsvDialog::filePath() const
{
	return String(m_path_edit->text().trimmed().toUtf8().constData());
}

String CsvDialog::separator() const
{
	return String(m_sep_combo->currentData().toString().toUtf8().constData());
}

String CsvDialog::sheet() const
{
	if (!m_read || !isXlsxPath(m_path_edit->text().trimmed())) return String();
	return String(m_sheet_combo->currentData().toString().toUtf8().constData());
}

} // namespace phonometrica
