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
 * Created: 02/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <utility>
#include <QHBoxLayout>
#include <QLabel>
#include <phon/application/data_table.hpp>
#include <phon/gui/filter_bar.hpp>
#include <phon/gui/theme/segmented_control.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

FilterBar::FilterBar(DataFilterProxyModel *proxy, QWidget *parent) :
	QWidget(parent), m_proxy(proxy)
{
	setObjectName(QStringLiteral("filterBar"));
	setAttribute(Qt::WA_StyledBackground, true);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(12, 8, 12, 8);
	layout->setSpacing(6);

	// Shown while there are no rules.
	m_empty = new QLabel(tr("No filter rules yet: add one to show only the rows that match it."));
	m_empty->setWordWrap(true);
	Theme::setTone(m_empty, TextTone::Hint);
	layout->addWidget(m_empty);

	m_strips_layout = new QVBoxLayout;
	m_strips_layout->setSpacing(6);
	layout->addLayout(m_strips_layout);

	m_missing = new QLabel;
	m_missing->setObjectName(QStringLiteral("missingFilterColumns"));
	m_missing->setTextFormat(Qt::PlainText);
	m_missing->setWordWrap(true);
	m_missing->hide();
	layout->addWidget(m_missing);

	// ── Bottom row: Add rule, then (with two rules or more) how they combine; Add boolean column on the right ──
	auto *action_row = new QHBoxLayout;
	action_row->setSpacing(8);

	m_add_button = new QPushButton(Theme::icon(QStringLiteral(":/icons/plus.svg")), tr("Add rule"));
	m_add_button->setProperty("textToggle", true);
	m_add_button->setFlat(true);
	m_add_button->setCursor(Qt::PointingHandCursor);
	action_row->addWidget(m_add_button);

	m_logic_box = new QWidget;
	auto *logic_layout = new QHBoxLayout(m_logic_box);
	logic_layout->setContentsMargins(8, 0, 0, 0);
	logic_layout->setSpacing(6);
	auto *logic_label = new QLabel(tr("Show rows that match"));
	Theme::setTone(logic_label, TextTone::Hint);
	logic_layout->addWidget(logic_label);
	m_logic = new SegmentedControl;
	m_logic->addSegment(QIcon(), tr("all rules"), tr("A row is shown if every rule matches"));
	m_logic->addSegment(QIcon(), tr("any rule"), tr("A row is shown if at least one rule matches"));
	m_logic->setCurrentIndex(0);
	logic_layout->addWidget(m_logic);
	action_row->addWidget(m_logic_box);

	action_row->addStretch();

	// "Add boolean column": a 0/1 column marking the rows the filter shows.
	m_bool_column_button = new QPushButton(Theme::icon(QStringLiteral(":/icons/import-columns.svg")),
	                                       tr("Add as a column"));
	m_bool_column_button->setFlat(true);
	m_bool_column_button->setCursor(Qt::PointingHandCursor);
	m_bool_column_button->setToolTip(tr("Add a 0/1 column marking the rows that match the current filter"));
	action_row->addWidget(m_bool_column_button);

	layout->addLayout(action_row);

	// ── Connections ────────────────────────────────────
	connect(m_add_button, &QPushButton::clicked, this, &FilterBar::appendStrip);
	connect(m_logic, &SegmentedControl::currentIndexChanged, this, &FilterBar::onLogicChanged);
	connect(m_bool_column_button, &QPushButton::clicked,
	        this, &FilterBar::addBooleanColumnRequested);

	updateDecorations();
}

void FilterBar::updateDecorations()
{
	const bool any = logic() == FilterLogic::Or;
	for (int i = 0; i < m_strips.size(); i++)
	{
		if (auto *prefix = m_strips[i].prefix)
			prefix->setText(i == 0 ? tr("Where") : (any ? tr("or") : tr("and")));
	}
	m_logic_box->setVisible(m_strips.size() >= 2);
	m_empty->setVisible(m_strips.isEmpty() && m_missing->text().isEmpty());
	m_bool_column_button->setEnabled(!m_strips.isEmpty());
}

void FilterBar::setColumns(const QStringList &headers, ColumnTypeCallback isNumeric,
                           ColumnLevelsCallback getLevels)
{
	const QStringList before = std::exchange(m_headers, headers);
	m_isNumeric = std::move(isNumeric);
	m_getLevels = std::move(getLevels);
	updateColumnCombos();
	syncRules(before);
}

