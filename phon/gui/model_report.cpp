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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <numeric>
#include <set>
#include <QCoreApplication>
#include <QLocale>
#include <boost/math/distributions/normal.hpp>
#include <boost/math/distributions/students_t.hpp>
#include <phon/analysis/emmeans.hpp>
#include <phon/analysis/formula.hpp>
#include <phon/analysis/prior.hpp>
#include <phon/analysis/predict.hpp>
#include <phon/gui/model_report.hpp>

namespace phonometrica {

namespace {

QString tr(const char *text)
{
	return QCoreApplication::translate("ModelReport", text);
}

QString qs(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

// A real minus sign for negative numbers.
QString withMinus(QString s)
{
	if (s.startsWith(QLatin1Char('-')))
		s.replace(0, 1, QChar(0x2212));
	return s;
}

QString num(double v, int decimals)
{
	if (!std::isfinite(v))
		return QStringLiteral("—");
	static const QLocale english(QLocale::English);
	return withMinus(english.toString(v, 'f', decimals));
}

// A number of parameters: whole, or with one decimal (the effective degrees of freedom of a GAM).
QString parameterCount(double k)
{
	return num(k, k == std::round(k) ? 0 : 1);
}

QString integer(intptr_t v)
{
	static const QLocale english(QLocale::English);
	return english.toString(qlonglong(v));
}

// Decimals for numbers whose largest magnitude is `maxabs`: 712.4, 25.31, 0.512.
int decimalsFor(double maxabs)
{
	if (!(maxabs > 0) || !std::isfinite(maxabs))
		return 2;
	int d = 2 - int(std::floor(std::log10(maxabs)));
	return std::clamp(d, 1, 4);
}

// p-values in the APA style: "< .001", ".042", ".515".
QString pText(double p)
{
	if (!std::isfinite(p)) return QStringLiteral("—");
	if (p < 0.001) return QStringLiteral("< .001");
	// Three decimals, or more when rounding would put p on the other side of .05 (.04997 is not ".050").
	QString s;
	for (int d = 3; d <= 6; d++)
	{
		s = QString::number(p, 'f', d);
		if ((p < 0.05) == (s.toDouble() < 0.05)) break;
	}
	if (s.startsWith(QLatin1String("0."))) s.remove(0, 1);
	return s;
}

// "p < .001" or "p = .515".
QString pPhrase(double p)
{
	QString t = pText(p);
	return t.startsWith(QLatin1Char('<')) ? QStringLiteral("p ") + t : QStringLiteral("p = ") + t;
}

QString pdText(double pd)
{
	if (!std::isfinite(pd)) return QStringLiteral("—");
	if (pd >= 0.9995) return QStringLiteral("> 99.9%");
	return QString::number(pd * 100, 'f', 1) + QLatin1Char('%');
}

QString response(const stats::Model &m)
{
	QString f = qs(m.formula);
	int i = f.indexOf(QLatin1Char('~'));
	return i > 0 ? f.left(i).trimmed() : QString();
}

QString modelKind(const stats::Model &m)
{
	const bool mixed = m.has_random_effects();
	if (m.has_smooth_terms())
		return mixed ? tr("Generalized additive mixed model") : tr("Generalized additive model");
	if (m.is_gaussian())
		return mixed ? tr("Linear mixed model") : tr("Linear model");
	if (m.is_student())
		return mixed ? tr("Robust linear mixed model") : tr("Robust linear model");
	return mixed ? tr("Generalized linear mixed model") : tr("Generalized linear model");
}

QString outcomeText(const stats::Model &m)
{
	if (m.is_gaussian()) return tr("continuous (Gaussian)");
	if (m.is_student()) return tr("continuous, robust (Student t)");
	if (m.family == "binomial") return tr("binary (binomial)");
	if (m.family == "poisson") return tr("count (Poisson)");
	if (m.is_negbin()) return tr("count (negative binomial)");
	if (m.is_beta()) return tr("proportion (beta)");
	return qs(m.family);
}

QString estimationText(const stats::Model &m)
{
	if (m.is_bayesian()) return tr("Bayesian (approximate)");
	QString label = QString::fromUtf8(m.estimation_label());
	const QString prefix = QStringLiteral("Frequentist (");
	if (label.startsWith(prefix) && label.endsWith(QLatin1Char(')')))
		label = label.mid(prefix.size(), label.size() - prefix.size() - 1);
	return label;
}

// The scale of the estimates when the link is not the identity, e.g. "log-odds scale".
QString scaleText(const stats::Model &m)
{
	if (m.link == "identity") return {};
	if (m.link == "logit") return tr("log-odds scale");
	if (m.link == "log") return tr("log scale");
	if (m.link == "probit") return tr("probit scale");
	return tr("%1 scale").arg(qs(m.link));
}

QString referenceLevel(const stats::Model &m, const QString &variable)
{
	for (intptr_t i = 0; i < m.variable_info.size(); i++)
	{
		auto &vi = m.variable_info[i];
		if (!vi.numeric && !vi.levels.empty() && qs(vi.name) == variable)
			return qs(vi.levels[0]);
	}
	return {};
}

// True when the main effect of a factor is coded by one indicator column per
// level (a formula without intercept, such as y ~ 0 + vowel): its columns are
// then the means of the levels, not contrasts with a reference level.
bool mainEffectIsIndicator(const stats::Model &m, const QString &variable)
{
	QString ref = referenceLevel(m, variable);
	if (ref.isEmpty()) return false;
	QString col = variable + QLatin1Char('[') + ref + QLatin1Char(']');
	for (intptr_t j = 0; j < m.coef_names.size(); j++)
		if (qs(m.coef_names[j]) == col) return true;
	return false;
}

// Factors with sum contrasts: the level of a column such as "vowel[i-mean]", from the text between the brackets;
// empty if the column is not a sum contrast of the variable.
QString sumContrastLevel(const stats::Model &m, const QString &variable, const QString &bracketed)
{
	for (intptr_t i = 0; i < m.variable_info.size(); i++)
	{
		auto &vi = m.variable_info[i];
		if (!vi.sum_contrasts || qs(vi.name) != variable) continue;
		const QString column = variable + QLatin1Char('[') + bracketed + QLatin1Char(']');
		for (intptr_t k = 1; k < vi.levels.size(); k++)
			if (qs(stats::factor_column_name(vi.name, vi.levels[k], true)) == column) return qs(vi.levels[k]);
	}
	return {};
}

// "vowel" + "i vs a" for "vowel[i]", "i vs mean" for "vowel[i-mean]"; "vowel × context" + "i, coronal" for an
// interaction.
struct TermLabel
{
	QString main, sub;
	bool intercept = false;
};

QString variableUnit(const stats::Model &m, const QString &variable)
{
	for (intptr_t i = 0; i < m.variable_info.size(); i++)
		if (m.variable_info[i].numeric && qs(m.variable_info[i].name) == variable)
			return qs(m.variable_info[i].unit.unit);
	return {};
}

TermLabel termLabel(const stats::Model &m, const QString &name)
{
	TermLabel t;
	if (name == QLatin1String("Intercept") || name == QLatin1String("(Intercept)"))
	{
		t.intercept = true;
		t.main = tr("Intercept");
		QStringList refs;
		for (intptr_t i = 0; i < m.variable_info.size(); i++)
		{
			auto &vi = m.variable_info[i];
			if (vi.numeric || vi.levels.empty()) continue;
			if (vi.sum_contrasts)
				refs << tr("mean of %1").arg(qs(vi.name));   // the unweighted mean of the levels
			else
				refs << qs(vi.name) + QLatin1Char(' ') + qs(vi.levels[0]);
		}
		if (!refs.isEmpty())
			t.sub = tr("at %1").arg(refs.join(QStringLiteral(", ")));
		return t;
	}

	// Split on ':' outside brackets (levels may contain colons).
	QStringList parts;
	int depth = 0, start = 0;
	for (int i = 0; i < name.size(); i++)
	{
		QChar c = name[i];
		if (c == QLatin1Char('[') || c == QLatin1Char('(')) depth++;
		else if (c == QLatin1Char(']') || c == QLatin1Char(')')) depth--;
		else if (c == QLatin1Char(':') && depth == 0)
		{
			parts << name.mid(start, i - start);
			start = i + 1;
		}
	}
	parts << name.mid(start);

	QStringList names, levels;
	bool sum_contrast = false;
	for (auto &part : parts)
	{
		int b = part.indexOf(QLatin1Char('['));
		if (b > 0 && part.endsWith(QLatin1Char(']')))
		{
			names << part.left(b);
			QString level = part.mid(b + 1, part.size() - b - 2);
			const QString deviating = sumContrastLevel(m, names.last(), level);
			sum_contrast = !deviating.isEmpty();
			levels << (sum_contrast ? tr("%1 vs mean").arg(deviating) : level);
		}
		else
			names << part;
	}

	if (parts.size() == 1)
	{
		t.main = names.first();
		if (!levels.isEmpty())
		{
			QString ref = referenceLevel(m, names.first());
			t.sub = ref.isEmpty() || sum_contrast || mainEffectIsIndicator(m, names.first())
			            ? levels.first() : tr("%1 vs %2").arg(levels.first(), ref);
		}
		else
		{
			QString unit = variableUnit(m, names.first());
			if (!unit.isEmpty()) t.sub = tr("per %1").arg(unit);
		}
		return t;
	}
	t.main = names.join(QStringLiteral(" × "));
	t.sub = levels.join(QStringLiteral(", "));
	return t;
}

// Round tick step: 1, 2 or 5 × 10^k.
double niceStep(double raw)
{
	if (!(raw > 0)) return 1;
	double e = std::floor(std::log10(raw));
	double f = raw / std::pow(10, e);
	double nf = f < 1.5 ? 1 : f < 3 ? 2 : f < 7 ? 5 : 10;
	return nf * std::pow(10, e);
}

std::vector<double> niceTicks(double lo, double hi)
{
	std::vector<double> ticks;
	double step = niceStep((hi - lo) / 4);
	for (double v = std::ceil(lo / step) * step; v <= hi + step * 1e-6; v += step)
		ticks.push_back(std::abs(v) < step * 1e-9 ? 0.0 : v);
	return ticks;
}

// ── Formulas ───────────────────────────────────────────────────────────────────

struct SplitFormula
{
	QString lhs;
	QStringList terms;
};

SplitFormula splitFormula(const QString &formula)
{
	SplitFormula f;
	int tilde = formula.indexOf(QLatin1Char('~'));
	f.lhs = tilde > 0 ? formula.left(tilde).trimmed() : QString();
	QString rhs = tilde >= 0 ? formula.mid(tilde + 1) : formula;
	int depth = 0, start = 0;
	for (int i = 0; i <= rhs.size(); i++)
	{
		if (i < rhs.size())
		{
			QChar c = rhs[i];
			if (c == QLatin1Char('(') || c == QLatin1Char('[')) { depth++; continue; }
			if (c == QLatin1Char(')') || c == QLatin1Char(']')) { depth--; continue; }
			if (c != QLatin1Char('+') || depth != 0) continue;
		}
		QString term = rhs.mid(start, i - start).simplified();
		if (!term.isEmpty()) f.terms << term;
		start = i + 1;
	}
	return f;
}

QString normalized(QString term)
{
	term.remove(QLatin1Char(' '));
	return term;
}

// Terms of `formula` that `reference` does not have.
QStringList addedTerms(const QString &formula, const QString &reference)
{
	auto f = splitFormula(formula), r = splitFormula(reference);
	std::set<QString> ref;
	for (auto &t : r.terms) ref.insert(normalized(t));
	QStringList added;
	for (auto &t : f.terms)
		if (!ref.count(normalized(t))) added << t;
	return added;
}

// The formula as pieces, the terms not in `reference` highlighted (none if `reference` is empty).
std::vector<std::pair<QString, bool>> formulaPieces(const QString &formula, const QString &reference)
{
	auto f = splitFormula(formula);
	std::set<QString> ref;
	if (!reference.isEmpty())
		for (auto &t : splitFormula(reference).terms) ref.insert(normalized(t));
	std::vector<std::pair<QString, bool>> pieces;
	pieces.emplace_back(f.lhs + QStringLiteral(" ~ "), false);
	for (int i = 0; i < f.terms.size(); i++)
	{
		QString sep = i > 0 ? QStringLiteral("+ ") : QString();
		bool added = !reference.isEmpty() && !ref.count(normalized(f.terms[i]));
		if (added)
			pieces.emplace_back(sep + f.terms[i], true);
		else
			pieces.emplace_back(sep + f.terms[i] + QLatin1Char(' '), false);
	}
	return pieces;
}

// The reliability of LOO-IC and WAIC (Pareto k or, without draws, the flagged observations; pointwise p_WAIC), one
// chip per model; nothing for a model without either.
ReportBlockPtr reliabilityCard(const std::vector<const stats::Model *> &models, const QStringList &labels)
{
	std::vector<ChipsBlock::Chip> chips;
	bool with_k = false, with_flags = false;
	for (size_t i = 0; i < models.size(); i++)
	{
		const auto d = stats::loo_diagnostics(*models[i]);
		if (d.n == 0 && d.n_flagged_of > 0)
		{
			with_flags = true;
			// Without draws (mixed models): flagged observations in place of k.
			QStringList value;
			value << (!std::isfinite(models[i]->loo_ic) ? tr("LOO-IC could not be computed")
			          : d.flagged > 0 ? tr("%1 of %2 observations flagged").arg(d.flagged).arg(d.n_flagged_of)
			                        : tr("reliable (no observation flagged)"));
			if (d.p_waic_above > 0)
				value << tr("%1 with p_WAIC > 0.4").arg(d.p_waic_above);
			chips.push_back({labels[int(i)], value.join(QStringLiteral(", ")),
			                 tr("LOO-IC computed without draws: an observation is flagged when its leave-one-out value may "
			                    "be unreliable. Look at these observations. WAIC may be unreliable when the p_WAIC of an "
			                    "observation is above 0.4.")});
			continue;
		}
		if (d.n == 0) continue;
		with_k = true;
		const QString threshold = num(d.k_threshold, 2);
		QStringList value;
		value << (d.k_above > 0 ? tr("%1 of %2 observations with k > %3").arg(d.k_above).arg(d.n).arg(threshold)
		                        : tr("reliable (all k < %1)").arg(threshold));
		if (d.p_waic_above > 0)
			value << tr("%1 with p_WAIC > 0.4").arg(d.p_waic_above);
		chips.push_back({labels[int(i)], value.join(QStringLiteral(", ")),
		                 tr("Pareto k diagnostic of PSIS-LOO: above %1, LOO-IC may be unreliable, and so may WAIC. Look at "
		                    "these observations. WAIC may also be unreliable when the p_WAIC of an observation is above 0.4.")
		                         .arg(threshold)});
	}
	if (chips.empty()) return nullptr;
	std::vector<ReportBlockPtr> children;
	children.push_back(std::make_unique<ChipsBlock>(std::move(chips)));
	const QString sub = !with_flags ? tr("Pareto k diagnostic") : with_k ? tr("Pareto k and flagged observations")
	                                                                     : tr("Flagged observations");
	return std::make_unique<CardBlock>(tr("Reliability of LOO-IC"), sub, std::move(children));
}

} // namespace


QString formulaDifference(const QString &formula, const QString &reference)
{
	if (splitFormula(formula).lhs != splitFormula(reference).lhs)
		return {};
	QStringList added = addedTerms(formula, reference);
	return added.isEmpty() ? QString() : QStringLiteral("+ ") + added.join(QStringLiteral(" + "));
}


// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
//  Model summary
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

std::vector<ReportBlockPtr> buildModelReport(const stats::Model &m, const QString &label, const ModelReportOptions &options)
{
	std::vector<ReportBlockPtr> blocks;
	const bool bayes = m.is_bayesian() && !m.posterior_mean.empty();
	const QString scale = scaleText(m);
	// The response's unit applies to the estimates only on the identity link.
	const QString response_unit = qs(m.response_unit.unit);
	const QString estimate_unit = (m.link == "identity") ? response_unit : QString();

	// ── Heading ──
	QString status;
	ReportTone status_tone = ReportTone::Good;
	if (m.niter > 0)
	{
		if (m.converged)
			status = m.niter == 1 ? tr("Converged · 1 iteration") : tr("Converged · %1 iterations").arg(m.niter);
		else
		{
			status = tr("Did not converge");
			status_tone = ReportTone::Warning;
		}
	}
	blocks.push_back(std::make_unique<TitleBlock>(label, modelKind(m), qs(m.formula), status, status_tone));

	std::vector<ChipsBlock::Chip> chips;
	{
		QString resp_text = response(m);
		if (!response_unit.isEmpty()) resp_text += QStringLiteral(" (%1)").arg(response_unit);
		QString tip;
		if (m.response_unit.transformed())
			tip = tr("Computed from %1 (%2) with %3").arg(qs(m.response_unit.source), qs(m.response_unit.source_unit),
			                                                 qs(m.response_unit.expression));
		chips.push_back({tr("Response"), resp_text, tip});
	}
	chips.push_back({tr("Outcome"), outcomeText(m), tr("Family %1, %2 link").arg(qs(m.family), qs(m.link))});
	if (m.response_levels.size() == 2)
		chips.push_back({tr("Predicts"), qs(m.response_levels[1]),
		                 tr("The model predicts the probability of \"%1\" (rather than \"%2\").")
		                         .arg(qs(m.response_levels[1]), qs(m.response_levels[0]))});
	chips.push_back({tr("Estimation"), estimationText(m), QString::fromUtf8(m.estimation_label())});
	chips.push_back({tr("Observations"), integer(m.nobs), {}});
	for (intptr_t g = 0; g < m.random_effects.size(); g++)
		chips.push_back({qs(m.random_effects[g].group_name), integer(m.random_effects[g].nlevels), tr("Number of levels")});
	if (m.has_ar())
		chips.push_back({tr("AR(1)"), QStringLiteral("ρ = ") + num(m.ar.rho, 3), QString::fromStdString(m.ar_summary())});
	blocks.push_back(std::make_unique<ChipsBlock>(std::move(chips)));

	// ── Warnings ──
	QStringList warnings;
	// Every warning of the fit is shown, whether or not well_identified is
	// false (audit A3b-F5). A mixed model that did not converge says why in
	// its warning; the generic sentence is kept for fits that carry none.
	if (m.niter > 0 && !m.converged && m.fit_warning.empty())
		warnings << tr("The optimizer stopped after %1 iterations without converging: the estimates may be unreliable.").arg(m.niter);
	if (!m.fit_warning.empty())
	{
		for (const QString &line : qs(m.fit_warning).split(QLatin1Char('\n'), Qt::SkipEmptyParts))
			warnings << line;
	}
	if (!m.prior_warning.empty())
		warnings << qs(m.prior_warning);
	if (!warnings.isEmpty())
		blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Warning, tr("Interpret with caution"), warnings.join(QStringLiteral("\n\n"))));

