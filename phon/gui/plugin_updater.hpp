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
 * Created: 14/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: install plugins from GitHub or from a ZIP archive, and check installed plugins for new versions. A         *
 *          plugin's versions are the tags of its GitHub repository that are version numbers (v0.5, 1.2.0); a GitHub   *
 *          release for a tag gives its notes.                                                                         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PLUGIN_UPDATER_HPP
#define PHONOMETRICA_PLUGIN_UPDATER_HPP

#include <functional>
#include <optional>
#include <vector>
#include <QObject>
#include <QString>
#include <QUrl>
#include <phon/application/plugin_installer.hpp>
#include <phon/application/plugin_manager.hpp>

class QNetworkAccessManager;
class QWidget;

namespace phonometrica {

class PluginUpdater final : public QObject
{
	Q_OBJECT

public:

	// A GitHub repository, as owner/name.
	struct Repository
	{
		QString owner, name;

		// https://github.com/<owner>/<name>
		QString url() const;
	};

	// Accepts https://github.com/owner/repo (with or without .git, or followed by a path such as the address of a
	// release archive), github.com/owner/repo, and owner/repo.
	static std::optional<Repository> parseRepository(const QString &text);

	// A version a plugin can be updated to (or installed at).
	struct Update
	{
		String id;            // the installed plugin's id (empty for an installation)
		String name;          // the plugin's name
		String installed;     // the installed version (may be empty)
		Repository repo;
		QString tag;          // the tag of the new version
		Plugin::Manifest manifest; // its description.phon, read from the repository
		QString notes;        // the notes of the GitHub release for the tag (Markdown), if any
		QString newer_note;   // set if a newer version needs a newer Phonometrica ("PFC 0.7 needs Phonometrica 1.2")
	};

	PluginUpdater(Runtime &rt, PluginManager &manager, String user_plugin_dir, QWidget *window);

	// Tools > Plugins > Install plugin from GitHub...: ask for the repository's address, then install.
	void installFromGitHub();

	// Install the newest version of the plugin in repository `address` that works with this Phonometrica.
	void installFromGitHub(const QString &address);

	// Install the plugin in the ZIP archive `path`. The user is asked to confirm, unless `confirmed` is true. Returns true
	// if the plugin was installed.
	bool installFromZip(const QString &path, bool confirmed = false);

	// Install the plugin in repository `address`, or update it if it is installed, without asking for confirmation: the user
	// has just chosen it in `parent`, a dialog, which also shows the messages, with the title `title`. Returns true if the
	// plugin is installed and up to date afterwards.
	bool installPublished(const QString &address, const QString &title, QWidget *parent);

	// Look for new versions of the installed plugins that have a GitHub repository. In the background (startup), each
	// plugin is checked at most once a day, and updatesAvailable() is emitted if there are any. Interactively
	// (Tools > Plugins > Check for plugin updates), every plugin is checked and the result is shown.
	void checkForUpdates(bool interactive);

	// Show the updates found by the last check, and apply the ones the user chooses.
	void showUpdates();

	const std::vector<Update> &pendingUpdates() const { return m_pending; }

	// Leave out the updates of the plugins that are not loaded any more (disabled or uninstalled since the check).
	void refreshPending();

	// Forget what is stored about plugin `id`, and delete the backup of its previous version (after it was uninstalled).
	void forget(const String &id);

	PluginInstaller &installer() { return m_installer; }

	Runtime &session() const { return runtime; }

signals:

	// The background check found updates (see showUpdates).
	void updatesAvailable(int count);

private:

	struct Response
	{
		int status = 0;      // HTTP status, 0 if the request failed
		QByteArray body;
		QString error;       // network error, if any
	};

	// Asynchronous GET.
	void get(const QUrl &url, std::function<void(Response)> done);

	// GET and wait, showing a busy dialog with `label` (the request is cancelled with the dialog).
	Response getAndWait(const QUrl &url, const QString &label);

	// Find the newest version of `repo` that is newer than `installed` (empty: any), is not `skip`, and works with this
	// Phonometrica. `done` receives the update, or nullopt and an error message (empty if there is simply nothing
	// newer).
	void findUpdate(Update base, const String &skip, std::function<void(std::optional<Update>, QString)> done);

	// Run findUpdate and wait for it, with a busy dialog.
	std::optional<Update> findUpdateAndWait(Update base, QString &error);

	// Download the archive of `update` and install it, replacing the installed plugin with the same id if there is one.
	// Returns true on success; errors are reported.
	bool apply(const Update &update);

	void dropUnloaded();

	// Install the plugin in a staged archive, replacing `existing` (may be null). `source` is the repository address
	// to remember for updates, if the manifest has none. Returns the loaded plugin, or null (errors are reported).
	// A user plugin with the same id that is not loaded (disabled, or with an error) is replaced too.
	Plugin *installStaged(PluginInstaller::Staged staged, Plugin *existing, const QString &source);

	// The sentence that tells the user what installing plugin `id` replaces, with a paragraph break before it. Empty if
	// it replaces nothing.
	QString replacementNote(const String &id) const;

	// Repository of an installed plugin: its "repository" key, else the address it was installed from.
	std::optional<Repository> repositoryOf(const Plugin &plugin) const;

	// Per-plugin state in the settings (category "plugins", by id): "source", "skip_version", "last_check".
	Variant state(const String &id, const char *key) const;
	void setState(const String &id, const char *key, Variant value);

	QUrl apiUrl(const QString &path) const;
	QUrl rawUrl(const Repository &repo, const QString &tag, const QString &file) const;
	QUrl archiveUrl(const Repository &repo, const QString &tag) const;

	// Messages. In the offscreen smoke tests (PHON_GUI_SMOKE), they are written on stderr and questions are answered
	// yes.
	bool confirm(const QString &title, const QString &text, const QString &details = QString());
	void inform(const QString &title, const QString &text);
	void fail(const QString &title, const QString &text);
	void note(const QString &text); // output panel

	Runtime &runtime;

	PluginManager &m_manager;

	PluginInstaller m_installer;

	QWidget *m_window;

	QNetworkAccessManager *m_network;

	std::vector<Update> m_pending;

	bool m_checking = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_UPDATER_HPP
