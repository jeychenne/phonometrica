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
 * Purpose: The Summary tab of the analysis view: the summary of a model as a report, as text and as a LaTeX table.    *
 * See analysis_view.hpp.                                                                                              *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <algorithm>
#include <boost/math/special_functions/trigamma.hpp>
#include <QApplication>
#include <QClipboard>
#include <phon/analysis/model_comparison.hpp>
#include <phon/analysis/posthoc_text.hpp>
#include <phon/analysis/predict.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/analysis_view_internal.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/model_report.hpp>
#include <phon/gui/report_view.hpp>

namespace phonometrica {

// =====================================================================
// Summary export
// =====================================================================

void AnalysisView::onCopySummary()
{
	auto text = m_summary->toPlainText();
	if (!text.isEmpty()) {
		QApplication::clipboard()->setText(text);
	}
}

void AnalysisView::onSaveSummaryText()
{
	auto text = m_summary->toPlainText();
	if (text.isEmpty()) return;

	QString path = getSaveFileName(this,
		tr("Save summary"),
		tr("Text file (*.txt)"));
	if (path.isEmpty()) return;

	saveTextFile(this, tr("Save summary"), path, text.toUtf8());
}

void AnalysisView::onSaveSummaryLatex()
{
	if (m_current_model < 0 || m_current_model >= m_analysis->model_count()) return;

	QString path = getSaveFileName(this,
		tr("Save as LaTeX"),
		tr("LaTeX file (*.tex)"));
	if (path.isEmpty()) return;

	auto &m = m_analysis->model(m_current_model);
	QString tex = formatLatex(m);

	saveTextFile(this, tr("Save as LaTeX"), path, tex.toUtf8());
}

QString AnalysisView::formatLatex(const stats::Model &m) const
{
	QString tex;

	tex += QStringLiteral("\\begin{table}[ht]\n");
	tex += QStringLiteral("\\centering\n");

	// Escape LaTeX special chars in formula
	QString formula = QString::fromUtf8(m.formula.data(), (int)m.formula.size());
	formula.replace('_', QStringLiteral("\\_"));
	formula.replace('~', QStringLiteral("$\\sim$"));
	formula.replace('|', QStringLiteral("$|$"));   // a dash in the default font encoding

	// Caption: formula followed by the estimation method, so that
	// readers of the exported table can tell at a glance whether the
	// fit was frequentist (ML or REML) or Bayesian. Mirrors the
	// "Estimation:" line in the in-app and scripting summaries.
	QString estimation_text;
	if (m.is_bayesian()) {
		estimation_text = QString::fromUtf8(m.estimation_label());
	} else if (m.has_smooth_terms()) {
		estimation_text = QString::fromUtf8(m.estimation_label());   // names the smoothing criterion
	} else if (m.method == stats::Method::REML) {
		estimation_text = QStringLiteral("Frequentist (restricted maximum likelihood)");
	} else if (m.quadrature > 1) {
		estimation_text = QStringLiteral("Frequentist (maximum likelihood, adaptive quadrature with %1 nodes)").arg(m.quadrature);
	} else {
		estimation_text = QStringLiteral("Frequentist (maximum likelihood)");
	}
	// Factors with sum contrasts, whose coefficients are not differences from the reference level.
	QString contrasts_text;
	if (auto factors = stats::sum_coded_factors(m); !factors.empty())
	{
		QStringList names;
		for (auto &f : factors)
		{
			QString name = QString::fromUtf8(f.first.data(), (int) f.first.size());
			name.replace('_', QStringLiteral("\\_"));
			name.replace('&', QStringLiteral("\\&"));
			names << name;
		}
		contrasts_text = QStringLiteral(" Sum contrasts: %1.").arg(names.join(QStringLiteral(", ")));
	}
	tex += QStringLiteral("\\caption{") + formula + QStringLiteral(". Estimation: ") + estimation_text
	       + QStringLiteral(".") + contrasts_text + QStringLiteral("}\n");

	if (m.is_bayesian() && !m.posterior_mean.empty())
	{
		tex += QStringLiteral("\\begin{tabular}{lrrrrr}\n");
		tex += QStringLiteral("\\hline\n");
		tex += QStringLiteral(" & Post.~Mean & Post.~SD & CI$_{2.5}$ & CI$_{97.5}$ & pd \\\\\n");
		tex += QStringLiteral("\\hline\n");

		for (intptr_t i = 0; i < m.nfixed; i++)
		{
			QString name = QString::fromUtf8(m.coef_names[i].data(), (int)m.coef_names[i].size());
			name.replace('_', QStringLiteral("\\_"));
			name.replace('&', QStringLiteral("\\&"));

			double post_mean = (i < m.posterior_mean.size()) ? m.posterior_mean[i] : m.beta[i];
			double post_sd = (i < m.posterior_sd.size()) ? m.posterior_sd[i] : m.se[i];
			double ci_lo = (i < m.ci_lower.size()) ? m.ci_lower[i] : 0.0;
			double ci_hi = (i < m.ci_upper.size()) ? m.ci_upper[i] : 0.0;
			double pd_val = (i < m.pd.size()) ? m.pd[i] : 0.0;

			tex += QStringLiteral("%1 & %2 & %3 & %4 & %5 & %6 \\\\\n")
				.arg(name)
				.arg(post_mean, 0, 'f', 4)
				.arg(post_sd, 0, 'f', 4)
				.arg(ci_lo, 0, 'f', 4)
				.arg(ci_hi, 0, 'f', 4)
				.arg(pd_val, 0, 'f', 4);
		}
	}
	else
	{
		tex += QStringLiteral("\\begin{tabular}{lrrrr}\n");
		tex += QStringLiteral("\\hline\n");

		const char *stat_label = m.coef_tests_use_t() ? "$t$" : "$z$";   // audit A2-F13
		tex += QStringLiteral(" & Estimate & Std.~Error & %1 & $p$ \\\\\n")
			.arg(QString::fromUtf8(stat_label));
		tex += QStringLiteral("\\hline\n");

		for (intptr_t i = 0; i < m.nfixed; i++)
		{
			QString name = QString::fromUtf8(m.coef_names[i].data(), (int)m.coef_names[i].size());
			name.replace('_', QStringLiteral("\\_"));
			name.replace('&', QStringLiteral("\\&"));

			QString pval;
			if (m.p[i] < 0.001)
				pval = QStringLiteral("$<$\\,0.001");
			else
				pval = QString::number(m.p[i], 'f', 4);

			tex += QStringLiteral("%1 & %2 & %3 & %4 & %5 \\\\\n")
				.arg(name)
				.arg(m.beta[i], 0, 'f', 4)
				.arg(m.se[i], 0, 'f', 4)
				.arg(m.stat[i], 0, 'f', 3)
				.arg(pval);
		}
	}

	tex += QStringLiteral("\\hline\n");
	tex += QStringLiteral("\\end{tabular}\n\n");

	// Joint tests of the terms, under the same conditions as in the report and in the text.
	if (const auto tests = stats::summary_joint_tests(m); !tests.term.empty())
	{
		const bool chi = tests.chi_square;
		tex += QStringLiteral("\\medskip\n");
		tex += chi ? QStringLiteral("\\begin{tabular}{lrrr}\n") : QStringLiteral("\\begin{tabular}{lrrrr}\n");
		tex += QStringLiteral("\\hline\n");
		tex += chi ? QStringLiteral("Term & df & $\\chi^2$ & $p$ \\\\\n")
		           : QStringLiteral("Term & df$_1$ & df$_2$ & $F$ & $p$ \\\\\n");
		tex += QStringLiteral("\\hline\n");
		for (intptr_t i = 0; i < tests.term.size(); i++)
		{
			QString name = QString::fromUtf8(tests.term[i].data(), (int) tests.term[i].size());
			name.replace('_', QStringLiteral("\\_"));
			name.replace('&', QStringLiteral("\\&"));
			const double df2 = tests.df2[i], p = tests.p_value[i];
			tex += name + QStringLiteral(" & ") + QString::number(tests.df1[i], 'f', 0);
			if (!chi)
				tex += QStringLiteral(" & ") + (std::isnan(df2) ? QStringLiteral("--")
				                                : std::isinf(df2) ? QStringLiteral("$\\infty$") : QString::number(df2, 'f', 2));
			tex += QStringLiteral(" & ") + QString::number(chi ? tests.stat[i] * tests.df1[i] : tests.stat[i], 'f', 3);
			tex += QStringLiteral(" & ") + (std::isnan(p) ? QStringLiteral("--")
			                                : p < 0.001 ? QStringLiteral("$<$\\,0.001") : QString::number(p, 'f', 4));
			tex += QStringLiteral(" \\\\\n");
		}
		tex += QStringLiteral("\\hline\n");
		tex += QStringLiteral("\\end{tabular}\n\n");
	}

	// Random effects table (if any)
	if (m.has_random_effects())
	{
		// Same Corr-column logic as the text display: only show if any
		// group has random slopes (q > 1). For q = 1 throughout we keep
		// the legacy 4-column tabular.
		bool show_corr = false;
		for (intptr_t g = 0; g < m.random_effects.size(); g++) {
			if (m.random_effects[g].term_names.size() > 1) {
				show_corr = true;
				break;
			}
		}

		// cov_chol is the packed lower-triangular raw Cholesky factor L
		// (NOT log-diagonal), packed row by row. Element (r, c)
		// with 0-indexed r ≥ c lives at cov_chol[r*(r+1)/2 + c].
		auto chol_at = [](const Array<double> &cc, intptr_t r0, intptr_t c0) -> double {
			intptr_t idx = r0 * (r0 + 1) / 2 + c0;
			return (idx < cc.size()) ? cc[idx] : 0.0;
		};
		auto cov_st = [&](const Array<double> &cc, intptr_t s0, intptr_t t0) -> double {
			if (s0 > t0) std::swap(s0, t0);
			double sum = 0.0;
			for (intptr_t k = 0; k <= s0; k++) {
				sum += chol_at(cc, s0, k) * chol_at(cc, t0, k);
			}
			return sum;
		};

		tex += QStringLiteral("\\medskip\n");
		if (show_corr) {
			tex += QStringLiteral("\\begin{tabular}{lrrrr}\n");
		} else {
			tex += QStringLiteral("\\begin{tabular}{lrrr}\n");
		}
		tex += QStringLiteral("\\hline\n");
		if (show_corr) {
			tex += QStringLiteral("Group & Variance & Std.~Dev. & Levels & Corr \\\\\n");
		} else {
			tex += QStringLiteral("Group & Variance & Std.~Dev. & Levels \\\\\n");
		}
		tex += QStringLiteral("\\hline\n");

		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			auto &re = m.random_effects[g];
			QString gname = QString::fromUtf8(re.group_name.data(), (int)re.group_name.size());
			gname.replace('_', QStringLiteral("\\_"));

			for (intptr_t t = 0; t < re.term_names.size(); t++)
			{
				double var = (t < re.variance.size()) ? re.variance[t] : 0.0;
				double sd = std::sqrt(std::max(var, 0.0));

				if (t == 0) {
					if (show_corr) {
						tex += QStringLiteral("%1 & %2 & %3 & %4 & \\\\\n")
							.arg(gname)
							.arg(var, 0, 'f', 4)
							.arg(sd, 0, 'f', 4)
							.arg(re.nlevels);
					} else {
						tex += QStringLiteral("%1 & %2 & %3 & %4 \\\\\n")
							.arg(gname)
							.arg(var, 0, 'f', 4)
							.arg(sd, 0, 'f', 4)
							.arg(re.nlevels);
					}
				} else {
					QString tname = QString::fromUtf8(re.term_names[t].data(),
					                                   (int)re.term_names[t].size());
					tname.replace('_', QStringLiteral("\\_"));

					if (show_corr) {
						// For q ≥ 3, multiple corrs go in a single Corr cell,
						// comma-separated. For q = 2, just one value.
						QString corrs;
						for (intptr_t s = 0; s < t; s++) {
							double var_s = (s < re.variance.size()) ? re.variance[s] : 0.0;
							double denom = std::sqrt(std::max(var_s, 1e-30)
							                       * std::max(var,   1e-30));
							double corr = cov_st(re.cov_chol, s, t) / denom;
							if (s > 0) corrs += QStringLiteral(", ");
							corrs += QString::number(corr, 'f', 4);
						}
						tex += QStringLiteral("\\quad %1 & %2 & %3 & & %4 \\\\\n")
							.arg(tname)
							.arg(var, 0, 'f', 4)
							.arg(sd, 0, 'f', 4)
							.arg(corrs);
					} else {
						tex += QStringLiteral("\\quad %1 & %2 & %3 & \\\\\n")
							.arg(tname)
							.arg(var, 0, 'f', 4)
							.arg(sd, 0, 'f', 4);
					}
				}
			}
		}

		if (m.is_gaussian()) {
			if (show_corr) {
				tex += QStringLiteral("Residual & %1 & %2 & & \\\\\n")
					.arg(m.rse * m.rse, 0, 'f', 4)
					.arg(m.rse, 0, 'f', 4);
			} else {
				tex += QStringLiteral("Residual & %1 & %2 & \\\\\n")
					.arg(m.rse * m.rse, 0, 'f', 4)
					.arg(m.rse, 0, 'f', 4);
			}
		}

		tex += QStringLiteral("\\hline\n");
		tex += QStringLiteral("\\end{tabular}\n\n");

		// Conditional modes (BLUPs) in LaTeX
		if (m_blup_check->isChecked())
		{
			for (intptr_t g = 0; g < m.random_effects.size(); g++)
			{
				auto &re = m.random_effects[g];
				intptr_t q = re.term_names.size();
				intptr_t J = re.nlevels;

				if (re.conditional_modes.empty()) continue;

				tex += QStringLiteral("\\medskip\n");
				tex += QStringLiteral("Conditional modes for \\textit{%1}:\n\n")
					.arg(QString::fromUtf8(re.group_name.data(), (int)re.group_name.size())
					     .replace('_', QStringLiteral("\\_")));

				// Build tabular spec: l + r columns for each term
				tex += QStringLiteral("\\begin{tabular}{l");
				for (intptr_t t = 0; t < q; t++) {
					tex += QStringLiteral("r");
				}
				tex += QStringLiteral("}\n\\hline\n");

				// Header row
				tex += QStringLiteral("Level");
				for (intptr_t t = 0; t < q; t++) {
					QString tname = QString::fromUtf8(re.term_names[t].data(), (int)re.term_names[t].size());
					tname.replace('_', QStringLiteral("\\_"));
					tex += QStringLiteral(" & %1").arg(tname);
				}
				tex += QStringLiteral(" \\\\\n\\hline\n");

				// Data rows
				for (intptr_t j = 0; j < J; j++)
				{
					QString level_label;
					if (j < re.level_names.size())
						level_label = QString::fromUtf8(re.level_names[j].data(), (int)re.level_names[j].size());
					else
						level_label = QString::number(j + 1);
					level_label.replace('_', QStringLiteral("\\_"));

					tex += level_label;

					for (intptr_t t = 0; t < q; t++)
					{
						intptr_t idx = j * q + t;
						double val = (idx < re.conditional_modes.size()) ? re.conditional_modes[idx] : 0.0;
						tex += QString::asprintf(" & %.4f", val);
					}
					tex += QStringLiteral(" \\\\\n");
				}

				tex += QStringLiteral("\\hline\n");
				tex += QStringLiteral("\\end{tabular}\n\n");
			}
		}
	}

