/***********************************************************************************************************************
*                                                                                                                      *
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
 * Created: 19/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <phon/gui/checkable_combo_box.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/ui_steps.hpp>

namespace phonometrica {

namespace {

QWidget *front(MainWindow *window)
{
	if (auto *dialog = QApplication::activeModalWidget())
		return dialog;
	for (auto *widget : QApplication::topLevelWidgets())
	{
		if (qobject_cast<QDialog *>(widget) && widget->isVisible())
			return widget;
	}
	return window;
}

template<class T>
QList<T *> visibleChildren(QWidget *root)
{
	QList<T *> result;
	for (auto *widget : root->findChildren<T *>())
	{
		if (widget->isVisible())
			result << widget;
	}
	return result;
}

// Without the mnemonics of buttons and actions.
QString plain(QString text)
{
	return text.remove(QLatin1Char('&'));
}

bool isCalled(const QWidget *widget, const QString &name)
{
	return widget->objectName() == name || QLatin1String(widget->metaObject()->className()).endsWith(name);
}

QWidget *findTarget(MainWindow *window, const QString &name)
{
	if (name == QLatin1String("window"))
		return window;
	auto *root = front(window);
	if (name == QLatin1String("dialog"))
		return root;
	for (auto *widget : visibleChildren<QWidget>(root))
	{
		if (isCalled(widget, name))
			return widget;
	}
	return nullptr;
}

bool triggerAction(MainWindow *window, const QString &text)
{
	// Some menus are filled when they open.
	for (auto *button : visibleChildren<QToolButton>(front(window)))
	{
		if (button->menu())
			emit button->menu()->aboutToShow();
	}
	for (auto *button : visibleChildren<QPushButton>(front(window)))
	{
		if (button->menu())
			emit button->menu()->aboutToShow();
	}
	QList<QAction *> actions = front(window)->findChildren<QAction *>();
	for (auto *widget : QApplication::allWidgets())
	{
		if (auto *menu = qobject_cast<QMenu *>(widget))
			actions += menu->actions();
	}
	for (auto *action : actions)
	{
		// Not the title of a menu: the command Help of a plugin, rather than the menu Help.
		if (action->menu() || plain(action->text()) != text)
			continue;
		if (action->isEnabled())
		{
			action->trigger();
			return true;
		}
		std::fprintf(stderr, "[steps] disabled: %s\n", text.toUtf8().constData());
	}
	return false;
}

// The nearest of these widgets on the right of the label with that text
template<class T>
T *besideLabel(QWidget *root, const QString &name, const QList<T *> &widgets)
{
	for (auto *label : visibleChildren<QLabel>(root))
	{
		if (plain(label->text()) != name)
			continue;
		QRect place(label->mapTo(root, QPoint(0, 0)), label->size());
		T *nearest = nullptr;
		int distance = 0;
		for (auto *widget : widgets)
		{
			QRect other(widget->mapTo(root, QPoint(0, 0)), widget->size());
			int gap = other.left() - place.right();
			bool same_line = other.top() < place.bottom() && other.bottom() > place.top();
			if (same_line && gap >= -1 && (!nearest || gap < distance))
			{
				nearest = widget;
				distance = gap;
			}
		}
		if (nearest)
			return nearest;
	}
	return nullptr;
}

bool chooseItem(QWidget *root, const QString &argument)
{
	auto combos = visibleChildren<QComboBox>(root);
	auto choose = [](QComboBox *combo, const QString &text) {
		int index = combo->findText(text);
		if (index < 0)
			return false;
		combo->setCurrentIndex(index);
		// What a user's choice also emits
		QMetaObject::invokeMethod(combo, "activated", Q_ARG(int, index));
		return true;
	};
	auto equals = argument.indexOf(QLatin1Char('='));
	if (equals > 0)
	{
		auto name = argument.left(equals), text = argument.mid(equals + 1);
		for (auto *combo : combos)
		{
			if (combo->objectName() == name || combo->toolTip() == name)
				return choose(combo, text);
		}
		if (auto *combo = besideLabel(root, name, combos))
			return choose(combo, text);
	}
	for (auto *combo : combos)
	{
		if (choose(combo, argument))
			return true;
	}
	return false;
}

// In a list of checkable items that opens from a combo box
bool checkItems(QWidget *root, const QStringList &texts)
{
	for (auto *combo : visibleChildren<CheckableComboBox>(root))
	{
		combo->setCheckedItems(texts);
		if (combo->checkedItems().size() == texts.size())
		{
			emit combo->checkedItemsChanged(texts);
			return true;
		}
	}
	return false;
}

bool fillField(QWidget *root, const QString &name, const QString &text)
{
	auto fields = visibleChildren<QLineEdit>(root);
	if (name.startsWith(QLatin1Char('#')))
	{
		int n = name.mid(1).toInt();
		if (n < 1 || n > fields.size())
			return false;
		fields[n - 1]->setText(text);
		emit fields[n - 1]->textEdited(text);
		return true;
	}
	for (auto *field : fields)
	{
		if (field->objectName() == name || field->placeholderText() == name)
		{
			field->setText(text);
			emit field->textEdited(text);
			return true;
		}
	}
	if (auto *field = besideLabel(root, name, fields))
	{
		field->setText(text);
		emit field->textEdited(text);
		return true;
	}
	for (auto *editor : visibleChildren<QPlainTextEdit>(root))
	{
		if (editor->objectName() == name || editor->placeholderText() == name)
		{
			editor->setPlainText(text);
			return true;
		}
	}
	return false;
}

// As a click on the check box of the item
bool toggleItem(QWidget *root, const QString &text)
{
	for (auto *view : visibleChildren<QAbstractItemView>(root))
	{
		auto *model = view->model();
		if (!model)
			continue;
		auto found = model->match(model->index(0, 0), Qt::DisplayRole, text, 1, Qt::MatchExactly | Qt::MatchRecursive);
		if (found.isEmpty() || !(found.first().flags() & Qt::ItemIsUserCheckable) || !found.first().data(Qt::CheckStateRole).isValid())
			continue;
		const bool checked = found.first().data(Qt::CheckStateRole).toInt() == Qt::Checked;
		return model->setData(found.first(), checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
	}
	return false;
}

bool selectItems(QWidget *root, const QStringList &texts)
{
	for (auto *view : visibleChildren<QAbstractItemView>(root))
	{
		auto *model = view->model();
		if (!model || !view->selectionModel())
			continue;
		QItemSelection selection;
		QModelIndex last;
		for (auto &text : texts)
		{
			for (int column = 0; column < model->columnCount(); column++)
			{
				auto found = model->match(model->index(0, column), Qt::DisplayRole, text, 1, Qt::MatchExactly | Qt::MatchRecursive);
				if (!found.isEmpty())
				{
					last = found.first();
					selection.select(last, last);
					break;
				}
			}
		}
		if (selection.size() != texts.size())
			continue;
		view->scrollTo(last);
		view->selectionModel()->setCurrentIndex(last, QItemSelectionModel::NoUpdate);
		auto flags = QItemSelectionModel::SelectionFlags(QItemSelectionModel::ClearAndSelect);
		if (view->selectionBehavior() == QAbstractItemView::SelectRows)
			flags |= QItemSelectionModel::Rows;
		view->selectionModel()->select(selection, flags);
		return true;
	}
	return false;
}

bool runStep(MainWindow *window, const QString &verb, const QString &argument)
{
	auto *root = front(window);
	auto equals = argument.indexOf(QLatin1Char('='));
	auto name = argument.left(equals), value = argument.mid(equals + 1);

	if (verb == QLatin1String("action"))
		return triggerAction(window, argument);
	if (verb == QLatin1String("tab"))
	{
		for (auto *bar : visibleChildren<QTabBar>(root))
		{
			for (int i = 0; i < bar->count(); i++)
			{
				if (plain(bar->tabText(i)) == argument)
				{
					bar->setCurrentIndex(i);
					return true;
				}
			}
		}
		return false;
	}
	if (verb == QLatin1String("click"))
	{
		for (auto *button : visibleChildren<QAbstractButton>(root))
		{
			if (button->isEnabled() && (plain(button->text()) == argument || button->toolTip() == argument || button->objectName() == argument))
			{
				button->click();
				return true;
			}
		}
		return false;
	}
	if (verb == QLatin1String("choose"))
		return chooseItem(root, argument);
	if (verb == QLatin1String("check"))
		return checkItems(root, argument.split(QLatin1Char('|')));
	if (verb == QLatin1String("type"))
		return fillField(root, name, value.replace(QLatin1String("\\n"), QLatin1String("\n")));
	if (verb == QLatin1String("toggle"))
		return toggleItem(root, argument);
	if (verb == QLatin1String("select"))
		return selectItems(root, argument.split(QLatin1Char('|')));
	if (verb == QLatin1String("size"))
	{
		auto parts = argument.split(QLatin1Char('x'));
		if (parts.size() != 2)
			return false;
		root->resize(parts[0].toInt(), parts[1].toInt());
		return true;
	}
	if (verb == QLatin1String("scroll"))
	{
		auto *area = qobject_cast<QAbstractScrollArea *>(findTarget(window, name));
		if (area)
			area->verticalScrollBar()->setValue(value.toInt());
		return area != nullptr;
	}
	if (verb == QLatin1String("keys"))
	{
		// To the window, as the offscreen platform may have no active window.
		QWidget *target = QApplication::focusWidget() ? QApplication::focusWidget() : window->focusWidget();
		if (!target)
			return false;
		const QStringList names = { QStringLiteral("n"), QStringLiteral("t"), QStringLiteral("e"), QStringLiteral("d"), QStringLiteral("u"), QStringLiteral("c"), QStringLiteral("r") };
		const int codes[] = { Qt::Key_Return, Qt::Key_Tab, Qt::Key_Escape, Qt::Key_Down, Qt::Key_Up, Qt::Key_Space, Qt::Key_Right };
		for (int i = 0; i < argument.size(); i++)
		{
			const int special = argument[i] == QLatin1Char('\\') && i + 1 < argument.size() ? (int) names.indexOf(argument.mid(i + 1, 1)) : -1;
			QString text = argument.mid(i, 1);
			int code = 0;
			Qt::KeyboardModifiers modifiers;
			if (special >= 0)
			{
				code = codes[special];
				text = code == Qt::Key_Return ? QStringLiteral("\r") : code == Qt::Key_Tab ? QStringLiteral("\t") : QString();
				if (code == Qt::Key_Space)
					modifiers = Qt::ControlModifier;
				i++;
			}
			QKeyEvent press(QEvent::KeyPress, code, modifiers, text);
			QApplication::sendEvent(target, &press);
			QCoreApplication::processEvents();
		}
		return true;
	}
	if (verb == QLatin1String("shot"))
	{
		auto *target = findTarget(window, name);
		if (!target)
			return false;
		QPixmap picture = target->grab();
		// The lists of names, the signatures and the tooltips are windows of their own.
		QPainter painter(&picture);
		for (auto *top : QApplication::topLevelWidgets())
			if (top != target && top->isVisible() && top->windowType() == Qt::ToolTip)
				painter.drawPixmap(target->mapFromGlobal(top->mapToGlobal(QPoint(0, 0))), top->grab());
		painter.end();
		return picture.save(value);
	}
	if (verb == QLatin1String("wait"))
		return true;
	if (verb == QLatin1String("exit"))
		std::_Exit(0);
	return false;
}

void runFrom(MainWindow *window, std::shared_ptr<QStringList> steps, int index)
{
	if (index >= steps->size())
		return;
	auto line = steps->at(index).trimmed();
	auto verb = line.section(QLatin1Char(' '), 0, 0), argument = line.section(QLatin1Char(' '), 1);
	int pause = verb == QLatin1String("wait") ? argument.toInt() : 300;
	// Before the step: a dialog that it opens runs its own event loop, in which the next steps must come.
	QTimer::singleShot(pause, window, [window, steps, index]() { runFrom(window, steps, index + 1); });
	if (!line.isEmpty() && !line.startsWith(QLatin1Char('#')) && !runStep(window, verb, argument))
		std::fprintf(stderr, "[steps] not done: %s\n", line.toUtf8().constData());
}

} // anonymous namespace

void runUiSteps(MainWindow *window, const QString &path)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
	{
		std::fprintf(stderr, "[steps] cannot read %s\n", path.toUtf8().constData());
		return;
	}
	runFrom(window, std::make_shared<QStringList>(QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'))), 0);
}

} // namespace phonometrica
