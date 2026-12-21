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
 * Labels, formulas and coefficient names appear in the Stan program inside comments only, on one line each.          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>

#include <phon/analysis/export_stan.hpp>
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

// "PC prior, P(sigma > 250) = 0.05, i.e. exponential(rate = 0.01198)"
std::string sigma_prior_text(const VariancePrior &p)
{
	switch (p.type)
	{
		case VariancePriorType::PC:
		{
			PCPrior pc;
			pc.u = p.param1;
			pc.alpha = p.param2;
			return "PC prior with P(sigma > " + fmt_round(p.param1) + ") = " + fmt_round(p.param2) +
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
	return (f == Fam::NegBin || f == Fam::Beta || f == Fam::Student) && m.posterior.kind == "gaussian";
}

// The stored bounds of the coefficients are mean ± z SD of a normal
// approximation (and the median the mean), not quantiles of the posterior: a
// fallback fit, or a binomial or Poisson fit without its weighted draws (many
// rows, or legacy_adjust). Detected from the stored numbers for the latter:
// quantiles of draws are never exactly symmetric.
bool normal_bounds(const Model &m)
{
	if (hyper_fallback(m)) return true;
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
};

Spec read_spec(const Plan &plan)
{
	const Model &m = *plan.model;
	Spec s;
	s.fam = family_of(m);
	s.n = m.nobs;
	s.p = m.nfixed;
	for (intptr_t j = 0; j < s.p; j++) s.names.push_back(str(m.coef_names[j]));
	Eigen::Map<const Matrix<double>> X(m.X.data(), s.n, s.p);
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


// ── model.stan ───────────────────────────────────────────────────────

std::string make_program(const Plan &plan, const Spec &s, const std::string &id, const std::string &label)
{
	const Model &m = *plan.model;
	const Fam f = s.fam;
	const bool gauss = f == Fam::Gaussian;
	std::string out;
	out += "// Generated by Phonometrica " + phon_version() + " on " + today() + "\n";
	out += "// " + comment_text(label) + " (" + id + ")\n";
	out += "// Formula: " + comment_text(str(m.formula)) + "\n";
	out += "// Family: " + str(m.family) + ", " + std::string(plan.fam->link) + " link; no random effects, no smooth terms\n";
	out += "//\n";
	out += "// The model as Phonometrica fitted it. Every number is in data.json (CmdStan's format), and\n";
	out += "// priors.txt lists the priors. The coefficients beta are those of Phonometrica's table, in\n";
	out += "// the same order. They are sampled as the coefficients theta of the orthogonalized design Q\n";
	out += "// of the thin QR decomposition X = Q * R (scaled by sqrt(N)), with beta = R^-1 * theta and\n";
	out += "// X * beta = Q * theta. This linear map has a constant Jacobian: it makes sampling easier and\n";
	out += "// changes neither the model nor its priors.\n";
	out += "\n";

	out += "data {\n";
	out += "  int<lower=1> N;                   // observations\n";
	out += "  int<lower=1> K;                   // coefficients\n";
	out += "  matrix[N, K] X;                   // design, columns in the order of the coefficient table\n";
	switch (f)
	{
		case Fam::Binomial: out += decl("array[N] int<lower=0, upper=1> y;", "response, coded 0 or 1"); break;
		case Fam::Poisson:
		case Fam::NegBin: out += decl("array[N] int<lower=0> y;", "response (counts)"); break;
		case Fam::Beta: out += decl("vector<lower=0, upper=1>[N] y;", "response, strictly between 0 and 1"); break;
		default: out += "  vector[N] y;                      // response\n"; break;
	}
	out += "  vector[N] eta_offset;             // offset of the linear predictor, zeros without one\n";
	out += "  matrix[K, K] C;                   // the priors are on the rows of C * beta (det C = 1)\n";
	out += "  vector[K] prior_mean;\n";
	out += "  vector<lower=0>[K] prior_sd;\n";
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
	out += "}\n";
	out += "transformed data {\n";
	out += "  matrix[N, K] Q = qr_thin_Q(X) * sqrt(N);\n";
	out += "  matrix[K, K] R_inv = inverse(qr_thin_R(X) / sqrt(N));\n";
	out += "}\n";
	out += "parameters {\n";
	out += "  vector[K] theta;                  // coefficients of the orthogonalized design Q\n";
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
	out += "}\n";
	out += "transformed parameters {\n";
	out += "  vector[K] beta = R_inv * theta;   // coefficients of X, as in Phonometrica's table\n";
	out += "}\n";
	out += "model {\n";
	out += "  // Coefficients: independent normal priors on the rows of C * beta (det C = 1, no Jacobian).\n";
	for (intptr_t j = 0; j < s.p; j++)
		out += "  //   " + comment_text(prior_quantity(s, j)) + " ~ normal(" + fmt_round(s.prior_mean[(size_t) j]) +
		       ", " + fmt_round(s.prior_sd[(size_t) j]) + "), " + s.prior_source[(size_t) j] + "\n";
	out += "  target += normal_lpdf(C * beta | prior_mean, prior_sd);\n";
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
	j.matrix("X", s.n, s.p, [&](intptr_t i, intptr_t k) { return s.X(i, k); });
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
	for (intptr_t j = 0; j < s.p; j++)
		out += prior_quantity(s, j) + " ~ normal(mean = " + fmt_round(s.prior_mean[(size_t) j]) + ", sd = " +
		       fmt_round(s.prior_sd[(size_t) j]) + "); " + s.prior_source[(size_t) j] + "\n";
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
	// The structures covered so far (dev/PLAN-bayesian-stan-export.md, step 2).
	std::string missing;
	if (family_of(m) == Fam::Other) missing = "the " + str(m.family) + " family";
	else if (m.has_random_effects()) missing = "random effects";
	else if (m.has_smooth_terms()) missing = "smooth terms";
	if (!missing.empty())
		return String(("Bayesian models with " + missing + " cannot be exported to Stan yet: the export covers "
		               "models without random effects or smooth terms for now.").c_str());

	const intptr_t n = m.nobs, p = m.nfixed;
	if (!m.priors.resolved)
		return "This Bayesian model was saved by an older version of Phonometrica that did not record the priors "
		       "of its fit. Refit it to export it.";
	if (p <= 0 || m.coef_names.size() != p || m.X.empty() || m.X.ndim() != 2 || m.X.nrow() != n ||
	    m.X.ncol() != p || m.y.size() != n || (!m.offset.empty() && m.offset.size() != n))
		return "This Bayesian model was saved without its design matrix. Refit it to export it.";
	if (n <= p)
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
		Eigen::ColPivHouseholderQR<Eigen::MatrixXd> qr(s.X);
		if (qr.rank() < s.p)
			fail("The design of this model does not have full column rank (rank " + fmt_int(qr.rank()) + " for " +
			     fmt_int(s.p) + " coefficients), so it cannot be written for Stan. Refit the model, then export it again.");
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
	for (auto &e : sm.estimates)
		if (!std::isfinite(e.mean) || !std::isfinite(e.sd) || !std::isfinite(e.lower) || !std::isfinite(e.upper))
			fail("The posterior summary of '" + e.parameter + "' is not finite. Refit the model, then export it again.");
	// The dispersion parameters, in the order of hyper_names. Gaussian fits
	// store every summary of sigma (the export refuses them otherwise, since
	// their posterior is exact); for the other families a summary that is
	// missing or not finite is left empty.
	bool hyper_missing = false;
	for (auto &[phon, var] : family_hyper(s.fam))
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
		if (!finite && s.fam == Fam::Gaussian)
			fail("The posterior summary of '" + e.parameter + "' is not finite. Refit the model, then export it again.");
		hyper_missing = hyper_missing || !finite;
		sm.estimates.push_back(e);
	}

	// Notes on Phonometrica's summaries (fit_bayes.R prints them above the
	// comparison; see the header of this file for the facts).
	if (s.fam != Fam::Gaussian)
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
	bool any_notes = false, any_missing = false;
	for (auto *sm : models)
	{
		any_notes = any_notes || !sm->notes.empty();
		for (auto &e : sm->estimates) any_missing = any_missing || !std::isfinite(e.mean);
	}
	any_notes = any_notes && cmp;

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
	out += ".adapt_delta <- .setting(\"adapt_delta\", 0.95)\n";
	out += ".cores       <- .setting(\"cores\", as.integer(max(1L, min(.chains, parallel::detectCores(), na.rm = TRUE))))\n";
	out += ".seed        <- .setting(\"seed\", 20261221L)   # model k is sampled with seed .seed + k\n\n";

	out += ".stop_script <- function(msg) {\n";
	out += "    if (interactive()) stop(msg, call. = FALSE)\n";
	out += "    message(msg)\n";
	out += "    quit(save = \"no\", status = 1)\n";
	out += "}\n";
	out += ".need <- c(\"rstan\", \"posterior\", \"jsonlite\")\n";
	out += ".missing <- .need[!vapply(.need, requireNamespace, logical(1), quietly = TRUE)]\n";
	out += "if (length(.missing) > 0)\n";
	out += "    .stop_script(paste0(\"fit_bayes.R needs the R packages rstan, posterior and jsonlite. Missing: \",\n";
	out += "                        paste(.missing, collapse = \", \"), \". Install them with\\n    install.packages(c(\",\n";
	out += "                        paste0(\"\\\"\", .missing, \"\\\"\", collapse = \", \"),\n";
	out += "                        \"))\\nand run the script again. rstan also needs a C++ compiler.\"))\n";
	out += "if (packageVersion(\"rstan\") < \"2.32\")\n";
	out += "    warning(\"This script was generated for rstan >= 2.32.\")\n";
	out += "# Treatment contrasts, as in Phonometrica, whatever your .Rprofile says.\n";
	out += "options(contrasts = c(\"contr.treatment\", \"contr.poly\"))\n";

	// ── Data ─────────────────────────────────────────────────────────
	out += make_data_section(ex);

	// ── Helpers ──────────────────────────────────────────────────────
	out += "\n" + rule("Helpers");
	if (cmp)
	{
		out += "# Phonometrica's posterior summaries, compared with Stan's after each model.\n";
		out += ".ref <- read.csv(\"bayesian_estimates.csv\", check.names = FALSE, fileEncoding = \"UTF-8\",\n";
		out += "                 colClasses = c(rep(\"character\", 3), rep(\"numeric\", 5)))\n\n";
	}
	if (!cmp)
	{
		out += "# Each value with 4 significant digits in fixed notation, so that the values of a column\n";
		out += "# are written alike whatever their magnitudes.\n";
		out += ".fmt <- function(x, digits = 4L) {\n";
		out += "    out <- sub(\"\\\\.$\", \"\", formatC(signif(x, digits), digits = digits, format = \"fg\", flag = \"#\"))\n";
		out += "    out[is.na(x)] <- \"NA\"\n";
		out += "    trimws(out)\n";
		out += "}\n\n";
	}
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
	out += "    c(\"passed\", sprintf(\"%d rows and %d columns; design, response and offset equal to data.json\",\n";
	out += "                        sdat$N, ncol(X)))\n";
	out += "}\n\n";
	out += "# Models that differ only in their comments share one compilation.\n";
	out += ".compiled <- list(keys = character(0), models = list())\n";
	out += ".compile <- function(file, name) {\n";
	out += "    code <- paste(readLines(file, encoding = \"UTF-8\", warn = FALSE), collapse = \"\\n\")\n";
	out += "    key <- gsub(\"//[^\\n]*\", \"\", code)\n";
	out += "    i <- match(key, .compiled$keys)\n";
	out += "    if (!is.na(i)) return(.compiled$models[[i]])\n";
	out += "    cat(\"Compiling the Stan program (this takes a minute or so)...\\n\")\n";
	out += "    sm <- rstan::stan_model(model_code = code, model_name = name)\n";
	out += "    .compiled$keys <<- c(.compiled$keys, key)\n";
	out += "    .compiled$models[[length(.compiled$keys)]] <<- sm\n";
	out += "    sm\n";
	out += "}\n\n";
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
	out += "    chk <- if (!is.null(m$not_run)) c(\"not run\", m$not_run) else .check_design(m$design, sdat, m$keys, m$names)\n";
	out += "    cat(\"Design check: \", chk[1], \" (\", chk[2], \")\\n\", sep = \"\")\n";
	out += "    if (chk[1] == \"failed\") stop(\"the design check failed, so the model was not sampled\")\n\n";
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
	out += "                        refresh = 0),\n";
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
		out += "                   design_check = chk[1], divergences = ndiv, max_treedepth = ntree,\n";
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
		out += "    shown <- data.frame(parameter = out$parameter, P.mean = out$phon_mean, S.mean = out$stan_mean,\n";
		out += "                        P.sd = out$phon_sd, S.sd = out$stan_sd, d = out$d, r = out$r, u = out$u,\n";
		out += "                        check.names = FALSE)\n";
		out += "    print(format(shown, digits = 4), row.names = FALSE)\n";
		out += "    cat(\"\\n\")\n";
		out += "    shown <- data.frame(parameter = out$parameter, P.lower = out$phon_lower, S.lower = out$stan_lower,\n";
		out += "                        P.upper = out$phon_upper, S.upper = out$stan_upper, Rhat = out$rhat,\n";
		out += "                        ESS.bulk = out$ess_bulk, ESS.tail = out$ess_tail, check.names = FALSE)\n";
		out += "    print(format(shown, digits = 4), row.names = FALSE)\n";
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
		out += "    list(X = model.matrix(" + str(plan.r_formula.to_r_string()) + ", " + df + "),\n";
		out += "         y = " + y + ", offset = " + offset + ")\n";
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
		out += "    keys = " + r_char_vector(keys, 11) + ",\n";
		out += "    names = " + r_char_vector(names, 12) + ",\n";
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
	for (size_t k = 0; k < ex.plans.size(); k++)
	{
		if (!ex.is_bayesian(k)) continue;
		const Model &m = *ex.plans[k].model;
		const Fam f = family_of(m);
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
	out += "Stan compiles each program before sampling. It installs nothing.\n\n";
	out += "Compilation takes about a minute, and sampling from a few seconds to hours, depending\n";
	out += "on the model and the number of rows: Stan is much slower than Phonometrica on the same\n";
	out += "model. The script runs 4 chains of 2,000 warmup and 2,000 sampling iterations, with\n";
	out += "adapt_delta = 0.95. These settings are at the top of fit_bayes.R, and the environment\n";
	out += "variables PHON_STAN_CHAINS, PHON_STAN_WARMUP, PHON_STAN_ITER, PHON_STAN_ADAPT_DELTA,\n";
	out += "PHON_STAN_CORES and PHON_STAN_SEED override them.\n\n";
	out += "For each model, the script:\n\n";
	out += "  1. rebuilds the design matrix from data.csv with model.matrix() and compares it,\n";
	out += "     with the response and the offset, to the data given to Stan. The outcome is\n";
	out += "     \"passed\", \"failed\" (the model is then not sampled) or \"not run\", with the reason;\n";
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
	}
	else
	{
		out += "  3. prints Stan's posterior means, standard deviations and 95% intervals (the 2.5% and\n";
		out += "     97.5% quantiles), with R-hat and the effective sample sizes.\n\n";
		out += "A model that fails is reported and the script goes on with the next one.\n\n";
		out += "This export was written without the comparison with Phonometrica's estimates. Divergent\n";
		out += "transitions or a large R-hat make Stan's summaries unreliable.\n\n";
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