	// Notes below the table
	tex += QStringLiteral("\\medskip\n");

	// Smooth terms table (if any)
	if (m.has_smooth_terms())
	{
		tex += QStringLiteral("\\begin{tabular}{lrrr}\n");
		tex += QStringLiteral("\\hline\n");
		tex += QStringLiteral(" & edf & $F$ & $p$ \\\\\n");
		tex += QStringLiteral("\\hline\n");

		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
		{
			auto &sm = m.smooth_terms[i];
			const String lab = stats::smooth_term_label(sm);
			QString label = QString::fromUtf8(lab.data(), (int) lab.size());
			label.replace('_', QStringLiteral("\\_"));

			QString pval;
			if (sm.p_value < 0.001)
				pval = QStringLiteral("$<$\\,0.001");
			else
				pval = QString::number(sm.p_value, 'f', 4);

			tex += QStringLiteral("%1 & %2 & %3 & %4 \\\\\n")
				.arg(label)
				.arg(sm.edf, 0, 'f', 3)
				.arg(sm.F_stat, 0, 'f', 2)
				.arg(pval);
		}

		tex += QStringLiteral("\\hline\n");
		tex += QStringLiteral("\\end{tabular}\n\n");
		tex += QStringLiteral("\\medskip\n");
	}

	tex += QStringLiteral("\\footnotesize\n");
	QString family_display_tex = QString::fromUtf8(m.family.data(), (int)m.family.size());
	if (m.is_negbin()) family_display_tex = QStringLiteral("Negative binomial");
	if (m.is_beta()) family_display_tex = QStringLiteral("Beta");
	if (m.is_student()) family_display_tex = QStringLiteral("Student $t$ (robust)");