void FilterBar::renameColumns(const QStringList &headers)
{
	m_headers = headers;
	updateColumnCombos();
	syncRules(headers);
}

void FilterBar::updateColumnCombos()
{
	for (auto &strip : m_strips) {
		int current = strip.column_combo->currentIndex();
		strip.column_combo->blockSignals(true);
		strip.column_combo->clear();
		strip.column_combo->addItems(m_headers);
		if (current >= 0 && current < m_headers.size())
			strip.column_combo->setCurrentIndex(current);
		strip.column_combo->blockSignals(false);
	}
}

void FilterBar::syncRules(const QStringList &before)
{
	if (!hasRules()) return;
	if (m_headers == before)
	{
		auto is_back = [this](const SetAsideRule &r) { return m_headers.contains(r.column); };
		if (std::none_of(m_set_aside.begin(), m_set_aside.end(), is_back)) return;
	}

	// All the rules in their order, each with the name of its column.
	QVector<SetAsideRule> rules;
	for (auto &rule : m_proxy->rules())
	{
		auto name = before.value(rule.column);
		rules.append({0, name, int(before.mid(0, rule.column).count(name)), rule});
	}
	for (auto &aside : m_set_aside) {
		rules.insert(std::min<int>(aside.position, int(rules.size())), aside);
	}

	QVector<FilterRule> found;
	m_set_aside.clear();
	for (int i = 0; i < rules.size(); i++)
	{
		auto &r = rules[i];
		int col = int(m_headers.indexOf(r.column));
		for (int k = 0; k < r.occurrence && col >= 0; k++) {
			col = int(m_headers.indexOf(r.column, col + 1));
		}
		if (col >= 0)
		{
			r.rule.column = col;
			found.append(r.rule);
		}
		else
		{
			r.position = i;
			m_set_aside.append(r);
		}
	}

	m_proxy->setRules(found);
	rebuild();
	updateMissingColumns();
}

void FilterBar::updateMissingColumns()
{
	QStringList columns;
	for (auto &r : m_set_aside) {
		if (!columns.contains(r.column)) columns << r.column;
	}
	m_missing->setText(columns.isEmpty() ? QString()
		: tr("Rules set aside because their column is not in the table now: %1").arg(columns.join(QStringLiteral(", "))));
	m_missing->setVisible(!columns.isEmpty());
	updateDecorations();
}

void FilterBar::clearRules()
{
	m_set_aside.clear();
	m_proxy->setRules({});
	rebuild();
	updateMissingColumns();
}

void FilterBar::restoreRules(const DataTable &table)
{
	// Read everything first: what follows emits filterChanged(), which may save the rules again.
	const auto saved = table.filter_rules();
	const auto logic = string_to_filter_logic(table.filter_logic().data());
	const bool enabled = table.filter_enabled();
	QVector<FilterRule> found;
	m_set_aside.clear();
	for (intptr_t i = 0; i < saved.size(); i++)
	{
		auto &data = saved[i];
		FilterRule rule;
		rule.column = int(table.find_column(data.column));
		rule.op = string_to_filter_op(data.op.data());
		if (rule.op == FilterOp::InSet) {
			for (intptr_t k = 0; k < data.set_values.size(); k++)
				rule.set_values << QString::fromUtf8(data.set_values[k].data(), (int) data.set_values[k].size());
		}
		else {
			rule.value = QString::fromUtf8(data.value.data(), (int) data.value.size());
		}
		if (rule.column >= 0)
			found.append(rule);
		else
			m_set_aside.append({int(i), QString::fromUtf8(data.column.data(), (int) data.column.size()), 0, rule});
	}

	m_proxy->setLogic(logic);
	m_proxy->setRules(found);
	m_proxy->setFilterEnabled(enabled);
	rebuild();   // also syncs the switch to the proxy's logic
	updateMissingColumns();
}

void FilterBar::saveRules(DataTable &table) const
{
	QVector<FilterRuleData> rules;
	auto to_data = [](const QString &column, const FilterRule &r) {
		FilterRuleData data;
		data.column = String(column.toUtf8().constData());
		data.op = filter_op_to_string(r.op);
		if (r.op == FilterOp::InSet) {
			for (auto &v : r.set_values) data.set_values.append(String(v.toUtf8().constData()));
		}
		else {
			data.value = String(r.value.toUtf8().constData());
		}
		return data;
	};
	for (auto &r : m_proxy->rules()) {
		rules.append(to_data(m_headers.value(r.column), r));
	}
	for (auto &r : m_set_aside) {
		rules.insert(std::min<int>(r.position, int(rules.size())), to_data(r.column, r.rule));
	}

	Array<FilterRuleData> saved;
	for (auto &r : rules) saved.append(r);
	table.set_filter_rules(std::move(saved), m_proxy->isFilterEnabled(), String(filter_logic_to_string(m_proxy->logic())));
}