	// ── Headline numbers ──
	std::vector<TilesBlock::Tile> tiles;
	const QString resp = response(m);
	const ReportColor accent = ThemeRole::Accent, pitch = ThemeRole::Pitch;
	if (m.has_random_effects())
	{
		if (std::isfinite(options.r2_marginal))
			tiles.push_back({tr("Explained by fixed effects"), num(options.r2_marginal, 2), tr("R² marginal"), tr("Nakagawa"),
			                 tr("Marginal R² (Nakagawa): the share of the variance explained by the fixed effects alone."),
			                 options.r2_marginal, accent});
		if (std::isfinite(options.r2_conditional))
			tiles.push_back({tr("Explained by the whole model"), num(options.r2_conditional, 2), tr("R² conditional"),
			                 tr("fixed and random effects"),
			                 tr("Conditional R² (Nakagawa): the share of the variance explained by the fixed and random effects together."),
			                 options.r2_conditional, pitch});
	}
	else if (m.is_gaussian())
	{
		tiles.push_back({tr("Variance explained"), num(m.r2, 2), QStringLiteral("R²"), tr("adjusted R² %1").arg(num(m.adj_r2, 2)),
		                 tr("R²: the share of the variance of %1 explained by the model.").arg(resp), m.r2, accent});
	}
	if (m.is_gaussian() && m.rse > 0)
		tiles.push_back({tr("Typical error"), num(m.rse, decimalsFor(m.rse)), response_unit, tr("residual standard deviation"),
		                 tr("Residual standard deviation, in the units of %1.").arg(resp)});
	if (m.is_student())
	{
		tiles.push_back({tr("Scale"), num(m.sigma, decimalsFor(m.sigma)), response_unit.isEmpty() ? QStringLiteral("σ") : response_unit,
		                 tr("σ of the Student t residuals"), {}});
		tiles.push_back({tr("Tail heaviness"), num(m.nu, 1), QStringLiteral("ν"), tr("lower: heavier tails"),
		                 tr("Degrees of freedom of the Student t distribution: the lower, the more weight extreme values lose.")});
	}
	if (m.is_negbin())
		tiles.push_back({tr("Overdispersion"), num(m.theta, 3), QStringLiteral("θ"), tr("smaller: more overdispersed"), {}});
	if (m.is_beta())
		tiles.push_back({tr("Precision"), num(m.phi, 2), QStringLiteral("φ"), tr("larger: less variable"), {}});
	if (bayes)
	{
		if (std::isfinite(m.loo_ic))
			tiles.push_back({tr("LOO-IC"), num(m.loo_ic, 1), QString(), tr("p_LOO %1").arg(num(m.p_loo, 1)),
			                 tr("Leave-one-out information criterion (PSIS-LOO): lower predicts better.")});
		if (std::isfinite(m.waic))
			tiles.push_back({tr("WAIC"), num(m.waic, 1), QString(), tr("p_WAIC %1").arg(num(m.p_waic, 1)),
			                 tr("Widely applicable information criterion: lower predicts better.")});
		if (std::isfinite(m.log_marginal))
		{
			// With its Monte Carlo error when it was computed by sampling (fix batch 24).
			QString sub = tr("for Bayes factors");
			if (std::isinf(m.log_marginal_se)) sub = tr("Monte Carlo error unknown");
			else if (m.log_marginal_se >= 0.05) sub = tr("Monte Carlo SE %1").arg(num(m.log_marginal_se, 2));
			tiles.push_back({tr("Log marginal likelihood"), num(m.log_marginal, 1), QString(), sub, {}});
		}
	}
	else
	{
		tiles.push_back({QStringLiteral("AIC"), num(m.aic, 1), QString(), QStringLiteral("BIC ") + num(m.bic, 1),
		                 tr("Akaike information criterion: lower is better when comparing models fitted to the same data.")});
		tiles.push_back({tr("Log-likelihood"), num(m.loglik, 1), QString(), tr("%1 parameters").arg(parameterCount(m.criterion_parameters())), {}});
	}
	blocks.push_back(std::make_unique<TilesBlock>(std::move(tiles)));