	tex += QStringLiteral("Family: %1 (%2); $N$ = %3")
		.arg(family_display_tex)
		.arg(QString::fromUtf8(m.link.data(), (int)m.link.size()))
		.arg(m.nobs);

	if (m.is_gaussian() && !m.has_random_effects()) {
		tex += QStringLiteral("; $R^2$ = %1; Adj.\\ $R^2$ = %2")
			.arg(m.r2, 0, 'f', 4)
			.arg(m.adj_r2, 0, 'f', 4);
	}
	if (m.has_random_effects() && !std::isnan(m.r2_marginal)) {
		tex += QStringLiteral("; $R^2_m$ = %1; $R^2_c$ = %2")
			.arg(m.r2_marginal, 0, 'f', 4)
			.arg(m.r2_conditional, 0, 'f', 4);
	}
	if (m.is_negbin()) {
		tex += QStringLiteral("; $\\theta$ = %1").arg(m.theta, 0, 'f', 4);
	}
	if (m.is_beta()) {
		tex += QStringLiteral("; $\\varphi$ = %1").arg(m.phi, 0, 'f', 4);
	}
	if (m.is_student()) {
		tex += QStringLiteral("; $\\sigma$ = %1; $\\nu$ = %2").arg(m.sigma, 0, 'f', 4).arg(m.nu, 0, 'f', 4);
		if (!m.laplace_method.empty()) {
			QString label = (m.laplace_method == "exact")
			    ? QStringLiteral("exact")
			    : QStringLiteral("Fisher-info");
			tex += QStringLiteral("; Laplace = %1").arg(label);
		}
	}

