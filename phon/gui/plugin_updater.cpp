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
 * Created: 14/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <filesystem>
#include <memory>
#include <QApplication>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFile>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <phon/application/settings.hpp>
#include <phon/gui/output_panel.hpp>
#include <phon/gui/plugin_updater.hpp>
#include <phon/runtime.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/helpers.hpp>
#include <phon/utils/print.hpp>
#include <phon/utils/version.hpp>

namespace phonometrica {

namespace {

QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

String pstr(const QString &s)
{
	auto bytes = s.toUtf8();
	return String(bytes.constData(), bytes.size());
}

std::optional<utils::VersionNumber> version_of(const QString &s)
{
	auto bytes = s.toUtf8();
	return utils::parse_version(std::string_view(bytes.constData(), (size_t) bytes.size()));
}

std::optional<utils::VersionNumber> version_of(const String &s)
{
	return utils::parse_version(std::string_view(s.data(), (size_t) s.size()));
}

// An environment variable that replaces a GitHub address, for the tests (a local server); `fallback` otherwise.
QString base_address(const char *variable, const char *fallback)
{
	auto value = qEnvironmentVariable(variable);
	if (value.isEmpty()) value = QString::fromLatin1(fallback);
	while (value.endsWith(QLatin1Char('/'))) value.chop(1);
	return value;
}

bool smoke_mode()
{
	return std::getenv("PHON_GUI_SMOKE") != nullptr;
}

constexpr int max_manifests = 5;        // older versions tried when the newest needs a newer Phonometrica
constexpr qint64 check_interval = 86400; // seconds between two background checks of a plugin

} // namespace

QString PluginUpdater::Repository::url() const
{
	return QStringLiteral("https://github.com/%1/%2").arg(owner, name);
}

std::optional<PluginUpdater::Repository> PluginUpdater::parseRepository(const QString &text)
{
	static const QRegularExpression full(
		QStringLiteral(R"(^(?:https?://)?(?:www\.)?github\.com/([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+?)(?:\.git)?(?:/.*)?$)"));
	static const QRegularExpression bare(QStringLiteral(R"(^([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+?)(?:\.git)?$)"));
	auto s = text.trimmed();
	auto m = full.match(s);
	if (!m.hasMatch()) m = bare.match(s);
	if (!m.hasMatch()) return std::nullopt;
	return Repository{m.captured(1), m.captured(2)};
}

PluginUpdater::PluginUpdater(Runtime &rt, PluginManager &manager, String user_plugin_dir, QWidget *window) :
	QObject(window), runtime(rt), m_manager(manager), m_installer(rt, std::move(user_plugin_dir)), m_window(window),
	m_network(new QNetworkAccessManager(this))
{

}

// ---------------------------------------------------------
//  Network
// ---------------------------------------------------------

QUrl PluginUpdater::apiUrl(const QString &path) const
{
	return QUrl(base_address("PHON_GITHUB_API", "https://api.github.com") + path);
}

QUrl PluginUpdater::rawUrl(const Repository &repo, const QString &tag, const QString &file) const
{
	return QUrl(QStringLiteral("%1/%2/%3/%4/%5").arg(base_address("PHON_GITHUB_RAW", "https://raw.githubusercontent.com"),
		repo.owner, repo.name, tag, file));
}

QUrl PluginUpdater::archiveUrl(const Repository &repo, const QString &tag) const
{
	return QUrl(QStringLiteral("%1/%2/%3/archive/refs/tags/%4.zip").arg(base_address("PHON_GITHUB_WEB", "https://github.com"),
		repo.owner, repo.name, tag));
}

void PluginUpdater::get(const QUrl &url, std::function<void(Response)> done)
{
	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::UserAgentHeader,
	                  QStringLiteral("Phonometrica/") + QString::fromStdString(utils::get_version()));
	request.setRawHeader("Accept", "application/vnd.github+json");
	request.setTransferTimeout(30000);
	auto *reply = m_network->get(request);
	connect(reply, &QNetworkReply::finished, this, [reply, done]() {
		Response r;
		r.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		r.body = reply->readAll();
		if (reply->error() != QNetworkReply::NoError && r.status == 0)
			r.error = reply->errorString();
		reply->deleteLater();
		done(std::move(r));
	});
}

