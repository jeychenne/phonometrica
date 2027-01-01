// Phonometrica — templates of scripts: starting points for the most common tasks.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_SCRIPT_TEMPLATES_HPP
#define PHONOMETRICA_SCRIPT_TEMPLATES_HPP

#include <functional>
#include <vector>
#include <QString>

class QMenu;

namespace phonometrica {

struct ScriptTemplate
{
	QString title;   // of the command
	QString tooltip;
	QString text;
};

const std::vector<ScriptTemplate> &script_templates();

// Add a submenu with the templates to `menu`. `create` is called with the text of the one that is chosen.
void add_template_menu(QMenu *menu, const std::function<void(const QString &text)> &create);

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_TEMPLATES_HPP
