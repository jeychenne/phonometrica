// Phonometrica — implementation of bayesian.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Note: The core architecture and integration logic were designed and authored by Julien Eychenne. The statistical
// estimation logic in this file was developed with the assistance of Claude Opus 4.6 and later (Anthropic), based on
// published statistical literature and reference R implementations. All AI-assisted logic has been manually audited,
// refactored, and validated against a diverse suite of datasets and reference R packages to ensure mathematical
// accuracy and implementation integrity. While every effort has been made to ensure reliability, this software is
// provided without a guarantee of being bug-free. In the event that discrepancies or errors are discovered, the author
// will do his best to address them.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <boost/math/distributions/normal.hpp>
#include <Eigen/Dense>
#include <phon/statistics/bayesian.hpp>
#include <phon/statistics/log_gamma.hpp>
#include <phon/statistics/family.hpp>
#include <phon/statistics/regression.hpp>
#include <phon/statistics/waic.hpp>
#include <phon/statistics/psis.hpp>
#include <phon/statistics/hyper_rule.hpp>
#include <phon/statistics/parallel.hpp>

namespace phonometrica::stats {

// The older update, used only when the design of the fit is not available (or
// for a family bayesian_adjust does not handle): posterior precision = inverse
// of the covariance of the maximum-likelihood fit + prior precision, one step
// from the MLE (not the posterior mode, audit A5a-F8), σ fixed at its estimate
// for a Gaussian response (audit A5a-F7).
static void legacy_adjust(Model &model, const PriorSpec &priors)
{
	// p covers ALL coefficients, including the smooth-basis coefficients of a
	// GAM: model.nfixed counts the parametric ones only (the leading block).
	// The posterior update, the skewness correction and the Laplace term all
	// need the full vector — with the parametric block alone, η̂ = Xβ̂ drops
	// every smooth, which pushed a binomial GAM's intercept from −3.1 to
	// −12.7 on kyphosis, and a p×p view of the full covariance reads the
	// wrong entries as soon as there are two parametric terms. The posterior
	// summary arrays still cover the parametric block, as their consumers
	// expect.
	const intptr_t p_par = model.nfixed;
	intptr_t p = model.beta.size();
	if (p <= 0 || p_par <= 0) return;
	if (!model.has_vcov()) {
		throw error("Cannot compute Bayesian posterior: variance-covariance matrix not available");
	}
	if (model.vcov.nrow() != p || model.vcov.ncol() != p) {
		throw error("Cannot compute Bayesian posterior: covariance matrix is %×% for % coefficients",
		            model.vcov.nrow(), model.vcov.ncol(), p);
	}

	// ── 1. Build the prior precision matrix for fixed effects ────────
	//
	// Λ_prior and Λ_prior μ_prior for the parametric coefficients
	// (FixedEffectPrior: C' diag(1/s²) C, C unit triangular; diagonal for
	// priors set by the user, not for the automatic ones, which are at the
	// means of the numeric predictors).

	const FixedEffectPrior fixed_prior = resolve_fixed_prior(priors, model.coef_names, p_par);
	Eigen::MatrixXd prior_precision = Eigen::MatrixXd::Zero(p, p);
	Eigen::VectorXd prior_info_mean = Eigen::VectorXd::Zero(p);   // Λ_prior μ_prior
	fixed_prior.for_each_term([&](intptr_t k, intptr_t l, double v) { prior_precision(k, l) += v; },
	                          [&](intptr_t k, double v) { prior_info_mean[k] += v; });

	// For GAMs, the smoothing penalty S is already embedded in vcov (Bayesian
	// interpretation: vcov = σ²(X'X + S)⁻¹ is the posterior covariance under
	// the implicit smoothing prior N(0, σ² S⁻)). The smooth basis coefficients
	// come after the parametric block (p_par) and get no further prior.

	// ── 2. Compute posterior covariance and mean ─────────────────────
	//
	// H_lik = vcov⁻¹ (Fisher information from the frequentist fit)
	// H_post = H_lik + Λ_prior
	// Σ_post = H_post⁻¹
	// β̂_post = Σ_post (H_lik β̂_MLE + Λ_prior μ_prior)

	Eigen::Map<Matrix<double>> vcov_m(const_cast<double *>(model.vcov.data()), p, p);

	// Invert vcov to get the Fisher information.
	Eigen::LDLT<Eigen::MatrixXd> ldlt(vcov_m);
	Eigen::MatrixXd H_lik = ldlt.solve(Eigen::MatrixXd::Identity(p, p));

	// Add prior precision.
	Eigen::MatrixXd H_post = H_lik + prior_precision;

	// Posterior covariance.
	Eigen::LDLT<Eigen::MatrixXd> post_ldlt(H_post);
	Eigen::MatrixXd Sigma_post = post_ldlt.solve(Eigen::MatrixXd::Identity(p, p));

	// Posterior mean.
	Eigen::VectorXd beta_mle(p);
	for (intptr_t j = 0; j < p; j++) {
		beta_mle[j] = model.beta[j];
	}

	Eigen::VectorXd info_weighted = H_lik * beta_mle + prior_info_mean;
	Eigen::VectorXd beta_post = post_ldlt.solve(info_weighted);

	// ── 2b. Simplified Laplace correction (Tierney-Kadane skewness) ──
	//
	// The closed-form update above gives the (penalized) MAP β̂.  For
	// non-Gaussian likelihoods this is also the *mode* of the Gaussian
	// approximation to the posterior, but the true posterior is skewed
	// — its mean differs from its mode along the third-derivative
	// direction.  The leading correction is
	//
	//   δ_j  =  ½ Σ_i ℓ'''(η̂_i) · (Σ_post x_i)_j · (x_i' Σ_post x_i)
	//
	// derived by expanding the log-posterior to third order around β̂
	// and integrating against the Gaussian envelope via Wick's theorem.
	// For Gaussian likelihoods ℓ'''(η) ≡ 0 ⇒ δ ≡ 0, so the Gaussian
	// path is bit-identical to the pre-SLA behaviour.
	//
	// β̂_MAP (saved here) is what the log-marginal Laplace term and the
	// `posterior_mode` summary report below need; β̂_post + δ becomes
	// the reported `posterior_mean`.
	//
	// Reference: Rue, Martino & Chopin (2009), §3.2.2; Tierney & Kadane
	// (1986), JASA 81(393).  Cost: one n×p² mat-mul.  Skipped silently
	// when the design matrix is unavailable (model loaded from a saved
	// analysis without X/y) or the family lacks `loglik_d3` plumbing.
	Eigen::VectorXd beta_map = beta_post;
	{
		static const bool diag_sla_on = []() {
			const char *e = std::getenv("PHON_DIAG_SLA");
			return e && e[0] && e[0] != '0';
		}();

		intptr_t n = model.nobs;
		bool have_design = !model.X.empty() && model.X.ndim() == 2
		                && model.X.nrow() == n && model.X.ncol() >= p
		                && !model.y.empty() && model.y.size() == n;

		if (have_design)
		{
			// Build the family with its dispersion parameters, mirroring
			// the pattern in emmeans.cpp / mixed_model.cpp.
			Family fam = Family::from_name(model.family);
			if (model.is_negbin())  fam = Family::negbin(model.theta);
			if (model.is_beta())    fam = Family::beta(model.phi);
			if (model.is_student()) fam = Family::student(model.sigma, model.nu);

			if (fam.loglik_d3 && fam.linkinv)
			{
				Eigen::Map<Matrix<double>> Xm(const_cast<double *>(model.X.data()), n, p);
				Eigen::Map<ColVector<double>> ym(const_cast<double *>(model.y.data()), n);

				// η̂ at the MAP, with offset if present.
				Eigen::VectorXd eta_hat = Xm * beta_map;
				if (!model.offset.empty()) {
					Eigen::Map<const Eigen::VectorXd> off(model.offset.data(), n);
					eta_hat += off;
				}
				Eigen::VectorXd mu_hat = fam.linkinv(eta_hat);
				Eigen::VectorXd ell3   = fam.loglik_d3(ym, mu_hat, eta_hat);

				// A = X Σ_post   (n × p).  Row i of A is (Σ_post x_i)^T.
				Eigen::MatrixXd A = Xm * Sigma_post;

				// σ²_{η,i} = x_i' Σ_post x_i = X_{i:} · A_{i:}.
				Eigen::VectorXd var_eta(n);
				for (intptr_t i = 0; i < n; i++)
					var_eta[i] = Xm.row(i).dot(A.row(i));

				// s_i = ½ ℓ'''(η̂_i) σ²_{η,i};  δ = A' s.
				Eigen::VectorXd s = 0.5 * ell3.cwiseProduct(var_eta);
				Eigen::VectorXd delta = A.transpose() * s;

				if (diag_sla_on)
				{
					std::string fam_buf(model.family.data(), model.family.size());
					std::fprintf(stderr,
						"\n=== PHON_DIAG_SLA: bayesian_adjust ===\n");
					std::fprintf(stderr,
						"family=%s  n=%lld  p=%lld\n",
						fam_buf.c_str(), (long long) n, (long long) p);
					std::fprintf(stderr,
						"%-28s %14s %14s %14s\n",
						"coef", "MAP", "delta", "SLA_mean");
					for (intptr_t j = 0; j < p; j++)
					{
						std::string cname_buf("(?)");
						if (j < model.coef_names.size()) {
							cname_buf = std::string(model.coef_names[j].data(),
							                        model.coef_names[j].size());
						}
						std::fprintf(stderr,
							"%-28s %14.6f %14.6f %14.6f\n",
							cname_buf.c_str(), beta_map[j], delta[j], beta_map[j] + delta[j]);
					}
					std::fprintf(stderr, "=== end PHON_DIAG_SLA ===\n\n");
				}

				beta_post = beta_map + delta;
			}
		}
	}

	// ── 3. Extract posterior summaries ───────────────────────────────

	boost::math::normal_distribution<double> normal;
	double z_975 = boost::math::quantile(normal, 0.975); // ≈ 1.96

	model.posterior_mean = Array<double>(p_par, 0.0);
	model.posterior_mode = Array<double>(p_par, 0.0);
	model.posterior_median = Array<double>(p_par, 0.0);
	model.posterior_sd = Array<double>(p_par, 0.0);
	model.ci_lower = Array<double>(p_par, 0.0);
	model.ci_upper = Array<double>(p_par, 0.0);
	model.pd = Array<double>(p_par, 0.0);

	for (intptr_t j = 0; j < p_par; j++)
	{
		double mean = beta_post[j];
		double var = Sigma_post(j, j);
		double sd = (var > 0) ? std::sqrt(var) : 0.0;

		model.posterior_mean[j] = mean;
		model.posterior_mode[j] = beta_map[j];   // β̂_MAP (pre-SLA)
		model.posterior_median[j] = mean;  // Gaussian: median = mean (kept; skew-normal median deferred)
		model.posterior_sd[j] = sd;
		model.ci_lower[j] = mean - z_975 * sd;
		model.ci_upper[j] = mean + z_975 * sd;

		// Probability of direction: P(sign(β) = sign(β̂_post))
		// = Φ(|β̂_post| / σ_post)   for the Gaussian approximation.
		if (sd > 0) {
			model.pd[j] = boost::math::cdf(normal, std::abs(mean) / sd);
		} else {
			model.pd[j] = 1.0;
		}
	}

	// ── 4. Update vcov to posterior covariance ───────────────────────

	for (intptr_t i = 0; i < p; i++) {
		for (intptr_t j = 0; j < p; j++) {
			model.vcov(i, j) = Sigma_post(i, j);
		}
	}

	// Also update beta to the posterior mean (used by EMMs, predict, etc.)
	for (intptr_t j = 0; j < p; j++) {
		model.beta[j] = beta_post[j];
	}

	// The coefficient table describes N(beta, vcov): so do the post hoc
	// functions and predict() for any linear function of β (audit A7-F9).
	model.posterior = PosteriorForm();
	model.posterior.kind = "gaussian";

	// Recompute se/stat from posterior (these are now posterior SD / posterior z-score).
	// We keep se and stat populated for compatibility with existing display code,
	// but they represent posterior SD and posterior mean / posterior SD, not
	// frequentist standard errors and Wald statistics.
	for (intptr_t j = 0; j < p; j++)
	{
		model.se[j] = std::sqrt(std::max(Sigma_post(j, j), 0.0));
		model.stat[j] = (model.se[j] > 0) ? model.beta[j] / model.se[j] : 0.0;
		// p-values are not meaningful in Bayesian context; set to NaN.
		model.p[j] = std::numeric_limits<double>::quiet_NaN();
	}

	// ── 5. Hyperparameter posteriors (variance components) ──────────
	//
	// For random-effect SDs, we report the MLE point estimate with a
	// rough posterior SD derived from the delta method on the outer
	// Hessian (when available). Full hyperparameter posteriors require
	// the grid integration of Phase 2.
	//
	// For Gaussian models — even fixed-effects-only ones — we always
	// emit sd(residual) as a hyperparameter. brms reports it the same
	// way, and downstream tooling (tests, check_prior_scale_mismatch
	// in fitting.cpp) looks it up by name.

	{
		intptr_t n_re = 0;
		for (intptr_t g = 0; g < model.random_effects.size(); g++) {
			n_re += model.random_effects[g].term_names.size();
		}
		intptr_t n_hyper = n_re + (model.is_gaussian() ? 1 : 0);

		if (n_hyper > 0)
		{
			model.hyper_names = Array<String>(n_hyper, String());
			model.hyper_posterior_mean = Array<double>(n_hyper, 0.0);
			model.hyper_posterior_sd = Array<double>(n_hyper, std::numeric_limits<double>::quiet_NaN());
			model.hyper_ci_lower = Array<double>(n_hyper, std::numeric_limits<double>::quiet_NaN());
			model.hyper_ci_upper = Array<double>(n_hyper, std::numeric_limits<double>::quiet_NaN());

			intptr_t idx = 0;
			for (intptr_t g = 0; g < model.random_effects.size(); g++)
			{
				auto &re = model.random_effects[g];
				for (intptr_t t = 0; t < re.term_names.size(); t++)
				{
					// Name: "sd(term|group)"
					std::string name = "sd(" + std::string(re.term_names[t].data(), re.term_names[t].size())
					                 + "|" + std::string(re.group_name.data(), re.group_name.size()) + ")";
					model.hyper_names[idx] = String(name);
					model.hyper_posterior_mean[idx] = std::sqrt(std::max(re.variance[t], 0.0));
					idx++;
				}
			}

			if (model.is_gaussian())
			{
				model.hyper_names[idx] = "sd(residual)";
				model.hyper_posterior_mean[idx] = model.rse;

				// Delta-method posterior SD on σ. For a Gaussian fit the
				// classical conjugate posterior is σ² | y ~ Inv-Gamma((n-p)/2,
				// RSS/2), giving var(σ̂) ≈ σ̂² / (2·df). We use the Gaussian
				// approximation around σ̂ for the 95% CrI; for n >> p this
				// agrees with brms' HMC posterior to ~2% on representative
				// datasets (e.g. InstEval M1: 0.0110 vs brms 0.0108).
				intptr_t df = model.nobs - model.nfixed;
				if (df > 0 && model.rse > 0)
				{
					double sd_sigma = model.rse / std::sqrt(2.0 * static_cast<double>(df));
					model.hyper_posterior_sd[idx] = sd_sigma;
					model.hyper_ci_lower[idx] = std::max(0.0, model.rse - z_975 * sd_sigma);
					model.hyper_ci_upper[idx] = model.rse + z_975 * sd_sigma;
				}
				idx++;
			}
		}
	}

	// ── 6. Laplace log marginal likelihood ───────────────────────────
	//
	// log p(y) ≈ log f(β̂_MAP) + (p/2) log(2π) - 0.5 log det(H_post)
	//
	// where f(β̂_MAP) = p(y|β̂_MAP) × π(β̂_MAP).  Evaluated at the *mode*
	// β̂_MAP (= `beta_map`), NOT at the SLA-corrected mean — the
	// Laplace approximation is a Gaussian envelope around the mode.
	{
		static const double log_2pi = std::log(2.0 * M_PI);

		// Log-likelihood at the posterior mode (quadratic approx from MLE).
		Eigen::VectorXd shift = beta_map - beta_mle;
		double loglik_post = model.loglik - 0.5 * shift.dot(H_lik * shift);

		// Log-prior at the posterior mode.
		// Skip smooth basis coefficients — their implicit smoothing prior is
		// already folded into the Laplace term via vcov = σ²(X'X + S)⁻¹.
		// The prior is a proper Gaussian on the parametric block, normalised
		// (FixedEffectPrior: the map to the independent coordinates has
		// determinant 1).
		const double log_prior = -fixed_prior.nll(beta_map.head(p_par));

		// log det(H_post) from the LDLT decomposition.
		double log_det_H = 0;
		Eigen::VectorXd diag_D = post_ldlt.vectorD();
		for (intptr_t j = 0; j < p; j++)
			log_det_H += std::log(std::max(diag_D[j], 1e-30));

		model.log_marginal = loglik_post + log_prior
		                   + 0.5 * p * log_2pi
		                   - 0.5 * log_det_H;
		model.log_marginal_se = 0.0;
	}

	// ── 7. WAIC ─────────────────────────────────────────────────────────
	//
	// Draw S posterior samples of β from the full posterior, compute
	// pointwise log-likelihoods, and call compute_waic_from_loglik.
	//
	// For GAMs, model.beta and model.vcov include smooth basis coefficients
	// (the parametric block has been updated above; the smooth block retains
	// the penalized MLE, which IS the posterior under the implicit smoothing
	// prior).  We draw the full coefficient vector so that smooth uncertainty
	// is properly reflected in WAIC.

	if (!model.X.empty() && !model.y.empty())
	{
		constexpr int S = 1000;
		constexpr unsigned int SEED = 12345;

		intptr_t n = model.nobs;

		// Total coefficients: parametric + smooth basis (for GAMs).
		// For non-GAMs, p_draw == nfixed.
		intptr_t p_draw = model.beta.size();
		if (model.X.ndim() == 2 && model.X.ncol() != p_draw)
			p_draw = p;  // fallback to parametric-only

		Eigen::Map<Matrix<double>> Xm(const_cast<double *>(model.X.data()), n, p_draw);
		Eigen::Map<ColVector<double>> ym(const_cast<double *>(model.y.data()), n);

		// Full posterior mean and covariance (parametric block adjusted,
		// smooth block unchanged from penalized MLE).
		Eigen::Map<ColVector<double>> beta_full(const_cast<double *>(model.beta.data()), p_draw);
		Eigen::Map<Matrix<double>> vcov_full(const_cast<double *>(model.vcov.data()), p_draw, p_draw);

		// Cholesky of full posterior covariance for correlated draws.
		Eigen::LLT<Eigen::MatrixXd> chol_full(vcov_full);

		if (chol_full.info() == Eigen::Success)
		{
			// Scalar inverse link.
			std::function<double(double)> linkinv_fn;
			if (model.family == "binomial" || model.family == "beta") {
				linkinv_fn = [](double eta) { return 1.0 / (1.0 + std::exp(-eta)); };
			} else if (model.family == "poisson" || model.family == "negbin") {
				linkinv_fn = [](double eta) { return std::exp(std::clamp(eta, -30.0, 30.0)); };
			} else {
				// Gaussian, Student: identity link
				linkinv_fn = [](double eta) { return eta; };
			}

			std::vector<double> loglik_matrix(n * S);
			std::mt19937 rng(SEED);
			std::normal_distribution<double> std_normal(0.0, 1.0);

			for (int s = 0; s < S; s++)
			{
				// Draw β^(s) ~ N(β_full, Σ_full)
				Eigen::VectorXd z(p_draw);
				for (intptr_t j = 0; j < p_draw; j++)
					z[j] = std_normal(rng);

				Eigen::VectorXd beta_s = beta_full + chol_full.matrixL() * z;

				// η = X β^(s) + offset
				Eigen::VectorXd eta = Xm * beta_s;
				if (!model.offset.empty()) {
					Eigen::Map<const Eigen::VectorXd> off(model.offset.data(), n);
					eta += off;
				}

				for (intptr_t i = 0; i < n; i++)
				{
					double mu_i = linkinv_fn(eta[i]);
					loglik_matrix[i * S + s] = pointwise_loglik_at(ym[i], eta[i], mu_i, model);
				}
			}

			compute_waic_from_loglik(model, loglik_matrix, n, S);
			compute_loo_from_loglik(model, loglik_matrix, n, S);
		}
		// If Cholesky fails (ill-conditioned penalty matrix), WAIC/LOO are skipped.
	}

	// ── 8. Set estimation method and store priors ───────────────────

	model.estimation = Estimation::Bayesian;
	model.priors = priors;
}


// =====================================================================
// Models without random effects: the posterior itself (audit A5a-F6, F7, F8)
// =====================================================================

namespace {

const double LOG_2PI = std::log(2.0 * M_PI);

// log(eᵃ + eᵇ)
inline double log_add(double a, double b)
{
	if (a < b) std::swap(a, b);
	return b == -std::numeric_limits<double>::infinity() ? a : a + std::log1p(std::exp(b - a));
}

double z975()
{
	static const double z = boost::math::quantile(boost::math::normal_distribution<double>(), 0.975);
	return z;
}

// One coefficient of a mixture of normals Σ_k w_k N(m_k, s_k²).
struct Mixture1D
{
	const std::vector<double> &w;
	std::vector<double> m, s;