void FilterBar::rebuild()
{
	// Remove all strip widgets.
	while (!m_strips.isEmpty()) {
		auto &s = m_strips.last();
		m_strips_layout->removeWidget(s.container);
		delete s.container;
		m_strips.removeLast();
	}

	// Recreate from proxy rules.
	for (int i = 0; i < m_proxy->ruleCount(); i++) {
		auto strip = createStrip(i);
		auto &rule = m_proxy->rules()[i];

		strip.column_combo->setCurrentIndex(rule.column);

		bool numeric = m_isNumeric ? m_isNumeric(rule.column) : false;
		strip.is_numeric = numeric;
		populateOperators(strip.op_combo, numeric);
		strip.op_combo->setCurrentIndex(opToIndex(rule.op, numeric));

		if (rule.op == FilterOp::InSet) {
			strip.value_edit->hide();
			strip.set_combo->show();
			if (m_getLevels && rule.column >= 0) {
				strip.set_column = rule.column;
				strip.set_combo->setItems(m_getLevels(rule.column));
				if (!rule.set_values.isEmpty()) {
					strip.set_combo->setCheckedItems(rule.set_values);
				}
				else {
					strip.set_combo->checkAll(true);
				}
			}
		}
		else {
			strip.value_edit->setText(rule.value);
			// "is missing" and "is not missing" take no value: the field keeps its place, so the row does not jump.
			strip.value_edit->setVisible(true);
			strip.value_edit->setEnabled(filter_op_takes_value(rule.op));
			strip.value_edit->setPlaceholderText(filter_op_takes_value(rule.op) ? tr("value") : QString());
			strip.set_combo->hide();
		}

		m_strips_layout->addWidget(strip.container);
		m_strips.append(strip);
	}

	// Connect signals for all rebuilt strips.
	for (int i = 0; i < m_strips.size(); i++) {
		auto &s = m_strips[i];
		connect(s.column_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i](int) {
			onStripChanged(i);
		});
		connect(s.op_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i](int) {
			onStripChanged(i);
		});
		connect(s.value_edit, &QLineEdit::textChanged, this, [this, i](const QString &) {
			onStripChanged(i);
		});
		connect(s.set_combo, &CheckableComboBox::checkedItemsChanged, this, [this, i](const QStringList &) {
			onStripChanged(i);
		});
		connect(s.remove_button, &QToolButton::clicked, this, [this, i]() {
			removeStrip(i);
		});
	}

	// Sync the switch to the proxy's logic (without emitting logicChanged).
	setLogic(m_proxy->logic());
	updateDecorations();
}

FilterBar::RuleStrip FilterBar::createStrip(int ruleIndex)
{
	Q_UNUSED(ruleIndex)

	RuleStrip strip;
	strip.container = new QWidget;
	auto *row = new QHBoxLayout(strip.container);
	row->setContentsMargins(0, 0, 0, 0);
	row->setSpacing(6);

	// "Where", "and", "or": set by updateDecorations().
	strip.prefix = new QLabel;
	Theme::setTone(strip.prefix, TextTone::Hint);
	strip.prefix->setFixedWidth(QFontMetrics(strip.prefix->font()).horizontalAdvance(tr("Where")) + 8);
	strip.prefix->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	row->addWidget(strip.prefix);

	// Column selector.
	strip.column_combo = new QComboBox;
	strip.column_combo->addItems(m_headers);
	strip.column_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	strip.column_combo->setMinimumWidth(100);
	row->addWidget(strip.column_combo);

	// Operator selector.
	strip.op_combo = new QComboBox;
	strip.op_combo->setMinimumWidth(80);
	row->addWidget(strip.op_combo);

	// Value field (text input for most operators).
	strip.value_edit = new QLineEdit;
	strip.value_edit->setPlaceholderText(tr("value"));
	strip.value_edit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	strip.value_edit->setMinimumWidth(80);
	row->addWidget(strip.value_edit);

	// Set combo (for InSet operator — hidden by default, multi-select).
	strip.set_combo = new CheckableComboBox;
	strip.set_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	strip.set_combo->setMinimumWidth(80);
	strip.set_combo->hide();
	row->addWidget(strip.set_combo);

	// Remove button.
	strip.remove_button = new QToolButton;
	strip.remove_button->setIcon(Theme::icon(QStringLiteral(":/icons/x.svg")));
	strip.remove_button->setToolTip(tr("Remove this filter rule"));
	strip.remove_button->setAutoRaise(true);
	row->addWidget(strip.remove_button);

	// Populate initial operators based on first column's type.
	bool numeric = m_isNumeric && !m_headers.isEmpty() && m_isNumeric(0);
	strip.is_numeric = numeric;
	populateOperators(strip.op_combo, numeric);

	return strip;
}

