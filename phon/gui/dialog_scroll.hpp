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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: helpers for dialogs whose content may be taller than the screen. The content goes in a scroll area that    *
 * scrolls vertically, the buttons stay below it, and the dialog opens at the size of its content, limited to the      *
 * screen it opens on.                                                                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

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
