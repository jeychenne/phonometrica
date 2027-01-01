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
 * Created: 21/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see export_stan.hpp.                                                                                       *
 *                                                                                                                     *
 * The exported model must be the model Phonometrica fitted, so that the comparison measures the accuracy of the       *
 * approximation and nothing else. For a Gaussian model without random effects, the fit (gaussian_posterior() in      *
 * bayesian.cpp) targets                                                                                               *
 *                                                                                                                     *
 *     p(beta, sigma | y)  ∝  Π_i N(y_i − offset_i; x_i'beta, sigma²) · Π_j N(c_j'beta; m_j, s_j²) · p(sigma)           *
 *                                                                                                                     *
 * on the stored X, y and offset, with the rows c_j of C from resolve_fixed_prior() (det C = 1; the prior of beta does  *
 * not depend on sigma) and p(sigma) = priors.residual. Nothing rescales the response. The Stan program states exactly *
 * this; the coefficients are sampled in the coordinates theta of the thin QR decomposition of the design, X = Q R    *
 * (beta = R⁻¹ theta, X beta = Q theta: a linear map with a constant Jacobian), which only helps NUTS. Centering the  *
 * columns was not enough: a factor column and its interaction with a predictor far from zero stay collinear (most  *
 * transitions then reach the maximum tree depth). fit() refuses N ≤ K and rank-deficient designs, so R is          *
 * invertible; the export checks it again.                                                                            *
 *                                                                                                                     *
 * The stored summaries are those of the exact posterior (σ integrated by quadrature): the mean, SD and median of each *
 * coefficient, and its equal-tailed 2.5% and 97.5% quantiles; the mean, SD and equal-tailed bounds of sigma (no       *
 * median). fit_bayes.R compares them with the same summaries of the draws.                                           *
 *                                                                                                                     *
 * The five other families (step 2) have the same design, prior of beta and offset, on the link scale; their fits    *
 * (checked 2026-12-21) target the likelihood times the priors below, which the program states:                       *
 *                                                                                                                     *
 *   - binomial (logit, Bernoulli y in {0, 1}) and Poisson (log): no hyperparameter. bayesian_adjust() in            *
 *     bayesian.cpp stores as the mean the posterior mode plus the simplified Laplace shift (capped at 2.5 SD), not an *
 *     exact posterior mean; the SD, median and equal-tailed bounds come from importance-weighted t draws (control     *
 *     variates against the normal approximation), or, without draws (n (p + 60) + 3 p^2 above 2.5e5, i.e. thousands *
 *     of rows, or a failed mode: legacy_adjust), from the normal approximation: median = mean, bounds                 *
 *     mean ± 1.96 SD (detected here from the stored numbers, normal_bounds());                                     *
 *   - negative binomial (log, variance mu + mu^2 / theta: Stan's neg_binomial_2), beta (logit, shapes mu phi and     *
 *     (1 − mu) phi) and Student t (identity, scale sigma, nu degrees of freedom): no_re_bayesian_laplace() in          *
 *     mixed_model.cpp integrates over the logs of the dispersion parameters (inla_grid_integrate_pirls); the priors   *
 *     are Gamma(shape, rate) on theta (priors.negbin_theta) and phi (priors.beta_phi), priors.residual on sigma and  *
 *     priors.student_nu on nu, a Gamma or a Uniform(a, b) with 2 <= a < b <= 1000, nu restricted to [2, 1000]          *
 *     (student_bounds.hpp: the rule places no point outside this box, a uniform prior gives no weight outside [a, b]).*
 *     Mean, SD, median and equal-tailed bounds of each coefficient from the mixture over the points; mean, SD and    *
 *     equal-tailed bounds of each dispersion parameter on its natural scale. The Student t fit works in units of the  *
 *     scale of the response inside its optimiser only (apply_response_scale): the target is that of the raw response.*
 *     When the Hessian in the dispersion parameters is not positive definite, the fit falls back to                   *
 *     bayesian_summaries() in fitting.cpp: posterior.kind "gaussian", bounds mean ± 1.96 SD, and no summary of the    *
 *     dispersion parameters at all (hyper_names empty). Such a fit is still exported, its missing summaries empty.   *
 *                                                                                                                     *
 * Random terms with one column (step 3: (1 | g), (0 + x | g), crossed, nested; checked 2026-12-21). The mixed fits  *
 * (mixed_model_posterior() in mixed_model.cpp) target the likelihood given eta = offset + X beta + Σ_k Z_k u_k, times *
 * N(u_kj; 0, sd_k²) for each level j of term k, the prior of beta above, the prior of each sd_k and the priors of     *
 * the family. The SDs are absolute in every family: the Gaussian objective works with the absolute Cholesky factor   *
 * of the covariance and σ² not profiled out (GaussianCholObjective, GaussianSystem::solve, u = Λv), the others with  *
 * N(u; 0, D) in the Laplace objective. The prior of sd_k is priors.variance_prior_at(k, G) (prior.hpp): one          *
 * PC(s / d_k, 0.05) per SD when variance_auto (resolve_random_effect_priors() in fitting.cpp, d_k the scale of the   *
 * column), else the common variance_components (PC = exponential on the SD, half-Cauchy, half-normal); a term with   *
 * one column has T = I (random_centring empty for it), so no centring enters. (1 | a/b) is the two terms (1 | a)    *
 * and (1 | b:a); RandomEffectGroup::indices gives the level of each observation (levels: the cells as text, the    *
 * pair of cells for b:a), Z_design its column. The integration over θ (log SDs, then the logs of the dispersion parameters) uses the *
 * rule of inla_hyper_rule(); given θ, (beta, u) are integrated exactly for a Gaussian response and by the Laplace    *
 * approximation otherwise, the mean of beta with the simplified Laplace shift (and the correction of GroupPass for   *
 * binomial, Poisson and negative binomial models with one term). Stored: coefficients from the mixture              *
 * (write_mixture_coefficients: mean, SD, median, equal-tailed quantiles); for each term sd(<term>|<group>) then the   *
 * family items, mean, SD and equal-tailed bounds on the log scale mapped back, no median (mixed_hyper_items,         *
 * write_rule_hyper_summaries). Fallbacks: bayesian_summaries() in fitting.cpp when the posterior step left nothing   *
 * (posterior.kind "gaussian", bounds mean ± 1.96 SD, SDs at their mode with NaN SD and bounds, no dispersion item:   *
 * mixed_fallback()); a rule that kept the mode alone (integration_points == 1: mixed_mode_alone()). The warnings of  *
 * the rule and of separation are in fit_warning, which is not saved with an analysis.                               *
 *                                                                                                                     *
 * Random terms with q >= 2 columns (step 4; checked 2026-12-21). The engine works on θ = (log σ_t, stick-breaking    *
 * coordinates ω of the Cholesky factor L_R of the correlation matrix), D = diag(σ) L_R L_R' diag(σ)                  *
 * (unpack_cholesky() in mixed_model.cpp), and adds random_term_log_prior() (prior.hpp) through                       *
 * variance_prior_log_density() (mixed_model.cpp). With T = I that is Σ_t [log p_t(σ_t) + log σ_t] + Σ_{i≥1} (q − i − *
 * 1 + 2(η − 1)) log L_R[i,i] + log |∂L_R/∂ω|: the density of the SD priors and of an LKJ(η) prior of R, whose density *
 * on L_R is lkj_corr_cholesky(η), with the Jacobians of θ. With the stored T (priors.random_centring[k], unit         *
 * triangular up to the order of the columns), it is that function at D_c = T D T' plus K(D) − K(D_c), K = log         *
 * |∂D/∂θ|, i.e. the same prior on (SDs, correlations) of D_c, as |∂D_c/∂D| = |det T|^(q+1) = 1. The program samples   *
 * the SDs and the Cholesky factor of D_c, so that no Jacobian is needed, and reports those of D.                    *
 *                                                                                                                     *
 * T is built once, by resolve_random_effect_priors() (fitting.cpp), from the means over the rows of the fit:         *
 * T[k,j] is the product of the means of the numeric variables that column j has in addition to those of column k,     *
 * for the columns with the same factor levels (none included). (1 + x | g): T[0,1] = mean(x). (1 + f + x | g): the   *
 * same, the columns of f untouched; (1 + f * x | g): also T[f, f:x] = mean(x). It is empty (I) for a term without     *
 * such a pair (factors alone, (0 + x + z | g)) or with zero means. The export writes the stored T. The mode search    *
 * of the engine keeps det R ≥ 1e-8 (OuterFrame::correlations_ok), the integration does not: the target has no such    *
 * limit.                                                                                                              *
 *                                                                                                                     *
 * Priors set by the user (added 2026-12-23). When the variance or the LKJ prior was set by the user, the fit stores   *
 * no T, and the priors of every random term are on D. The SDs and correlations of D are bad coordinates for the       *
 * sampler when a predictor is far from zero: the posterior is a thin ridge, on which the chains do not mix (R-hat     *
 * 2.66 on bayes_rs_raw_far of test_export_r.phon). re_centring() therefore rebuilds the T that the default priors     *
 * would have, for the sampling only: the parameters are the SDs σ_c and the Cholesky factor L_c of the correlations   *
 * of D_c = T D T', with the priors on (σ, R) of D and the Jacobian. As D_tt = σ_t² and D_ij = σ_i σ_j R_ij, |∂D/∂(σ,  *
 * R)| = 2^q Π σ_t^q; with |∂D/∂D_c| = 1,                                                                              *
 *                                                                                                                     *
 *     |∂(σ, R)/∂(σ_c, R_c)| = p^q,    p = Π σ_c,t / Π σ_t,    |R| = |D| / Π σ_t² = |R_c| p²,                          *
 *                                                                                                                     *
 * so that the LKJ density |R|^(η − 1) times the Jacobian is |R_c|^(η − 1) p^(q + 2(η − 1)). The first factor, with the*
 * Jacobian of R_c = L_c L_c', is lkj_corr_cholesky(η) on L_c; the program adds (q + 2(η − 1)) log p. The T of the     *
 * sampling has no effect on the target (any unit triangular matrix would do), so it is used for every term that has   *
 * one, whether or not the predictor is far from zero; the fit itself changes coordinates only if the mean of the      *
 * predictor exceeds its SD (far_from_zero() in mixed_model.cpp). A term with T = I keeps the direct program. Checked  *
 * against raw_term_log_prior() in tools/test_prior_density.cpp.                                                       *
 *                                                                                                                     *
 * Stored for a term: sd(<column>|<group>) for each column, then cor(<column_j>,<column_i>|<group>) for the pairs      *
 * (0,1), (0,2), (1,2), ..., of D, on their natural scale; the bounds of a correlation on the scale of Fisher's z,    *
 * mapped back (mixed_hyper_items). The normal fallback (mixed_fallback()) stores no correlation at all. fit() warns   *
 * from uncompared_random_params() variance and correlation parameters on (bayesian_range_warning() in fitting.cpp).   *
 *                                                                                                                     *
 * Smooth terms (step 5; checked 2026-12-22 in "Bayesian GAMs" of regression.cpp). A GAM has the design X = [X_p X_1   *
 * X_2 ...], K parametric columns with the prior of beta above and the columns of each smooth (fit() refuses smooths   *
 * together with (1 | g) terms). hyper_eval in penalized_lm() and penalized_glm_core() targets the likelihood given    *
 * eta = offset + X beta, times N(beta_s; 0, (Σ_m (c_m / tau_m)² S_m)⁻) for each smooth, improper: flat on the null    *
 * space of Σ S_m, with the factor |Σ_m (c_m / tau_m)² S_m|₊^(1/2) (PenaltySet::log_pdet), times the priors of tau_m   *
 * (priors.variance_components, common to all of them, whatever variance_term_priors holds), of sigma (absolute, not a *
 * factor of tau: lambda_m = (c_m sigma / tau_m)² in units of sigma² for a Gaussian response) and of the dispersion    *
 * parameters. S_m is the penalty with mgcv's scaling, c_m that of penalty_reference_sd(); both are kept in            *
 * Model::smooth_penalties. The Student t fit works on y / s0 with rescaled priors, which is the same posterior.       *
 * The fit clamps log10(lambda) to [−5, 12]; the program has no such limit, which would matter only for a posterior    *
 * that reaches tau_m = 316 c_m (times sigma for a Gaussian response).                                                 *
 *                                                                                                                     *
 * The program samples every smooth in non-centered form (the centered form leaves about 1,500 divergent transitions   *
 * on model M_A of gen_reference_gam.R): with one penalty, tau times standard normal coordinates in the eigenbasis of  *
 * S; for a tensor product, in the eigenbasis of Σ c_m² S_m, standard normal coordinates divided by the Cholesky       *
 * factor of the precision matrix, which gives the prior its determinant. The centered form with the log-determinant   *
 * written out, that of the reference program, was tried first (2026-12-22): it agrees on model M_TE, but on s(x) +    *
 * s(z) + ti(x, z), where the SDs of ti() reach 0, it left 29 of 8,000 transitions divergent with adapt_delta = 0.99,  *
 * against 2, and did not converge on te() by a factor. The parametric columns and the null spaces of the penalties    *
 * are orthogonalized together (thin QR), as the columns of a model without smooths. Stored summaries: beta, se for    *
 * all the coefficients (posterior means and SDs), with quantiles for the parametric ones; the quantiles of the        *
 * smooths' coefficients come from the stored posterior (smooth_coef_summary() in emmeans.cpp), as those of the        *
 * parametric ones, the curves and the predictions: with the shape of its weighted draws, or, for a Gaussian model (no *
 * draws), from its mixture.                                                                                           *
 *                                                                                                                     *
 * Random smooths s(x, g, bs=fs) (added 2026-12-23). assemble_factor_smooth() in smooth.cpp builds one block of q      *
 * columns per level of g, with the same q basis functions in each (thin plate basis with m = 1: q - 1 functions and a *
 * column of ones, up to the sign; cubic basis: q - 2 functions and two straight lines), and two or three diagonal     *
 * penalties with disjoint supports: the wiggliness on the first functions of every level, then one ridge per          *
 * remaining function. fit() applies mgcv's scale.penalty (S_scale), no centering constraint, and masks the rows of    *
 * the other levels of a by-factor. The precision matrix of the prior, Σ_m (c_m / tau_m)² S_m (above), is therefore    *
 * diagonal: coefficient j, whose only penalty is m, has the prior N(0, tau_m² / (c_m² S_m[j,j])), independent of the  *
 * others, and the factor |Σ_m (c_m / tau_m)² S_m|^(1/2) (the diagonal branch of PenaltySet::log_pdet) is that of the  *
 * normalizing constants of these priors. The program states exactly this, non-centered, from the penalty of each      *
 * coefficient (pen_k) and its entry in it (S_diag_k): no Cholesky factor of the size of the term (hundreds of         *
 * coefficients), and no null space. The c_m are those of penalty_reference_sd() and the priors of the tau_m the       *
 * common one, as for the other smooths. Checked on 2026-12-23 against a program with the dense penalties of mgcv      *
 * (rstan's log_prob, equal up to a constant); check_export_bayes.R keeps the part that needs no Stan (the density of  *
 * the prior). mgcv may choose other signs of the basis functions, and another pair of straight lines on the cubic     *
 * basis, hence .align_random_smooths() in fit_bayes.R.                                                                *
 *                                                                                                                     *
 * Labels, formulas and coefficient names appear in the Stan program inside comments only, on one line each.          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <numeric>
#include <set>
#include <stdexcept>

#include <phon/analysis/emmeans.hpp>
#include <phon/analysis/export_stan.hpp>
#include <phon/analysis/mixed_model.hpp>
#include <phon/analysis/student_bounds.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/matrix.hpp>

namespace phonometrica::stats {

namespace {

using namespace export_detail;

// ── Formatting ───────────────────────────────────────────────────────

// A rounded value for comments and priors.txt (4 significant digits, locale-independent).
std::string fmt_round(double v)
{
	if (!std::isfinite(v)) return fmt_num(v);
	if (v == 0.0) return "0";
	char buf[64];
	auto res = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::general, 4);
	return std::string(buf, res.ptr);
}

// Text that goes into a // comment of the Stan program: one line, and no "*/"
// (harmless after //, but never left in a Stan file).
std::string comment_text(const std::string &s)
{
	std::string out;
	for (size_t i = 0; i < s.size(); i++)
	{
		char c = s[i];
		if (c == '\n' || c == '\r' || c == '\t') out += ' ';
		else if (c == '*' && i + 1 < s.size() && s[i + 1] == '/') out += "* ";
		else if (c == '/' && i + 1 < s.size() && s[i + 1] == '*') out += "/ ";
		else out += c;
	}
	return out;
}

// ── JSON (CmdStan's format: matrices as arrays of rows) ──────────────

struct Json
{
	std::string out = "{\n";
	bool first = true;
	std::string what;   // the model, for the error message

	void key(const std::string &name)
	{
		if (!first) out += ",\n";
		first = false;
		out += "  \"" + name + "\": ";
	}
	std::string number(double v, const char *field)
	{
		if (!std::isfinite(v))
			fail("The value of '" + std::string(field) + "' in the data of " + what +
			     " is not finite, so it cannot be written for Stan. Refit the model, then export it again.");
		return fmt_num(v);
	}
	void integer(const std::string &name, intptr_t v)
	{
		key(name);
		out += fmt_int(v);
	}
	void real(const std::string &name, double v)
	{
		key(name);
		out += number(v, name.c_str());
	}
	// Whole numbers (the caller has checked them), for an array[N] int of Stan.
	void int_vector(const std::string &name, const std::vector<double> &v)
	{
		key(name);
		out += "[";
		for (size_t i = 0; i < v.size(); i++)
		{
			if (i) out += ", ";
			out += fmt_int((intptr_t) v[i]);
		}
		out += "]";
	}
	void vector(const std::string &name, const std::vector<double> &v)
	{
		key(name);
		out += "[";
		for (size_t i = 0; i < v.size(); i++)
		{
			if (i) out += ", ";
			out += number(v[i], name.c_str());
		}
		out += "]";
	}
	// Row-major access through `at(i, j)`.
	template <class F>
	void matrix(const std::string &name, intptr_t nrow, intptr_t ncol, F at)
	{
		key(name);
		out += "[";
		for (intptr_t i = 0; i < nrow; i++)
		{
			out += i ? ",\n    [" : "\n    [";
			for (intptr_t j = 0; j < ncol; j++)
			{
				if (j) out += ", ";
				out += number(at(i, j), name.c_str());
			}
			out += "]";
		}
		out += nrow ? "\n  ]" : "]";
	}
	std::string finish() { return out + "\n}\n"; }
};


// ── The prior of the residual SD ─────────────────────────────────────

const char *sigma_prior_kind(const VariancePrior &p)
{
	switch (p.type)
	{
		case VariancePriorType::PC: return "PC";
		case VariancePriorType::HalfCauchy: return "half-Cauchy";
		case VariancePriorType::HalfNormal: return "half-normal";
	}
	return "";
}

// "PC prior, P(sigma > 250) = 0.05, i.e. exponential(rate = 0.01198)"; `par`
// names the parameter ("sd" for the SD of a random term).
std::string sigma_prior_text(const VariancePrior &p, const char *par = "sigma")
{
	switch (p.type)
	{
		case VariancePriorType::PC:
		{
			PCPrior pc;
			pc.u = p.param1;
			pc.alpha = p.param2;
			return "PC prior with P(" + std::string(par) + " > " + fmt_round(p.param1) + ") = " + fmt_round(p.param2) +
			       ", i.e. exponential(rate = " + fmt_round(pc.rate()) + ")";
		}
		case VariancePriorType::HalfCauchy:
			return "half-Cauchy(scale = " + fmt_round(p.param1) + ")";
		case VariancePriorType::HalfNormal:
			return "half-normal(scale = " + fmt_round(p.param1) + ")";
	}
	return "";
}


// ── The specification of a model, read from the fit ──────────────────

enum class Fam { Gaussian, Binomial, Poisson, NegBin, Beta, Student, Other };

Fam family_of(const Model &m)
{
	if (m.family == "gaussian") return Fam::Gaussian;
	if (m.family == "binomial") return Fam::Binomial;
	if (m.family == "poisson") return Fam::Poisson;
	if (m.family == "negbin") return Fam::NegBin;
	if (m.family == "beta") return Fam::Beta;
	if (m.family == "student") return Fam::Student;
	return Fam::Other;
}

// "Poisson", "negative binomial", ... for messages.
std::string family_words(Fam f)
{
	switch (f)
	{
		case Fam::Gaussian: return "Gaussian";
		case Fam::Binomial: return "binomial";
		case Fam::Poisson: return "Poisson";
		case Fam::NegBin: return "negative binomial";
		case Fam::Beta: return "beta";
		case Fam::Student: return "Student t";
		case Fam::Other: break;
	}
	return "";
}

// The dispersion parameters of each family: Phonometrica's name (as in
// hyper_names) and the Stan variable. The coefficients of the QR are called
// theta in the program, hence nb_theta for the negative binomial.
std::vector<std::pair<std::string, std::string>> family_hyper(Fam f)
{
	switch (f)
	{
		case Fam::Gaussian: return {{"sd(residual)", "sigma"}};
		case Fam::NegBin: return {{"theta(NB)", "nb_theta"}};
		case Fam::Beta: return {{"phi(beta)", "phi"}};
		case Fam::Student: return {{"sigma(student)", "sigma"}, {"nu(student)", "nu"}};
		default: break;
	}
	return {};
}

// The fit stores a normal approximation instead of its usual summaries: a
// negative binomial, beta or Student t fit whose integration over the
// dispersion parameters failed (bayesian_summaries() in fitting.cpp:
// posterior.kind "gaussian" where a mixture is expected).
bool hyper_fallback(const Model &m)
{
	const Fam f = family_of(m);
	return !m.has_random_effects() && !m.has_smooth_terms() && (f == Fam::NegBin || f == Fam::Beta || f == Fam::Student) &&
	       m.posterior.kind == "gaussian";
}

// A mixed model whose posterior step left the summaries empty, so that fit()
// fell back to bayesian_summaries() in fitting.cpp: posterior.kind "gaussian",
// bounds mean ± 1.96 SD, the SDs of the random terms at their mode with no SD
// or bounds (NaN), no dispersion parameter of the non-Gaussian families.
bool mixed_fallback(const Model &m)
{
	return m.has_random_effects() && m.posterior.kind == "gaussian";
}

// A mixed model whose integration over the hyperparameters kept the mode
// alone (inla_hyper_rule in mixed_model.cpp, possible with one hyperparameter:
// nothing usable around the mode): its summaries are those of a normal
// approximation at the mode, on the log scale for the SDs.
bool mixed_mode_alone(const Model &m)
{
	return m.has_random_effects() && !mixed_fallback(m) && m.integration_points == 1;
}

// The number of variance and correlation parameters of the random terms, which
// uncompared_random_params() limits (bayesian_range_warning() in fitting.cpp).
intptr_t re_param_count(const Model &m)
{
	intptr_t n = 0;
	for (intptr_t k = 0; k < m.random_effects.size(); k++)
		n += m.random_effects[k].nterms * (m.random_effects[k].nterms + 1) / 2;
	return n;
}

// A random term with two columns or more.
bool has_multi_terms(const Model &m)
{
	for (intptr_t k = 0; k < m.random_effects.size(); k++)
		if (m.random_effects[k].nterms >= 2) return true;
	return false;
}

// The warnings of a fit without that of bayesian_range_warning() (one line per
// warning), which has a note of its own: it also applies to a reloaded model,
// whose warnings are not saved.
std::string warnings_without_range(const String &warning)
{
	std::string out, w = str(warning);
	size_t start = 0;
	while (start <= w.size())
	{
		size_t end = w.find('\n', start);
		if (end == std::string::npos) end = w.size();
		const std::string line = w.substr(start, end - start);
		if (!line.empty() && line.find("variance and correlation parameters in the random terms have not been compared "
		                               "with a sampler") == std::string::npos)
			out += (out.empty() ? "" : "\n") + line;
		start = end + 1;
	}
	return out;
}

// The stored bounds of the coefficients are mean ± z SD of a normal
// approximation (and the median the mean), not quantiles of the posterior: a
// fallback fit, or a binomial or Poisson fit without its weighted draws (many
// rows, or legacy_adjust). Detected from the stored numbers for the latter:
// quantiles of draws are never exactly symmetric.
bool normal_bounds(const Model &m)
{
	if (hyper_fallback(m) || mixed_fallback(m)) return true;
	// A mixed fit stores quantiles of its mixture (a single component when the
	// rule kept the mode alone, mixed_mode_alone, whose own note says so).
	if (m.has_random_effects() || m.has_smooth_terms()) return false;
	const Fam f = family_of(m);
	if (f != Fam::Binomial && f != Fam::Poisson) return false;
	const intptr_t p = m.posterior_mean.size();
	if (p == 0 || m.posterior_sd.size() != p || m.ci_lower.size() != p || m.ci_upper.size() != p) return false;
	const double z = 1.959963984540054;
	for (intptr_t j = 0; j < p; j++)
	{
		const double mean = m.posterior_mean[j], sd = m.posterior_sd[j];
		const double tol = 1e-9 * std::max({1.0, std::abs(mean), sd});
		if (!(std::abs(m.ci_lower[j] - (mean - z * sd)) <= tol && std::abs(m.ci_upper[j] - (mean + z * sd)) <= tol))
			return false;
		if (m.posterior_median.size() == p && !(std::abs(m.posterior_median[j] - mean) <= tol)) return false;
	}
	return true;
}

std::string gamma_text(const GammaPrior &g)
{
	return "gamma(shape = " + fmt_round(g.shape) + ", rate = " + fmt_round(g.rate) + ")";
}

struct Spec
{
	Fam fam = Fam::Gaussian;
	intptr_t n = 0, p = 0;
	std::vector<std::string> names;      // coefficient names
	Eigen::MatrixXd X, C;
	std::vector<double> y, offset, prior_mean, prior_sd;
	VariancePrior sigma_prior;           // Gaussian and Student t
	std::vector<std::string> prior_source;   // "automatic" or "set by the user", per row of C
	std::string sigma_source;
	GammaPrior disp_prior;               // theta of the negative binomial, phi of the beta family
	std::string disp_source;             // "default" or "set by the user"
	bool nu_uniform = false;             // Student t: Uniform(nu_lower, nu_upper), else Gamma
	GammaPrior nu_gamma;
	double nu_lower = NU_MIN, nu_upper = NU_MAX;   // the box of nu in the fit
	std::string nu_source;