// The state shared between a waiting function and the callback of the request it waits for. If the wait is cancelled,
// the function returns before the callback runs: the callback then finds `loop` null and only fills a result that
// nobody reads.
template<class T>
struct Wait
{
	QEventLoop *loop = nullptr;
	T result{};
	bool finished = false;

	void finish(T value)
	{
		result = std::move(value);
		finished = true;
		if (loop) loop->quit();
	}
};

// Spin a local event loop until `wait` is finished or the busy dialog is cancelled. Returns false if cancelled.
template<class T>
static bool wait_for(const std::shared_ptr<Wait<T>> &wait, const QString &label, QWidget *window)
{
	if (wait->finished)
		return true;
	QEventLoop loop;
	wait->loop = &loop;
	std::unique_ptr<QProgressDialog> progress;
	if (!smoke_mode())
	{
		progress = std::make_unique<QProgressDialog>(label, QObject::tr("Cancel"), 0, 0, window);
		progress->setWindowModality(Qt::WindowModal);
		progress->setMinimumDuration(500);
		QObject::connect(progress.get(), &QProgressDialog::canceled, &loop, &QEventLoop::quit);
	}
	loop.exec();
	wait->loop = nullptr;
	return wait->finished;
}

PluginUpdater::Response PluginUpdater::getAndWait(const QUrl &url, const QString &label)
{
	auto wait = std::make_shared<Wait<Response>>();
	get(url, [wait](Response r) { wait->finish(std::move(r)); });
	if (!wait_for(wait, label, m_window))
	{
		Response cancelled;
		cancelled.error = tr("Canceled");
		return cancelled;
	}
	return wait->result;
}

// ---------------------------------------------------------
//  Finding versions
// ---------------------------------------------------------