	// ── Fixed effects ──
	const intptr_t nf = std::min<intptr_t>(m.nfixed, m.coef_names.size());
	if (nf > 0)
	{
		std::vector<double> est(nf), lo(nf), hi(nf), err(nf);
		std::vector<bool> sig(nf);
		double crit = 1.959963985;
		// t for the models whose tests use Student's t (Gaussian), z (and normal
		// quantiles) for the others, the Student-t family included (audit A2-F13).
		bool t_dist = m.coef_tests_use_t();
		if (t_dist && !m.has_random_effects() && m.df_residual > 0)
		{
			boost::math::students_t_distribution<double> dist(double(m.df_residual));
			crit = boost::math::quantile(dist, 0.975);
		}
		// Mixed models (audit A3a-F4): Gaussian ones are tested with t on Satterthwaite's df, one per
		// coefficient, and their intervals use that t quantile; the other families with the standard
		// normal (z).
		// GAMs fitted by REML with a random term: Satterthwaite's df too (audit A4-F12).
		const bool mixed_t = !bayes && ((m.has_random_effects() && m.is_gaussian()) || m.has_gam_satterthwaite());
		if (!bayes && m.has_random_effects()) t_dist = mixed_t;
		auto crit_of = [&](intptr_t i) -> double {
			if (!mixed_t) return crit;
			const double df = i < m.coef_df.size() ? m.coef_df[i] : std::nan("");
			if (std::isnan(df) || df <= 0) return m.coef_df.empty() ? crit : std::nan("");   // a model saved before: z
			if (std::isinf(df)) return 1.959963985;
			return boost::math::quantile(boost::math::students_t_distribution<double>(df), 0.975);
		};
		double maxabs = 0;
		for (intptr_t i = 0; i < nf; i++)
		{
			if (bayes)
			{
				est[i] = i < m.posterior_median.size() ? m.posterior_median[i] : m.posterior_mean[i];
				err[i] = i < m.posterior_sd.size() ? m.posterior_sd[i] : m.se[i];
				lo[i] = i < m.ci_lower.size() ? m.ci_lower[i] : est[i];
				hi[i] = i < m.ci_upper.size() ? m.ci_upper[i] : est[i];
				sig[i] = i < m.pd.size() && m.pd[i] >= 0.975;
			}
			else
			{
				est[i] = m.beta[i];
				err[i] = m.se[i];
				lo[i] = est[i] - crit_of(i) * err[i];
				hi[i] = est[i] + crit_of(i) * err[i];
				sig[i] = i < m.p.size() && m.p[i] < 0.05;
			}
			if (std::isfinite(est[i])) maxabs = std::max(maxabs, std::abs(est[i]));
		}
		const int dec = decimalsFor(maxabs);

		using Col = TableBlock::Column;
		using K = TableBlock::Kind;
		const Qt::Alignment right = Qt::AlignRight;
		std::vector<Col> cols;
		cols.push_back({tr("Term"), 3.0, K::Text});
		cols.push_back({bayes ? tr("Median") : tr("Estimate"), 1.2, K::Number, right,
		                bayes ? tr("Posterior median") : tr("Estimated coefficient")});
		cols.push_back({bayes ? tr("95% CrI") : tr("95% CI"), 2.0, K::Number, right,
		                bayes ? tr("95% credible interval") : tr("95% confidence interval")});
		cols.push_back({tr("Effect"), 3.0, K::Forest, Qt::AlignHCenter,
		                tr("Estimates and intervals on a common axis; the vertical line is zero (no effect).")});
		cols.push_back({bayes ? tr("SD") : tr("SE"), 1.0, K::Number, right, bayes ? tr("Posterior standard deviation") : tr("Standard error")});
		if (!bayes)
			cols.push_back({t_dist ? QStringLiteral("t") : QStringLiteral("z"), 1.0, K::Number, right, tr("Test statistic")});
		if (mixed_t)
			cols.push_back({QStringLiteral("df"), 0.9, K::Number, right,
			                tr("Degrees of freedom of the t test (Satterthwaite's approximation, as lmerTest)")});
		cols.push_back({bayes ? QStringLiteral("pd") : QStringLiteral("p"), 1.1, K::Chip, right,
		                bayes ? tr("Probability of direction: the posterior probability that the effect has the sign of its median. "
		                           "97.5% corresponds to a two-sided p of .05.")
		                      : tr("p-value of the test that the coefficient is zero")});

		std::vector<TableBlock::Row> rows;
		double axis_lo = 0, axis_hi = 0;
		bool any_effect = false;
		for (intptr_t i = 0; i < nf; i++)
		{
			auto label_ = termLabel(m, qs(m.coef_names[i]));
			const ReportTone tone = sig[i] ? ReportTone::Strong : ReportTone::Dim;
			const ReportTone sec = sig[i] ? ReportTone::Normal : ReportTone::Dim;
			TableBlock::Row row;
			TableBlock::Cell term;
			term.text = label_.main;
			term.sub = label_.sub;
			term.tip = qs(m.coef_names[i]);
			row.push_back(term);
			TableBlock::Cell e;
			e.text = num(est[i], dec);
			e.tone = tone;
			e.tip = QString::number(est[i], 'g', 10);
			{
				QString pred_unit = (!label_.intercept && label_.sub.startsWith(tr("per %1").arg(QString()))) ? variableUnit(m, label_.main) : QString();
				if (!pred_unit.isEmpty() && !estimate_unit.isEmpty())
					e.tip = tr("%1 changes by %2 %3 per 1 %4 of %5").arg(response(m), num(est[i], dec), estimate_unit, pred_unit, label_.main);
				else if (!estimate_unit.isEmpty())
					e.tip = QStringLiteral("%1 %2").arg(QString::number(est[i], 'g', 10), estimate_unit);
			}
			row.push_back(e);
			TableBlock::Cell ci;
			ci.text = num(lo[i], dec) + QStringLiteral(" – ") + num(hi[i], dec);
			ci.tone = sec;
			row.push_back(ci);
			TableBlock::Cell forest;
			if (label_.intercept)
				forest.text = tr("baseline");
			else if (std::isfinite(lo[i]) && std::isfinite(hi[i]))
			{
				forest.has_mark = true;
				forest.estimate = est[i];
				forest.lower = lo[i];
				forest.upper = hi[i];
				forest.filled = sig[i];
				axis_lo = any_effect ? std::min(axis_lo, lo[i]) : std::min(0.0, lo[i]);
				axis_hi = any_effect ? std::max(axis_hi, hi[i]) : std::max(0.0, hi[i]);
				any_effect = true;
			}
			row.push_back(forest);
			TableBlock::Cell se;
			se.text = num(err[i], dec);
			se.tone = sec;
			row.push_back(se);
			if (!bayes)
			{
				TableBlock::Cell st;
				st.text = i < m.stat.size() ? num(m.stat[i], 2) : QString();
				st.tone = sec;
				row.push_back(st);
			}
			if (mixed_t)
			{
				TableBlock::Cell dfc;
				const double df = i < m.coef_df.size() ? m.coef_df[i] : std::nan("");
				dfc.text = std::isfinite(df) ? num(df, 1) : QStringLiteral("–");
				if (std::isfinite(df)) dfc.tip = QString::number(df, 'g', 6);
				dfc.tone = sec;
				row.push_back(dfc);
			}
			TableBlock::Cell pc;
			if (bayes)
			{
				double pd = i < m.pd.size() ? m.pd[i] : std::nan("");
				pc.text = pdText(pd);
				pc.tip = QStringLiteral("pd = ") + QString::number(pd, 'f', 5);
			}
			else
			{
				double p = i < m.p.size() ? m.p[i] : std::nan("");
				pc.text = pText(p);
				pc.tip = QStringLiteral("p = ") + QString::number(p, 'g', 4);
			}
			pc.tone = sig[i] ? ReportTone::Accent : ReportTone::Neutral;
			row.push_back(pc);
			rows.push_back(std::move(row));
		}
		axis_lo = std::min(axis_lo, 0.0);
		axis_hi = std::max(axis_hi, 0.0);
		double span = axis_hi - axis_lo;
		if (!(span > 0)) span = 1;
		axis_lo -= span * 0.06;
		axis_hi += span * 0.06;
		auto table = std::make_unique<TableBlock>(std::move(cols), std::move(rows));
		table->setAxis(axis_lo, axis_hi, niceTicks(axis_lo, axis_hi), estimate_unit);

		QStringList caption;
		if (!scale.isEmpty())
			caption << tr("Estimates on the %1").arg(scale);
		else if (!estimate_unit.isEmpty())
			caption << tr("Effects on %1, in %2").arg(response(m), estimate_unit);
		QStringList refs, sums;
		for (intptr_t i = 0; i < m.variable_info.size(); i++)
		{
			auto &vi = m.variable_info[i];
			if (vi.numeric || vi.levels.empty() || mainEffectIsIndicator(m, qs(vi.name))) continue;
			if (vi.sum_contrasts)
				sums << tr("%1 (level %2 implied)").arg(qs(vi.name), qs(vi.levels[0]));
			else
				refs << qs(vi.name) + QLatin1Char(' ') + qs(vi.levels[0]);
		}
		if (!refs.isEmpty())
			caption << tr("reference levels: %1").arg(refs.join(QStringLiteral(", ")));
		if (!sums.isEmpty())
			caption << tr("sum contrasts: %1").arg(sums.join(QStringLiteral(", ")));
		caption << (bayes ? tr("95% credible intervals") : tr("95% confidence intervals"));
		QString cap = caption.join(QStringLiteral(" · "));
		if (!cap.isEmpty()) cap[0] = cap[0].toUpper();

		std::vector<ReportBlockPtr> children;
		children.push_back(std::move(table));
		// High variance inflation factors, which an interaction alone does not cause (see collinearity.hpp).
		if (m.has_vcov() && m.has_variable_info())
		{
			try
			{
				const auto vif = stats::collinearity(m);
				QStringList high;
				for (intptr_t i = 0; i < vif.term.size(); i++)
					if (vif.vif[i] >= stats::vif_high)
						high << qs(vif.term[i]).replace(QLatin1Char(':'), QStringLiteral(" × "));
				if (!high.isEmpty())
					children.push_back(std::make_unique<BannerBlock>(ReportTone::Neutral, tr("Collinearity"),
					    tr("High variance inflation factor (10 or more): %1. See the Collinearity plot in the Diagnostics tab.")
					        .arg(high.join(QStringLiteral(", ")))));
			}
			catch (std::exception &) { }   // not defined for this model (a single term, no intercept...)
		}
		blocks.push_back(std::make_unique<CardBlock>(tr("Fixed effects"), cap, std::move(children)));
	}

