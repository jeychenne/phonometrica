/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <phon/gui/main_window.hpp>
#include <phon/gui/plugin_resource_dialogs.hpp>
#include <phon/gui/plugin_updater.hpp>

namespace phonometrica {

static QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

static QString tr(const char *text)
{
	return QCoreApplication::translate("PluginResourceDialogs", text);
}

QString plugin_resource_hint(const Plugin::Resource &info, const String &plugin, const String &version)
{
	QStringList parts;
	parts << QStringLiteral("%1 %2").arg(qstr(plugin), qstr(version)).trimmed().toHtmlEscaped();
	if (!info.license.empty()) parts << qstr(info.license).toHtmlEscaped();
	parts << tr("<a href=\"details\">License and citation</a>");
	return QStringLiteral("<small>%1</small>").arg(parts.join(QStringLiteral(" · ")));
}

QString disabled_resource_hint(const Plugin::Resource &info, const String &plugin)
{
	return tr("<small>\"%1\" belongs to the plugin %2, which is disabled. To use it, enable the plugin in Tools &gt; Plugins "
	          "&gt; Manage plugins.</small>").arg(qstr(info.name).toHtmlEscaped(), qstr(plugin).toHtmlEscaped());
}

void show_plugin_resource(QWidget *parent, const Plugin::Resource &info, const String &plugin, const String &version, const QString &folder)
{
	QDialog dialog(parent);
	dialog.setWindowTitle(qstr(info.name));
	dialog.resize(560, 340);
	auto *layout = new QVBoxLayout(&dialog);
	auto *text = new QTextBrowser(&dialog);
	text->setOpenExternalLinks(true);
	QString html;
	if (!info.description.empty())
		html += QStringLiteral("<p>%1</p>").arg(qstr(info.description).toHtmlEscaped());
	html += QStringLiteral("<p><b>%1</b> %2 %3</p>").arg(tr("Plugin:"), qstr(plugin).toHtmlEscaped(), qstr(version).toHtmlEscaped());
	html += QStringLiteral("<p><b>%1</b> %2</p>").arg(tr("License:"),
		info.license.empty() ? tr("not specified") : qstr(info.license).toHtmlEscaped());
	QStringList references;
	for (auto &reference : info.citation)
		references << qstr(reference);
	if (!references.isEmpty())
	{
		html += QStringLiteral("<p><b>%1</b></p>").arg(references.size() == 1 ? tr("Reference to cite:") : tr("References to cite:"));
		for (auto &reference : references)
			html += QStringLiteral("<p>%1</p>").arg(reference.toHtmlEscaped());
	}
	text->setHtml(html);
	layout->addWidget(text);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
	if (!references.isEmpty())
	{
		auto *copy = buttons->addButton(tr("Copy references"), QDialogButtonBox::ActionRole);
		QObject::connect(copy, &QPushButton::clicked, &dialog, [references]() {
			QApplication::clipboard()->setText(references.join(QStringLiteral("\n\n")));
		});
	}
	auto *open = buttons->addButton(tr("Open folder"), QDialogButtonBox::ActionRole);
	open->setToolTip(tr("The folder in which the plugin is installed, with its documentation"));
	QObject::connect(open, &QPushButton::clicked, &dialog, [folder]() {
		QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
	});
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	layout->addWidget(buttons);
	dialog.exec();
}

const PublishedPlugin *download_published_plugin(QWidget *parent, const QString &title, const QString &intro,
                                                 const std::vector<PublishedPlugin> &plugins,
                                                 const std::function<bool(const PublishedResource &)> &installed)
{
	auto *window = MainWindow::instance();
	auto *updater = window ? window->pluginUpdater() : nullptr;
	if (!updater)
		return nullptr;

	QDialog dialog(parent);
	dialog.setWindowTitle(title);
	dialog.resize(520, 300);
	auto *layout = new QVBoxLayout(&dialog);
	auto *label = new QLabel(intro, &dialog);
	label->setWordWrap(true);
	layout->addWidget(label);

	auto *tree = new QTreeWidget(&dialog);
	tree->setHeaderLabels({ tr("Plugin"), tr("License"), tr("Status") });
	for (size_t i = 0; i < plugins.size(); i++)
	{
		auto &resources = plugins[i].resources;
		bool ready = std::all_of(resources.begin(), resources.end(), installed);
		auto *top = new QTreeWidgetItem(tree, { QString::fromUtf8(plugins[i].name), QString(), ready ? tr("Installed") : QString() });
		auto font = top->font(0);
		font.setBold(true);
		top->setFont(0, font);
		// The resources show what the plugin contains: they cannot be selected, since they are installed together.
		for (auto &r : resources)
		{
			auto *item = new QTreeWidgetItem(top, { QString::fromUtf8(r.name), QString::fromUtf8(r.license) });
			item->setFlags(Qt::ItemIsEnabled);
		}
	}
	tree->expandAll();
	tree->header()->setStretchLastSection(false);
	tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	tree->setCurrentItem(tree->topLevelItem(0));
	// Clicking one of its resources selects the plugin.
	QObject::connect(tree, &QTreeWidget::itemClicked, &dialog, [tree](QTreeWidgetItem *item) {
		if (item->parent()) tree->setCurrentItem(item->parent());
	});
	layout->addWidget(tree, 1);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
	auto *install = buttons->addButton(tr("Download"), QDialogButtonBox::AcceptRole);
	layout->addWidget(buttons);
	const PublishedPlugin *chosen = nullptr;
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	QObject::connect(install, &QPushButton::clicked, &dialog, [&]() {
		auto *item = tree->currentItem();
		if (item && item->parent()) item = item->parent(); // reached with the keyboard
		if (!item)
			return;
		auto &plugin = plugins[size_t(tree->indexOfTopLevelItem(item))];
		if (updater->installPublished(QString::fromLatin1(plugin.repository), title, &dialog))
		{
			chosen = &plugin;
			dialog.accept();
		}
	});
	return dialog.exec() == QDialog::Accepted ? chosen : nullptr;
}

} // namespace phonometrica