void PluginUpdater::findUpdate(Update base, const String &skip, std::function<void(std::optional<Update>, QString)> done)
{
	auto repo = base.repo;
	auto installed = version_of(base.installed);
	auto skipped = version_of(skip);

	get(apiUrl(QStringLiteral("/repos/%1/%2/tags?per_page=100").arg(repo.owner, repo.name)),
	    [this, base, repo, installed, skipped, done](Response r) mutable {
		if (r.status == 404)
		{
			done(std::nullopt, tr("Repository %1/%2 was not found on GitHub.").arg(repo.owner, repo.name));
			return;
		}
		if (r.status != 200)
		{
			auto why = r.error.isEmpty() ? tr("HTTP status %1").arg(r.status) : r.error;
			if (r.status == 403) why = tr("GitHub refused the request (too many requests: try again in an hour)");
			done(std::nullopt, tr("Could not read the versions of %1/%2: %3").arg(repo.owner, repo.name, why));
			return;
		}

		// Tags that are version numbers, newer than the installed version, newest first. Others (pre-releases such as
		// v1.0-beta, or names) are ignored.
		struct Tag { QString name; utils::VersionNumber version; };
		auto tags = std::make_shared<std::vector<Tag>>();
		for (auto value : QJsonDocument::fromJson(r.body).array())
		{
			auto name = value.toObject().value(QStringLiteral("name")).toString();
			auto v = version_of(name);
			if (!v) continue;
			if (installed && !(*v > *installed)) continue;
			if (skipped && *v == *skipped) continue;
			tags->push_back({name, *v});
		}
		std::sort(tags->begin(), tags->end(), [](const Tag &a, const Tag &b) { return a.version > b.version; });

		if (tags->empty())
		{
			done(std::nullopt, base.installed.empty()
				? tr("Repository %1/%2 has no version tag (such as v1.0).").arg(repo.owner, repo.name) : QString());
			return;
		}

		// Read the manifest of each candidate, newest first, until one works with this Phonometrica. Nothing is
		// downloaded or run: description.phon is read as data.
		// The first version found to need a newer Phonometrica, shared by the attempts.
		auto newer_note = std::make_shared<QString>();
		auto attempt = std::make_shared<std::function<void(size_t)>>();
		*attempt = [this, base, repo, tags, done, attempt, newer_note](size_t i) mutable {
			if (i >= tags->size() || i >= (size_t) max_manifests)
			{
				done(std::nullopt, *newer_note);
				*attempt = nullptr; // break the reference cycle
				return;
			}
			auto tag = (*tags)[i].name;
			get(rawUrl(repo, tag, QStringLiteral("description.phon")),
			    [this, base, repo, tag, i, done, attempt, newer_note](Response r) mutable {
				Plugin::Manifest manifest;
				QString problem;
				if (r.status != 200)
				{
					problem = tr("no description.phon in version %1").arg(tag);
				}
				else
				{
					try
					{
						manifest = Plugin::read_manifest_text(runtime, String(r.body.constData(), r.body.size()), pstr(repo.name));
						auto msg = Plugin::check_requirement(manifest);
						if (!msg.empty())
						{
							if (newer_note->isEmpty()) *newer_note = qstr(msg);
							problem = qstr(msg);
						}
					}
					catch (std::exception &e)
					{
						problem = tr("version %1: %2").arg(tag, QString::fromUtf8(e.what()));
					}
				}
				if (!problem.isEmpty())
				{
					(*attempt)(i + 1);
					return;
				}

				Update update = base;
				update.newer_note = *newer_note;
				update.tag = tag;
				update.manifest = std::move(manifest);
				if (update.name.empty()) update.name = update.manifest.name;
				// The notes of the GitHub release for this tag, if there is one.
				get(apiUrl(QStringLiteral("/repos/%1/%2/releases/tags/%3").arg(repo.owner, repo.name, tag)),
				    [update, done, attempt](Response r) mutable {
					if (r.status == 200)
						update.notes = QJsonDocument::fromJson(r.body).object().value(QStringLiteral("body")).toString();
					done(std::move(update), QString());
					*attempt = nullptr;
				});
			});
		};
		(*attempt)(0);
	});
}

std::optional<PluginUpdater::Update> PluginUpdater::findUpdateAndWait(Update base, QString &error)
{
	using Result = std::pair<std::optional<Update>, QString>;
	auto wait = std::make_shared<Wait<Result>>();
	findUpdate(std::move(base), String(), [wait](std::optional<Update> u, QString msg) {
		wait->finish({std::move(u), std::move(msg)});
	});
	if (!wait_for(wait, tr("Looking for versions on GitHub..."), m_window))
	{
		error = tr("Canceled");
		return std::nullopt;
	}
	error = wait->result.second;
	return wait->result.first;
}

// ---------------------------------------------------------
//  Installing
// ---------------------------------------------------------

void PluginUpdater::installFromGitHub()
{
	bool ok = false;
	auto address = QInputDialog::getText(m_window, tr("Install plugin from GitHub"),
		tr("Address of the plugin's GitHub repository (e.g. https://github.com/jeychenne/PFC):"),
		QLineEdit::Normal, QString(), &ok);
	if (ok && !address.trimmed().isEmpty())
		installFromGitHub(address);
}

