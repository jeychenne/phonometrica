// Phonometrica — in-app help dispatcher.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Resolves the location of the bundled Sphinx HTML documentation at runtime and hands the URL off to the system's
// default browser via QDesktopServices. The HTML is shipped on disk alongside the executable (Windows / build dir), in
// Contents/Resources/docs (macOS .app bundle) or in <prefix>/share/phonometrica/docs (Linux install).
//
// Public API is unchanged from the previous QTextBrowser-based version:
// call HelpBrowser::showPage("sound") from anywhere. Empty anchor opens
// the index page.

#ifndef PHONOMETRICA_HELP_BROWSER_HPP
#define PHONOMETRICA_HELP_BROWSER_HPP

#include <QString>

class QWidget;

namespace phonometrica {

class HelpBrowser
{
public:

	// Open the help page identified by `anchor` in the user's default browser.
	// `anchor` is a Sphinx page name relative to the doc root, without extension.
	// Examples: "sound", "scripting/index", "intro/install".
	// A section of a page can be given after '#', e.g. "speech/pauses#fill-intervals" (the id of a
	// Sphinx label or section title).
	// An empty anchor opens the top-level index page.
	// `parent` is used only as the parent of the warning dialog shown when the
	// documentation cannot be located on disk.
	static void showPage(const QString &anchor = {}, QWidget *parent = nullptr);

private:

	// Resolve the absolute path of the docs root directory by trying a small set
	// of platform-specific candidates relative to applicationDirPath(). Returns
	// an empty string if no candidate is a readable directory.
	static QString resolveDocsRoot();
};

} // namespace phonometrica

#endif // PHONOMETRICA_HELP_BROWSER_HPP
