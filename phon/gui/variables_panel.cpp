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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <functional>
#include <QApplication>
#include <QClipboard>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <phon/application/vfs.hpp>
#include <phon/gui/script_view.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/value_inspector.hpp>
#include <phon/gui/variables_panel.hpp>

namespace phonometrica {

namespace {

enum Column { NameColumn, TypeColumn, ValueColumn, ColumnCount };

// The number of an element in its parent, and for the item that stands for the elements that are not listed yet, the first
// of them. The variables of the console are under an item that has the last role.
enum Role { ElementRole = Qt::UserRole, MoreRole, ConsoleRole };

constexpr intptr_t PageSize = 100;

} // namespace

VariablesPanel::VariablesPanel(Runtime &rt, QWidget *parent) :
	QWidget(parent), m_runtime(rt)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 4);
	layout->setSpacing(0);

	m_tree = new QTreeWidget(this);
	m_tree->setObjectName(QStringLiteral("variablesTree"));
	m_tree->setColumnCount(ColumnCount);
	m_tree->setHeaderLabels({ tr("Name"), tr("Type"), tr("Value") });
	m_tree->setUniformRowHeights(true);
	m_tree->setFrameShape(QFrame::NoFrame);
	m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_tree->setTextElideMode(Qt::ElideRight);
	m_tree->setExpandsOnDoubleClick(false); // see activate()
	auto *header = m_tree->header();
	header->setStretchLastSection(true);
	header->setSectionsMovable(false);
	header->resizeSection(NameColumn, 220);
	header->resizeSection(TypeColumn, 120);
	layout->addWidget(m_tree, 1);

	m_empty = new QLabel(this);
	m_empty->setAlignment(Qt::AlignCenter);
	m_empty->setWordWrap(true);
	m_empty->setContentsMargins(12, 12, 12, 12);
	Theme::setTone(m_empty, TextTone::Hint);
	layout->addWidget(m_empty, 1);

	connect(m_tree, &QTreeWidget::itemExpanded, this, &VariablesPanel::expand);
	connect(m_tree, &QTreeWidget::itemActivated, this, &VariablesPanel::activate);
	connect(m_tree, &QWidget::customContextMenuRequested, this, &VariablesPanel::showMenu);
	connect(&Theme::instance(), &Theme::themeChanged, this, &VariablesPanel::refresh);
	refresh();
}

void VariablesPanel::setScript(ScriptView *view)
{
	if (view != m_script)
	{
		if (m_script)
			disconnect(m_script, nullptr, this, nullptr);
		m_script = view;
		if (view)
		{
			connect(view, &ScriptView::scriptFinished, this, &VariablesPanel::refresh);
			connect(view, &QObject::destroyed, this, [this]() {
				m_script = nullptr;
				refresh();
			});
		}
	}
	refresh();
}

void VariablesPanel::ignoreConsoleVariables()
{
	for (const auto &v : m_runtime.session_variables())
		m_ignored.emplace(v.first.data(), size_t(v.first.size()));
	refresh();
}

std::vector<std::pair<String, Variant>> VariablesPanel::consoleVariables() const
{
	auto result = m_runtime.session_variables();
	std::erase_if(result, [this](const auto &v) { return m_ignored.count(std::string(v.first.data(), size_t(v.first.size()))) > 0; });
	return result;
}

static void fill_item(QTreeWidgetItem *item, const ValueElement &element)
{
	item->setText(NameColumn, element.name);
	item->setText(TypeColumn, element.type);
	item->setForeground(TypeColumn, Theme::color(ThemeRole::Text2));
	item->setText(ValueColumn, element.summary);
	item->setToolTip(ValueColumn, element.summary.toHtmlEscaped());
	item->setFont(ValueColumn, SignalPainter::monoFont(12));
	if (element_count(element.value) > 0)
		item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
}

static bool can_expand(const QTreeWidgetItem *item)
{
	return item->childCount() > 0 || item->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator;
}