	double cdf(double x) const
	{
		static const boost::math::normal_distribution<double> normal;
		double c = 0.0;
		for (size_t k = 0; k < w.size(); k++) c += w[k] * boost::math::cdf(normal, (x - m[k]) / s[k]);
		return c;
	}

	// Equal-tailed quantile, by bisection from mean ± 12 SD (widened if needed).
	double quantile(double q, double mean, double sd) const
	{
		double lo = mean - 12.0 * sd, hi = mean + 12.0 * sd;
		for (int i = 0; i < 20 && cdf(lo) > q; i++) lo -= 12.0 * sd;
		for (int i = 0; i < 20 && cdf(hi) < q; i++) hi += 12.0 * sd;
		for (int it = 0; it < 100 && hi - lo > 1e-13 * (std::abs(lo) + std::abs(hi) + sd); it++)
		{
			const double mid = 0.5 * (lo + hi);
			if (cdf(mid) < q) lo = mid;
			else hi = mid;
		}
		return 0.5 * (lo + hi);
	}
};

void clear_tests(Model &model, intptr_t p)
{
	for (intptr_t j = 0; j < p; j++)
	{
		model.se[j] = std::sqrt(std::max(model.vcov(j, j), 0.0));
		model.stat[j] = (model.se[j] > 0) ? model.beta[j] / model.se[j] : 0.0;
		model.p[j] = std::numeric_limits<double>::quiet_NaN();
	}
}

// ── Gaussian response: WAIC and LOO without draws ───────────────────
//
// Given σ, every density that WAIC and LOO need has a closed form. With
// γ = S⁻¹(Cβ − m₀) ~ N(0, I) a priori (FixedEffectPrior), the model is
//
//   ỹ = y − XC⁻¹m₀ = Zγ + ε,   Z = XC⁻¹S = Q diag(s) V',
//
// and, with b_j = σ²/(s_j² + σ²) and u = Q'ỹ,
//
//   log p(y | σ) = const − (n − p) log σ − ½ Σ_j log(s_j² + σ²) − ½ (|ỹ − Qu|²/σ² + Σ_j u_j²/(s_j² + σ²)),
//   r_i = y_i − E[η_i | y, σ] = (ỹ − Qu)_i + Σ_j q_ij u_j b_j,
//   1 − h_i = (1 − Σ_j q_ij²) + Σ_j q_ij² b_j,   h_i = Var(η_i | y, σ)/σ² (the leverage).
//
// Both are sums of the part that the design cannot fit and of the part that
// the priors hold back, so that 1 − h_i keeps its precision for a leverage
// close to 1. Then, as in the Gaussian mixed models (cavity_at in
// mixed_model.cpp),
//
//   y_i | y₋ᵢ, σ ~ N(y_i − r_i/(1 − h_i), σ²/(1 − h_i)),   y_i' | y, σ ~ N(y_i − r_i, σ²(1 + h_i)),
//   E[ℓ_i | σ] = −½ log(2πσ²) − ½ (r_i²/σ² + h_i),   Var[ℓ_i | σ] = ½ h_i² + h_i r_i²/σ²,
//
// with ℓ_i the log density of y_i given (β, σ), and over t = log σ
//
//   lppd_i = log E[p(y_i' = y_i | y, σ)],   p_WAIC,i = E[Var(ℓ_i | σ)] + Var(E[ℓ_i | σ]),
//   p(y_i | y₋ᵢ) = 1 / E[1 / p(y_i | y₋ᵢ, σ)],
//
// the expectations over p(t | y). The integrand of the last one is, up to a
// constant, the posterior of t without row i: if this row is an outlier, it
// lies far below the posterior of all the data, so that the grid is continued
// for this row alone until its integrand is negligible. Trapezoidal rule, with
// a step of 0.4 posterior SD of t (the error of the rule is about e⁻¹²³ for a
// normal density with this SD, and e⁻³⁰ for one half as wide).
//
// Fills WAIC, LOO-IC and their pointwise values; a row is flagged
// (Model::loo_flagged) if its integrand is still not negligible at REACH.
// False, with the model untouched, if a value is not finite. Against refits
// without each row, by an independent program: LOO-IC within 1e-6 on 21
// models, with outliers of up to 10,000 residual SDs, leverages close to 1,
// n = p + 1 and 20,000 rows (1,000 draws with Pareto smoothing, used until
// 2027-01-01: errors of 0.1 to 0.8 on ordinary data, −11 with an outlier of
// 10 SDs on 30 rows). Checked by test_gaussian_loo.phon.
bool gaussian_waic_loo(Model &model, const PriorSpec &priors, const FixedEffectPrior &fp,
                       const Eigen::Map<Matrix<double>> &Xm, const Eigen::VectorXd &y, double t_mode, double sd_t)
{
	constexpr double ninf = -std::numeric_limits<double>::infinity();
	const intptr_t n = Xm.rows(), p = Xm.cols();
	if (n < 2) return false;

	// Z, ỹ and their decomposition.
	Eigen::MatrixXd Z = fp.matrix().transpose().partialPivLu().solve(Eigen::MatrixXd(Xm.transpose())).transpose();
	Eigen::VectorXd e0 = y - Z * fp.mean;
	Z = Z * fp.sd.asDiagonal();
	Eigen::BDCSVD<Eigen::MatrixXd> svd(Z, Eigen::ComputeThinU);
	const Eigen::MatrixXd &Q = svd.matrixU();
	const Eigen::ArrayXd s2 = svd.singularValues().array().square();
	const intptr_t q = s2.size();
	if (!Q.allFinite() || !s2.allFinite()) return false;
	const Eigen::VectorXd u = Q.transpose() * e0;
	e0 -= Q * u;
	const double rss0 = e0.squaredNorm();
	const Eigen::MatrixXd Q2 = Q.array().square().matrix();
	const Eigen::ArrayXd free = (1.0 - Q2.rowwise().sum().array()).max(0.0);

	// log p(y | σ) + log p(σ) + t, up to a constant, without the term in |ỹ − Qu|².
	auto g_rest = [&](double t) {
		const Eigen::ArrayXd d = s2 + std::exp(2.0 * t);
		return -double(n - q) * t - 0.5 * (d.log() + u.array().square() / d).sum() + priors.residual.log_density(std::exp(t)) + t;
	};
	auto g_at = [&](double t) {
		const double g = g_rest(t) - 0.5 * rss0 * std::exp(-2.0 * t);
		return std::isfinite(g) ? g : ninf;
	};

	const double step = 0.4 * sd_t, g0 = g_at(t_mode);
	if (!std::isfinite(g0)) return false;
	constexpr double TAIL = 30.0, ROW_TAIL = 25.0, REACH = 60.0;

	// Sums over the points, on the log scale for the densities (relative to
	// g0), and the integrand of LOO at both ends.
	Eigen::ArrayXd lep = Eigen::ArrayXd::Constant(n, ninf), inv = lep, top = lep;
	Eigen::ArrayXd m1 = Eigen::ArrayXd::Zero(n), m2 = m1, v1 = m1, ref, end_value[2];
	double wsum = 0.0, end_t[2] = {t_mode, t_mode};
	auto add = [](const Eigen::ArrayXd &a, const Eigen::ArrayXd &b) -> Eigen::ArrayXd {
		const Eigen::ArrayXd hi = a.max(b);
		return hi + (a.min(b) - hi).exp().log1p();
	};
	Eigen::ArrayXd z(n), one(n), h(n), e1(n), a(n);
	auto visit = [&](double t, double lw) {
		const double v = std::exp(2.0 * t), w = std::exp(lw);
		const Eigen::VectorXd b = (v / (s2 + v)).matrix();
		z = (e0 + Q * u.cwiseProduct(b)).array() * std::exp(-t);
		one = free + (Q2 * b).array();
		h = 1.0 - one;
		lep = add(lep, lw - 0.5 * (LOG_2PI + z.square() / (1.0 + h) + (1.0 + h).log()) - t);
		a = lw + 0.5 * (LOG_2PI + z.square() / one - one.log()) + t;
		inv = add(inv, a);
		top = top.max(a);
		e1 = -0.5 * (LOG_2PI + z.square() + h) - t;
		if (ref.size() == 0) ref = e1;   // E[ℓ] is centred on its value at the mode
		e1 -= ref;
		m1 += w * e1;
		m2 += w * e1.square();
		v1 += w * (0.5 * h.square() + h * z.square());
		wsum += w;
	};
	visit(t_mode, 0.0);
	end_value[0] = end_value[1] = a;
	for (int side = 0; side < 2; side++)
	{
		const double dir = side == 0 ? -1.0 : 1.0;
		double best = 0.0;
		for (intptr_t k = 1; k < 2000; k++)
		{
			const double t = t_mode + dir * double(k) * step, lw = g_at(t) - g0;
			if (!std::isfinite(lw)) break;
			best = std::max(best, lw);
			visit(t, lw);
			end_t[side] = t;
			end_value[side] = a;
			if (lw < best - TAIL) break;
		}
	}
	if (!(wsum > 0) || !std::isfinite(wsum)) return false;
	const double lsum = std::log(wsum);

	// The rows whose posterior of t continues beyond the grid. There σ can be
	// so small that |ỹ − Qu|²/σ² and r_i²/(σ²(1 − h_i)), whose difference is
	// wanted, are both huge: with f = 1 − Σ_j q_ij², e = (ỹ − Qu)_i,
	// r_i = e + σ²ρ and 1 − h_i = f + σ²φ, it is
	//
	//   RSS₋ᵢ/σ² + [e²φ − fρ(2e + σ²ρ)] / (f(f + σ²φ)),   RSS₋ᵢ = |ỹ − Qu|² − e²/f,
	//
	// RSS₋ᵢ being the residual sum of squares of the least squares fit without
	// row i, summed over its residuals (0 if this fit has no residual degree
	// of freedom).
	auto rss_without = [&](intptr_t i) {
		if (n - 1 <= q || !(free[i] > 1e-10)) return 0.0;
		Eigen::VectorXd r = e0 + Q * (Q.row(i).transpose() * (e0[i] / free[i]));
		r[i] = 0.0;
		return r.squaredNorm();
	};
	std::vector<double> lppd_i((size_t) n), pw_i((size_t) n);
	Array<double> loo(n, 0.0), flagged(n, 0.0);
	for (intptr_t i = 0; i < n; i++)
	{
		double acc = inv[i], tp = top[i], rss_i = -1.0;
		bool reached = true;
		for (int side = 0; side < 2; side++)
		{
			if (end_value[side][i] < tp - ROW_TAIL) continue;
			reached = false;
			if (rss_i < 0) rss_i = rss_without(i);
			for (double t = end_t[side] + (side == 0 ? -step : step); std::abs(t - t_mode) < REACH; t += side == 0 ? -step : step)
			{
				const double v = std::exp(2.0 * t), f = free[i], e = e0[i];
				double dr = 0.0, df = 0.0;
				for (intptr_t j = 0; j < q; j++)
				{
					dr += Q(i, j) * u[j] / (s2[j] + v);
					df += Q2(i, j) / (s2[j] + v);
				}
				const double one_i = f + v * df;
				const double rss_part = f > 1e-10 ? rss_i / v + (e * e * df - f * dr * (2.0 * e + v * dr)) / (f * one_i)
				                                  : (rss0 - (e + v * dr) * (e + v * dr) / one_i) / v;
				const double value = g_rest(t) - g0 + 0.5 * (LOG_2PI - std::log(one_i) - rss_part) + t;
				if (!std::isfinite(value)) break;
				acc = log_add(acc, value);
				tp = std::max(tp, value);
				if (value < tp - ROW_TAIL) { reached = true; break; }
			}
			if (!reached) break;
		}
		const double mean = m1[i] / wsum;
		lppd_i[(size_t) i] = lep[i] - lsum;
		pw_i[(size_t) i] = v1[i] / wsum + std::max(m2[i] / wsum - mean * mean, 0.0);
		loo[i] = lsum - acc;
		if (!reached || !std::isfinite(loo[i])) flagged[i] = 1.0;
		if (!std::isfinite(loo[i]) || !std::isfinite(lppd_i[(size_t) i]) || !std::isfinite(pw_i[(size_t) i])) return false;
	}
	set_waic_totals(model, lppd_i, pw_i);
	model.elpd_loo_i = std::move(loo);
	set_loo_totals(model);
	model.mcse_loo = 0.0;
	model.loo_flagged = std::move(flagged);
	return true;
}

// ── Gaussian response: σ integrated out (audit A5a-F7) ──────────────
//
// Given σ, the posterior of β is exactly normal (conjugate):
//
//   β | σ, y ~ N(H⁻¹b, H⁻¹),  H = X'X/σ² + Λ,  b = X'y/σ² + Λμ₀,
//
// with Λ, Λμ₀ the precision and linear term of the fixed-effect prior. With
// β integrated out, the marginal posterior density of t = log σ is
//
//   g(t) = log p(y | σ) + log p_σ(σ) + t,
//   log p(y | σ) = −(n/2) log 2π − n t + ½ log|Λ| − ½ log|H| − ½ (y'y/σ² + μ₀'Λμ₀ − b'H⁻¹b),
//
// (the residual prior p_σ, with the Jacobian of t). The posterior of β is
// the mixture of the conditional normals over p(t | y), and the marginal
// likelihood is ∫ exp g(t) dt. Both integrals are one-dimensional and are
// done by the trapezoidal rule on a grid in t centred at the mode of g, with
// a step of 0.2 posterior SD of t, wide enough that the density at the ends
// is below e⁻³⁰ of its maximum: for an analytic integrand the error of this
// rule is many orders of magnitude below the digits printed. The summaries
// of σ (mean, SD, equal-tailed interval) use a grid twenty times finer
// (its CDF is interpolated linearly between the nodes).
bool gaussian_posterior(Model &model, const PriorSpec &priors, const FixedEffectPrior &fp,
                        const Eigen::MatrixXd &Lambda, const Eigen::VectorXd &Lambda_mu,
                        const Eigen::Map<Matrix<double>> &Xm, const Eigen::VectorXd &y)
{
	const intptr_t n = Xm.rows(), p = Xm.cols();
	if (!(model.rse > 0) || !std::isfinite(model.rse)) return false;

	const Eigen::MatrixXd XtX = Xm.transpose() * Xm;
	const Eigen::VectorXd Xty = Xm.transpose() * y;
	const double yty = y.squaredNorm();
	double c0 = 0.0;   // μ₀'Λμ₀ = Σ (m_j / s_j)², the prior being independent normals on Cβ, det C = 1
	for (intptr_t j = 0; j < p; j++) c0 += (fp.mean[j] / fp.sd[j]) * (fp.mean[j] / fp.sd[j]);
	const double half_log_det_Lambda = -fp.log_sd_sum();

	struct Point { double g = -std::numeric_limits<double>::infinity(); Eigen::VectorXd mu; Eigen::MatrixXd cov; };
	auto eval = [&](double t, bool full) {
		Point pt;
		const double e2 = std::exp(-2.0 * t);
		Eigen::MatrixXd H = XtX * e2 + Lambda;
		Eigen::LLT<Eigen::MatrixXd> llt(H);
		if (llt.info() != Eigen::Success) return pt;
		const Eigen::VectorXd b = Xty * e2 + Lambda_mu;
		Eigen::VectorXd mu = llt.solve(b);
		const double quad = yty * e2 + c0 - b.dot(mu);
		double log_det_H = 0.0;
		for (intptr_t j = 0; j < p; j++) log_det_H += 2.0 * std::log(llt.matrixL()(j, j));
		const double g = -0.5 * double(n) * LOG_2PI - double(n) * t + half_log_det_Lambda - 0.5 * log_det_H - 0.5 * quad
		               + priors.residual.log_density(std::exp(t)) + t;
		if (!std::isfinite(g)) return pt;
		pt.g = g;
		if (full)
		{
			pt.mu = std::move(mu);
			pt.cov = llt.solve(Eigen::MatrixXd::Identity(p, p));
		}
		return pt;
	};
	auto g_at = [&](double t) { return eval(t, false).g; };

	// Mode of g: scan around log s, then golden section.
	const double t0 = std::log(model.rse);
	double t_best = t0, g_best = g_at(t0);
	for (double t = t0 - 6.0; t <= t0 + 6.0; t += 0.05)
	{
		const double v = g_at(t);
		if (v > g_best) { g_best = v; t_best = t; }
	}
	if (!std::isfinite(g_best)) return false;
	{
		const double gr = 0.5 * (std::sqrt(5.0) - 1.0);
		double a = t_best - 0.05, b = t_best + 0.05;
		double c = b - gr * (b - a), d = a + gr * (b - a), fc = g_at(c), fd = g_at(d);
		for (int it = 0; it < 200 && b - a > 1e-10; it++)
		{
			if (fc > fd) { b = d; d = c; fd = fc; c = b - gr * (b - a); fc = g_at(c); }
			else { a = c; c = d; fc = fd; d = a + gr * (b - a); fd = g_at(d); }
		}
		const double tm = 0.5 * (a + b), gm = g_at(tm);
		if (gm > g_best) { t_best = tm; g_best = gm; }
	}
	double sd_t = 0.3;
	{
		const double h = 1e-3;
		const double d2 = (g_at(t_best + h) - 2.0 * g_best + g_at(t_best - h)) / (h * h);
		if (d2 < 0 && std::isfinite(d2)) sd_t = std::clamp(1.0 / std::sqrt(-d2), 1e-4, 10.0);
	}

	// Range: until the density is below e⁻³⁰ of its maximum.
	double lo = t_best - 6.0 * sd_t, hi = t_best + 6.0 * sd_t;
	for (int i = 0; i < 40 && g_at(lo) > g_best - 30.0; i++) lo -= 2.0 * sd_t;
	for (int i = 0; i < 40 && g_at(hi) > g_best - 30.0; i++) hi += 2.0 * sd_t;

	// Coarse grid: the mixture of β.
	const intptr_t N = std::clamp<intptr_t>((intptr_t) std::ceil((hi - lo) / (0.2 * sd_t)) + 1, 41, 801);
	const double h = (hi - lo) / double(N - 1);
	std::vector<Point> pts((size_t) N);
	std::vector<double> ts((size_t) N);
	double gmax = -std::numeric_limits<double>::infinity();
	for (intptr_t k = 0; k < N; k++)
	{
		ts[(size_t) k] = lo + h * double(k);
		pts[(size_t) k] = eval(ts[(size_t) k], true);
		gmax = std::max(gmax, pts[(size_t) k].g);
	}
	if (!std::isfinite(gmax)) return false;
	std::vector<double> w;
	std::vector<intptr_t> keep;
	double wsum = 0.0;
	for (intptr_t k = 0; k < N; k++)
	{
		const double trap = (k == 0 || k == N - 1) ? 0.5 : 1.0;
		const double wk = std::isfinite(pts[(size_t) k].g) ? trap * std::exp(pts[(size_t) k].g - gmax) : 0.0;
		if (wk > 1e-14)
		{
			w.push_back(wk);
			keep.push_back(k);
			wsum += wk;
		}
	}
	if (!(wsum > 0)) return false;
	for (auto &v : w) v /= wsum;
	const intptr_t K = (intptr_t) keep.size();

	// Mixture moments.
	Eigen::VectorXd mean = Eigen::VectorXd::Zero(p);
	Eigen::MatrixXd second = Eigen::MatrixXd::Zero(p, p);
	for (intptr_t c = 0; c < K; c++)
	{
		const Point &pt = pts[(size_t) keep[(size_t) c]];
		mean += w[(size_t) c] * pt.mu;
		second += w[(size_t) c] * (pt.cov + pt.mu * pt.mu.transpose());
	}
	Eigen::MatrixXd cov = second - mean * mean.transpose();
	cov = 0.5 * (cov + cov.transpose());

	// Fine grid: σ and the marginal likelihood.
	const intptr_t Nf = 20 * (N - 1) + 1;
	const double hf = (hi - lo) / double(Nf - 1);
	std::vector<double> gf((size_t) Nf);
	double gfmax = -std::numeric_limits<double>::infinity();
	for (intptr_t k = 0; k < Nf; k++)
	{
		gf[(size_t) k] = g_at(lo + hf * double(k));
		gfmax = std::max(gfmax, gf[(size_t) k]);
	}
	std::vector<double> cdf((size_t) Nf, 0.0);
	double m0 = 0.0, m1 = 0.0, m2 = 0.0;
	auto dens = [&](intptr_t k) { return std::isfinite(gf[(size_t) k]) ? std::exp(gf[(size_t) k] - gfmax) : 0.0; };
	for (intptr_t k = 1; k < Nf; k++)
	{
		const double d0 = dens(k - 1), d1 = dens(k);
		const double s0 = std::exp(lo + hf * double(k - 1)), s1 = std::exp(lo + hf * double(k));
		m0 += 0.5 * hf * (d0 + d1);
		m1 += 0.5 * hf * (d0 * s0 + d1 * s1);
		m2 += 0.5 * hf * (d0 * s0 * s0 + d1 * s1 * s1);
		cdf[(size_t) k] = m0;
	}
	auto sigma_quantile = [&](double q) {
		const double target = q * m0;
		for (intptr_t k = 1; k < Nf; k++)
		{
			if (cdf[(size_t) k] >= target)
			{
				const double f = (cdf[(size_t) k] > cdf[(size_t) k - 1])
				                 ? (target - cdf[(size_t) k - 1]) / (cdf[(size_t) k] - cdf[(size_t) k - 1]) : 0.0;
				return std::exp(lo + hf * (double(k - 1) + f));
			}
		}
		return std::exp(hi);
	};

	// ── Summaries of β ──
	const Point mode_pt = eval(t_best, true);
	model.posterior_mean = Array<double>(p, 0.0);
	model.posterior_mode = Array<double>(p, 0.0);
	model.posterior_median = Array<double>(p, 0.0);
	model.posterior_sd = Array<double>(p, 0.0);
	model.ci_lower = Array<double>(p, 0.0);
	model.ci_upper = Array<double>(p, 0.0);
	model.pd = Array<double>(p, 0.0);
	for (intptr_t j = 0; j < p; j++)
	{
		Mixture1D mix{w, {}, {}};
		mix.m.resize((size_t) K);
		mix.s.resize((size_t) K);
		for (intptr_t c = 0; c < K; c++)
		{
			const Point &pt = pts[(size_t) keep[(size_t) c]];
			mix.m[(size_t) c] = pt.mu[j];
			mix.s[(size_t) c] = std::sqrt(std::max(pt.cov(j, j), 1e-300));
		}
		const double sd = std::sqrt(std::max(cov(j, j), 0.0));
		model.posterior_mean[j] = mean[j];
		model.posterior_mode[j] = mode_pt.mu.size() == p ? mode_pt.mu[j] : mean[j];
		model.posterior_sd[j] = sd;
		model.ci_lower[j] = mix.quantile(0.025, mean[j], sd);
		model.ci_upper[j] = mix.quantile(0.975, mean[j], sd);
		model.posterior_median[j] = mix.quantile(0.5, mean[j], sd);
		const double p_pos = 1.0 - mix.cdf(0.0);
		model.pd[j] = std::clamp(std::max(p_pos, 1.0 - p_pos), 0.0, 1.0);
	}
	for (intptr_t i = 0; i < p; i++)
	{
		model.beta[i] = mean[i];
		for (intptr_t j = 0; j < p; j++) model.vcov(i, j) = cov(i, j);
	}
	clear_tests(model, p);

	// The mixture that the table and the post hoc functions summarise.
	{
		PosteriorForm pf;
		pf.kind = "mixture";
		pf.ncomp = K;
		pf.dim = p;
		pf.weight = w;
		pf.mean.resize((size_t) (K * p));
		pf.cov = ComponentCovariances(p);
		pf.cov.reserve(K);
		for (intptr_t c = 0; c < K; c++)
		{
			const Point &pt = pts[(size_t) keep[(size_t) c]];
			for (intptr_t j = 0; j < p; j++) pf.mean[(size_t) (c * p + j)] = pt.mu[j];
			pf.cov.append(pt.cov);
			pf.disp.push_back(std::exp(ts[(size_t) keep[(size_t) c]]));   // σ, for the posterior predictive check
		}
		model.posterior = std::move(pf);
	}

	// ── σ ──
	model.hyper_names = Array<String>(1, String("sd(residual)"));
	model.hyper_posterior_mean = Array<double>(1, m1 / m0);
	model.hyper_posterior_sd = Array<double>(1, std::sqrt(std::max(m2 / m0 - (m1 / m0) * (m1 / m0), 0.0)));
	model.hyper_ci_lower = Array<double>(1, sigma_quantile(0.025));
	model.hyper_ci_upper = Array<double>(1, sigma_quantile(0.975));

	// ── Marginal likelihood: ∫ exp g(t) dt ──
	model.log_marginal = gfmax + std::log(m0);
	model.log_marginal_se = 0.0;

	// ── WAIC and LOO: exact; draws of (σ, β) from the mixture only if that failed ──
	if (!gaussian_waic_loo(model, priors, fp, Xm, y, t_best, sd_t))
	{
		constexpr int S = 1000;
		constexpr unsigned int SEED = 12345;
		std::vector<Eigen::MatrixXd> L((size_t) K);
		for (intptr_t c = 0; c < K; c++)
		{
			Eigen::LLT<Eigen::MatrixXd> llt(pts[(size_t) keep[(size_t) c]].cov);
			if (llt.info() != Eigen::Success) return true;   // summaries are done; WAIC skipped
			L[(size_t) c] = llt.matrixL();
		}
		std::vector<double> cum((size_t) K);
		double acc = 0.0;
		for (intptr_t c = 0; c < K; c++) { acc += w[(size_t) c]; cum[(size_t) c] = acc; }
		std::vector<double> loglik((size_t) n * S);
		std::mt19937 rng(SEED);
		std::normal_distribution<double> std_normal(0.0, 1.0);
		std::uniform_real_distribution<double> unif(0.0, 1.0);
		for (int s = 0; s < S; s++)
		{
			const double u = unif(rng) * acc;
			const intptr_t c = std::min<intptr_t>(K - 1, std::lower_bound(cum.begin(), cum.end(), u) - cum.begin());
			const Point &pt = pts[(size_t) keep[(size_t) c]];
			Eigen::VectorXd z(p);
			for (intptr_t j = 0; j < p; j++) z[j] = std_normal(rng);
			const Eigen::VectorXd beta_s = pt.mu + L[(size_t) c] * z;
			const Eigen::VectorXd fit = Xm * beta_s;
			const double sigma = std::exp(ts[(size_t) keep[(size_t) c]]);
			for (intptr_t i = 0; i < n; i++)
				loglik[(size_t) i * S + s] = pointwise_loglik_gaussian(y[i], fit[i], sigma);
		}
		compute_waic_from_loglik(model, loglik, n, S);
		compute_loo_from_loglik(model, loglik, n, S);
	}
	return true;
}

// ── Binomial and Poisson: the posterior mode (audit A5a-F6, F8) ──────
//
// The log posterior ℓ(β) − ½ (Cβ − m)'S⁻²(Cβ − m) is strictly concave for
// these canonical links and a proper normal prior, so it has a single
// maximum, also when the data are separated (the likelihood then rules out
// one side and the prior the other). Newton's method with step halving
// finds it: gradient X'(y − μ) − Λβ + Λμ₀, negative Hessian X'WX + Λ. It
// starts from the maximum-likelihood estimate or from the prior mean,
// whichever has the higher log posterior (the former is far out, but
// finite, on separated data).
bool glm_posterior_mode(const Family &fam, const FixedEffectPrior &fp, const Eigen::MatrixXd &Lambda,
                        const Eigen::VectorXd &Lambda_mu, const Eigen::Map<Matrix<double>> &Xm,
                        const ColVector<double> &y, const Eigen::VectorXd *off, const Eigen::VectorXd &beta_mle,
                        Eigen::VectorXd &beta, Eigen::MatrixXd &H, double &logpost)
{
	const intptr_t n = Xm.rows();
	auto eta_of = [&](const Eigen::VectorXd &b) {
		ColVector<double> e = Xm * b;
		if (off) e += *off;
		return e;
	};
	auto f_of = [&](const Eigen::VectorXd &b) {
		const ColVector<double> e = eta_of(b);
		const ColVector<double> mu = fam.linkinv(e);
		const double v = fam.loglik_at(y, e, mu) - fp.nll(b);
		return std::isfinite(v) ? v : -std::numeric_limits<double>::infinity();
	};
	auto derivs = [&](const Eigen::VectorXd &b, ColVector<double> &score, ColVector<double> &wt) {
		const ColVector<double> e = eta_of(b);
		if (fam.derivs_eta)
		{
			fam.derivs_eta(y, e, &score, &wt);
			return;
		}
		const ColVector<double> mu = fam.linkinv(e);
		const ColVector<double> me = fam.mu_eta(mu), v = fam.variance(mu);
		score.resize(n);
		wt.resize(n);
		for (intptr_t i = 0; i < n; i++)
		{
			const double vi = std::max(v[i], 1e-300);
			score[i] = (y[i] - mu[i]) * me[i] / vi;
			wt[i] = me[i] * me[i] / vi;
		}
	};

	Eigen::VectorXd prior_mean = Lambda.ldlt().solve(Lambda_mu);
	beta = prior_mean;
	double f = f_of(beta);
	if (beta_mle.allFinite())
	{
		const double f_mle = f_of(beta_mle);
		if (f_mle > f) { beta = beta_mle; f = f_mle; }
	}
	if (!std::isfinite(f)) return false;

	// λ² = g'H⁻¹g, the Newton decrement, is the squared length of the step in
	// posterior SD units (twice the predicted gain of the log posterior): it is
	// free of the scale of the data. Once it is small the step is taken whole
	// (near the mode the gain falls below the rounding of the log posterior,
	// and a line search could no longer see it); the search stops when it is
	// below 1e-14, a step of 1e-7 posterior SD, after which one more step
	// would move the mode by about 1e-14 SD (quadratic convergence).
	bool converged = false;
	ColVector<double> score, wt;
	double last_decrement = std::numeric_limits<double>::infinity();
	for (int it = 0; it < 200 && !converged; it++)
	{
		derivs(beta, score, wt);
		const Eigen::VectorXd grad = Xm.transpose() * score - Lambda * beta + Lambda_mu;
		H = Xm.transpose() * wt.asDiagonal() * Xm + Lambda;
		Eigen::LLT<Eigen::MatrixXd> llt(H);
		if (llt.info() != Eigen::Success) return false;
		const Eigen::VectorXd step = llt.solve(grad);
		const double decrement = grad.dot(step);
		if (!(decrement >= 0) || !std::isfinite(decrement)) return false;
		last_decrement = decrement;
		if (decrement < 1e-6)
		{
			beta += step;
			f = f_of(beta);
			if (decrement < 1e-14) converged = true;
			continue;
		}
		double t = 1.0;
		Eigen::VectorXd b_new = beta + step;
		double f_new = f_of(b_new);
		while (!(f_new >= f + 1e-4 * t * decrement) && t > 1e-12)
		{
			t *= 0.5;
			b_new = beta + t * step;
			f_new = f_of(b_new);
		}
		if (!(f_new >= f)) break;
		beta = b_new;
		f = f_new;
	}
	if (!converged && last_decrement < 1e-10) converged = true;
	if (!std::isfinite(f)) return false;
	derivs(beta, score, wt);
	H = Xm.transpose() * wt.asDiagonal() * Xm + Lambda;
	logpost = f;
	return converged;
}

// ── Binomial and Poisson: WAIC and LOO from weighted draws ───────────
//
// The log posterior and the pointwise log-likelihoods of a binomial or Poisson model without hyperparameters at many
// draws of its coefficients, by blocks of draws and of observations: a matrix product gives the linear predictors of
// a block, and the log-likelihoods are computed on whole columns (vectorized exp and log1p). The blocks are spread
// over the threads; their limits do not depend on the number of threads, and neither do the results.
//
// The log-likelihoods of the observations are not kept: those that WAIC and LOO need are computed again, a block
// of observations at a time (rows()), from blocks with the same limits, so that they are the same numbers. Until
// 2027-01-02 they were stored as the log posterior was computed, a matrix of one row per observation and one
// column per draw: 160 MB for 5000 rows and 4000 draws, which is why models with more rows could not have these
// draws, and 8 GB for a million rows and the 1000 draws of the normal approximation.
class GlmDrawEvaluator
{
public:
	static constexpr intptr_t DRAWS = 256, ROWS = 32;

