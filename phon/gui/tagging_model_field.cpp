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
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <phon/application/tagger.hpp>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/model_download.hpp>
#include <phon/gui/plugin_resource_dialogs.hpp>
#include <phon/gui/plugin_updater.hpp>
#include <phon/gui/tagging_model_field.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

// The models offered by "Download...". The address, size and checksum of their files are in the descriptions of the
// plugins.
const std::vector<PublishedPlugin> &published_plugins()
{
	static const std::vector<PublishedPlugin> plugins = {
		{ "French tagger", "https://github.com/jeychenne/french-tagger", {
			{ "tagger-french", "French (spoken), 225 MB", "CC BY-SA 4.0" } } },
		{ "English tagger", "https://github.com/jeychenne/english-tagger", {
			{ "tagger-english", "English (spoken), 220 MB", "CC BY-SA 4.0" } } },
	};
	return plugins;
}

constexpr int MAX_RECENT = 5;
const QString RECENT_KEY = QStringLiteral("tag/recent_models");
const QString PATH_KEY = QStringLiteral("tag/model_path"); // also read by Tagger::saved_options()
const QString ID_KEY = QStringLiteral("tag/model_id");     // empty if the model does not come from a plugin

QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

// One way to write a path, to compare two of them.
QString normalized(const QString &path)
{
	return path.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(path));
}

DownloadableModel downloadable(const InstalledModel &model)
{
	auto &info = model.info;
	DownloadableModel m;
	m.name = qstr(info.name);
	m.file_name = qstr(info.file_name);
	m.size = info.size;
	m.sha256 = QByteArray(info.sha256.data(), int(info.sha256.size()));
	m.source_url = qstr(model.repository);

	// PHON_GITHUB_WEB replaces GitHub in the tests, as it does for the plugins (see PluginUpdater).
	auto url = qstr(info.url);
	const auto github = QStringLiteral("https://github.com/");
	if (auto local = qEnvironmentVariable("PHON_GITHUB_WEB"); !local.isEmpty() && url.startsWith(github))
		url = local + QLatin1Char('/') + url.mid(github.size());
	m.url = QUrl(url);

	// The file may be copied without its plugin: say next to it where it comes from and how to use it.
	QStringList notice;
	if (!info.description.empty()) notice << qstr(info.description);
	notice << QStringLiteral("License: %1").arg(info.license.empty() ? QStringLiteral("not specified") : qstr(info.license));
	if (!info.citation.empty())
	{
		QStringList references;
		for (auto &reference : info.citation) references << qstr(reference);
		notice << QStringLiteral("References:\n") + references.join(QLatin1Char('\n'));
	}
	notice << QStringLiteral("Plugin: %1 %2").arg(qstr(model.plugin), qstr(model.plugin_version)).trimmed();
	m.notice = notice.join(QStringLiteral("\n\n"));
	if (info.license == String("CC BY-SA 4.0")) m.licence_resource = QStringLiteral(":/licenses/CC-BY-SA-4.0.txt");
	else if (info.license == String("Apache-2.0")) m.licence_resource = QStringLiteral(":/licenses/Apache-2.0.txt");
	return m;
}

} // namespace

