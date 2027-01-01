// Phonometrica — helpers for dialogs whose content may be taller than the screen.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The content goes in a scroll area that scrolls vertically, the buttons stay below it, and the dialog opens at the
// size of its content, limited to the screen it opens on.

#ifndef PHONOMETRICA_DIALOG_SCROLL_HPP
#define PHONOMETRICA_DIALOG_SCROLL_HPP

#include <QDialog>
#include <QScrollArea>
#include <QVBoxLayout>

namespace phonometrica {

// Add a vertical scroll area to `dialog_layout` (the dialog's own layout) and return the layout of its content, where
// the dialog's widgets go. Widgets added to `dialog_layout` afterwards (the buttons) stay visible below it. Call
// fitDialogToContent() at the end of the constructor.
QVBoxLayout *addScrollingContent(QDialog *dialog, QVBoxLayout *dialog_layout);

// Open the dialog at the size of its content (no scroll bar if it fits), at most 90% of the height of the screen, and
// never narrower than its content: the content scrolls vertically only. `min_width` is the narrowest width to use.
void fitDialogToContent(QDialog *dialog, int min_width = 0);

} // namespace phonometrica

#endif // PHONOMETRICA_DIALOG_SCROLL_HPP