	// One random term, in the order of the engine's terms
	// (Model::random_effects, that of the formula; (1 | a/b) gives the terms a
	// and b:a). The Stan variables are numbered from 1. A term with one column
	// (step 3) uses phon, z and prior; a term with q >= 2 columns (step 4) uses
	// cols, Z, T, at_zero and priors.
	struct Re
	{
		std::string label;                  // "(1 | speaker)"
		std::string phon;                   // "sd(Intercept|speaker)", as in hyper_names
		std::string group;                  // "speaker", "classroom:school"
		std::vector<std::string> columns;   // the grouping columns of data.csv: {"classroom", "school"}
		intptr_t J = 0;                     // levels
		std::vector<double> idx;            // level of each observation, from 1
		std::vector<double> z;              // design column; empty when it is all ones
		VariancePrior prior;                // of the SD
		std::string source;                 // "automatic" or "set by the user"

		intptr_t q = 1;                     // columns
		std::vector<std::string> cols;      // their names, "Intercept", "duration", "vowel[i]"
		std::vector<double> Z;              // N x q, row-major
		std::vector<double> T;              // q x q, row-major; empty when T is the identity
		bool at_zero = false;               // the priors are on D, even with a T (see re_centring)
		std::vector<VariancePrior> priors;  // of the SDs of D_c = T D T', or of D (prior_centred)

		bool multi() const { return q >= 2; }
		// The program samples the SDs and correlations of D_c = T D T', not those of D.
		bool centred() const { return !T.empty(); }
		// The priors are on D_c, not on D.
		bool prior_centred() const { return centred() && !at_zero; }
		// Phonometrica's names, as in hyper_names.
		std::string sd_name(intptr_t t) const { return "sd(" + cols[(size_t) t] + "|" + group + ")"; }
		std::string cor_name(intptr_t j, intptr_t i) const
		{
			return "cor(" + cols[(size_t) j] + "," + cols[(size_t) i] + "|" + group + ")";
		}
	};
	std::vector<Re> re;
	double lkj_eta = 1.0;                   // of every correlation matrix
	std::string lkj_source;                 // "default" or "set by the user"
	bool variance_user = false, lkj_user = false;
	bool mixed() const { return !re.empty(); }
	bool multi() const { return std::any_of(re.begin(), re.end(), [](const Re &r) { return r.multi(); }); }
	bool single() const { return std::any_of(re.begin(), re.end(), [](const Re &r) { return !r.multi(); }); }
	bool prior_centred() const { return std::any_of(re.begin(), re.end(), [](const Re &r) { return r.prior_centred(); }); }
	bool at_zero() const { return std::any_of(re.begin(), re.end(), [](const Re &r) { return r.centred() && r.at_zero; }); }

	// One smooth of a GAM (step 5), in the order of Model::smooth_terms (one per
	// level of a by-factor). A GAM has no random terms: fit() refuses the two
	// together.
	struct Smooth
	{
		std::string label;                  // "s(duration):vowel[a]"
		std::vector<std::string> phon;      // "sd(s(duration:a))", one per penalty, as in hyper_names
		std::vector<std::string> margins;   // te(), ti(): the variable of each penalty
		intptr_t from = 0, count = 0;       // its coefficients, from 0
		intptr_t rank = 0;                  // of the sum of its penalties
		std::vector<Eigen::MatrixXd> S;     // the penalties, as the fit used them
		std::vector<double> c;              // their reference SDs
		bool re = false;                    // s(g, bs=re): identity penalty, c = 1
		// A random smooth s(x, g, bs=fs): its penalties are diagonal, and each
		// coefficient has exactly one of them. S stays empty.
		bool fs = false;
		std::vector<double> pen;            // the penalty of each coefficient, from 1
		std::vector<double> diag;           // its entry in that penalty

		bool tensor() const { return S.size() >= 2; }
		intptr_t free() const { return count - rank; }   // directions with a flat prior
	};
	std::vector<Smooth> smooths;
	intptr_t P = 0;                         // all coefficients (p: the parametric ones)
	VariancePrior smooth_prior;             // of every SD of a smooth
	std::string smooth_source;
	bool gam() const { return !smooths.empty(); }
	bool random_smooth() const { return std::any_of(smooths.begin(), smooths.end(), [](const Smooth &sm) { return sm.fs; }); }
};

// The rank of a penalty, or of the sum of the penalties of a smooth, by the
// rule of make_penalty_set() in regression.cpp.
intptr_t penalty_rank(const Eigen::MatrixXd &S)
{
	Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(S, Eigen::EigenvaluesOnly);
	const auto ev = es.eigenvalues();
	const double tol = ev.size() > 0 ? std::max(ev.maxCoeff(), 0.0) * 1e-10 : 0.0;
	return (ev.array() > tol).count();
}

// The penalties of a random smooth s(x, g, bs=fs), smooth term `i` of the model:
// one group of coefficients per penalty, in each level of g (see "Random
// smooths" in the header of this file). False if they are missing or do not
// have this form.
bool read_random_smooth(const Model &m, intptr_t i, Spec::Smooth &sm)
{
	const intptr_t off = m.smooth_lambda_offset(i), n_pen = m.smooth_terms[i].n_penalties;
	if (n_pen < 1 || sm.count < 1 || sm.from + sm.count > m.coef_names.size()) return false;
	sm.fs = true;
	sm.rank = sm.count;
	sm.pen.assign((size_t) sm.count, 0.0);
	sm.diag.assign((size_t) sm.count, 0.0);
	for (intptr_t j = 0; j < n_pen; j++)
	{
		const auto &sp = m.smooth_penalties[(size_t) (off + j)];
		if (!sp.valid() || !sp.diagonal() || sp.col_start != sm.from || sp.col_count != sm.count) return false;
		for (intptr_t a = 0; a < sm.count; a++)
		{
			const double v = sp.at(a, a);
			if (v == 0.0) continue;
			if (!(v > 0.0) || !std::isfinite(v) || sm.pen[(size_t) a] != 0.0) return false;
			sm.pen[(size_t) a] = (double) (j + 1);
			sm.diag[(size_t) a] = v;
		}
		sm.c.push_back(sp.ref_sd);
		sm.phon.push_back(str(m.hyper_names[off + j]));
	}
	return std::all_of(sm.pen.begin(), sm.pen.end(), [](double v) { return v > 0.0; });
}

// The smooth terms of a GAM, for stan_export_blocker() (which has no plan) and
// read_spec(). Labels are left empty. An empty result: the penalties of the
// fit are missing or do not match its smooths.
std::vector<Spec::Smooth> read_smooths(const Model &m)
{
	std::vector<Spec::Smooth> out;
	const intptr_t n_pen = m.smooth_lambda_count(), P = m.coef_names.size();
	if ((intptr_t) m.smooth_penalties.size() != n_pen || m.hyper_names.size() < n_pen) return {};
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		const auto &st = m.smooth_terms[i];
		const intptr_t off = m.smooth_lambda_offset(i);
		Spec::Smooth sm;
		sm.from = st.col_start;
		sm.count = st.col_count;
		sm.re = st.basis == "re";
		if (st.is_factor_smooth())
		{
			if (!read_random_smooth(m, i, sm)) return {};
			out.push_back(std::move(sm));
			continue;
		}
		Eigen::MatrixXd sum = Eigen::MatrixXd::Zero(sm.count, sm.count);
		for (intptr_t j = 0; j < st.n_penalties; j++)
		{
			const auto &sp = m.smooth_penalties[(size_t) (off + j)];
			if (!sp.valid() || sp.col_start != sm.from || sp.col_count != sm.count || sm.from + sm.count > P) return {};
			Eigen::MatrixXd S(sm.count, sm.count);
			for (intptr_t a = 0; a < sm.count; a++)
				for (intptr_t b = 0; b < sm.count; b++) S(a, b) = sp.at(a, b);
			if (!S.allFinite()) return {};
			sum += S;
			sm.S.push_back(std::move(S));
			sm.c.push_back(sp.ref_sd);
			sm.phon.push_back(str(m.hyper_names[off + j]));
			if (j < (intptr_t) st.basis_data.margins.size())
				sm.margins.push_back(str(st.basis_data.margins[(size_t) j].variable));
			else
				sm.margins.push_back(std::to_string(j + 1));
		}
		// The program writes the prior of a random-effect smooth without S and c.
		if (sm.re && !(sm.S.size() == 1 && sm.c[0] == 1.0 && sm.S[0].isIdentity(0.0))) return {};
		sm.rank = sm.re ? sm.count : penalty_rank(sum);
		if (sm.rank < 1) return {};
		out.push_back(std::move(sm));
	}
	return out;
}

// The matrix T of random term k, such that the program samples the SDs and the
// correlations of D_c = T D T', D the covariance of the effects of the columns
// as written. It is empty when T is the identity.
struct ReCentring
{
	std::vector<double> T;   // q x q, row-major
	bool at_zero = false;    // the priors are on D (set by the user), not on D_c
};

ReCentring re_centring(const Plan &plan, intptr_t k)
{
	const Model &m = *plan.model;
	const intptr_t G = m.random_effects.size(), q = m.random_effects[k].nterms;
	ReCentring c;
	if (q < 2) return c;
	// The stored T, with the engine's own conditions (variance_prior_log_density).
	if (m.priors.random_centring.size() == (size_t) G)
	{
		if (m.priors.random_centring[(size_t) k].size() == (size_t) (q * q)) c.T = m.priors.random_centring[(size_t) k];
		return c;
	}
	// The fit stores no T when a prior of the random terms was set by the user:
	// the T that the default priors would have, here for the sampling only.
	c.at_zero = true;
	GroupingInfo g;
	g.nterms = q;
	for (auto &col : plan.re_terms[(size_t) k])
	{
		g.term_numeric.emplace_back();
		for (auto &name : col.numeric) g.term_numeric.back().emplace_back(name, plan.var(name)->mean);
		g.term_factor.push_back(col.factor);
	}
	c.T = random_term_centring(g);
	return c;
}

Spec read_spec(const Plan &plan)
{
	const Model &m = *plan.model;
	Spec s;
	s.fam = family_of(m);
	s.n = m.nobs;
	s.p = m.nfixed;
	// A GAM's design has the columns of its smooths after the parametric ones.
	s.P = m.has_smooth_terms() ? m.coef_names.size() : s.p;
	for (intptr_t j = 0; j < s.P; j++) s.names.push_back(str(m.coef_names[j]));
	Eigen::Map<const Matrix<double>> X(m.X.data(), s.n, s.P);
	s.X = X;
	s.y.assign(m.y.begin(), m.y.end());
	s.offset.assign((size_t) s.n, 0.0);
	if (m.offset.size() == s.n)
		for (intptr_t i = 0; i < s.n; i++) s.offset[(size_t) i] = m.offset[i];

	const FixedEffectPrior fp = resolve_fixed_prior(m.priors, m.coef_names, s.p);
	s.C = fp.matrix();
	for (intptr_t j = 0; j < s.p; j++)
	{
		s.prior_mean.push_back(fp.mean[j]);
		s.prior_sd.push_back(fp.sd[j]);
		const String &name = m.coef_names[j];
		// A coefficient with neither has the common prior of set_fixed(prior, mean, sd)
		// (fixed_auto false); stan_export_blocker() refuses the other case.
		s.prior_source.push_back(m.priors.auto_coefficient_priors.count(name) && !m.priors.coefficient_priors.count(name)
		                         ? "automatic" : "set by the user");
	}
	s.sigma_prior = m.priors.residual;
	s.sigma_source = m.priors.residual_auto ? "automatic" : "set by the user";

	// The priors of the dispersion parameters have no flag: "default" when they
	// are those of PriorSpec (Gamma(1, 0.01), and Gamma(2, 0.1) for nu).
	const GammaPrior def_disp;
	auto source = [](bool is_default) { return std::string(is_default ? "default" : "set by the user"); };
	if (s.fam == Fam::NegBin || s.fam == Fam::Beta)
	{
		s.disp_prior = s.fam == Fam::NegBin ? m.priors.negbin_theta : m.priors.beta_phi;
		s.disp_source = source(s.disp_prior.shape == def_disp.shape && s.disp_prior.rate == def_disp.rate);
	}
	if (s.fam == Fam::Student)
	{
		if (const auto *u = std::get_if<UniformPrior>(&m.priors.student_nu))
		{
			// The fit gives no weight outside [a, b] (log_density: a barrier of
			// -1e30) and no point outside [NU_MIN, NU_MAX].
			s.nu_uniform = true;
			s.nu_lower = std::max(u->lower, NU_MIN);
			s.nu_upper = std::min(u->upper, NU_MAX);
		}
		else
		{
			s.nu_gamma = std::get<GammaPrior>(m.priors.student_nu);
		}
		s.nu_source = source(is_default_student_nu_prior(m.priors.student_nu));
	}

	// Random terms (stan_export_blocker() has checked their saved indices and
	// design). The prior of each SD is the one the fit used, variance_prior_at()
	// (prior.hpp): its own automatic prior, or the common one set by the user;
	// the components are numbered over the columns of all the terms, as in
	// variance_prior_log_density() (mixed_model.cpp).
	const intptr_t G = m.random_effects.size();
	size_t n_comp = 0, k_comp = 0;
	for (intptr_t k = 0; k < G; k++) n_comp += (size_t) m.random_effects[k].nterms;
	s.lkj_eta = m.priors.lkj_eta;
	s.lkj_source = m.priors.lkj_auto ? "default" : "set by the user";
	s.lkj_user = !m.priors.lkj_auto;
	s.variance_user = !m.priors.variance_auto;
	for (intptr_t k = 0; k < G; k++)
	{
		const RandomEffectGroup &grp = m.random_effects[k];
		const RandomTerm &rt = plan.formula.random[k];
		Spec::Re r;
		r.label = str(rt.to_string());
		r.group = str(grp.group_name);
		r.source = m.priors.variance_auto ? "automatic" : "set by the user";
		r.q = grp.nterms;
		for (intptr_t t = 0; t < r.q; t++) r.cols.push_back(str(grp.term_names[t]));
		r.columns = split_group(rt.group, rt.is_synthetic_group);
		r.J = grp.nlevels;
		if (r.multi())
		{
			for (intptr_t i = 0; i < s.n; i++) r.idx.push_back((double) (grp.indices[(size_t) i] + 1));
			r.Z = grp.Z_design;
			ReCentring c = re_centring(plan, k);
			r.T = std::move(c.T);
			r.at_zero = c.at_zero;
			for (intptr_t t = 0; t < r.q; t++) r.priors.push_back(m.priors.variance_prior_at(k_comp + (size_t) t, n_comp));
			k_comp += (size_t) r.q;
			s.re.push_back(std::move(r));
			continue;
		}
		r.phon = r.sd_name(0);
		bool ones = true;
		for (intptr_t i = 0; i < s.n; i++)
		{
			r.idx.push_back((double) (grp.indices[(size_t) i] + 1));
			const double z = grp.Z_design[(size_t) i];
			r.z.push_back(z);
			ones = ones && z == 1.0;
		}
		if (ones) r.z.clear();
		r.prior = m.priors.variance_prior_at(k_comp, n_comp);
		k_comp++;
		s.re.push_back(std::move(r));
	}

	// Smooth terms: one common prior for all their SDs (variance_components;
	// variance_term_priors does not concern them).
	if (m.has_smooth_terms())
	{
		s.smooths = read_smooths(m);
		for (size_t k = 0; k < s.smooths.size(); k++) s.smooths[k].label = plan.smooths.at(k).phon;
		s.smooth_prior = m.priors.variance_components;
		s.smooth_source = m.priors.variance_auto ? "automatic" : "set by the user";
	}
	return s;
}

// The prior of nu as text: "gamma(shape = 2, rate = 0.1), restricted to [2, 1000]".
std::string nu_prior_text(const Spec &s)
{
	if (s.nu_uniform) return "uniform(" + fmt_round(s.nu_lower) + ", " + fmt_round(s.nu_upper) + ")";
	return gamma_text(s.nu_gamma) + ", restricted to [" + fmt_round(s.nu_lower) + ", " + fmt_round(s.nu_upper) + "]";
}

// A declaration line of the data or parameters block, its comment at column 37
// (as in the Gaussian program).
std::string decl(const std::string &code, const std::string &comment)
{
	std::string out = "  " + code;
	if (!comment.empty())
	{
		if (out.size() < 36) out += std::string(36 - out.size(), ' ');
		else out += " ";
		out += "// " + comment;
	}
	return out + "\n";
}

// The quantity of row j of C: "Intercept + 0.4521 * vowel[i] + 45.3 * age".
std::string prior_quantity(const Spec &s, intptr_t j)
{
	std::string q = s.names[(size_t) j];
	for (intptr_t k = 0; k < s.p; k++)
	{
		if (k == j || s.C(j, k) == 0.0) continue;
		const double w = s.C(j, k);
		q += (w < 0 ? " - " : " + ") + fmt_round(std::abs(w)) + " * " + s.names[(size_t) k];
	}
	return q;
}

// The effects whose SD has the prior of row t of a random term: the column
// itself, or, for a row of T with other entries, the combination of the columns
// that is its effect at the means of the predictors: "Intercept + 1971 * year".
std::string re_quantity(const Spec::Re &r, intptr_t t)
{
	std::string q = r.cols[(size_t) t];
	if (!r.prior_centred()) return q;
	for (intptr_t j = 0; j < r.q; j++)
	{
		const double w = r.T[(size_t) (t * r.q + j)];
		if (j == t || w == 0.0) continue;
		q += (w < 0 ? " - " : " + ") + fmt_round(std::abs(w)) + " * " + r.cols[(size_t) j];
	}
	return q;
}

std::string join(const std::vector<std::string> &v, const char *sep)
{
	std::string out;
	for (size_t i = 0; i < v.size(); i++) out += (i ? sep : "") + v[i];
	return out;
}

// "sd(Intercept + 1971 * year|g)"
std::string re_prior_quantity(const Spec::Re &r, intptr_t t)
{
	return "sd(" + re_quantity(r, t) + "|" + r.group + ")";
}


// ── model.stan ───────────────────────────────────────────────────────

// The parts of the program that depend on the family alone, shared by the
// programs with and without smooth terms.

// Data: the response.
std::string response_decl(Fam f)
{
	std::string out;
	switch (f)
	{
		case Fam::Binomial: out += decl("array[N] int<lower=0, upper=1> y;", "response, coded 0 or 1"); break;
		case Fam::Poisson:
		case Fam::NegBin: out += decl("array[N] int<lower=0> y;", "response (counts)"); break;
		case Fam::Beta: out += decl("vector<lower=0, upper=1>[N] y;", "response, strictly between 0 and 1"); break;
		default: out += "  vector[N] y;                      // response\n"; break;
	}
	return out;
}

// Data: the values of the priors of the residual SD and of the dispersion parameters.
std::string family_data(const Spec &s)
{
	const Fam f = s.fam;
	const bool gauss = f == Fam::Gaussian;
	std::string out;
	if (gauss || f == Fam::Student)
	{
		if (s.sigma_prior.type == VariancePriorType::PC)
			out += "  real<lower=0> sigma_rate;         // PC prior of sigma: exponential rate -log(alpha) / u\n";
		else
			out += std::string("  real<lower=0> sigma_scale;        // ") + sigma_prior_kind(s.sigma_prior) +
			       " prior of sigma: scale\n";
	}
	if (f == Fam::Student)
	{
		if (!s.nu_uniform)
		{
			out += decl("real<lower=0> nu_shape;", "gamma prior of nu: shape");
			out += decl("real<lower=0> nu_rate;", "gamma prior of nu: rate");
		}
		out += decl("real<lower=2> nu_lower;", "nu is restricted to [nu_lower, nu_upper], as in the fit");
		out += decl("real<lower=nu_lower> nu_upper;", "");
	}
	if (f == Fam::NegBin)
	{
		out += decl("real<lower=0> nb_theta_shape;", "gamma prior of nb_theta: shape");
		out += decl("real<lower=0> nb_theta_rate;", "gamma prior of nb_theta: rate");
	}
	if (f == Fam::Beta)
	{
		out += decl("real<lower=0> phi_shape;", "gamma prior of phi: shape");
		out += decl("real<lower=0> phi_rate;", "gamma prior of phi: rate");
	}
	return out;
}

// Parameters: the residual SD and the dispersion parameters.
std::string family_parameters(Fam f)
{
	std::string out;
	switch (f)
	{
		case Fam::Gaussian: out += "  real<lower=0> sigma;              // residual standard deviation\n"; break;
		case Fam::Student:
			out += decl("real<lower=0> sigma;", "scale of the Student t distribution (sigma(student))");
			out += decl("real<lower=nu_lower, upper=nu_upper> nu;", "degrees of freedom (nu(student))");
			break;
		case Fam::NegBin: out += decl("real<lower=0> nb_theta;", "theta(NB): the variance is mu + mu^2 / nb_theta"); break;
		case Fam::Beta: out += decl("real<lower=0> phi;", "phi(beta): the variance is mu * (1 - mu) / (1 + phi)"); break;
		default: break;
	}
	return out;
}

// Model: one comment per prior of the parametric coefficients.
std::string coefficient_priors(const Spec &s)
{
	std::string out;
	for (intptr_t j = 0; j < s.p; j++)
		out += "  //   " + comment_text(prior_quantity(s, j)) + " ~ normal(" + fmt_round(s.prior_mean[(size_t) j]) +
		       ", " + fmt_round(s.prior_sd[(size_t) j]) + "), " + s.prior_source[(size_t) j] + "\n";
	return out;
}

// Model: the priors of the residual SD and of the dispersion parameters.
std::string family_priors(const Spec &s)
{
	const Fam f = s.fam;
	const bool gauss = f == Fam::Gaussian;
	std::string out;
	if (gauss || f == Fam::Student)
	{
		out += std::string(gauss ? "  // Residual SD: " : "  // Scale sigma: ") + sigma_prior_text(s.sigma_prior) + ", " +
		       s.sigma_source + "\n";
		switch (s.sigma_prior.type)
		{
			case VariancePriorType::PC: out += "  sigma ~ exponential(sigma_rate);\n"; break;
			case VariancePriorType::HalfCauchy: out += "  sigma ~ cauchy(0, sigma_scale);\n"; break;
			case VariancePriorType::HalfNormal: out += "  sigma ~ normal(0, sigma_scale);\n"; break;
		}
	}
	if (f == Fam::Student)
	{
		out += "  // Degrees of freedom nu: " + nu_prior_text(s) + ", " + s.nu_source + "\n";
		out += s.nu_uniform ? "  nu ~ uniform(nu_lower, nu_upper);\n" : "  nu ~ gamma(nu_shape, nu_rate);\n";
	}
	if (f == Fam::NegBin)
	{
		out += "  // Dispersion nb_theta: " + gamma_text(s.disp_prior) + ", " + s.disp_source + "\n";
		out += "  nb_theta ~ gamma(nb_theta_shape, nb_theta_rate);\n";
	}
	if (f == Fam::Beta)
	{
		out += "  // Precision phi: " + gamma_text(s.disp_prior) + ", " + s.disp_source + "\n";
		out += "  phi ~ gamma(phi_shape, phi_rate);\n";
	}
	return out;
}