	tex += QStringLiteral("\\\\\n");
	if (m.is_bayesian()) {
		tex += QStringLiteral("Log-marginal likelihood = %1\n")
			.arg(m.loglik, 0, 'f', 1);
	} else {
		tex += QStringLiteral("AIC = %1; BIC = %2; log-lik.\\ = %3\n")
			.arg(m.aic, 0, 'f', 1)
			.arg(m.bic, 0, 'f', 1)
			.arg(m.loglik, 0, 'f', 1);
	}

	tex += QStringLiteral("\\end{table}\n");

	return tex;
}

// =====================================================================
// Summary formatting
// =====================================================================

// Nakagawa & Schielzeth (2013) pseudo-R² for mixed models.
// R²_marginal  = σ²_f / (σ²_f + σ²_r + σ²_d)    [fixed effects only]
// R²_conditional = (σ²_f + σ²_r) / (σ²_f + σ²_r + σ²_d)  [fixed + random]
//
// References:
//   Nakagawa, S. & Schielzeth, H. (2013). A general and simple method for
//     obtaining R² from generalized linear mixed-effects models.
//     Methods in Ecology and Evolution, 4(2), 133–142.
//   Nakagawa, S., Johnson, P.C.D. & Schielzeth, H. (2017). The coefficient
//     of determination R² and intra-class correlation coefficient from
//     generalized linear mixed-effects models revisited and expanded.
//     Journal of the Royal Society Interface, 14(134), 20170213.
struct NakagawaR2 { double marginal; double conditional; };

static std::optional<NakagawaR2> compute_nakagawa_r2(const stats::Model &m)
{
	if (!m.has_random_effects()) return std::nullopt;
	if (m.X.empty() || m.beta.empty()) return std::nullopt;
	if (m.nobs <= 0 || m.nfixed <= 0) return std::nullopt;

	// ── σ²_f: variance of the fixed-effects linear predictor ────────
	Eigen::Map<Matrix<double>> Xm(const_cast<double*>(m.X.data()), m.nobs, m.nfixed);
	Eigen::Map<ColVector<double>> bm(const_cast<double*>(m.beta.data()), m.nfixed);
	ColVector<double> eta = Xm * bm;
	double var_f = (eta.array() - eta.mean()).square().mean();
	// An offset counts in the mean response, not in the variance explained by the fixed effects (audit N8).
	if (!m.offset.empty())
		for (intptr_t i = 0; i < m.nobs; i++) eta[i] += m.offset[i];
	double mean_eta = eta.mean();
	double var_eta = (eta.array() - mean_eta).square().mean();

	// ── σ²_r: random-effects variance contribution ──────────────────
	// For each grouping factor:
	//   - If Z_design is available: σ²_r,g = tr(Z_g' Z_g Σ_g) / n
	//   - Otherwise: sum of diagonal variances (exact for random
	//     intercepts, approximate for random slopes).
	double var_r = 0;
	for (intptr_t gi = 0; gi < m.random_effects.size(); gi++)
	{
		auto &re = m.random_effects[gi];
		intptr_t q = re.term_names.size();

		if (!re.Z_design.empty() && !re.cov_chol.empty() && q > 0)
		{
			// Reconstruct covariance from Cholesky: L → Σ = L L'
			// cov_chol stores the raw Cholesky factor (NOT log-diagonal).
			Eigen::MatrixXd L = Eigen::MatrixXd::Zero(q, q);
			for (intptr_t r = 0; r < q; r++)
			{
				for (intptr_t c = 0; c <= r; c++)
				{
					intptr_t idx = r * (r + 1) / 2 + c;
					L(r, c) = (idx < re.cov_chol.size()) ? re.cov_chol[idx] : 0.0;
				}
			}
			Eigen::MatrixXd Sigma = L * L.transpose();

			// Z_g is n × q, row-major in re.Z_design
			Eigen::Map<const Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>>
				Zg(re.Z_design.data(), m.nobs, q);

			// tr(Z_g' Z_g Σ_g) / n
			Eigen::MatrixXd ZtZ = (Zg.transpose() * Zg) / static_cast<double>(m.nobs);
			var_r += (ZtZ.array() * Sigma.array()).sum();
		}
		else
		{
			// Fallback: sum of diagonal variance components.
			// Exact for random intercepts, approximate for slopes.
			for (intptr_t t = 0; t < re.variance.size(); t++)
				var_r += re.variance[t];
		}
	}

	// ── σ²_d: distribution-specific variance ────────────────────────
	double var_d = 0;
	if (m.is_gaussian())
	{
		var_d = m.rse * m.rse;
	}
	else if (m.family == "binomial")
	{
		// Logit link: π²/3
		var_d = M_PI * M_PI / 3.0;
	}
	else if (m.family == "poisson")
	{
		// Lognormal approximation: log(1 + 1/λ̄)
		// where λ̄ = exp(mean(η) + (var(η) + σ²_r) / 2)
		double lambda = std::exp(mean_eta + (var_eta + var_r) / 2.0);
		var_d = std::log(1.0 + 1.0 / std::max(lambda, 1e-10));
	}
	else if (m.is_negbin())
	{
		// NB2 lognormal approximation: log(1 + 1/λ̄ + 1/θ)
		double lambda = std::exp(mean_eta + (var_eta + var_r) / 2.0);
		double theta = std::max(m.theta, 1e-10);
		var_d = std::log(1.0 + 1.0 / std::max(lambda, 1e-10) + 1.0 / theta);
	}
	else if (m.is_beta())
	{
		// Beta with logit link: the variance of logit(Y) for a beta variable
		// (Ferrari & Cribari-Neto 2004).
		// σ²_d = trigamma(μ̄φ) + trigamma((1-μ̄)φ)
		double mu_bar = 1.0 / (1.0 + std::exp(-mean_eta));
		mu_bar = std::clamp(mu_bar, 1e-6, 1.0 - 1e-6);
		double phi_val = std::max(m.phi, 1e-10);
		var_d = boost::math::trigamma(mu_bar * phi_val)
		        + boost::math::trigamma((1.0 - mu_bar) * phi_val);
	}
	else if (m.is_student())
	{
		// Student t with identity link: use σ² directly (scale mixture of normals).
		var_d = m.sigma * m.sigma;
	}
	else
	{
		return std::nullopt; // unsupported family
	}

	double denom = var_f + var_r + var_d;
	if (denom <= 0) return std::nullopt;

	NakagawaR2 result;
	result.marginal = var_f / denom;
	result.conditional = (var_f + var_r) / denom;
	return result;
}