	// Scratch of fill(): the log-likelihoods of a block, a column per observation.
	struct Scratch
	{
		Eigen::MatrixXd E = Eigen::MatrixXd(DRAWS, ROWS);
		Eigen::ArrayXd tmp = Eigen::ArrayXd(DRAWS);
	};

	GlmDrawEvaluator(bool binomial, const FixedEffectPrior &fp, const Eigen::Map<Matrix<double>> &X, const ColVector<double> &y,
	                 const Eigen::VectorXd &off)
		: m_binomial(binomial), m_fp(fp), m_Xt(X.transpose()), m_y(y), m_off(off), m_constant(Eigen::VectorXd::Zero(y.size())),
		  m_prior_constant(fp.nll(Eigen::VectorXd::Zero(X.cols()).eval()) - 0.5 * fp.quad(Eigen::VectorXd::Zero(X.cols()).eval()))
	{
		if (!binomial)
			for (intptr_t i = 0; i < y.size(); i++) m_constant[i] = log_gamma(y[i] + 1.0);
	}

	intptr_t nobs() const { return m_Xt.cols(); }

	// lp[t]: the log posterior at row t of `draws`, without the log-likelihood of observation `left_out` (-1: none),
	// which goes to left_out_ll; -infinity where it is not finite.
	void operator()(const Eigen::MatrixXd &draws, Eigen::VectorXd &lp, intptr_t left_out = -1, double *left_out_ll = nullptr) const
	{
		const intptr_t T = draws.rows(), n = m_Xt.cols();
		const double inf = std::numeric_limits<double>::infinity();
		lp.resize(T);
		const int threads = (double) n * (double) T > 2e5 ? stats_threads() : 1;
		for_each_index(threads, (T + DRAWS - 1) / DRAWS, [&](intptr_t block) {
			const intptr_t t0 = block * DRAWS, B = std::min(DRAWS, T - t0);
			Scratch scratch;
			Eigen::ArrayXd total = Eigen::ArrayXd::Zero(B);
			for (intptr_t i0 = 0; i0 < n; i0 += ROWS)
			{
				const intptr_t R = std::min(ROWS, n - i0);
				fill(draws, t0, B, i0, R, scratch);
				for (intptr_t r = 0; r < R; r++)
				{
					const auto e = scratch.E.col(r).head(B).array();
					if (i0 + r == left_out) Eigen::Map<Eigen::ArrayXd>(left_out_ll + t0, B) = e;
					else total += e;
				}
			}
			for (intptr_t t = 0; t < B; t++)
			{
				const double v = total[t] - m_prior_constant - 0.5 * m_fp.quad(draws.row(t0 + t));
				lp[t0 + t] = std::isfinite(v) ? v : -inf;
			}
		});
	}