	// ── Joint tests of the terms ──
	// One test per term: all the levels of a factor together, an interaction as a whole, and each main effect on
	// average over the other factors (the coefficients above test it at their reference levels). Shown when it says
	// more than the table of coefficients: a term with several coefficients, or an interaction.
	if (!m.is_bayesian() && m.has_vcov() && m.has_variable_info())
	{
		stats::JointTestsResult tests;
		try { tests = stats::joint_tests(m); }
		catch (std::exception &) { tests = stats::JointTestsResult(); }
		if (stats::joint_tests_informative(tests))
		{
			using Col = TableBlock::Column;
			using K = TableBlock::Kind;
			const Qt::Alignment right = Qt::AlignRight;
			const bool chi = tests.chi_square;
			std::vector<Col> cols;
			cols.push_back({tr("Term"), 3.0, K::Text});
			if (chi)
			{
				cols.push_back({QStringLiteral("df"), 0.9, K::Number, right, tr("Number of independent contrasts of the term")});
				cols.push_back({QStringLiteral("χ²"), 1.2, K::Number, right, tr("Wald chi-square statistic")});
			}
			else
			{
				cols.push_back({QStringLiteral("df1"), 0.9, K::Number, right, tr("Number of independent contrasts of the term")});
				cols.push_back({QStringLiteral("df2"), 1.1, K::Number, right,
				                m.has_random_effects() || m.has_gam_satterthwaite()
				                    ? tr("Denominator degrees of freedom (Satterthwaite's approximation)")
				                    : tr("Denominator degrees of freedom")});
				cols.push_back({QStringLiteral("F"), 1.2, K::Number, right, tr("F ratio")});
			}
			cols.push_back({QStringLiteral("p"), 1.1, K::Chip, right, tr("p-value of the test that every contrast of the term is zero")});

			std::vector<TableBlock::Row> rows;
			for (intptr_t i = 0; i < tests.term.size(); i++)
			{
				const double p = tests.p_value[i];
				const bool s = p < 0.05;
				const ReportTone sec = s ? ReportTone::Normal : ReportTone::Dim;
				TableBlock::Row row;
				TableBlock::Cell term;
				term.text = qs(tests.term[i]).replace(QLatin1Char(':'), QStringLiteral(" × "));
				term.tip = qs(tests.term[i]);
				row.push_back(term);
				TableBlock::Cell d1;
				d1.text = integer((intptr_t) tests.df1[i]);
				d1.tone = sec;
				row.push_back(d1);
				if (!chi)
				{
					TableBlock::Cell d2;
					const double df2 = tests.df2[i];
					d2.text = std::isnan(df2) ? QStringLiteral("–") : std::isinf(df2) ? QStringLiteral("∞")
					          : (df2 == std::floor(df2)) ? integer((intptr_t) df2) : num(df2, 1);
					if (std::isfinite(df2)) d2.tip = QString::number(df2, 'g', 6);
					d2.tone = sec;
					row.push_back(d2);
				}
				TableBlock::Cell st;
				const double stat = chi ? tests.stat[i] * tests.df1[i] : tests.stat[i];
				st.text = num(stat, 2);
				st.tip = QString::number(stat, 'g', 8);
				st.tone = s ? ReportTone::Strong : ReportTone::Dim;
				row.push_back(st);
				TableBlock::Cell pc;
				pc.text = pText(p);
				pc.tip = QStringLiteral("p = ") + QString::number(p, 'g', 4);
				pc.tone = s ? ReportTone::Accent : ReportTone::Neutral;
				row.push_back(pc);
				rows.push_back(std::move(row));
			}
			QStringList caption;
			caption << tr("One test per term: all its levels together");
			caption << tr("each term on average over the other factors and at the means of the other covariates");
			caption << (chi ? tr("Wald chi-square tests")
			                : (m.has_random_effects() || m.has_gam_satterthwaite())
			                      ? tr("F tests on Satterthwaite's degrees of freedom") : tr("F tests"));
			std::vector<ReportBlockPtr> children;
			children.push_back(std::make_unique<TableBlock>(std::move(cols), std::move(rows)));
			blocks.push_back(std::make_unique<CardBlock>(tr("Tests of the terms"), caption.join(QStringLiteral(" · ")),
			                                             std::move(children)));
		}
	}

	// ── Smooth terms ──
	if (m.has_smooth_terms())
	{
		using Col = TableBlock::Column;
		using K = TableBlock::Kind;
		std::vector<Col> cols = {
			{tr("Term"), 3.0, K::Text},
			{QStringLiteral("edf"), 1.0, K::Number, Qt::AlignRight,
			 tr("Effective degrees of freedom: 1 is a straight line, higher values a more wiggly curve.")},
			{tr("Ref. df"), 1.0, K::Number, Qt::AlignRight},
			{m.is_gaussian() ? QStringLiteral("F") : QStringLiteral("χ²"), 1.0, K::Number, Qt::AlignRight},
			{QStringLiteral("p"), 1.0, K::Chip, Qt::AlignRight}
		};
		std::vector<TableBlock::Row> rows;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
		{
			auto &sm = m.smooth_terms[i];
			QString name = qs(stats::smooth_term_label(sm));
			QString sub = sm.is_difference()
			    ? tr("difference from %1 = %2").arg(qs(sm.by), qs(sm.difference_from))
			    : (sm.basis != "re" && !sm.by.empty()) ? tr("by %1").arg(qs(sm.by)) : QString();
			// A random smooth: a curve per level of its grouping factor, tested as a random effect.
			if (sm.is_factor_smooth())
			{
				QString what = tr("random curves, one per level of %1").arg(qs(sm.factor));
				sub = sub.isEmpty() ? what : what + QStringLiteral("; ") + sub;
			}
			const bool s_sig = sm.p_value < 0.05;
			const ReportTone sec = s_sig ? ReportTone::Normal : ReportTone::Dim;
			TableBlock::Row row(5);
			row[0].text = name;
			row[0].sub = sub;
			row[1].text = num(sm.edf, 2);
			row[1].tone = s_sig ? ReportTone::Strong : ReportTone::Dim;
			row[2].text = num(sm.ref_df, 2);
			row[2].tone = sec;
			row[3].text = num(sm.F_stat, 2);
			row[3].tone = sec;
			row[4].text = pText(sm.p_value);
			row[4].tone = s_sig ? ReportTone::Accent : ReportTone::Neutral;
			row[4].tip = QStringLiteral("p = ") + QString::number(sm.p_value, 'g', 4);
			rows.push_back(std::move(row));
		}
		std::vector<ReportBlockPtr> children;
		children.push_back(std::make_unique<TableBlock>(std::move(cols), std::move(rows)));
		const String dnote = stats::difference_smooth_note(m);
		if (!dnote.empty())
			children.push_back(std::make_unique<BannerBlock>(ReportTone::Neutral, tr("Difference smooths"),
			                                                 qs(dnote).mid(QStringLiteral("Difference smooths: ").size())));
		blocks.push_back(std::make_unique<CardBlock>(tr("Smooth terms"), tr("Approximate significance of the smooth terms"), std::move(children)));
	}

	// ── Random effects ──
	if (m.has_random_effects())
	{
		bool intercepts_only = true;
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
			if (m.random_effects[g].term_names.size() > 1) intercepts_only = false;
		const bool shares = intercepts_only && m.is_gaussian();
		double total = m.is_gaussian() ? m.rse * m.rse : 0;
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
			for (intptr_t t = 0; t < m.random_effects[g].variance.size(); t++)
				total += std::max(0.0, m.random_effects[g].variance[t]);

		double maxsd = m.is_gaussian() ? m.rse : 0;
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
			for (intptr_t t = 0; t < m.random_effects[g].variance.size(); t++)
				maxsd = std::max(maxsd, std::sqrt(std::max(0.0, m.random_effects[g].variance[t])));
		const int sd_dec = decimalsFor(maxsd);
		// An SD that is not zero but would round to zero at sd_dec decimals is
		// shown with 3 significant digits (audit A3b-F7): a boundary fit,
		// named by the warning, is then not shown as an exact zero.
		auto sd_text = [sd_dec](double sd) {
			return (sd > 0 && sd < 0.5 * std::pow(10.0, -sd_dec)) ? QString::number(sd, 'g', 3) : num(sd, sd_dec);
		};

		std::vector<ShareBlock::Item> items;
		QStringList correlations;
		int colour = 0;
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			auto &re = m.random_effects[g];
			const QString group = qs(re.group_name);
			for (intptr_t t = 0; t < re.term_names.size(); t++)
			{
				double var = t < re.variance.size() ? std::max(0.0, re.variance[t]) : 0.0;
				double sd = std::sqrt(var);
				ShareBlock::Item item;
				QString term = qs(re.term_names[t]);
				item.name = re.term_names.size() > 1 ? group + QStringLiteral(" · ") + (term == QLatin1String("Intercept") ? tr("intercept") : term) : group;
				item.detail = t == 0 ? tr("%1 levels").arg(integer(re.nlevels)) : QString();
				item.color = ReportColor::group(colour++);
				if (shares && total > 0)
				{
					item.share = var / total;
					item.value = QString::number(std::round(item.share * 100)) + QLatin1Char('%');
					item.note = tr("of the variance · SD %1").arg(sd_text(sd)) + (estimate_unit.isEmpty() ? QString() : QLatin1Char(' ') + estimate_unit);
				}
				else
				{
					item.value = sd_text(sd);
					item.note = estimate_unit.isEmpty() ? tr("standard deviation") : tr("standard deviation, in %1").arg(estimate_unit);
				}
				items.push_back(item);

				// Correlations with the previous terms of the group (random slopes).
				for (intptr_t s = 0; s < t && !re.cov_chol.empty(); s++)
				{
					auto chol = [&](intptr_t r0, intptr_t c0) {
						intptr_t idx = r0 * (r0 + 1) / 2 + c0;
						return idx < re.cov_chol.size() ? re.cov_chol[idx] : 0.0;
					};
					double cov = 0;
					for (intptr_t k = 0; k <= s; k++) cov += chol(s, k) * chol(t, k);
					double var_s = s < re.variance.size() ? re.variance[s] : 0.0;
					double denom = std::sqrt(std::max(var_s, 1e-30) * std::max(var, 1e-30));
					correlations << tr("%1: correlation of %2 and %3 = %4")
					                    .arg(group, qs(re.term_names[s]), term, num(cov / denom, 2));
				}
			}
		}
		if (m.is_gaussian())
		{
			ShareBlock::Item item;
			item.name = tr("Residual");
			item.detail = tr("within groups");
			item.color = ThemeRole::Raised2;
			if (shares && total > 0)
			{
				item.share = m.rse * m.rse / total;
				item.value = QString::number(std::round(item.share * 100)) + QLatin1Char('%');
				item.note = tr("of the variance · SD %1").arg(sd_text(m.rse)) + (estimate_unit.isEmpty() ? QString() : QLatin1Char(' ') + estimate_unit);
			}
			else
			{
				item.value = sd_text(m.rse);
				item.note = estimate_unit.isEmpty() ? tr("standard deviation") : tr("standard deviation, in %1").arg(estimate_unit);
			}
			items.push_back(item);
		}

		std::vector<ReportBlockPtr> children;
		children.push_back(std::make_unique<ShareBlock>(std::move(items), shares));
		if (!correlations.isEmpty())
			children.push_back(std::make_unique<MonoTextBlock>(correlations.join(QLatin1Char('\n'))));

		// Per-level values (conditional modes), on request.
		if (options.show_levels)
		{
			for (intptr_t g = 0; g < m.random_effects.size(); g++)
			{
				auto &re = m.random_effects[g];
				intptr_t q = re.term_names.size();
				if (re.conditional_modes.empty() || q == 0) continue;
				std::vector<TableBlock::Column> cols;
				cols.push_back({qs(re.group_name), 2.0, TableBlock::Kind::Text});
				for (intptr_t t = 0; t < q; t++)
					cols.push_back({qs(re.term_names[t]), 1.0, TableBlock::Kind::Number, Qt::AlignRight});
				double maxmode = 0;
				for (intptr_t k = 0; k < re.conditional_modes.size(); k++)
					maxmode = std::max(maxmode, std::abs(re.conditional_modes[k]));
				const int dec = decimalsFor(maxmode);
				std::vector<TableBlock::Row> rows;
				const intptr_t shown = std::min<intptr_t>(re.nlevels, 1000);
				for (intptr_t j = 0; j < shown; j++)
				{
					TableBlock::Row row;
					TableBlock::Cell name;
					name.text = j < re.level_names.size() ? qs(re.level_names[j]) : QString::number(j + 1);
					row.push_back(name);
					for (intptr_t t = 0; t < q; t++)
					{
						intptr_t idx = j * q + t;
						TableBlock::Cell c;
						c.text = idx < re.conditional_modes.size() ? num(re.conditional_modes[idx], dec) : QString();
						row.push_back(c);
					}
					rows.push_back(std::move(row));
				}
				children.push_back(std::make_unique<TableBlock>(std::move(cols), std::move(rows)));
			}
		}