void PluginUpdater::installFromGitHub(const QString &address)
{
	auto title = tr("Install plugin from GitHub");
	auto repo = parseRepository(address);
	if (!repo)
	{
		fail(title, tr("\"%1\" is not the address of a GitHub repository.").arg(address));
		return;
	}

	Update base;
	base.repo = *repo;
	QString error;
	auto update = findUpdateAndWait(base, error);
	if (!update)
	{
		fail(title, error.isEmpty() ? tr("No version of %1/%2 works with this version of Phonometrica.").arg(repo->owner, repo->name)
		                            : error);
		return;
	}

	auto &m = update->manifest;
	auto text = tr("Install %1 %2 from %3?").arg(qstr(m.name), qstr(m.version), repo->url());
	if (!m.description.empty())
		text += QStringLiteral("\n\n") + qstr(m.description);
	text += replacementNote(m.id);
	if (!update->newer_note.isEmpty())
		text += QStringLiteral("\n\n") + tr("A newer version exists, but it cannot be used: %1").arg(update->newer_note);
	text += QStringLiteral("\n\n") + tr("A plugin runs scripts on your computer: install plugins from people you trust.");
	if (!confirm(title, text, update->notes))
		return;

	if (!apply(*update))
		return;
	if (auto *plugin = m_manager.find(m.id))
		inform(title, tr("%1 %2 has been installed.").arg(qstr(plugin->label()), qstr(plugin->version())));
}

bool PluginUpdater::installPublished(const QString &address, const QString &title, QWidget *parent)
{
	// The busy dialogs and the messages belong to the dialog that asks, not to the main window behind it.
	struct Guard
	{
		QWidget *&window;
		QWidget *previous;
		~Guard() { window = previous; }
	} guard{m_window, m_window};
	m_window = parent;

	auto repo = parseRepository(address);
	if (!repo)
	{
		fail(title, tr("\"%1\" is not the address of a GitHub repository.").arg(address));
		return false;
	}

	Update base;
	base.repo = *repo;
	for (auto &p : m_manager.plugins())
	{
		auto other = repositoryOf(*p);
		if (other && other->url().compare(repo->url(), Qt::CaseInsensitive) == 0)
		{
			base.id = p->id();
			base.name = p->label();
			base.installed = p->version();
		}
	}
	QString error;
	auto update = findUpdateAndWait(base, error);
	if (!update)
	{
		if (!error.isEmpty())
		{
			fail(title, error);
			return false;
		}
		if (base.installed.empty())
		{
			fail(title, tr("No version of %1/%2 works with this version of Phonometrica.").arg(repo->owner, repo->name));
			return false;
		}
		return true; // installed already, and there is nothing newer
	}
	return apply(*update);
}

bool PluginUpdater::installFromZip(const QString &path, bool confirmed)
{
	auto title = tr("Install plugin");
	PluginInstaller::Staged staged;
	try
	{
		staged = m_installer.stage(pstr(path));
	}
	catch (std::exception &e)
	{
		fail(title, QString::fromUtf8(e.what()));
		return false;
	}

	auto &m = staged.manifest;
	Plugin *existing = nullptr;
	for (auto &p : m_manager.plugins())
		if (Plugin::same_id(p->id(), m.id)) existing = p.get();

	auto text = tr("Install %1 %2?").arg(qstr(m.name), qstr(m.version));
	if (!m.description.empty())
		text += QStringLiteral("\n\n") + qstr(m.description);
	text += replacementNote(m.id);
	text += QStringLiteral("\n\n") + tr("A plugin runs scripts on your computer: install plugins from people you trust.");
	if (!confirmed && !confirm(title, text))
	{
		m_installer.discard(staged);
		return false;
	}

	auto *plugin = installStaged(std::move(staged), existing, QString());
	if (!plugin)
		return false;
	inform(title, tr("%1 %2 has been installed.").arg(qstr(plugin->label()), qstr(plugin->version())));
	return true;
}