void AnalysisView::updateSummaryReport(const stats::Model &m)
{
	ModelReportOptions options;
	options.r2_marginal = m.r2_marginal;
	options.r2_conditional = m.r2_conditional;
	if (m.has_random_effects() && std::isnan(options.r2_marginal) && !m.X.empty() && !m.beta.empty())
	{
		if (auto r2 = compute_nakagawa_r2(m))
		{
			options.r2_marginal = r2->marginal;
			options.r2_conditional = r2->conditional;
		}
	}
	options.show_levels = m_blup_check->isChecked();
	m_summary_report->setBlocks(buildModelReport(m, modelDisplayLabel(m_current_model), options));
}

QString AnalysisView::formatSummary(const stats::Model &m) const
{
	QString text;

	QString family_display = QString::fromUtf8(m.family.data(), (int)m.family.size());
	if (m.is_negbin()) family_display = QStringLiteral("Negative binomial");
	if (m.is_beta()) family_display = QStringLiteral("Beta");
	if (m.is_student()) family_display = QStringLiteral("Student t (robust)");

	text += QStringLiteral("Family: %1 (%2)\n")
		.arg(family_display)
		.arg(QString::fromUtf8(m.link.data(), (int)m.link.size()));
	if (m.is_negbin()) {
		text += QString::asprintf("Theta (overdispersion): %.4f\n", m.theta);
	}
	if (m.is_beta()) {
		text += QString::asprintf("Phi (precision): %.4f\n", m.phi);
	}
	if (m.is_student()) {
		text += QString::asprintf("Sigma (scale): %.4f\n", m.sigma);
		text += QString::asprintf("Nu (df): %.4f\n", m.nu);
		if (!m.laplace_method.empty()) {
			const char *method_label =
				(m.laplace_method == "exact")
				    ? "exact"
				    : "Fisher-information (robust fallback)";
			text += QString::asprintf("Laplace correction: %s\n", method_label);
		}
	}
	text += QStringLiteral("Formula: %1\n")
		.arg(QString::fromUtf8(m.formula.data(), (int)m.formula.size()));
	if (!m.response_unit.unit.empty())
	{
		auto response = QString::fromUtf8(m.formula.data(), (int)m.formula.size()).section('~', 0, 0).trimmed();
		text += QStringLiteral("Response: %1 (%2)\n").arg(response, QString::fromUtf8(m.response_unit.unit.data(), (int)m.response_unit.unit.size()));
	}
	text += QStringLiteral("Estimation: %1\n").arg(QString::fromUtf8(m.estimation_label()));
	if (m.quadrature > 1) text += QStringLiteral("Quadrature: %1 nodes\n").arg(m.quadrature);
	text += QStringLiteral("Observations: %1\n").arg(m.nobs);
	if (m.has_ar())
		text += QStringLiteral("AR(1) residuals: %1\n").arg(QString::fromStdString(m.ar_summary()));

	if (m.is_bayesian())
	{
		auto prior_str = stats::format_prior_summary(m.priors, m.family);
		text += QStringLiteral("\n") + QString::fromStdString(prior_str);
	}

	text += QStringLiteral("\n");

	// ── Fixed effects ──────────────────────────────────────────────

	// Compute first-column width from the longest coefficient name.
	int name_width = 12; // minimum
	for (intptr_t i = 0; i < m.coef_names.size(); i++)
	{
		int len = (int)m.coef_names[i].size();
		if (len > name_width) name_width = len;
	}
	name_width += 2; // padding

	// Build reusable format strings.
	std::string hdr_fmt  = "%-" + std::to_string(name_width) + "s";
	std::string name_fmt = "%-" + std::to_string(name_width) + "s";

	if (m.is_bayesian() && !m.posterior_mean.empty())
	{
		text += QStringLiteral("Fixed effects (posterior):\n");
		text += QString::asprintf((hdr_fmt + " %12s %12s %12s %12s %12s %12s %10s\n").c_str(),
		                           "", "Post.Mean", "Post.Mode", "Post.Median",
		                           "Post.SD", "CI.lower", "CI.upper", "pd");

		std::string row_fmt = name_fmt + " %12.4f %12s %12.4f %12.4f %12.4f %12.4f %10s%s\n";

		for (intptr_t i = 0; i < m.nfixed; i++)
		{
			const char *name = (i < m.coef_names.size()) ? m.coef_names[i].data() : "?";

			double pd_val = (i < m.pd.size()) ? m.pd[i] : 0.0;

			const char *stars = "";
			if (pd_val >= 0.999) stars = " ***";
			else if (pd_val >= 0.99) stars = " **";
			else if (pd_val >= 0.975) stars = " *";
			else if (pd_val >= 0.95) stars = " .";

			char pd_buf[16];
			if (pd_val >= 0.99995)
				snprintf(pd_buf, sizeof(pd_buf), "1.0000");
			else
				snprintf(pd_buf, sizeof(pd_buf), "%.4f", pd_val);

			double post_mean = (i < m.posterior_mean.size()) ? m.posterior_mean[i] : m.beta[i];
			// NA: an analysis saved before the modes were.
			char post_mode[32] = "NA";
			if (i < m.posterior_mode.size()) snprintf(post_mode, sizeof(post_mode), "%.4f", m.posterior_mode[i]);
			double post_median = (i < m.posterior_median.size()) ? m.posterior_median[i] : post_mean;
			double post_sd = (i < m.posterior_sd.size()) ? m.posterior_sd[i] : m.se[i];
			double ci_lo = (i < m.ci_lower.size()) ? m.ci_lower[i] : 0.0;
			double ci_hi = (i < m.ci_upper.size()) ? m.ci_upper[i] : 0.0;

			text += QString::asprintf(row_fmt.c_str(),
			                           name, post_mean, post_mode, post_median,
			                           post_sd, ci_lo, ci_hi, pd_buf, stars);
		}

		text += QStringLiteral("---\n");
		text += QStringLiteral("pd thresholds: 0.999 '***' 0.99 '**' 0.975 '*' 0.95 '.' (two-sided equivalents)\n\n");
	}
	else
	{
		// The headings name the reference distribution of the tests (audit
		// A3a-F4, A2-F13): t for Gaussian linear models, Gaussian GAMs and
		// Gaussian mixed models (these with Satterthwaite's df in a df column,
		// as lmerTest), z for every other family, the Student t included.
		const bool df_col = (m.has_random_effects() && m.is_gaussian()) || m.has_gam_satterthwaite();   // A4-F12
		const bool use_t = m.coef_tests_use_t();
		const char *stat_label = use_t ? "t value" : "z value";
		const char *p_label = use_t ? "Pr(>|t|)" : "Pr(>|z|)";
		auto df_text = [&](intptr_t i) -> std::string {
			const double df = i < m.coef_df.size() ? m.coef_df[i] : std::nan("");
			if (!std::isfinite(df)) return "NA";
			char b[32];
			snprintf(b, sizeof(b), "%.2f", df);
			return b;
		};
		text += QStringLiteral("Fixed effects%1:\n").arg(QString::fromStdString(m.gam_test_reference()));
		if (df_col)
			text += QString::asprintf((hdr_fmt + " %12s %12s %8s %12s %12s\n").c_str(),
			                           "", "Estimate", "Std.Error", "df", stat_label, p_label);
		else
			text += QString::asprintf((hdr_fmt + " %12s %12s %12s %12s\n").c_str(),
			                           "", "Estimate", "Std.Error", stat_label, p_label);

		std::string row_fmt = name_fmt + " %12.4f %12.4f %12.3f %12s%s\n";
		std::string row_fmt_df = name_fmt + " %12.4f %12.4f %8s %12.3f %12s%s\n";

		for (intptr_t i = 0; i < m.nfixed; i++)
		{
			const char *name = (i < m.coef_names.size()) ? m.coef_names[i].data() : "?";
			char pbuf[16];
			if (std::isnan(m.p[i]))
				snprintf(pbuf, sizeof(pbuf), "NA");
			else if (m.p[i] < 0.001)
				snprintf(pbuf, sizeof(pbuf), "< 0.001");
			else
				snprintf(pbuf, sizeof(pbuf), "%.4f", m.p[i]);

			const char *stars = "";
			if (m.p[i] < 0.001) stars = " ***";
			else if (m.p[i] < 0.01) stars = " **";
			else if (m.p[i] < 0.05) stars = " *";
			else if (m.p[i] < 0.1) stars = " .";

			if (df_col)
				text += QString::asprintf(row_fmt_df.c_str(),
				                           name, m.beta[i], m.se[i], df_text(i).c_str(), m.stat[i], pbuf, stars);
			else
				text += QString::asprintf(row_fmt.c_str(),
				                           name, m.beta[i], m.se[i], m.stat[i], pbuf, stars);
		}

		text += QStringLiteral("---\n");
		text += QStringLiteral("Signif. codes: 0 '***' 0.001 '**' 0.01 '*' 0.05 '.' 0.1 ' ' 1\n\n");
	}

	if (const String cnote = stats::sum_contrast_note(m); !cnote.empty())
		text += QString::fromUtf8(cnote.data(), (int) cnote.size()) + QStringLiteral("\n\n");

	// Collinearity and joint tests of the terms, as in the report.
	const String terms_text = stats::format_summary_terms_text(m);
	text += QString::fromUtf8(terms_text.data(), (int) terms_text.size());

	// ── Hyperparameter posteriors (Bayesian only) ───────────────────

	if (m.is_bayesian() && !m.hyper_names.empty())
	{
		// First-column width: fit longest hyperparameter name (e.g.
		// "cor(Intercept,man.dist:subsystem[vowels]|language)") so that
		// value columns don't get pushed out of alignment.
		int hyper_w = 36; // minimum
		for (intptr_t i = 0; i < m.hyper_names.size(); i++)
		{
			int len = (int)m.hyper_names[i].size() + 2;
			if (len > hyper_w) hyper_w = len;
		}
		std::string hyper_fmt = "%-" + std::to_string(hyper_w) + "s";

		text += QStringLiteral("Hyperparameters (posterior):\n");
		text += QString::asprintf((hyper_fmt + " %12s %12s %12s %12s\n").c_str(),
		                           "", "Post.Mean", "Post.SD", "CI.lower", "CI.upper");

		std::string hyper_row = hyper_fmt + " %12.4f %12.4f %12.4f %12.4f\n";

		for (intptr_t i = 0; i < m.hyper_names.size(); i++)
		{
			const char *name = m.hyper_names[i].data();
			double mean = (i < m.hyper_posterior_mean.size()) ? m.hyper_posterior_mean[i] : 0.0;
			double sd = (i < m.hyper_posterior_sd.size()) ? m.hyper_posterior_sd[i] : 0.0;
			double lo = (i < m.hyper_ci_lower.size()) ? m.hyper_ci_lower[i] : 0.0;
			double hi = (i < m.hyper_ci_upper.size()) ? m.hyper_ci_upper[i] : 0.0;

			text += QString::asprintf(hyper_row.c_str(),
			                           name, mean, sd, lo, hi);
		}
		text += QStringLiteral("\n");
	}

	// ── Smooth terms ───────────────────────────────────────────────

	if (m.has_smooth_terms())
	{
		// Build labels first so we can both size the column and reuse them.
		auto build_label = [](const auto &sm) -> String { return stats::smooth_term_label(sm); };

		Array<String> labels;
		int sm_w = 20;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++) {
			labels.append(build_label(m.smooth_terms[i]));
			int len = (int)labels[i].size() + 2;
			if (len > sm_w) sm_w = len;
		}
		std::string sm_fmt = "%-" + std::to_string(sm_w) + "s";

		text += QStringLiteral("Approximate significance of smooth terms:\n");
		text += QString::asprintf((sm_fmt + " %8s %8s %10s %12s\n").c_str(),
		                           "", "edf", "Ref.df", m.is_gaussian() ? "F" : "Chi.sq", "p-value");

		std::string sm_row = sm_fmt + " %8.3f %8.3f %10.2f %12s%s\n";

		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
		{
			auto &sm = m.smooth_terms[i];

			char pbuf[16];
			if (sm.p_value < 0.001)
				snprintf(pbuf, sizeof(pbuf), "< 0.001");
			else
				snprintf(pbuf, sizeof(pbuf), "%.4f", sm.p_value);

			const char *stars = "";
			if (sm.p_value < 0.001) stars = " ***";
			else if (sm.p_value < 0.01) stars = " **";
			else if (sm.p_value < 0.05) stars = " *";
			else if (sm.p_value < 0.1) stars = " .";

			text += QString::asprintf(sm_row.c_str(),
			                           labels[i].data(), sm.edf, sm.ref_df, sm.F_stat, pbuf, stars);
		}

		text += QStringLiteral("---\n");
		text += QStringLiteral("Signif. codes: 0 '***' 0.001 '**' 0.01 '*' 0.05 '.' 0.1 ' ' 1\n");
		const String dnote = stats::difference_smooth_note(m);
		if (!dnote.empty()) text += QString::fromUtf8(dnote.data(), (int) dnote.size()) + QStringLiteral("\n");
		text += QStringLiteral("\n");
	}

	// ── Random effects ─────────────────────────────────────────────

	if (m.has_random_effects())
	{
		// Show a "Corr" column when any group has q > 1 (random slopes).
		// Pure intercept-only models keep the legacy 4-column header.
		bool show_corr = false;
		for (intptr_t g = 0; g < m.random_effects.size(); g++) {
			if (m.random_effects[g].term_names.size() > 1) {
				show_corr = true;
				break;
			}
		}

		// cov_chol is the packed lower-triangular raw Cholesky factor L
		// (NOT log-diagonal), packed row by row. Element (r, c)
		// with 0-indexed r ≥ c lives at cov_chol[r*(r+1)/2 + c].
		// Covariance Σ(s, t) = Σ_{k ≤ min(s,t)} L(s,k) · L(t,k).
		// Same helpers as the scripting summarize() in data_table.cpp.
		auto chol_at = [](const Array<double> &cc, intptr_t r0, intptr_t c0) -> double {
			intptr_t idx = r0 * (r0 + 1) / 2 + c0;
			return (idx < cc.size()) ? cc[idx] : 0.0;
		};
		auto cov_st = [&](const Array<double> &cc, intptr_t s0, intptr_t t0) -> double {
			if (s0 > t0) std::swap(s0, t0);
			double sum = 0.0;
			for (intptr_t k = 0; k <= s0; k++) {
				sum += chol_at(cc, s0, k) * chol_at(cc, t0, k);
			}
			return sum;
		};

		// Compute first-column width.  Two kinds of labels share this slot:
		// the (un-indented) group name and the (indented by 2) term names.
		// We need w ≥ max(min, longest_group + pad, 2 + longest_term + pad)
		// so values stay aligned regardless of which row holds the longest
		// label.  "Residual" (8 chars) trivially fits any min ≥ 10.
		constexpr int re_min_w = 20;
		constexpr int re_pad = 2;
		constexpr int re_indent = 2;
		int re_w = re_min_w;
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			auto &re = m.random_effects[g];
			int gw = (int)re.group_name.size() + re_pad;
			if (gw > re_w) re_w = gw;
			for (intptr_t t = 0; t < re.term_names.size(); t++) {
				int tw = re_indent + (int)re.term_names[t].size() + re_pad;
				if (tw > re_w) re_w = tw;
			}
		}
		int re_term_w = re_w - re_indent;
		std::string re_grp_fmt  = "%-" + std::to_string(re_w) + "s";
		std::string re_term_fmt = "%-" + std::to_string(re_term_w) + "s";

		text += QStringLiteral("Random effects:\n");
		if (show_corr) {
			text += QString::asprintf((re_grp_fmt + " %12s %12s %8s   %s\n").c_str(),
			                           "Group", "Variance", "Std.Dev.", "Levels", "Corr");
		} else {
			text += QString::asprintf((re_grp_fmt + " %12s %12s %8s\n").c_str(),
			                           "Group", "Variance", "Std.Dev.", "Levels");
		}

		std::string re_grp_row  = re_grp_fmt + " %12.4f %12.4f %8ld\n";
		std::string re_term_row = "  " + re_term_fmt + " %12.4f %12.4f %8s";

		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			auto &re = m.random_effects[g];
			const char *gname = re.group_name.data();

			for (intptr_t t = 0; t < re.term_names.size(); t++)
			{
				double var = (t < re.variance.size()) ? re.variance[t] : 0.0;
				double sd = std::sqrt(std::max(var, 0.0));

				if (t == 0) {
					// First row: group name, level count, no corr.
					text += QString::asprintf(re_grp_row.c_str(),
					                           gname, var, sd, (long)re.nlevels);
				} else {
					// Slope row: indented term name, blank Levels slot,
					// then one corr per previous term in the same group.
					const char *tname = re.term_names[t].data();
					text += QString::asprintf(re_term_row.c_str(),
					                           tname, var, sd, "");
					for (intptr_t s = 0; s < t; s++) {
						double var_s = (s < re.variance.size()) ? re.variance[s] : 0.0;
						double denom = std::sqrt(std::max(var_s, 1e-30)
						                       * std::max(var,   1e-30));
						double corr = cov_st(re.cov_chol, s, t) / denom;
						text += QString::asprintf(" %+7.4f", corr);
					}
					text += QStringLiteral("\n");
				}
			}
		}

		if (m.is_gaussian()) {
			std::string re_res_fmt = re_grp_fmt + " %12.4f %12.4f\n";
			text += QString::asprintf(re_res_fmt.c_str(),
			                           "Residual", m.rse * m.rse, m.rse);
		}

		text += QStringLiteral("\n");

		// Nakagawa pseudo-R² (marginal and conditional)
		double r2m = m.r2_marginal;
		double r2c = m.r2_conditional;
		// Recompute on-the-fly if loaded from an old file without stored values.
		if (std::isnan(r2m) && !m.X.empty() && !m.beta.empty())
		{
			auto r2 = compute_nakagawa_r2(m);
			if (r2) { r2m = r2->marginal; r2c = r2->conditional; }
		}
		if (!std::isnan(r2m))
		{
			text += QString::asprintf("Pseudo R-squared (Nakagawa):\n");
			text += QString::asprintf("  Marginal  (fixed effects):          %.4f\n", r2m);
			text += QString::asprintf("  Conditional (fixed + random):       %.4f\n", r2c);
			text += QStringLiteral("\n");
		}

		// Conditional modes (BLUPs)
		if (m_blup_check->isChecked())
		{
			for (intptr_t g = 0; g < m.random_effects.size(); g++)
			{
				auto &re = m.random_effects[g];
				intptr_t q = re.term_names.size();
				intptr_t J = re.nlevels;

				if (re.conditional_modes.empty()) continue;

				text += QStringLiteral("Conditional modes for %1:\n")
					.arg(QString::fromUtf8(re.group_name.data(), (int)re.group_name.size()));

				// First-column width: fit "Level" header plus longest level
				// label.  Level labels are e.g. subject IDs or language names
				// that can easily run past the legacy 20-char field.
				int lvl_w = 20;
				for (intptr_t j = 0; j < re.level_names.size(); j++) {
					int len = (int)re.level_names[j].size() + 2;
					if (len > lvl_w) lvl_w = len;
				}
				std::string lvl_fmt = "%-" + std::to_string(lvl_w) + "s";

				// Header: Level, then each term name
				text += QString::asprintf(lvl_fmt.c_str(), "Level");
				for (intptr_t t = 0; t < q; t++) {
					text += QString::asprintf(" %12s", re.term_names[t].data());
				}
				text += QStringLiteral("\n");

				// One row per level
				for (intptr_t j = 0; j < J; j++)
				{
					// Level name: use level_names if available, otherwise index
					QString level_label;
					if (j < re.level_names.size())
						level_label = QString::fromUtf8(re.level_names[j].data(), (int)re.level_names[j].size());
					else
						level_label = QString::number(j + 1);

					text += QString::asprintf(lvl_fmt.c_str(), level_label.toUtf8().constData());

					for (intptr_t t = 0; t < q; t++)
					{
						// conditional_modes: nlevels × nterms, row-major (j * q + t)
						intptr_t idx = j * q + t;
						double val = (idx < re.conditional_modes.size()) ? re.conditional_modes[idx] : 0.0;
						text += QString::asprintf(" %12.4f", val);
					}
					text += QStringLiteral("\n");
				}

				text += QStringLiteral("\n");
			}
		}
	}
	else if (m.is_gaussian())
	{
		text += QString::asprintf("Residual standard error: %.4f on %ld degrees of freedom\n",
		                           m.rse, (long)m.df_residual);
		text += QString::asprintf("R-squared: %.4f, Adjusted R-squared: %.4f\n", m.r2, m.adj_r2);
	}
	else if (!m.is_bayesian() && !m.has_smooth_terms() && std::isfinite(m.residual_deviance))
	{
		text += QString::asprintf("Null deviance: %.4f on %ld degrees of freedom\n", m.null_deviance, (long)m.df_null);
		text += QString::asprintf("Residual deviance: %.4f on %ld degrees of freedom\n",
		                           m.residual_deviance, (long)m.df_residual);
	}

	// ── Goodness of fit ────────────────────────────────────────────

	if (m.is_bayesian()) {
		if (!std::isnan(m.log_marginal))
			text += QString::asprintf("Log-marginal likelihood: %s  logLik: %.1f\n", stats::format_log_marginal(m).data(), m.loglik);
		else
			text += QString::asprintf("logLik: %.1f\n", m.loglik);
		if (!std::isnan(m.waic))
			text += QString::asprintf("WAIC: %.1f  p_WAIC: %.1f  lppd: %.1f\n", m.waic, m.p_waic, m.lppd);
		if (!std::isnan(m.loo_ic))
			text += QString::asprintf("LOO-IC: %.1f  p_LOO: %.1f\n", m.loo_ic, m.p_loo);

		// Reliability of LOO-IC (Pareto k) and WAIC.
		text += QString::fromUtf8(stats::format_loo_diagnostics(m).data());
	} else {
		text += QString::asprintf("AIC: %.1f  BIC: %.1f  logLik: %.1f\n", m.aic, m.bic, m.loglik);
	}

	if (m.niter > 0) {
		const char *opt_suffix = "";
		if (m.optimizer == "newton")     opt_suffix = " (Newton)";
		else if (m.optimizer == "lbfgs") opt_suffix = " (L-BFGS)";

		if (m.converged)
			text += QString::asprintf("Converged in %d iterations%s\n", m.niter, opt_suffix);
		else
			text += QString::asprintf("WARNING: did not converge after %d iterations%s\n", m.niter, opt_suffix);
	}

	// ── Diagnostic warnings ──────────────────────────────────────
	// Warnings of the fit (fit_warning): identifiability, boundary
	// (singular) fit, non-convergence, nu on a bound, REML coerced to ML,
	// multistart summary. Printed whenever there are any, one per line
	// (they used to be printed only when well_identified was false).
	if (!m.fit_warning.empty())
	{
		text += QStringLiteral("\n");
		const QString all = QString::fromUtf8(m.fit_warning.data(), (int)m.fit_warning.size());
		for (const QString &line : all.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
			text += QStringLiteral("Warning: ") + line + QStringLiteral("\n");
	}

	// Prior-scale warning (prior_warning): set by the Bayesian fit when
	// the residual scale is anomalously large relative to sd(y), suggesting
	// the fixed-effects prior is too tight for the response scale.  See
	// check_prior_scale_mismatch() in fitting.cpp.
	if (!m.prior_warning.empty())
	{
		text += QStringLiteral("\nWarning (prior scale): ");
		text += QString::fromUtf8(m.prior_warning.data(), (int)m.prior_warning.size());
		text += QStringLiteral("\n");
	}

	return text;
}

} // namespace phonometrica
