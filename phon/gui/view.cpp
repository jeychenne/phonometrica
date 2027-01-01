// Phonometrica — implementation of view.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// This file exists so that MOC can generate the Q_OBJECT machinery (vtable, staticMetaObject, signal implementations)
// for the View base class.

#include <QAction>
#include <QMessageBox>
#include <QToolBar>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/view.hpp>

namespace phonometrica {

bool View::reportSaveError(const std::exception &e)
{
	QMessageBox::critical(this, tr("Save error"),
		tr("The file could not be saved. Your changes are still in the editor.\n\n%1").arg(QString::fromUtf8(e.what())));
	return false;
}

QAction *View::addCommand(QWidget *bar, const char *id, const QIcon &icon)
{
	auto *command = CommandRegistry::find(QString::fromLatin1(id));
	auto *action = bar->addAction(icon, command ? command->label : QString::fromLatin1(id));
	bindCommand(action, id);
	// A button only shows its key in its tooltip.
	if (qobject_cast<QToolBar *>(bar))
		CommandRegistry::setToolTip(action, action->toolTip(), id);
	return action;
}

void View::bindCommand(QAction *action, const char *id)
{
	CommandRegistry::bind(action, id);
	action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	addAction(action);
}

QAction *View::addCommandKey(const char *id)
{
	auto *action = new QAction(this);
	bindCommand(action, id);
	return action;
}

void View::undo()
{
	m_commands.undo();
	emit undoRedoChanged(canUndo(), canRedo());
}

void View::redo()
{
	m_commands.redo();
	emit undoRedoChanged(canUndo(), canRedo());
}

bool View::submit(AutoCommand cmd)
{
	bool ok = m_commands.submit(std::move(cmd));
	emit undoRedoChanged(canUndo(), canRedo());
	return ok;
}

void View::record(AutoCommand cmd)
{
	m_commands.record(std::move(cmd));
	emit undoRedoChanged(canUndo(), canRedo());
}

} // namespace phonometrica