bool PluginUpdater::apply(const Update &update)
{
	auto title = tr("Install plugin");
	auto response = getAndWait(archiveUrl(update.repo, update.tag),
		tr("Downloading %1 %2...").arg(qstr(update.manifest.name), update.tag));
	if (response.status != 200)
	{
		auto why = response.error.isEmpty() ? tr("HTTP status %1").arg(response.status) : response.error;
		fail(title, tr("Could not download %1 %2: %3").arg(qstr(update.manifest.name), update.tag, why));
		return false;
	}

	// A folder of its own, which is deleted with its content on return: another copy of the application may be installing
	// the same version.
	QTemporaryDir folder;
	auto zip = filesystem::join(pstr(folder.path()), utils::format("%-%.zip", update.manifest.id, pstr(update.tag)));
	{
		QFile file(qstr(zip));
		if (!file.open(QIODevice::WriteOnly) || file.write(response.body) != response.body.size())
		{
			fail(title, tr("Could not write the downloaded archive to %1").arg(qstr(zip)));
			return false;
		}
	}

	PluginInstaller::Staged staged;
	try
	{
		staged = m_installer.stage(zip, pstr(update.repo.name));
	}
	catch (std::exception &e)
	{
		fail(title, QString::fromUtf8(e.what()));
		return false;
	}

	// The tag and the version in description.phon should agree.
	auto tag_version = version_of(update.tag);
	auto manifest_version = version_of(staged.manifest.version);
	if (!manifest_version || !tag_version || !(*tag_version == *manifest_version))
	{
		note(tr("Warning: %1 is tagged %2 on GitHub, but its description.phon gives version \"%3\".")
			.arg(qstr(staged.manifest.name), update.tag, qstr(staged.manifest.version)));
	}

	if (!update.id.empty() && !Plugin::same_id(staged.manifest.id, update.id))
	{
		m_installer.discard(staged);
		fail(title, tr("Version %1 of %2 has a different id (\"%3\" instead of \"%4\"): it was not installed.")
			.arg(update.tag, qstr(update.name), qstr(staged.manifest.id), qstr(update.id)));
		return false;
	}

	Plugin *existing = nullptr;
	for (auto &p : m_manager.plugins())
		if (Plugin::same_id(p->id(), staged.manifest.id)) existing = p.get();

	return installStaged(std::move(staged), existing, update.repo.url()) != nullptr;
}

QString PluginUpdater::replacementNote(const String &id) const
{
	for (auto &p : m_manager.plugins())
	{
		if (Plugin::same_id(p->id(), id))
			return QStringLiteral("\n\n") + tr("This replaces the installed version %1 (%2).").arg(qstr(p->version()), qstr(p->path()));
	}
	if (auto folder = m_installer.find_unloaded(m_manager, id); !folder.empty())
	{
		if (PluginManager::is_disabled(id) || PluginManager::is_ignored(folder))
			return QStringLiteral("\n\n") + tr("This replaces the plugin in the folder %1, which is disabled, and enables it.").arg(qstr(folder));
		return QStringLiteral("\n\n") + tr("This replaces the plugin in the folder %1, which is not loaded.").arg(qstr(folder));
	}
	return QString();
}

Plugin *PluginUpdater::installStaged(PluginInstaller::Staged staged, Plugin *existing, const QString &source)
{
	auto title = tr("Install plugin");
	auto id = staged.manifest.id;
	auto name = staged.manifest.name;
	String existing_path = existing ? existing->path() : String();
	// A user plugin is replaced (and backed up); a system plugin is left in place, and the user's copy takes precedence
	// over it from now on.
	String replace = existing && m_installer.is_user_plugin(existing_path) ? existing_path : String();

	// A user plugin that is not loaded is replaced in the same way (the loaded one, if any, is then a system plugin).
	if (replace.empty())
		replace = m_installer.find_unloaded(m_manager, id);
	// If the installation fails, a disabled plugin stays so; otherwise, load() enables it.
	const bool disabled = PluginManager::is_disabled(id) || (!replace.empty() && PluginManager::is_ignored(replace));

	if (existing)
		m_manager.unload(existing);

	String installed;
	try
	{
		installed = m_installer.commit(staged, replace);
	}
	catch (std::exception &e)
	{
		m_installer.discard(staged);
		if (!replace.empty() && !filesystem::exists(replace))
			m_installer.restore_backup(id, String(), replace);
		if (!existing_path.empty())
		{
			try { m_manager.load(existing_path); } catch (...) { }
		}
		fail(title, tr("Could not install %1: %2").arg(qstr(name), QString::fromUtf8(e.what())));
		return nullptr;
	}

	try
	{
		auto *plugin = m_manager.load(installed);
		if (!source.isEmpty() && plugin->manifest().repository.empty())
			setState(id, "source", Variant::make(pstr(source)));
		setState(id, "skip_version", Variant());
		note(tr("Installed %1 %2 in %3").arg(qstr(plugin->label()), qstr(plugin->version()), qstr(installed)));
		return plugin;
	}
	catch (std::exception &e)
	{
		auto msg = tr("%1 could not be loaded: %2").arg(qstr(name), QString::fromUtf8(e.what()));
		if (!replace.empty() && m_installer.restore_backup(id, installed, replace))
		{
			try
			{
				if (!disabled)
					m_manager.load(replace);
				msg += QStringLiteral("\n\n") + tr("The previous version was put back.");
			}
			catch (std::exception &e2)
			{
				msg += QStringLiteral("\n\n") + tr("The previous version was put back, but it could not be loaded either: %1")
					.arg(QString::fromUtf8(e2.what()));
				// The system plugin that was in use instead of it.
				if (!existing_path.empty() && existing_path != replace)
				{
					try { m_manager.load(existing_path); } catch (...) { }
				}
			}
		}
		else
		{
			std::error_code ec;
			std::filesystem::remove_all(std::filesystem::path(std::u8string(
				reinterpret_cast<const char8_t *>(installed.data()), (size_t) installed.size())), ec);
			if (!existing_path.empty())
			{
				try { m_manager.load(existing_path); } catch (...) { }
			}
		}
		fail(title, msg);
		return nullptr;
	}
}

