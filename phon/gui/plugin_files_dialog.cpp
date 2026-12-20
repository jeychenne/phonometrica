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


#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <phon/application/constants.hpp>
#include <phon/application/plugin_builder.hpp>
#include <phon/gui/plugin_files_dialog.hpp>
#include <phon/gui/plugin_picker.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/utils/atomic_file.hpp>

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

static constexpr int PathRole = Qt::UserRole;

PluginFilesDialog::PluginFilesDialog(PluginSources &sources, QWidget *parent) : QDialog(parent)
{
	setWindowTitle(tr("Edit plugin files"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(18, 16, 18, 14);
	layout->setSpacing(10);

	m_picker = new PluginPicker(sources, this);
	layout->addWidget(m_picker);

	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter files"));
	m_filter->setClearButtonEnabled(true);
	layout->addWidget(m_filter);

	m_tree = new QTreeWidget(this);
	m_tree->setObjectName(QStringLiteral("pluginFiles"));
	m_tree->header()->hide();
	m_tree->setMinimumHeight(260);
	layout->addWidget(m_tree, 1);

	auto *buttons = new QHBoxLayout;
	buttons->setSpacing(8);
	m_open = new QPushButton(tr("Open"), this);
	m_open->setProperty("primary", true);
	m_open->setDefault(true);
	m_new = new QPushButton(tr("New script..."), this);
	m_new->setAutoDefault(false);
	m_show = new QPushButton(tr("Show folder"), this);
	m_show->setAutoDefault(false);
	auto *close = new QPushButton(tr("Close"), this);
	close->setAutoDefault(false);
	buttons->addWidget(m_open);
	buttons->addWidget(m_new);
	buttons->addWidget(m_show);
	buttons->addStretch();
	buttons->addWidget(close);
	layout->addLayout(buttons);

	connect(m_picker, &PluginPicker::changed, this, [this]() { refresh(); });
	connect(m_filter, &QLineEdit::textChanged, this, &PluginFilesDialog::filter);
	connect(m_open, &QPushButton::clicked, this, &PluginFilesDialog::openSelected);
	connect(m_new, &QPushButton::clicked, this, &PluginFilesDialog::newScript);
	connect(m_show, &QPushButton::clicked, this, [this]() {
		if (auto *folder = m_picker->current())
			QDesktopServices::openUrl(QUrl::fromLocalFile(qstr(folder->path)));
	});
	connect(close, &QPushButton::clicked, this, &QDialog::reject);
	connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &PluginFilesDialog::openSelected);
	connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
		m_open->setEnabled(item && !item->data(0, PathRole).toString().isEmpty());
	});

	refresh();
	resize(560, 520);
	m_tree->setFocus();
}

void PluginFilesDialog::refresh(const QString &name)
{
	m_tree->clear();
	auto *folder = m_picker->current();
	m_new->setEnabled(folder != nullptr);
	m_show->setEnabled(folder != nullptr);
	m_open->setEnabled(false);
	if (!folder)
		return;

	struct Group { PluginBuilder::FileKind kind; QString title; QString icon; };
	const Group groups[] = {
		{ PluginBuilder::FileKind::Description, tr("Description"), QStringLiteral(":/icons/file-text.svg") },
		{ PluginBuilder::FileKind::Script, tr("Scripts"), QStringLiteral(":/icons/file-terminal.svg") },
		{ PluginBuilder::FileKind::Protocol, tr("Coding protocols"), QStringLiteral(":/icons/clipboard-list.svg") },
		{ PluginBuilder::FileKind::Documentation, tr("Documentation"), QStringLiteral(":/icons/notebook-pen.svg") },
	};

	auto files = PluginBuilder::files(folder->path);
	QTreeWidgetItem *selected = nullptr, *first_script = nullptr;
	for (auto &group : groups)
	{
		QTreeWidgetItem *parent = nullptr;
		for (auto &file : files)
		{
			if (file.kind != group.kind)
				continue;
			if (!parent)
			{
				parent = new QTreeWidgetItem(m_tree, { group.title });
				parent->setFlags(Qt::ItemIsEnabled);
				QFont font = parent->font(0);
				font.setWeight(QFont::DemiBold);
				parent->setFont(0, font);
			}
			// The folder of the group is not repeated: "example.phon" rather than "Scripts/example.phon".
			QString full = qstr(file.name), text = full;
			for (auto *prefix : { "Scripts/", "Protocols/", "Documentation/" })
				if (text.startsWith(QLatin1String(prefix), Qt::CaseInsensitive))
					text = text.mid(int(qstrlen(prefix)));
			auto *item = new QTreeWidgetItem(parent, { text });
			item->setIcon(0, Theme::icon(group.icon));
			item->setData(0, PathRole, qstr(file.path));
			item->setToolTip(0, QDir::toNativeSeparators(qstr(file.path)));
			if (!name.isEmpty() && full == name)
				selected = item;
			if (!first_script && file.kind == PluginBuilder::FileKind::Script)
				first_script = item;
		}
	}
	m_tree->expandAll();
	filter();
	if (auto *item = selected ? selected : first_script)
		m_tree->setCurrentItem(item);
}