	// The log-likelihoods of the R observations from i0 (R at most ROWS, i0 a multiple of ROWS) at every row of
	// `draws`, in `out` (R × the number of draws, the draws of an observation together).
	void rows(const Eigen::MatrixXd &draws, intptr_t i0, intptr_t R, double *out, Scratch &scratch) const
	{
		const intptr_t S = draws.rows();
		for (intptr_t t0 = 0; t0 < S; t0 += DRAWS)
		{
			const intptr_t B = std::min(DRAWS, S - t0);
			fill(draws, t0, B, i0, R, scratch);
			for (intptr_t r = 0; r < R; r++) Eigen::Map<Eigen::ArrayXd>(out + r * S + t0, B) = scratch.E.col(r).head(B).array();
		}
	}

	// Those of observation i alone, in `out` (one value per draw): its block is computed whole, as in rows().
	void row(const Eigen::MatrixXd &draws, intptr_t i, double *out, Scratch &scratch) const
	{
		const intptr_t S = draws.rows(), i0 = i / ROWS * ROWS, R = std::min(ROWS, m_Xt.cols() - i0);
		for (intptr_t t0 = 0; t0 < S; t0 += DRAWS)
		{
			const intptr_t B = std::min(DRAWS, S - t0);
			fill(draws, t0, B, i0, R, scratch);
			Eigen::Map<Eigen::ArrayXd>(out + t0, B) = scratch.E.col(i - i0).head(B).array();
		}
	}

private:
	// The log-likelihoods of the R observations from i0 at the B draws from t0: column r of scratch.E, its first B
	// values, for observation i0 + r.
	void fill(const Eigen::MatrixXd &draws, intptr_t t0, intptr_t B, intptr_t i0, intptr_t R, Scratch &scratch) const
	{
		const intptr_t n = m_Xt.cols();
		scratch.E.topLeftCorner(B, R).noalias() = draws.middleRows(t0, B) * m_Xt.middleCols(i0, R);
		auto tmp = scratch.tmp.head(B);
		for (intptr_t r = 0; r < R; r++)
		{
			const intptr_t i = i0 + r;
			auto e = scratch.E.col(r).head(B).array();
			if (m_off.size() == n) e += m_off[i];
			const double yi = m_y[i];
			if (m_binomial)
			{
				// -y log(1 + exp(-eta)) - (1 - y) log(1 + exp(eta))
				tmp = (-e.abs()).exp().log1p();
				e = yi * e.min(0.0) - (1.0 - yi) * e.max(0.0) - tmp;
			}
			else
			{
				tmp = e.exp();
				e = yi * e - tmp - m_constant[i];
			}
		}
	}