TaggingModelField::TaggingModelField(QWidget *parent) : QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	auto *row = new QHBoxLayout;
	m_combo = new QComboBox(this);
	m_combo->setObjectName(QStringLiteral("taggingModelCombo"));
	m_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_combo->setMinimumContentsLength(20);
	m_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_combo->setPlaceholderText(tr("Choose a model"));
	row->addWidget(m_combo, 1);
	auto *browse_button = new QPushButton(tr("Browse..."), this);
	browse_button->setToolTip(tr("Choose a tagging model file in GGUF format"));
	browse_button->setAutoDefault(false);
	row->addWidget(browse_button);
	if (Tagger::available())
	{
		auto *download_button = new QPushButton(tr("Download..."), this);
		download_button->setToolTip(tr("Install a model made for Phonometrica"));
		download_button->setAutoDefault(false);
		row->addWidget(download_button);
		connect(download_button, &QPushButton::clicked, this, &TaggingModelField::download);
	}
	auto *help = new QToolButton(this);
	help->setIcon(Theme::icon(":/icons/circle-help.svg"));
	help->setToolTip(tr("Help on part-of-speech tagging"));
	help->setAutoRaise(true);
	connect(help, &QToolButton::clicked, this, [this]() { HelpBrowser::showPage(QStringLiteral("speech/tagging"), this); });
	row->addWidget(help);
	layout->addLayout(row);

	m_hint = new QLabel(this);
	m_hint->setTextFormat(Qt::RichText);
	m_hint->setWordWrap(true);
	Theme::setTone(m_hint, TextTone::Hint);
	layout->addWidget(m_hint);
	setFocusProxy(m_combo);

	DialogSettings settings;
	auto path = settings.value(PATH_KEY).toString();
	auto id = settings.value(ID_KEY).toString().toUtf8();
	fill(path);
	// A model of a plugin is remembered by its id: a new version of the plugin may have another file.
	const InstalledModel *chosen = nullptr;
	for (auto &m : m_installed)
		if (!id.isEmpty() && Plugin::same_id(m.info.id, String(id.constData()))) chosen = &m;
	if (!chosen && !id.isEmpty())
	{
		for (auto &m : m_disabled)
		{
			if (!Plugin::same_id(m.info.id, String(id.constData()))) continue;
			fill(qstr(m.path));
			break;
		}
	}
	if (!chosen && (this->path().isEmpty() || !QFileInfo(this->path()).isFile()) && !m_installed.empty())
	{
		chosen = &m_installed.front();
		for (auto &m : m_installed)
			if (is_downloaded(m)) { chosen = &m; break; }
	}
	if (chosen) fill(qstr(chosen->path));

	connect(m_combo, &QComboBox::currentIndexChanged, this, &TaggingModelField::updateHint);
	connect(browse_button, &QPushButton::clicked, this, &TaggingModelField::browse);
	connect(m_hint, &QLabel::linkActivated, this, [this](const QString &link) {
		auto *m = current();
		if (!m) return;
		if (link == QLatin1String("details")) show_plugin_resource(this, m->info, m->plugin, m->plugin_version, qstr(m->plugin_path));
		else if (link == QLatin1String("download")) downloadFile(*m);
	});
}

QString TaggingModelField::path() const
{
	return m_combo->currentData().toString();
}

const InstalledModel *TaggingModelField::current() const
{
	auto chosen = normalized(path());
	for (auto &m : m_installed)
		if (normalized(qstr(m.path)) == chosen) return &m;
	return nullptr;
}

void TaggingModelField::fill(const QString &path)
{
	QSignalBlocker blocker(m_combo);
	m_combo->clear();
	m_installed.clear();
	m_disabled.clear();
	if (auto *window = MainWindow::instance(); window && window->pluginUpdater())
	{
		m_installed = installed_tagging_models(window->pluginUpdater()->session());
		m_disabled = disabled_tagging_models(window->pluginUpdater()->session());
	}

	for (auto &m : m_installed)
	{
		m_combo->addItem(qstr(m.info.name), qstr(m.path));
		m_combo->setItemData(m_combo->count() - 1, qstr(m.info.description), Qt::ToolTipRole);
	}

	auto add_file = [this](const QString &file) {
		for (int i = 0; i < m_combo->count(); i++)
			if (normalized(m_combo->itemData(i).toString()) == normalized(file)) return i;
		auto native = QDir::toNativeSeparators(file);
		m_combo->addItem(QFileInfo(file).fileName(), native);
		m_combo->setItemData(m_combo->count() - 1, native, Qt::ToolTipRole);
		return m_combo->count() - 1;
	};
	// The files of the models are all in the same folder: an enabled plugin may have the same one.
	auto find_disabled = [this](const QString &file) -> const InstalledModel * {
		auto has_file = [file = normalized(file)](const InstalledModel &m) { return normalized(qstr(m.path)) == file; };
		if (std::any_of(m_installed.begin(), m_installed.end(), has_file))
			return nullptr;
		auto it = std::find_if(m_disabled.begin(), m_disabled.end(), has_file);
		return it == m_disabled.end() ? nullptr : &*it;
	};
	for (auto &file : DialogSettings().value(RECENT_KEY).toStringList())
		if (QFileInfo(file).isFile() && !find_disabled(file)) add_file(file);

	// A file that no longer exists is kept, so that the dialog can say so rather than silently use another one.
	m_unavailable = find_disabled(path);
	m_combo->setCurrentIndex(path.isEmpty() || m_unavailable ? -1 : add_file(path));
	updateHint();
}