// The program of a model with smooth terms (step 5; see "Smooth terms" in the
// header of this file). One numbered block per smooth, as for the random terms.
std::string make_gam_program(const Plan &plan, const Spec &s, const std::string &id, const std::string &label)
{
	const Model &m = *plan.model;
	const Fam f = s.fam;
	bool one = false, several = false, re = false, fs_tp = false, fs_cr = false;
	std::string terms;
	for (auto &sm : s.smooths)
	{
		terms += (terms.empty() ? "" : ", ") + sm.label;
		(sm.fs ? (sm.c.size() == 2 ? fs_tp : fs_cr) : sm.re ? re : sm.tensor() ? several : one) = true;
	}
	std::string out;
	out += "// Generated by Phonometrica " + phon_version() + " on " + today() + "\n";
	out += "// " + comment_text(label) + " (" + id + ")\n";
	out += "// Formula: " + comment_text(str(m.formula)) + "\n";
	out += "// Family: " + str(m.family) + ", " + std::string(plan.fam->link) + " link; smooth terms " + comment_text(terms) + "\n";
	out += "//\n";
	out += "// The model as Phonometrica fitted it. Every number is in data.json (CmdStan's format), and\n";
	out += "// priors.txt lists the priors. The coefficients beta are Phonometrica's, in the same order:\n";
	out += "// the K parametric coefficients, then those of the basis functions of each smooth. Smooth k\n";
	out += "// has the coefficients beta[from_k:to_k] and the columns from_k to to_k of X.\n";
	if (one || several)
	{
		out += "//\n";
		out += "// The penalty matrix S_k measures the wiggliness of the smooth. It is the precision matrix,\n";
		out += "// up to a factor, of a normal prior of its coefficients with mean 0. The penalty does not act\n";
		out += "// on the simplest functions (a straight line, for a cubic regression spline), for which the\n";
		out += "// prior is flat: the free_k free directions of the coefficients.\n";
	}
	if (one)
	{
		out += "//\n";
		out += "// A smooth with one penalty has the precision matrix (c_k[1] / tau_k[1])^2 * S_k. The number\n";
		out += "// c_k[1] is the typical SD, over the observations, of a smooth with the precision matrix S_k,\n";
		out += "// so that tau_k[1] is the SD of the penalized part of the smooth on the scale of the linear\n";
		out += "// predictor. The coefficients are sampled in non-centered form: tau_k[1] * B_k * z_k, with\n";
		out += "// z_k ~ std_normal(), has this prior, and N_k holds the free directions.\n";
	}
	if (several)
	{
		out += "//\n";
		out += "// A tensor product smooth has one penalty S_k_m and one SD tau_k[m] per variable m. Its\n";
		out += "// precision matrix is the sum of (c_k[m] / tau_k[m])^2 * S_k_m, that is H_k in the coordinates\n";
		out += "// of the penalized directions B_k. It is sampled in non-centered form too: with the Cholesky\n";
		out += "// factor L_k of H_k (H_k = L_k * L_k') and z_k ~ std_normal(), the coordinates L_k'^-1 * z_k have\n";
		out += "// a normal distribution with mean 0 and precision matrix H_k, its determinant included.\n";
	}
	if (re)
	{
		out += "//\n";
		out += "// A random-effect smooth s(g, bs=re) has one coefficient per level of g, with independent\n";
		out += "// normal priors with mean 0 and SD tau_k[1] (its penalty is the identity matrix, and c_k is 1).\n";
	}
	if (fs_tp || fs_cr)
	{
		out += "//\n";
		out += "// A random smooth s(x, g, bs=fs) has a curve of x for each level of g: the same basis functions\n";
		out += "// in every level, with coefficients of their own. Its penalties are diagonal matrices, and each\n";
		out += "// of them acts on its own group of basis functions: coefficient j of the smooth has the penalty\n";
		out += "// m = pen_k[j], where its entry is S_diag_k[j]. The coefficients are thus independent, with\n";
		out += "// normal priors with mean 0 and precision (c_k[m] / tau_k[m])^2 * S_diag_k[j], that is with the\n";
		out += "// SD tau_k[m] * s_k[j], where s_k[j] = 1 / (c_k[m] * sqrt(S_diag_k[j])). They are sampled in\n";
		out += "// non-centered form: tau_k[m] * s_k[j] * z_k[j], with z_k ~ std_normal(). No direction is free.\n";
		out += "// The number c_k[m] is the typical SD, over the observations, of the part of the curves that\n";
		out += "// penalty m acts on when its precision matrix is S_k_m, so that tau_k[m] is the SD of this part\n";
		out += "// on the scale of the linear predictor.\n";
		if (fs_tp)
		{
			out += "// With two penalties (thin plate basis, m = 1), tau_k[1] is the SD of the shape of the curves\n";
			out += "// and tau_k[2] that of their heights (random intercepts).\n";
		}
		if (fs_cr)
		{
			out += "// With three penalties (cubic basis, xt=cr), tau_k[1] is the SD of the wiggly part of the\n";
			out += "// curves; tau_k[2] and tau_k[3] are those of two straight lines, orthogonal over the data,\n";
			out += "// which together make up the heights and the slopes of the levels.\n";
		}
	}
	out += "//\n";
	out += "// The parametric coefficients and the free directions of the smooths are sampled as the\n";
	out += "// coefficients theta of their orthogonalized design (thin QR decomposition). This linear map\n";
	out += "// has a constant Jacobian: it makes sampling easier and changes neither the model nor its\n";
	out += "// priors.\n\n";

	if (one || several)
	{
		out += "functions {\n";
		out += "  // The directions on which a penalty S of rank r acts, scaled so that the coefficients\n";
		out += "  // b = penalized_basis(S, r) * z have the quadratic form b' * S * b = z' * z.\n";
		out += "  matrix penalized_basis(matrix S, int r) {\n";
		out += "    int p = rows(S);\n";
		out += "    // Eigenvalues in ascending order: the first p - r are zero.\n";
		out += "    vector[r] ev = eigenvalues_sym(S)[(p - r + 1):p];\n";
		out += "    return diag_post_multiply(eigenvectors_sym(S)[, (p - r + 1):p], inv_sqrt(ev));\n";
		out += "  }\n";
		out += "  // The directions that S leaves free.\n";
		out += "  matrix free_basis(matrix S, int r) {\n";
		out += "    return eigenvectors_sym(S)[, 1:(rows(S) - r)];\n";
		out += "  }\n";
		out += "}\n";
	}

	out += "data {\n";
	out += decl("int<lower=1> N;", "observations");
	out += decl("int<lower=1> K;", "parametric coefficients");
	out += decl("int<lower=K> P;", "all coefficients, those of the smooths included");
	out += decl("matrix[N, P] X;", "design, columns in the order of the coefficients");
	out += response_decl(f);
	out += decl("vector[N] eta_offset;", "offset of the linear predictor, zeros without one");
	out += decl("matrix[K, K] C;", "the priors are on the rows of C * beta[1:K] (det C = 1)");
	out += decl("vector[K] prior_mean;", "");
	out += decl("vector<lower=0>[K] prior_sd;", "");
	out += family_data(s);
	if (s.smooth_prior.type == VariancePriorType::PC)
		out += decl("real<lower=0> tau_rate;", "PC prior of every SD tau_k: exponential rate -log(alpha) / u");
	else
		out += decl("real<lower=0> tau_scale;", std::string(sigma_prior_kind(s.smooth_prior)) + " prior of every SD tau_k: scale");
	for (size_t k = 0; k < s.smooths.size(); k++)
	{
		const Spec::Smooth &sm = s.smooths[k];
		const std::string i = std::to_string(k + 1), q = "to_" + i + " - from_" + i + " + 1";
		out += "  // Smooth " + i + ": " + comment_text(sm.label) + "\n";
		out += decl("int<lower=1> from_" + i + ";", "its first and last coefficients");
		out += decl("int<lower=from_" + i + ", upper=P> to_" + i + ";", "");
		if (sm.re) continue;
		if (sm.fs)
		{
			const std::string np = std::to_string(sm.c.size());
			out += decl("array[" + q + "] int<lower=1, upper=" + np + "> pen_" + i + ";", "the penalty of each coefficient");
			out += decl("vector<lower=0>[" + q + "] S_diag_" + i + ";", "its entry in the diagonal of this penalty");
			out += decl("vector<lower=0>[" + np + "] c_" + i + ";", "reference SD of each penalty");
			continue;
		}
		out += decl("int<lower=1> rank_" + i + ";", sm.tensor() ? "rank of the sum of its penalties" : "rank of its penalty");
		if (!sm.tensor())
			out += decl("matrix[" + q + ", " + q + "] S_" + i + ";", "penalty");
		for (size_t j = 0; sm.tensor() && j < sm.S.size(); j++)
			out += decl("matrix[" + q + ", " + q + "] S_" + i + "_" + std::to_string(j + 1) + ";",
			            "penalty of " + comment_text(sm.margins[j]));
		out += decl("vector<lower=0>[" + std::to_string(sm.S.size()) + "] c_" + i + ";",
		            sm.tensor() ? "reference SD of each penalty" : "reference SD of the penalty");
	}
	out += "}\n";

	// The free directions of each smooth follow the parametric coefficients in
	// the orthogonalized design.
	out += "transformed data {\n";
	std::string total = "K";
	for (size_t k = 0; k < s.smooths.size(); k++)
	{
		const Spec::Smooth &sm = s.smooths[k];
		const std::string i = std::to_string(k + 1);
		if (sm.re) continue;
		out += "  // Smooth " + i + ": " + comment_text(sm.label) + "\n";
		if (sm.fs)
		{
			out += "  // The SD of each coefficient for tau_" + i + " = 1.\n";
			out += "  vector[to_" + i + " - from_" + i + " + 1] s_" + i + " = inv(c_" + i + "[pen_" + i + "] .* sqrt(S_diag_" + i + "));\n";
			continue;
		}
		out += decl("int free_" + i + " = to_" + i + " - from_" + i + " + 1 - rank_" + i + ";", "free directions");
		std::string S = "S_" + i;
		if (sm.tensor())
		{
			S.clear();
			for (size_t j = 0; j < sm.S.size(); j++)
			{
				const std::string jj = std::to_string(j + 1);
				S += (j ? " + " : "") + ("square(c_" + i + "[" + jj + "]) * S_" + i + "_" + jj);
			}
			out += "  matrix[to_" + i + " - from_" + i + " + 1, to_" + i + " - from_" + i + " + 1] S_" + i + " = " + S + ";\n";
			S = "S_" + i;
		}
		out += "  matrix[to_" + i + " - from_" + i + " + 1, rank_" + i + "] B_" + i + " = penalized_basis(" + S + ", rank_" + i + ")" +
		       (sm.tensor() ? "" : " / c_" + i + "[1]") + ";\n";
		if (sm.free() > 0)
			out += "  matrix[to_" + i + " - from_" + i + " + 1, free_" + i + "] N_" + i + " = free_basis(" + S + ", rank_" + i + ");\n";
		for (size_t j = 0; sm.tensor() && j < sm.S.size(); j++)
		{
			const std::string jj = std::to_string(j + 1);
			out += std::string(j ? "" : "  // The precision matrix H_" + i + " is the sum of A_" + i + "_m / tau_" + i + "[m]^2.\n") +
			       "  matrix[rank_" + i + ", rank_" + i + "] A_" + i + "_" + jj + " = quad_form_sym(square(c_" + i + "[" + jj + "]) * S_" + i +
			       "_" + jj + ", B_" + i + ");\n";
		}
		if (sm.free() > 0) total += " + free_" + i;
	}
	out += "  // The design of the parametric coefficients and of the free directions, orthogonalized.\n";
	out += "  int F = " + total + ";\n";
	out += "  matrix[F, F] R_inv;\n";
	out += "  {\n";
	std::string design = "X[, 1:K]";
	for (size_t k = 0; k < s.smooths.size(); k++)
	{
		const std::string i = std::to_string(k + 1);
		if (s.smooths[k].re || s.smooths[k].free() == 0) continue;
		design = "append_col(" + design + ",\n                                     X[, from_" + i + ":to_" + i + "] * N_" + i + ")";
	}
	out += "    matrix[N, F] X_free = " + design + ";\n";
	out += "    R_inv = inverse(qr_thin_R(X_free) / sqrt(N));\n";
	out += "  }\n";
	out += "}\n";

	out += "parameters {\n";
	out += decl("vector[F] theta;", "coefficients of the orthogonalized design");
	out += family_parameters(f);
	for (size_t k = 0; k < s.smooths.size(); k++)
	{
		const Spec::Smooth &sm = s.smooths[k];
		const std::string i = std::to_string(k + 1);
		out += decl("vector<lower=0>[" + std::to_string(sm.c.size()) + "] tau_" + i + ";", comment_text(join(sm.phon, ", ")));
		if (sm.re)
			out += decl("vector[to_" + i + " - from_" + i + " + 1] z_" + i + ";", "standardized effects of the levels");
		else if (sm.fs)
			out += decl("vector[to_" + i + " - from_" + i + " + 1] z_" + i + ";", "standardized coefficients");
		else
			out += decl("vector[rank_" + i + "] z_" + i + ";", "standardized coordinates of its penalized directions");
	}
	out += "}\n";

	out += "transformed parameters {\n";
	out += decl("vector[P] beta;", "coefficients of X, as in Phonometrica");
	out += "  {\n";
	out += "    // The parametric coefficients, then the free directions of the smooths.\n";
	out += "    vector[F] a = R_inv * theta;\n";
	out += "    beta[1:K] = a[1:K];\n";
	std::string at = "K";
	for (size_t k = 0; k < s.smooths.size(); k++)
	{
		const Spec::Smooth &sm = s.smooths[k];
		const std::string i = std::to_string(k + 1), left = "    beta[from_" + i + ":to_" + i + "] = ";
		if (sm.re)
		{
			out += left + "tau_" + i + "[1] * z_" + i + ";\n";
			continue;
		}
		if (sm.fs)
		{
			out += left + "tau_" + i + "[pen_" + i + "] .* s_" + i + " .* z_" + i + ";\n";
			continue;
		}
		if (sm.tensor())
		{
			std::string H;
			for (size_t j = 0; j < sm.S.size(); j++)
			{
				const std::string jj = std::to_string(j + 1);
				H += (j ? " + " : "") + ("A_" + i + "_" + jj + " / square(tau_" + i + "[" + jj + "])");
			}
			out += "    matrix[rank_" + i + ", rank_" + i + "] L_" + i + " = cholesky_decompose(" + H + ");\n";
		}
		// mdivide_right_tri_low(z', L)' = L'^-1 * z
		out += left + (sm.tensor() ? "B_" + i + " * mdivide_right_tri_low(z_" + i + "', L_" + i + ")'"
		                           : "tau_" + i + "[1] * (B_" + i + " * z_" + i + ")");
		if (sm.free() > 0)
		{
			out += " + N_" + i + " * segment(a, " + at + " + 1, free_" + i + ")";
			at += " + free_" + i;
		}
		out += ";\n";
	}
	out += "  }\n";
	out += "}\n";

	out += "model {\n";
	out += "  // Parametric coefficients: independent normal priors on the rows of C * beta[1:K] (det C = 1,\n";
	out += "  // no Jacobian).\n";
	out += coefficient_priors(s);
	out += "  target += normal_lpdf(C * beta[1:K] | prior_mean, prior_sd);\n";
	out += family_priors(s);
	for (size_t k = 0; k < s.smooths.size(); k++)
	{
		const Spec::Smooth &sm = s.smooths[k];
		const std::string i = std::to_string(k + 1);
		out += "  // Smooth " + i + ", " + comment_text(sm.label) + ": " + comment_text(join(sm.phon, ", ")) + " ~ " +
		       sigma_prior_text(s.smooth_prior, "sd") + ", " + s.smooth_source + "\n";
		switch (s.smooth_prior.type)
		{
			case VariancePriorType::PC: out += "  tau_" + i + " ~ exponential(tau_rate);\n"; break;
			case VariancePriorType::HalfCauchy: out += "  tau_" + i + " ~ cauchy(0, tau_scale);\n"; break;
			case VariancePriorType::HalfNormal: out += "  tau_" + i + " ~ normal(0, tau_scale);\n"; break;
		}
		out += "  z_" + i + " ~ std_normal();\n";
	}
	switch (f)
	{
		case Fam::Binomial:
			out += "  // Likelihood, the same as y ~ bernoulli_logit(eta_offset + X * beta)\n";
			out += "  y ~ bernoulli_logit_glm(X, eta_offset, beta);\n";
			break;
		case Fam::Poisson:
			out += "  // Likelihood, the same as y ~ poisson_log(eta_offset + X * beta)\n";
			out += "  y ~ poisson_log_glm(X, eta_offset, beta);\n";
			break;
		case Fam::NegBin:
			out += "  // Likelihood, the same as y ~ neg_binomial_2_log(eta_offset + X * beta, nb_theta)\n";
			out += "  y ~ neg_binomial_2_log_glm(X, eta_offset, beta, nb_theta);\n";
			break;
		case Fam::Beta:
			out += "  // Likelihood: mean mu on the logit scale, shapes mu * phi and (1 - mu) * phi\n";
			out += "  {\n";
			out += "    vector[N] mu = inv_logit(eta_offset + X * beta);\n";
			out += "    y ~ beta(mu * phi, (1 - mu) * phi);\n";
			out += "  }\n";
			break;
		case Fam::Student:
			out += "  // Likelihood\n";
			out += "  y ~ student_t(nu, eta_offset + X * beta, sigma);\n";
			break;
		default:
			out += "  // Likelihood, the same as y ~ normal(eta_offset + X * beta, sigma)\n";
			out += "  y ~ normal_id_glm(X, eta_offset, beta, sigma);\n";
			break;
	}
	out += "}\n";
	return out;
}

std::string make_program(const Plan &plan, const Spec &s, const std::string &id, const std::string &label)
{
	if (s.gam()) return make_gam_program(plan, s, id, label);
	const Model &m = *plan.model;
	const Fam f = s.fam;
	std::string out;
	out += "// Generated by Phonometrica " + phon_version() + " on " + today() + "\n";
	out += "// " + comment_text(label) + " (" + id + ")\n";
	out += "// Formula: " + comment_text(str(m.formula)) + "\n";
	if (!s.mixed())
	{
		out += "// Family: " + str(m.family) + ", " + std::string(plan.fam->link) + " link; no random effects, no smooth terms\n";
	}
	else
	{
		std::string terms;
		for (size_t k = 0; k < s.re.size(); k++) terms += (k ? ", " : "") + s.re[k].label;
		out += "// Family: " + str(m.family) + ", " + std::string(plan.fam->link) + " link; random terms " +
		       comment_text(terms) + "; no smooth terms\n";
	}
	out += "//\n";
	out += "// The model as Phonometrica fitted it. Every number is in data.json (CmdStan's format), and\n";
	out += "// priors.txt lists the priors. The coefficients beta are those of Phonometrica's table, in\n";
	out += "// the same order. They are sampled as the coefficients theta of the orthogonalized design Q\n";
	out += "// of the thin QR decomposition X = Q * R (scaled by sqrt(N)), with beta = R^-1 * theta and\n";
	out += "// X * beta = Q * theta. This linear map has a constant Jacobian: it makes sampling easier and\n";
	out += "// changes neither the model nor its priors.\n";
	if (s.multi())
	{
		out += "//\n";
		out += "// Each random term k is written in non-centered form: the effects of its J_k levels are\n";
		out += "// built from standard normal z_k. They enter the linear predictor through idx_k, the level\n";
		out += "// of each observation, multiplied by the design columns Z_k of the term. The SDs are\n";
		out += "// absolute, not relative to the residual SD, as in Phonometrica's fit.\n";
		if (s.single())
		{
			out += "// A term with one column has the effects sd_k[1] * z_k (and no Z_k when its design column\n";
			out += "// is all ones).\n";
		}
		out += "// A term with M_k columns (an intercept and slopes) has correlated effects: sd_k and cor_k\n";
		out += "// are the SDs and the correlation matrix of the effects of the columns, the quantities of\n";
		out += "// Phonometrica's table.\n";
		if (s.prior_centred())
		{
			out += "// When its data include a matrix T_k, the priors of the term are on the covariance of its\n";
			out += "// effects at the means of the predictors, D_c = T_k * D * T_k', where D is the covariance of\n";
			out += "// the effects of the columns. The parameters are then the SDs sdc_k and the Cholesky factor\n";
			out += "// Lc_k of the correlations of D_c, so that the priors need no Jacobian; the effects of the\n";
			out += "// columns are T_k^-1 times those of D_c, and sd_k and cor_k are computed from\n";
			out += "// D = T_k^-1 * D_c * T_k^-T in the generated quantities.\n";
		}
		if (s.at_zero())
		{
			out += "// The priors of a term are on D, the covariance of the effects of its columns as written. When\n";
			out += "// its data include a matrix T_k, the term is sampled in other coordinates: the parameters are\n";
			out += "// the SDs sdc_k and the Cholesky factor Lc_k of the correlations of D_c = T_k * D * T_k', the\n";
			out += "// covariance of the effects at the means of the predictors, whose design columns are\n";
			out += "// Zc_k = Z_k * T_k^-1. With a predictor far from zero, the posterior of the SDs and correlations\n";
			out += "// of D is a thin ridge (correlations near -1 or 1), which is hard to sample. sd_k and cor_k are\n";
			out += "// computed from D = T_k^-1 * D_c * T_k^-T. The model block adds the log Jacobian of the change\n";
			out += "// from the SDs and correlations of D_c to those of D, so that the priors and the posterior are\n";
			out += "// unchanged.\n";
		}
	}
	else if (s.mixed())
	{
		out += "//\n";
		out += "// Each random term k is written in non-centered form: the effects of its J_k levels are\n";
		out += "// sd_k[1] * z_k with z_k ~ std_normal(), that is normal with mean 0 and SD sd_k[1]. They\n";
		out += "// enter the linear predictor through idx_k, the level of each observation, multiplied by\n";
		out += "// the design column Z_k of the term when it is not all ones. The SDs are absolute, not\n";
		out += "// relative to the residual SD, as in Phonometrica's fit.\n";
	}
	out += "\n";

	out += "data {\n";
	out += "  int<lower=1> N;                   // observations\n";
	out += "  int<lower=1> K;                   // coefficients\n";
	out += "  matrix[N, K] X;                   // design, columns in the order of the coefficient table\n";
	out += response_decl(f);
	out += "  vector[N] eta_offset;             // offset of the linear predictor, zeros without one\n";
	out += "  matrix[K, K] C;                   // the priors are on the rows of C * beta (det C = 1)\n";
	out += "  vector[K] prior_mean;\n";
	out += "  vector<lower=0>[K] prior_sd;\n";
	out += family_data(s);
	for (size_t k = 0; k < s.re.size(); k++)
	{
		const Spec::Re &r = s.re[k];
		const std::string i = std::to_string(k + 1);
		out += "  // Term " + i + ": " + comment_text(r.label) + "\n";
		out += decl("int<lower=1> J_" + i + ";", "levels of " + comment_text(r.group));
		out += decl("array[N] int<lower=1, upper=J_" + i + "> idx_" + i + ";", "level of each observation");
		if (r.multi())
		{
			const std::string sd = (r.prior_centred() ? "sdc_" : "sd_") + i;
			out += decl("int<lower=2> M_" + i + ";", "columns: " + comment_text(join(r.cols, ", ")));
			out += decl("matrix[N, M_" + i + "] Z_" + i + ";", "design columns of the term");
			if (r.centred())
				out += decl("matrix[M_" + i + ", M_" + i + "] T_" + i + ";",
				            "effects at the means of the predictors = T_" + i + " * effects of the columns");
			if (r.priors[0].type == VariancePriorType::PC)
				out += decl("vector<lower=0>[M_" + i + "] " + sd + "_rate;",
				            "PC priors of " + sd + ": exponential rates -log(alpha) / u");
			else
				out += decl("vector<lower=0>[M_" + i + "] " + sd + "_scale;",
				            std::string(sigma_prior_kind(r.priors[0])) + " priors of " + sd + ": scales");
			continue;
		}
		if (!r.z.empty()) out += decl("vector[N] Z_" + i + ";", "design column of the term");
		if (r.prior.type == VariancePriorType::PC)
			out += decl("vector<lower=0>[1] sd_" + i + "_rate;", "PC prior of sd_" + i + ": exponential rate -log(alpha) / u");
		else
			out += decl("vector<lower=0>[1] sd_" + i + "_scale;",
			            std::string(sigma_prior_kind(r.prior)) + " prior of sd_" + i + ": scale");
	}
	if (s.multi()) out += decl("real<lower=0> lkj_eta;", "LKJ prior of the correlation matrices of the random terms");
	out += "}\n";
	out += "transformed data {\n";
	out += "  matrix[N, K] Q = qr_thin_Q(X) * sqrt(N);\n";
	out += "  matrix[K, K] R_inv = inverse(qr_thin_R(X) / sqrt(N));\n";
	for (size_t k = 0; k < s.re.size(); k++)
	{
		if (!s.re[k].centred() || !s.re[k].at_zero) continue;
		const std::string i = std::to_string(k + 1);
		out += decl("matrix[N, M_" + i + "] Zc_" + i + " = Z_" + i + " / T_" + i + ";", "design columns with the predictors centered");
	}
	out += "}\n";
	out += "parameters {\n";
	out += "  vector[K] theta;                  // coefficients of the orthogonalized design Q\n";
	out += family_parameters(f);
	for (size_t k = 0; k < s.re.size(); k++)
	{
		const std::string i = std::to_string(k + 1);
		if (const Spec::Re &r = s.re[k]; r.multi())
		{
			const std::string c = r.centred() ? "c_" : "_";
			const char *at = r.centred() ? ", at the means of the predictors" : "";
			out += decl("vector<lower=0>[M_" + i + "] sd" + c + i + ";", "SDs of the effects of term " + i + at);
			out += decl("cholesky_factor_corr[M_" + i + "] L" + c + i + ";", "Cholesky factor of their correlations");
			out += decl("matrix[M_" + i + ", J_" + i + "] z_" + i + ";", "standardized effects, one column per level");
			continue;
		}
		out += decl("vector<lower=0>[1] sd_" + i + ";", comment_text(s.re[k].phon));
		out += decl("vector[J_" + i + "] z_" + i + ";", "standardized effects of the levels of term " + i);
	}
	out += "}\n";
	out += "transformed parameters {\n";
	out += "  vector[K] beta = R_inv * theta;   // coefficients of X, as in Phonometrica's table\n";
	for (size_t k = 0; k < s.re.size(); k++)
	{
		if (!s.re[k].centred() || !s.re[k].at_zero) continue;
		const std::string i = std::to_string(k + 1);
		out += "  // SDs of the effects of the columns of term " + i + ": the diagonal of D\n";
		out += "  vector[M_" + i + "] sd_" + i + " = sqrt(rows_dot_self(T_" + i + " \\ diag_pre_multiply(sdc_" + i + ", Lc_" + i + ")));\n";
	}
	out += "}\n";
	out += "model {\n";
	out += "  // Coefficients: independent normal priors on the rows of C * beta (det C = 1, no Jacobian).\n";
	out += coefficient_priors(s);
	out += "  target += normal_lpdf(C * beta | prior_mean, prior_sd);\n";
	out += family_priors(s);
	for (size_t k = 0; k < s.re.size(); k++)
	{
		const Spec::Re &r = s.re[k];
		const std::string i = std::to_string(k + 1);
		if (r.multi())
		{
			const std::string sd = (r.prior_centred() ? "sdc_" : "sd_") + i, L = (r.centred() ? "Lc_" : "L_") + i;
			out += "  // Term " + i + ", " + comment_text(r.label) + ": priors on the covariance of the effects " +
			       (r.prior_centred() ? "at the means of the\n  // predictors, D_c = T_" + i + " * D * T_" + i + "'\n"
			                    : std::string("of its columns, D\n"));
			for (intptr_t t = 0; t < r.q; t++)
				out += "  //   " + sd + "[" + std::to_string(t + 1) + "]: " + comment_text(re_prior_quantity(r, t)) + " ~ " +
				       sigma_prior_text(r.priors[(size_t) t], "sd") + ", " + r.source + "\n";
			switch (r.priors[0].type)
			{
				case VariancePriorType::PC: out += "  " + sd + " ~ exponential(" + sd + "_rate);\n"; break;
				case VariancePriorType::HalfCauchy: out += "  " + sd + " ~ cauchy(0, " + sd + "_scale);\n"; break;
				case VariancePriorType::HalfNormal: out += "  " + sd + " ~ normal(0, " + sd + "_scale);\n"; break;
			}
			out += "  //   correlation matrix of " + std::string(r.prior_centred() ? "D_c" : "D") + " ~ LKJ(eta = " +
			       fmt_round(s.lkj_eta) + "), " + s.lkj_source + "\n";
			if (r.centred() && r.at_zero)
			{
				// See "Priors set by the user" in the header of this file.
				out += "  // With R and R_c the correlation matrices of D and D_c, and p = prod(sdc_" + i + ") / prod(sd_" + i + "):\n";
				out += "  // |R| = |R_c| * p^2 (T_" + i + " has determinant 1), and the Jacobian of the change from the SDs and\n";
				out += "  // correlations of D_c to those of D is p^M_" + i + ". The LKJ density of R times this Jacobian is the\n";
				out += "  // LKJ density of R_c, below, times p^(M_" + i + " + 2 * (eta - 1)).\n";
				out += "  target += (M_" + i + " + 2 * (lkj_eta - 1)) * (sum(log(sdc_" + i + ")) - sum(log(sd_" + i + ")));\n";
			}
			out += "  " + L + " ~ lkj_corr_cholesky(lkj_eta);\n";
			out += "  to_vector(z_" + i + ") ~ std_normal();\n";
			continue;
		}
		out += "  // Term " + i + ", " + comment_text(r.label) + ": " + comment_text(r.phon) + " ~ " +
		       sigma_prior_text(r.prior, "sd") + ", " + r.source + "\n";
		switch (r.prior.type)
		{
			case VariancePriorType::PC: out += "  sd_" + i + " ~ exponential(sd_" + i + "_rate);\n"; break;
			case VariancePriorType::HalfCauchy: out += "  sd_" + i + " ~ cauchy(0, sd_" + i + "_scale);\n"; break;
			case VariancePriorType::HalfNormal: out += "  sd_" + i + " ~ normal(0, sd_" + i + "_scale);\n"; break;
		}
		out += "  z_" + i + " ~ std_normal();\n";
	}
	if (s.mixed())
	{
		// The random part goes into the vector intercept alpha of the _glm
		// likelihoods, and into the linear predictor of the others.
		std::string like, plain;
		switch (f)
		{
			case Fam::Binomial:
				plain = "y ~ bernoulli_logit(alpha + Q * theta)";
				like = "y ~ bernoulli_logit_glm(Q, alpha, theta);";
				break;
			case Fam::Poisson:
				plain = "y ~ poisson_log(alpha + Q * theta)";
				like = "y ~ poisson_log_glm(Q, alpha, theta);";
				break;
			case Fam::NegBin:
				plain = "y ~ neg_binomial_2_log(alpha + Q * theta, nb_theta)";
				like = "y ~ neg_binomial_2_log_glm(Q, alpha, theta, nb_theta);";
				break;
			default: break;
		}
		if (!plain.empty())
			out += "  // Likelihood, the same as " + plain + ", where alpha is the offset plus\n"
			       "  // the random effects\n";
		else if (f == Fam::Beta)
			out += "  // Likelihood: mean mu on the logit scale, shapes mu * phi and (1 - mu) * phi; alpha is the\n"
			       "  // offset plus the random effects\n";
		else
			out += "  // Likelihood; alpha is the offset plus the random effects\n";
		out += "  {\n";
		out += "    vector[N] alpha = eta_offset;\n";
		if (f == Fam::Beta) out += "    vector[N] mu;\n";
		for (size_t k = 0; k < s.re.size(); k++)
		{
			const std::string i = std::to_string(k + 1);
			if (const Spec::Re &r = s.re[k]; r.multi())
			{
				out += "    {\n";
				if (r.centred() && r.at_zero)
				{
					out += "      // " + comment_text(r.label) + ": effects at the means of the predictors, one row per level\n";
					out += "      matrix[J_" + i + ", M_" + i + "] b_" + i + " = (diag_pre_multiply(sdc_" + i + ", Lc_" + i + ") * z_" + i + ")';\n";
					out += "      alpha += rows_dot_product(Zc_" + i + ", b_" + i + "[idx_" + i + "]);\n";
					out += "    }\n";
					continue;
				}
				out += "      // " + comment_text(r.label) + ": effects of the columns, one row per level\n";
				out += "      matrix[J_" + i + ", M_" + i + "] b_" + i + " = (" +
				       (r.centred() ? "T_" + i + " \\ (diag_pre_multiply(sdc_" + i + ", Lc_" + i + ") * z_" + i + ")"
				                    : "diag_pre_multiply(sd_" + i + ", L_" + i + ") * z_" + i) + ")';\n";
				out += "      alpha += rows_dot_product(Z_" + i + ", b_" + i + "[idx_" + i + "]);\n";
				out += "    }\n";
				continue;
			}
			const std::string add = s.re[k].z.empty() ? "    alpha += sd_" + i + "[1] * z_" + i + "[idx_" + i + "];"
			                                          : "    alpha += sd_" + i + "[1] * (z_" + i + "[idx_" + i + "] .* Z_" + i + ");";
			out += add + std::string(add.size() < 52 ? 52 - add.size() : 1, ' ') + "// " + comment_text(s.re[k].label) + "\n";
		}
		switch (f)
		{
			case Fam::Beta:
				out += "    mu = inv_logit(alpha + Q * theta);\n";
				out += "    y ~ beta(mu * phi, (1 - mu) * phi);\n";
				break;
			case Fam::Student: out += "    y ~ student_t(nu, alpha + Q * theta, sigma);\n"; break;
			case Fam::Gaussian: out += "    y ~ normal(alpha + Q * theta, sigma);\n"; break;
			default: out += "    " + like + "\n"; break;
		}
		out += "  }\n";
		out += "}\n";
		if (s.multi())
		{
			out += "generated quantities {\n";
			out += "  // The SDs and correlations of the effects of the columns, as in Phonometrica's table.\n";
			// The declarations first: SDs computed before (parameters, or priors on D) are not repeated.
			for (size_t k = 0; k < s.re.size(); k++)
			{
				const Spec::Re &r = s.re[k];
				const std::string i = std::to_string(k + 1);
				if (!r.multi()) continue;
				if (r.centred())
				{
					if (!r.at_zero) out += decl("vector[M_" + i + "] sd_" + i + ";", "");
					out += decl("matrix[M_" + i + ", M_" + i + "] cor_" + i + ";", "");
				}
				else
				{
					out += "  matrix[M_" + i + ", M_" + i + "] cor_" + i + " = multiply_lower_tri_self_transpose(L_" + i + ");\n";
				}
			}
			for (size_t k = 0; k < s.re.size(); k++)
			{
				const Spec::Re &r = s.re[k];
				const std::string i = std::to_string(k + 1);
				if (!r.multi() || !r.centred()) continue;
				out += "  {\n";
				out += "    matrix[M_" + i + ", M_" + i + "] B = T_" + i + " \\ diag_pre_multiply(sdc_" + i + ", Lc_" + i + ");\n";
				out += "    matrix[M_" + i + ", M_" + i + "] D = tcrossprod(B);   // T_" + i + "^-1 * D_c * T_" + i + "^-T\n";
				if (!r.at_zero) out += "    sd_" + i + " = sqrt(diagonal(D));\n";
				out += "    cor_" + i + " = quad_form_diag(D, inv(sd_" + i + "));\n";
				out += "  }\n";
			}
			out += "}\n";
		}
		return out;
	}
	switch (f)
	{
		case Fam::Binomial:
			out += "  // Likelihood, the same as y ~ bernoulli_logit(eta_offset + Q * theta)\n";
			out += "  y ~ bernoulli_logit_glm(Q, eta_offset, theta);\n";
			break;
		case Fam::Poisson:
			out += "  // Likelihood, the same as y ~ poisson_log(eta_offset + Q * theta)\n";
			out += "  y ~ poisson_log_glm(Q, eta_offset, theta);\n";
			break;
		case Fam::NegBin:
			out += "  // Likelihood, the same as y ~ neg_binomial_2_log(eta_offset + Q * theta, nb_theta)\n";
			out += "  y ~ neg_binomial_2_log_glm(Q, eta_offset, theta, nb_theta);\n";
			break;
		case Fam::Beta:
			out += "  // Likelihood: mean mu on the logit scale, shapes mu * phi and (1 - mu) * phi\n";
			out += "  {\n";
			out += "    vector[N] mu = inv_logit(eta_offset + Q * theta);\n";
			out += "    y ~ beta(mu * phi, (1 - mu) * phi);\n";
			out += "  }\n";
			break;
		case Fam::Student:
			out += "  // Likelihood\n";
			out += "  y ~ student_t(nu, eta_offset + Q * theta, sigma);\n";
			break;
		default:
			out += "  // Likelihood\n";
			out += "  y ~ normal(eta_offset + Q * theta, sigma);\n";
			break;
	}
	out += "}\n";
	return out;
}