// ---------------------------------------------------------
//  Updates
// ---------------------------------------------------------

std::optional<PluginUpdater::Repository> PluginUpdater::repositoryOf(const Plugin &plugin) const
{
	auto &repo = plugin.manifest().repository;
	if (!repo.empty())
		return parseRepository(qstr(repo));
	auto source = state(plugin.id(), "source");
	if (source.is<String>())
		return parseRepository(qstr(source.to<String>()));
	return std::nullopt;
}

void PluginUpdater::checkForUpdates(bool interactive)
{
	auto title = tr("Check for plugin updates");
	if (m_checking)
		return;

	struct Pending
	{
		int remaining = 0;
		QStringList errors;
		bool finished = false;
		QEventLoop *loop = nullptr; // set while an interactive check waits (see Wait)
	};
	auto pending = std::make_shared<Pending>();
	std::vector<std::pair<Update, String>> checks; // (base, version to skip)
	auto now = QDateTime::currentSecsSinceEpoch();

	for (auto &p : m_manager.plugins())
	{
		// System plugins come with Phonometrica and are updated with it.
		if (!m_installer.is_user_plugin(p->path()))
			continue;
		auto repo = repositoryOf(*p);
		if (!repo)
			continue;
		if (!interactive)
		{
			auto last = state(p->id(), "last_check");
			if (last.is<double>() && now - (qint64) last.to<double>() < check_interval)
				continue;
		}
		Update base;
		base.id = p->id();
		base.name = p->label();
		base.installed = p->version();
		base.repo = *repo;
		auto skip = state(p->id(), "skip_version");
		checks.push_back({base, skip.is<String>() ? skip.to<String>() : String()});
	}

	if (checks.empty())
	{
		if (interactive)
			inform(title, tr("None of the installed plugins has a GitHub repository to check."));
		return;
	}

	m_checking = true;
	m_pending.clear();
	pending->remaining = (int) checks.size();

	for (auto &[base, skip] : checks)
	{
		setState(base.id, "last_check", Variant::from_double((double) now));
		findUpdate(base, skip, [this, pending, interactive](std::optional<Update> u, QString error) {
			if (u)
			{
				m_pending.push_back(std::move(*u));
			}
			else if (!error.isEmpty())
			{
				pending->errors << error;
			}
			if (--pending->remaining > 0)
				return;

			m_checking = false;
			pending->finished = true;
			dropUnloaded(); // a plugin may have been disabled in the meantime
			for (auto &e : pending->errors)
				note(e);
			if (interactive)
			{
				if (pending->loop) pending->loop->quit();
				return;
			}
			if (!m_pending.empty())
			{
				QStringList names;
				for (auto &up : m_pending)
					names << QStringLiteral("%1 %2").arg(qstr(up.name), qstr(up.manifest.version));
				note(tr("Plugin updates available: %1").arg(names.join(QStringLiteral(", "))));
				emit updatesAvailable((int) m_pending.size());
			}
		});
	}

	if (!interactive)
		return;

	if (!pending->finished)
	{
		QEventLoop loop;
		pending->loop = &loop;
		std::unique_ptr<QProgressDialog> progress;
		if (!smoke_mode())
		{
			progress = std::make_unique<QProgressDialog>(tr("Looking for plugin updates on GitHub..."), tr("Cancel"), 0, 0,
			                                             m_window);
			progress->setWindowModality(Qt::WindowModal);
			progress->setMinimumDuration(500);
			connect(progress.get(), &QProgressDialog::canceled, &loop, &QEventLoop::quit);
		}
		loop.exec();
		pending->loop = nullptr;
		// Cancelled: the requests finish in the background and only fill m_pending (offered at the next showUpdates).
		if (!pending->finished)
			return;
	}

	if (m_pending.empty())
	{
		auto text = tr("All plugins are up to date.");
		if (!pending->errors.isEmpty())
			text = tr("No update was found.") + QStringLiteral("\n\n") + pending->errors.join(QStringLiteral("\n"));
		inform(title, text);
		emit updatesAvailable(0);
		return;
	}
	showUpdates();
}

