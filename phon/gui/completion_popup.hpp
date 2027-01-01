// Phonometrica — list of the names that can be written at the caret, with the description of the current one, for the
// script editor and the console.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// It never takes the focus: the editor sends it the keys (see handleKey).

#ifndef PHONOMETRICA_COMPLETION_POPUP_HPP
#define PHONOMETRICA_COMPLETION_POPUP_HPP

#include <QFrame>
#include <phon/gui/script_completion.hpp>

class QKeyEvent;
class QLabel;
class QListView;

namespace phonometrica {

class CompletionModel;

class CompletionPopup final : public QFrame
{
	Q_OBJECT

public:

	explicit CompletionPopup(QWidget *editor);

	// Show the names under a line of text, or above it if there is no room. `line` is the rectangle of the line in global
	// coordinates, and its left edge that of the word. The popup is hidden if there is nothing to show.
	void showItems(const Completion &completion, const QRect &line);

	// The keys that move in the list, accept a name or close the popup. The others are for the editor.
	bool handleKey(QKeyEvent *e);

	const Completion &completion() const { return m_completion; }

	int count() const { return (int) m_completion.items.size(); }

	const CompletionItem *current() const;

	void setCurrent(int row);

	// True if the popup is above the line.
	bool isAbove() const { return m_above; }

signals:

	void accepted(const phonometrica::CompletionItem &item);

private:

	void updateDescription();

	Completion m_completion;
	CompletionModel *m_model = nullptr;
	QListView *m_list = nullptr;
	QLabel *m_description = nullptr;
	bool m_moved = false; // the user has chosen a name with the arrow keys
	bool m_above = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_COMPLETION_POPUP_HPP