// ── data.json ────────────────────────────────────────────────────────

std::string make_data_json(const Spec &s, const std::string &what)
{
	Json j;
	j.what = what;
	j.integer("N", s.n);
	j.integer("K", s.p);
	if (s.gam()) j.integer("P", s.P);
	j.matrix("X", s.n, s.P, [&](intptr_t i, intptr_t k) { return s.X(i, k); });
	if (s.fam == Fam::Binomial || s.fam == Fam::Poisson || s.fam == Fam::NegBin)
		j.int_vector("y", s.y);
	else
		j.vector("y", s.y);
	j.vector("eta_offset", s.offset);
	j.matrix("C", s.p, s.p, [&](intptr_t i, intptr_t k) { return s.C(i, k); });
	j.vector("prior_mean", s.prior_mean);
	j.vector("prior_sd", s.prior_sd);
	if (s.fam == Fam::Gaussian || s.fam == Fam::Student)
	{
		if (s.sigma_prior.type == VariancePriorType::PC)
		{
			PCPrior pc;
			pc.u = s.sigma_prior.param1;
			pc.alpha = s.sigma_prior.param2;
			j.real("sigma_rate", pc.rate());
		}
		else
		{
			j.real("sigma_scale", s.sigma_prior.param1);
		}
	}
	if (s.fam == Fam::Student)
	{
		if (!s.nu_uniform)
		{
			j.real("nu_shape", s.nu_gamma.shape);
			j.real("nu_rate", s.nu_gamma.rate);
		}
		j.real("nu_lower", s.nu_lower);
		j.real("nu_upper", s.nu_upper);
	}
	if (s.fam == Fam::NegBin)
	{
		j.real("nb_theta_shape", s.disp_prior.shape);
		j.real("nb_theta_rate", s.disp_prior.rate);
	}
	if (s.fam == Fam::Beta)
	{
		j.real("phi_shape", s.disp_prior.shape);
		j.real("phi_rate", s.disp_prior.rate);
	}
	for (size_t k = 0; k < s.re.size(); k++)
	{
		const Spec::Re &r = s.re[k];
		const std::string i = std::to_string(k + 1);
		j.integer("J_" + i, r.J);
		j.int_vector("idx_" + i, r.idx);
		if (r.multi())
		{
			const std::string sd = (r.prior_centred() ? "sdc_" : "sd_") + i;
			j.integer("M_" + i, r.q);
			j.matrix("Z_" + i, s.n, r.q, [&](intptr_t a, intptr_t b) { return r.Z[(size_t) (a * r.q + b)]; });
			if (r.centred())
				j.matrix("T_" + i, r.q, r.q, [&](intptr_t a, intptr_t b) { return r.T[(size_t) (a * r.q + b)]; });
			const bool pc_prior = r.priors[0].type == VariancePriorType::PC;
			std::vector<double> values;
			for (auto &p : r.priors)
			{
				PCPrior pc;
				pc.u = p.param1;
				pc.alpha = p.param2;
				values.push_back(pc_prior ? pc.rate() : p.param1);
			}
			j.vector(sd + (pc_prior ? "_rate" : "_scale"), values);
			continue;
		}
		if (!r.z.empty()) j.vector("Z_" + i, r.z);
		if (r.prior.type == VariancePriorType::PC)
		{
			PCPrior pc;
			pc.u = r.prior.param1;
			pc.alpha = r.prior.param2;
			j.vector("sd_" + i + "_rate", {pc.rate()});
		}
		else
		{
			j.vector("sd_" + i + "_scale", {r.prior.param1});
		}
	}
	if (s.multi()) j.real("lkj_eta", s.lkj_eta);
	if (s.gam())
	{
		if (s.smooth_prior.type == VariancePriorType::PC)
		{
			PCPrior pc;
			pc.u = s.smooth_prior.param1;
			pc.alpha = s.smooth_prior.param2;
			j.real("tau_rate", pc.rate());
		}
		else
		{
			j.real("tau_scale", s.smooth_prior.param1);
		}
	}
	for (size_t k = 0; k < s.smooths.size(); k++)
	{
		const Spec::Smooth &sm = s.smooths[k];
		const std::string i = std::to_string(k + 1);
		j.integer("from_" + i, sm.from + 1);
		j.integer("to_" + i, sm.from + sm.count);
		if (sm.re) continue;
		if (sm.fs)
		{
			j.int_vector("pen_" + i, sm.pen);
			j.vector("S_diag_" + i, sm.diag);
			j.vector("c_" + i, sm.c);
			continue;
		}
		j.integer("rank_" + i, sm.rank);
		for (size_t l = 0; l < sm.S.size(); l++)
			j.matrix("S_" + i + (sm.tensor() ? "_" + std::to_string(l + 1) : ""), sm.count, sm.count,
			         [&](intptr_t a, intptr_t b) { return sm.S[l](a, b); });
		j.vector("c_" + i, sm.c);
	}
	return j.finish();
}


// ── priors.txt ───────────────────────────────────────────────────────

std::string make_priors_txt(const Plan &plan, const Spec &s, const std::string &id, const std::string &label)
{
	std::string out;
	out += "# Priors of " + one_line(label) + " (" + id + "): " + one_line(str(plan.model->formula)) + "\n";
	out += "# One line per prior: the quantity, its distribution (values rounded; the exact values are\n";
	out += "# in data.json), and whether the prior is automatic or set by the user. A quantity with several\n";
	out += "# coefficients is a linear combination of them: the automatic priors are stated at the means of\n";
	out += "# the columns (the intercept, or a level of a factor in a model without an intercept, at the\n";
	out += "# means of the other columns; a slope at the means of the numeric predictors it interacts with).\n";
	if (s.fam == Fam::NegBin || s.fam == Fam::Beta || s.fam == Fam::Student)
	{
		out += "# A dispersion parameter is given with its Stan variable. A \"default\" prior is\n";
		out += "# Phonometrica's own default, which does not depend on the data.\n";
	}
	if (s.mixed())
	{
		out += "# The standard deviation of each random term is given with its Stan variable. An automatic\n";
		out += "# prior of such an SD is scaled by the scale of the response and of the column of the term.\n";
	}
	if (s.multi())
	{
		out += "# LKJ(eta) is a prior of a correlation matrix R, with a density proportional to\n";
		out += "# |R|^(eta - 1): eta = 1, Phonometrica's default, is uniform over correlation matrices, and\n";
		out += "# eta > 1 favors small correlations.\n";
	}
	if (s.gam())
	{
		out += "# The standard deviation of each smooth is given with its Stan variable: it is that of the\n";
		out += "# penalized (wiggly) part of the smooth, on the scale of the linear predictor. Given the\n";
		out += "# standard deviations, the coefficients of a smooth have a normal prior with mean 0, whose\n";
		out += "# precision matrix is stated below; S is the penalty matrix of the smooth and c its reference\n";
		out += "# standard deviation (both in data.json). This prior is flat in the directions that the\n";
		out += "# penalty leaves free (a straight line, for a cubic regression spline).\n";
	}
	if (s.random_smooth())
	{
		out += "# A random smooth s(x, g, bs=fs) has a curve of x per level of g and no free direction. Each of\n";
		out += "# its coefficients j has one penalty, m = pen[j], with the entry S_diag[j] in the diagonal of the\n";
		out += "# penalty matrix (both in data.json), and a normal prior independent of the others. Its\n";
		out += "# standard deviations are, in the order of the penalties: with two (thin plate basis, m = 1), that\n";
		out += "# of the shape of the curves and that of their heights (random intercepts); with three (cubic\n";
		out += "# basis, xt=cr), that of the wiggly part of the curves and those of two straight lines.\n";
	}
	for (intptr_t j = 0; j < s.p; j++)
		out += prior_quantity(s, j) + " ~ normal(mean = " + fmt_round(s.prior_mean[(size_t) j]) + ", sd = " +
		       fmt_round(s.prior_sd[(size_t) j]) + "); " + s.prior_source[(size_t) j] + "\n";
	for (size_t k = 0; k < s.re.size(); k++)
	{
		const Spec::Re &r = s.re[k];
		const std::string i = std::to_string(k + 1);
		if (!r.multi())
		{
			out += r.phon + " [Stan: sd_" + i + "[1]] ~ " + sigma_prior_text(r.prior, "sd") + "; " + r.source + "\n";
			continue;
		}
		const std::string sd = (r.prior_centred() ? "sdc_" : "sd_") + i;
		const std::string L = r.prior_centred() ? "Lc_" + i + ", its Cholesky factor"
		                      : r.centred()     ? "cor_" + i
		                                        : "L_" + i + ", its Cholesky factor";
		out += "# Term " + i + ", " + one_line(r.label) + ", with the correlated effects of " + one_line(join(r.cols, ", ")) + ".\n";
		if (r.prior_centred())
		{
			out += "# Its priors are on the covariance of these effects at the means of the predictors:\n";
			out += "# D_c = T_" + i + " * D * T_" + i + "', where D is the covariance of the effects of the columns as written\n";
			out += "# (the one of Phonometrica's table) and T_" + i + " (in data.json) turns the effects of the columns into\n";
			out += "# the effects at the means. An SD below is that of the combination of effects in parentheses.\n";
		}
		else
		{
			out += "# Its priors are on the covariance of the effects of the columns as written, the one of\n";
			out += "# Phonometrica's table";
			if (s.variance_user && s.lkj_user) out += " (the priors of the SDs and of the correlations were set by the user)";
			else if (s.variance_user) out += " (the prior of the SDs was set by the user)";
			else if (s.lkj_user) out += " (the prior of the correlations was set by the user)";
			out += ".\n";
			if (r.centred())
			{
				out += "# Stan samples the SDs and the correlations of the effects at the means of the predictors\n";
				out += "# (T_" + i + " in data.json relates the two). The program adds the Jacobian of this change of\n";
				out += "# variables, so that the priors remain those stated here.\n";
			}
		}
		for (intptr_t t = 0; t < r.q; t++)
			out += re_prior_quantity(r, t) + " [Stan: " + sd + "[" + std::to_string(t + 1) + "]] ~ " +
			       sigma_prior_text(r.priors[(size_t) t], "sd") + "; " + r.source + "\n";
		out += "correlation matrix of these effects [Stan: " + L + "] ~ LKJ(eta = " + fmt_round(s.lkj_eta) +
		       "); " + s.lkj_source + "\n";
	}
	for (size_t k = 0; k < s.smooths.size(); k++)
	{
		const Spec::Smooth &sm = s.smooths[k];
		const std::string i = std::to_string(k + 1), S = "S_" + i, c = "c_" + i, tau = "tau_" + i;
		for (size_t l = 0; l < sm.phon.size(); l++)
			out += sm.phon[l] + " [Stan: " + tau + "[" + std::to_string(l + 1) + "]] ~ " + sigma_prior_text(s.smooth_prior, "sd") +
			       "; " + s.smooth_source + "\n";
		out += "coefficients of " + sm.label + " [Stan: beta[" + std::to_string(sm.from + 1) + ":" +
		       std::to_string(sm.from + sm.count) + "]] ~ normal(mean = 0, ";
		if (sm.re)
		{
			out += "sd = " + tau + "[1]), one per level\n";
			continue;
		}
		if (sm.fs)
		{
			out += "sd = " + tau + "[m] / (" + c + "[m] * sqrt(S_diag_" + i + "[j]))), independent, with m = pen_" + i + "[j] for coefficient j, and ";
			for (size_t l = 0; l < sm.c.size(); l++) out += (l ? ", " : "") + (c + "[" + std::to_string(l + 1) + "] = ") + fmt_round(sm.c[l]);
			out += "\n";
			continue;
		}
		out += "precision = ";
		for (size_t l = 0; l < sm.S.size(); l++)
		{
			const std::string ll = std::to_string(l + 1);
			out += (l ? " + " : "") + ("(" + c + "[" + ll + "] / " + tau + "[" + ll + "])^2 * " + S) + (sm.tensor() ? "_" + ll : "");
		}
		out += "), with ";
		for (size_t l = 0; l < sm.c.size(); l++) out += (l ? ", " : "") + (c + "[" + std::to_string(l + 1) + "] = ") + fmt_round(sm.c[l]);
		out += "; flat in " + fmt_int(sm.free()) + " of " + fmt_int(sm.count) + " directions\n";
	}
	switch (s.fam)
	{
		case Fam::Gaussian:
			out += "sd(residual) ~ " + sigma_prior_text(s.sigma_prior) + "; " + s.sigma_source + "\n";
			break;
		case Fam::Student:
			out += "sigma(student) [Stan: sigma] ~ " + sigma_prior_text(s.sigma_prior) + "; " + s.sigma_source + "\n";
			out += "nu(student) [Stan: nu] ~ " + nu_prior_text(s) + "; " + s.nu_source + "\n";
			break;
		case Fam::NegBin:
			out += "theta(NB) [Stan: nb_theta] ~ " + gamma_text(s.disp_prior) + "; " + s.disp_source + "\n";
			break;
		case Fam::Beta:
			out += "phi(beta) [Stan: phi] ~ " + gamma_text(s.disp_prior) + "; " + s.disp_source + "\n";
			break;
		default:
			break;
	}
	return out;
}

std::string label_line(const Export &ex, size_t k)
{
	return ex.labels[k] == "Model " + ex.ids[k].substr(1) ? ex.labels[k] : ex.ids[k].substr(1) + ". " + ex.labels[k];
}

// Each line of `block` indented by `n` spaces.
std::string indent(const std::string &block, size_t n)
{
	std::string out, pad(n, ' ');
	bool start = true;
	for (char c : block)
	{
		if (start && c != '\n') out += pad;
		out += c;
		start = c == '\n';
	}
	return out;
}

} // anonymous namespace


// =====================================================================
// Eligibility
// =====================================================================

String stan_export_blocker(const Model &m)
{
	if (!m.is_bayesian()) return String();
	// The structures covered so far (dev/PLAN-bayesian-stan-export.md, step 5).
	if (family_of(m) == Fam::Other)
		return String(("Bayesian models of the " + str(m.family) + " family cannot be exported to Stan yet: the export "
		               "covers the Gaussian, binomial, Poisson, negative binomial, beta and Student t families.").c_str());
	const bool gam = m.has_smooth_terms();
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		const auto &sm = m.smooth_terms[i];
		if (!(sm.basis == "cr" || sm.basis == "re" || sm.is_tensor() || sm.is_factor_smooth()))
			return String(("Bayesian models with smooths of the basis '" + str(sm.basis) + "' cannot be exported to Stan yet.").c_str());
	}
	if (gam && m.nfixed == 0)
		return "Bayesian models whose only terms are smooths, without an intercept, cannot be exported to Stan yet: the "
		       "program needs at least one parametric coefficient.";

	// n rows, p coefficients with a prior of their own, P coefficients in all (those of the smooths included).
	const intptr_t n = m.nobs, p = m.nfixed, P = gam ? m.coef_names.size() : p;
	if (!m.priors.resolved)
		return "This Bayesian model was saved by an older version of Phonometrica that did not record the priors "
		       "of its fit. Refit it to export it.";
	if (p <= 0 || P < p || m.coef_names.size() != P || m.X.empty() || m.X.ndim() != 2 || m.X.nrow() != n ||
	    m.X.ncol() != P || m.y.size() != n || (!m.offset.empty() && m.offset.size() != n))
		return "This Bayesian model was saved without its design matrix. Refit it to export it.";
	for (intptr_t k = 0; k < m.random_effects.size(); k++)
	{
		const RandomEffectGroup &grp = m.random_effects[k];
		bool ok = grp.nterms >= 1 && grp.term_names.size() == grp.nterms && grp.nlevels >= 1 &&
		          (intptr_t) grp.indices.size() == n && (intptr_t) grp.Z_design.size() == n * grp.nterms;
		for (size_t i = 0; ok && i < grp.indices.size(); i++) ok = grp.indices[i] >= 0 && grp.indices[i] < grp.nlevels;
		if (!ok)
			return "This Bayesian model was saved without the design of its random effects. Refit it to export it.";
	}
	if (gam)
	{
		const auto smooths = read_smooths(m);
		if (smooths.empty() || m.beta.size() != P || m.se.size() != P)
			return "This Bayesian model was saved by an older version of Phonometrica that did not record the penalties of "
			       "its smooth terms. Refit it to export it.";
		// The coefficients with a flat or a vague prior, which the program orthogonalizes.
		intptr_t free = p;
		for (auto &sm : smooths) free += sm.free();
		if (n <= free)
			return String(("This Bayesian model has " + fmt_int(n) + " observations for " + fmt_int(free) +
			               " coefficients that no penalty constrains: Stan's program needs more observations.").c_str());
	}
	else if (n <= p)
		return String(("This Bayesian model has " + fmt_int(n) + " observations for " + fmt_int(p) +
		               " coefficients: Stan's program needs more observations than coefficients.").c_str());
	for (intptr_t j = 0; j < p; j++)
	{
		const String &name = m.coef_names[j];
		if (m.priors.fixed_auto && !m.priors.coefficient_priors.count(name) &&
		    !m.priors.auto_coefficient_priors.count(name))
			return "The recorded priors of this Bayesian model do not cover all its coefficients. Refit it to export it.";
	}
	// A Gaussian fit always stores sigma; the dispersion parameters of the other
	// families are missing from a fit that fell back to a normal approximation.
	bool sigma = family_of(m) != Fam::Gaussian;
	for (intptr_t k = 0; k < m.hyper_names.size(); k++) sigma = sigma || m.hyper_names[k] == "sd(residual)";
	if (m.posterior_mean.size() != p || m.posterior_sd.size() != p || m.ci_lower.size() != p ||
	    m.ci_upper.size() != p || !sigma || m.hyper_posterior_mean.size() != m.hyper_names.size() ||
	    m.hyper_posterior_sd.size() != m.hyper_names.size() || m.hyper_ci_lower.size() != m.hyper_names.size() ||
	    m.hyper_ci_upper.size() != m.hyper_names.size())
		return "This Bayesian model was saved without its posterior summaries. Refit it to export it.";
	return String();
}