void FilterBar::appendStrip()
{
	int idx = m_strips.size();

	auto strip = createStrip(idx);
	m_strips_layout->addWidget(strip.container);
	m_strips.append(strip);

	// Add a default rule to the proxy (first column, Eq, empty value).
	FilterRule rule;
	rule.column = 0;
	bool numeric = m_isNumeric && !m_headers.isEmpty() && m_isNumeric(0);
	rule.op = numeric ? FilterOp::Eq : FilterOp::Contains;
	m_proxy->addRule(rule);

	// Connect signals (use the captured index).
	connect(strip.column_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, idx](int) {
		onStripChanged(idx);
	});
	connect(strip.op_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, idx](int) {
		onStripChanged(idx);
	});
	connect(strip.value_edit, &QLineEdit::textChanged, this, [this, idx](const QString &) {
		onStripChanged(idx);
	});
	connect(strip.set_combo, &CheckableComboBox::checkedItemsChanged, this, [this, idx](const QStringList &) {
		onStripChanged(idx);
	});
	connect(strip.remove_button, &QToolButton::clicked, this, [this, idx]() {
		removeStrip(idx);
	});

	updateDecorations();
	emit ruleCountChanged(m_strips.size());
}

void FilterBar::removeStrip(int index)
{
	if (index < 0 || index >= m_strips.size()) return;

	// Remove widget.
	auto &s = m_strips[index];
	m_strips_layout->removeWidget(s.container);
	delete s.container;
	m_strips.removeAt(index);

	// Remove rule from proxy.
	m_proxy->removeRule(index);

	// Rebuild all strips to fix captured indices.
	// (simpler and safer than re-wiring lambdas)
	auto rules = m_proxy->rules();  // copy
	m_proxy->clearRules();

	while (!m_strips.isEmpty()) {
		auto &strip = m_strips.last();
		m_strips_layout->removeWidget(strip.container);
		delete strip.container;
		m_strips.removeLast();
	}

	// Restore rules and rebuild strips.
	for (auto &r : rules) {
		m_proxy->addRule(r);
	}
	rebuild();

	// Reconnect all strips.
	for (int i = 0; i < m_strips.size(); i++) {
		auto &strip = m_strips[i];
		connect(strip.column_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i](int) {
			onStripChanged(i);
		});
		connect(strip.op_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i](int) {
			onStripChanged(i);
		});
		connect(strip.value_edit, &QLineEdit::textChanged, this, [this, i](const QString &) {
			onStripChanged(i);
		});
		connect(strip.set_combo, &CheckableComboBox::checkedItemsChanged, this, [this, i](const QStringList &) {
			onStripChanged(i);
		});
		connect(strip.remove_button, &QToolButton::clicked, this, [this, i]() {
			removeStrip(i);
		});
	}

	emit ruleCountChanged(m_strips.size());
}

void FilterBar::onStripChanged(int index)
{
	if (index < 0 || index >= m_strips.size()) return;

	auto &strip = m_strips[index];
	int col = strip.column_combo->currentIndex();

	// Detect column type and repopulate operators if the type changed.
	bool numeric = m_isNumeric && col >= 0 && m_isNumeric(col);

	if (numeric != strip.is_numeric) {
		strip.is_numeric = numeric;
		strip.op_combo->blockSignals(true);
		populateOperators(strip.op_combo, numeric);
		strip.op_combo->setCurrentIndex(0);
		strip.op_combo->blockSignals(false);
	}

	FilterOp op = opFromIndex(strip.op_combo->currentIndex(), strip.is_numeric);

	// Show/hide value edit vs set combo.
	if (op == FilterOp::InSet) {
		strip.value_edit->hide();
		strip.set_combo->show();
		// Only repopulate levels when the column has changed.
		if (m_getLevels && col >= 0 && col != strip.set_column) {
			strip.set_column = col;
			strip.set_combo->blockSignals(true);
			strip.set_combo->setItems(m_getLevels(col));
			// Start empty: nothing checked = no filtering (show all).
			// User picks the levels they want to keep.
			strip.set_combo->blockSignals(false);
		}
	}
	else {
		strip.set_combo->hide();
		strip.value_edit->show();
		// "is missing" and "is not missing" take no value: the field keeps its place, so the row does not jump.
		strip.value_edit->setEnabled(filter_op_takes_value(op));
		strip.value_edit->setPlaceholderText(filter_op_takes_value(op) ? tr("value") : QString());
	}

	// Build rule.
	FilterRule rule;
	rule.column = col;
	rule.op = op;

	if (op == FilterOp::InSet) {
		rule.set_values = strip.set_combo->checkedItems();
		rule.value = rule.set_values.join(QStringLiteral(", "));
	}
	else if (filter_op_takes_value(op)) {
		rule.value = strip.value_edit->text();
	}

	m_proxy->setRule(index, rule);
}

