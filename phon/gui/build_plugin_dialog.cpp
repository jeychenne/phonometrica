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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: what plugin authors need: create a plugin from a template, list its files, check it, and write the ZIP     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/


#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/build_plugin_dialog.hpp>
#include <phon/gui/plugin_picker.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

static String pstr(const QString &s)
{
	auto bytes = s.toUtf8();
	return String(bytes.constData(), bytes.size());
}

static const char *FOLDER_KEY = "build_plugin/folder";

BuildPluginDialog::BuildPluginDialog(PluginBuilder &builder, PluginSources &sources, QWidget *parent) :
	QDialog(parent), m_builder(builder), m_sources(sources)
{
	setWindowTitle(tr("Build plugin ZIP"));
	setMinimumWidth(600);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(18, 16, 18, 14);
	layout->setSpacing(10);

	auto *form = new QFormLayout;
	m_picker = new PluginPicker(sources, this);
	form->addRow(tr("Plugin:"), m_picker);
	auto *row = new QHBoxLayout;
	m_path = new QLineEdit(this);
	m_path->setObjectName(QStringLiteral("archivePath"));
	auto *browse = new QPushButton(tr("Browse..."), this);
	browse->setAutoDefault(false);
	row->addWidget(m_path, 1);
	row->addWidget(browse);
	form->addRow(tr("ZIP file:"), row);
	layout->addLayout(form);

	m_install = new QCheckBox(tr("Install the plugin from this file"), this);
	m_install->setToolTip(tr("Replaces the installed version, as for the users of the plugin"));
	m_install->setChecked(true);
	layout->addWidget(m_install);

	m_summary = new QLabel(this);
	m_summary->setWordWrap(true);
	layout->addWidget(m_summary);
	m_problems = new QListWidget(this);
	m_problems->setWordWrap(true);
	m_problems->setMinimumHeight(140);
	layout->addWidget(m_problems, 1);

	auto *buttons = new QHBoxLayout;
	buttons->setSpacing(8);
	auto *again = new QPushButton(tr("Check again"), this);
	again->setAutoDefault(false);
	auto *cancel = new QPushButton(tr("Cancel"), this);
	cancel->setAutoDefault(false);
	m_build = new QPushButton(tr("Build"), this);
	m_build->setProperty("primary", true);
	m_build->setDefault(true);
	buttons->addWidget(again);
	buttons->addStretch();
	buttons->addWidget(cancel);
	buttons->addWidget(m_build);
	layout->addLayout(buttons);

	connect(m_picker, &PluginPicker::changed, this, &BuildPluginDialog::refresh);
	connect(again, &QPushButton::clicked, this, &BuildPluginDialog::refresh);
	connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
	connect(m_build, &QPushButton::clicked, this, &BuildPluginDialog::accept);
	connect(browse, &QPushButton::clicked, this, [this]() {
		// The question about an existing file is asked when the archive is built, whether its name was typed or chosen.
		auto path = QFileDialog::getSaveFileName(this, tr("Build plugin ZIP"), m_path->text(), tr("ZIP files (*.zip)"), nullptr,
		                                         QFileDialog::DontConfirmOverwrite);
		if (!path.isEmpty())
			m_path->setText(QDir::toNativeSeparators(path));
	});
	connect(m_problems, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
		auto path = item->data(Qt::UserRole).toString();
		if (!QFileInfo(path).isFile())
			return;
		m_problem_file = path;
		m_problem_line = item->data(Qt::UserRole + 1).toInt();
		reject();
	});

	refresh();
}

bool BuildPluginDialog::installs() const
{
	return !m_install->isHidden() && m_install->isChecked();
}

void BuildPluginDialog::refresh()
{
	m_problems->clear();
	auto *folder = m_picker->current();
	if (!folder)
	{
		m_summary->setText(tr("You do not have any plugin. To create one, choose Tools > Plugins > New plugin."));
		m_problems->hide();
		m_install->hide();
		m_build->setEnabled(false);
		return;
	}

	auto problems = m_builder.check(folder->path);
	for (auto &problem : problems)
	{
		auto name = qstr(problem.file);
		auto where = problem.line > 0 ? tr("%1, line %2").arg(name).arg(problem.line) : name;
		auto *item = new QListWidgetItem(QStringLiteral("%1: %2").arg(where, qstr(problem.message)), m_problems);
		item->setData(Qt::UserRole, QDir(qstr(folder->path)).filePath(name));
		item->setData(Qt::UserRole + 1, int(problem.line));
		item->setToolTip(tr("Double-click to open the file"));
	}
	m_problems->setVisible(!problems.empty());
	// A plugin that is edited where it is installed has nothing to install: its own folder would be moved to the backup.
	m_install->setVisible(!folder->in_place);
	m_build->setEnabled(problems.empty());
	if (problems.empty())
	{
		auto count = int(PluginBuilder::packaged_files(folder->path).size());
		m_summary->setText(tr("No problem was found. The archive will contain %n file(s).", nullptr, count));
		auto dir = DialogSettings().value(QLatin1String(FOLDER_KEY)).toString();
		if (dir.isEmpty() || !QFileInfo(dir).isDir())
			dir = QDir::homePath();
		auto manifest = Plugin::read_manifest(m_builder.session(), folder->path);
		m_path->setText(QDir::toNativeSeparators(QDir(dir).filePath(qstr(PluginBuilder::archive_name(manifest)))));
	}
	else
	{
		m_path->clear();
		m_summary->setText(tr("%n problem(s) must be solved first:", nullptr, int(problems.size())));
	}
}

void BuildPluginDialog::accept()
{
	auto *folder = m_picker->current();
	auto path = QDir::cleanPath(QDir::fromNativeSeparators(m_path->text().trimmed()));
	if (!folder || m_path->text().trimmed().isEmpty())
		return;
	if (!path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive))
		path += QStringLiteral(".zip");
	if (QDir::isRelativePath(path))
		path = QDir(QDir::homePath()).filePath(path);
	if (QFileInfo::exists(path) &&
	    QMessageBox::question(this, windowTitle(), tr("The file %1 already exists. Do you want to replace it?").arg(QDir::toNativeSeparators(path)))
	        != QMessageBox::Yes)
	{
		return;
	}
	try
	{
		m_count = m_builder.build(folder->path, pstr(path));
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, windowTitle(), QString::fromUtf8(e.what()));
		return;
	}
	DialogSettings().setValue(QLatin1String(FOLDER_KEY), QFileInfo(path).absolutePath());
	m_archive = path;
	QDialog::accept();
}

} // namespace phonometrica