void PluginFilesDialog::filter()
{
	QString text = m_filter->text().trimmed();
	for (int i = 0; i < m_tree->topLevelItemCount(); i++)
	{
		auto *group = m_tree->topLevelItem(i);
		int visible = 0;
		for (int j = 0; j < group->childCount(); j++)
		{
			bool match = group->child(j)->text(0).contains(text, Qt::CaseInsensitive);
			group->child(j)->setHidden(!match);
			visible += match;
		}
		group->setHidden(visible == 0);
	}
	// Enter opens the first match.
	auto *current = m_tree->currentItem();
	if (text.isEmpty() || (current && !current->isHidden() && current->parent() && !current->parent()->isHidden()))
		return;
	for (int i = 0; i < m_tree->topLevelItemCount(); i++)
	{
		auto *group = m_tree->topLevelItem(i);
		for (int j = 0; j < group->childCount(); j++)
		{
			if (!group->child(j)->isHidden())
			{
				m_tree->setCurrentItem(group->child(j));
				return;
			}
		}
	}
	m_tree->setCurrentItem(nullptr);
}

void PluginFilesDialog::openSelected()
{
	auto *item = m_tree->currentItem();
	if (!item || item->isHidden())
		return;
	auto path = item->data(0, PathRole).toString();
	if (path.isEmpty())
		return;
	m_file = path;
	accept();
}

void PluginFilesDialog::newScript()
{
	auto *folder = m_picker->current();
	if (!folder)
		return;
	bool ok = false;
	auto name = QInputDialog::getText(this, tr("New script"), tr("Name of the script:"), QLineEdit::Normal, QString(), &ok).trimmed();
	if (!ok || name.isEmpty())
		return;
	if (!name.endsWith(QLatin1String(PHON_EXT_SCRIPT), Qt::CaseInsensitive))
		name += QLatin1String(PHON_EXT_SCRIPT);
	if (name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) || name.startsWith(QLatin1Char('.')))
	{
		QMessageBox::warning(this, tr("New script"), tr("\"%1\" is not a valid file name.").arg(name));
		return;
	}
	QDir dir(QDir(qstr(folder->path)).filePath(QStringLiteral("Scripts")));
	auto path = dir.filePath(name);
	if (QFileInfo::exists(path))
	{
		QMessageBox::warning(this, tr("New script"), tr("There is already a script called \"%1\".").arg(name));
		return;
	}
	try
	{
		dir.mkpath(QStringLiteral("."));
		write_file_atomically(pstr(path), PluginBuilder::script_template(pstr(QFileInfo(name).completeBaseName())).view());
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("New script"), QString::fromUtf8(e.what()));
		return;
	}
	m_file = path;
	accept();
}

} // namespace phonometrica
