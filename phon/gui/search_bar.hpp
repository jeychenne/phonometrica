// Phonometrica — Find/Replace bar for the script editor.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_SEARCH_BAR_HPP
#define PHONOMETRICA_SEARCH_BAR_HPP

#include <QWidget>

class QLineEdit;
class QCheckBox;
class QLabel;
class QComboBox;
class QPushButton;

namespace phonometrica {

class SearchBar : public QWidget
{
	Q_OBJECT

public:

	explicit SearchBar(QWidget *parent = nullptr);

	// The view highlights the matches as the text is typed (searchChanged), shows their number (showMatches), and goes from
	// one to the next with two buttons in place of Find.
	void setLive();

	// The number of matches, and the one that is selected (from 0, or -1).
	void showMatches(int current, int count);

	void showMessage(const QString &text, bool error = false);

	// The text that is looked for at the next setSearch().
	void setSearchText(const QString &text);

	// Show only the search field.
	void setSearch();

	// Show both search and replace fields.
	void setSearchAndReplace();

	// Populate and show a layer selector combo.
	// The first item is always "(All layers)"; subsequent items correspond to
	// 1-based layer indices. When not called, the combo stays hidden.
	void setLayerChoices(const QStringList &layer_names);

	QString searchText() const;
	QString replacementText() const;
	bool usesRegex() const;
	bool isCaseSensitive() const;

	// Returns 0 for "(All layers)", or a 1-based layer index.
	int selectedLayer() const;

	// The replacement for `matched`, a whole match of the regular expression `pattern`: $0...$9 and ${n} in
	// `replacement` are its groups and $$ is a dollar sign, as everywhere in the application (Match::expand). The
	// match is found again with the application's Regex. Returns false, with a message in `error`, for an invalid
	// pattern or a group the pattern does not have.
	static bool expandReplacement(const QString &pattern, bool case_sensitive, const QString &matched,
	                              const QString &replacement, QString &result, QString &error);

signals:

	// The text or an option has changed, or the bar has been closed.
	void searchChanged();

	void previousRequested();

	void findRequested();
	void replaceRequested();
	void replaceAllRequested();

protected:

	bool eventFilter(QObject *watched, QEvent *event) override;
	void hideEvent(QHideEvent *event) override;

private:

	void setupUi();

	QPushButton *m_previous_btn = nullptr;
	QPushButton *m_next_btn = nullptr;
	QLabel *m_matches = nullptr;

	QLineEdit *m_search_edit = nullptr;
	QLineEdit *m_replace_edit = nullptr;
	QCheckBox *m_case_check = nullptr;
	QCheckBox *m_regex_check = nullptr;
	QComboBox *m_layer_combo = nullptr;
	QPushButton *m_find_btn = nullptr;
	QPushButton *m_replace_btn = nullptr;
	QPushButton *m_replace_all_btn = nullptr;
	QPushButton *m_close_btn = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SEARCH_BAR_HPP