namespace export_detail {

// =====================================================================
// Files of one model
// =====================================================================

StanModel make_stan_model(const Plan &plan, const std::string &id, const std::string &label)
{
	const Model &m = *plan.model;
	const Spec s = read_spec(plan);
	// Stan's program inverts R of the thin QR decomposition of X.
	{
		// For a GAM, of the parametric columns and of the free directions of the smooths.
		const intptr_t p = std::accumulate(s.smooths.begin(), s.smooths.end(), s.p,
		                                   [](intptr_t sum, const Spec::Smooth &sm) { return sum + sm.free(); });
		Eigen::MatrixXd design(s.n, p);
		design.leftCols(s.p) = s.X.leftCols(s.p);
		intptr_t at = s.p;
		for (auto &sm : s.smooths)
		{
			if (sm.free() == 0) continue;
			Eigen::MatrixXd sum = sm.S[0];
			for (size_t j = 1; j < sm.S.size(); j++) sum += sm.S[j];
			Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(sum);
			design.middleCols(at, sm.free()) = s.X.middleCols(sm.from, sm.count) * es.eigenvectors().leftCols(sm.free());
			at += sm.free();
		}
		Eigen::ColPivHouseholderQR<Eigen::MatrixXd> qr(design);
		if (qr.rank() < p)
			fail("The design of this model does not have full column rank (rank " + fmt_int(qr.rank()) + " for " +
			     fmt_int(p) + " coefficients), so it cannot be written for Stan. Refit the model, then export it again.");
	}
	// The response must be in the support of Stan's likelihood. fit() refuses
	// other responses; this guards against a saved model that was altered.
	for (intptr_t i = 0; i < s.n; i++)
	{
		const double y = s.y[(size_t) i];
		const std::string row = "observation " + fmt_int(i + 1) + " of the fit has the value " + fmt_num(y);
		if (s.fam == Fam::Binomial && !(y == 0.0 || y == 1.0))
			fail("The response of this binomial model is not coded 0 or 1 (" + row + "), so it cannot be written for "
			     "Stan's Bernoulli likelihood. Refit the model, then export it again.");
		if ((s.fam == Fam::Poisson || s.fam == Fam::NegBin) &&
		    !(y >= 0.0 && y <= 2147483647.0 && y == std::floor(y)))
			fail("The response of this " + family_words(s.fam) + " model is not a count (" + row + "): Stan's " +
			     "likelihood needs whole numbers from 0 to 2147483647. Refit the model, then export it again.");
		if (s.fam == Fam::Beta && !(y > 0.0 && y < 1.0))
			fail("The response of this beta model is not strictly between 0 and 1 (" + row + "), so it cannot be "
			     "written for Stan. Refit the model, then export it again.");
	}

	StanModel sm;
	sm.program = make_program(plan, s, id, label);
	sm.data_json = make_data_json(s, label);
	sm.priors_txt = make_priors_txt(plan, s, id, label);

	const double nan = std::numeric_limits<double>::quiet_NaN();
	for (intptr_t j = 0; j < s.p; j++)
	{
		const double med = m.posterior_median.size() == s.p ? m.posterior_median[j] : nan;
		sm.estimates.push_back({s.names[(size_t) j], "beta[" + std::to_string(j + 1) + "]", m.posterior_mean[j],
		                        m.posterior_sd[j], med, m.ci_lower[j], m.ci_upper[j]});
	}
	// The coefficients of the smooths: mean and SD as reported; the quantiles
	// from the stored posterior, as for the parametric coefficients.
	for (intptr_t j = s.p; j < s.P; j++)
	{
		const CoefficientInterval c = smooth_coef_summary(m, j);
		sm.estimates.push_back({s.names[(size_t) j], "beta[" + std::to_string(j + 1) + "]", m.beta[j], m.se[j],
		                        c.median, c.lower, c.upper});
	}
	for (auto &e : sm.estimates)
		if (!std::isfinite(e.mean) || !std::isfinite(e.sd) || !std::isfinite(e.lower) || !std::isfinite(e.upper))
			fail("The posterior summary of '" + e.parameter + "' is not finite. Refit the model, then export it again.");
	// The hyperparameters, in the order of hyper_names: the SDs (and the
	// correlations) of the random terms, then the dispersion parameters. Gaussian fits without random
	// effects store every summary of sigma (the export refuses them otherwise,
	// since their posterior is exact); for the other models a summary that is
	// missing or not finite is left empty. In a mixed model, a hyperparameter
	// with any summary missing has all of them left empty: the mean that
	// bayesian_summaries() stores beside NaN bounds is the mode, not a mean.
	bool hyper_missing = false;
	// GAMs: the SDs of the smooths come first in hyper_names, one per penalty
	// (two by-factors with a level of the same name give the same name twice,
	// hence the lookup by position).
	for (size_t k = 0; k < s.smooths.size(); k++)
	{
		const intptr_t off = m.smooth_lambda_offset((intptr_t) k);
		for (size_t j = 0; j < s.smooths[k].phon.size(); j++)
		{
			const intptr_t h = off + (intptr_t) j;
			sm.estimates.push_back({s.smooths[k].phon[j], "tau_" + std::to_string(k + 1) + "[" + std::to_string(j + 1) + "]",
			                        m.hyper_posterior_mean[h], m.hyper_posterior_sd[h], nan, m.hyper_ci_lower[h],
			                        m.hyper_ci_upper[h]});
		}
	}
	std::vector<std::pair<std::string, std::string>> hyper;
	for (size_t k = 0; k < s.re.size(); k++)
	{
		const Spec::Re &r = s.re[k];
		const std::string i = std::to_string(k + 1);
		if (!r.multi())
		{
			hyper.push_back({r.phon, "sd_" + i + "[1]"});
			continue;
		}
		// The order of mixed_hyper_items() (mixed_model.cpp): the SDs, then the
		// correlations of the pairs (0,1), (0,2), (1,2), ...
		for (intptr_t t = 0; t < r.q; t++) hyper.push_back({r.sd_name(t), "sd_" + i + "[" + std::to_string(t + 1) + "]"});
		for (intptr_t b = 1; b < r.q; b++)
			for (intptr_t a = 0; a < b; a++)
				hyper.push_back({r.cor_name(a, b), "cor_" + i + "[" + std::to_string(a + 1) + "," + std::to_string(b + 1) + "]"});
	}
	for (auto &h : family_hyper(s.fam)) hyper.push_back(h);
	for (auto &[phon, var] : hyper)
	{
		StanEstimate e{phon, var, nan, nan, nan, nan, nan};
		for (intptr_t k = 0; k < m.hyper_names.size(); k++)
		{
			if (str(m.hyper_names[k]) != phon) continue;
			e.mean = m.hyper_posterior_mean[k];
			e.sd = m.hyper_posterior_sd[k];
			e.lower = m.hyper_ci_lower[k];
			e.upper = m.hyper_ci_upper[k];
		}
		const bool finite = std::isfinite(e.mean) && std::isfinite(e.sd) && std::isfinite(e.lower) && std::isfinite(e.upper);
		if (!finite && s.fam == Fam::Gaussian && !s.mixed() && !s.gam())
			fail("The posterior summary of '" + e.parameter + "' is not finite. Refit the model, then export it again.");
		if (!finite && s.mixed()) e.mean = e.sd = e.lower = e.upper = nan;
		hyper_missing = hyper_missing || !finite;
		sm.estimates.push_back(e);
	}

	// Notes on Phonometrica's summaries (fit_bayes.R prints them above the
	// comparison; see the header of this file for the facts).
	if (s.mixed())
	{
		if (s.multi() && s.fam == Fam::Gaussian)
			sm.notes.push_back("Phonometrica approximates the posterior of this mixed model: given the standard "
			                   "deviations and the correlations of the random terms and the residual SD, the posterior "
			                   "of the coefficients is exact, but the integration over these parameters is numerical. d "
			                   "and r combine the error of this approximation with Monte Carlo error.");
		else if (s.multi())
			sm.notes.push_back("Phonometrica approximates the posterior of this " + family_words(s.fam) +
			                   " mixed model: it integrates numerically over the standard deviations and the "
			                   "correlations of the random terms" +
			                   std::string(family_hyper(s.fam).empty() ? "" : " and the dispersion parameters") +
			                   ", and, given these, over the coefficients and the random effects by the Laplace "
			                   "approximation (with a correction of the mean of the coefficients for skewness). d and r "
			                   "combine the error of this approximation with Monte Carlo error.");
		else if (s.fam == Fam::Gaussian)
			sm.notes.push_back("Phonometrica approximates the posterior of this mixed model: given the standard "
			                   "deviations of the random terms and the residual SD, the posterior of the coefficients "
			                   "is exact, but the integration over these standard deviations is numerical, on a grid "
			                   "of points. d and r combine the error of this approximation with Monte Carlo error.");
		else
			sm.notes.push_back("Phonometrica approximates the posterior of this " + family_words(s.fam) +
			                   " mixed model: it integrates numerically over the standard deviations of the random "
			                   "terms" + std::string(family_hyper(s.fam).empty() ? "" : " and the dispersion parameters") +
			                   ", on a grid of points, and, given these, over the coefficients and the random effects "
			                   "by the Laplace approximation (with a correction of the mean of the coefficients for "
			                   "skewness). d and r combine the error of this approximation with Monte Carlo error.");
		if (mixed_fallback(m))
			sm.notes.push_back("Phonometrica did not integrate over the hyperparameters of this fit, which fell back to "
			                   "a normal approximation at the posterior mode: its bounds are the mean plus or minus "
			                   "1.96 SD, not quantiles of the posterior, and the summaries of the hyperparameters are "
			                   "missing (NA in the table).");
		else if (mixed_mode_alone(m))
			sm.notes.push_back("Phonometrica's integration over the hyperparameters kept their posterior mode alone for "
			                   "this fit: its summaries are those of a normal approximation at the mode (on the log scale "
			                   "for the standard deviations), not of the integrated posterior.");
		else if (hyper_missing)
			sm.notes.push_back("Some summaries of the hyperparameters are missing from Phonometrica's fit: they are "
			                   "shown as NA.");
		const intptr_t n_re = re_param_count(m);
		if (n_re >= uncompared_random_params(m.family))
			sm.notes.push_back("The random terms of this model have " + fmt_int(n_re) + " variance and correlation parameters. "
			                   "Phonometrica warns about fits of this family with " + fmt_int(uncompared_random_params(m.family)) + " or more, since such "
			                   "results have not been compared with a sampler: rely on Stan's summaries where the two "
			                   "programs differ.");
		const std::string warning = warnings_without_range(m.fit_warning);
		if (!warning.empty())
			sm.notes.push_back("Phonometrica warned about this fit: " + one_line(warning));
		sm.notes.push_back("When the data hardly constrain the standard deviation of a random term (few levels, or a "
		                   "variance near zero)" +
		                   std::string(family_hyper(s.fam).empty() || s.fam == Fam::Gaussian ? "" : " or a dispersion parameter") +
		                   ", its posterior can have a heavy right tail: its SD is then poorly estimated from a few "
		                   "thousand draws, and so is the Monte Carlo error of that SD. For such a parameter, compare "
		                   "the bounds of the interval, or raise the number of iterations (PHON_STAN_ITER).");
		if (s.multi())
			sm.notes.push_back("With few levels, the data also say little about the correlations of a random term: their "
			                   "posterior stays close to the prior and spreads over most of the range from -1 to 1, "
			                   "often with a skew. Compare their bounds, not their means alone.");
	}
	else if (s.gam())
	{
		if (s.fam == Fam::Gaussian)
			sm.notes.push_back("Phonometrica approximates the posterior of this model with smooth terms: given the standard "
			                   "deviations of the smooths and the residual SD, the posterior of the coefficients is exact, "
			                   "but the integration over these parameters is numerical. d and r combine the error of this "
			                   "approximation with Monte Carlo error.");
		else
			sm.notes.push_back("Phonometrica approximates the posterior of this " + family_words(s.fam) +
			                   " model with smooth terms: it integrates numerically over the standard deviations of the "
			                   "smooths" + std::string(family_hyper(s.fam).empty() ? "" : " and the dispersion parameters") +
			                   ", and, given these, over the coefficients by the Laplace approximation, corrected by "
			                   "importance sampling. d and r combine the error of this approximation with Monte Carlo "
			                   "error." +
			                   // A fit whose correction was dropped, or saved without its draws.
			                   std::string(!m.posterior.draws.empty() ? "" :
			                   " The bounds of the coefficients of the smooths are those of the normal "
			                   "approximation, which does not have all the skewness: with few observations, they can differ "
			                   "from Stan's even if the means and the SDs agree."));
		if (hyper_missing)
			sm.notes.push_back("Some summaries of the hyperparameters are missing from Phonometrica's fit: they are shown "
			                   "as NA.");
		if (!m.fit_warning.empty())
			sm.notes.push_back("Phonometrica warned about this fit: " + one_line(str(m.fit_warning)));
		sm.notes.push_back("When the data hardly constrain the standard deviation of a smooth (a curve close to a straight "
		                   "line, " + std::string(s.random_smooth() ? "a random smooth with few levels, " : "") + "few observations)" +
		                   std::string(family_hyper(s.fam).empty() || s.fam == Fam::Gaussian ? "" : " or a dispersion parameter") +
		                   ", its posterior can have a heavy right tail: its SD is then poorly estimated from a few thousand "
		                   "draws, and so is the Monte Carlo error of that SD. For such a parameter, compare the bounds of the "
		                   "interval, or raise the number of iterations (PHON_STAN_ITER).");
	}
	else if (s.fam != Fam::Gaussian)
	{
		sm.notes.push_back("Phonometrica approximates the posterior of this " + family_words(s.fam) +
		                   " model: d and r combine the error of the approximation with Monte Carlo error.");
		if (s.fam == Fam::Binomial || s.fam == Fam::Poisson)
			sm.notes.push_back("Phonometrica's posterior mean of each coefficient is the posterior mode plus a "
			                   "correction for the skewness of the posterior, not an exact posterior mean.");
		if (hyper_fallback(m))
			sm.notes.push_back("Phonometrica's integration over the dispersion parameters failed for this fit, which "
			                   "fell back to a normal approximation at the posterior mode: its bounds are the mean "
			                   "plus or minus 1.96 SD, not quantiles of the posterior.");
		else if (normal_bounds(m))
			sm.notes.push_back("Phonometrica's bounds for this model are the mean plus or minus 1.96 SD of a normal "
			                   "approximation at the posterior mode, not quantiles of the posterior (a model with many "
			                   "rows, or a fit whose posterior mode was not found).");
		if (s.fam == Fam::NegBin || s.fam == Fam::Beta || s.fam == Fam::Student)
			sm.notes.push_back("When the data hardly constrain a dispersion parameter, its posterior can have a "
			                   "heavy right tail: its SD is then poorly estimated from a few thousand draws, and so is "
			                   "the Monte Carlo error of that SD. For such a parameter, compare the bounds of the "
			                   "interval, or raise the number of iterations (PHON_STAN_ITER).");
		if (hyper_missing)
			sm.notes.push_back("Some summaries of the dispersion parameters are missing from Phonometrica's fit: "
			                   "they are shown as NA.");
	}

	// fit_bayes.R rebuilds the design from the rows of data.csv, which are in the
	// order of the data; the fit's rows must be in that order too.
	for (size_t i = 1; i < m.source_rows.size(); i++)
	{
		if (m.source_rows[i] <= m.source_rows[i - 1])
		{
			sm.design_not_run = "the rows of the fit are not in the order of data.csv";
			break;
		}
	}
	return sm;
}


// =====================================================================
// bayesian_estimates.csv
// =====================================================================

std::string make_bayesian_estimates_csv(const Export &ex, const std::vector<const StanModel *> &models)
{
	// A summary that was not stored is left empty (NA in R).
	auto num = [](double v) { return std::isfinite(v) ? fmt_num(v) : std::string(); };
	std::string out = "\"model\",\"parameter\",\"stan\",\"mean\",\"sd\",\"median\",\"lower\",\"upper\"\n";
	for (size_t k = 0; k < ex.plans.size(); k++)
		for (auto &e : models[k]->estimates)
			out += csv_text(ex.ids[k]) + "," + csv_text(e.parameter) + "," + csv_text(e.stan) + "," + num(e.mean) + "," +
			       num(e.sd) + "," + num(e.median) + "," + num(e.lower) + "," + num(e.upper) + "\n";
	return out;
}


// =====================================================================
// fit_bayes.R
// =====================================================================

std::string make_fit_bayes_r(const Export &ex, const std::vector<const StanModel *> &models,
                             const ExportROptions &opts)
{
	std::string out;
	const bool cmp = opts.include_comparison;
	// Notes above the comparison, and summaries left empty: the code that
	// handles them is written only when a model has them, so that the script
	// of Gaussian models stays as it was.
	bool any_notes = false, any_missing = false, any_mixed = false, any_multi = false, any_gam = false, any_at_zero = false;
	bool any_fs = false;
	for (auto *sm : models)
	{
		any_notes = any_notes || !sm->notes.empty();
		for (auto &e : sm->estimates) any_missing = any_missing || !std::isfinite(e.mean);
	}
	any_notes = any_notes && cmp;
	for (auto &plan : ex.plans)
	{
		any_mixed = any_mixed || plan.model->has_random_effects();
		any_multi = any_multi || has_multi_terms(*plan.model);
		any_gam = any_gam || plan.model->has_smooth_terms();
		for (auto &sm : plan.model->smooth_terms) any_fs = any_fs || sm.is_factor_smooth();
		for (intptr_t g = 0; g < plan.model->random_effects.size(); g++)
		{
			const ReCentring c = re_centring(plan, g);
			any_at_zero = any_at_zero || (c.at_zero && !c.T.empty());
		}
	}

	// ── Header ───────────────────────────────────────────────────────
	out += "# Generated by Phonometrica " + phon_version() + " on " + today() + "\n";
	if (!opts.analysis_path.empty()) out += "# Analysis: " + str(opts.analysis_path) + "\n";
	out += "#\n# Bayesian models in this script:\n";
	for (size_t k = 0; k < ex.plans.size(); k++)
		out += "#   " + label_line(ex, k) + ": " + str(ex.plans[k].model->formula) + " [" +
		       str(ex.plans[k].model->family) + ", Stan]\n";
	if (!ex.skipped.empty())
	{
		out += "#\n# Not exported:\n";
		for (auto &s : ex.skipped) out += "#   " + s.first + ": " + one_line(s.second) + "\n";
	}
	out += "#\n";
	out += "# Run this script from its own folder (in RStudio: Session > Set Working Directory >\n";
	out += "# To Source File Location), e.g. with source(\"fit_bayes.R\") or Rscript fit_bayes.R. It does\n";
	out += "# not need fit.R. For each model, it rebuilds the design from data.csv and checks it\n";
	if (cmp)
	{
		out += "# against the data given to Stan, samples the posterior with Stan (rstan), and prints\n";
		out += "# the posterior summaries of Phonometrica and Stan side by side. The Stan program, data\n";
		out += "# and priors of each model are in stan/m<k>/. See README.txt on the reading of the\n";
		out += "# comparison.\n\n";
	}
	else
	{
		out += "# against the data given to Stan, samples the posterior with Stan (rstan), and prints\n";
		out += "# Stan's posterior summaries. The Stan program, data and priors of each model are in\n";
		out += "# stan/m<k>/. This export has no comparison with Phonometrica's estimates.\n\n";
	}

	// ── Settings ─────────────────────────────────────────────────────
	out += rule("Settings");
	out += "# Each setting can be overridden by an environment variable, e.g. PHON_STAN_CORES=1.\n";
	out += ".setting <- function(name, default) {\n";
	out += "    v <- Sys.getenv(paste0(\"PHON_STAN_\", toupper(name)), \"\")\n";
	out += "    if (nzchar(v)) methods::as(v, class(default)) else default\n";
	out += "}\n";
	out += ".chains      <- .setting(\"chains\", 4L)\n";
	out += ".warmup      <- .setting(\"warmup\", 2000L)     # warmup iterations per chain\n";
	out += ".iter        <- .setting(\"iter\", 2000L)       # sampling iterations per chain, after the warmup\n";
	// Smooth terms: at 0.95, by-factor smooths left 0.4% of divergent transitions (model M_BY).
	out += std::string(".adapt_delta <- .setting(\"adapt_delta\", ") + (any_gam ? "0.99" : "0.95") + ")\n";
	out += ".cores       <- .setting(\"cores\", as.integer(max(1L, min(.chains, parallel::detectCores(), na.rm = TRUE))))\n";
	out += ".seed        <- .setting(\"seed\", 20261221L)   # model k is sampled with seed .seed + k\n";
	out += ".cache       <- .setting(\"cache\", \"\")         # folder that keeps the compiled programs (\"\": none)\n";
	out += ".check_only  <- .setting(\"check_only\", 0L) == 1L   # 1: only the checks, without compiling or sampling\n";
	out += "\n";

	out += ".stop_script <- function(msg) {\n";
	out += "    if (interactive()) stop(msg, call. = FALSE)\n";
	out += "    message(msg)\n";
	out += "    quit(save = \"no\", status = 1)\n";
	out += "}\n";
	out += ".need <- if (.check_only) \"jsonlite\" else c(\"rstan\", \"posterior\", \"jsonlite\")\n";
	out += ".missing <- .need[!vapply(.need, requireNamespace, logical(1), quietly = TRUE)]\n";
	out += "if (length(.missing) > 0)\n";
	out += "    .stop_script(paste0(\"fit_bayes.R needs the R packages rstan, posterior and jsonlite. Missing: \",\n";
	out += "                        paste(.missing, collapse = \", \"), \". Install them with\\n    install.packages(c(\",\n";
	out += "                        paste0(\"\\\"\", .missing, \"\\\"\", collapse = \", \"),\n";
	out += "                        \"))\\nand run the script again. rstan also needs a C++ compiler.\"))\n";
	out += "if (requireNamespace(\"rstan\", quietly = TRUE) && packageVersion(\"rstan\") < \"2.32\")\n";
	out += "    warning(\"This script was generated for rstan >= 2.32.\")\n";
	if (any_gam)
	{
		out += "# The checks of the models with smooth terms rebuild the smooths with mgcv (installed with R).\n";
		out += ".has_mgcv <- requireNamespace(\"mgcv\", quietly = TRUE)\n";
	}
	out += treatment_contrasts_comment(ex);
	out += "options(contrasts = c(\"contr.treatment\", \"contr.poly\"))\n";

	if (any_multi)
	{
		out += "# The names of the correlations are long: keep each table in one block.\n";
		out += "options(width = max(getOption(\"width\"), 130L))\n";
	}

	// ── Data ─────────────────────────────────────────────────────────
	out += make_data_section(ex);

	// ── Helpers ──────────────────────────────────────────────────────
	out += "\n" + rule("Helpers");
	if (cmp)
	{
		out += "# Phonometrica's posterior summaries, compared with Stan's after each model.\n";
		out += ".ref <- read.csv(\"bayesian_estimates.csv\", check.names = FALSE, fileEncoding = \"UTF-8\",\n";
		out += "                 colClasses = c(rep(\"character\", 3), rep(\"numeric\", 5)))\n\n";
		out += "# d, r and u with three decimals, whatever the smallest value of the column.\n";
		out += ".dec <- function(x) {\n";
		out += "    x[!is.na(x) & abs(x) < 0.0005] <- 0\n";
		out += "    out <- formatC(x, digits = 3, format = \"f\")\n";
		out += "    out[is.na(x)] <- \"NA\"\n";
		out += "    out\n";
		out += "}\n\n";
	}
	out += "# Each value with 4 significant digits in fixed notation, so that the values of a column\n";
	out += "# are written alike whatever their magnitudes.\n";
	out += ".fmt <- function(x, digits = 4L) {\n";
	out += "    out <- sub(\"\\\\.$\", \"\", formatC(signif(x, digits), digits = digits, format = \"fg\", flag = \"#\"))\n";
	out += "    out[is.na(x)] <- \"NA\"\n";
	out += "    trimws(out)\n";
	out += "}\n\n";
	out += "# R's coefficient name without backticks, interaction components sorted bytewise\n";
	out += "# (enc2utf8: the radix sort rejects non-ASCII strings in the native encoding).\n";
	out += ".canon <- function(x)\n";
	out += "    vapply(strsplit(gsub(\"`\", \"\", enc2utf8(x), fixed = TRUE), \":\", fixed = TRUE),\n";
	out += "           function(p) paste(sort(enc2utf8(p), method = \"radix\"), collapse = \":\"), \"\")\n\n";
	out += "# data.json is in the format of CmdStan (a matrix is an array of rows); rstan wants R\n";
	out += "# matrices and arrays.\n";
	out += ".stan_data <- function(file) {\n";
	out += "    j <- jsonlite::fromJSON(file, simplifyVector = FALSE)\n";
	out += "    lapply(j, function(x) {\n";
	out += "        if (!is.list(x)) return(x)\n";
	out += "        if (length(x) > 0 && is.list(x[[1]]))\n";
	out += "            return(matrix(as.numeric(unlist(x)), nrow = length(x), byrow = TRUE))\n";
	out += "        as.array(as.numeric(unlist(x)))\n";
	out += "    })\n";
	out += "}\n\n";
	out += "# Design check: the design rebuilt from data.csv by model.matrix(), its columns mapped to\n";
	out += "# Phonometrica's coefficients, against X in data.json; then the response and the offset.\n";
	out += "# Returns the outcome (\"passed\" or \"failed\") and the details.\n";
	out += ".tol_design <- 1e-9   # on |a - b| / max(1, |b|)\n";
	out += ".agree <- function(a, b) abs(a - b) <= .tol_design * pmax(1, abs(b))\n";
	out += ".check_design <- function(design, sdat, keys, names) {\n";
	out += "    dd <- tryCatch(design(), error = function(e) e)\n";
	out += "    if (inherits(dd, \"error\"))\n";
	out += "        return(c(\"failed\", paste(\"the rows or the design could not be rebuilt:\", conditionMessage(dd))))\n";
	out += "    mm <- dd$X\n";
	out += "    i <- match(keys, .canon(colnames(mm)))\n";
	out += "    if (anyNA(i))\n";
	out += "        return(c(\"failed\", sprintf(\"model.matrix() has no column for the coefficient %s\", names[which(is.na(i))[1]])))\n";
	out += "    if (ncol(mm) != length(keys))\n";
	out += "        return(c(\"failed\", sprintf(\"model.matrix() has %d columns, the model %d\", ncol(mm), length(keys))))\n";
	out += "    if (nrow(mm) != sdat$N)\n";
	out += "        return(c(\"failed\", sprintf(\"%d rows in data.csv, %d in data.json\", nrow(mm), sdat$N)))\n";
	out += "    X <- unname(mm[, i, drop = FALSE])\n";
	out += "    bad <- which(!.agree(X, sdat$X), arr.ind = TRUE)\n";
	out += "    if (nrow(bad) > 0) {\n";
	out += "        r <- bad[1, 1]; k <- bad[1, 2]\n";
	out += "        return(c(\"failed\", sprintf(\"X[%d, %d] (coefficient %s) is %.10g in data.json and %.10g in data.csv\",\n";
	out += "                                   r, k, names[k], sdat$X[r, k], X[r, k])))\n";
	out += "    }\n";
	out += "    bad <- which(!.agree(as.numeric(dd$y), sdat$y))\n";
	out += "    if (length(bad) > 0)\n";
	out += "        return(c(\"failed\", sprintf(\"y[%d] is %.10g in data.json and %.10g in data.csv\", bad[1],\n";
	out += "                                   sdat$y[bad[1]], dd$y[bad[1]])))\n";
	out += "    off <- if (is.null(dd$offset)) rep(0, sdat$N) else as.numeric(dd$offset)\n";
	out += "    bad <- which(!.agree(off, sdat$eta_offset))\n";
	out += "    if (length(bad) > 0)\n";
	out += "        return(c(\"failed\", sprintf(\"the offset of row %d is %.10g in data.json and %.10g in data.csv\", bad[1],\n";
	out += "                                   sdat$eta_offset[bad[1]], off[bad[1]])))\n";
	if (!any_mixed)
	{
		out += "    c(\"passed\", sprintf(\"%d rows and %d columns; design, response and offset equal to data.json\",\n";
		out += "                        sdat$N, ncol(X)))\n";
		out += "}\n\n";
	}
	else
	{
		if (any_multi) out += "    about_T <- \"\"\n";
		out += "    for (k in seq_along(dd$groups)) {\n";
		out += "        why <- .check_group(k, dd$groups[[k]], sdat)\n";
		out += "        if (!is.null(why)) return(c(\"failed\", why))\n";
		if (any_multi)
		{
			out += "        chk_T <- .check_T(k, dd$groups[[k]], sdat)\n";
			out += "        if (chk_T[1] == \"failed\") return(chk_T)\n";
			out += "        about_T <- paste0(about_T, chk_T[2])\n";
		}
		out += "    }\n";
		out += "    ng <- length(dd$groups)\n";
		out += "    c(\"passed\", sprintf(\"%d rows and %d columns; design, response and offset equal to data.json%s\",\n";
		out += "                        sdat$N, ncol(X),\n";
		if (any_multi)
		{
			out += "                        if (ng == 0) \"\" else if (ng == 1)\n";
			out += "                            paste0(\"; grouping and design of the random term as in data.json\", about_T)\n";
			out += "                        else sprintf(\"; grouping and design of the %d random terms as in data.json%s\", ng, about_T)))\n";
		}
		else
		{
			out += "                        if (ng == 0) \"\" else if (ng == 1) \"; grouping of the random term as in data.json\"\n";
			out += "                        else sprintf(\"; grouping of the %d random terms as in data.json\", ng)))\n";
		}
		out += "}\n\n";
		out += "# The grouping of random term k, rebuilt from the cells of its grouping columns in\n";
		out += "# data.csv, read as text (so that \"01\" and \"1\" are different levels; a nested group from\n";
		out += "# its columns together), against data.json: the observations must fall into the same\n";
		out += "# groups as in idx_<k>, with J_<k> groups, and the design column of the term must equal\n";
		if (any_multi)
		{
			out += "# Z_<k> (all ones where data.json has none); for a term with several columns, each design\n";
			out += "# column rebuilt by model.matrix() must equal that of Z_<k>. Returns NULL when they agree,\n";
			out += "# otherwise the first difference.\n";
		}
		else
		{
			out += "# Z_<k> (all ones where data.json has none). Returns NULL when they agree, otherwise the\n";
			out += "# first difference.\n";
		}
		out += ".check_group <- function(k, grp, sdat) {\n";
		out += "    what <- sprintf(\"random term %d, %s\", k, grp$label)\n";
		out += "    idx <- as.integer(sdat[[paste0(\"idx_\", k)]])\n";
		out += "    J <- as.integer(sdat[[paste0(\"J_\", k)]])\n";
		out += "    cells <- lapply(grp$cells, function(x) enc2utf8(as.character(x)))\n";
		out += "    shown <- do.call(paste, c(cells, sep = \":\"))\n";
		out += "    # Each cell prefixed with its length, so that no two pairs of cells give the same key.\n";
		out += "    key <- if (length(cells) == 1) cells[[1]] else\n";
		out += "        do.call(paste0, lapply(cells, function(x) paste0(nchar(x, type = \"bytes\"), \"#\", x)))\n";
		out += "    if (length(key) != sdat$N || length(idx) != sdat$N)\n";
		out += "        return(sprintf(\"%s: %d rows in data.csv, %d in data.json\", what, length(key), length(idx)))\n";
		out += "    code <- match(key, unique(key))\n";
		out += "    first_code <- match(code, code)   # the first observation of the same group in data.csv\n";
		out += "    first_idx <- match(idx, idx)      # the first observation of the same level in data.json\n";
		out += "    bad <- which(idx[first_code] != idx | code[first_idx] != code)\n";
		out += "    if (length(bad) > 0) {\n";
		out += "        i <- bad[1]\n";
		out += "        j <- first_code[i]\n";
		out += "        if (idx[j] != idx[i])\n";
		out += "            return(sprintf(\"%s: observations %d and %d are in the same group (\\\"%s\\\") in data.csv, but at levels %d and %d of idx_%d in data.json\",\n";
		out += "                           what, j, i, shown[i], idx[j], idx[i], k))\n";
		out += "        j <- first_idx[i]\n";
		out += "        return(sprintf(\"%s: observations %d and %d are at the same level (%d) of idx_%d in data.json, but in different groups in data.csv (\\\"%s\\\" and \\\"%s\\\")\",\n";
		out += "                       what, j, i, idx[i], k, shown[j], shown[i]))\n";
		out += "    }\n";
		out += "    if (length(unique(key)) != J)\n";
		out += "        return(sprintf(\"%s: %d groups in data.csv, J_%d = %d in data.json\", what, length(unique(key)), k, J))\n";
		if (any_multi)
		{
			out += "    if (!is.null(grp$Z)) {\n";
			out += "        Z <- sdat[[paste0(\"Z_\", k)]]\n";
			out += "        i <- match(grp$keys, .canon(colnames(grp$Z)))\n";
			out += "        if (anyNA(i) || ncol(grp$Z) != length(grp$keys) || !is.matrix(Z) || ncol(Z) != length(grp$keys))\n";
			out += "            return(sprintf(\"%s: model.matrix() gives the columns %s, where the term has %s\", what,\n";
			out += "                           paste(colnames(grp$Z), collapse = \", \"), paste(grp$keys, collapse = \", \")))\n";
			out += "        z_csv <- unname(grp$Z[, i, drop = FALSE])\n";
			out += "        bad <- which(!.agree(z_csv, Z) | is.na(z_csv), arr.ind = TRUE)\n";
			out += "        if (nrow(bad) > 0) {\n";
			out += "            r <- bad[1, 1]; j <- bad[1, 2]\n";
			out += "            return(sprintf(\"%s: Z_%d[%d, %d] (column %s) is %.10g in data.json and %.10g in data.csv\",\n";
			out += "                           what, k, r, j, grp$keys[j], Z[r, j], z_csv[r, j]))\n";
			out += "        }\n";
			out += "        return(NULL)\n";
			out += "    }\n";
		}
		out += "    z_json <- sdat[[paste0(\"Z_\", k)]]\n";
		out += "    z_json <- if (is.null(z_json)) rep(1, sdat$N) else as.numeric(z_json)\n";
		out += "    z_csv <- if (is.null(grp$z)) rep(1, sdat$N) else as.numeric(grp$z)\n";
		out += "    bad <- which(!.agree(z_csv, z_json) | is.na(z_csv))\n";
		out += "    if (length(bad) > 0)\n";
		out += "        return(sprintf(\"%s: its design column at observation %d is %.10g in data.json and %.10g in data.csv\",\n";
		out += "                       what, bad[1], z_json[bad[1]], z_csv[bad[1]]))\n";
		out += "    NULL\n";
		out += "}\n\n";
		if (any_multi)
		{
			out += "# The matrix T_<k> of random term k, which turns the effects of its columns into the effects\n";
			out += "# at the means of the predictors (absent when there is nothing to center). It must be unit\n";
			out += "# triangular, up to the order of the columns, so that its determinant is 1.\n";
			out += "# When the term has numeric columns only, T_<k> is rebuilt from the means of the predictors\n";
			out += "# in data.csv: the entry (a, b) is the product of the means of the variables that column b\n";
			out += "# has in addition to those of column a. Returns \"failed\" or \"\", and a remark.\n";
			out += ".check_T <- function(k, grp, sdat) {\n";
			out += "    Tk <- sdat[[paste0(\"T_\", k)]]\n";
			out += "    if (is.null(Tk)) return(c(\"\", \"\"))\n";
			out += "    what <- sprintf(\"random term %d, %s\", k, grp$label)\n";
			out += "    q <- length(grp$keys)\n";
			out += "    if (!is.matrix(Tk) || nrow(Tk) != q || ncol(Tk) != q)\n";
			out += "        return(c(\"failed\", sprintf(\"%s: T_%d is not a %d x %d matrix\", what, k, q, q)))\n";
			out += "    off <- Tk != 0 & row(Tk) != col(Tk)\n";
			out += "    cycle <- off   # some power of a triangular pattern without its diagonal is empty\n";
			out += "    for (i in seq_len(q)) cycle <- (cycle %*% off) > 0\n";
			out += "    if (any(diag(Tk) != 1) || any(cycle))\n";
			out += "        return(c(\"failed\", sprintf(\"%s: T_%d is not unit triangular\", what, k)))\n";
			out += "    if (is.null(grp$numeric))\n";
			out += "        return(c(\"\", sprintf(\"; T_%d taken from the fit, not rebuilt\", k)))\n";
			out += "    from_csv <- diag(q)\n";
			out += "    for (a in seq_len(q)) for (b in seq_len(q)) {\n";
			out += "        va <- grp$numeric[[a]]; vb <- grp$numeric[[b]]\n";
			out += "        if (length(vb) > length(va) && all(va %in% vb))\n";
			out += "            from_csv[a, b] <- prod(vapply(setdiff(vb, va), function(v) mean(grp$x[[v]]), 0))\n";
			out += "    }\n";
			out += "    bad <- which(!.agree(from_csv, Tk), arr.ind = TRUE)\n";
			out += "    if (nrow(bad) > 0)\n";
			out += "        return(c(\"failed\", sprintf(\"%s: T_%d[%d, %d] is %.10g in data.json, and %.10g from the means of the predictors in data.csv\",\n";
			out += "                                   what, k, bad[1, 1], bad[1, 2], Tk[bad[1, 1], bad[1, 2]], from_csv[bad[1, 1], bad[1, 2]])))\n";
			out += "    c(\"\", sprintf(\"; T_%d equal to the means of the predictors\", k))\n";
			out += "}\n\n";
		}
	}
	if (any_gam)
	{
		out += "# The names of the coefficients of smooths: \"s(x).1\", \"s(x).2\", ...\n";
		out += ".basis_names <- function(labels, n) paste0(rep(labels, n), \".\", sequence(n))\n";
		out += "\n";
		out += "# Penalty check, for the models with smooth terms: the penalty matrices that mgcv builds from\n";
		out += "# data.csv, against S_<k> in data.json, and the reference SD of each penalty against c_<k>. The\n";
		out += "# reference SD is computed from its definition: with the coefficients b ~ N(0, S^-) (S^- the\n";
		out += "# pseudo-inverse of S), the smooth has the variance x_i' S^- x_i at observation i, and c^2 is the\n";
		out += "# geometric mean of these variances over the observations that the smooth applies to. Returns the\n";
		out += "# outcome (\"passed\" or \"failed\") and the details.\n";
		out += ".tol_penalty <- 1e-8   # relative to the largest entry of S, and to c\n";
		out += ".check_penalties <- function(design, sdat, labels) {\n";
		out += "    dd <- design()   # its errors stop the design check, which comes first\n";
		out += "    failed <- function(...) c(\"failed\", sprintf(...))\n";
		out += "    if (length(dd$smooths) != length(labels))\n";
		out += "        return(failed(\"mgcv builds %d smooths, the model has %d\", length(dd$smooths), length(labels)))\n";
		out += "    n_pen <- 0\n";
		out += "    for (k in seq_along(labels)) {\n";
		out += "        what <- sprintf(\"smooth %d, %s\", k, labels[k])\n";
		out += "        sm <- dd$smooths[[k]]\n";
		out += "        cols <- sm$first.para:sm$last.para\n";
		out += "        if (!identical(range(cols), as.integer(c(sdat[[paste0(\"from_\", k)]], sdat[[paste0(\"to_\", k)]]))))\n";
		out += "            return(failed(\"%s: coefficients %d to %d in mgcv, %d to %d in data.json\", what, min(cols), max(cols),\n";
		out += "                          sdat[[paste0(\"from_\", k)]], sdat[[paste0(\"to_\", k)]]))\n";
		out += "        S <- lapply(sm$S, function(x) unname((x + t(x)) / 2))\n";
		out += "        n_pen <- n_pen + length(S)\n";
		if (any_fs)
		{
			out += "        if (!is.null(sdat[[paste0(\"pen_\", k)]])) {   # s(x, g, bs=fs): diagonal penalties\n";
			out += "            why <- .check_random_smooth(k, dd$X[, cols], S, sdat)\n";
			out += "            if (!is.null(why)) return(failed(\"%s: %s\", what, why))\n";
			out += "            next\n";
			out += "        }\n";
		}
		out += "        if (is.null(sdat[[paste0(\"rank_\", k)]])) {   # s(g, bs=re): the program has no S_<k>\n";
		out += "            if (length(S) != 1 || !isTRUE(all.equal(S[[1]], diag(length(cols)), tolerance = .tol_penalty)))\n";
		out += "                return(failed(\"%s: its penalty is not the identity matrix in mgcv\", what))\n";
		out += "            next\n";
		out += "        }\n";
		out += "        name <- if (length(S) == 1) paste0(\"S_\", k) else paste0(\"S_\", k, \"_\", seq_along(S))\n";
		out += "        c_json <- as.numeric(sdat[[paste0(\"c_\", k)]])\n";
		out += "        if (length(c_json) != length(S) || !all(name %in% names(sdat)))\n";
		out += "            return(failed(\"%s: mgcv has %d penalties, data.json another number\", what, length(S)))\n";
		out += "        for (j in seq_along(S)) {\n";
		out += "            diff <- abs(S[[j]] - sdat[[name[j]]])\n";
		out += "            if (max(diff) > .tol_penalty * max(abs(S[[j]]))) {\n";
		out += "                at <- which(diff == max(diff), arr.ind = TRUE)[1, ]\n";
		out += "                return(failed(\"%s: %s[%d, %d] is %.10g in data.json and %.10g in mgcv\", what, name[j], at[1], at[2],\n";
		out += "                              sdat[[name[j]]][at[1], at[2]], S[[j]][at[1], at[2]]))\n";
		out += "            }\n";
		out += "            e <- eigen(S[[j]], symmetric = TRUE)\n";
		out += "            pos <- e$values > 1e-10 * max(e$values)\n";
		out += "            v <- rowSums((dd$X[, cols] %*% e$vectors[, pos] %*% diag(1 / sqrt(e$values[pos]), sum(pos)))^2)\n";
		out += "            c_csv <- exp(mean(log(v[v > 1e-12 * max(v)])) / 2)\n";
		out += "            if (abs(c_json[j] / c_csv - 1) > .tol_penalty)\n";
		out += "                return(failed(\"%s: c_%d[%d] is %.10g in data.json and %.10g from data.csv\", what, k, j, c_json[j], c_csv))\n";
		out += "        }\n";
		out += "        ev <- eigen(Reduce(`+`, S), symmetric = TRUE, only.values = TRUE)$values\n";
		out += "        if (sum(ev > 1e-10 * max(ev)) != sdat[[paste0(\"rank_\", k)]])\n";
		out += "            return(failed(\"%s: its penalties have the rank %d in mgcv, rank_%d is %d in data.json\", what,\n";
		out += "                          sum(ev > 1e-10 * max(ev)), k, sdat[[paste0(\"rank_\", k)]]))\n";
		out += "    }\n";
		out += "    c(\"passed\", sprintf(\"%d %s of mgcv equal to data.json, with the reference SDs\", n_pen,\n";
		out += "                        if (n_pen == 1) \"penalty\" else \"penalties\"))\n";
		out += "}\n";
		out += "\n";
	}
	if (any_fs)
	{
		out += "# The random smooths s(x, g, bs=fs) in the design built by mgcv, put in the form of data.json.\n";
		out += "# Three things are arbitrary in this basis, and mgcv may choose them differently: the order of the\n";
		out += "# levels of g (data.json has them in the order of their bytes); the sign of each basis function,\n";
		out += "# which is an eigenvector; and, on the cubic basis, the pair of orthogonal straight lines, two\n";
		out += "# eigenvectors with the same eigenvalue, zero. mgcv leaves the last to rounding: it almost always\n";
		out += "# gives Phonometrica's two lines, in either order. The signs and the lines are chosen once for a\n";
		out += "# smooth, not level by level: the checks then compare every column and every penalty. A note says\n";
		out += "# when the lines of mgcv had to be rotated: the curves and the penalized functions are the same,\n";
		out += "# but tau_k[2] and tau_k[3] are then the SDs of other lines than those that mgcv would report.\n";
		out += ".align_random_smooths <- function(dd, sdat) {\n";
		out += "    for (k in seq_along(dd$smooths)) {\n";
		out += "        sm <- dd$smooths[[k]]\n";
		out += "        cols <- sm$first.para:sm$last.para\n";
		out += "        # Anything unexpected is left as it is, for the checks to report.\n";
		out += "        if (is.null(sdat[[paste0(\"pen_\", k)]]) || is.null(sm$flev) || max(cols) > ncol(sdat$X) ||\n";
		out += "            nrow(dd$X) != nrow(sdat$X)) next\n";
		out += "        J <- length(sm$flev)\n";
		out += "        q <- length(cols) / J   # basis functions per level\n";
		out += "        level <- matrix(seq_along(cols), q)   # the columns of each level of g\n";
		out += "        X <- unname(dd$X[, cols])[, as.vector(level[, order(enc2utf8(sm$flev), method = \"radix\")])]\n";
		out += "        Y <- sdat$X[, cols]\n";
		out += "        # The basis functions at each observation, whatever its level.\n";
		out += "        in_x <- vapply(seq_len(q), function(b) rowSums(X[, level[b, ], drop = FALSE]), numeric(nrow(X)))\n";
		out += "        in_y <- vapply(seq_len(q), function(b) rowSums(Y[, level[b, ], drop = FALSE]), numeric(nrow(X)))\n";
		out += "        # The orthogonal matrix that takes the functions of mgcv to those of data.json.\n";
		out += "        turn <- diag(ifelse(colSums(in_x * in_y) < 0, -1, 1), q)\n";
		out += "        if (length(sm$S) == 3) {\n";
		out += "            lines <- c(q - 1, q)\n";
		out += "            u <- svd(crossprod(in_x[, lines], in_y[, lines]))\n";
		out += "            turn[lines, lines] <- u$u %*% t(u$v)\n";
		out += "            if (max(abs(abs(turn) - round(abs(turn)))) > 1e-6) {\n";
		out += "                dd$notes <- c(dd$notes, sprintf(\"the two straight lines of smooth %d were rotated to those of Phonometrica\", k))\n";
		out += "                # mgcv scales the penalties by the largest row of the basis, which has changed. Their common\n";
		out += "                # factor has no effect on the prior, since c_k is recomputed for the scaled penalties.\n";
		out += "                f <- as.numeric(sdat[[paste0(\"S_diag_\", k)]])[1] / sm$S[[1]][1, 1]\n";
		out += "                dd$smooths[[k]]$S <- lapply(sm$S, function(S) f * S)\n";
		out += "            }\n";
		out += "        }\n";
		out += "        for (l in seq_len(J)) X[, level[, l]] <- X[, level[, l]] %*% turn\n";
		out += "        dd$X[, cols] <- X\n";
		out += "    }\n";
		out += "    dd\n";
		out += "}\n";
		out += "\n";
		out += "# The penalties S (a list) of random smooth k, whose columns in the design are X, against pen_<k> (the\n";
		out += "# penalty of each coefficient), S_diag_<k> (its entry in the diagonal of this penalty) and the\n";
		out += "# reference SDs c_<k>. Returns NULL when they agree, otherwise the first difference.\n";
		out += ".check_random_smooth <- function(k, X, S, sdat) {\n";
		out += "    pen <- as.integer(sdat[[paste0(\"pen_\", k)]])\n";
		out += "    entry <- as.numeric(sdat[[paste0(\"S_diag_\", k)]])\n";
		out += "    c_json <- as.numeric(sdat[[paste0(\"c_\", k)]])\n";
		out += "    if (length(c_json) != length(S))\n";
		out += "        return(sprintf(\"mgcv has %d penalties, data.json %d\", length(S), length(c_json)))\n";
		out += "    if (length(pen) != ncol(X) || length(entry) != ncol(X))\n";
		out += "        return(sprintf(\"%d coefficients in mgcv, %d and %d entries of pen_%d and S_diag_%d in data.json\",\n";
		out += "                       ncol(X), length(pen), length(entry), k, k))\n";
		out += "    for (j in seq_along(S)) {\n";
		out += "        s <- diag(S[[j]])\n";
		out += "        if (any(S[[j]][row(S[[j]]) != col(S[[j]])] != 0))\n";
		out += "            return(sprintf(\"penalty %d is not a diagonal matrix in mgcv\", j))\n";
		out += "        json <- ifelse(pen == j, entry, 0)\n";
		out += "        at <- which.max(abs(s - json))\n";
		out += "        if (abs(s[at] - json[at]) > .tol_penalty * max(s))\n";
		out += "            return(sprintf(\"entry %d of the diagonal of penalty %d is %.10g in data.json (pen_%d, S_diag_%d) and %.10g in mgcv\",\n";
		out += "                           at, j, json[at], k, k, s[at]))\n";
		out += "        v <- as.vector(X[, s > 0, drop = FALSE]^2 %*% (1 / s[s > 0]))\n";
		out += "        c_csv <- exp(mean(log(v[v > 1e-12 * max(v)])) / 2)\n";
		out += "        if (abs(c_json[j] / c_csv - 1) > .tol_penalty)\n";
		out += "            return(sprintf(\"c_%d[%d] is %.10g in data.json and %.10g from data.csv\", k, j, c_json[j], c_csv))\n";
		out += "    }\n";
		out += "    NULL\n";
		out += "}\n";
		out += "\n";
	}
	out += ".read_program <- function(file) paste(readLines(file, encoding = \"UTF-8\", warn = FALSE), collapse = \"\\n\")\n";
	out += "\n";
	out += "# The syntax of a program, checked by Stan's translator without a C++ compilation. Returns the\n";
	out += "# outcome (\"passed\", \"failed\" or \"not run\") and the details.\n";
	out += ".check_syntax <- function(file) {\n";
	out += "    if (!requireNamespace(\"rstan\", quietly = TRUE)) return(c(\"not run\", \"the R package rstan is not installed\"))\n";
	out += "    err <- tryCatch({ rstan::stanc(model_code = .read_program(file)); NULL },\n";
	out += "                    error = function(e) trimws(sub(\"^0\\\\s+\", \"\", conditionMessage(e))))\n";
	out += "    if (is.null(err)) c(\"passed\", basename(file)) else c(\"failed\", err)\n";
	out += "}\n";
	out += "\n";
	out += "# The file of a compiled program in the folder .cache: its name holds the MD5 sum of the text\n";
	out += "# of the program and the versions of rstan and R, since another version cannot always load it.\n";
	out += ".cache_file <- function(key) {\n";
	out += "    f <- tempfile()\n";
	out += "    on.exit(unlink(f))\n";
	out += "    writeBin(charToRaw(enc2utf8(key)), f)\n";
	out += "    file.path(path.expand(.cache), sprintf(\"%s-rstan%s-R%s-%s.rds\", tools::md5sum(f), packageVersion(\"rstan\"),\n";
	out += "                                           getRversion(), R.version$platform))\n";
	out += "}\n";
	out += "\n";
	out += "# Programs that differ only in their comments and blank lines share one compilation.\n";
	out += ".compiled <- list(keys = character(0), models = list())\n";
	out += ".compile <- function(file, name) {\n";
	out += "    code <- .read_program(file)\n";
	out += "    key <- strsplit(gsub(\"[ \\t]*//[^\\n]*\", \"\", code), \"\\n\", fixed = TRUE)[[1]]\n";
	out += "    key <- paste(key[grepl(\"[^ \\t]\", key)], collapse = \"\\n\")\n";
	out += "    i <- match(key, .compiled$keys)\n";
	out += "    if (!is.na(i)) return(.compiled$models[[i]])\n";
	out += "    saved <- if (nzchar(.cache)) .cache_file(key)\n";
	out += "    sm <- if (!is.null(saved) && file.exists(saved)) tryCatch(readRDS(saved), error = function(e) NULL)\n";
	out += "    if (inherits(sm, \"stanmodel\")) {\n";
	out += "        cat(\"Compiled Stan program read from \", saved, \"\\n\", sep = \"\")\n";
	out += "    } else {\n";
	out += "        cat(\"Compiling the Stan program (this takes a minute or so)...\\n\")\n";
	out += "        sm <- rstan::stan_model(model_code = code, model_name = name)\n";
	out += "        if (!is.null(saved)) {\n";
	out += "            # Written under another name first, so that an interrupted run leaves no partial file.\n";
	out += "            dir.create(dirname(saved), recursive = TRUE, showWarnings = FALSE)\n";
	out += "            part <- paste0(saved, \".\", Sys.getpid())\n";
	out += "            saveRDS(sm, part)\n";
	out += "            file.rename(part, saved)\n";
	out += "        }\n";
	out += "    }\n";
	out += "    .compiled$keys <<- c(.compiled$keys, key)\n";
	out += "    .compiled$models[[length(.compiled$keys)]] <<- sm\n";
	out += "    sm\n";
	out += "}\n";
	out += "\n";
	if (any_multi)
	{
		out += "# Starting values for the SDs of the random terms with several columns, near the scale of\n";
		out += "# their priors. Stan's own starting values lie between 0.14 and 7.4 whatever the units: for the\n";
		out += "# slope of a predictor in small units (a year, a duration in ms), a chain could start where the\n";
		out += "# linear predictor overflows and stay there. The other parameters keep Stan's starting values.\n";
		out += ".init <- function(sdat) {\n";
		out += "    keys <- grep(\"^sdc?_[0-9]+_(rate|scale)$\", names(sdat), value = TRUE)\n";
		out += "    keys <- keys[lengths(sdat[keys]) >= 2]\n";
		out += "    if (length(keys) == 0) return(\"random\")\n";
		out += "    scales <- lapply(keys, function(k) if (grepl(\"_rate$\", k)) 1 / sdat[[k]] else sdat[[k]])\n";
		out += "    names(scales) <- sub(\"_(rate|scale)$\", \"\", keys)\n";
		if (any_at_zero)
		{
			out += "    # Priors on the effects as written, for a term sampled at the means of the predictors: the\n";
			out += "    # starting values are those of sdc_<k>. The scale of a prior set by the user is common to\n";
			out += "    # all the columns, so it is divided by the size of the centered column when that is smaller.\n";
			out += "    for (i in grep(\"^sd_\", names(scales))) {\n";
			out += "        k <- sub(\"^sd_\", \"\", names(scales)[i])\n";
			out += "        if (is.null(sdat[[paste0(\"T_\", k)]])) next\n";
			out += "        Zc <- sdat[[paste0(\"Z_\", k)]] %*% solve(sdat[[paste0(\"T_\", k)]])\n";
			out += "        scales[[i]] <- pmin(scales[[i]], max(scales[[i]]) / sqrt(colMeans(Zc^2)))\n";
			out += "        names(scales)[i] <- paste0(\"sdc_\", k)\n";
			out += "    }\n";
		}
		out += "    spread <- exp(seq(-1, 1, length.out = .chains))   # one multiple of the scales per chain\n";
		out += "    lapply(seq_len(.chains), function(chain) lapply(scales, function(x) as.array(x * spread[chain])))\n";
		out += "}\n\n";
	}
	if (cmp)
	{
		out += "# Check, sample and compare one model. Returns the comparison table.\n";
		out += ".run_model <- function(m) {\n";
		out += "    cat(\"\\n==== \", m$label, \": Phonometrica vs Stan ====\\n\\n\", sep = \"\")\n";
	}
	else
	{
		out += "# Check and sample one model. Returns Stan's posterior summaries.\n";
		out += ".run_model <- function(m) {\n";
		out += "    cat(\"\\n==== \", m$label, \": Stan ====\\n\\n\", sep = \"\")\n";
	}
	out += "    dir <- file.path(\"stan\", m$id)\n";
	out += "    sdat <- .stan_data(file.path(dir, \"data.json\"))\n";
	out += "    if (.check_only) {\n";
	out += "        syn <- .check_syntax(file.path(dir, \"model.stan\"))\n";
	out += "        cat(\"Syntax check: \", syn[1], \" (\", syn[2], \")\\n\", sep = \"\")\n";
	out += "        if (syn[1] == \"failed\") stop(\"the syntax check failed\")\n";
	out += "    }\n";
	if (any_gam)
	{
		out += "    if (is.null(m$not_run) && !is.null(m$smooths) && !.has_mgcv)\n";
		out += "        m$not_run <- \"the smooths are rebuilt with the R package mgcv, which is not installed\"\n";
	}
	if (any_fs)
	{
		out += "    if (is.null(m$not_run) && any(grepl(\"^pen_\", names(sdat)))) {\n";
		out += "        dd <- tryCatch(.align_random_smooths(m$design(), sdat), error = function(e) e)\n";
		out += "        m$design <- function() if (inherits(dd, \"error\")) stop(dd) else dd\n";
		out += "        if (!is.null(dd$notes)) cat(\"Note on mgcv's basis: \", paste(dd$notes, collapse = \"; \"), \"\\n\", sep = \"\")\n";
		out += "    }\n";
	}
	out += "    chk <- if (!is.null(m$not_run)) c(\"not run\", m$not_run) else .check_design(m$design, sdat, m$keys, m$names)\n";
	out += "    cat(\"Design check: \", chk[1], \" (\", chk[2], \")\\n\", sep = \"\")\n";
	out += "    if (chk[1] == \"failed\") stop(\"the design check failed, so the model was not sampled\")\n";
	if (any_gam)
	{
		out += "    pen <- c(NA, NA)   # a model without smooth terms has no penalties\n";
		out += "    if (!is.null(m$smooths)) {\n";
		out += "        pen <- if (!is.null(m$not_run)) c(\"not run\", m$not_run) else .check_penalties(m$design, sdat, m$smooths)\n";
		out += "        cat(\"Penalty check: \", pen[1], \" (\", pen[2], \")\\n\", sep = \"\")\n";
		out += "        if (pen[1] == \"failed\") stop(\"the penalty check failed, so the model was not sampled\")\n";
		out += "    }\n";
	}
	out += "    if (.check_only) return(TRUE)\n";
	out += "\n";
	out += "    warns <- character(0)\n";
	out += "    keep <- function(w) {\n";
	out += "        warns <<- c(warns, conditionMessage(w))\n";
	out += "        invokeRestart(\"muffleWarning\")\n";
	out += "    }\n";
	out += "    sm <- withCallingHandlers(.compile(file.path(dir, \"model.stan\"), m$id), warning = keep)\n";
	out += "    t0 <- proc.time()[[\"elapsed\"]]\n";
	out += "    fit <- withCallingHandlers(\n";
	out += "        rstan::sampling(sm, data = sdat, chains = .chains, warmup = .warmup, iter = .warmup + .iter,\n";
	out += "                        cores = .cores, seed = m$seed, control = list(adapt_delta = .adapt_delta),\n";
	out += std::string("                        refresh = 0") + (any_multi ? ", init = .init(sdat)" : "") + "),\n";
	out += "        warning = keep)\n";
	out += "    secs <- proc.time()[[\"elapsed\"]] - t0\n";
	out += "    ndiv <- rstan::get_num_divergent(fit)\n";
	out += "    ntree <- rstan::get_num_max_treedepth(fit)\n\n";
	if (cmp)
	{
		out += "    ref <- .ref[.ref$model == m$id, ]\n";
		out += "    arr <- as.array(fit, pars = unique(sub(\"\\\\[.*$\", \"\", ref$stan)))\n";
		out += "    out <- do.call(rbind, lapply(seq_len(nrow(ref)), function(i) {\n";
		out += "        x <- matrix(arr[, , ref$stan[i]], nrow = dim(arr)[1])   # iterations x chains\n";
		out += "        q <- quantile(x, c(0.025, 0.5, 0.975), names = FALSE)\n";
		out += "        q2 <- quantile(x, c(0.05, 0.25, 0.75, 0.95), names = FALSE)\n";
	out += "        s_mean <- mean(x); s_sd <- sd(as.vector(x))\n";
		out += "        mcse <- posterior::mcse_mean(x)\n";
		out += "        data.frame(model = m$id, label = m$label, parameter = ref$parameter[i], stan = ref$stan[i],\n";
		out += "                   phon_mean = ref$mean[i], stan_mean = s_mean, phon_sd = ref$sd[i], stan_sd = s_sd,\n";
		out += "                   phon_median = ref$median[i], stan_median = q[2],\n";
		out += "                   phon_lower = ref$lower[i], stan_lower = q[1], phon_upper = ref$upper[i], stan_upper = q[3],\n";
		out += "                   d = (ref$mean[i] - s_mean) / s_sd, r = ref$sd[i] / s_sd, u = mcse / s_sd,\n";
		out += "                   rhat = posterior::rhat(x), ess_bulk = posterior::ess_bulk(x),\n";
		out += "                   ess_tail = posterior::ess_tail(x), mcse_mean = mcse, mcse_sd = posterior::mcse_sd(x),\n";
		out += "                   mcse_median = posterior::mcse_median(x),\n";
		out += "                   mcse_lower = posterior::mcse_quantile(x, probs = 0.025),\n";
		out += "                   mcse_upper = posterior::mcse_quantile(x, probs = 0.975),\n";
		out += "                   stan_q5 = q2[1], stan_q25 = q2[2], stan_q75 = q2[3], stan_q95 = q2[4],\n";
		out += "                   mcse_q5 = posterior::mcse_quantile(x, probs = 0.05),\n";
		out += "                   mcse_q25 = posterior::mcse_quantile(x, probs = 0.25),\n";
		out += "                   mcse_q75 = posterior::mcse_quantile(x, probs = 0.75),\n";
		out += "                   mcse_q95 = posterior::mcse_quantile(x, probs = 0.95),\n";
		out += std::string("                   design_check = chk[1], ") + (any_gam ? "penalty_check = pen[1], " : "") +
		       "divergences = ndiv, max_treedepth = ntree,\n";
		out += "                   check.names = FALSE, row.names = NULL)\n";
		out += "    }))\n\n";
	}
	else
	{
		out += "    ref <- data.frame(parameter = m$params, stan = m$stan)\n";
		out += "    arr <- as.array(fit, pars = unique(sub(\"\\\\[.*$\", \"\", ref$stan)))\n";
		out += "    out <- do.call(rbind, lapply(seq_len(nrow(ref)), function(i) {\n";
		out += "        x <- matrix(arr[, , ref$stan[i]], nrow = dim(arr)[1])   # iterations x chains\n";
		out += "        q <- quantile(x, c(0.025, 0.975), names = FALSE)\n";
		out += "        data.frame(model = m$id, label = m$label, parameter = ref$parameter[i], stan = ref$stan[i],\n";
		out += "                   mean = mean(x), sd = sd(as.vector(x)), lower = q[1], upper = q[2],\n";
		out += "                   rhat = posterior::rhat(x), ess_bulk = posterior::ess_bulk(x),\n";
		out += "                   ess_tail = posterior::ess_tail(x), design_check = chk[1], divergences = ndiv,\n";
		if (any_gam) out += "                   penalty_check = pen[1],\n";
		out += "                   max_treedepth = ntree, check.names = FALSE, row.names = NULL)\n";
		out += "    }))\n\n";
	}
	out += "    cat(sprintf(\"Sampling: %d chains of %d warmup and %d sampling iterations, %.1f s.\\n\",\n";
	out += "                .chains, .warmup, .iter, secs))\n";
	out += "    notes <- unique(warns)\n";
	out += "    if (ndiv > 0) notes <- c(notes, sprintf(\"%d divergent transitions after warmup.\", ndiv))\n";
	out += "    if (ntree > 0) notes <- c(notes, sprintf(\"%d transitions reached the maximum tree depth.\", ntree))\n";
	out += "    if (any(out$rhat > 1.01)) notes <- c(notes, sprintf(\"R-hat up to %.3f (above 1.01).\", max(out$rhat)))\n";
	out += "    if (any(pmin(out$ess_bulk, out$ess_tail) < 400))\n";
	out += "        notes <- c(notes, sprintf(\"Effective sample size down to %.0f (below 400).\", min(out$ess_bulk, out$ess_tail)))\n";
	out += "    if (length(notes) > 0) {\n";
	out += "        cat(\"\\nSampler warnings:\\n\")\n";
	out += "        cat(paste0(\"  \", notes), sep = \"\\n\")\n";
	out += "    } else {\n";
	out += "        cat(\"No divergent transitions, none at the maximum tree depth; R-hat <= 1.01 and ESS >= 400.\\n\")\n";
	out += "    }\n";
	out += "    cat(\"\\n\")\n";
	if (any_notes)
	{
		out += "    if (length(m$notes) > 0) {\n";
		out += "        cat(\"Notes on Phonometrica's summaries:\\n\")\n";
		out += "        for (n in m$notes) cat(strwrap(n, width = 90, indent = 2, exdent = 4), sep = \"\\n\")\n";
		out += "        cat(\"\\n\")\n";
		out += "    }\n";
	}
	if (cmp)
	{
		out += "    shown <- data.frame(parameter = out$parameter, P.mean = .fmt(out$phon_mean), S.mean = .fmt(out$stan_mean),\n";
		out += "                        P.sd = .fmt(out$phon_sd), S.sd = .fmt(out$stan_sd), d = .dec(out$d), r = .dec(out$r),\n";
		out += "                        u = .dec(out$u), check.names = FALSE)\n";
		out += "    print(shown, row.names = FALSE, right = TRUE)\n";
		out += "    cat(\"\\n\")\n";
		out += "    shown <- data.frame(parameter = out$parameter, P.lower = .fmt(out$phon_lower), S.lower = .fmt(out$stan_lower),\n";
		out += "                        P.upper = .fmt(out$phon_upper), S.upper = .fmt(out$stan_upper),\n";
		out += "                        Rhat = sprintf(\"%.3f\", out$rhat), ESS.bulk = sprintf(\"%.0f\", out$ess_bulk),\n";
		out += "                        ESS.tail = sprintf(\"%.0f\", out$ess_tail), check.names = FALSE)\n";
		out += "    print(shown, row.names = FALSE, right = TRUE)\n";
		out += "    cat(\"\\nP: Phonometrica, S: Stan. lower and upper: the 2.5% and 97.5% quantiles.\\n\",\n";
		out += "        \"d = (mean_P - mean_S) / SD_S, r = SD_P / SD_S, u = MCSE(mean_S) / SD_S (the Monte Carlo\\n\",\n";
		out += "        \"error of Stan's mean, on the scale of d). A value of d that is not several times u is\\n\",\n";
		out += "        \"not distinguishable from Monte Carlo error.\\n\", sep = \"\")\n";
	}
	else
	{
		out += "    shown <- data.frame(parameter = out$parameter, mean = .fmt(out$mean), sd = .fmt(out$sd),\n";
		out += "                        lower = .fmt(out$lower), upper = .fmt(out$upper),\n";
		out += "                        Rhat = sprintf(\"%.3f\", out$rhat), ESS.bulk = sprintf(\"%.0f\", out$ess_bulk),\n";
		out += "                        ESS.tail = sprintf(\"%.0f\", out$ess_tail), check.names = FALSE)\n";
		out += "    print(shown, row.names = FALSE, right = TRUE)\n";
		out += "    cat(\"\\nStan's posterior: mean, SD, and lower and upper bounds of the 95% interval (the 2.5% and\\n\",\n";
		out += "        \"97.5% quantiles).\\n\", sep = \"\")\n";
	}
	out += "    out\n";
	out += "}\n";

	// ── Models ───────────────────────────────────────────────────────
	out += "\n.models <- list()\n";
	for (size_t k = 0; k < ex.plans.size(); k++)
	{
		const Plan &plan = ex.plans[k];
		const Model &m = *plan.model;
		const std::string idx = ex.ids[k].substr(1);
		const std::string df = "d" + idx;
		const std::string title = "Model " + idx;
		out += "\n\n" + rule(ex.labels[k] == title ? title : title + ": " + ex.labels[k]);
		out += "# Phonometrica formula: " + str(m.formula) + "\n";
		out += "# Family: " + str(m.family) + " (" + plan.fam->link + ")   Bayesian   n = " + fmt_int(m.nobs) + "\n";
		out += "# Stan program: stan/" + ex.ids[k] + "/model.stan; priors: stan/" + ex.ids[k] + "/priors.txt\n\n";
		out += "# The design of the model, rebuilt from data.csv for the design check.\n";
		out += ".design" + idx + " <- function() {\n";
		out += indent(make_rows_block(ex, k), 4);
		std::string offset = "NULL";
		for (auto &v : plan.vars)
			if (v.offset) offset = col_ref(df, v.name);
		// The response as the fit coded it: for a binary text response, 1 for the
		// second level (the levels of make_plan, reference first), 0 for the first.
		std::string y = col_ref(df, str(plan.formula.response));
		const VarDesc *resp = plan.var(str(plan.formula.response));
		if (resp && resp->levels.size() == 2)
		{
			out += "    # The response as Phonometrica coded it: 1 for " + r_string(resp->levels[1]) + ", 0 for " +
			       r_string(resp->levels[0]) + ".\n";
			y = "as.numeric(as.character(" + y + ") == " + r_string(resp->levels[1]) + ")";
		}
		// The fixed part of the formula: model.matrix() would read a random term
		// (1 | g) as an expression.
		Formula fixed_part = plan.r_formula;
		fixed_part.random.clear();
		const bool gam = m.has_smooth_terms();
		if (gam)
		{
			// mgcv builds the parametric columns and the smooths of the formula
			// that fit.R would fit (Export to R of the frequentist model).
			out += indent(make_ordered_by_block(plan, df), 4);
			std::string knots_arg;
			out += indent(make_knots_block(ex, k, df, knots_arg), 4);
			out += "    # mgcv builds the parametric columns, the basis functions of the smooths and their\n";
			out += "    # penalties, without fitting the model (fit = FALSE).\n";
			out += "    " + df + "$.y <- " + y + "\n";
			std::string rhs = str(fixed_part.to_r_string());
			rhs = rhs.substr(rhs.find(" ~ "));
			if (!knots_arg.empty()) knots_arg = ",\n                   knots = list(" + knots_arg + ")";
			out += "    G <- mgcv::gam(.y" + rhs + ",\n                   data = " + df + ", fit = FALSE" + knots_arg + ")\n";
			out += "    list(X = matrix(G$X, nrow(G$X), dimnames = list(NULL, G$term.names)), smooths = G$smooth,\n";
			out += "         y = " + df + "$.y, offset = " + offset + ")\n";
		}
		else out += "    list(X = model.matrix(" + str(fixed_part.to_r_string()) + ", " + df + "),\n";
		if (gam) { }
		else if (!m.has_random_effects())
		{
			out += "         y = " + y + ", offset = " + offset + ")\n";
		}
		else
		{
			// Each random term: its grouping columns (read as text by
			// .check_group) and, for a slope, its design column.
			out += "         y = " + y + ", offset = " + offset + ",\n";
			out += "         groups = list(\n";
			const intptr_t G = m.random_effects.size();
			for (intptr_t g = 0; g < G; g++)
			{
				const RandomTerm &rt = plan.formula.random[g];
				std::string cells;
				for (auto &c : split_group(rt.group, rt.is_synthetic_group))
					cells += (cells.empty() ? "" : ", ") + col_ref(df, c);
				std::string slope;
				if (!rt.intercept && rt.slopes.size() == 1)
				{
					for (intptr_t v = 0; v < rt.slopes[0].variables.size(); v++)
					{
						const VarDesc *d = plan.var(str(rt.slopes[0].variables[v]));
						slope += (v ? ":" : "") + (d ? d->rname : r_name(str(rt.slopes[0].variables[v])));
					}
				}
				out += "             list(label = " + r_string(str(rt.to_string())) + ", cells = list(" + cells + ")";
				if (m.random_effects[g].nterms >= 2)
				{
					// The design columns of the term and, when data.json has a T for a term
					// with numeric columns only, the variables of each column.
					std::string rhs = rt.intercept ? "1" : "0";
					for (auto &t : rt.slopes)
					{
						rhs += " + ";
						for (intptr_t v = 0; v < t.variables.size(); v++)
						{
							const VarDesc *d = plan.var(str(t.variables[v]));
							rhs += (v ? ":" : "") + (d ? d->rname : r_name(str(t.variables[v])));
						}
					}
					std::vector<std::string> keys, vars;
					std::string numeric;
					bool all_numeric = !re_centring(plan, g).T.empty();
					for (auto &c : plan.re_terms[(size_t) g])
					{
						keys.push_back(canon_key(c.r));
						if (rt.intercept && keys.size() == 1)
						{
							numeric = "character(0)";
							continue;
						}
						bool found = false;
						for (auto &t : rt.slopes)
						{
							std::vector<std::string> names;
							bool num = true;
							for (auto &v : t.variables)
							{
								const VarDesc *d = plan.var(str(v));
								num = num && d && d->numeric;
								names.push_back(str(v));
							}
							if (!num || join(names, ":") != c.phon) continue;
							found = true;
							numeric += (numeric.empty() ? "" : ", ") + r_char_vector(names, 0);
							for (auto &v : names)
								if (std::find(vars.begin(), vars.end(), v) == vars.end()) vars.push_back(v);
							break;
						}
						all_numeric = all_numeric && found;
					}
					out += ",\n                  Z = model.matrix(~ " + rhs + ", " + df + "),\n";
					out += "                  keys = " + r_char_vector(keys, 25);
					if (all_numeric)
						out += ",\n                  numeric = list(" + numeric + "),\n                  x = " + df + "[" +
						       r_char_vector(vars, 25) + "]";
					out += std::string(")") + (g + 1 < G ? ",\n" : "))\n");
					continue;
				}
				if (!slope.empty()) out += ",\n                  z = model.matrix(~ 0 + " + slope + ", " + df + ")[, 1]";
				out += std::string(")") + (g + 1 < G ? ",\n" : "))\n");
			}
		}
		out += "}\n";
		std::vector<std::string> keys, names;
		for (auto &c : plan.fixed)
		{
			keys.push_back(canon_key(c.r));
			names.push_back(c.phon);
		}
		out += ".models[[" + r_string(ex.ids[k]) + "]] <- list(id = " + r_string(ex.ids[k]) + ", label = " +
		       r_string(ex.labels[k]) + ", seed = .seed + " + idx + "L,\n";
		out += "    design = .design" + idx + ",\n";
		if (gam)
		{
			// The coefficients of the smooths: their labels in mgcv and in
			// Phonometrica ("s(x)" for "s(x).1", "s(x).2", ...), and their numbers.
			std::vector<std::string> r_labels, phon_labels, labels;
			std::string counts;
			for (size_t i = 0; i < plan.smooths.size(); i++)
			{
				const auto &sm = m.smooth_terms[(intptr_t) i];
				const std::string first = str(m.coef_names[sm.col_start]);
				r_labels.push_back(plan.smooths[i].r);
				phon_labels.push_back(first.substr(0, first.rfind('.')));
				labels.push_back(plan.smooths[i].phon);
				counts += (i ? ", " : "") + fmt_int(sm.col_count);
			}
			out += "    keys = c(" + r_char_vector(keys, 13) + ",\n";
			out += "             .canon(.basis_names(" + r_char_vector(r_labels, 33) + ", c(" + counts + ")))),\n";
			out += "    names = c(" + r_char_vector(names, 14) + ",\n";
			out += "              .basis_names(" + r_char_vector(phon_labels, 27) + ", c(" + counts + "))),\n";
			out += "    smooths = " + r_char_vector(labels, 14) + ",\n";
		}
		else
		{
			out += "    keys = " + r_char_vector(keys, 11) + ",\n";
			out += "    names = " + r_char_vector(names, 12) + ",\n";
		}
		out += "    not_run = " + (models[k]->design_not_run.empty() ? std::string("NULL") : r_string(models[k]->design_not_run));
		if (cmp && !models[k]->notes.empty())
		{
			out += ",\n    notes = c(";
			for (size_t i = 0; i < models[k]->notes.size(); i++)
				out += (i ? ",\n              " : "") + r_string(models[k]->notes[i]);
			out += ")";
		}
		if (!cmp)
		{
			// The parameters to summarise (with a comparison, bayesian_estimates.csv lists them).
			std::vector<std::string> params, vars;
			for (auto &e : models[k]->estimates)
			{
				params.push_back(e.parameter);
				vars.push_back(e.stan);
			}
			out += ",\n    params = " + r_char_vector(params, 13) + ",\n";
			out += "    stan = " + r_char_vector(vars, 11);
		}
		out += ")\n";
	}

	// ── Run ──────────────────────────────────────────────────────────
	out += "\n\n" + rule("Run");
	out += "# A model that fails is reported, and the next one still runs.\n";
	out += ".results <- list()\n";
	out += ".failed <- character(0)\n";
	out += "for (.m in .models) {\n";
	out += "    .r <- tryCatch(.run_model(.m), error = function(e) {\n";
	out += "        cat(\"\\n\", .m$label, \" failed: \", conditionMessage(e), \"\\n\", sep = \"\")\n";
	out += "        NULL\n";
	out += "    })\n";
	out += "    if (is.null(.r)) .failed <- c(.failed, .m$label) else .results[[.m$id]] <- .r\n";
	out += "}\n";
	const size_t after_run = out.size();
	if (cmp)
	{
		out += "cmp_bayes <- do.call(rbind, unname(.results))\n";
		out += "if (!is.null(cmp_bayes))\n";
		out += "    write.csv(cmp_bayes, \"bayesian_comparison.csv\", row.names = FALSE, fileEncoding = \"UTF-8\")\n\n";
		out += rule("Summary");
		out += "cat(\"\\n==== Summary: Phonometrica vs Stan ====\\n\\n\")\n";
		out += "print(do.call(rbind, lapply(.models, function(m) {\n";
		out += "    x <- if (is.null(cmp_bayes)) NULL else cmp_bayes[cmp_bayes$model == m$id, , drop = FALSE]\n";
		out += "    if (is.null(x) || nrow(x) == 0)\n";
		out += "        return(data.frame(model = m$label, design.check = \"\", divergences = NA, max.Rhat = NA,\n";
		out += "                          min.ESS = NA, max.abs.d = NA, status = \"failed\"))\n";
		out += "    data.frame(model = m$label, design.check = x$design_check[1], divergences = x$divergences[1],\n";
		out += "               max.Rhat = round(max(x$rhat), 3), min.ESS = round(min(x$ess_bulk, x$ess_tail)),\n";
		out += std::string("               max.abs.d = signif(max(abs(x$d)") + (any_missing ? ", na.rm = TRUE" : "") +
		       "), 3), status = \"sampled\")\n";
		out += "})), row.names = FALSE)\n";
		out += "cat(\"\\nThe data frame `cmp_bayes` holds every comparison; bayesian_comparison.csv has the same\\n\",\n";
		out += "    \"columns, with the Monte Carlo standard errors of Stan's summaries.\\n\", sep = \"\")\n";
	}
	else
	{
		out += "stan_summary <- do.call(rbind, unname(.results))\n\n";
		out += rule("Summary");
		out += "cat(\"\\n==== Summary ====\\n\\n\")\n";
		out += "print(do.call(rbind, lapply(.models, function(m) {\n";
		out += "    x <- if (is.null(stan_summary)) NULL else stan_summary[stan_summary$model == m$id, , drop = FALSE]\n";
		out += "    if (is.null(x) || nrow(x) == 0)\n";
		out += "        return(data.frame(model = m$label, design.check = \"\", divergences = NA, max.Rhat = NA,\n";
		out += "                          min.ESS = NA, status = \"failed\"))\n";
		out += "    data.frame(model = m$label, design.check = x$design_check[1], divergences = x$divergences[1],\n";
		out += "               max.Rhat = round(max(x$rhat), 3), min.ESS = round(min(x$ess_bulk, x$ess_tail)),\n";
		out += "               status = \"sampled\")\n";
		out += "})), row.names = FALSE)\n";
		out += "cat(\"\\nThe data frame `stan_summary` holds Stan's posterior summaries of every model.\\n\")\n";
	}
	if (!ex.skipped.empty())
	{
		out += "cat(\"\\nNot exported:\\n\")\n";
		for (auto &s : ex.skipped)
			out += "cat(" + r_string("  " + s.first + ": " + one_line(s.second) + "\n") + ")\n";
	}

	out += "\n" + rule("Session");
	out += "print(sessionInfo())\n";
	// With PHON_STAN_CHECK_ONLY=1, a line that states the outcome replaces the comparison and
	// the summary.
	const std::string after_sampling = out.substr(after_run);
	out.resize(after_run);
	out += "if (.check_only) {\n";
	out += "    cat(sprintf(paste0(\"\\nChecks only (PHON_STAN_CHECK_ONLY=1): %d of %d model(s) without a failed check. \",\n";
	out += "                       \"No program was compiled and no model was sampled.\\n\"), length(.results), length(.models)))\n";
	out += "} else {\n";
	out += indent(after_sampling, 4);
	out += "}\n";
	out += "if (length(.failed) > 0) {\n";
	out += "    msg <- paste0(\"These models failed: \", paste(.failed, collapse = \", \"), \".\")\n";
	out += "    if (interactive()) warning(msg, call. = FALSE) else {\n";
	out += "        message(msg)\n";
	out += "        quit(save = \"no\", status = 1)\n";
	out += "    }\n";
	out += "}\n";
	return out;
}


// =====================================================================
// README.txt
// =====================================================================

std::string stan_readme_files(bool comparison)
{
	std::string out;
	if (comparison)
		out += "  fit_bayes.R                 refits the Bayesian models with Stan and compares them\n";
	else
		out += "  fit_bayes.R                 refits the Bayesian models with Stan\n";
	out += "  stan/m<k>/model.stan        the Stan program of Bayesian model k\n";
	out += "  stan/m<k>/data.json         its data and the values of its priors (CmdStan's format)\n";
	out += "  stan/m<k>/priors.txt        its priors, one per line\n";
	if (comparison)
		out += "  bayesian_estimates.csv      Phonometrica's posterior summaries, read by fit_bayes.R\n";
	return out;
}

// `text` wrapped at 88 columns (the width of the README), ending with a newline.
static std::string wrap_text(const std::string &text)
{
	std::string out, line, word;
	auto flush_word = [&]() {
		if (word.empty()) return;
		if (!line.empty() && line.size() + 1 + word.size() > 88)
		{
			out += line + "\n";
			line.clear();
		}
		line += (line.empty() ? "" : " ") + word;
		word.clear();
	};
	for (char c : text)
	{
		if (c == ' ') flush_word();
		else word += c;
	}
	flush_word();
	if (!line.empty()) out += line + "\n";
	return out;
}

std::string stan_readme_section(const Export &ex, bool comparison)
{
	// The families of the Bayesian models, and their fits that store a normal
	// approximation (see make_stan_model).
	bool approximate = false, mode_mean = false, normal_glm = false, fallback = false, dispersion = false;
	bool mixed = false, mixed_dispersion = false, mixed_fb = false, multi = false, many = false;
	bool gam = false, gam_dispersion = false, gam_tensor = false, gam_fs = false, knots = false;
	for (size_t k = 0; k < ex.plans.size(); k++)
	{
		if (!ex.is_bayesian(k)) continue;
		const Model &m = *ex.plans[k].model;
		const Fam f = family_of(m);
		if (m.has_random_effects())
		{
			// Mixed models have a paragraph of their own.
			mixed = true;
			mixed_dispersion = mixed_dispersion || f == Fam::NegBin || f == Fam::Beta || f == Fam::Student;
			mixed_fb = mixed_fb || mixed_fallback(m) || mixed_mode_alone(m);
			multi = multi || has_multi_terms(m);
			many = many || re_param_count(m) >= uncompared_random_params(m.family);
			continue;
		}
		if (m.has_smooth_terms())
		{
			// So do models with smooth terms.
			gam = true;
			gam_dispersion = gam_dispersion || f == Fam::NegBin || f == Fam::Beta || f == Fam::Student;
			for (auto &sm : m.smooth_terms) gam_tensor = gam_tensor || sm.is_tensor();
			for (auto &sm : m.smooth_terms) gam_fs = gam_fs || sm.is_factor_smooth();
			knots = knots || !ex.plans[k].tp_knots.empty();
			continue;
		}
		approximate = approximate || f != Fam::Gaussian;
		mode_mean = mode_mean || f == Fam::Binomial || f == Fam::Poisson;
		normal_glm = normal_glm || ((f == Fam::Binomial || f == Fam::Poisson) && normal_bounds(m));
		fallback = fallback || hyper_fallback(m);
		dispersion = dispersion || f == Fam::NegBin || f == Fam::Beta || f == Fam::Student;
	}
	std::string out;
	out += "Bayesian models\n---------------\n\n";
	out += "fit_bayes.R refits each Bayesian model with Stan (the No-U-Turn sampler), from the\n";
	if (comparison)
		out += "program, data and priors in stan/m<k>/, and compares the two posteriors. Open it in\n";
	else
		out += "program, data and priors in stan/m<k>/. Open it in\n";
	out += "RStudio and use \"Source\", or run from a terminal in this folder:\n\n";
	out += "    Rscript fit_bayes.R\n\n";
	out += "The script must run with this folder as its working directory, and it does not need\n";
	out += "fit.R. It needs the R packages rstan (2.32 or later), posterior and jsonlite\n";
	out += "(install.packages(c(\"rstan\", \"posterior\", \"jsonlite\"))) and a C++ compiler, since\n";
	out += "Stan compiles each program before sampling. Compiling a program needs several GB of\n";
	out += "memory: 4 to 5 GB with R's default compiler flags for a program with random slopes. The\n";
	out += "script installs nothing.\n\n";
	if (gam)
		out += wrap_text("The checks of the models with smooth terms (step 1 below) also use the package mgcv, which is "
		                 "installed with R. Without it, they are reported as \"not run\" and the models are sampled "
		                 "all the same. Compiling the program of such a model takes up to 5 GB of memory with R's "
		                 "default compiler flags.") + "\n";
	out += "Compilation takes about a minute, and sampling from a few seconds to hours, depending\n";
	out += "on the model and the number of rows: Stan is much slower than Phonometrica on the same\n";
	out += "model. The script runs 4 chains of 2,000 warmup and 2,000 sampling iterations, with\n";
	out += std::string("adapt_delta = ") + (gam ? "0.99" : "0.95") + ". These settings are at the top of fit_bayes.R, and the environment\n";
	out += "variables PHON_STAN_CHAINS, PHON_STAN_WARMUP, PHON_STAN_ITER, PHON_STAN_ADAPT_DELTA,\n";
	out += "PHON_STAN_CORES and PHON_STAN_SEED override them.\n\n";
	out += "Two more variables help when the script runs several times. With PHON_STAN_CHECK_ONLY=1,\n";
	out += "it stops after the checks that need no compilation: the syntax of the program and step 1\n";
	out += "below. This takes seconds and does not need posterior. PHON_STAN_CACHE=<folder> keeps the\n";
	out += "compiled programs in that folder and reuses them as long as their text does not change.\n\n";
	out += "For each model, the script:\n\n";
	out += "  1. rebuilds the design matrix from data.csv with model.matrix() and compares it,\n";
	out += "     with the response and the offset, to the data given to Stan. The outcome is\n";
	out += "     \"passed\", \"failed\" (the model is then not sampled) or \"not run\", with the reason;\n";
	if (mixed)
	{
		out += "     for a model with random effects, it also rebuilds the groups of each random term\n";
		out += "     from the text of its grouping columns (a nested group from its columns together)\n";
		out += "     and checks that they divide the observations as the level indices given to Stan\n";
		if (multi)
		{
			out += "     do, with the same number of levels and the same design columns, rebuilt with\n";
			out += "     model.matrix() for a term with several of them;\n";
		}
		else
		{
			out += "     do, with the same number of levels and the same design column;\n";
		}
	}
	if (gam)
	{
		out += "     for a model with smooth terms, it rebuilds the columns of the smooths with mgcv,\n";
		out += "     then makes a second check, of the penalty matrices of the smooths (S_k) and of\n";
		out += "     their reference standard deviations (c_k), with the same outcomes;\n";
	}
	out += "  2. samples the posterior and reports the divergent transitions, the transitions that\n";
	out += "     reached the maximum tree depth, R-hat and the bulk and tail effective sample sizes;\n";
	if (comparison)
	{
		out += "  3. prints the posterior means, standard deviations and 95% intervals of both programs\n";
		out += "     side by side, and writes them to bayesian_comparison.csv.\n\n";
		out += "A model that fails is reported and the script goes on with the next one.\n\n";
		out += "In the table, d = (mean_P - mean_S) / SD_S is the difference between the posterior means\n";
		out += "in units of Stan's posterior SD, r = SD_P / SD_S the ratio of the posterior SDs, and\n";
		out += "u = MCSE(mean_S) / SD_S the Monte Carlo error of Stan's mean on the scale of d. A\n";
		out += "difference d that is not several times u cannot be told apart from Monte Carlo error.\n";
		out += "The intervals are the 2.5% and 97.5% quantiles of each posterior. There is no pass or\n";
		out += "fail verdict: the table measures the accuracy of Phonometrica's approximation of the\n";
		out += "posterior on this model and these data. For a Gaussian model without random effects or\n";
		out += "smooth terms, Phonometrica computes the posterior exactly (sigma is integrated by\n";
		out += "quadrature), so the two programs should agree within Monte Carlo error. Agreement shows\n";
		out += "that the two programs compute the same posterior, not that the model suits the research\n";
		out += "question. Divergent transitions or a large R-hat make Stan's summaries unreliable.\n\n";
		if (approximate)
		{
			std::string par = "For the binomial, Poisson, negative binomial, beta and Student t families, Phonometrica "
			                  "approximates the posterior, so that d and r combine the error of the approximation with "
			                  "Monte Carlo error.";
			if (mode_mean)
				par += " For a binomial or Poisson model, Phonometrica's posterior mean of a coefficient is the "
				       "posterior mode plus a correction for the skewness of the posterior, not an exact posterior "
				       "mean.";
			if (dispersion)
				par += " When the data hardly constrain a dispersion parameter (theta of the negative binomial, phi "
				       "of the beta family, sigma and nu of the Student t), its posterior can have a heavy right tail: "
				       "its SD is then poorly estimated from a few thousand draws, and so is the Monte Carlo error of "
				       "that SD. For such a parameter, compare the bounds of the interval, or raise the number of "
				       "iterations (PHON_STAN_ITER).";
			if (normal_glm)
				par += " For some binomial or Poisson models of this export, Phonometrica's bounds are the mean plus or "
				       "minus 1.96 SD of a normal approximation at the posterior mode, not quantiles of the posterior "
				       "(a model with many rows, or a fit whose posterior mode was not found).";
			if (fallback)
				par += " For some negative binomial, beta or Student t models of this export, Phonometrica's "
				       "integration over the dispersion parameters failed, and the fit fell back to a normal "
				       "approximation at the posterior mode: their bounds are the mean plus or minus 1.96 SD, not "
				       "quantiles of the posterior, and the summaries of the dispersion parameters are missing (NA in "
				       "the table).";
			if (normal_glm || fallback) par += " fit_bayes.R prints a note above the table of each such model.";
			out += wrap_text(par) + "\n";
		}
		if (mixed)
		{
			std::string par = "For a model with random effects, Phonometrica approximates the posterior in every family, "
			                  "the Gaussian family included: it integrates numerically, on a grid of points, over the "
			                  "standard deviations of the random terms and the dispersion parameters of the family; given "
			                  "these, it integrates over the coefficients and the random effects exactly for a Gaussian "
			                  "model, and by the Laplace approximation otherwise. d and r then combine the error of the "
			                  "approximation with Monte Carlo error. The table compares the coefficients, the standard "
			                  "deviations of the random terms and the dispersion parameters, not the random effects of "
			                  "the individual levels. When the data hardly constrain the standard deviation of a random "
			                  "term (few levels, or a variance near zero)";
			par += mixed_dispersion ? " or a dispersion parameter" : "";
			par += ", its posterior can have a heavy right tail: its SD is then poorly estimated from a few thousand "
			       "draws, and so is the Monte Carlo error of that SD. For such a parameter, compare the bounds of the "
			       "interval, or raise the number of iterations (PHON_STAN_ITER).";
			if (mixed_fb)
				par += " For some mixed models of this export, Phonometrica's integration over the standard deviations "
				       "did not run or kept their posterior mode alone, so that its summaries come from a normal "
				       "approximation at the mode: fit_bayes.R prints a note above the table of each such model.";
			if (multi)
				par += " For a random term with several columns, the integration also covers the correlations of its "
				       "effects, which the table compares too: cor(a,b|g) is the correlation, between the levels of g, of "
				       "the effects of a and b. With few levels, the posterior of a correlation stays close to its prior "
				       "and spreads over most of the range from -1 to 1: compare its bounds, not its mean alone.";
			if (many)
				par += " Phonometrica's results for models with many variance and correlation parameters in their random terms ("
				       + fmt_int(uncompared_random_params("gaussian")) + " or more for a Gaussian response, "
				       + fmt_int(uncompared_random_params("binomial")) + " for a binary response, "
				       + fmt_int(uncompared_random_params("poisson")) + " for Poisson counts, "
				       + fmt_int(uncompared_random_params("student")) + " for the other families) have not been compared with "
				       "a sampler: for such a model, rely on Stan's summaries where the two programs differ.";
			out += wrap_text(par) + "\n";
		}
		if (gam)
		{
			std::string par = "For a model with smooth terms, Phonometrica approximates the posterior in every family: it "
			                  "integrates numerically over the standard deviations of the smooths and the dispersion "
			                  "parameters of the family; given these, it integrates over the coefficients exactly for a "
			                  "Gaussian model, and by the Laplace approximation corrected by importance sampling "
			                  "otherwise. The table compares every coefficient, those of the basis functions of the smooths "
			                  "included (s(x).1, s(x).2, ...), and the standard deviation of each smooth. When the data "
			                  "hardly constrain the standard deviation of a smooth (a curve close to a straight line, few "
			                  "observations)";
			par += gam_dispersion ? " or a dispersion parameter" : "";
			par += ", its posterior can have a heavy right tail: its SD is then poorly estimated from a few thousand draws, "
			       "and so is the Monte Carlo error of that SD. For such a parameter, compare the bounds of the interval, or "
			       "raise the number of iterations (PHON_STAN_ITER).";
			out += wrap_text(par) + "\n";
		}
	}
	else
	{
		out += "  3. prints Stan's posterior means, standard deviations and 95% intervals (the 2.5% and\n";
		out += "     97.5% quantiles), with R-hat and the effective sample sizes.\n\n";
		out += "A model that fails is reported and the script goes on with the next one.\n\n";
		out += "This export was written without the comparison with Phonometrica's estimates. Divergent\n";
		out += "transitions or a large R-hat make Stan's summaries unreliable.\n\n";
	}
	if (multi)
	{
		out += wrap_text("In a random term with several columns, such as (1 + x | g), the random intercept is the effect of "
		                 "a level of g at x = 0, which may lie far from the data. Phonometrica's default priors of the "
		                 "standard deviations and of the correlations of the term are therefore on the covariance of the "
		                 "effects at the means of the numeric predictors, not on that of the effects as written. The "
		                 "matrix T_k of data.json relates the two: the effects at the means are T_k times the effects of "
		                 "the columns, so that their covariance is D_c = T_k * D * T_k', where D is the covariance of the "
		                 "effects as written. T_k has ones on its diagonal, and its other entries are zeros or means "
		                 "of predictors (products of means for an interaction): for (1 + x | g), the only entry off "
		                 "the diagonal that is not zero is the mean of x. Stan samples the standard deviations and "
		                 "the correlations of D_c, and the program computes from them those of D, which are the ones that " +
		                 std::string(comparison ? "Phonometrica reports and the table compares." : "fit_bayes.R prints.") +
		                 " When the prior of the standard deviations or that of the correlations was set by the user, the "
		                 "priors are on D itself. Stan samples D_c in this case too, since the standard deviations and the "
		                 "correlations of D are hard to sample when a predictor is far from zero, and the program adds the "
		                 "Jacobian of this change of variables, so that the priors and the posterior are the same. T_k is "
		                 "absent when the term has nothing to center (the effects of a factor alone, for instance): the "
		                 "priors are then on D, which Stan samples directly. priors.txt says which case applies to each term. "
		                 "fit_bayes.R checks T_k against the means of the predictors in data.csv when the term has "
		                 "numeric columns only; otherwise it prints that T_k was taken from the fit and not rebuilt.") + "\n";
		out += wrap_text("fit_bayes.R starts the standard deviations of such terms near the scale of their priors (one "
		                 "over the rate of an exponential prior). Do the same when you run the program with CmdStan: "
		                 "from Stan's default starting values, a chain can get stuck when a predictor is in small "
		                 "units.") + "\n";
	}
	if (gam)
	{
		std::string par = "In a model with smooth terms, the coefficients of smooth k have a normal prior with mean 0. Its "
		                  "precision matrix is (c_k / tau_k)^2 * S_k, where S_k is the penalty matrix of the smooth, tau_k its "
		                  "standard deviation, sd(s(x)) in the table, and c_k the reference standard deviation of the "
		                  "penalty: the typical standard deviation, over the observations, of a smooth whose precision "
		                  "matrix is S_k. This factor puts tau_k on the scale of the linear predictor. The prior is flat "
		                  "along the functions that the penalty leaves free (a straight line, for a cubic regression "
		                  "spline).";
		if (gam_tensor)
			par += " A tensor product smooth has one penalty matrix S_k_m, one c_k[m] and one tau_k[m] per variable, and "
			       "the precision matrix of its prior is the sum of the (c_k[m] / tau_k[m])^2 * S_k_m.";
		par += " A random-effect smooth s(g, bs=re) has independent effects with the standard deviation tau_k, without a "
		       "penalty matrix in data.json.";
		out += wrap_text(par) + "\n";
		if (gam_fs)
		{
			par = "A random smooth s(x, g, bs=fs) has a curve of x for each level of g, and several standard deviations, "
			      "sd(s(x|g))[1], sd(s(x|g))[2], ... On the thin plate basis (the default, m = 1), the first is that of the "
			      "shape of the curves and the second that of their heights (random intercepts). On the cubic basis (xt=cr), "
			      "the first is that of the wiggly part of the curves, and the second and the third are those of two "
			      "straight lines, which make up the heights and the slopes. Each penalty matrix is diagonal and acts on "
			      "coefficients of its own, so that data.json only has the penalty of each coefficient (pen_k) and its "
			      "entry in the diagonal of this penalty (S_diag_k): the coefficients have independent normal priors with "
			      "mean 0 and standard deviation tau_k[m] / (c_k[m] * sqrt(S_diag_k[j])), where m is the penalty of "
			      "coefficient j. No direction has a flat prior. The sign of a basis function is arbitrary, and so is the "
			      "pair of orthogonal straight lines of the cubic basis: fit_bayes.R puts the functions of mgcv in the "
			      "form of those of data.json before it compares the columns.";
			if (knots)
				par += " When x has more than 2,000 distinct values, the thin plate basis is built on 2,000 of them. "
				       "Phonometrica chooses them by rank, and fit_bayes.R passes them (knots_*.txt) to mgcv, which would "
				       "draw them at random.";
			out += wrap_text(par) + "\n";
		}
	}
	out += "model.stan states the model in full, with one comment per prior. data.json is in the\n";
	out += "format of CmdStan, so the model also runs with CmdStan or cmdstanr. data.csv and\n";
	out += "data.json may identify speakers.\n\n";
	return out;
}


// =====================================================================
// Files on disk
// =====================================================================

void write_stan_files(const String &dest_dir, const std::vector<std::string> &ids,
                      const std::vector<const StanModel *> &models, Array<String> &files)
{
	const std::string_view dir(dest_dir.data(), dest_dir.size());
	const String stan_dir = filesystem::join(dir, "stan");
	static const char *names[] = {"model.stan", "data.json", "priors.txt"};

	// Folders stan/m<k>/ of an earlier export that this one does not write: their
	// files are removed, and the folder too if nothing else is left in it.
	if (filesystem::is_directory(stan_dir))
	{
		std::set<std::string> current(ids.begin(), ids.end());
		for (auto &entry : filesystem::list_directory(stan_dir))
		{
			std::string e = str(entry);
			bool model_dir = e.size() > 1 && e[0] == 'm' &&
			                 std::all_of(e.begin() + 1, e.end(), [](char c) { return c >= '0' && c <= '9'; });
			if (!model_dir || current.count(e)) continue;
			String sub = filesystem::join(std::string_view(stan_dir.data(), stan_dir.size()), e);
			if (!filesystem::is_directory(sub)) continue;
			for (auto *name : names)
			{
				String f = filesystem::join(std::string_view(sub.data(), sub.size()), name);
				if (filesystem::exists(f) && !filesystem::is_directory(f)) filesystem::remove_file(f);
			}
			if (filesystem::list_directory(sub, true).empty()) filesystem::remove_directory(sub, false);
		}
		if (ids.empty() && filesystem::list_directory(stan_dir, true).empty())
			filesystem::remove_directory(stan_dir, false);
	}
	if (ids.empty()) return;

	make_directories(stan_dir);
	for (size_t k = 0; k < ids.size(); k++)
	{
		String sub = filesystem::join(std::string_view(stan_dir.data(), stan_dir.size()), ids[k]);
		make_directories(sub);
		const std::string *content[] = {&models[k]->program, &models[k]->data_json, &models[k]->priors_txt};
		for (int f = 0; f < 3; f++)
		{
			String path = filesystem::join(std::string_view(sub.data(), sub.size()), names[f]);
			write_file(path, *content[f]);
			files.append(path);
		}
	}
}

} // namespace export_detail

} // namespace phonometrica::stats