	bool m_binomial;
	const FixedEffectPrior &m_fp;
	Eigen::MatrixXd m_Xt;
	const ColVector<double> &m_y;
	const Eigen::VectorXd &m_off;
	Eigen::VectorXd m_constant;
	double m_prior_constant;
};

// Standardized draws of a p-dimensional t with DF degrees of freedom, a row each, in antithetic pairs.
void standard_t_draws(NormalStream &normal_draw, int df, Eigen::MatrixXd &u)
{
	const intptr_t T = u.rows(), p = u.cols();
	for (intptr_t t = 0; t < T; t += 2)
	{
		for (intptr_t j = 0; j < p; j++) u(t, j) = normal_draw();
		double chi2 = 0;
		for (int c = 0; c < df; c++) { const double e = normal_draw(); chi2 += e * e; }
		u.row(t) *= 1.0 / std::sqrt(chi2 / (double) df);
		if (t + 1 < T) u.row(t + 1) = -u.row(t);
	}
}

// The upper triangular A with A A' = V (see bayesian_adjust).
bool upper_cholesky(const Eigen::MatrixXd &V, Eigen::MatrixXd &A)
{
	Eigen::LLT<Eigen::MatrixXd> llt(V.reverse());
	if (llt.info() != Eigen::Success) return false;
	A = Eigen::MatrixXd(llt.matrixL()).reverse();
	return true;
}

// WAIC and LOO of a binomial or Poisson model without hyperparameters from S draws of its coefficients, a row of
// `draws` each: the computations of compute_waic_from_loglik and compute_loo_from_loglik (their kernels waic_row
// and loo_row), without the matrix of the log-likelihoods. These are computed ROWS observations at a time
// (GlmDrawEvaluator::rows) and used at once, so that the memory is that of the draws of 32 observations per thread
// (1 MB for 4000 draws) whatever the number of rows. waic_log_weight and loo_log_weight: the logarithms of the
// weights of the draws for each criterion, as in those functions (null: draws of the posterior itself).
//
// The Monte Carlo error of LOO-IC needs the sums of the ratios of every observation by batch of draws (LooBatches),
// added in the order of the observations: they are kept for REGION observations at a time (16 MB), which the
// threads share, and added once the region is done, so that the result depends neither on the number of threads nor
// on the size of a region. `batches`, if given, receives these sums, for a caller that replaces the values of some
// observations (glm_weighted_waic_loo).
//
// elpd_loo_i = log(Σ_s r_is p_is / Σ_s r_is), r the smoothed ratios: a batch of draws moves it by its share of the
// numerator minus its share of the denominator. LooBatches takes the weights of the draws for the numerator, which
// is r_is p_is without the smoothing of the tail. Here the numerators themselves are summed by batch (loo_row):
// the largest ratios of an observation whose likelihood hardly varies over the draws, as in a cell with thousands
// of rows, are those of the draws with the largest weights, the same ones for all these observations, and the
// smoothing moves them in the same way, so that the difference between the weights and the numerators added up
// over the rows. With one event in 20 rows beside a cell of n - 20 rows (test_glm_cells.phon), the error so
// computed was 0.76, 1.7 and 6.1 for 2000, 5000 and 20,000 rows, while LOO-IC is within 0.16 of the exact value at
// each size. With the numerators it is 0.14 at each size, for an SD of LOO-IC of 0.11 over 24 seeds of the draws;
// on five other models, 0.05 to 0.08 for SDs of 0.05 to 0.06 (the weights gave 0.07 to 1.4).

void glm_waic_loo_by_rows(Model &model, const GlmDrawEvaluator &evaluate, const Eigen::MatrixXd &draws,
                          const double *waic_log_weight, const double *loo_log_weight, LooBatches *batches = nullptr)
{
	constexpr intptr_t ROWS = GlmDrawEvaluator::ROWS, B = LooBatches::COUNT, REGION = 512 * ROWS;
	const intptr_t n = evaluate.nobs(), S = draws.rows(), M = psis_tail_length(S);
	if (n < 1 || S < 2) return;
	const bool loo = S > M;   // otherwise the LOO fields stay NaN, as in compute_loo_from_loglik

	std::vector<double> lppd_i((size_t) n), pwaic_i((size_t) n), elpd_loo((size_t) n), pk((size_t) n);
	std::vector<double> w;
	const double w_sq = waic_log_weight ? waic_draw_weights(waic_log_weight, S, w) : 0.0;
	LooBatches local;
	LooBatches &sums = batches ? *batches : local;
	sums = LooBatches();

	struct Lane
	{
		std::vector<double> ll;   // ROWS × S
		LooScratch loo;
		GlmDrawEvaluator::Scratch eval;
	};
	const intptr_t region = std::min(n, REGION);
	std::vector<Lane> lanes((size_t) for_each_index_lanes(stats_threads(), (region + ROWS - 1) / ROWS));
	for (auto &l : lanes)
	{
		l.ll.resize((size_t) (ROWS * S));
		if (loo) l.loo = LooScratch(S, M);
	}
	// The ratios of each observation of the region, summed by batch (two halves), and the numerators.
	Eigen::ArrayXXd batch_r(2 * B, region), batch_v(2 * B, region);

	for (intptr_t first = 0; first < n; first += REGION)
	{
		const intptr_t count = std::min(REGION, n - first);
		batch_r.leftCols(count).setZero();
		batch_v.leftCols(count).setZero();
		for_each_index_on(stats_threads(), (count + ROWS - 1) / ROWS, [&](int lane, intptr_t block) {
			Lane &l = lanes[(size_t) lane];
			const intptr_t i0 = first + block * ROWS, R = std::min(ROWS, first + count - i0);
			evaluate.rows(draws, i0, R, l.ll.data(), l.eval);
			for (intptr_t r = 0; r < R; r++)
			{
				const intptr_t i = i0 + r;
				const double *row = l.ll.data() + r * S;
				waic_row(row, S, waic_log_weight ? w.data() : nullptr, w_sq, lppd_i[(size_t) i], pwaic_i[(size_t) i]);
				if (loo)
					elpd_loo[(size_t) i] = loo_row(row, S, M, loo_log_weight, l.loo, pk[(size_t) i], batch_r.col(i - first),
					                               batch_v.col(i - first).data());
			}
		});
		for (intptr_t i = 0; loo && i < count; i++)
		{
			double r[B], v[B];
			loo_batch_sums(batch_r.col(i), r);
			loo_batch_sums(batch_v.col(i), v);
			sums.add(r, v);   // without effect for an observation whose sums are 0
		}
	}

	set_waic_totals(model, lppd_i, pwaic_i);
	if (!loo) return;
	model.pareto_k_threshold = pareto_k_threshold(S);
	model.elpd_loo_i.resize(n);
	model.pareto_k.resize(n);
	for (intptr_t i = 0; i < n; i++)
	{
		model.elpd_loo_i[i] = elpd_loo[(size_t) i];
		model.pareto_k[i] = pk[(size_t) i];
	}
	set_loo_totals(model);
	model.mcse_loo = std::isfinite(model.loo_ic) ? sums.error() : std::numeric_limits<double>::quiet_NaN();
}

// WAIC and LOO of a binomial or Poisson model without hyperparameters, from
// the draws of bayesian_adjust: T draws of β from a multivariate t, and
// log_w the logarithm of the posterior density over that of the t, up to a
// constant. Their pointwise log-likelihoods are computed by blocks of rows
// (glm_waic_loo_by_rows). Returns false, with the model untouched, if there
// are too few of them.
//
// The criteria were computed from 1000 draws of N(β̂ + δ, Σ), taken as draws
// of the posterior: they were those of the normal approximation. On a small
// or sparse sample the posterior has a longer tail on the side of the rarer
// outcome, and LOO-IC was too low, with a low Pareto k, which only measures
// the tail of 1/p(y_i | β) over the draws it is given (external review,
// 2026-12-20: y ~ 1 with one success in ten, LOO-IC 8.58 and k 0.23 for an
// exact 11.69; the error is about -0.1 with ten successes in a hundred).
// With the weights, the draws stand for the posterior itself: WAIC takes
// weighted means and variances (weights truncated as for the coefficients),
// and LOO smooths the ratios w_s / p(y_i | β_s), whose k now tells whether
// the draws reach the posterior without observation i.
//
// They do not when that posterior is far from the posterior: an observation
// which is the only one of its kind (the single success of a cell), without
// which the data are separated and the posterior rests on the prior, many
// SDs away. For the observations whose k is above the threshold, at most
// MAX_REFITS of them (the highest k first), the posterior without the
// observation is sampled in its turn: a t at the mean and with the
// covariance of the weighted draws, drawn again up to four times while
// fewer than half of the draws count (as for separated data in
// bayesian_adjust), and elpd_i = log E[p(y_i | β)] over these draws, with
// the k of their weights. The result replaces the first one if its k is
// lower. The priors are those of the fit: the default ones, scaled to the
// response, are not recomputed without the observation.
//
// The Monte Carlo error of LOO-IC (mcse_loo) follows: the ratios of a
// replaced observation leave the batches of the first draws, and the error of
// its own draws, which do not depend on the others (a stream per
// observation), is added in quadrature. It is the error of the ratio
// Σ w p(y_i | β) / Σ w over batches of these draws, as LooBatches has it for
// the first ones. Until 2027-01-02 the error was left as the first draws
// gave it, with the ratios of an observation that they do not reach.
bool glm_weighted_waic_loo(Model &model, const GlmDrawEvaluator &evaluate, const Eigen::MatrixXd &draws,
                           const Eigen::VectorXd &log_w, double ess)
{
	const double inf = std::numeric_limits<double>::infinity();
	const intptr_t n = model.nobs, p = model.nfixed, T = draws.rows();
	// Half of the 1000 draws of the normal approximation: with many
	// coefficients the t and the normal posterior of a large sample differ
	// enough for fewer draws to count (40 % for 50 coefficients).
	constexpr double MIN_ESS = 500.0;
	if (T < 1000 || draws.cols() != p || log_w.size() != T || !(ess >= MIN_ESS)) return false;

	// WAIC: weights truncated at their mean times √T (Ionides 2008).
	LooBatches batches;
	{
		const double mx = log_w.maxCoeff();
		Eigen::VectorXd W = (log_w.array() - mx).exp();
		W /= W.sum();
		W = W.cwiseMin(std::sqrt((double) T) / (double) T);
		std::vector<double> lw((size_t) T);
		for (intptr_t t = 0; t < T; t++) lw[(size_t) t] = W[t] > 0 ? std::log(W[t]) : -inf;
		glm_waic_loo_by_rows(model, evaluate, draws, lw.data(), log_w.data(), &batches);
	}
	if (model.pareto_k.size() != n) return true;

	// The observations whose ratios have a heavy tail, the heaviest first.
	std::vector<intptr_t> flagged;
	for (intptr_t i = 0; i < n; i++)
		if (!(model.pareto_k[i] <= model.pareto_k_threshold)) flagged.push_back(i);
	if (flagged.empty()) return true;
	std::stable_sort(flagged.begin(), flagged.end(), [&](intptr_t a, intptr_t b) { return model.pareto_k[a] > model.pareto_k[b]; });
	constexpr size_t MAX_REFITS = 20;
	constexpr int MAX_PASSES = 4;
	constexpr double DF = 5.0;
	constexpr intptr_t BATCHES = LooBatches::COUNT;
	if (flagged.size() > MAX_REFITS) flagged.resize(MAX_REFITS);

	const intptr_t Tr = 2 * std::max<intptr_t>(500, T / 8);   // a quarter of the draws
	const intptr_t Mr = psis_tail_length(Tr);
	const double threshold = std::min(model.pareto_k_threshold, pareto_k_threshold(Tr));

	// Mean and covariance of the rows of B under the weights exp(l), l
	// relative to its maximum.
	auto moments = [&](const Eigen::MatrixXd &B, const std::vector<double> &l, Eigen::VectorXd &m, Eigen::MatrixXd &V) {
		Eigen::VectorXd W(B.rows());
		for (intptr_t t = 0; t < B.rows(); t++) W[t] = std::exp(l[(size_t) t]);
		W /= W.sum();
		m = B.transpose() * W;
		const Eigen::MatrixXd c = B.rowwise() - m.transpose();
		V = c.transpose() * W.asDiagonal() * c;
		V = 0.5 * (V + V.transpose()).eval();
	};

	std::vector<double> new_k(flagged.size()), new_elpd(flagged.size()), new_error(flagged.size(), 0.0);
	std::vector<char> better(flagged.size(), 0);
	// The ratios of each of them by batch of the first draws and their numerators, as loo_row summed them.
	std::vector<double> first_r(flagged.size() * (size_t) BATCHES, 0.0), first_v(flagged.size() * (size_t) BATCHES, 0.0);
	for (size_t f = 0; f < flagged.size(); f++) new_k[f] = model.pareto_k[flagged[f]];
	for_each_index(stats_threads(), (intptr_t) flagged.size(), [&](intptr_t f) {
		const intptr_t i = flagged[(size_t) f];
		// Draws of its own, so that the result does not depend on the other observations.
		NormalStream normal_draw(mix_seeds(20261227u, (std::uint32_t) i));
		std::vector<double> lw((size_t) T), exc((size_t) psis_tail_length(T)), lwr((size_t) Tr), excr((size_t) Mr), ll((size_t) T);
		std::vector<intptr_t> order((size_t) T), orderr((size_t) Tr);
		Eigen::MatrixXd u(Tr, p), D(Tr, p);
		Eigen::VectorXd lli(Tr), lp(Tr);
		// The posterior without observation i, as the first draws see it.
		{
			GlmDrawEvaluator::Scratch scratch;
			evaluate.row(draws, i, ll.data(), scratch);
		}
		double mx = -inf;
		for (intptr_t t = 0; t < T; t++)
		{
			lw[(size_t) t] = log_w[t] == -inf ? -inf : log_w[t] - ll[(size_t) t];
			mx = std::max(mx, lw[(size_t) t]);
		}
		if (!std::isfinite(mx)) return;
		for (intptr_t t = 0; t < T; t++) lw[(size_t) t] -= mx;
		psis_smooth_tail(lw, order, exc, (intptr_t) exc.size());
		{
			double top = -inf, top_v = -inf;
			for (intptr_t t = 0; t < T; t++)
			{
				top = std::max(top, lw[(size_t) t]);
				top_v = std::max(top_v, lw[(size_t) t] + ll[(size_t) t]);
			}
			double *r = first_r.data() + (size_t) f * (size_t) BATCHES, *v = first_v.data() + (size_t) f * (size_t) BATCHES;
			for (intptr_t t = 0; t < T; t++)
			{
				if (!(lw[(size_t) t] > -inf)) continue;
				r[(t / 2) % BATCHES] += std::exp(lw[(size_t) t] - top);
				v[(t / 2) % BATCHES] += std::exp(lw[(size_t) t] + ll[(size_t) t] - top_v);
			}
		}
		Eigen::VectorXd m;
		Eigen::MatrixXd V, A;
		moments(draws, lw, m, V);

		double best_k = new_k[(size_t) f];
		for (int pass = 0; pass < MAX_PASSES; pass++)
		{
			if (!m.allFinite() || !upper_cholesky(V, A)) break;
			standard_t_draws(normal_draw, (int) DF, u);
			D.noalias() = u * A.transpose();
			D.rowwise() += m.transpose();
			evaluate(D, lp, i, lli.data());
			double top = -inf;
			for (intptr_t t = 0; t < Tr; t++)
			{
				const double log_q = -0.5 * (DF + (double) p) * std::log1p(u.row(t).squaredNorm() / DF);
				lwr[(size_t) t] = std::isfinite(lp[t]) && std::isfinite(lli[t]) ? lp[t] - log_q : -inf;
				top = std::max(top, lwr[(size_t) t]);
			}
			if (!std::isfinite(top)) break;
			double s1 = 0, s2 = 0;
			for (intptr_t t = 0; t < Tr; t++)
			{
				lwr[(size_t) t] -= top;
				const double w = std::exp(lwr[(size_t) t]);
				s1 += w;
				s2 += w * w;
			}
			const double ess_r = s1 * s1 / s2;
			const double k = psis_smooth_tail(lwr, orderr, excr, Mr);
			// elpd_i = log(Σ w p(y_i | β) / Σ w); the largest lwr is 0.
			double max_v = -inf;
			for (intptr_t t = 0; t < Tr; t++)
				if (lwr[(size_t) t] > -inf) max_v = std::max(max_v, lwr[(size_t) t] + lli[t]);
			double sum_w = 0, sum_v = 0;
			// The same sums by batch of draws, two antithetic draws together, for the error of the ratio.
			double batch_w[BATCHES] = {}, batch_v[BATCHES] = {};
			for (intptr_t t = 0; t < Tr; t++)
			{
				if (!(lwr[(size_t) t] > -inf)) continue;
				const double w = std::exp(lwr[(size_t) t]), v = std::exp(lwr[(size_t) t] + lli[t] - max_v);
				sum_w += w;
				sum_v += v;
				batch_w[(t / 2) % BATCHES] += w;
				batch_v[(t / 2) % BATCHES] += v;
			}
			const double elpd = max_v + std::log(sum_v) - std::log(sum_w);
			if (std::isfinite(elpd) && k < best_k)
			{
				best_k = k;
				new_k[(size_t) f] = k;
				new_elpd[(size_t) f] = elpd;
				better[(size_t) f] = 1;
				// elpd_i = log Σ v − log Σ w: in LooBatches, v has the part of the weights and w that of the ratios.
				LooBatches own;
				own.add(batch_w, batch_v);
				new_error[(size_t) f] = own.error();
			}
			if (ess_r >= 0.5 * (double) Tr && k <= threshold) break;
			if (pass + 1 < MAX_PASSES) moments(D, lwr, m, V);
		}
	});
	bool changed = false;
	double own_errors = 0.0;
	for (size_t f = 0; f < flagged.size(); f++)
	{
		if (!better[f]) continue;
		model.pareto_k[flagged[f]] = new_k[f];
		model.elpd_loo_i[flagged[f]] = new_elpd[f];
		batches.remove(first_r.data() + f * (size_t) BATCHES, first_v.data() + f * (size_t) BATCHES);
		own_errors += new_error[f] * new_error[f];
		changed = true;
	}
	if (changed)
	{
		set_loo_totals(model);
		model.mcse_loo = std::isfinite(model.loo_ic) ? std::hypot(batches.error(), std::sqrt(own_errors))
		                                            : std::numeric_limits<double>::quiet_NaN();
	}
	return true;
}

// The fit at the posterior means of the coefficients and of the residual SD: fitted values, residuals, rse, R²,
// log-likelihood and the criteria that derive from it, residual deviance. The fit leaves those of the maximum likelihood
// estimate, which the report, the residual plots, the scaled residuals and the check of the scale of the priors
// (fitting.cpp) took for those of the posterior. The engines of the other Bayesian models evaluate them at their
// estimates too. The null deviance depends on the data only. R² is that of lm() (regression.cpp): it is negative
// if the priors hold the model further from the data than their mean is.
void set_fit_to_posterior(Model &model)
{
	const Family fam = Family::from_name(model.family);
	const intptr_t n = model.nobs, p = model.nfixed;
	model.compute_fitted(fam.linkinv);
	Eigen::Map<const Eigen::VectorXd> residuals(model.residuals.data(), n);

	if (model.is_gaussian())
	{
		if (model.hyper_posterior_mean.size() == 1) model.rse = model.hyper_posterior_mean[0];
		Eigen::VectorXd y = Eigen::Map<const Eigen::VectorXd>(model.y.data(), n);
		if (!model.offset.empty()) y -= Eigen::Map<const Eigen::VectorXd>(model.offset.data(), n);
		const double rss = residuals.squaredNorm();
		model.r2 = 1.0 - rss / (y.array() - y.mean()).square().sum();
		model.adj_r2 = 1.0 - (1.0 - model.r2) * (double(n - 1) / double(n - p));
		if (!(model.rse > 0)) return;
		const double var = model.rse * model.rse;
		model.loglik = -0.5 * (double(n) * (LOG_2PI + std::log(var)) + rss / var);
	}
	else
	{
		Eigen::Map<const ColVector<double>> b(model.beta.data(), p), y(model.y.data(), n), mu(model.fitted.data(), n);
		ColVector<double> eta = Eigen::Map<const Matrix<double>>(model.X.data(), n, p) * b;
		if (!model.offset.empty()) eta += Eigen::Map<const ColVector<double>>(model.offset.data(), n);
		model.loglik = fam.loglik_at(y, eta, mu);
	}
	model.residual_deviance = model.family == "binomial" ? -2.0 * model.loglik : residual_deviance(model.y, model.fitted, fam);
	model.compute_information_criteria();
}

} // namespace


void bayesian_adjust(Model &model, const PriorSpec &priors)
{
	const intptr_t p = model.beta.size();
	const intptr_t n = model.nobs;
	const bool have_design = p > 0 && model.nfixed == p && !model.X.empty() && model.X.ndim() == 2
	                         && model.X.nrow() == n && model.X.ncol() == p && model.y.size() == n
	                         && model.vcov.nrow() == p && model.vcov.ncol() == p;
	const bool family_ok = model.family == "gaussian" || model.family == "binomial" || model.family == "poisson";
	if (!have_design || !family_ok || !model.random_effects.empty())
	{
		legacy_adjust(model, priors);
		return;
	}

	// The fixed-effect prior: precision Λ = C'S⁻²C and Λμ₀ (FixedEffectPrior).
	const FixedEffectPrior fp = resolve_fixed_prior(priors, model.coef_names, p);
	Eigen::MatrixXd Lambda = Eigen::MatrixXd::Zero(p, p);
	Eigen::VectorXd Lambda_mu = Eigen::VectorXd::Zero(p);
	fp.for_each_term([&](intptr_t k, intptr_t l, double v) { Lambda(k, l) += v; },
	                 [&](intptr_t k, double v) { Lambda_mu[k] += v; });

	Eigen::Map<Matrix<double>> Xm(const_cast<double *>(model.X.data()), n, p);
	Eigen::VectorXd off;
	if (!model.offset.empty() && model.offset.size() == n)
		off = Eigen::Map<const Eigen::VectorXd>(model.offset.data(), n);

	if (model.family == "gaussian")
	{
		Eigen::VectorXd y = Eigen::Map<const Eigen::VectorXd>(model.y.data(), n);
		if (off.size() == n) y -= off;
		if (!gaussian_posterior(model, priors, fp, Lambda, Lambda_mu, Xm, y))
		{
			legacy_adjust(model, priors);
			set_fit_to_posterior(model);
			return;
		}
		set_fit_to_posterior(model);
		model.estimation = Estimation::Bayesian;
		model.priors = priors;
		return;
	}

	// ── Binomial, Poisson ──
	const Family fam = Family::from_name(model.family);
	Eigen::Map<ColVector<double>> ym(const_cast<double *>(model.y.data()), n);
	const ColVector<double> y = ym;
	Eigen::VectorXd beta_mle(p);
	for (intptr_t j = 0; j < p; j++) beta_mle[j] = model.beta[j];
	Eigen::VectorXd beta_map;
	Eigen::MatrixXd H;
	double logpost = 0.0;
	const bool converged = glm_posterior_mode(fam, fp, Lambda, Lambda_mu, Xm, y, off.size() == n ? &off : nullptr,
	                                          beta_mle, beta_map, H, logpost);
	if (beta_map.size() != p || !beta_map.allFinite())
	{
		legacy_adjust(model, priors);
		set_fit_to_posterior(model);
		return;
	}
	if (!converged)
	{
		model.converged = false;
		String w("The search for the posterior mode did not converge.");
		if (!model.fit_warning.empty()) w.append(String("\n") + model.fit_warning);
		model.fit_warning = std::move(w);
	}
	Eigen::LDLT<Eigen::MatrixXd> ldlt(H);
	const Eigen::MatrixXd Sigma = ldlt.solve(Eigen::MatrixXd::Identity(p, p));

	// Simplified Laplace correction of the mean (Tierney & Kadane 1986; Rue,
	// Martino & Chopin 2009, §3.2.2), at the mode: expanding the log
	// posterior to third order around β̂ and integrating against the normal
	// approximation N(β̂, Σ) gives the mean β̂ + δ,
	//
	//   δ = ½ Σ_i ℓ'''(η̂_i) (Σ x_i)(x_i'Σx_i) = A'(½ ℓ''' ∘ σ²_η),  A = XΣ,
	//
	// (for the SD and the interval, see below). Checked against the
	// exact posterior (two-dimensional quadrature) on 13 data sets, from 200
	// observations to complete separation: the mean is closer to the exact
	// mean than β̂ in every case, by a factor 3 to 100, and so are the bounds
	// of the interval, but for one bound within 0.005 SD (B17 hand-over).
	//
	// δ is a first-order term: once it is of the order of the SD it no longer
	// describes the posterior. With separated data and a wide prior it grows
	// with the prior (N(0, 1000) on 22 separated observations: δ = 24 SD, a
	// mean of 8159 for an exact 1244 with SD 648). The whole vector δ is
	// therefore scaled down, direction kept, so that no |δ_j| exceeds
	// MAX_SKEW_SHIFT SDs at the mode. On 54 coefficients of separated binary
	// data and Poisson levels with zeros only, priors N(0, 10) to N(0, 1000),
	// the bound 2.5 gives the smallest worst error of the mean, 0.68 exact SD
	// (2: 0.88; 3: 0.83; without it: 51), and every mean inside the exact 95%
	// interval; it never binds where δ is reliable (at most 1.8 SD on the 13
	// data sets above, the separated ones with the default priors included).
	// Since 2027-01-02 the mean of the weighted draws takes the place of
	// β̂ + δ wherever they are kept (below): β̂ + δ, and its bound, remain the
	// mean of the fits whose normal approximation is kept, those of more than
	// 5000 rows with a posterior close to normal and those whose draws cannot
	// be used.
	const ColVector<double> eta_hat = [&] { ColVector<double> e = Xm * beta_map; if (off.size() == n) e += off; return e; }();
	const ColVector<double> mu_hat = fam.linkinv(eta_hat);
	Eigen::VectorXd beta_post = beta_map;
	// ── The normal approximation or the weighted draws (below)
	//
	// Until 2027-01-02 the draws were made up to 5000 rows and the normal
	// approximation N(β̂ + δ, Σ) kept beyond, whatever the data. In
	// y ~ 0 + a + b, a and b the indicators of two sets of rows, the posterior
	// of a cannot depend on the rows of b; with one event in the 20 rows of a,
	// its SD was 1.136 and its lower bound -5.947 at 5000 rows, 0.957 and
	// -5.100 at 5001 (exact: 1.138 and -5.922), without a warning (external
	// review, 2027-01-02). The choice now follows the posterior: above 5000
	// rows the draws are made if the normal approximation is predicted to
	// miss a bound of a 95% interval by more than NORMAL_BOUND_ERROR posterior
	// SDs, which is the accuracy asked of it, not a constant fitted to data.
	//
	// The prediction is an expansion at the mode. For a linear function l'β,
	// with a_i the covariance of η_i and l'β under N(β̂, Σ) over the SD of
	// l'β, and σ²_i = x_i'Σx_i, the log posterior expanded to fourth order
	// gives, in units of that SD,
	//
	//   third cumulant        g = Σ_i ℓ'''_i a_i³
	//   change of variance    v = ½ Σ_i ℓ''''_i σ²_i a_i² + g²
	//   fourth cumulant       k = Σ_i ℓ''''_i a_i⁴ + 3g²
	//
	// (the terms in g² are those of the squared third derivatives in one
	// dimension; in several, they also involve the other directions, at the
	// cost of p products X'DX, and are left to the fitted values below). The
	// Cornish–Fisher expansion of the quantile z of the 95% interval then
	// puts the bounds of N(β̂ + δ, Σ), whose mean is right to this order, off
	// by |g|(z² − 1)/6, the same way for both, and by
	// zv/2 + k(z³ − 3z)/24 − g²(2z³ − 5z)/36, in opposite ways: the error of
	// the worse bound is the sum of their absolute values.
	//
	// Against exact posteriors (2027-01-02; one-dimensional quadrature): 1184
	// cells of 20 to 2000 rows with 0 to all events, binomial and Poisson,
	// under N(0, 2.5²) to N(0, 20²). Where the prediction is between 0.02 and
	// 0.2 SD (601 cells), the error of the worse bound is 0.99 to 1.04 times
	// the prediction. The 250 cells with a prediction of at most 0.05 have
	// their worse bound at most 0.0504 SD off, their SD at most 1.7 % low and
	// their mean within 0.0004 SD. By the formula, they are the Poisson cells
	// with about 110 events or more and the binomial cells of 23 rows or more
	// if the two outcomes are as frequent, of more rows otherwise (in the
	// panel: 125 events and 30 rows; 100 events and 20 rows take the draws).
	// The third-order shift alone, |δ_j| / SD, which is half of g, is no
	// screen: a binomial cell with 10 events in 20 rows has none, by
	// symmetry, and an SD 2.4 % low with bounds 0.055 SD off; among the cells
	// with a shift below 0.05 SD, one with 8 events in 20 rows has a bound
	// 0.106 SD off.
	//
	// The coefficients are not the only functions that a fit reports. The
	// coefficient of a level of a factor is a difference from the reference
	// level, whose variance dilutes its skewness, while the fitted value of
	// that level, which the marginal means and the predictions report, has it
	// whole. On 140 designs with correlated columns (an intercept, a
	// predictor with seven values, the indicator of a level of 20 to 640 rows
	// among its upper values, 400 to 20,000 rows; three-dimensional
	// quadrature), a screen on the three coefficients left 36 designs to the
	// normal approximation, with a coefficient bound up to 0.054 SD off and
	// the bound of a fitted value of the rare level up to 0.10 SD off. The
	// prediction is therefore also made for the fitted values of
	// FITTED_VALUES observations, the most exposed ones (see below): 29
	// designs are then left, with coefficient bounds at most 0.046 SD off,
	// SDs at most 0.65 % low, and the bounds of their three most exposed
	// fitted values at most 0.047 SD off (0.995 to 1.06 times the prediction
	// over 108 fitted values). The engine itself on the 60 designs with
	// 20,000 rows: 19 keep the normal approximation (worst bound 0.046 SD,
	// worst SD 0.65 %), 41 take the draws (worst bound 0.045 SD, the noise of
	// 16,000 draws).
	//
	// FITTED_VALUES bounds the cost (a product with X each): the fitted values
	// of a cell are all the same one, and the candidates are taken one cell
	// after the other, so that 16 of them reach the 16 most exposed cells.
	constexpr double NORMAL_BOUND_ERROR = 0.05;
	constexpr int FITTED_VALUES = 16;
	double bound_error = std::numeric_limits<double>::infinity();
	intptr_t bound_error_at = 0;       // the coefficient with the largest predicted error, or
	intptr_t bound_error_row = -1;     // the observation whose fitted value has it
	if (fam.loglik_d3)
	{
		const ColVector<double> ell3 = fam.loglik_d3(y, mu_hat, eta_hat);
		const Eigen::MatrixXd A = Xm * Sigma;
		Eigen::VectorXd s(n), var_eta(n);
		for (intptr_t i = 0; i < n; i++)
		{
			var_eta[i] = Xm.row(i).dot(A.row(i));
			s[i] = 0.5 * ell3[i] * var_eta[i];
		}
		Eigen::VectorXd delta = A.transpose() * s;
		const Eigen::VectorXd whole_delta = delta;
		constexpr double MAX_SKEW_SHIFT = 2.5;
		double ratio = 0.0;
		for (intptr_t j = 0; j < p; j++) ratio = std::max(ratio, std::abs(delta[j]) / std::sqrt(std::max(Sigma(j, j), 1e-300)));
		if (ratio > MAX_SKEW_SHIFT) delta *= MAX_SKEW_SHIFT / ratio;
		if (delta.allFinite()) beta_post += delta;

		// The fourth derivative of the log-likelihood in η over the second one: 1 − 6μ(1 − μ) (Bernoulli), 1 (Poisson).
		const Eigen::ArrayXd mu = mu_hat.array();
		const bool bernoulli = model.family == "binomial";
		const Eigen::ArrayXd ratio4 = bernoulli ? Eigen::ArrayXd(1.0 - 6.0 * mu * (1.0 - mu)) : Eigen::ArrayXd::Ones(n);
		const Eigen::ArrayXd ell4 = bernoulli ? Eigen::ArrayXd(-(mu * (1.0 - mu)) * ratio4) : Eigen::ArrayXd(-mu);
		const Eigen::ArrayXd ell4_var = ell4 * var_eta.array();
		const double z = z975(), z3 = z * z * z;
		const double c_skew = (z * z - 1.0) / 6.0, c_kurt = (z3 - 3.0 * z) / 24.0, c_square = (2.0 * z3 - 5.0 * z) / 36.0;
		// The predicted error of a bound of l'β, from a: the covariance of each linear predictor with l'β over the
		// SD of l'β.
		auto direction_error = [&](const Eigen::ArrayXd &a) {
			const Eigen::ArrayXd a2 = a.square();
			const double g = (ell3.array() * a2 * a).sum();            // third cumulant
			const double v = 0.5 * (ell4_var * a2).sum() + g * g;      // change of the variance
			const double k = (ell4 * a2.square()).sum() + 3.0 * g * g;   // fourth cumulant
			const double e = std::abs(g) * c_skew + std::abs(0.5 * z * v + k * c_kurt - g * g * c_square);
			// Not a number (a variance of 0): the draws decide.
			return std::isnan(e) ? std::numeric_limits<double>::infinity() : e;
		};
		bound_error = 0.0;
		for (intptr_t j = 0; j < p; j++)
		{
			const double e = direction_error(A.col(j).array() / std::sqrt(Sigma(j, j)));
			if (e > bound_error)
			{
				bound_error = e;
				bound_error_at = j;
			}
		}
		// The fitted values of the most exposed observations: in the order of that error as each observation would
		// have it alone in its cell (twice its third-order shift for the skewness, its own variance for the fourth
		// order), leaving out those whose fitted value is the same as one already examined or nearly so (a squared
		// correlation of 0.98).
		{
			const Eigen::ArrayXd sd_eta = var_eta.array().max(0.0).sqrt();
			Eigen::ArrayXd rank = 2.0 * c_skew * (Xm * whole_delta).array().abs() / sd_eta + (0.25 * z + c_kurt) * ratio4.abs() * var_eta.array();
			for (intptr_t i = 0; i < n; i++)
				if (!(sd_eta[i] > 0.0) || !std::isfinite(rank[i])) rank[i] = -1.0;
			for (int c = 0; c < FITTED_VALUES; c++)
			{
				intptr_t i = 0;
				if (!(rank.maxCoeff(&i) > 0.0)) break;
				const Eigen::ArrayXd a = (A * Xm.row(i).transpose()).array() / sd_eta[i];
				const double e = direction_error(a);
				if (e > bound_error)
				{
					bound_error = e;
					bound_error_row = i;
				}
				rank = (a.square() >= 0.98 * var_eta.array()).select(-1.0, rank);
				rank[i] = -1.0;
			}
		}
	}
	const bool skewed = !(bound_error <= NORMAL_BOUND_ERROR);
	if (const char *diag = std::getenv("PHON_DIAG_HYPER"); diag && diag[0] && diag[0] != '0')
		std::fprintf(stderr, "[PHON_DIAG_HYPER] normal approximation: largest predicted error of a 95%% bound %.4f SD (%s %ld): %s\n",
		             bound_error, bound_error_row >= 0 ? "fitted value of row" : "coefficient",
		             (long) (bound_error_row >= 0 ? bound_error_row : bound_error_at) + 1,
		             skewed ? "weighted draws" : n > 5000 ? "kept" : "weighted draws (at most 5000 rows)");
	// The mean of the normal approximation, for its draws (WAIC and LOO without weighted draws): beta_post
	// becomes the mean of the weighted draws below, if they are kept.
	const Eigen::VectorXd normal_mean = beta_post;

	// ── SD, interval and pd from weighted draws (fix batch 26, audit A5b-F11)
	//
	// N(β̂ + δ, Σ) has the mean right but not the shape: on a small binary
	// sample the posterior is skewed, with its SD 2 to 7 % larger than that of
	// the normal approximation and a bound 0.2 to 0.3 SD off, up to n = 120
	// (audit, exact quadrature). Without hyperparameters its exact shape is
	// cheap: T draws from a multivariate t with 5 degrees of freedom centred
	// at the mode with scale Σ (antithetic pairs), weighted by the posterior
	// over that density (W, truncated at their mean times √T, Ionides 2008)
	// and by N(β̂, Σ) over it (U). The covariance, the quantiles and P(β > 0)
	// are those of N(β̂, Σ), known exactly, plus the difference between the
	// same quantity over the draws under W and under U (control variates, as
	// for the correction of Bayesian GAMs: the difference vanishes where the
	// posterior is normal, and is far less noisy than either estimate). The
	// mean is estimated in the same way (below); until 2027-01-02 it stayed
	// β̂ + δ.
	//
	// T is at most 64 000 (with 16 000 the bounds of the audit's cases were up
	// to 0.066 SD off, with 64 000 0.03) and decreases with the size of the
	// data: the constant is a quarter of a second for one draw at a time on
	// one thread, as the first version did; by blocks and on 8 threads it is
	// 0.03 to 0.07 s (2027-01-01). Up to 5000 rows, it is at least 16 000, and
	// WAIC and LOO take the first `stored` draws, at least 4000: they need the
	// log-likelihood of every observation at each of these draws (160 MB at
	// most). With the budget alone, 1000 to 1500 draws were left from about
	// 2200 rows on: their effective size was below RELIABLE_DRAWS_ESS, and a
	// model with an ordinary posterior had the warning below (786 of 1154
	// draws for 3000 rows and 12 coefficients). From about 4000 rows on there
	// were none, and with rare events (12 successes in 5000 rows) the bounds
	// of the normal approximation were up to 0.25 SD off, against 0.05. With
	// 4000 draws for the coefficients too, the bounds of ordinary posteriors
	// were noisier than those of the normal approximation (25 coefficients
	// and 3000 rows: up to 0.16 SD off; with 16 000, 0.04). Beyond 5000 rows
	// the normal approximation is kept (T below 1000) unless the screen above
	// asks for the draws (`skewed`), which are then as many as at 5000 rows:
	// the log-likelihoods are no longer stored (GlmDrawEvaluator), so that
	// the number of rows only costs time. With 12 coefficients and a level of
	// 40 rows (2027-01-02): 2.1, 13 and 66 s on one thread for 5001, 20,000
	// and 100,000 binary rows, 0.3, 3.3 and 16 s on eight; the normal
	// approximation, which these fits had before, took 0.3, 1.5 and 7.2 s on
	// one thread. Counts take two thirds of these times.
	Eigen::MatrixXd post_var = Sigma;
	std::vector<DrawSummary> from_draws;
	// The draws and their weights, kept for WAIC and LOO.
	Eigen::MatrixXd kept_draws;
	Eigen::VectorXd kept_log_w;
	double kept_ess = 0.0;
	const GlmDrawEvaluator evaluate(model.family == "binomial", fp, Xm, y, off);
	// A sample of them, for the post hoc functions and predict(), and the normal
	// distribution under which their second weights are taken.
	ShapeDraws shape_draws;
	Eigen::VectorXd ref_mean;
	Eigen::MatrixXd ref_var;
	// The draws that were made and the effective size that they had, if the normal approximation is kept
	// instead, and whether a warning says so.
	intptr_t unused_draws = 0;
	double unused_ess = 0.0;
	bool normal_warned = false;
	{
		const double cost = (double) n * ((double) p + 60.0) + 3.0 * (double) p * (double) p;
		constexpr intptr_t MAX_ROWS = 5000, MIN_DRAWS = 16000, MIN_STORED = 4000;
		intptr_t T = 2 * (intptr_t) std::min(32000.0, 0.5 * 2.5e8 / cost), stored = T;
		if (n <= MAX_ROWS || skewed)
		{
			stored = std::max(T, MIN_STORED);
			T = std::max(T, MIN_DRAWS);
		}
		// The scale of the draws is the upper triangular A with A A' = Σ (the
		// Cholesky factor of Σ with its rows and columns in reverse order,
		// reversed): a change of origin or unit of a predictor maps β by an
		// upper triangular matrix M (the intercept comes first), and A to M A,
		// so that the draws, and every summary, follow it exactly.
		auto upper_factor = [](const Eigen::MatrixXd &V, Eigen::MatrixXd &A) {
			Eigen::LLT<Eigen::MatrixXd> llt(V.reverse());
			if (llt.info() != Eigen::Success) return false;
			A = Eigen::MatrixXd(llt.matrixL()).reverse();
			return true;
		};
		Eigen::MatrixXd L0;
		if (T >= 1000 && upper_factor(Sigma, L0) && std::isfinite(logpost))
		{
			constexpr double DF = 5.0;
			Eigen::MatrixXd draws(T, p);
			Eigen::VectorXd log_w(T), log_u(T), W, U;
			NormalStream normal_draw(20261226u);
			Eigen::MatrixXd u(T, p);
			// Draws from a t centred at `centre` with scale L L'; W as above, and
			// U against N(centre, L L'), which is N(β̂, Σ) in the first pass; the
			// effective sample size of W.
			auto draw = [&](const Eigen::VectorXd &centre, const Eigen::MatrixXd &L) -> double {
				standard_t_draws(normal_draw, (int) DF, u);
				draws.noalias() = u * L.transpose();
				draws.rowwise() += centre.transpose();
				evaluate(draws, log_w);
				for (intptr_t t = 0; t < T; t++)
				{
					const double r2 = u.row(t).squaredNorm();   // of L⁻¹(β − centre)
					const double log_q = -0.5 * (DF + (double) p) * std::log1p(r2 / DF);
					log_w[t] -= logpost + log_q;
					log_u[t] = -0.5 * r2 - log_q;
				}
				if (!std::isfinite(log_w.maxCoeff())) return 0.0;
				W = (log_w.array() - log_w.maxCoeff()).exp();
				W /= W.sum();
				U = (log_u.array() - log_u.maxCoeff()).exp();
				U /= U.sum();
				return 1.0 / W.squaredNorm();
			};
			NormalStream stream = normal_draw;   // that of the draws that are kept
			double ess = draw(beta_map, L0);
			// The effective size that a normal posterior would have with these
			// draws: the t is further from a normal distribution the more
			// coefficients there are (0.9 T for 2, 0.4 T for 50).
			const double normal_ess = ess > 0.0 ? 1.0 / U.squaredNorm() : 0.0;
			const bool far = !(ess >= 2.0 / 3.0 * normal_ess);
			// Far from the normal approximation (separated data, whose posterior
			// rests on the prior on one side, far beyond the curvature at the
			// mode): the t again, at the mean and with the covariance of the
			// weighted draws, up to three times while fewer than half of the
			// draws count; the estimates are then those of the weighted draws
			// alone (the normal approximation is no reference there). With many
			// coefficients, a covariance from a few hundred effective draws is
			// worse than that of the mode, and the next one worse still
			// (effective size 642, 270, 54, 11 for 400 rows and 50
			// coefficients): the best draws are kept. Until 2027-01-01 `far`
			// was left out, and many coefficients were enough for all this, with
			// the warning below.
			bool adapted = false;
			ref_mean = beta_map;
			ref_var = Sigma;
			if (far)
			{
				Eigen::MatrixXd best_L = L0;
				double best_ess = ess;
				for (int pass = 0; pass < 3 && ess > 0.0 && ess < 0.5 * (double) T; pass++)
				{
					const Eigen::VectorXd m = draws.transpose() * W;
					const Eigen::MatrixXd c = draws.rowwise() - m.transpose();
					Eigen::MatrixXd V = c.transpose() * W.asDiagonal() * c;
					V = 0.5 * (V + V.transpose()).eval();
					Eigen::MatrixXd A;
					if (!m.allFinite() || !upper_factor(V, A)) break;
					const NormalStream before = normal_draw;
					ess = draw(m, A);
					if (!(ess > best_ess)) continue;
					stream = before;
					best_ess = ess;
					best_L = A;
					adapted = true;
					ref_mean = m;
					ref_var = V;
				}
				if (ess < best_ess)
				{
					// The best draws again.
					normal_draw = stream;
					ess = draw(ref_mean, best_L);
				}
			}
			// Diagnostic (PHON_DIAG_HYPER, as for the GAMs in regression.cpp).
			if (const char *diag = std::getenv("PHON_DIAG_HYPER"); diag && diag[0] && diag[0] != '0')
				std::fprintf(stderr, "[PHON_DIAG_HYPER] weighted draws: effective sample size %.1f of %ld (normal: %.1f)%s\n", ess, (long) T, normal_ess,
				             adapted ? " (adapted)" : "");
			// Too few draws that count (separated data with many predictors,
			// and a wide prior): say so. Against Stan on six separated models
			// with 8 or 15 predictors, the SDs of the draws are within 2 % (one
			// at 5 %) from an effective size of 1100 on, and up to 15 % off
			// with the bounds 0.2 to 0.3 SD off at 44; at 1, the bounds are 2 to
			// 3 SDs off and the normal approximation, which is then kept, is
			// all there is (2026-12-22). If the posterior is close to normal
			// and the coefficients alone are too many for the t, the normal
			// approximation is kept without a warning.
			if (!far && ess < 0.5 * RELIABLE_DRAWS_ESS)
			{
				unused_draws = T;
				unused_ess = ess;
				ess = 0.0;
			}
			else if (far && ess < RELIABLE_DRAWS_ESS)
			{
				const bool dropped = ess < USABLE_DRAWS_ESS;
				normal_warned = dropped;
				String warn = String::format(
					"The posterior of the coefficients is far from normal, and the weighted draws that give its standard "
					"deviations and credible intervals are too few (effective sample size %.0f of %ld)%s: these are "
					"unreliable. This happens when there are few observations for the number of predictors, in "
					"particular if the data are separated. Remove predictors, set a narrower prior on the coefficients, or "
					"confirm the results with Stan (Export to R).",
					ess, (long) T, dropped ? ", so that a normal approximation was used instead" : "");
				if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
				model.fit_warning.append(warn);
				if (dropped) ess = 0.0;
			}
			if (ess > 0.0)
			{
				W = W.cwiseMin(std::sqrt((double) T) / (double) T);
				W /= W.sum();
				const Eigen::VectorXd mean_w = draws.transpose() * W;
				// The mean of the table is that of the weighted draws, like its SD
				// and its bounds: after an adaptation, the draws alone; otherwise β̂
				// plus the difference between the means of the draws under W and
				// under U (the latter is β̂ up to rounding, the draws going in
				// pairs around it). β̂ + δ is an expansion around the mode, and its
				// bound (MAX_SKEW_SHIFT) scales the whole vector δ, so that a
				// separated cell moved the coefficients of the others. External
				// review of 2027-01-02, against exact posteriors: a cell of 20 zeros
				// under N(0, 5), N(0, 10) and N(0, 20), exact means -6.218, -10.260
				// and -18.239 (SDs 2.6, 5.5 and 11.5): β̂ + δ gave -6.459, -12.056
				// and -24.681, the weighted draws give -6.223, -10.258 and -18.241
				// (the first fit is not adapted). With a second cell of one success
				// in 20, whose exact mean is -3.261 whatever the prior of the first,
				// β̂ + δ went from -3.223 to -2.967 as the SD of that prior went
				// from 5 to 50; the weighted draws give -3.259 to -3.262. Without
				// an adaptation, on 36 coefficients with exact references (cells
				// of 20 to 200 rows, the models of test_fixed_posterior.phon and of
				// test_glm_large.phon), the mean of the draws is within 0.006 exact
				// SD of the exact mean, β̂ + δ up to 0.09 SD from it (0.03 with one
				// event in 20 or 50 rows, 0.05 with separated data under
				// N(0, 2.5)); where the posterior is close to normal the draws cost
				// 0.002 SD of noise, β̂ + δ being exact to 0.001. The noise is larger
				// on larger models: up to 0.017 SD with 30 coefficients (bin_p30 of
				// test_glm_large.phon, where β̂ + δ was exact to 0.0001), and 0.006
				// to 0.018 SD on six designs with a rare level of 40 rows among
				// 4800 to 40 000, where β̂ + δ was 0.06 to 0.08 SD off in three and
				// within 0.012 in the others. The table then
				// agrees with get_draws(), whose draws are these (ShapeDraws), and
				// so do the functions that take the mean of the table (linear
				// combinations, marginal means, predictions, fitted values).
				if (mean_w.allFinite())
				{
					if (adapted) beta_post = mean_w;
					else beta_post = beta_map + (mean_w - draws.transpose() * U);
				}
				const Eigen::MatrixXd cw = draws.rowwise() - mean_w.transpose();
				Eigen::MatrixXd corrected = cw.transpose() * W.asDiagonal() * cw;
				if (!adapted)
				{
					const Eigen::VectorXd mean_u = draws.transpose() * U;
					const Eigen::MatrixXd cu = draws.rowwise() - mean_u.transpose();
					corrected += Sigma - cu.transpose() * U.asDiagonal() * cu;
				}
				corrected = 0.5 * (corrected + corrected.transpose()).eval();
				if (Eigen::LLT<Eigen::MatrixXd>(corrected).info() == Eigen::Success) post_var = corrected;
				const std::vector<double> probs = {0.025, 0.5, 0.975};
				const Eigen::VectorXd none;
				from_draws.resize((size_t) p);
				for_each_index(stats_threads(), p, [&](intptr_t j) {
					const double sd_j = std::sqrt(std::max(Sigma(j, j), 0.0));
					std::vector<double> ref_q(probs.size());
					for (size_t a = 0; a < probs.size(); a++)
						ref_q[a] = beta_map[j] + sd_j * boost::math::quantile(boost::math::normal_distribution<double>(), probs[a]);
					const double ref_cdf0 = sd_j > 0 ? boost::math::cdf(boost::math::normal_distribution<double>(), -beta_map[j] / sd_j)
					                                  : (beta_map[j] >= 0 ? 0.0 : 1.0);
					from_draws[(size_t) j] = control_variate_summary(draws.col(j), W, adapted ? none : U, probs, ref_q, ref_cdf0);
				});
			}
			if (ess > 0.0)
			{
				shape_draws = make_shape_draws(draws, W, U, beta_post, post_var, 0.5);
				// For WAIC and LOO, the draws whose log-likelihoods are stored.
				kept_draws = draws.topRows(stored);
				kept_log_w = log_w.head(stored);
				const Eigen::ArrayXd w = (kept_log_w.array() - kept_log_w.maxCoeff()).exp();
				kept_ess = w.sum() * w.sum() / w.square().sum();
			}
		}
	}

	// The normal approximation is kept where the screen asked for the draws: the draws could not be made (no
	// factor of Σ), or too few of them count for a posterior that is not far from normal, which happens with many
	// coefficients (the t proposal then has an effective size of a few percent whatever the posterior: see
	// normal_ess above). The bounds of the table are then those that the screen predicts to be off, and the fit says
	// so; separated data have their own warning above.
	if (skewed && from_draws.empty() && !normal_warned)
	{
		const String name = bound_error_row >= 0 ? String::format("the fitted value of row %ld", (long) bound_error_row + 1)
		                    : bound_error_at < model.coef_names.size() ? model.coef_names[bound_error_at] : String("a coefficient");
		String reason = unused_draws > 0
			? String::format("too few of the weighted draws that correct its standard deviations and credible intervals count "
			                 "(effective sample size %.0f of %ld), which happens when the model has many coefficients",
			                 unused_ess, (long) unused_draws)
			: String("the weighted draws that correct its standard deviations and credible intervals could not be made");
		String warn = std::isfinite(bound_error)
			? String::format("The posterior of the coefficients is not close enough to a normal distribution (for %s, a bound of "
			                 "the 95%% credible interval of the normal approximation is off by about %.2f posterior standard "
			                 "deviations), and %s: the standard deviations and the credible intervals are those of the normal "
			                 "approximation. A posterior is far from normal when a coefficient or a fitted value rests on few "
			                 "observations of one of the outcomes. Remove predictors, or confirm the results with Stan (Export to R).",
			                 name.data(), bound_error, reason.data())
			: String::format("The posterior of the coefficients may not be close to a normal distribution, and %s: the standard "
			                 "deviations and the credible intervals are those of the normal approximation. Confirm the results "
			                 "with Stan (Export to R).", reason.data());
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(warn);
	}

	const double z = z975();
	static const boost::math::normal_distribution<double> normal;
	model.posterior_mean = Array<double>(p, 0.0);
	model.posterior_mode = Array<double>(p, 0.0);
	model.posterior_median = Array<double>(p, 0.0);
	model.posterior_sd = Array<double>(p, 0.0);
	model.ci_lower = Array<double>(p, 0.0);
	model.ci_upper = Array<double>(p, 0.0);
	model.pd = Array<double>(p, 0.0);
	for (intptr_t j = 0; j < p; j++)
	{
		const double mean = beta_post[j];
		const double sd = std::sqrt(std::max(post_var(j, j), 0.0));
		model.posterior_mean[j] = mean;
		model.posterior_mode[j] = beta_map[j];
		model.posterior_sd[j] = sd;
		if ((intptr_t) from_draws.size() == p)
		{
			model.posterior_median[j] = from_draws[(size_t) j].q[1];
			model.ci_lower[j] = from_draws[(size_t) j].q[0];
			model.ci_upper[j] = from_draws[(size_t) j].q[2];
			const double pp = from_draws[(size_t) j].p_positive;
			model.pd[j] = std::clamp(std::max(pp, 1.0 - pp), 0.0, 1.0);
			continue;
		}
		model.posterior_median[j] = mean;
		model.ci_lower[j] = mean - z * sd;
		model.ci_upper[j] = mean + z * sd;
		model.pd[j] = sd > 0 ? boost::math::cdf(normal, std::abs(mean) / sd) : 1.0;
	}
	for (intptr_t i = 0; i < p; i++)
	{
		model.beta[i] = beta_post[i];
		for (intptr_t j = 0; j < p; j++) model.vcov(i, j) = post_var(i, j);
	}
	clear_tests(model, p);
	// The post hoc functions and predict() take the mean and the covariance of
	// the table (audit A7-F9), and their intervals and pd from a sample of the
	// draws above, by the same control variates as the table: the quantiles of
	// the reference, N(β̂, Σ), plus the difference between those of the draws
	// under W and U. After an adaptation, the table takes the draws under W
	// alone; here the reference is the last normal distribution, that of the
	// mean and covariance of the draws before. Without draws (above), the
	// table and the post hoc functions both take N(beta, vcov).
	{
		PosteriorForm pf;
		pf.kind = "gaussian";
		if (!shape_draws.empty())
		{
			pf.ncomp = 1;
			pf.dim = p;
			pf.weight.assign(1, 1.0);
			pf.mean.assign(ref_mean.data(), ref_mean.data() + p);
			pf.cov = ComponentCovariances(p);
			pf.cov.append(ref_var);
			pf.draws = std::move(shape_draws);
		}
		model.posterior = std::move(pf);
	}

	// Laplace approximation of the marginal likelihood at the mode:
	// log p(y) ≈ ℓ(β̂) + log p(β̂) + (p/2) log 2π − ½ log|H|.
	{
		double log_det_H = 0.0;
		const Eigen::VectorXd d = ldlt.vectorD();
		for (intptr_t j = 0; j < p; j++) log_det_H += std::log(std::max(d[j], 1e-300));
		model.log_marginal = logpost + 0.5 * double(p) * LOG_2PI - 0.5 * log_det_H;
		model.log_marginal_se = 0.0;
	}

	// WAIC and LOO: from the weighted draws above (glm_weighted_waic_loo);
	// without them (more than 5000 rows and a posterior close to normal, or
	// too few draws that count), from draws of β from the normal
	// approximation at the mode, N(β̂ + δ, Σ),
	// also when the mean of the table is that of draws of which too few are
	// stored for the criteria: the mean of the draws with the covariance of
	// the mode would be neither distribution.
	if (!glm_weighted_waic_loo(model, evaluate, kept_draws, kept_log_w, kept_ess))
	{
		constexpr int S = 1000;
		constexpr unsigned int SEED = 12345;
		Eigen::LLT<Eigen::MatrixXd> chol(Sigma);
		if (chol.info() == Eigen::Success)
		{
			std::mt19937 rng(SEED);
			std::normal_distribution<double> std_normal(0.0, 1.0);
			Eigen::MatrixXd zs(S, p);
			for (int s = 0; s < S; s++)
				for (intptr_t j = 0; j < p; j++) zs(s, j) = std_normal(rng);
			Eigen::MatrixXd draws = zs * Eigen::MatrixXd(chol.matrixL()).transpose();
			draws.rowwise() += normal_mean.transpose();
			glm_waic_loo_by_rows(model, evaluate, draws, nullptr, nullptr);
		}
	}

	set_fit_to_posterior(model);
	model.estimation = Estimation::Bayesian;
	model.priors = priors;
}

} // namespace phonometrica::stats