void FilterBar::populateOperators(QComboBox *combo, bool numeric)
{
	combo->clear();

	if (numeric) {
		combo->addItem(QStringLiteral("="));
		combo->addItem(QStringLiteral("\u2260"));    // ≠
		combo->addItem(QStringLiteral("<"));
		combo->addItem(QStringLiteral("\u2264"));    // ≤
		combo->addItem(QStringLiteral(">"));
		combo->addItem(QStringLiteral("\u2265"));    // ≥
		combo->addItem(tr("is missing"));
		combo->addItem(tr("is not missing"));
	}
	else {
		combo->addItem(tr("equals"));
		combo->addItem(tr("does not equal"));
		combo->addItem(tr("contains"));
		combo->addItem(tr("does not contain"));
		combo->addItem(tr("matches"));
		combo->addItem(tr("is"));
		combo->addItem(tr("is missing"));
		combo->addItem(tr("is not missing"));
	}
}

FilterOp FilterBar::opFromIndex(int index, bool numeric) const
{
	if (numeric) {
		switch (index) {
		case 0: return FilterOp::Eq;
		case 1: return FilterOp::Ne;
		case 2: return FilterOp::Lt;
		case 3: return FilterOp::Le;
		case 4: return FilterOp::Gt;
		case 5: return FilterOp::Ge;
		case 6: return FilterOp::Missing;
		case 7: return FilterOp::NotMissing;
		default: return FilterOp::Eq;
		}
	}
	else {
		switch (index) {
		case 0: return FilterOp::Eq;
		case 1: return FilterOp::Ne;
		case 2: return FilterOp::Contains;
		case 3: return FilterOp::NotContains;
		case 4: return FilterOp::Regex;
		case 5: return FilterOp::InSet;
		case 6: return FilterOp::Missing;
		case 7: return FilterOp::NotMissing;
		default: return FilterOp::Contains;
		}
	}
}

int FilterBar::opToIndex(FilterOp op, bool numeric) const
{
	if (numeric) {
		switch (op) {
		case FilterOp::Eq: return 0;
		case FilterOp::Ne: return 1;
		case FilterOp::Lt: return 2;
		case FilterOp::Le: return 3;
		case FilterOp::Gt: return 4;
		case FilterOp::Ge: return 5;
		case FilterOp::Missing: return 6;
		case FilterOp::NotMissing: return 7;
		default: return 0;
		}
	}
	else {
		switch (op) {
		case FilterOp::Eq: return 0;
		case FilterOp::Ne: return 1;
		case FilterOp::Contains: return 2;
		case FilterOp::NotContains: return 3;
		case FilterOp::Regex: return 4;
		case FilterOp::InSet: return 5;
		case FilterOp::Missing: return 6;
		case FilterOp::NotMissing: return 7;
		default: return 2;
		}
	}
}

// ─── Logic radio buttons ─────────────────────────────────────────────

void FilterBar::setLogic(FilterLogic logic)
{
	// Set the switch without emitting logicChanged (this is for view-driven restoration after loading the document).
	m_logic->blockSignals(true);
	m_logic->setCurrentIndex(logic == FilterLogic::Or ? 1 : 0);
	m_logic->blockSignals(false);
	updateDecorations();
}

FilterLogic FilterBar::logic() const
{
	return m_logic->currentIndex() == 1 ? FilterLogic::Or : FilterLogic::And;
}

void FilterBar::onLogicChanged(int)
{
	updateDecorations();
	emit logicChanged(logic());
}

} // namespace phonometrica