		QString caption = shares ? tr("Sources of variation after accounting for the fixed effects")
		                         : (scale.isEmpty() ? tr("Standard deviations of the random effects")
		                                            : tr("Standard deviations of the random effects, on the %1").arg(scale));
		blocks.push_back(std::make_unique<CardBlock>(tr("Random effects"), caption, std::move(children)));
	}

	// ── Bayesian extras ──
	if (bayes && !m.hyper_names.empty())
	{
		using K = TableBlock::Kind;
		std::vector<TableBlock::Column> cols = {
			{tr("Parameter"), 3.0, K::Text}, {tr("Mean"), 1.0, K::Number, Qt::AlignRight},
			{tr("SD"), 1.0, K::Number, Qt::AlignRight}, {tr("95% CrI"), 2.0, K::Number, Qt::AlignRight}
		};
		double maxabs = 0;
		for (intptr_t i = 0; i < m.hyper_posterior_mean.size(); i++)
			maxabs = std::max(maxabs, std::abs(m.hyper_posterior_mean[i]));
		const int dec = decimalsFor(maxabs);
		std::vector<TableBlock::Row> rows;
		for (intptr_t i = 0; i < m.hyper_names.size(); i++)
		{
			auto at = [&](const Array<double> &a) { return i < a.size() ? a[i] : std::nan(""); };
			TableBlock::Row row(4);
			row[0].text = qs(m.hyper_names[i]);
			row[1].text = num(at(m.hyper_posterior_mean), dec);
			row[1].tone = ReportTone::Strong;
			row[2].text = num(at(m.hyper_posterior_sd), dec);
			row[3].text = num(at(m.hyper_ci_lower), dec) + QStringLiteral(" – ") + num(at(m.hyper_ci_upper), dec);
			rows.push_back(std::move(row));
		}
		std::vector<ReportBlockPtr> children;
		children.push_back(std::make_unique<TableBlock>(std::move(cols), std::move(rows)));
		QString caption = tr("Posterior summaries of the variance components and dispersion");
		if (m.integration_points > 0)
		{
			caption += std::isfinite(m.integration_ess)
			           ? tr(" (integrated over %1 points, effective sample size %2)")
			                 .arg(m.integration_points).arg(QString::number(m.integration_ess, 'f', 0))
			           : tr(" (integrated over %1 points)").arg(m.integration_points);
		}
		blocks.push_back(std::make_unique<CardBlock>(tr("Hyperparameters"), caption, std::move(children)));
	}
	if (auto card = reliabilityCard({&m}, {tr("Pareto k")})) blocks.push_back(std::move(card));
	if (m.is_bayesian())
	{
		auto priors = QString::fromStdString(stats::format_prior_summary(m.priors, m.family)).trimmed();
		if (!priors.isEmpty())
		{
			std::vector<ReportBlockPtr> children;
			children.push_back(std::make_unique<MonoTextBlock>(priors));
			blocks.push_back(std::make_unique<CardBlock>(tr("Priors"), QString(), std::move(children)));
		}
	}

	return blocks;
}


// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
//  Frequentist comparison
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

namespace {

// Title, warnings and notes shared by both comparisons.
void addComparisonHeading(std::vector<ReportBlockPtr> &blocks, const std::vector<const stats::Model *> &models,
                          const std::vector<String> &warnings, const std::vector<String> &notes)
{
	bool same_n = true;
	for (auto *m : models)
		if (m->nobs != models.front()->nobs) same_n = false;
	QString subtitle = same_n ? tr("%1 observations").arg(integer(models.front()->nobs)) : tr("different numbers of observations");
	blocks.push_back(std::make_unique<TitleBlock>(tr("Comparing %1 models").arg(models.size()), subtitle, QString()));
	if (!warnings.empty())
	{
		QStringList text;
		for (auto &w : warnings) text << qs(w);
		blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Warning, tr("Check before interpreting"),
		                                               text.join(QStringLiteral("\n\n"))));
	}
	if (!notes.empty())
	{
		// How the comparison was made (REML fits refitted by ML for it) and what it does not say.
		QStringList text;
		for (auto &note : notes) text << qs(note);
		blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Neutral, tr("Notes on the comparison"),
		                                               text.join(QStringLiteral("\n\n"))));
	}
}

std::unique_ptr<ModelCardsBlock> modelCards(const std::vector<int> &order_by_size, const std::vector<const stats::Model *> &models,
                                            const QStringList &labels, int best, const std::vector<double> &npar)
{
	std::vector<ModelCardsBlock::Card> cards;
	QString previous;
	for (int i : order_by_size)
	{
		ModelCardsBlock::Card card;
		card.name = labels[i];
		card.meta = npar[i] == 1 ? tr("1 parameter") : tr("%1 parameters").arg(parameterCount(npar[i]));
		QString formula = qs(models[i]->formula);
		card.formula = formulaPieces(formula, previous);
		card.best = (i == best);
		previous = formula;
		cards.push_back(std::move(card));
	}
	return std::make_unique<ModelCardsBlock>(std::move(cards));
}

// Criteria side by side, without differences or verdict (the models are not comparable).
ReportBlockPtr plainCriteria(const std::vector<int> &order, const QStringList &labels, const std::vector<double> &npar,
                             const std::vector<std::pair<QString, std::vector<double>>> &columns)
{
	using K = TableBlock::Kind;
	std::vector<TableBlock::Column> cols = {{tr("Model"), 1.2, K::Text}, {tr("Parameters"), 1.5, K::Number, Qt::AlignRight}};
	for (auto &c : columns)
		cols.push_back({c.first, 1.4, K::Number, Qt::AlignRight});
	std::vector<TableBlock::Row> rows;
	for (int i : order)
	{
		TableBlock::Row row(cols.size());
		row[0].text = labels[i];
		row[0].tone = ReportTone::Strong;
		row[1].text = parameterCount(npar[i]);
		for (size_t c = 0; c < columns.size(); c++)
			row[c + 2].text = num(columns[c].second[i], 1);
		rows.push_back(std::move(row));
	}
	std::vector<ReportBlockPtr> children;
	children.push_back(std::make_unique<TableBlock>(std::move(cols), std::move(rows)));
	return std::make_unique<CardBlock>(tr("Information criteria"), tr("Not comparable across these models"), std::move(children));
}

} // namespace

