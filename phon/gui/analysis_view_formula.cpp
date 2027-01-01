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
 * Created: 30/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Building the formula of a model from the list of columns of the analysis view: context menu of the         *
 * columns, and the functions that add terms to the formula and remove them. See analysis_view.hpp.                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <map>
#include <QAction>
#include <QInputDialog>
#include <QMenu>
#include <QRegularExpression>
#include <QSet>
#include <phon/statistics/formula.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/analysis_view_internal.hpp>

namespace phonometrica {

// =====================================================================
// Column interaction (formula building)
// =====================================================================

// Wrap a column name in single quotes whenever the formula tokenizer would
// not parse it as a bare name. Delegates to stats::quote_name so that GUI
// insertion and backend round-trips (Formula::to_string) agree on which
// names need quoting.
static QString quoteIfNeeded(const QString &name)
{
	auto bytes = name.toUtf8();
	auto quoted = stats::quote_name(String(bytes.constData(), bytes.size()));
	return QString::fromUtf8(quoted.data(), (int) quoted.size());
}

void AnalysisView::onColumnDoubleClicked(QListWidgetItem *item)
{
	if (!item) return;
	addPredictor(item->text());
}

void AnalysisView::onColumnContextMenu(const QPoint &pos)
{
	auto *item = m_column_list->itemAt(pos);
	if (!item) return;

	QString name = item->text();

	// Try to parse the current formula for structural operations.
	auto parsed = tryParseFormula();

	// Check whether this variable is already used in the formula.
	bool in_formula = false;
	if (parsed)
	{
		auto vars = parsed->all_variables();
		auto name_s = String(name.toUtf8().constData());
		for (intptr_t i = 0; i < vars.size(); i++) {
			if (vars[i] == name_s) { in_formula = true; break; }
		}
	}

	QMenu menu;

	// ── Response and remove ──────────────────────────────────────────
	menu.addAction(tr("Set as response"));
	auto *remove_action = menu.addAction(tr("Remove from formula"));
	remove_action->setEnabled(in_formula);

	menu.addSeparator();

	// ── Fixed effects ────────────────────────────────────────────────
	menu.addAction(tr("Add as predictor"));

	// Interaction submenus: list current fixed terms.
	auto *interaction_menu = menu.addMenu(tr("Add with main effects and interaction"));
	auto *interaction_only_menu = menu.addMenu(tr("Add interaction only with..."));

	if (parsed && !parsed->fixed.empty())
	{
		for (intptr_t i = 0; i < parsed->fixed.size(); i++)
		{
			auto term_s = parsed->fixed[i].to_string();
			auto term_q = QString::fromUtf8(term_s.data(), (int)term_s.size());
			interaction_menu->addAction(term_q);
			interaction_only_menu->addAction(term_q);
		}
	}
	else
	{
		auto *placeholder1 = interaction_menu->addAction(tr("(no fixed effects in formula)"));
		placeholder1->setEnabled(false);
		auto *placeholder2 = interaction_only_menu->addAction(tr("(no fixed effects in formula)"));
		placeholder2->setEnabled(false);
	}

	// Smooth term: submenu for numeric columns with k choices and by-variable.
	QMenu *smooth_menu = nullptr;
	QMenu *smooth_by_menu = nullptr;
	if (m_analysis->has_source() && isColumnNumeric(String(name.toUtf8().constData())))
	{
		smooth_menu = menu.addMenu(tr("Add as smooth"));
		smooth_menu->addAction(QStringLiteral("s(%1)").arg(name))->setData(10);
		smooth_menu->addAction(QStringLiteral("s(%1, k=5)").arg(name))->setData(5);
		smooth_menu->addAction(QStringLiteral("s(%1, k=15)").arg(name))->setData(15);
		smooth_menu->addAction(QStringLiteral("s(%1, k=20)").arg(name))->setData(20);
		smooth_menu->addSeparator();
		smooth_menu->addAction(tr("Custom k..."))->setData(-1);

		// "with by variable" submenu: lists categorical columns.
		smooth_by_menu = smooth_menu->addMenu(tr("with by variable"));
		auto name_s = String(name.toUtf8().constData());
		auto *dt = m_analysis->data();
		if (dt)
		{
			intptr_t nc = dt->column_count();
			bool has_categorical = false;
			for (intptr_t j = 0; j < nc; j++)
			{
				auto col_name = dt->get_header(j);
				// Skip the numeric column itself and skip numeric columns.
				if (col_name == name_s) continue;
				if (isColumnNumeric(col_name)) continue;

				auto col_q = QString::fromUtf8(col_name.data(), (int)col_name.size());
				auto *action = smooth_by_menu->addAction(
					QStringLiteral("s(%1, by=%2)").arg(name, col_q));
				action->setData(col_q);
				has_categorical = true;
			}
			if (!has_categorical) {
				auto *placeholder = smooth_by_menu->addAction(tr("(no categorical variables)"));
				placeholder->setEnabled(false);
			}
		}

		// Tensor product smooths of this column and another numeric one:
		// te(x, z) (the whole surface), s(x) + s(z) + ti(x, z) (main effects
		// and their interaction as separate terms), or ti(x, z) alone. Each
		// action carries kind / other variable / by-variable / main effects
		// as properties, read back below.
		smooth_menu->addSeparator();
		auto *te_menu = smooth_menu->addMenu(tr("Tensor product te(%1, \u2026) with").arg(name));
		auto *ti_main_menu = smooth_menu->addMenu(tr("Main effects and interaction s() + ti() with"));
		auto *ti_menu = smooth_menu->addMenu(tr("Interaction only ti(%1, \u2026) with").arg(name));
		std::vector<QString> numeric_others, categorical;
		if (dt)
		{
			for (intptr_t j = 0; j < dt->column_count(); j++)
			{
				auto col_name = dt->get_header(j);
				if (col_name == name_s) continue;
				if (parsed && col_name == parsed->response) continue;   // never a predictor
				auto col_q = QString::fromUtf8(col_name.data(), (int) col_name.size());
				(isColumnNumeric(col_name) ? numeric_others : categorical).push_back(col_q);
			}
		}
		auto tensor_action = [](QMenu *m, const QString &text, const QString &kind, const QString &other,
		                        bool main_effects, const QString &by) {
			auto *a = m->addAction(text);
			a->setProperty("tensor_kind", kind);
			a->setProperty("tensor_other", other);
			a->setProperty("tensor_main", main_effects);
			a->setProperty("tensor_by", by);
			return a;
		};
		for (auto &z : numeric_others)
		{
			tensor_action(te_menu, QStringLiteral("te(%1, %2)").arg(name, z), QStringLiteral("te"), z, false, QString());
			tensor_action(ti_main_menu, QStringLiteral("s(%1) + s(%2) + ti(%1, %2)").arg(name, z),
			              QStringLiteral("ti"), z, true, QString());
			tensor_action(ti_menu, QStringLiteral("ti(%1, %2)").arg(name, z), QStringLiteral("ti"), z, false, QString());
		}
		if (numeric_others.empty())
		{
			for (auto *m : { te_menu, ti_main_menu, ti_menu })
				m->addAction(tr("(no other numeric variables)"))->setEnabled(false);
		}
		else
		{
			// By-factor versions: a "with by variable" submenu in each, with
			// one submenu per other numeric variable z listing the factors f.
			// The main-effects version gives each main effect the same
			// by-variable: s(x, by=f) + s(z, by=f) + ti(x, z, by=f).
			auto add_by_menu = [&](QMenu *parent, const QString &kind, bool main_effects) {
				parent->addSeparator();
				auto *by_menu = parent->addMenu(tr("with by variable"));
				if (categorical.empty()) {
					by_menu->addAction(tr("(no categorical variables)"))->setEnabled(false);
					return;
				}
				for (auto &z : numeric_others)
				{
					auto *zm = by_menu->addMenu(z);
					for (auto &f : categorical)
					{
						QString text = main_effects
							? QStringLiteral("s(%1, by=%3) + s(%2, by=%3) + ti(%1, %2, by=%3)").arg(name, z, f)
							: QStringLiteral("%4(%1, %2, by=%3)").arg(name, z, f, kind);
						tensor_action(zm, text, kind, z, main_effects, f);
					}
				}
			};
			add_by_menu(te_menu, QStringLiteral("te"), false);
			add_by_menu(ti_main_menu, QStringLiteral("ti"), true);
			add_by_menu(ti_menu, QStringLiteral("ti"), false);
		}
	}

	menu.addSeparator();

	// ── Random effects ───────────────────────────────────────────────
	menu.addAction(tr("Add as grouping factor"));

	// Nested grouping factor: lists existing (non-synthetic) groups in
	// the formula as candidate outer factors. Clicking one appends
	// (1 | outer:inner) — lme4-style nesting via the bare-colon
	// synthetic group, equivalent to (1|outer/inner) after parsing.
	auto *nested_menu = menu.addMenu(tr("Add as nested grouping factor in..."));
	{
		auto name_s = String(name.toUtf8().constData());
		bool any_eligible = false;
		if (parsed && !parsed->random.empty())
		{
			for (intptr_t i = 0; i < parsed->random.size(); i++)
			{
				auto &rt = parsed->random[i];
				// Skip synthetic groups (already nested) — extending the
				// chain via the GUI is a corner case; users can edit
				// the formula directly for that.
				if (rt.is_synthetic_group) continue;
				// Skip self-nesting (outer == inner is nonsense).
				if (rt.group == name_s) continue;

				auto group_q = QString::fromUtf8(rt.group.data(), (int) rt.group.size());
				auto *action = nested_menu->addAction(group_q);
				action->setData(group_q);
				any_eligible = true;
			}
		}
		if (!any_eligible)
		{
			auto *placeholder = nested_menu->addAction(tr("(no eligible grouping factors in formula)"));
			placeholder->setEnabled(false);
		}
	}

	// Penalized random intercept (GAM): available for categorical columns.
	QAction *re_smooth_action = nullptr;
	QMenu *re_slope_menu = nullptr;
	if (m_analysis->has_source() && !isColumnNumeric(String(name.toUtf8().constData())))
	{
		re_smooth_action = menu.addAction(QStringLiteral("Add smooth for grouping: s(%1, bs=re)").arg(name));

		// Penalized random slope (GAM): submenu listing numeric columns as slope variables.
		re_slope_menu = menu.addMenu(tr("Add smooth for random slope in %1").arg(name));
		auto *dt = m_analysis->data();
		if (dt)
		{
			auto name_s = String(name.toUtf8().constData());
			intptr_t nc = dt->column_count();
			bool has_numeric = false;
			for (intptr_t j = 0; j < nc; j++)
			{
				auto col_name = dt->get_header(j);
				if (col_name == name_s) continue;
				if (!isColumnNumeric(col_name)) continue;

				auto col_q = QString::fromUtf8(col_name.data(), (int)col_name.size());
				auto *action = re_slope_menu->addAction(
					QStringLiteral("s(%1, by=%2, bs=re)").arg(name, col_q));
				action->setData(col_q);
				has_numeric = true;
			}
			if (!has_numeric) {
				auto *placeholder = re_slope_menu->addAction(tr("(no numeric variables)"));
				placeholder->setEnabled(false);
			}
		}
	}

	auto *corr_slope_menu = menu.addMenu(tr("Add correlated slope in..."));
	auto *indep_slope_menu = menu.addMenu(tr("Add independent slope in..."));

	// An independent slope is a term of its own, (0 + x | g), next to the
	// other terms of g. It is offered for numeric columns only: in a term
	// without an intercept a factor has one column per level, which add up
	// to the random intercept, so that (1 | g) + (0 + a | g) is not the model
	// with uncorrelated effects that it seems to be (the engine refuses it:
	// check_random_terms in fitting.cpp).
	const bool indep_numeric = !m_analysis->has_source() || isColumnNumeric(String(name.toUtf8().constData()));
	QStringList indep_groups;

	if (parsed && !parsed->random.empty() && !indep_numeric)
	{
		auto *placeholder = indep_slope_menu->addAction(tr("(numeric variables only: use a correlated slope for a factor)"));
		placeholder->setEnabled(false);
	}

	if (parsed && !parsed->random.empty())
	{
		auto name_s = String(name.toUtf8().constData());

		for (intptr_t i = 0; i < parsed->random.size(); i++)
		{
			auto &rt = parsed->random[i];
			auto group_q = QString::fromUtf8(rt.group.data(), (int)rt.group.size());

			// Correlated slope: check if this variable is already a slope in this term.
			// Only a main-effect (singleton) slope counts; an interaction slope like
			// a:b does not satisfy "a is already a slope".
			auto *corr_action = corr_slope_menu->addAction(group_q);
			bool already_slope = false;
			for (intptr_t s = 0; s < rt.slopes.size(); s++) {
				const auto &st = rt.slopes[s];
				if (st.variables.size() == 1 && st.variables[0] == name_s) {
					already_slope = true;
					break;
				}
			}
			corr_action->setEnabled(!already_slope);
			corr_action->setData(group_q);

			// Independent slope: each grouping factor once, unless the variable
			// is already a slope in one of its terms (the same effect in two
			// terms cannot be estimated).
			if (indep_numeric && !indep_groups.contains(group_q))
			{
				indep_groups.append(group_q);
				bool slope_in_group = false;
				for (intptr_t k = 0; k < parsed->random.size() && !slope_in_group; k++)
				{
					const auto &other = parsed->random[k];
					if (other.group != rt.group) continue;
					for (intptr_t s = 0; s < other.slopes.size(); s++) {
						const auto &st = other.slopes[s];
						if (st.variables.size() == 1 && st.variables[0] == name_s) {
							slope_in_group = true;
							break;
						}
					}
				}
				auto *indep_action = indep_slope_menu->addAction(group_q);
				indep_action->setEnabled(!slope_in_group);
				indep_action->setData(group_q);
			}
		}
	}
	else
	{
		auto *placeholder3 = corr_slope_menu->addAction(tr("(no grouping factors in formula)"));
		placeholder3->setEnabled(false);
		auto *placeholder4 = indep_slope_menu->addAction(tr("(no grouping factors in formula)"));
		placeholder4->setEnabled(false);
	}

	menu.addSeparator();

	// ── Offset ──────────────────────────────────────────────────────

	auto *offset_action = menu.addAction(tr("Add as offset"));
	// Offset is only meaningful for numeric columns.
	if (m_analysis->has_source()) {
		offset_action->setEnabled(isColumnNumeric(String(name.toUtf8().constData())));
	}

	menu.addSeparator();

	// ── Transformation (numeric columns only) ────────────────────────

	QAction *transform_action = nullptr;
	if (m_analysis->has_source() && isColumnNumeric(String(name.toUtf8().constData())))
		transform_action = menu.addAction(tr("Transform..."));

	// ── Reference level ──────────────────────────────────────────────

	QMenu *ref_menu = nullptr;
	if (m_analysis->has_source() && !isColumnNumeric(String(name.toUtf8().constData())))
	{
		ref_menu = menu.addMenu(tr("Set reference level..."));

		// Collect unique levels from the source data.
		auto *dt = m_analysis->data();
		intptr_t nc = dt->column_count();
		intptr_t col = -1;
		auto name_s = String(name.toUtf8().constData());
		for (intptr_t j = 0; j < nc; j++) {
			if (dt->get_header(j) == name_s) { col = j; break; }
		}

		String current_ref = m_analysis->reference_level(name_s);

		// "Default (alphabetical)" option to clear the override.
		auto *default_action = ref_menu->addAction(tr("Default (alphabetical)"));
		default_action->setCheckable(true);
		default_action->setChecked(current_ref.empty());
		default_action->setData(QStringLiteral("__default__"));
		ref_menu->addSeparator();

		if (col >= 0)
		{
			// Collect sorted unique levels.
			std::map<std::string, bool> seen;
			intptr_t nr = dt->row_count();
			for (intptr_t r = 0; r < nr; r++)
			{
				auto cell = dt->get_cell(r, col);
				if (!cell.empty()) {
					seen[std::string(cell.data(), cell.size())] = true;
				}
			}

			for (auto &kv : seen)
			{
				auto qs = QString::fromUtf8(kv.first.c_str(), (int)kv.first.size());
				auto *action = ref_menu->addAction(qs);
				action->setCheckable(true);
				auto level_s = String(kv.first);
				action->setChecked(level_s == current_ref);
				action->setData(qs);
			}
		}
	}

	// ── Order of the levels in plots ─────────────────────────────────

	QAction *order_action = ref_menu ? menu.addAction(tr("Order of the levels in plots…")) : nullptr;

	// ── Contrasts ────────────────────────────────────────────────────

	QAction *treatment_action = nullptr, *sum_action = nullptr;
	if (ref_menu)
	{
		auto *contrast_menu = menu.addMenu(tr("Set contrasts..."));
		const bool sum = m_analysis->sum_contrasts(String(name.toUtf8().constData()));
		treatment_action = contrast_menu->addAction(tr("Treatment (difference from the reference level)"));
		treatment_action->setCheckable(true);
		treatment_action->setChecked(!sum);
		sum_action = contrast_menu->addAction(tr("Sum (deviation from the mean of the levels)"));
		sum_action->setCheckable(true);
		sum_action->setChecked(sum);
	}

	// ── Execute ──────────────────────────────────────────────────────

	auto *chosen = menu.exec(m_column_list->mapToGlobal(pos));
	if (!chosen) return;

	QString action_text = chosen->text();

	if (action_text == tr("Set as response")) {
		setResponse(name);
	}
	else if (chosen == remove_action) {
		removeFromFormula(name);
	}
	else if (transform_action && chosen == transform_action) {
		transformColumn(name);
	}
	else if (action_text == tr("Add as predictor")) {
		addPredictor(name);
	}
	else if (chosen->property("tensor_kind").isValid()) {
		addTensorTerm(name, chosen->property("tensor_other").toString(),
		              chosen->property("tensor_kind").toString(),
		              chosen->property("tensor_main").toBool(),
		              chosen->property("tensor_by").toString());
	}
	else if (smooth_by_menu && chosen->parent() == smooth_by_menu) {
		QString by_var = chosen->data().toString();
		addSmoothTerm(name, 10, by_var);
	}
	else if (smooth_menu && chosen->parent() == smooth_menu) {
		int k_val = chosen->data().toInt();
		if (k_val == -1) {
			// Custom k: prompt user.
			bool ok = false;
			int k_custom = QInputDialog::getInt(this, tr("Basis dimension"),
				tr("Number of knots (k) for s(%1):").arg(name),
				10, 3, 100, 1, &ok);
			if (ok) {
				addSmoothTerm(name, k_custom);
			}
		} else {
			addSmoothTerm(name, k_val);
		}
	}
	else if (action_text == tr("Add as grouping factor")) {
		addRandomIntercept(name);
	}
	else if (chosen->parent() == nested_menu) {
		addNestedGroupingFactor(name, chosen->data().toString());
	}
	else if (re_smooth_action && chosen == re_smooth_action) {
		// Insert s(name, bs=re) — penalized random intercept for GAM.
		QString quoted = quoteIfNeeded(name);
		QString term = QStringLiteral("s(") + quoted + QStringLiteral(", bs=re)");
		appendFormulaTerm(term);
	}
	else if (re_slope_menu && chosen->parent() == re_slope_menu) {
		// Insert s(name, by=slope_var, bs=re) — penalized random slope for GAM.
		QString quoted = quoteIfNeeded(name);
		QString by_var = quoteIfNeeded(chosen->data().toString());
		QString term = QStringLiteral("s(") + quoted + QStringLiteral(", by=") + by_var + QStringLiteral(", bs=re)");
		appendFormulaTerm(term);
	}
	else if (chosen->parent() == interaction_menu) {
		addInteraction(name, chosen->text(), true);
	}
	else if (chosen->parent() == interaction_only_menu) {
		addInteraction(name, chosen->text(), false);
	}
	else if (chosen->parent() == corr_slope_menu) {
		addRandomSlope(name, chosen->data().toString(), true);
	}
	else if (chosen->parent() == indep_slope_menu) {
		addRandomSlope(name, chosen->data().toString(), false);
	}
	else if (chosen == offset_action) {
		// Insert offset(name) into the formula.
		QString quoted = quoteIfNeeded(name);
		QString term = QStringLiteral("offset(") + quoted + QStringLiteral(")");
		QString text = m_formula_edit->text().trimmed();
		if (text.isEmpty()) {
			m_formula_edit->setText(QStringLiteral("~ ") + term);
		} else if (!text.contains('~')) {
			m_formula_edit->setText(text + QStringLiteral(" ~ ") + term);
		} else {
			// Remove any existing offset() term before adding the new one.
			static QRegularExpression offset_re(QStringLiteral(R"(\+?\s*offset\([^)]*\)\s*)"));
			QString rhs = text.mid(text.indexOf('~') + 1);
			rhs.replace(offset_re, QStringLiteral(" "));
			rhs = rhs.trimmed();
			while (rhs.endsWith('+')) rhs = rhs.left(rhs.size() - 1).trimmed();   // incomplete "y ~ a +"
			QString lhs = text.left(text.indexOf('~') + 1);
			if (rhs.isEmpty() || rhs == QStringLiteral("1")) {
				m_formula_edit->setText(lhs + QStringLiteral(" ") + term);
			} else {
				// Strip leading '+' that might be left after removal.
				if (rhs.startsWith('+')) rhs = rhs.mid(1).trimmed();
				m_formula_edit->setText(lhs + QStringLiteral(" ") + rhs + QStringLiteral(" + ") + term);
			}
		}
		m_formula_edit->setFocus();
		m_formula_edit->setCursorPosition(m_formula_edit->text().length());
	}
	else if (ref_menu && chosen->parent() == ref_menu) {
		auto name_s = String(name.toUtf8().constData());
		if (chosen->data().toString() == QStringLiteral("__default__"))
			m_analysis->clear_reference_level(name_s);
		else
			m_analysis->set_reference_level(name_s, String(chosen->data().toString().toUtf8().constData()));
	}
	else if (order_action && chosen == order_action) {
		orderLevels({ { name, LevelOrderDialog::levelsOf(*m_analysis->data(), name) } }, QString());
	}
	else if (chosen == treatment_action || chosen == sum_action) {
		m_analysis->set_sum_contrasts(String(name.toUtf8().constData()), chosen == sum_action);
		QString detail = item->data(ColumnDetailRole).toString();
		if (detail.endsWith(sumContrastsMark())) detail.chop(sumContrastsMark().size());
		if (chosen == sum_action) detail += sumContrastsMark();
		item->setData(ColumnDetailRole, detail);
	}
}

void AnalysisView::setResponse(const QString &name)
{
	QString quoted = quoteIfNeeded(name);
	QString text = m_formula_edit->text().trimmed();
	int tilde = text.indexOf('~');
	if (tilde >= 0) {
		// Keep the existing RHS, but if it's empty put an explicit intercept.
		QString rhs = text.mid(tilde + 1).trimmed();
		if (rhs.isEmpty())
			m_formula_edit->setText(quoted + QStringLiteral(" ~ 1"));
		else
			m_formula_edit->setText(quoted + QStringLiteral(" ~ ") + rhs);
	} else {
		m_formula_edit->setText(quoted + QStringLiteral(" ~ 1"));
	}
	m_formula_edit->setFocus();
	m_formula_edit->setCursorPosition(m_formula_edit->text().length());
}

void AnalysisView::addPredictor(const QString &name)
{
	QString quoted = quoteIfNeeded(name);
	if (m_formula_edit->text().trimmed().isEmpty()) {
		// No formula yet: set as response with explicit intercept.
		m_formula_edit->setText(quoted + QStringLiteral(" ~ 1"));
		m_formula_edit->setFocus();
		m_formula_edit->setCursorPosition(m_formula_edit->text().length());
		return;
	}
	appendFormulaTerm(quoted);
}

bool AnalysisView::formulaHasMainEffect(const QString &name)
{
	if (auto parsed = tryParseFormula())
	{
		String name_s(name.toUtf8().constData());
		for (intptr_t i = 0; i < parsed->fixed.size(); i++)
		{
			auto &ft = parsed->fixed[i];
			if (ft.variables.size() == 1 && ft.variables[0] == name_s) return true;
		}
		return false;
	}
	// Incomplete formula: look for the (quoted) name as a whole word on the
	// right-hand side, outside function calls such as s(...).
	QString text = m_formula_edit->text();
	int tilde = text.indexOf('~');
	QString rhs = tilde >= 0 ? text.mid(tilde + 1) : QString();
	QString depth0;
	int depth = 0;
	for (QChar c : rhs)
	{
		if (c == '(') depth++;
		else if (c == ')') depth--;
		else if (depth == 0) depth0 += c;
	}
	QRegularExpression word(QStringLiteral("(^|[^A-Za-z0-9_.'])%1($|[^A-Za-z0-9_.'])")
	                            .arg(QRegularExpression::escape(quoteIfNeeded(name))));
	return word.match(depth0).hasMatch();
}

void AnalysisView::addSmoothTerm(const QString &name, int k, const QString &by)
{
	QString quoted = quoteIfNeeded(name);
	QString term = QStringLiteral("s(") + quoted;
	if (!by.isEmpty()) {
		term += QStringLiteral(", by=") + quoteIfNeeded(by);
	}
	if (k != 10) {
		term += QStringLiteral(", k=%1").arg(k);
	}
	term += QStringLiteral(")");
	// A by-factor smooth is centred: the factor's main effect carries the
	// level means, so add it if the formula lacks it.
	if (!by.isEmpty() && !formulaHasMainEffect(by)) {
		term = quoteIfNeeded(by) + QStringLiteral(" + ") + term;
	}

	appendFormulaTerm(term);
}

void AnalysisView::appendFormulaTerm(const QString &term)
{
	QString text = m_formula_edit->text().trimmed();
	while (text.endsWith('+')) text = text.left(text.size() - 1).trimmed();   // incomplete "y ~ a +"
	if (text.isEmpty()) {
		m_formula_edit->setText(QStringLiteral("~ ") + term);
	} else if (!text.contains('~')) {
		m_formula_edit->setText(text + QStringLiteral(" ~ ") + term);
	} else {
		QString rhs = text.mid(text.indexOf('~') + 1).trimmed();
		if (rhs.isEmpty() || rhs == QStringLiteral("1")) {
			QString lhs = text.left(text.indexOf('~') + 1);
			m_formula_edit->setText(lhs + QStringLiteral(" ") + term);
		} else {
			m_formula_edit->setText(text + QStringLiteral(" + ") + term);
		}
	}
	m_formula_edit->setFocus();
	m_formula_edit->setCursorPosition(m_formula_edit->text().length());
}

void AnalysisView::addTensorTerm(const QString &x, const QString &z, const QString &kind,
                                 bool with_main_effects, const QString &by)
{
	auto parsed = tryParseFormula();
	if (!parsed)
	{
		// Not a complete formula yet: append the terms as text.
		QString qx = quoteIfNeeded(x), qz = quoteIfNeeded(z);
		QString term = kind + QStringLiteral("(") + qx + QStringLiteral(", ") + qz;
		if (!by.isEmpty()) term += QStringLiteral(", by=") + quoteIfNeeded(by);
		term += QStringLiteral(")");
		if (with_main_effects)
		{
			QString by_arg = by.isEmpty() ? QString() : QStringLiteral(", by=") + quoteIfNeeded(by);
			term = QStringLiteral("s(%1%3) + s(%2%3) + ").arg(qx, qz, by_arg) + term;
		}
		if (!by.isEmpty() && !formulaHasMainEffect(by))
			term = quoteIfNeeded(by) + QStringLiteral(" + ") + term;   // level means (see addSmoothTerm)
		appendFormulaTerm(term);
		return;
	}

	String xs(x.toUtf8().constData()), zs(z.toUtf8().constData()), bys(by.toUtf8().constData());
	auto has = [](const Array<String> &vars, const String &v) {
		for (intptr_t i = 0; i < vars.size(); i++) if (vars[i] == v) return true;
		return false;
	};

	// Remove the terms the new one would overlap with (the fitter refuses
	// them, see fitting.cpp): a te() contains the main effects of x and z
	// and their interaction, so any other spline smooth of x or z, and any
	// ti() of x and/or z only, goes; a ti() with s(x) + s(z) cannot sit next
	// to a te() of x or z, and a ti() alone not inside a te() of both.
	for (intptr_t i = parsed->smooth.size() - 1; i >= 0; i--)
	{
		auto &st = parsed->smooth[i];
		if (st.basis == "re" || st.is_factor_smooth()) continue;
		auto cov = st.covariates();
		bool touches = has(cov, xs) || has(cov, zs);
		bool drop = false;
		if (kind == QStringLiteral("te"))
		{
			if (st.basis == "ti") {
				bool inside = true;
				for (intptr_t v = 0; v < cov.size(); v++) inside = inside && (cov[v] == xs || cov[v] == zs);
				drop = inside;
			} else {
				drop = touches;
			}
		}
		else if (st.basis == "te")
		{
			drop = with_main_effects ? touches : (has(cov, xs) && has(cov, zs));
		}
		if (drop) parsed->smooth.remove_at(i);
	}

	auto add_smooth = [&](stats::SmoothTerm st) {
		for (intptr_t i = 0; i < parsed->smooth.size(); i++)
			if (parsed->smooth[i] == st) return;   // already there
		parsed->smooth.append(std::move(st));
	};
	if (with_main_effects)
	{
		for (auto &v : { xs, zs })
		{
			bool present = false;
			for (intptr_t i = 0; i < parsed->smooth.size(); i++)
			{
				auto &st = parsed->smooth[i];
				if (!st.is_tensor() && st.basis != "re" && !st.is_factor_smooth() && st.variable == v && st.by == bys)
					present = true;
			}
			if (!present)
			{
				// Same by-variable as the interaction: a by-factor ti() goes
				// with by-factor main effects.
				stats::SmoothTerm s;
				s.variable = v;
				s.by = bys;
				add_smooth(std::move(s));
			}
		}
	}

	// By-factor smooths are centred: the factor's main effect carries the
	// level means, so add it if the formula lacks it.
	if (!bys.empty())
	{
		bool has_main = false;
		for (intptr_t i = 0; i < parsed->fixed.size(); i++)
			if (parsed->fixed[i].variables.size() == 1 && parsed->fixed[i].variables[0] == bys) has_main = true;
		if (!has_main) parsed->fixed.append(stats::FixedTerm(bys));
	}

	stats::SmoothTerm t;
	t.basis = String(kind.toUtf8().constData());
	t.margins.append(xs);
	t.margins.append(zs);
	t.margin_k.append(5);
	t.margin_k.append(5);
	t.variable = xs;
	t.variable.append(",");
	t.variable.append(zs);
	t.by = bys;
	add_smooth(std::move(t));

	applyFormula(*parsed);
}

void AnalysisView::addRandomIntercept(const QString &name)
{
	QString quoted = quoteIfNeeded(name);
	QString term = QStringLiteral("(1 | ") + quoted + QStringLiteral(")");
	appendFormulaTerm(term);
}

// Append a nested random-effects term: (1 | outer:inner). This is
// the bare-colon synthetic-group form, semantically equivalent to
// the lme4 slash-sugar (1|outer/inner). The existing (1|outer)
// term (if any) is left untouched, so the resulting model is
//   ... + (1|outer) + (1|outer:inner)
// which is exactly how (1|outer/inner) desugars at parse time.
//
// If the outer term has random slopes — e.g. (1+time|outer) — the
// slopes are NOT propagated onto the synthetic group. lme4-style
// (1+time|outer/inner) would propagate, but slopes on a synthetic
// group require multiple obs per (outer, inner) cell to estimate
// and that's rarely what the user wants. If propagation is desired,
// edit the formula directly to use the slash form.
void AnalysisView::addNestedGroupingFactor(const QString &inner, const QString &outer)
{
	QString inner_q = quoteIfNeeded(inner);
	QString outer_q = quoteIfNeeded(outer);
	QString term = QStringLiteral("(1 | ") + outer_q + QStringLiteral(":") + inner_q + QStringLiteral(")");
	appendFormulaTerm(term);
}

void AnalysisView::addInteraction(const QString &name, const QString &other, bool withMainEffects)
{
	if (withMainEffects)
	{
		// Parse-modify-regenerate: produce "a * b" by ensuring both main effects
		// and the interaction are present, then collapsing to * notation.
		auto parsed = tryParseFormula();
		if (!parsed) {
			// No valid formula yet — just write "name * other".
			appendFormulaTerm(quoteIfNeeded(name) + QStringLiteral(" * ") + quoteIfNeeded(other));
			return;
		}

		auto name_s = String(name.toUtf8().constData());
		auto other_s = String(other.toUtf8().constData());

		// Remove existing main effects of both variables (if present),
		// since * will re-introduce them.
		auto &fixed = parsed->fixed;
		for (intptr_t i = fixed.size() - 1; i >= 0; i--)
		{
			if (fixed[i].variables.size() == 1 &&
			    (fixed[i].variables[0] == name_s || fixed[i].variables[0] == other_s))
			{
				fixed.remove_at(i);
			}
		}

		// Also remove any existing a:b interaction (will be re-added by *).
		for (intptr_t i = fixed.size() - 1; i >= 0; i--)
		{
			if (fixed[i].variables.size() == 2)
			{
				auto &v = fixed[i].variables;
				if ((v[0] == name_s && v[1] == other_s) ||
				    (v[0] == other_s && v[1] == name_s))
				{
					fixed.remove_at(i);
				}
			}
		}

		// Add both main effects + interaction (the formula serialiser will
		// produce "a + b + a:b"; the user sees the expanded form, which is
		// unambiguous and correct).
		stats::FixedTerm ft_a;
		ft_a.variables.append(name_s);
		fixed.append(std::move(ft_a));

		stats::FixedTerm ft_b;
		ft_b.variables.append(other_s);
		fixed.append(std::move(ft_b));

		stats::FixedTerm ft_ab;
		ft_ab.variables.append(name_s);
		ft_ab.variables.append(other_s);
		fixed.append(std::move(ft_ab));

		applyFormula(*parsed);
	}
	else
	{
		// Interaction-only (a:b) — simple append.
		QString quoted_name = quoteIfNeeded(name);
		QString quoted_other = quoteIfNeeded(other);
		QString term = quoted_name + QStringLiteral(":") + quoted_other;
		appendFormulaTerm(term);
	}
}

void AnalysisView::addRandomSlope(const QString &variable, const QString &group, bool correlated)
{
	auto parsed = tryParseFormula();
	if (!parsed) return;

	auto var_s = String(variable.toUtf8().constData());
	auto group_s = String(group.toUtf8().constData());

	// Find the existing RandomTerm with matching group.
	for (intptr_t i = 0; i < parsed->random.size(); i++)
	{
		if (parsed->random[i].group != group_s) continue;

		auto &rt = parsed->random[i];

		if (correlated)
		{
			// Add the slope to the existing term: (1 | group) → (1 + X | group).
			// This estimates the correlation between intercept and slope.
			rt.slopes.append(stats::FixedTerm(var_s));
		}
		else
		{
			// Add a separate term, so that the new slope is not correlated
			// with the effects of the existing terms, which are kept:
			// (1 | group) → (1 | group) + (0 + X | group).
			stats::RandomTerm new_rt;
			new_rt.group = group_s;
			new_rt.is_synthetic_group = rt.is_synthetic_group;
			new_rt.slopes.append(stats::FixedTerm(var_s));
			new_rt.intercept = false;
			parsed->random.append(std::move(new_rt));
		}
		break;
	}

	applyFormula(*parsed);
}

void AnalysisView::removeFromFormula(const QString &name)
{
	auto parsed = tryParseFormula();
	if (!parsed) return;

	auto name_s = String(name.toUtf8().constData());

	// Remove from response.
	if (parsed->response == name_s) {
		parsed->response = String();
	}

	// Remove from fixed effects: remove any term that contains this variable,
	// plus remove any interaction terms that reference it.
	for (intptr_t i = parsed->fixed.size() - 1; i >= 0; i--)
	{
		auto &ft = parsed->fixed[i];
		bool contains = false;
		for (intptr_t j = 0; j < ft.variables.size(); j++) {
			if (ft.variables[j] == name_s) { contains = true; break; }
		}
		if (contains) {
			parsed->fixed.remove_at(i);
		}
	}

	// Remove from random effects: remove the variable as a slope.
	// If it's the grouping factor, remove the entire term.
	for (intptr_t i = parsed->random.size() - 1; i >= 0; i--)
	{
		auto &rt = parsed->random[i];

		if (rt.group == name_s) {
			parsed->random.remove_at(i);
			continue;
		}

		// Remove as slope: drop any slope that mentions this variable, whether
		// as a main effect or as a component of an interaction. Mirrors the
		// fixed-side removal logic above.
		for (intptr_t s = rt.slopes.size() - 1; s >= 0; s--) {
			const auto &st = rt.slopes[s];
			bool contains_s = false;
			for (intptr_t v = 0; v < st.variables.size(); v++) {
				if (st.variables[v] == name_s) { contains_s = true; break; }
			}
			if (contains_s) {
				rt.slopes.remove_at(s);
			}
		}

		// If the term has no intercept and no slopes, restore the intercept
		// rather than dropping the random effect entirely.
		if (!rt.intercept && rt.slopes.empty()) {
			rt.intercept = true;
		}
	}

	// Remove smooth terms referencing this variable (as main covariate or by-variable).
	for (intptr_t i = parsed->smooth.size() - 1; i >= 0; i--)
	{
		auto cov = parsed->smooth[i].covariates();
		bool mentions = false;
		for (intptr_t v = 0; v < cov.size(); v++) mentions = mentions || cov[v] == name_s;
		mentions = mentions || parsed->smooth[i].factor == name_s;   // the factor of a random smooth
		if (mentions) {
			// s(x), or a te()/ti() with x among its variables, or s(x, g, bs=fs) for x or g.
			parsed->smooth.remove_at(i);
		}
		else if (parsed->smooth[i].by == name_s) {
			// The by-variable is being removed: drop the entire term.
			// For bs=re slopes, the intercept term s(group, bs=re) remains.
			// For bs=cr by-factor, the plain smooth s(x) may already exist.
			parsed->smooth.remove_at(i);
		}
	}

	// Remove offset if this variable is the offset.
	if (parsed->offset == name_s) {
		parsed->offset = String();
	}

	applyFormula(*parsed);
}

std::optional<stats::Formula> AnalysisView::tryParseFormula()
{
	auto bytes = m_formula_edit->text().trimmed().toUtf8();
	if (bytes.isEmpty()) return std::nullopt;
	// "~ a + b", without a response (see applyFormula), is not a model but can still be edited from the list of columns.
	// The parser requires a response: read the formula with a name that is not a column, and remove it.
	const bool no_response = bytes.startsWith('~');
	if (no_response) bytes.prepend("' ' ");
	try {
		auto formula = stats::Formula::parse(String(bytes.constData(), bytes.size()));
		if (no_response) formula.response = String();
		return formula;
	}
	catch (...) {
		return std::nullopt;
	}
}

void AnalysisView::applyFormula(const stats::Formula &formula)
{
	auto s = formula.to_string();
	auto text = QString::fromUtf8(s.data(), (int)s.size());
	if (formula.response.empty())
	{
		// The response was removed: "~ a + b" instead of "'' ~ a + b". If there are no terms either, nothing is left
		// of the formula, and the next column that is double-clicked is the response, as in a new analysis.
		const bool no_terms = formula.intercept && formula.fixed.empty() && formula.smooth.empty() &&
		                      formula.random.empty() && formula.offset.empty();
		text = no_terms ? QString() : text.mid(text.indexOf('~'));
	}
	m_formula_edit->setText(text);
	m_formula_edit->setFocus();
	m_formula_edit->setCursorPosition(m_formula_edit->text().length());
}

void AnalysisView::updateColumnMarkers()
{
	QSet<QString> used;
	auto text = m_formula_edit->text();

	if (!text.isEmpty())
	{
		// Robust approach: instead of parsing the formula grammar (which fails on
		// incomplete input), scan the raw text for occurrences of known column names.
		// This works regardless of whether the formula is syntactically complete.

		auto is_ident_char = [](QChar c) {
			return c.isLetterOrNumber() || c == '_' || c == '.';
		};

		for (int i = 0; i < m_column_list->count(); i++)
		{
			QString col = m_column_list->item(i)->text();

			// Check for the column name as a whole word in the formula text.
			// It may appear bare or in single quotes.
			QString quoted = QStringLiteral("'") + col + QStringLiteral("'");

			if (text.contains(quoted))
			{
				used.insert(col);
				continue;
			}

			int pos = text.indexOf(col);
			while (pos >= 0)
			{
				int end = pos + col.length();
				// Word boundary: the char before and after must not be part of an identifier.
				bool left_ok  = (pos == 0) || !is_ident_char(text[pos - 1]);
				bool right_ok = (end >= text.length()) || !is_ident_char(text[end]);
				if (left_ok && right_ok) {
					used.insert(col);
					break;
				}
				pos = text.indexOf(col, pos + 1);
			}
		}
	}

	for (int i = 0; i < m_column_list->count(); i++) {
		auto *item = m_column_list->item(i);
		bool in_formula = used.contains(item->text());
		item->setData(ColumnInFormulaRole, in_formula);
		// What the check mark means (the list's own tooltip says how to use it).
		item->setToolTip(in_formula ? tr("Used in the formula") + QLatin1Char('\n') +
		                              tr("Double-click to add to formula; right-click for options")
		                            : QString());
	}
}

} // namespace phonometrica
