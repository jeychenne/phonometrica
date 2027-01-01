/**********************************************************************************************************************
 *                                                                                                                    *
 * Copyright (C) 2019-2026 Julien Eychenne <jeychenne@gmail.com>                                                      *
 *                                                                                                                    *
 * The contents of this file are subject to the Mozilla Public License Version 2.0 (the "License"); you may not use   *
 * this file except in compliance with the License. You may obtain a copy of the License at                           *
 * http://www.mozilla.org/MPL/.                                                                                       *
 *                                                                                                                    *
 * Created: 15/12/2026                                                                                                *
 *                                                                                                                    *
 * Purpose: check the density of the fixed-effect prior of Bayesian fits (FixedEffectPrior in statistics/prior.hpp,    *
 * fix batch 16, audit A5a-F1). The automatic priors are independent normals on Cβ, C unit triangular (the intercept  *
 * at the means of the columns, the other coefficients with their numeric components centred inside every product    *
 * column). Checked on y ~ x * z * f (8 coefficients): det C = 1 and C − I nilpotent; the log density FixedEffectPrior *
 * computes (nll) against the log density of the multivariate normal with precision Λ = C'DC and mean Λ⁻¹C'Dm, at     *
 * random points; and, for two coefficients with a C far from the identity, that exp(−nll) integrates to 1.           *
 * Also the prior of the covariance of a random term on the centred covariance T D Tᵀ (fix batch 16b): equal to the  *
 * prior on D when T = I, a change of variables of the centred density when T is far from I, and its mass.          *
 * And the density of the exported Stan program of a term with priors set by the user (export_stan.cpp).              *
 * The prior of a random term is computed from the engine's parameters (log SDs and stick-breaking coordinates), not   *
 * from the covariance matrix: checked against values computed with mpmath from the definitions                        *
 * (gen_prior_density_reference.py), also where the covariance is singular in double precision, and against the form   *
 * that factorized the covariance (the engine's until 2026-12-28, kept here as a reference away from the boundary).    *
 *                                                                                                                    *
 **********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <vector>
#include <boost/math/quadrature/gauss.hpp>
#include <phon/statistics/prior.hpp>

using namespace phonometrica;
using namespace phonometrica::stats;

static int g_failures = 0;

// The prior of the covariance of a random term from the covariance matrix itself: σ and L_R by a Cholesky
// factorization of D, the LKJ density on L_R and the Jacobian of the stick-breaking transform (the engine's form until
// 2026-12-28, without its floors and its fallback for a factorization that fails). It follows the definition term by
// term and is accurate where D is well conditioned: an independent route to the values of prior.hpp there.
namespace by_factorization {

void covariance_factors(const Eigen::MatrixXd &D, Eigen::VectorXd &sigma, Eigen::MatrixXd &L_R, bool &ok)
{
	const intptr_t q = D.rows();
	sigma.resize(q);
	for (intptr_t t = 0; t < q; t++) sigma[t] = std::sqrt(D(t, t));
	L_R = Eigen::MatrixXd::Identity(q, q);
	Eigen::LLT<Eigen::MatrixXd> llt(D);
	ok = llt.info() == Eigen::Success;
	if (!ok) return;
	Eigen::MatrixXd L = llt.matrixL();
	for (intptr_t i = 0; i < q; i++)
		for (intptr_t j = 0; j <= i; j++) L_R(i, j) = L(i, j) / sigma[i];
}

// log |∂L_R/∂ω| (stick-breaking, Stan Reference Manual).
double stick_breaking_log_jacobian(const Eigen::MatrixXd &L_R)
{
	double lp = 0.0;
	const intptr_t q = L_R.rows();
	for (intptr_t i = 1; i < q; i++)
	{
		double sum_sq = 0.0;
		for (intptr_t j = 0; j < i; j++)
		{
			const double v = 1.0 - sum_sq, z = L_R(i, j) / std::sqrt(v);
			lp += std::log(1.0 - z * z) + 0.5 * std::log(v);
			sum_sq += L_R(i, j) * L_R(i, j);
		}
	}
	return lp;
}

// Σ_t [log p_t(σ_t) + log σ_t] + Σ_{i≥1} (q − i − 1 + 2(η − 1)) log L_R[i,i] + log |∂L_R/∂ω|; NaN if D is not positive definite.
double raw_term_log_prior(const Eigen::MatrixXd &D, const PriorSpec &priors, size_t k0, size_t n_comp)
{
	const intptr_t q = D.rows();
	Eigen::VectorXd sigma;
	Eigen::MatrixXd L_R;
	bool ok;
	covariance_factors(D, sigma, L_R, ok);
	if (!ok) return std::numeric_limits<double>::quiet_NaN();
	double lp = 0.0;
	for (intptr_t t = 0; t < q; t++)
		lp += priors.variance_prior_at(k0 + (size_t) t, n_comp).log_density(sigma[t]) + std::log(sigma[t]);
	for (intptr_t i = 1; i < q; i++) lp += (double(q - i - 1) + 2.0 * (priors.lkj_eta - 1.0)) * std::log(L_R(i, i));
	return lp + stick_breaking_log_jacobian(L_R);
}

// K(D) = log |∂D/∂θ|, without the constant q log 2.
double term_param_log_jacobian(const Eigen::MatrixXd &D)
{
	const intptr_t q = D.rows();
	Eigen::VectorXd sigma;
	Eigen::MatrixXd L_R;
	bool ok;
	covariance_factors(D, sigma, L_R, ok);
	if (!ok) return std::numeric_limits<double>::quiet_NaN();
	double k = 0.0;
	for (intptr_t t = 0; t < q; t++) k += double(q + 1) * std::log(sigma[t]);
	for (intptr_t i = 1; i < q; i++) k += double(q - i - 1) * std::log(L_R(i, i));
	return k + stick_breaking_log_jacobian(L_R);
}

// The density on the parameters of D with the priors on D_c = T D Tᵀ: raw(D_c) − K(D_c) + K(D).
double random_term_log_prior(const Eigen::MatrixXd &D, const PriorSpec &priors, size_t k0, size_t n_comp, const Eigen::MatrixXd &T)
{
	const Eigen::MatrixXd Dc = T * D * T.transpose();
	return raw_term_log_prior(Dc, priors, k0, n_comp) - term_param_log_jacobian(Dc) + term_param_log_jacobian(D);
}

} // namespace by_factorization

// The points of the reference values (tools/gen_prior_density_reference.py computes the same numbers: every one is a
// small integer over a power of two, exact in double precision).
static double prior_ref_tau(intptr_t t, intptr_t q) { return double(((t * 29 + 7 * q) % 32) - 16) / 8.0; }
static double prior_ref_omega(intptr_t c, intptr_t q, double s) { return s * ((double((c * 37 + 11 * q) % 64) - 31.5) / 16.0); }
static double prior_ref_T(intptr_t i, intptr_t j, intptr_t q, int m)
{
	return j > i ? double(m * (int(((i * 5 + j * 3 + q) % 7)) - 3)) : (i == j ? 1.0 : 0.0);
}

struct PriorRef
{
	enum Kind { RAW, TRANSFORMED, CENTRED_PARAMS, JACOBIAN, AUDIT };
	Kind kind;
	int q;
	double eta, s;
	int m, prior;
	double value;
};

static const PriorRef PRIOR_REFS[] = {
#include "prior_density_reference.inc"
};

// The Cholesky factor L = diag(σ) L_R of the covariance that θ gives (as unpack_cholesky in mixed_model.cpp).
static Eigen::MatrixXd theta_to_L(const Eigen::VectorXd &th, intptr_t q)
{
	Eigen::MatrixXd L = Eigen::MatrixXd::Zero(q, q);
	intptr_t k = q;
	for (intptr_t i = 0; i < q; i++)
	{
		const double sd = std::exp(th[i]);
		double rem = 1.0;
		for (intptr_t j = 0; j < i; j++)
		{
			const double z = std::tanh(th[k++]), l = z * std::sqrt(std::max(rem, 0.0));
			L(i, j) = sd * l;
			rem = std::max(rem - l * l, 0.0);
		}
		L(i, i) = sd * std::sqrt(rem);
	}
	return L;
}

static void expect(bool ok, const char *what, double got, double want)
{
	if (!ok)
	{
		std::printf("FAILED: %s: got %.17g, expected %.17g\n", what, got, want);
		++g_failures;
	}
}

int main()
{
	// y ~ x * z * f, f with two levels: the columns and the means of x and z.
	const char *names[] = {"Intercept", "x", "z", "f[b]", "x:z", "x:f[b]", "z:f[b]", "x:z:f[b]"};
	const intptr_t p = 8;
	const double xm = 1970.0, zm = 0.37, fm = 0.45;
	PriorSpec ps;
	Array<String> coef;
	for (auto n : names) coef.append(String(n));
	std::mt19937 rng(16);
	std::uniform_real_distribution<double> unif(0.5, 3.0);
	for (intptr_t j = 0; j < p; j++)
		ps.auto_coefficient_priors[coef[j]] = NormalPrior{j == 0 ? 500.0 : 0.0, unif(rng)};
	ps.intercept_at_means = true;
	// Means of the columns (products of independent-looking means, any values do).
	const double col_mean[] = {1.0, xm, zm, fm, xm * zm, xm * fm, zm * fm, xm * zm * fm};
	for (intptr_t j = 0; j < p; j++) ps.column_means[coef[j]] = col_mean[j];
	// The terms of the centred parameterisation (as resolve_default_priors in fitting.cpp builds them).
	auto add = [&](const char *k, const char *j, double w) { ps.centred_terms[String(k)].emplace_back(String(j), w); };
	add("x", "x:z", zm);
	add("z", "x:z", xm);
	add("f[b]", "x:f[b]", xm);
	add("f[b]", "z:f[b]", zm);
	add("f[b]", "x:z:f[b]", xm * zm);
	add("x:f[b]", "x:z:f[b]", zm);
	add("z:f[b]", "x:z:f[b]", xm);

	FixedEffectPrior fp = resolve_fixed_prior(ps, coef, p);
	Eigen::MatrixXd C = fp.matrix();

	// det C = 1, C − I nilpotent.
	const double det = C.determinant();
	expect(std::abs(det - 1.0) < 1e-6, "det C", det, 1.0);
	Eigen::MatrixXd N = C - Eigen::MatrixXd::Identity(p, p), Np = N;
	for (intptr_t k = 1; k < p; k++) Np = Np * N;
	expect(Np.cwiseAbs().maxCoeff() == 0.0, "(C - I)^p", Np.cwiseAbs().maxCoeff(), 0.0);
	// The slope of x is at the mean of z: row x is e_x + z̄ e_{x:z}.
	expect(C(1, 4) == zm && C(1, 1) == 1.0, "row of x", C(1, 4), zm);

	// nll against the multivariate normal with precision Λ and mean Λ⁻¹ Λμ.
	Eigen::MatrixXd L = Eigen::MatrixXd::Zero(p, p);
	Eigen::VectorXd r = Eigen::VectorXd::Zero(p);
	fp.add_to(L, &r);
	Eigen::LDLT<Eigen::MatrixXd> ldlt(L);
	Eigen::VectorXd mu = ldlt.solve(r);
	double logdet = 0.0;
	for (intptr_t j = 0; j < p; j++) logdet += std::log(ldlt.vectorD()[j]);
	double expected_logdet = 0.0;
	for (intptr_t j = 0; j < p; j++) expected_logdet -= 2.0 * std::log(fp.sd[j]);
	expect(std::abs(logdet - expected_logdet) < 1e-6 * std::abs(expected_logdet), "log|Lambda|", logdet, expected_logdet);
	std::normal_distribution<double> norm(0.0, 1.0);
	for (int t = 0; t < 20; t++)
	{
		Eigen::VectorXd b(p);
		for (intptr_t j = 0; j < p; j++) b[j] = mu[j] + 0.01 * norm(rng);
		const Eigen::VectorXd d = b - mu;
		const double direct = 0.5 * double(p) * std::log(2.0 * M_PI) - 0.5 * logdet + 0.5 * d.dot(L * d);
		const double got = fp.nll(b);
		expect(std::abs(got - direct) < 1e-6 * std::max(1.0, std::abs(direct)), "nll at a random point", got, direct);
	}

	// Two coefficients, C = [[1, 40], [0, 1]]: exp(−nll) integrates to 1 (in the coordinates of C β, a grid of
	// ±8 SD; the integral over β is the same since |det C| = 1).
	{
		PriorSpec q;
		Array<String> n2;
		n2.append(String("Intercept"));
		n2.append(String("x"));
		q.auto_coefficient_priors[n2[0]] = NormalPrior{3.0, 2.0};
		q.auto_coefficient_priors[n2[1]] = NormalPrior{0.0, 0.05};
		q.intercept_at_means = true;
		q.column_means[n2[0]] = 1.0;
		q.column_means[n2[1]] = 40.0;
		FixedEffectPrior f2 = resolve_fixed_prior(q, n2, 2);
		// β = (b0, b1); the mass is around b1 ≈ 0, b0 + 40 b1 ≈ 3: integrate over b1 in ±8 × 0.05 and b0 around 3 − 40 b1.
		const int m = 801;
		const double h1 = 16.0 * 0.05 / (m - 1), h0 = 16.0 * 2.0 / (m - 1);
		double sum = 0.0;
		for (int i = 0; i < m; i++)
		{
			const double b1 = -8.0 * 0.05 + i * h1;
			for (int k = 0; k < m; k++)
			{
				const double b0 = 3.0 - 40.0 * b1 - 8.0 * 2.0 + k * h0;
				Eigen::Vector2d b(b0, b1);
				const double w = ((i == 0 || i == m - 1) ? 0.5 : 1.0) * ((k == 0 || k == m - 1) ? 0.5 : 1.0);
				sum += w * std::exp(-f2.nll(b));
			}
		}
		sum *= h0 * h1;
		expect(std::abs(sum - 1.0) < 1e-6, "integral of the prior (p = 2)", sum, 1.0);
	}

	// The prior of the covariance of a random term (fix batch 16b), on the
	// engine's coordinates θ = (τ, ω): τ_t = log σ_t, ω the stick-breaking
	// coordinates of the Cholesky factor of the correlation matrix (z = tanh ω).
	//
	// (a) With T = I (the identity), the density with the priors on the
	// centred covariance is the density with the priors on D itself, at
	// random points (q = 2 and 3).
	// (b) The mass of the density on θ, T = I (q = 2): 2 for η = 1, 4/3 for
	// η = 2 (the unnormalised LKJ prior: ∫(1 − ρ²)^(η−1) dρ; the SD priors
	// are normalised).
	// (c) With T far from I, the density is the change of variables of the
	// density on the centred coordinates θ_c (those of D_c = T D Tᵀ):
	// p(θ) = p_c(θ_c(θ)) |det ∂θ_c/∂θ|, the Jacobian by extrapolated central differences,
	// at random points (q = 2, T(0,1) = 5; q = 3, a dense unit triangular T).
	// The mass is then that of p_c, which is (b). (A direct grid integral in θ
	// does not converge for T far from I: the density has a ridge at
	// σ_0 ≈ T(0,1) σ_1, ρ → −1, which becomes exponentially thin in ω.)
	auto theta_to_D = [](const Eigen::VectorXd &th, intptr_t q) {
		Eigen::MatrixXd L = Eigen::MatrixXd::Zero(q, q);
		L(0, 0) = 1.0;
		intptr_t k = q;
		for (intptr_t i = 1; i < q; i++)
		{
			double sum_sq = 0.0;
			for (intptr_t j = 0; j < i; j++)
			{
				const double z = std::tanh(th[k++]);
				L(i, j) = z * std::sqrt(1.0 - sum_sq);
				sum_sq += L(i, j) * L(i, j);
			}
			L(i, i) = std::sqrt(1.0 - sum_sq);
		}
		Eigen::VectorXd sd = th.head(q).array().exp();
		return Eigen::MatrixXd(sd.asDiagonal() * L * L.transpose() * sd.asDiagonal());
	};
	auto D_to_theta = [](const Eigen::MatrixXd &D) {
		const intptr_t q = D.rows();
		Eigen::VectorXd sd(q);
		for (intptr_t t = 0; t < q; t++) sd[t] = std::sqrt(D(t, t));
		Eigen::MatrixXd L = Eigen::LLT<Eigen::MatrixXd>(D).matrixL();
		Eigen::VectorXd th(q + q * (q - 1) / 2);
		for (intptr_t t = 0; t < q; t++) th[t] = std::log(sd[t]);
		intptr_t k = q;
		for (intptr_t i = 1; i < q; i++)
		{
			double sum_sq = 0.0;
			for (intptr_t j = 0; j < i; j++)
			{
				const double l = L(i, j) / sd[i];
				th[k++] = std::atanh(l / std::sqrt(1.0 - sum_sq));
				sum_sq += l * l;
			}
		}
		return th;
	};
	{
		std::mt19937_64 rng(1616);
		std::uniform_real_distribution<double> ut(-2.0, 1.0), uw(-2.0, 2.0);
		PriorSpec r;
		r.variance_components = VariancePrior{VariancePriorType::PC, 1.0, 0.05};
		for (intptr_t q : {2, 3})
		{
			const intptr_t d = q + q * (q - 1) / 2;
			Eigen::MatrixXd T = Eigen::MatrixXd::Identity(q, q);
			if (q == 2) T(0, 1) = 5.0;
			else { T(0, 1) = 3.0; T(0, 2) = -2.0; T(1, 2) = 0.7; }
			const Eigen::MatrixXd I = Eigen::MatrixXd::Identity(q, q);
			double worst_identity = 0.0, worst_change = 0.0;
			for (double eta : {1.0, 2.0})
			{
				r.lkj_eta = eta;
				for (int rep = 0; rep < 100; rep++)
				{
					Eigen::VectorXd th(d);
					for (intptr_t t = 0; t < q; t++) th[t] = ut(rng);
					for (intptr_t t = q; t < d; t++) th[t] = uw(rng);
					// (a)
					const double raw = random_term_log_prior(th.data(), q, r, 0, (size_t) q, nullptr);
					worst_identity = std::max(worst_identity, std::abs(random_term_log_prior(th.data(), q, r, 0, (size_t) q, &I) - raw));
					// (c)
					auto theta_c = [&](const Eigen::VectorXd &x) {
						const Eigen::MatrixXd Dx = theta_to_D(x, q);
						return D_to_theta(Eigen::MatrixXd(T * Dx * T.transpose()));
					};
					// Central differences with the steps h and 2h, combined so that their errors in h² cancel
					// (Richardson extrapolation). With a single step of 1e-5, rounding errors dominated where a
					// centred correlation is close to ±1 (atanh is steep there): the worst error of the
					// reference was 8e-7 for q = 3, against the limit of 1e-6 below, and 1.4e-6 on another
					// processor. It is 1.4e-8 with this scheme.
					auto jacobian = [&](double h) {
						Eigen::MatrixXd Jh(d, d);
						for (intptr_t j = 0; j < d; j++)
						{
							Eigen::VectorXd tp = th, tm = th;
							tp[j] += h;
							tm[j] -= h;
							Jh.col(j) = (theta_c(tp) - theta_c(tm)) / (2.0 * h);
						}
						return Jh;
					};
					const double h = 1e-3;
					const Eigen::MatrixXd J = (4.0 * jacobian(h) - jacobian(2.0 * h)) / 3.0;
					const double want = raw_term_log_prior(theta_c(th).data(), q, r, 0, (size_t) q) + std::log(std::abs(J.determinant()));
					const double got = random_term_log_prior(th.data(), q, r, 0, (size_t) q, &T);
					worst_change = std::max(worst_change, std::abs(got - want));
				}
			}
			expect(worst_identity < 1e-12, q == 2 ? "random-term prior, T = I (q = 2)" : "random-term prior, T = I (q = 3)",
			       worst_identity, 0.0);
			expect(worst_change < 1e-6, q == 2 ? "random-term prior, change of variables (q = 2)"
			                                   : "random-term prior, change of variables (q = 3)", worst_change, 0.0);
		}
	}
	// (b)
	for (double eta : {1.0, 2.0})
	{
		PriorSpec r;
		r.variance_components = VariancePrior{VariancePriorType::PC, 1.0, 0.05};
		r.lkj_eta = eta;
		const int m = 240, mw = 160;
		const double t_lo = -14.0, t_hi = 3.5, w_lo = -6.0, w_hi = 6.0;
		const double ht = (t_hi - t_lo) / m, hw = (w_hi - w_lo) / mw;
		double sum = 0.0;
		for (int i = 0; i < m; i++)
			for (int j = 0; j < m; j++)
				for (int k = 0; k < mw; k++)
				{
					Eigen::VectorXd th(3);
					th << t_lo + (i + 0.5) * ht, t_lo + (j + 0.5) * ht, w_lo + (k + 0.5) * hw;
					sum += std::exp(raw_term_log_prior(th.data(), 2, r, 0, 2));
				}
		const double mass = sum * ht * ht * hw, want = (eta == 1.0) ? 2.0 : 4.0 / 3.0;
		expect(std::abs(mass - want) < 2e-3 * want, "mass of the random-term prior (q = 2)", mass, want);
	}

	// The Stan program of a term with priors set by the user (make_program in export_stan.cpp) samples the SDs σ_c and
	// the Cholesky factor L_c of the correlations of D_c = T D Tᵀ, with the priors on D and
	//   target += (q + 2(η − 1)) (Σ log σ_c − Σ log σ),   L_c ~ lkj_corr_cholesky(η).
	// With the Jacobian of (σ_c, L_c) → θ_c, this must be the density of the engine on θ_c, up to a constant (the priors
	// on D stated in the coordinates of D_c: random_term_log_prior with T⁻¹, itself checked in (c) above).
	{
		std::mt19937_64 rng(2312);
		std::uniform_real_distribution<double> ut(-2.0, 1.0), uw(-1.2, 1.2);
		for (intptr_t q : {2, 3, 4})
		{
			const intptr_t d = q + q * (q - 1) / 2;
			Eigen::MatrixXd T = Eigen::MatrixXd::Identity(q, q);
			for (intptr_t i = 0; i < q; i++)
				for (intptr_t j = i + 1; j < q; j++) T(i, j) = (i + j) % 2 ? 3.0 + double(i) : -1.5;
			const Eigen::MatrixXd Ti = T.inverse();
			for (double eta : {0.5, 1.0, 2.0})
				for (auto type : {VariancePriorType::PC, VariancePriorType::HalfNormal, VariancePriorType::HalfCauchy})
				{
					PriorSpec r;
					r.variance_components = VariancePrior{type, 1.3, 0.05};
					r.lkj_eta = eta;
					double lo = std::numeric_limits<double>::infinity(), hi = -lo;
					for (int rep = 0; rep < 100; rep++)
					{
						Eigen::VectorXd th(d);
						for (intptr_t t = 0; t < q; t++) th[t] = ut(rng);
						for (intptr_t t = q; t < d; t++) th[t] = uw(rng);
						const Eigen::MatrixXd Dc = theta_to_D(th, q), D = Ti * Dc * Ti.transpose();
						Eigen::VectorXd sdc, sd;
						Eigen::MatrixXd Lc, L;
						bool ok;
						by_factorization::covariance_factors(Dc, sdc, Lc, ok);
						by_factorization::covariance_factors(D, sd, L, ok);
						double program = (double(q) + 2.0 * (eta - 1.0)) * (sdc.array().log().sum() - sd.array().log().sum());
						for (intptr_t t = 0; t < q; t++) program += r.variance_prior_at((size_t) t, (size_t) q).log_density(sd[t]);
						for (intptr_t i = 1; i < q; i++) program += (double(q - i - 1) + 2.0 * (eta - 1.0)) * std::log(Lc(i, i));
						program += sdc.array().log().sum() + by_factorization::stick_breaking_log_jacobian(Lc);
						const double diff = program - random_term_log_prior(th.data(), q, r, 0, (size_t) q, &Ti);
						lo = std::min(lo, diff);
						hi = std::max(hi, diff);
					}
					char what[96];
					std::snprintf(what, sizeof what, "density of the exported program, priors on D, q = %ld, eta = %g", (long) q, eta);
					// Rounding errors only: they grow where a correlation is close to ±1 (2e-7 at ω = ±2 for q = 4).
					expect(hi - lo < 1e-7, what, hi - lo, 0.0);
				}
		}
	}

	// (c) The LKJ constant (fix batch 24, audit A6-F6): with every σ_t = 1,
	// exp(raw_term_log_prior) less the SD priors is the density of the
	// correlations on the stick-breaking coordinates ω (the LKJ density on
	// L_R and the Jacobian of ω ↦ L_R), and must integrate to c(q, η) =
	// exp(lkj_log_normaliser(q, η)) over R^{q(q−1)/2}. Each coordinate is
	// mapped to ω = atanh(sin φ), φ ∈ (−π/2, π/2), dω = dφ / cos φ, where the
	// integrand is smooth (a power of cos φ for each partial correlation), and
	// integrated by Gauss–Legendre. Also the values of the report: log 2,
	// log(4/3), log c(2, 4) = 7 log 2 + log B(4, 4), and log(π²/2) for q = 3.
	{
		expect(std::abs(lkj_log_normaliser(2, 1.0) - std::log(2.0)) < 1e-14, "log c(2, 1)", lkj_log_normaliser(2, 1.0), std::log(2.0));
		expect(std::abs(lkj_log_normaliser(2, 2.0) - std::log(4.0 / 3.0)) < 1e-14, "log c(2, 2)", lkj_log_normaliser(2, 2.0),
		       std::log(4.0 / 3.0));
		const double c24 = 7.0 * std::log(2.0) + std::lgamma(4.0) * 2.0 - std::lgamma(8.0);
		expect(std::abs(lkj_log_normaliser(2, 4.0) - c24) < 1e-13, "log c(2, 4)", lkj_log_normaliser(2, 4.0), c24);
		expect(std::abs(lkj_log_normaliser(3, 1.0) - std::log(M_PI * M_PI / 2.0)) < 1e-13, "log c(3, 1)",
		       lkj_log_normaliser(3, 1.0), std::log(M_PI * M_PI / 2.0));
		expect(lkj_log_normaliser(1, 2.0) == 0.0, "log c(1, η)", lkj_log_normaliser(1, 2.0), 0.0);

		auto nodes = [](auto rule, std::vector<double> &x, std::vector<double> &w) {
			const auto &a = rule.abscissa();
			const auto &b = rule.weights();
			x.clear();
			w.clear();
			for (size_t i = 0; i < a.size(); i++)
			{
				if (a[i] == 0.0) { x.push_back(0.0); w.push_back(b[i]); continue; }
				x.push_back(a[i]); w.push_back(b[i]);
				x.push_back(-a[i]); w.push_back(b[i]);
			}
		};
		for (intptr_t q : {2, 3, 4})
		{
			std::vector<double> x, w;
			if (q == 2) nodes(boost::math::quadrature::gauss<double, 40>(), x, w);
			else if (q == 3) nodes(boost::math::quadrature::gauss<double, 20>(), x, w);
			else nodes(boost::math::quadrature::gauss<double, 12>(), x, w);
			const intptr_t m = q * (q - 1) / 2, nx = (intptr_t) x.size();
			intptr_t total = 1;
			for (intptr_t c = 0; c < m; c++) total *= nx;
			for (double eta : {0.5, 1.0, 2.0, 4.0})
			{
				if (q > 2 && eta == 0.5) continue;   // a singular density at the boundary for some coordinates
				PriorSpec r;
				r.variance_components = VariancePrior{VariancePriorType::PC, 1.0, 0.05};
				r.lkj_eta = eta;
				const double sd_part = (double) q * r.variance_prior_at(0, (size_t) q).log_density(1.0);
				const double half_pi = 0.5 * M_PI;
				double sum = 0.0;
				Eigen::VectorXd th = Eigen::VectorXd::Zero(q + m);
				for (intptr_t idx = 0; idx < total; idx++)
				{
					double wt = 1.0;
					intptr_t rest = idx;
					for (intptr_t c = 0; c < m; c++)
					{
						const intptr_t k = rest % nx;
						rest /= nx;
						const double phi = half_pi * x[(size_t) k];
						th[q + c] = std::atanh(std::sin(phi));
						wt *= half_pi * w[(size_t) k] / std::cos(phi);
					}
					sum += wt * std::exp(raw_term_log_prior(th.data(), q, r, 0, (size_t) q) - sd_part);
				}
				const double want = lkj_log_normaliser(q, eta);
				char what[80];
				std::snprintf(what, sizeof what, "integral of the LKJ density, q = %ld, eta = %g", (long) q, eta);
				expect(std::abs(std::log(sum) - want) < 1e-4, what, std::log(sum), want);
			}
		}
	}

	// The prior from the engine's parameters (2026-12-28; prior.hpp, "The prior of the covariance matrix of one random
	// term"). The functions used to receive the covariance matrix and to factorize it; where the matrix is close to
	// singular the factorization lost the density, and where it failed the density of zero correlations was returned
	// (external audit of 2026-12-28).
	//
	// (d) Against the values of gen_prior_density_reference.py, computed from the definitions with mpmath (the factor
	// L_R from ω, the LKJ density on it and the Jacobian of the transform; for priors stated on D_c = T D Tᵀ, the
	// Cholesky factorization of D_c): q = 2 to 8, η = 0.5 to 4, the three SD priors, ω up to ±1, ±4, ±12 and ±24 (the
	// correlation matrix is then singular in double precision: tanh ω = ±1 from |ω| = 19) and ±800 for the priors on D
	// itself; T with entries up to 3 and up to 150. Relative errors measured: 5e-16 or less in each group (priors on D, K,
	// priors on D_c, parameters of D_c by QR).
	{
		double worst_raw = 0, worst_k = 0, worst_t = 0, worst_t_far = 0, worst_c = 0;
		for (const PriorRef &c : PRIOR_REFS)
		{
			if (c.kind == PriorRef::AUDIT) continue;
			const intptr_t q = c.q, d = q + q * (q - 1) / 2;
			Eigen::VectorXd th(d);
			for (intptr_t t = 0; t < q; t++) th[t] = prior_ref_tau(t, q);
			for (intptr_t k = 0; k < d - q; k++) th[q + k] = prior_ref_omega(k, q, c.s);
			PriorSpec r;
			r.variance_components = VariancePrior{c.prior == 0 ? VariancePriorType::PC : c.prior == 1 ? VariancePriorType::HalfNormal
			                                                                          : VariancePriorType::HalfCauchy, 1.3, 0.05};
			r.lkj_eta = c.eta;
			double got = 0.0;
			if (c.kind == PriorRef::RAW) got = raw_term_log_prior(th.data(), q, r, 0, (size_t) q);
			else if (c.kind == PriorRef::JACOBIAN) got = term_param_log_jacobian(th.data(), q);
			else
			{
				Eigen::MatrixXd T(q, q);
				for (intptr_t i = 0; i < q; i++)
					for (intptr_t j = 0; j < q; j++) T(i, j) = prior_ref_T(i, j, q, c.m);
				r.density_of_centred = c.kind == PriorRef::CENTRED_PARAMS;
				got = random_term_log_prior(th.data(), q, r, 0, (size_t) q, &T);
			}
			const double err = std::isfinite(got) ? std::abs(got - c.value) / std::max(1.0, std::abs(c.value))
			                                      : std::numeric_limits<double>::infinity();
			double &w = c.kind == PriorRef::RAW ? worst_raw : c.kind == PriorRef::JACOBIAN ? worst_k
			            : c.kind == PriorRef::CENTRED_PARAMS ? worst_c : (c.m > 1 || c.s > 2.0) ? worst_t_far : worst_t;
			w = std::max(w, err);
		}
		expect(worst_raw < 1e-13, "prior on D against the reference values", worst_raw, 0.0);
		expect(worst_k < 1e-13, "K against the reference values", worst_k, 0.0);
		expect(worst_t < 1e-13, "prior on D_c against the reference values", worst_t, 0.0);
		expect(worst_t_far < 1e-13, "prior on D_c against the reference values, T or omega large", worst_t_far, 0.0);
		expect(worst_c < 1e-13, "density of the parameters of D_c against the reference values", worst_c, 0.0);
	}

	// (e) The point of the audit, met by a fit with six correlated effects (log SDs, then ω; η = 1, half-normal priors of
	// scale 2), its ω multiplied by 0, 0.1, 0.5, 0.75, 0.85, 1 and 1.25. The factorization of the covariance fails from
	// 0.85 on, and the function returned −12.38 there, the value at 0, for −113.9, −137.5 and −177.9.
	{
		const double audit[21] = {
			-2.5286495441355, -0.4103527228310163, -0.964802996448766, -1.383847469810821, -0.2190600781571165,
			-1.186144119032863, 0.6350313820055546, 5.453938751061785, -2.067769696649878, 1.467841067809435,
			0.8960317932225311, 2.042756455797044, 1.004657863382072, -1.848122450202116, -1.967022375806839,
			3.913329338255877, 0.8429018940071951, 1.717992587117691, 1.564563128693663, 7.12320428543098,
			12.08085432827223};
		PriorSpec r;
		r.variance_components = VariancePrior{VariancePriorType::HalfNormal, 2.0, 0.05};
		r.lkj_eta = 1.0;
		double worst = 0.0, at_zero = 0.0, previous = std::numeric_limits<double>::infinity();
		bool decreasing = true;
		for (const PriorRef &c : PRIOR_REFS)
		{
			if (c.kind != PriorRef::AUDIT) continue;
			double th[21];
			for (int k = 0; k < 21; k++) th[k] = k < 6 ? audit[k] : audit[k] * c.s;
			const double got = raw_term_log_prior(th, 6, r, 0, 6);
			worst = std::max(worst, std::abs(got - c.value) / std::max(1.0, std::abs(c.value)));
			if (c.s == 0.0) at_zero = got;
			decreasing = decreasing && got < previous;
			previous = got;
			if (c.s == 1.0) expect(got < at_zero - 125.0, "the audit's point against zero correlations", got, c.value);
		}
		expect(worst < 1e-13, "the audit's point against the reference values", worst, 0.0);
		expect(decreasing, "the audit's point: the density decreases as the correlations grow", decreasing ? 1.0 : 0.0, 1.0);
	}

	// (f) Against the factorization route (namespace by_factorization above), at random points where the covariance is
	// well conditioned (log SDs in [−2, 1], ω in [−2, 2]), q = 2 to 6, η = 0.5 to 4, the three SD priors: the prior on D,
	// K, and the prior on D_c with T up to ±3. The gaps are the errors of the factorization, which grow as the smallest
	// pivot shrinks: 3e-13 measured for the prior on D and for K, 7e-9 with T.
	{
		std::mt19937_64 rng(2812);
		std::uniform_real_distribution<double> ut(-2.0, 1.0), uw(-2.0, 2.0);
		double worst_raw = 0, worst_k = 0, worst_t = 0;
		int type = 0;
		for (intptr_t q : {2, 3, 4, 5, 6})
			for (double eta : {0.5, 1.0, 2.0, 4.0})
				for (int rep = 0; rep < 60; rep++)
				{
					const intptr_t d = q + q * (q - 1) / 2;
					Eigen::VectorXd th(d);
					for (intptr_t t = 0; t < q; t++) th[t] = ut(rng);
					for (intptr_t t = q; t < d; t++) th[t] = uw(rng);
					PriorSpec r;
					const VariancePriorType types[3] = {VariancePriorType::PC, VariancePriorType::HalfNormal, VariancePriorType::HalfCauchy};
					r.variance_components = VariancePrior{types[type++ % 3], 1.3, 0.05};
					r.lkj_eta = eta;
					const Eigen::MatrixXd L = theta_to_L(th, q), D = L * L.transpose();
					Eigen::MatrixXd T(q, q);
					for (intptr_t i = 0; i < q; i++)
						for (intptr_t j = 0; j < q; j++) T(i, j) = prior_ref_T(i, j, q, 1);
					auto gap = [](double a, double b) { return std::isfinite(a) && std::isfinite(b) ? std::abs(a - b) / std::max(1.0, std::abs(b))
					                                                                         : std::numeric_limits<double>::infinity(); };
					worst_raw = std::max(worst_raw, gap(raw_term_log_prior(th.data(), q, r, 0, (size_t) q), by_factorization::raw_term_log_prior(D, r, 0, (size_t) q)));
					worst_k = std::max(worst_k, gap(term_param_log_jacobian(th.data(), q), by_factorization::term_param_log_jacobian(D)));
					worst_t = std::max(worst_t, gap(random_term_log_prior(th.data(), q, r, 0, (size_t) q, &T),
					                                by_factorization::random_term_log_prior(D, r, 0, (size_t) q, T)));
				}
		expect(worst_raw < 1e-10, "prior on D against the factorization route", worst_raw, 0.0);
		expect(worst_k < 1e-10, "K against the factorization route", worst_k, 0.0);
		expect(worst_t < 1e-6, "prior on D_c against the factorization route", worst_t, 0.0);
	}

	// (g) Every finite θ has a finite density, which decreases as the correlation coordinates move away from zero
	// together, also beyond the point where the covariance is singular in double precision (all ω = w, w = 0 to 1e6;
	// priors on D, and on D_c with T up to ±3).
	{
		bool finite = true, decreasing = true;
		for (intptr_t q : {2, 4, 6})
			for (double eta : {0.5, 1.0, 4.0})
			{
				const intptr_t d = q + q * (q - 1) / 2;
				PriorSpec r;
				r.variance_components = VariancePrior{VariancePriorType::PC, 1.0, 0.05};
				r.lkj_eta = eta;
				Eigen::MatrixXd T(q, q);
				for (intptr_t i = 0; i < q; i++)
					for (intptr_t j = 0; j < q; j++) T(i, j) = prior_ref_T(i, j, q, 1);
				double last_raw = std::numeric_limits<double>::infinity();
				for (double w : {0.0, 1.0, 5.0, 10.0, 15.0, 19.0, 25.0, 40.0, 700.0, 1e6})
				{
					Eigen::VectorXd th = Eigen::VectorXd::Zero(d);
					for (intptr_t t = q; t < d; t++) th[t] = w;
					const double raw = raw_term_log_prior(th.data(), q, r, 0, (size_t) q);
					const double centred = random_term_log_prior(th.data(), q, r, 0, (size_t) q, &T);
					finite = finite && std::isfinite(raw) && std::isfinite(centred);
					decreasing = decreasing && raw < last_raw;
					last_raw = raw;
				}
			}
		expect(finite, "finite density for every finite theta", finite ? 1.0 : 0.0, 1.0);
		expect(decreasing, "density decreasing in the correlation coordinates", decreasing ? 1.0 : 0.0, 1.0);
	}

	if (g_failures == 0) std::printf("test_prior_density: all tests passed\n");
	return g_failures == 0 ? 0 : 1;
}