std::vector<ReportBlockPtr> buildComparisonReport(const std::vector<const stats::Model *> &models, const QStringList &labels,
                                                  const stats::AnovaResult &result)
{
	std::vector<ReportBlockPtr> blocks;
	const int n = int(result.rows.size());
	if (n < 2) return blocks;
	addComparisonHeading(blocks, models, result.warnings, result.notes);

	// Per model (original index): criteria.
	std::vector<double> aic(models.size()), bic(models.size()), ll(models.size()), npar(models.size());
	std::vector<int> by_size;
	for (auto &row : result.rows)
	{
		aic[row.original_index] = row.aic;
		bic[row.original_index] = row.bic;
		ll[row.original_index] = row.loglik;
		npar[row.original_index] = row.npar;
		by_size.push_back(row.original_index);
	}

	// The tests come last, with or without a verdict (none between models with smooth terms, for instance: the notes
	// say why).
	auto add_tests = [&]() {
		if (!result.has_tests()) return;
		std::vector<StepsBlock::Step> steps;
		for (auto &pair : result.pairs)
		{
			int a = result.rows[pair.index_a].original_index, b = result.rows[pair.index_b].original_index;
			StepsBlock::Step st;
			st.from = labels[a];
			st.to = labels[b];
			QStringList added = addedTerms(qs(models[b]->formula), qs(models[a]->formula));
			st.added = added.isEmpty() ? tr("other terms") : QStringLiteral("+ ") + added.join(QStringLiteral(" + "));

			if (pair.status != stats::LrtStatus::Tested)
			{
				st.stat = tr("no test: %1").arg(QString::fromUtf8(stats::lrt_status_text(pair.status)));
				st.tone = ReportTone::Neutral;
				if (pair.status == stats::LrtStatus::WorseFit)
				{
					st.verdict = tr("Check the fits");
					st.tone = ReportTone::Warning;
				}
				else if (pair.status == stats::LrtStatus::SameModel)
					st.verdict = tr("No difference");
				else if (pair.status == stats::LrtStatus::WorseScore)
					st.verdict = tr("The simpler model is preferred");
				else if (pair.status == stats::LrtStatus::EqualDf)
					st.verdict = tr("The lower ML score is preferred");
				else if (pair.status == stats::LrtStatus::DifferentRho)
					st.verdict = tr("Fit both with the same rho");
				else if (pair.status == stats::LrtStatus::DifferentSeries)
					st.verdict = tr("Fit both with the same series");
				else
					st.verdict = pair.same_scale ? tr("Compare with AIC") : tr("Not comparable");
			}
			else
			{
				st.stat = QStringLiteral("χ²(%1) = %2,  %3").arg(parameterCount(pair.df_diff), num(pair.chisq, 1), pPhrase(pair.p_value));
				st.tip = (pair.ml_scores ? tr("Chi-square test of the ML scores (as itsadug's compareML): χ² = %1, df = %2, p = %3")
				                         : tr("Likelihood-ratio test: χ² = %1, df = %2, p = %3"))
				                 .arg(QString::number(pair.chisq, 'f', 4), parameterCount(pair.df_diff), QString::number(pair.p_value, 'g', 4));
				if (!pair.nested)
				{
					st.verdict = tr("Not nested: use AIC");
					st.tone = ReportTone::Warning;
				}
				else if (pair.p_value < 0.05)
				{
					st.verdict = tr("Improves the fit");
					st.tone = ReportTone::Good;
				}
				else
				{
					st.verdict = tr("No significant improvement");
					st.tone = ReportTone::Neutral;
				}
			}
			steps.push_back(std::move(st));
		}
		std::vector<ReportBlockPtr> children;
		children.push_back(std::make_unique<StepsBlock>(std::move(steps)));
		const bool score_tests = std::any_of(result.pairs.begin(), result.pairs.end(), [](const stats::AnovaPair &p) { return p.ml_scores; });
		blocks.push_back(std::make_unique<CardBlock>(tr("Contribution of the added terms"),
		        score_tests ? tr("Chi-square tests between pairs of models, from the simpler to the more complex: on the ML scores "
		                         "for models with smooth terms")
		                    : tr("Likelihood-ratio tests between pairs of models, from the simpler to the more complex"),
		        std::move(children)));
	};

	// Models that cannot be compared (different responses or observations, criteria on different scales, a fit without
	// criteria): no verdict and no differences.
	const bool has_criteria = std::all_of(by_size.begin(), by_size.end(), [&](int i) { return std::isfinite(aic[i]) && std::isfinite(bic[i]); });
	const bool same_scale = std::all_of(result.pairs.begin(), result.pairs.end(), [](const stats::AnovaPair &p) { return p.same_scale; });
	if (!result.comparable() || !has_criteria || !same_scale)
	{
		blocks.push_back(modelCards(by_size, models, labels, -1, npar));
		blocks.push_back(plainCriteria(by_size, labels, npar, {{tr("logLik"), ll}, {QStringLiteral("AIC"), aic}, {QStringLiteral("BIC"), bic}}));
		add_tests();
		return blocks;
	}

	std::vector<int> by_aic = by_size;
	std::stable_sort(by_aic.begin(), by_aic.end(), [&](int a, int b) { return aic[a] < aic[b]; });
	const int best = by_aic[0], second = by_aic[1];
	const int best_bic = *std::min_element(by_size.begin(), by_size.end(), [&](int a, int b) { return bic[a] < bic[b]; });
	double wsum = 0;
	std::vector<double> weight(models.size());
	for (int i : by_size) wsum += (weight[i] = std::exp(-(aic[i] - aic[best]) / 2));
	for (int i : by_size) weight[i] /= wsum;
	const double d2 = aic[second] - aic[best];
	auto pct = [](double w) { return w >= 0.995 ? QStringLiteral("over 99%") : QString::number(std::round(w * 100)) + QLatin1Char('%'); };

	// ── Verdict ──
	if (d2 < 2)
		blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Neutral, tr("No clear winner between %1 and %2").arg(labels[best], labels[second]),
		        tr("Their AIC values differ by less than 2 (ΔAIC = %1), so the data do not clearly favor either. "
		           "Prefer the simpler one unless the extra terms matter for your question.").arg(num(d2, 1))));
	else if (best_bic != best)
		blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Neutral, tr("AIC prefers %1, BIC prefers %2").arg(labels[best], labels[best_bic]),
		        tr("AIC tends to favor richer models and BIC simpler ones, especially with many observations. "
		           "%1 carries %2 of the Akaike weight.").arg(labels[best], pct(weight[best]))));
	else
		blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Good, tr("%1 is the preferred model").arg(labels[best]),
		        tr("It has the lowest AIC and BIC and carries %1 of the Akaike weight.").arg(pct(weight[best]))));

	blocks.push_back(modelCards(by_size, models, labels, best, npar));

	// ── Information criteria ──
	{
		using K = TableBlock::Kind;
		std::vector<TableBlock::Column> cols = {
			{tr("Model"), 1.2, K::Text},
			{tr("Parameters"), 1.5, K::Number, Qt::AlignRight,
			 tr("Number of parameters that AIC and BIC count; for a model with smooth terms, the total effective degrees of "
			    "freedom plus the parameters of the family")},
			{tr("logLik"), 1.4, K::Number, Qt::AlignRight},
			{QStringLiteral("AIC"), 1.4, K::Number, Qt::AlignRight, tr("Akaike information criterion: lower is better")},
			{QStringLiteral("ΔAIC"), 2.4, K::Bar, Qt::AlignLeft, tr("Distance from the best model; above 2, the difference is usually considered meaningful")},
			{tr("Weight"), 1.9, K::Bar, Qt::AlignLeft, tr("Akaike weight: the relative support for the model among those compared (the weights sum to 1)")},
			{QStringLiteral("BIC"), 1.4, K::Number, Qt::AlignRight, tr("Bayesian information criterion: penalizes extra parameters more than AIC")},
			{QStringLiteral("ΔBIC"), 1.0, K::Number, Qt::AlignRight}
		};
		double maxd = 0;
		for (int i : by_aic) maxd = std::max(maxd, aic[i] - aic[best]);
		const double bic_best = bic[best_bic];
		const ReportColor accent = ThemeRole::Accent, ok = ThemeRole::Ok;
		std::vector<TableBlock::Row> rows;
		for (int i : by_aic)
		{
			const bool is_best = i == best;
			TableBlock::Row row(8);
			row[0].text = labels[i];
			row[0].tone = ReportTone::Strong;
			row[1].text = parameterCount(npar[i]);
			row[2].text = num(ll[i], 1);
			row[3].text = num(aic[i], 1);
			row[3].tone = is_best ? ReportTone::Strong : ReportTone::Normal;
			if (is_best)
			{
				row[4].sub = tr("best");
				row[4].tone = ReportTone::Good;
			}
			else
			{
				row[4].bar = maxd > 0 ? (aic[i] - aic[best]) / maxd : 0;
				row[4].bar_color = accent;
				row[4].text = num(aic[i] - aic[best], 1);
			}
			row[5].bar = weight[i];
			row[5].bar_color = ok;
			row[5].text = weight[i] < 0.005 ? QStringLiteral("< .01") : weight[i] >= 0.995 ? QStringLiteral("> .99") : num(weight[i], 2);
			row[5].tone = is_best ? ReportTone::Good : ReportTone::Normal;
			row[6].text = num(bic[i], 1);
			row[6].tone = i == best_bic ? ReportTone::Strong : ReportTone::Normal;
			row[7].text = num(bic[i] - bic_best, 1);
			rows.push_back(std::move(row));
		}
		std::vector<ReportBlockPtr> children;
		children.push_back(std::make_unique<TableBlock>(std::move(cols), std::move(rows)));
		blocks.push_back(std::make_unique<CardBlock>(tr("Information criteria"),
		        tr("Lower is better · the weight is the relative support for the model among those compared"), std::move(children)));
	}

	// ── Likelihood-ratio tests ──
	add_tests();
	return blocks;
}


// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
//  Bayesian comparison
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

std::vector<ReportBlockPtr> buildBayesianComparisonReport(const std::vector<const stats::Model *> &models,
                                                          const QStringList &labels,
                                                          const stats::BayesianCompareResult &result)
{
	std::vector<ReportBlockPtr> blocks;
	const int n = int(result.rows.size());
	if (n < 2) return blocks;
	addComparisonHeading(blocks, models, result.warnings, result.notes);

	const bool use_loo = result.has_loo;
	const QString ic_name = use_loo ? QStringLiteral("LOO-IC") : QStringLiteral("WAIC");
	std::vector<double> ic(models.size()), waic(models.size()), loo(models.size()), npar(models.size());
	std::vector<int> order;
	for (auto &row : result.rows)
	{
		int i = row.original_index;
		waic[i] = row.waic;
		loo[i] = row.loo_ic;
		ic[i] = use_loo ? row.loo_ic : row.waic;
		npar[i] = row.npar;
		order.push_back(i);
	}
	std::vector<int> by_size = order;
	std::stable_sort(by_size.begin(), by_size.end(), [&](int a, int b) { return npar[a] < npar[b]; });

	// No verdict without a criterion for every model.
	const bool has_criterion = std::all_of(order.begin(), order.end(), [&](int i) { return std::isfinite(ic[i]); });
	if (!result.comparable() || !result.same_scale() || !has_criterion)
	{
		blocks.push_back(modelCards(by_size, models, labels, -1, npar));
		blocks.push_back(plainCriteria(by_size, labels, npar, {{QStringLiteral("LOO-IC"), loo}, {QStringLiteral("WAIC"), waic}}));
		return blocks;
	}

	std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return ic[a] < ic[b]; });
	const int best = order[0];

	// Difference from the best model and its standard error, and the log Bayes factor of the best model against each
	// other one, from the pairwise comparisons (a is model index_a, the first in the list of models).
	std::vector<double> delta(models.size(), 0), se(models.size(), std::nan("")), log_bf(models.size(), std::nan(""));
	for (auto &pair : result.pairs)
	{
		int a = result.rows[pair.index_a].original_index, b = result.rows[pair.index_b].original_index;
		double d = use_loo ? pair.delta_loo : pair.delta_waic;  // IC_a − IC_b
		double s = use_loo ? pair.se_loo_diff : pair.se_diff;
		if (a == best) { delta[b] = -d; se[b] = s; log_bf[b] = pair.log_bf; }
		else if (b == best) { delta[a] = d; se[a] = s; log_bf[a] = -pair.log_bf; }
	}
	for (int i : order) if (i != best && !(delta[i] > 0)) delta[i] = ic[i] - ic[best];

	// ── Verdict ──
	const int second = order[1];
	const bool clear = std::isfinite(se[second]) ? delta[second] > 2 * se[second] : delta[second] > 4;
	QString diff = std::isfinite(se[second]) ? QStringLiteral("Δ%1 = %2 ± %3").arg(ic_name, num(delta[second], 1), num(se[second], 1))
	                                          : QStringLiteral("Δ%1 = %2").arg(ic_name, num(delta[second], 1));
	const bool has_se = std::isfinite(se[second]);
	if (clear)
		blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Good, tr("%1 predicts best").arg(labels[best]),
		        (has_se ? tr("It has the lowest %1. The next model, %2, is worse by more than two standard errors (%3).")
		                : tr("It has the lowest %1. The next model, %2, is worse by more than 4 (%3); the standard error of the "
		                     "difference is not known.")).arg(ic_name, labels[second], diff)));
	else
		blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Neutral, tr("No clear winner between %1 and %2").arg(labels[best], labels[second]),
		        (has_se ? tr("The difference in %1 is within two standard errors (%2), so the data do not clearly favor either.")
		                : tr("The difference in %1 is below 4 (%2), so the data do not clearly favor either; its standard error is "
		                     "not known.")).arg(ic_name, diff)));

	blocks.push_back(modelCards(by_size, models, labels, best, npar));

	// ── Criteria ──
	{
		using K = TableBlock::Kind;
		std::vector<TableBlock::Column> cols = {
			{tr("Model"), 1.2, K::Text},
			{tr("Parameters"), 1.5, K::Number, Qt::AlignRight},
			{QStringLiteral("Δ") + ic_name, 2.4, K::Bar, Qt::AlignLeft, tr("Distance from the best model")},
			{QStringLiteral("SE"), 1.0, K::Number, Qt::AlignRight, tr("Standard error of the difference")},
			{QStringLiteral("LOO-IC"), 1.4, K::Number, Qt::AlignRight, tr("Leave-one-out information criterion (PSIS-LOO)")},
			{QStringLiteral("WAIC"), 1.4, K::Number, Qt::AlignRight, tr("Widely applicable information criterion")}
		};
		if (result.has_bayes_factors)
			cols.push_back({tr("log BF"), 1.2, K::Number, Qt::AlignRight,
			                tr("Log Bayes factor of the best model against this one. It depends on the priors of the terms that differ.")});
		double maxd = 0;
		for (int i : order) maxd = std::max(maxd, delta[i]);
		const ReportColor accent = ThemeRole::Accent;
		std::vector<TableBlock::Row> rows;
		for (int i : order)
		{
			TableBlock::Row row(cols.size());
			row[0].text = labels[i];
			row[0].tone = ReportTone::Strong;
			row[1].text = parameterCount(npar[i]);
			if (i == best)
			{
				row[2].sub = tr("best");
				row[2].tone = ReportTone::Good;
			}
			else
			{
				row[2].bar = maxd > 0 ? delta[i] / maxd : 0;
				row[2].bar_color = accent;
				row[2].text = num(delta[i], 1);
				row[3].text = num(se[i], 1);
			}
			row[4].text = num(loo[i], 1);
			row[4].tone = use_loo && i == best ? ReportTone::Strong : ReportTone::Normal;
			row[5].text = num(waic[i], 1);
			row[5].tone = !use_loo && i == best ? ReportTone::Strong : ReportTone::Normal;
			if (result.has_bayes_factors)
				row[6].text = i == best ? QString() : num(log_bf[i], 1);
			rows.push_back(std::move(row));
		}
		std::vector<ReportBlockPtr> children;
		children.push_back(std::make_unique<TableBlock>(std::move(cols), std::move(rows)));
		blocks.push_back(std::make_unique<CardBlock>(tr("Predictive accuracy"),
		        tr("Lower is better · differences within two standard errors are not meaningful"), std::move(children)));
	}

	// ── Reliability of the criteria: Pareto k, pointwise p_WAIC ──
	{
		std::vector<const stats::Model *> sorted;
		QStringList names;
		for (int i : by_size) { sorted.push_back(models[i]); names << labels[i]; }
		if (auto card = reliabilityCard(sorted, names)) blocks.push_back(std::move(card));
	}

	return blocks;
}


