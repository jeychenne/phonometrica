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
 * Created: 12/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * Credits: the Poisson sampler PTRS (RandomStream::poisson for mu >= 10) and log_gamma_fn are adapted from NumPy's    *
 * random_poisson_ptrs and random_loggam (numpy.random; Copyright (c) 2005-2025, NumPy Developers; numpy.random:       *
 * Copyright (c) 2019 Kevin Sheppard; 3-Clause BSD License): see file BSD-NumPy.txt, which reproduces NumPy's          *
 * copyright notices, licence conditions and disclaimer. The algorithm is Hoermann's (1993). The other samplers are    *
 * written from the publications cited.                                                                                *
 *                                                                                                                     *
 * References:                                                                                                         *
 *   - Marsaglia, G. & Bray, T. A. (1964). A convenient method for generating normal variables. SIAM Review 6(3),      *
 *     260-264.                                                                                                        *
 *   - Marsaglia, G. & Tsang, W. W. (2000). A simple method for generating gamma variables. ACM Transactions on        *
 *     Mathematical Software 26(3), 363-372.                                                                           *
 *   - Bailey, R. W. (1994). Polar generation of random variates with the t-distribution. Mathematics of Computation   *
 *     62(206), 779-781.                                                                                               *
 *   - Hoermann, W. (1993). The transformed rejection method for generating Poisson random variables. Insurance:       *
 *     Mathematics and Economics 12(1), 39-45.                                                                         *
 *   - Devroye, L. (1986). Non-Uniform Random Variate Generation. Springer (inversion by sequential search, X.3).       *
 *   - Steele, G. L., Lea, D. & Flood, C. H. (2014). Fast splittable pseudorandom number generators. OOPSLA 2014.      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

// Compiled with -ffp-contract=off (see the header and CMakeLists.txt).

#include <cmath>
#include <phon/statistics/sampling.hpp>

namespace phonometrica::stats {

double log_gamma_fn(double x)
{
	// Coefficients B_2k / (2k (2k - 1)) of Stirling's series, k = 1..10.
	static const double a[10] = {
		8.333333333333333e-02, -2.777777777777778e-03, 7.936507936507937e-04, -5.952380952380952e-04,
		8.417508417508418e-04, -1.917526917526918e-03, 6.410256410256410e-03, -2.955065359477124e-02,
		1.796443723688307e-01, -1.392432216905900e+00
	};
	if (x == 1.0 || x == 2.0) return 0.0;
	int shift = (x < 7.0) ? int(7.0 - x) : 0;
	double x0 = x + shift;
	const double x2 = (1.0 / x0) * (1.0 / x0);
	double s = a[9];
	for (int k = 8; k >= 0; k--) s = s * x2 + a[k];
	double gl = s / x0 + 0.9189385332046727 + (x0 - 0.5) * std::log(x0) - x0;   // 0.5 log(2 pi)
	for (int k = 0; k < shift; k++) { x0 -= 1.0; gl -= std::log(x0); }
	return gl;
}

double RandomStream::normal()
{
	if (m_has_spare)
	{
		m_has_spare = false;
		return m_spare;
	}
	double u, v, s;
	do {
		u = 2.0 * uniform() - 1.0;
		v = 2.0 * uniform() - 1.0;
		s = u * u + v * v;
	} while (s >= 1.0 || s == 0.0);
	const double f = std::sqrt(-2.0 * std::log(s) / s);
	m_spare = v * f;
	m_has_spare = true;
	return u * f;
}

// Marsaglia & Tsang for shape >= 1.
static double gamma_large(RandomStream &r, double shape)
{
	const double d = shape - 1.0 / 3.0;
	const double c = 1.0 / std::sqrt(9.0 * d);
	for (;;)
	{
		double x, v;
		do {
			x = r.normal();
			v = 1.0 + c * x;
		} while (v <= 0.0);
		v = v * v * v;
		const double u = r.uniform_open();
		const double x2 = x * x;
		if (u < 1.0 - 0.0331 * x2 * x2) return d * v;   // squeeze: arithmetic only
		if (std::log(u) < 0.5 * x2 + d * (1.0 - v + std::log(v))) return d * v;
	}
}

double RandomStream::log_gamma_variate(double shape)
{
	if (shape >= 1.0) return std::log(gamma_large(*this, shape));
	// Gamma(shape) = Gamma(shape + 1) U^(1/shape), in logarithms.
	const double g = gamma_large(*this, shape + 1.0);
	return std::log(g) + std::log(uniform_open()) / shape;
}

double RandomStream::gamma(double shape)
{
	if (shape >= 1.0) return gamma_large(*this, shape);
	return std::exp(log_gamma_variate(shape));
}

double RandomStream::beta(double a, double b)
{
	if (a >= 1.0 && b >= 1.0)
	{
		const double x = gamma_large(*this, a);
		const double y = gamma_large(*this, b);
		return x / (x + y);
	}
	const double lx = log_gamma_variate(a);
	const double ly = log_gamma_variate(b);
	return 1.0 / (1.0 + std::exp(ly - lx));
}

double RandomStream::student_t(double nu)
{
	double u, v, w;
	do {
		u = 2.0 * uniform() - 1.0;
		v = 2.0 * uniform() - 1.0;
		w = u * u + v * v;
	} while (w >= 1.0 || w == 0.0);
	// T = U sqrt(nu (W^(-2/nu) - 1) / W); expm1 keeps the precision for large nu.
	return u * std::sqrt(nu * std::expm1(-2.0 / nu * std::log(w)) / w);
}

double RandomStream::poisson(double mu)
{
	if (!(mu > 0.0)) return 0.0;
	if (mu < 10.0)
	{
		// Inversion by sequential search: the smallest k with U <= F(k).
		const double u = uniform();
		double p = std::exp(-mu), F = p;
		double k = 0.0;
		while (u > F)
		{
			k += 1.0;
			p *= mu / k;
			if (p == 0.0) break;   // F stopped growing below u (rounding): the far tail, probability < 1e-300
			F += p;
		}
		return k;
	}

	// PTRS: transformed rejection with a squeeze (Hoermann 1993, algorithm PTRS), adapted from NumPy's
	// random_poisson_ptrs (3-Clause BSD License; see the header and BSD-NumPy.txt).
	if (mu > 1e17) mu = 1e17;
	const double slam = std::sqrt(mu);
	const double loglam = std::log(mu);
	const double b = 0.931 + 2.53 * slam;
	const double a = -0.059 + 0.02483 * b;
	const double invalpha = 1.1239 + 1.1328 / (b - 3.4);
	const double vr = 0.9277 - 3.6224 / (b - 2.0);
	const double log_invalpha = std::log(invalpha);
	for (;;)
	{
		const double U = uniform_open() - 0.5;
		const double V = uniform_open();
		const double us = 0.5 - std::fabs(U);
		const double k = std::floor((2.0 * a / us + b) * U + mu + 0.43);
		if (us >= 0.07 && V <= vr) return k;   // squeeze: arithmetic only
		if (k < 0.0 || (us < 0.013 && V > us)) continue;
		if (std::log(V) + log_invalpha - std::log(a / (us * us) + b) <= -mu + k * loglam - log_gamma_fn(k + 1.0))
			return k;
	}
}

double RandomStream::negative_binomial(double mu, double theta)
{
	if (!(mu > 0.0)) return 0.0;
	const double lambda = (theta >= 1.0) ? gamma_large(*this, theta) * (mu / theta)
	                                     : std::exp(log_gamma_variate(theta) + std::log(mu / theta));
	return poisson(lambda);
}

} // namespace phonometrica::stats