void TaggingModelField::updateHint()
{
	auto file = path();
	if (auto *m = current())
	{
		auto text = plugin_resource_hint(m->info, m->plugin, m->plugin_version);
		if (!is_downloaded(*m) && Tagger::available())
		{
			text += tr("<br><small>The file of this model is not on your computer yet (%1). "
			           "<a href=\"download\">Download it now</a></small>").arg(ModelDownloadDialog::formatSize(m->info.size));
		}
		m_hint->setText(text);
	}
	else if (file.isEmpty() && m_unavailable)
	{
		m_hint->setText(disabled_resource_hint(m_unavailable->info, m_unavailable->plugin));
	}
	else if (!file.isEmpty() && !QFileInfo(file).isFile())
	{
		m_hint->setText(tr("<small>This file does not exist: %1</small>").arg(file.toHtmlEscaped()));
	}
	else if (file.isEmpty() && Tagger::available())
	{
		m_hint->setText(tr("<small>Click Download... to get a model. It only needs to be downloaded once.</small>"));
	}
	else
	{
		m_hint->clear();
	}
	m_hint->setVisible(!m_hint->text().isEmpty());
}

void TaggingModelField::saveSettings() const
{
	DialogSettings settings;
	auto file = path();
	auto *m = current();
	settings.setValue(PATH_KEY, file);
	settings.setValue(ID_KEY, m ? qstr(m->info.id) : QString());
	if (m || !QFileInfo(file).isFile())
		return;
	auto recent = settings.value(RECENT_KEY).toStringList();
	recent.removeIf([&](const QString &other) { return normalized(other) == normalized(file); });
	recent.prepend(file);
	settings.setValue(RECENT_KEY, recent.mid(0, MAX_RECENT));
}

void TaggingModelField::browse()
{
	auto start = path().isEmpty() || current() ? QDir::homePath() : QFileInfo(path()).absolutePath();
	auto file = QFileDialog::getOpenFileName(this, tr("Select tagging model"), start, tr("GGUF model (*.gguf);;All files (*)"));
	if (!file.isEmpty()) fill(file);
}

bool TaggingModelField::downloadFile(const InstalledModel &model)
{
	bool ok = !ModelDownloadDialog::download(this, downloadable(model)).isEmpty();
	updateHint();
	// Remember it even if the dialog is cancelled.
	if (ok) saveSettings();
	return ok;
}

bool TaggingModelField::ensureFile()
{
	auto file = path();
	if (file.isEmpty())
	{
		QMessageBox::warning(this, window()->windowTitle(), tr("Please choose a tagging model, or click Download... to get one."));
		return false;
	}
	if (auto *m = current(); m && !is_downloaded(*m))
		return downloadFile(*m);
	if (!QFileInfo(file).isFile())
	{
		QMessageBox::warning(this, window()->windowTitle(), tr("The model file does not exist:\n%1\n\n"
		                                                       "Click Download... to get a model, or select another file.").arg(file));
		return false;
	}
	return true;
}

void TaggingModelField::download()
{
	auto *plugin = download_published_plugin(this, tr("Download tagging models"), tr("Choose a plugin. It is installed, then its model is downloaded."),
		published_plugins(), [this](const PublishedResource &r) {
			return std::any_of(m_installed.begin(), m_installed.end(), [&](auto &m) {
				return Plugin::same_id(m.info.id, String(r.id)) && is_downloaded(m);
			});
		});
	if (!plugin)
		return;

	// List the models again. Keep the current one if it belongs to this plugin, otherwise choose the first one, and get
	// its file.
	fill(path());
	const InstalledModel *chosen = nullptr;
	for (auto &r : plugin->resources)
	{
		for (auto &m : m_installed)
		{
			if (Plugin::same_id(m.info.id, String(r.id)) && (!chosen || &m == current())) chosen = &m;
		}
	}
	if (chosen) fill(qstr(chosen->path));
	if (auto *m = current(); m && !is_downloaded(*m))
		downloadFile(*m);
	else if (m)
		saveSettings();
}

} // namespace phonometrica