void VariablesPanel::refresh()
{
	// The names that lead to each open item.
	std::set<QStringList> open;
	std::function<void(QTreeWidgetItem *, const QStringList &)> collect = [&](QTreeWidgetItem *item, const QStringList &parents) {
		if (!item->isExpanded())
			return;
		const QStringList path = parents + QStringList(item->text(NameColumn));
		open.insert(path);
		for (int i = 0; i < item->childCount(); i++)
			collect(item->child(i), path);
	};
	for (int i = 0; i < m_tree->topLevelItemCount(); i++)
		collect(m_tree->topLevelItem(i), {});

	m_tree->clear();
	auto add_variables = [](const std::vector<std::pair<String, Variant>> &variables) {
		QList<QTreeWidgetItem *> items;
		for (const auto &[name, value] : variables)
		{
			items << new QTreeWidgetItem;
			fill_item(items.last(), { QString::fromUtf8(name.data(), int(name.size())), value_type(value), value_summary(value), value });
		}
		return items;
	};
	const auto console = add_variables(consoleVariables());
	if (!m_script)
	{
		m_tree->addTopLevelItems(console);
	}
	else
	{
		m_tree->addTopLevelItems(add_variables(m_runtime.scope_variables(m_script->scope())));
		if (!console.isEmpty())
		{
			auto *item = new QTreeWidgetItem(m_tree);
			item->setText(NameColumn, tr("Console"));
			item->setForeground(NameColumn, Theme::color(ThemeRole::Text2));
			item->setData(NameColumn, ConsoleRole, true);
			item->setText(ValueColumn, console.size() == 1 ? tr("1 variable") : tr("%1 variables").arg(console.size()));
			item->setForeground(ValueColumn, Theme::color(ThemeRole::Text2));
			item->setToolTip(NameColumn, tr("Variables of the console. A script only uses them with Run in console."));
			item->addChildren(console);
			item->setExpanded(m_script->ranInConsole());
		}
	}

	std::function<void(QTreeWidgetItem *, const QStringList &)> reopen = [&](QTreeWidgetItem *item, const QStringList &parents) {
		const QStringList path = parents + QStringList(item->text(NameColumn));
		if (!item->isExpanded() && (!open.count(path) || !can_expand(item)))
			return;
		item->setExpanded(true); // see expand()
		for (int i = 0; i < item->childCount(); i++)
			reopen(item->child(i), path);
	};
	for (int i = 0; i < m_tree->topLevelItemCount(); i++)
		reopen(m_tree->topLevelItem(i), {});

	const bool empty = m_tree->topLevelItemCount() == 0;
	m_tree->setVisible(!empty);
	m_empty->setVisible(empty);
	m_empty->setText(!m_script ? tr("The variables that you declare in the console are listed here.")
	                                : tr("The variables of the script are listed here after a run."));
}

Variant VariablesPanel::valueOf(QTreeWidgetItem *item) const
{
	if (item->data(NameColumn, ConsoleRole).isValid())
		return Variant();
	auto *parent = item->parent();
	const bool in_console = !m_script || (parent && parent->data(NameColumn, ConsoleRole).isValid());
	if (parent && !parent->data(NameColumn, ConsoleRole).isValid())
	{
		auto elements = value_elements(valueOf(parent), item->data(NameColumn, ElementRole).toLongLong(), 1);
		// The value may have changed since the item was added.
		return elements.empty() || elements[0].name != item->text(NameColumn) ? Variant() : elements[0].value;
	}
	for (const auto &v : in_console ? consoleVariables() : m_runtime.scope_variables(m_script->scope()))
		if (QString::fromUtf8(v.first.data(), int(v.first.size())) == item->text(NameColumn))
			return v.second;
	return Variant();
}

void VariablesPanel::addElements(QTreeWidgetItem *parent, const Variant &value, intptr_t first)
{
	const auto elements = value_elements(value, first, PageSize);
	QList<QTreeWidgetItem *> items;
	for (size_t i = 0; i < elements.size(); i++)
	{
		auto *item = new QTreeWidgetItem;
		fill_item(item, elements[i]);
		item->setData(NameColumn, ElementRole, qlonglong(first + intptr_t(i)));
		items << item;
	}
	const intptr_t next = first + intptr_t(elements.size()), left = element_count(value) - next;
	if (left > 0 && !elements.empty())
	{
		auto *more = new QTreeWidgetItem;
		more->setText(NameColumn, tr("%1 more...").arg(QLocale().toString(qlonglong(left))));
		more->setForeground(NameColumn, Theme::color(ThemeRole::AccentInk));
		more->setData(NameColumn, MoreRole, qlonglong(next));
		items << more;
	}
	parent->addChildren(items);
}

void VariablesPanel::expand(QTreeWidgetItem *item)
{
	if (item->childCount() == 0)
		addElements(item, valueOf(item), 0);
}

void VariablesPanel::activate(QTreeWidgetItem *item)
{
	const QVariant next = item->data(NameColumn, MoreRole);
	if (next.isValid())
	{
		auto *parent = item->parent();
		delete item;
		addElements(parent, valueOf(parent), intptr_t(next.toLongLong()));
		return;
	}
	const Variant value = valueOf(item);
	if (auto *document = value_document(value))
	{
		emit documentActivated(document);
		return;
	}
	if (can_expand(item))
		item->setExpanded(!item->isExpanded());
}

void VariablesPanel::showMenu(const QPoint &pos)
{
	auto *item = m_tree->itemAt(pos);
	if (!item || item->data(NameColumn, MoreRole).isValid() || item->data(NameColumn, ConsoleRole).isValid())
		return;
	QMenu menu(this);
	if (value_document(valueOf(item)))
		menu.addAction(tr("Open"), this, [this, item]() { activate(item); });
	const QString name = item->text(NameColumn), text = item->text(ValueColumn);
	menu.addAction(tr("Copy name"), this, [name]() { QApplication::clipboard()->setText(name); });
	menu.addAction(tr("Copy value"), this, [text]() { QApplication::clipboard()->setText(text); });
	menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

} // namespace phonometrica
