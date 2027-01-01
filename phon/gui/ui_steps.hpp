// Phonometrica — drives the interface from a list of steps, to take screenshots of any view or dialog unattended (see
// website/screenshots/capture.py, and §9 of phon/gui/theme/README.md).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_UI_STEPS_HPP
#define PHONOMETRICA_UI_STEPS_HPP

#include <QString>

namespace phonometrica {

class MainWindow;

// Runs the steps of a text file, one per line, with a pause after each. A step acts on the dialog in front if there is
// one, and on the main window otherwise; only what is visible is found. The steps:
//
//   action <text>           trigger the menu or toolbar action with that text (a disabled one is reported on stderr)
//   tab <title>             show the tab with that title
//   click <text>            click the button (or check box) with that text, tooltip or object name
//   choose [<name>=]<text>  choose an item of a combo box: the one with that object name or label, or the first that has
//                           the item
//   type <name>=<text>      fill the field with that object name or placeholder, or the n-th field (#n, from 1)
//                           (\n is a new line)
//   keys <text>             type in the widget that has the focus: \n is Enter, \t Tab, \e Escape, \d, \u and \r the down,
//                           up and right arrows, \c Ctrl+Space
//   check <text>[|<text>]   check these items, and no others, in a list that opens from a combo box
//   toggle <text>           check or uncheck the item with this text in a list, table or tree
//   select <text>[|<text>]  select the items with these texts in a list, table or tree; the last one becomes current
//   size <width>x<height>   resize the dialog, or the window
//   scroll <name>=<value>   scroll the area with that object name or class name
//   wait <milliseconds>
//   shot <target>=<file>    save a picture of the target: window, dialog, or an object name or class name
//   exit                    leave at once, without saving anything
//
// A step that finds nothing prints a message on stderr, and the others run all the same.
void runUiSteps(MainWindow *window, const QString &path);

} // namespace phonometrica

#endif // PHONOMETRICA_UI_STEPS_HPP