void PluginUpdater::dropUnloaded()
{
	std::erase_if(m_pending, [this](const Update &u) {
		return std::none_of(m_manager.plugins().begin(), m_manager.plugins().end(), [&](auto &p) { return Plugin::same_id(p->id(), u.id); });
	});
}

void PluginUpdater::refreshPending()
{
	// During a check, the list is not complete.
	if (m_checking || m_pending.empty())
		return;
	dropUnloaded();
	emit updatesAvailable((int) m_pending.size());
}

void PluginUpdater::showUpdates()
{
	if (m_pending.empty())
		return;

	auto title = tr("Plugin updates");
	std::vector<Update> chosen;
	std::vector<Update> skipped;

	if (smoke_mode())
	{
		// Offscreen tests: apply every update.
		chosen = m_pending;
	}
	else
	{
		QDialog dialog(m_window);
		dialog.setWindowTitle(title);
		dialog.resize(640, 420);
		auto *layout = new QVBoxLayout(&dialog);
		layout->addWidget(new QLabel(tr("New versions of these plugins are available. Check the ones to update:")));

		auto *tree = new QTreeWidget;
		tree->setColumnCount(3);
		tree->setHeaderLabels({ tr("Plugin"), tr("Installed"), tr("Available") });
		tree->setRootIsDecorated(false);
		for (size_t i = 0; i < m_pending.size(); i++)
		{
			auto &u = m_pending[i];
			auto *item = new QTreeWidgetItem(tree, { qstr(u.name), qstr(u.installed), qstr(u.manifest.version) });
			item->setCheckState(0, Qt::Checked);
			item->setData(0, Qt::UserRole, (int) i);
		}
		tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
		layout->addWidget(tree);

		auto *notes = new QTextBrowser;
		notes->setOpenExternalLinks(true);
		layout->addWidget(notes, 1);
		auto show_notes = [this, tree, notes]() {
			auto *item = tree->currentItem();
			if (!item) { notes->clear(); return; }
			auto &u = m_pending[item->data(0, Qt::UserRole).toInt()];
			QString text = u.notes.isEmpty() ? tr("No release notes.") : u.notes;
			if (!u.newer_note.isEmpty())
				text += QStringLiteral("\n\n*") + u.newer_note + QStringLiteral("*");
			notes->setMarkdown(text);
		};
		connect(tree, &QTreeWidget::currentItemChanged, &dialog, show_notes);
		tree->setCurrentItem(tree->topLevelItem(0));

		auto *buttons = new QDialogButtonBox;
		auto *update_button = buttons->addButton(tr("Update"), QDialogButtonBox::AcceptRole);
		auto *skip_button = buttons->addButton(tr("Skip these versions"), QDialogButtonBox::ActionRole);
		buttons->addButton(tr("Later"), QDialogButtonBox::RejectRole);
		layout->addWidget(buttons);

		enum { Later, Update, Skip } choice = Later;
		connect(update_button, &QPushButton::clicked, &dialog, [&]() { choice = Update; dialog.accept(); });
		connect(skip_button, &QPushButton::clicked, &dialog, [&]() { choice = Skip; dialog.accept(); });
		connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
		dialog.exec();

		if (choice == Later)
			return;
		for (int i = 0; i < tree->topLevelItemCount(); i++)
		{
			auto *item = tree->topLevelItem(i);
			if (item->checkState(0) != Qt::Checked) continue;
			auto &u = m_pending[item->data(0, Qt::UserRole).toInt()];
			(choice == Update ? chosen : skipped).push_back(u);
		}
	}

	for (auto &u : skipped)
		setState(u.id, "skip_version", Variant::make(u.manifest.version));

	QStringList done;
	for (auto &u : chosen)
	{
		if (apply(u))
			done << QStringLiteral("%1 %2").arg(qstr(u.name), qstr(u.manifest.version));
	}

	// What was neither applied nor skipped is offered again at the next check.
	m_pending.clear();
	emit updatesAvailable(0);
	if (!done.isEmpty())
		inform(title, tr("Updated: %1").arg(done.join(QStringLiteral(", "))));
}

