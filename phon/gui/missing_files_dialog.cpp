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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <phon/gui/missing_files_dialog.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/application/project.hpp>
#include <phon/application/relink.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

static QString toQString(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

static String toString(const QString &s)
{
	auto bytes = s.toUtf8();
	return String(bytes.constData(), bytes.size());
}

// The icon of the kind of document a missing file is.
static QIcon kindIcon(const String &kind)
{
	if (kind == "Sound") return Theme::icon(QStringLiteral(":/icons/waveform.svg"));
	if (kind == "Annotation") return Theme::icon(QStringLiteral(":/icons/annotation.svg"));
	if (kind == "Script") return Theme::icon(QStringLiteral(":/icons/file-terminal.svg"));
	if (kind == "Note") return Theme::icon(QStringLiteral(":/icons/file-text.svg"));
	if (kind == "Dataset") return Theme::icon(QStringLiteral(":/icons/file-spreadsheet.svg"));
	if (kind == "Concordance") return Theme::icon(QStringLiteral(":/icons/concordance.svg"));
	if (kind == "Analysis") return Theme::icon(QStringLiteral(":/icons/statistics.svg"));
	if (kind == "CodingProtocol") return Theme::icon(QStringLiteral(":/icons/clipboard-list.svg"));
	return Theme::icon(QStringLiteral(":/icons/file-search-corner.svg"));
}

MissingFilesDialog::MissingFilesDialog(QWidget *parent, MissingFile *selected) :
	QDialog(parent)
{
	setWindowTitle(tr("Locate missing files"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(18, 16, 18, 14);
	layout->setSpacing(10);

	m_intro = new QLabel;
	m_intro->setWordWrap(true);
	layout->addWidget(m_intro);

	m_list = new QListWidget;
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_list->setUniformItemSizes(true);
	// Long paths are cut in the middle: the file name, at the start, stays readable.
	m_list->setTextElideMode(Qt::ElideMiddle);
	m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_list->setMinimumHeight(220);
	layout->addWidget(m_list, 1);

	auto *hint = new QLabel(tr("Locate one file: the files that were in the same folder are found with it, wherever the "
	                           "folder was moved. Or search a folder (and its subfolders) for the files by name."));
	hint->setWordWrap(true);
	Theme::setTone(hint, TextTone::Hint);
	layout->addWidget(hint);

	m_summary = new QLabel;
	m_summary->setWordWrap(true);
	m_summary->hide();
	layout->addWidget(m_summary);

	auto *buttons = new QHBoxLayout;
	buttons->setSpacing(8);
	m_locate = new QPushButton(tr("Locate file..."));
	m_locate->setProperty("primary", true);
	m_search = new QPushButton(tr("Search a folder..."));
	m_remove = new QPushButton(tr("Remove from project"));
	auto *close = new QPushButton(tr("Close"));
	buttons->addWidget(m_locate);
	buttons->addWidget(m_search);
	buttons->addWidget(m_remove);
	buttons->addStretch();
	buttons->addWidget(close);
	layout->addLayout(buttons);

	connect(m_locate, &QPushButton::clicked, this, &MissingFilesDialog::locateSelected);
	connect(m_search, &QPushButton::clicked, this, &MissingFilesDialog::searchFolder);
	connect(m_remove, &QPushButton::clicked, this, &MissingFilesDialog::removeSelected);
	connect(close, &QPushButton::clicked, this, &QDialog::accept);
	connect(m_list, &QListWidget::itemSelectionChanged, this, [this]() {
		auto count = m_list->selectedItems().size();
		m_locate->setEnabled(count == 1);
		m_remove->setEnabled(count > 0);
	});
	connect(m_list, &QListWidget::itemDoubleClicked, this, &MissingFilesDialog::locateSelected);

	refresh(selected);
	resize(640, 440);
}

void MissingFilesDialog::refresh(const MissingFile *select)
{
	m_files = Project::get()->missing_files();
	m_list->clear();

	QString home = QDir::homePath();
	for (intptr_t i = 0; i < m_files.size(); i++)
	{
		auto &file = m_files[i];
		QString folder = QFileInfo(toQString(file->path())).absolutePath();
		if (folder.startsWith(home))
			folder = QStringLiteral("~") + folder.mid(home.size());
		auto *item = new QListWidgetItem(kindIcon(file->kind()),
			QStringLiteral("%1   —   %2").arg(toQString(file->label()), QDir::toNativeSeparators(folder)));
		item->setToolTip(QDir::toNativeSeparators(toQString(file->path())));
		m_list->addItem(item);
		if (file.get() == select)
			m_list->setCurrentItem(item);
	}
	if (!m_list->currentItem() && m_list->count() > 0)
		m_list->setCurrentRow(0);

	if (m_files.empty())
		m_intro->setText(tr("All the files of the project were found."));
	else
		m_intro->setText(tr("%n file(s) of this project were not found. They may have been moved or renamed, or be on a "
		                    "drive that is not connected.", nullptr, int(m_files.size())));

	bool any = !m_files.empty();
	m_search->setEnabled(any);
	m_locate->setEnabled(any && m_list->selectedItems().size() == 1);
	m_remove->setEnabled(any && !m_list->selectedItems().isEmpty());
}

MissingFile *MissingFilesDialog::selectedFile() const
{
	int row = m_list->currentRow();
	return (row >= 0 && row < m_files.size()) ? m_files[row].get() : nullptr;
}

void MissingFilesDialog::report(intptr_t found)
{
	m_found += found;
	refresh();
	QString text = tr("Found %n file(s).", nullptr, int(found));
	if (!m_files.empty())
		text += QLatin1Char(' ') + tr("%n file(s) are still missing.", nullptr, int(m_files.size()));
	m_summary->setText(text);
	Theme::setTone(m_summary, found > 0 ? TextTone::Success : TextTone::Emphasis);
	m_summary->show();
}

void MissingFilesDialog::locateSelected()
{
	auto *file = selectedFile();
	if (!file)
		return;

	QString old_path = toQString(file->path());
	QString name = QFileInfo(old_path).fileName();
	QString start = m_last_directory.isEmpty() ? QDir::homePath() : m_last_directory;
	QString chosen = QFileDialog::getOpenFileName(this, tr("Where is \"%1\"?").arg(name), start,
		tr("%1 (%1);;All files (*)").arg(name));
	if (chosen.isEmpty())
		return;
	m_last_directory = QFileInfo(chosen).absolutePath();

	// This file is where the user says; the others are where the same folder move takes them.
	String old_native = file->path();
	String new_native = filesystem::nativize(toString(QFileInfo(chosen).absoluteFilePath()));
	auto move = infer_folder_move(old_native, new_native);
	auto found = Project::get()->relink([&](const String &path) -> String {
		if (path == old_native)
			return new_native;
		return apply_folder_move(move, path);
	});
	report(found);
}

void MissingFilesDialog::searchFolder()
{
	QString start = m_last_directory.isEmpty() ? QDir::homePath() : m_last_directory;
	QString folder = QFileDialog::getExistingDirectory(this, tr("Search a folder for the missing files"), start);
	if (folder.isEmpty())
		return;
	m_last_directory = folder;

	QApplication::setOverrideCursor(Qt::WaitCursor);
	FileIndex index(toString(folder));
	auto found = Project::get()->relink([&](const String &path) { return index.find(path); });
	QApplication::restoreOverrideCursor();
	report(found);
}

void MissingFilesDialog::removeSelected()
{
	QList<Handle<MissingFile>> files;
	for (auto *item : m_list->selectedItems())
	{
		int row = m_list->row(item);
		if (row >= 0 && row < m_files.size())
			files << m_files[row];
	}
	if (files.isEmpty())
		return;

	auto answer = QMessageBox::question(this, tr("Remove from project"),
		tr("Remove %n file(s) from the project? Only the project's entries for them are removed; nothing is deleted "
		   "from the disk.", nullptr, int(files.size())));
	if (answer != QMessageBox::Yes)
		return;

	for (auto &file : files)
		Project::get()->remove_missing_file(file);
	refresh();
}

} // namespace phonometrica
