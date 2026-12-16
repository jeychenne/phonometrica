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
 * Purpose: check the density of the fixed-effect prior of Bayesian fits (FixedEffectPrior in phon/analysis/prior.hpp,*
 * fix batch 16, audit A5a-F1). The automatic priors are independent normals on Cβ, C unit triangular (the intercept  *
 * at the means of the columns, the other coefficients with their numeric components centred inside every product    *
 * column). Checked on y ~ x * z * f (8 coefficients): det C = 1 and C − I nilpotent; the log density FixedEffectPrior *
 * computes (nll) against the log density of the multivariate normal with precision Λ = C'DC and mean Λ⁻¹C'Dm, at     *
 * random points; and, for two coefficients with a C far from the identity, that exp(−nll) integrates to 1.           *
 *                                                                                                                    *
 **********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <random>
#include <phon/analysis/prior.hpp>

using namespace phonometrica;
using namespace phonometrica::stats;

static int g_failures = 0;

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

	if (g_failures == 0) std::printf("test_prior_density: all tests passed\n");
	return g_failures == 0 ? 0 : 1;
}