void PluginUpdater::forget(const String &id)
{
	Settings::remove_value("plugins", id.to_lower());
	m_installer.remove_backup(id);
}

Variant PluginUpdater::state(const String &id, const char *key) const
{
	auto v = Settings::get_value("plugins", id.to_lower());
	if (!v.is<Table>())
		return Variant();
	return v.to<Table>().get(Variant::make(String(key)));
}

void PluginUpdater::setState(const String &id, const char *key, Variant value)
{
	auto v = Settings::get_value("plugins", id.to_lower());
	Table table = v.is<Table>() ? v.to<Table>() : Table();
	table.set(Variant::make(String(key)), std::move(value));
	Settings::set_value("plugins", id.to_lower(), Variant::make(table));
}

// ---------------------------------------------------------
//  Messages
// ---------------------------------------------------------

bool PluginUpdater::confirm(const QString &title, const QString &text, const QString &details)
{
	if (smoke_mode())
	{
		std::fprintf(stderr, "[plugin] %s: %s\n", title.toUtf8().constData(), text.toUtf8().constData());
		return true;
	}
	QMessageBox box(QMessageBox::Question, title, text, QMessageBox::Yes | QMessageBox::No, m_window);
	if (!details.isEmpty())
		box.setDetailedText(details);
	return box.exec() == QMessageBox::Yes;
}

void PluginUpdater::inform(const QString &title, const QString &text)
{
	if (smoke_mode())
	{
		std::fprintf(stderr, "[plugin] %s: %s\n", title.toUtf8().constData(), text.toUtf8().constData());
		return;
	}
	QMessageBox::information(m_window, title, text);
}

void PluginUpdater::fail(const QString &title, const QString &text)
{
	note(text);
	if (smoke_mode())
	{
		std::fprintf(stderr, "[plugin error] %s: %s\n", title.toUtf8().constData(), text.toUtf8().constData());
		return;
	}
	QMessageBox::critical(m_window, title, text);
}

void PluginUpdater::note(const QString &text)
{
	if (auto *panel = OutputPanel::instance())
		panel->appendText(text + QLatin1Char('\n'));
	if (smoke_mode())
		std::fprintf(stderr, "[plugin] %s\n", text.toUtf8().constData());
}

} // namespace phonometrica