// ── Post-hoc comparisons ─────────────────────────────────────────────────────────────────────────────────────────────

std::vector<ReportBlockPtr> buildPostHocReport(const stats::Model &m, const QString &label, const PostHocSpec &spec,
                                               const std::vector<PostHocGroup> &groups)
{
	std::vector<ReportBlockPtr> blocks;
	using Col = TableBlock::Column;
	using K = TableBlock::Kind;
	const Qt::Alignment right = Qt::AlignRight;

	const bool bayes = m.is_bayesian();
	const bool trend = !spec.trend.isEmpty();
	const bool by = !spec.by.isEmpty();
	const bool identity = (m.link == "identity");
	const QString scale = scaleText(m);
	const QString response_unit = qs(m.response_unit.unit);
	const int conf = qRound(spec.conf_level * 100);
	const QString interval = bayes ? tr("%1% CrI").arg(conf) : tr("%1% CI").arg(conf);

	// Significance of a contrast: p < .05, or pd ≥ 97.5% (the Bayesian counterpart of a two-sided p of .05).
	auto significant = [](const stats::ContrastResult &c, intptr_t i) {
		double v = i < c.p_value.size() ? c.p_value[i] : std::nan("");
		return c.is_bayesian ? v >= 0.975 : v < 0.05;
	};

	intptr_t nlevels = 0, npairs = 0, nsig = 0;
	for (auto &g : groups)
	{
		nlevels = std::max(nlevels, g.emm.levels.size());
		npairs += g.contrasts.label.size();
		for (intptr_t i = 0; i < g.contrasts.label.size(); i++)
			if (significant(g.contrasts, i)) nsig++;
	}

	// ── Heading ──
	{
		QString title = trend ? tr("Slopes of %1 by %2").arg(spec.trend, spec.factor) : tr("Comparisons of %1").arg(spec.factor);
		QString mono = trend ? QStringLiteral("emtrends(~ %1%2, var = %3)").arg(spec.factor, by ? QStringLiteral(" | ") + spec.by : QString(), spec.trend)
		                     : QStringLiteral("emmeans(~ %1%2)").arg(spec.factor, by ? QStringLiteral(" | ") + spec.by : QString());
		mono += QStringLiteral(" · pairwise");
		QString status = npairs == 0 ? QString()
		                 : nsig == 0 ? tr("No pair differs")
		                 : tr("%1 of %2 pairs differ").arg(nsig).arg(npairs);
		blocks.push_back(std::make_unique<TitleBlock>(title, label, mono, status,
		                                              nsig > 0 ? ReportTone::Good : ReportTone::Neutral));
	}

	if (groups.empty())
		return blocks;

	// The fit's warning, when its standard errors may not be meaningful (audit A7-F10): the tables are shown, the
	// warning above them.
	{
		const String w = stats::posthoc_fit_warning(m);
		if (!w.empty())
			blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Warning, tr("The fit carries a warning"),
			                                               qs(m.fit_warning.empty() ? w : m.fit_warning)));
	}
	// A Bayesian fit whose posterior was not saved (an earlier version): the
	// intervals approximate (audit A7-F9).
	if (bayes && !groups.front().emm.posterior_note.empty())
		blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Neutral, tr("Normal approximation"),
		                                               qs(groups.front().emm.posterior_note)));

	// ── Headline tiles ──
	{
		std::vector<TilesBlock::Tile> tiles;
		TilesBlock::Tile levels;
		levels.label = tr("Levels");
		levels.value = integer(nlevels);
		levels.note = by ? tr("for each level of %1").arg(spec.by) : spec.factor;
		tiles.push_back(levels);

		TilesBlock::Tile pairs;
		pairs.label = tr("Pairs");
		pairs.value = integer(npairs);
		pairs.note = by ? tr("in %1 groups").arg(groups.size()) : tr("pairwise contrasts");
		tiles.push_back(pairs);

		TilesBlock::Tile sig;
		sig.label = bayes ? tr("Credible") : tr("Significant");
		sig.value = integer(nsig);
		sig.note = bayes ? tr("pd ≥ 97.5%") : tr("p < .05");
		sig.bar = npairs > 0 ? double(nsig) / double(npairs) : 0;
		sig.tip = bayes ? tr("Contrasts whose probability of direction is at least 97.5%")
		                : tr("Contrasts whose adjusted p value is below .05");
		tiles.push_back(sig);

		TilesBlock::Tile adj;
		adj.label = tr("Adjustment");
		if (bayes)
		{
			adj.value = tr("None");
			adj.note = tr("pd is not adjusted");
		}
		else
		{
			adj.value = spec.adjustment == QLatin1String("holm") ? tr("Holm")
			            : spec.adjustment == QLatin1String("bonferroni") ? tr("Bonferroni") : tr("None");
			// With a "within" factor the family of the adjustment is each level of it (as emmeans' by groups).
			adj.note = spec.adjustment == QLatin1String("none") ? tr("p values not adjusted")
			           : by ? tr("within each level of %1").arg(spec.by) : tr("for multiple comparisons");
		}
		tiles.push_back(adj);
		blocks.push_back(std::make_unique<TilesBlock>(std::move(tiles)));
	}

	// The "by" column shows each group's level on its first row only, so that groups read as blocks.
	auto byCell = [](const QString &level, bool first) {
		TableBlock::Cell c;
		c.text = first ? level : QString();
		c.tone = ReportTone::Strong;
		return c;
	};

	// ── Marginal means (or slopes) ──
	{
		double maxabs = 0, lo_all = 0, hi_all = 0;
		bool any = false;
		for (auto &g : groups)
		{
			for (intptr_t i = 0; i < g.emm.emmean.size(); i++)
			{
				if (std::isfinite(g.emm.emmean[i])) maxabs = std::max(maxabs, std::abs(g.emm.emmean[i]));
				double lo = g.emm.lower_ci[i], hi = g.emm.upper_ci[i];
				if (!std::isfinite(lo) || !std::isfinite(hi)) continue;
				lo_all = any ? std::min(lo_all, lo) : lo;
				hi_all = any ? std::max(hi_all, hi) : hi;
				any = true;
			}
		}
		const int dec = decimalsFor(maxabs);

		std::vector<Col> cols;
		if (by) cols.push_back({spec.by, 1.4, K::Text});
		cols.push_back({spec.factor, 1.6, K::Text});
		cols.push_back({trend ? tr("Slope") : tr("Mean"), 1.2, K::Number, right,
		                trend ? tr("Estimated slope of %1").arg(spec.trend)
		                : bayes ? tr("Estimated marginal mean (posterior mean)")
		                : tr("Estimated marginal mean")});
		cols.push_back({interval, 2.0, K::Number, right, bayes ? tr("Credible interval") : tr("Confidence interval")});
		cols.push_back({QString(), 3.0, K::Forest, Qt::AlignHCenter, tr("Estimates and intervals on a common axis")});
		cols.push_back({bayes ? tr("SD") : tr("SE"), 1.0, K::Number, right,
		                bayes ? tr("Posterior standard deviation") : tr("Standard error")});

		std::vector<TableBlock::Row> rows;
		for (auto &g : groups)
		{
			for (intptr_t i = 0; i < g.emm.levels.size(); i++)
			{
				TableBlock::Row row;
				if (by) row.push_back(byCell(g.by_level, i == 0));
				TableBlock::Cell level;
				level.text = qs(g.emm.levels[i]);
				row.push_back(level);
				TableBlock::Cell est;
				est.text = num(g.emm.emmean[i], dec);
				est.tip = QString::number(g.emm.emmean[i], 'g', 10);
				if (!identity && !trend && i < g.emm.emmean_link.size())
					est.tip += QLatin1Char('\n') + tr("%1 on the %2").arg(num(g.emm.emmean_link[i], 4), scale);
				row.push_back(est);
				TableBlock::Cell ci;
				ci.text = num(g.emm.lower_ci[i], dec) + QStringLiteral(" – ") + num(g.emm.upper_ci[i], dec);
				ci.tone = ReportTone::Dim;
				row.push_back(ci);
				TableBlock::Cell forest;
				if (std::isfinite(g.emm.lower_ci[i]) && std::isfinite(g.emm.upper_ci[i]))
				{
					forest.has_mark = true;
					forest.estimate = g.emm.emmean[i];
					forest.lower = g.emm.lower_ci[i];
					forest.upper = g.emm.upper_ci[i];
					forest.filled = true;
				}
				row.push_back(forest);
				TableBlock::Cell se;
				se.text = num(g.emm.se[i], dec);
				se.tone = ReportTone::Dim;
				row.push_back(se);
				rows.push_back(std::move(row));
			}
		}

		double span = hi_all - lo_all;
		if (!(span > 0)) span = std::max(1.0, std::abs(hi_all));
		double axis_lo = lo_all - span * 0.08, axis_hi = hi_all + span * 0.08;
		auto table = std::make_unique<TableBlock>(std::move(cols), std::move(rows));
		table->setAxis(axis_lo, axis_hi, niceTicks(axis_lo, axis_hi), (trend || !identity) ? QString() : response_unit);

		QStringList caption;
		if (trend && !identity)
			// Slopes of a GLM are on the link scale, never back-transformed (audit A7-F13).
			caption << tr("Change in the linear predictor of %1 (%2) per unit of %3, at each level of %4")
			               .arg(response(m), scale, spec.trend, spec.factor);
		else if (trend)
			caption << tr("Change in %1 per unit of %2, at each level of %3").arg(response(m), spec.trend, spec.factor);
		else if (!response_unit.isEmpty())
			caption << tr("Predicted %1, in %2").arg(response(m), response_unit);
		else
			caption << tr("Predicted %1").arg(response(m));
		if (!identity && !trend)
			caption << tr("on the response scale");
		caption << tr("averaged over the other factors");
		// The offset is held at its mean, as emmeans does (audit A7-F3).
		if (!trend && !groups.empty() && std::isfinite(groups.front().emm.offset_value))
			caption << tr("at the mean of the offset %1 (%2)")
			               .arg(qs(groups.front().emm.offset_name), QString::number(groups.front().emm.offset_value, 'g', 4));
		caption << (bayes ? tr("%1% credible intervals").arg(conf) : tr("%1% confidence intervals").arg(conf));

		std::vector<ReportBlockPtr> children;
		children.push_back(std::move(table));
		blocks.push_back(std::make_unique<CardBlock>(trend ? tr("Slopes") : tr("Estimated marginal means"),
		                                             caption.join(QStringLiteral(" · ")), std::move(children)));
	}

	// ── Pairwise contrasts ──
	if (npairs > 0)
	{
		// t if any contrast of any group is referred to a t distribution (a
		// finite df, or a Satterthwaite df that could not be computed), z if
		// every one is referred to the standard normal (audit A7-F13: the
		// heading used to follow the first group only).
		bool t_dist = false;
		QString zero_note;
		for (auto &g : groups)
		{
			for (intptr_t i = 0; i < g.contrasts.label.size(); i++)
			{
				const double df = i < g.contrasts.dfs.size() ? g.contrasts.dfs[i] : g.contrasts.df;
				if (!std::isinf(df)) t_dist = true;
			}
			if (!g.contrasts.note.empty()) zero_note = qs(g.contrasts.note);
		}
		// Unadjusted intervals of the differences, for the plot: estimate ± critical value × SE, the
		// critical value of each row's reference (t with its df: Satterthwaite's for Gaussian mixed
		// models; the standard normal for df = ∞).
		const double alpha = 1 - spec.conf_level;
		auto crit_of = [&](const stats::ContrastResult &c, intptr_t i) -> double {
			const double df = i < c.dfs.size() ? c.dfs[i] : c.df;
			if (std::isnan(df) || df <= 0) return std::nan("");
			if (std::isfinite(df)) return boost::math::quantile(boost::math::students_t(df), 1 - alpha / 2);
			return boost::math::quantile(boost::math::normal(), 1 - alpha / 2);
		};

		// The interval of row i: for a Bayesian fit, the credible interval the
		// engine took from the posterior of the coefficient table (audit
		// A7-F9), as the scripts print it.
		auto bounds_of = [&](const stats::ContrastResult &c, intptr_t i, double &lo, double &hi) -> bool {
			const double e = c.estimate[i], se = c.se[i];
			if (c.is_bayesian && i < c.lower.size() && i < c.upper.size())
			{
				lo = c.lower[i];
				hi = c.upper[i];
				return std::isfinite(e) && std::isfinite(lo) && std::isfinite(hi);
			}
			const double crit = crit_of(c, i);
			if (!std::isfinite(e) || !std::isfinite(se) || !std::isfinite(crit)) return false;
			lo = e - crit * se;
			hi = e + crit * se;
			return true;
		};

		double maxabs = 0, lo_all = 0, hi_all = 0;
		for (auto &g : groups)
		{
			for (intptr_t i = 0; i < g.contrasts.estimate.size(); i++)
			{
				double lo, hi;
				if (!bounds_of(g.contrasts, i, lo, hi)) continue;
				maxabs = std::max(maxabs, std::abs(g.contrasts.estimate[i]));
				lo_all = std::min(lo_all, lo);
				hi_all = std::max(hi_all, hi);
			}
		}
		const int dec = decimalsFor(maxabs);

		std::vector<Col> cols;
		if (by) cols.push_back({spec.by, 1.4, K::Text});
		cols.push_back({tr("Contrast"), 2.0, K::Text});
		cols.push_back({tr("Difference"), 1.2, K::Number, right, tr("Estimated difference between the two levels")});
		cols.push_back({QString(), 3.0, K::Forest, Qt::AlignHCenter,
		                tr("Differences and unadjusted %1% intervals; the vertical line is zero (no difference)").arg(conf)});
		cols.push_back({bayes ? tr("SD") : tr("SE"), 1.0, K::Number, right,
		                bayes ? tr("Posterior standard deviation") : tr("Standard error")});
		if (!bayes)
			cols.push_back({t_dist ? QStringLiteral("t") : QStringLiteral("z"), 1.0, K::Number, right, tr("Test statistic")});
		cols.push_back({bayes ? QStringLiteral("pd") : QStringLiteral("p"), 1.1, K::Chip, right,
		                bayes ? tr("Probability of direction: the posterior probability that the difference has the sign "
		                           "of its estimate. 97.5% corresponds to a two-sided p of .05.")
		                      : tr("p value of the test that the two levels do not differ")});

		std::vector<TableBlock::Row> rows;
		for (auto &g : groups)
		{
			auto &c = g.contrasts;
			for (intptr_t i = 0; i < c.label.size(); i++)
			{
				const bool sig = significant(c, i);
				const ReportTone sec = sig ? ReportTone::Normal : ReportTone::Dim;
				TableBlock::Row row;
				if (by) row.push_back(byCell(g.by_level, i == 0));
				TableBlock::Cell name;
				// "a - i" reads better with a real minus sign and thin spaces.
				name.text = qs(c.label[i]).replace(QStringLiteral(" - "), QStringLiteral(" − "));
				name.tone = sig ? ReportTone::Strong : ReportTone::Normal;
				row.push_back(name);
				TableBlock::Cell est;
				est.text = num(c.estimate[i], dec);
				est.tone = sig ? ReportTone::Strong : ReportTone::Dim;
				est.tip = QString::number(c.estimate[i], 'g', 10);
				row.push_back(est);
				TableBlock::Cell forest;
				double lo_i, hi_i;
				if (bounds_of(c, i, lo_i, hi_i))
				{
					forest.has_mark = true;
					forest.estimate = c.estimate[i];
					forest.lower = lo_i;
					forest.upper = hi_i;
					forest.filled = sig;
				}
				row.push_back(forest);
				TableBlock::Cell se;
				se.text = num(c.se[i], dec);
				se.tone = sec;
				row.push_back(se);
				if (!bayes)
				{
					TableBlock::Cell st;
					st.text = i < c.stat.size() ? num(c.stat[i], 2) : QString();
					st.tone = sec;
					row.push_back(st);
				}
				TableBlock::Cell pc;
				double v = i < c.p_value.size() ? c.p_value[i] : std::nan("");
				pc.text = bayes ? pdText(v) : pText(v);
				pc.tip = (bayes ? QStringLiteral("pd = ") : QStringLiteral("p = ")) + QString::number(v, 'g', 4);
				pc.tone = sig ? ReportTone::Accent : ReportTone::Neutral;
				row.push_back(pc);
				rows.push_back(std::move(row));
			}
		}

		lo_all = std::min(lo_all, 0.0);
		hi_all = std::max(hi_all, 0.0);
		double span = hi_all - lo_all;
		if (!(span > 0)) span = 1;
		double axis_lo = lo_all - span * 0.06, axis_hi = hi_all + span * 0.06;
		auto table = std::make_unique<TableBlock>(std::move(cols), std::move(rows));
		table->setAxis(axis_lo, axis_hi, niceTicks(axis_lo, axis_hi), (identity && !trend) ? response_unit : QString());

		QStringList caption;
		if (trend)
			caption << (identity ? tr("Differences between slopes") : tr("Differences between slopes on the %1").arg(scale));
		else if (!identity)
			caption << tr("Differences on the %1").arg(scale);
		else if (!response_unit.isEmpty())
			caption << tr("Differences in %1, in %2").arg(response(m), response_unit);
		else
			caption << tr("Differences in %1").arg(response(m));
		if (bayes)
			caption << tr("pd: probability of direction");
		else if (spec.adjustment == QLatin1String("holm"))
			caption << tr("p values adjusted with Holm's method");
		else if (spec.adjustment == QLatin1String("bonferroni"))
			caption << tr("p values adjusted with Bonferroni's method");
		else
			caption << tr("p values not adjusted for multiple comparisons");
		caption << tr("unadjusted %1% intervals").arg(conf);
		if (by && !bayes && spec.adjustment != QLatin1String("none"))
			caption << tr("adjusted within each level of %1").arg(spec.by);

		std::vector<ReportBlockPtr> children;
		children.push_back(std::move(table));
		blocks.push_back(std::make_unique<CardBlock>(tr("Pairwise contrasts"), caption.join(QStringLiteral(" · ")),
		                                             std::move(children)));
		// Contrasts that are 0 by construction (slopes of a covariate that does not interact with the factor).
		if (!zero_note.isEmpty())
			blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Neutral, tr("Contrasts without a test"), zero_note));
	}

	return blocks;
}


// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════
//  Collinearity
// ═════════════════════════════════════════════════════════════════════════════════════════════════════════════════════

std::vector<ReportBlockPtr> buildCollinearityReport(const stats::Model &m, const stats::CollinearityResult &result)
{
	using Col = TableBlock::Column;
	using K = TableBlock::Kind;
	const Qt::Alignment right = Qt::AlignRight;
	const bool bayes = m.is_bayesian();

	bool source = false;
	for (intptr_t i = 0; i < result.source.size(); i++) source = source || !result.source[i].empty();

	std::vector<Col> cols;
	cols.push_back({tr("Term"), 3.0, K::Text});
	cols.push_back({QStringLiteral("df"), 0.8, K::Number, right, tr("Number of independent contrasts of the term")});
	cols.push_back({QStringLiteral("VIF"), 1.2, K::Chip, right,
	                tr("Variance inflation factor, at the means of the numeric predictors and on average over the levels of the "
	                   "factors. For a term with several contrasts: GVIF^(1/df).")});
	cols.push_back({bayes ? tr("SD factor") : tr("SE factor"), 1.2, K::Number, right,
	                bayes ? tr("Square root of the VIF: how many times larger the posterior standard deviation is than if the term were "
	                           "unrelated to the others")
	                      : tr("Square root of the VIF: how many times larger the standard error is than if the term were unrelated "
	                           "to the others")});
	if (result.interaction)
		cols.push_back({tr("As coded"), 1.2, K::Number, right,
		                tr("VIF of the coefficients as they appear in the table of the fixed effects. In a model with an interaction, it "
		                   "depends on the coding of the factors and on the origin of the numeric predictors.")});
	if (source)
		cols.push_back({tr("Main source"), 2.0, K::Text, Qt::AlignLeft, tr("The term whose removal would lower the VIF most")});

	auto name = [](const String &term) { return qs(term).replace(QLatin1Char(':'), QStringLiteral(" × ")); };
	auto vif = [](double v) { return std::isnan(v) ? QStringLiteral("–") : num(v, v < 9.995 ? 2 : 1); };
	std::vector<TableBlock::Row> rows;
	for (intptr_t i = 0; i < result.term.size(); i++)
	{
		const double v = result.vif[i];
		TableBlock::Row row;
		TableBlock::Cell term, df, value, factor;
		term.text = name(result.term[i]);
		row.push_back(term);
		df.text = integer((intptr_t) result.df[i]);
		row.push_back(df);
		value.text = vif(v);
		value.tone = v >= stats::vif_moderate ? ReportTone::Warning : ReportTone::Neutral;
		value.tip = result.df[i] > 1 ? tr("GVIF = %1").arg(QString::number(result.gvif[i], 'g', 6)) : QString::number(v, 'g', 6);
		row.push_back(value);
		factor.text = num(result.se_factor[i], 2);
		row.push_back(factor);
		if (result.interaction)
		{
			TableBlock::Cell coded;
			coded.text = vif(result.vif_coded[i]);
			coded.tone = ReportTone::Dim;
			row.push_back(coded);
		}
		if (source)
		{
			TableBlock::Cell cell;
			cell.text = name(result.source[i]);
			row.push_back(cell);
		}
		rows.push_back(std::move(row));
	}

	QStringList text;
	for (auto &note : stats::collinearity_notes(m, result, String(" × "))) text << qs(note);
	const double worst = result.max_vif();
	const bool high = worst >= stats::vif_moderate;
	const QString verdict = !high ? text.takeFirst()
	    : worst >= stats::vif_high ? tr("Some terms have a high VIF (10 or more)") : tr("Some terms have a moderate VIF (between 5 and 10)");

	std::vector<ReportBlockPtr> blocks;
	std::vector<ReportBlockPtr> children;
	children.push_back(std::make_unique<TableBlock>(std::move(cols), std::move(rows)));
	blocks.push_back(std::make_unique<CardBlock>(tr("Variance inflation factors"),
	                                             tr("5 and 10 are conventional limits, not tests"), std::move(children)));
	blocks.push_back(std::make_unique<BannerBlock>(high ? ReportTone::Warning : ReportTone::Good, verdict,
	                                               text.join(QStringLiteral("\n\n"))));
	return blocks;
}

} // namespace phonometrica
