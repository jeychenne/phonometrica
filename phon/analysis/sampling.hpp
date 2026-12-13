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
 * Purpose: random streams and samplers of the response distributions, written out so that a seed gives the same       *
 *          draws whatever the C++ standard library (see below).                                                       *
 *                                                                                                                     *
 * Credits: the Poisson sampler PTRS (RandomStream::poisson for mu >= 10) and log_gamma_fn are adapted from NumPy's    *
 * random_poisson_ptrs and random_loggam (numpy.random; Copyright (c) 2005-2025, NumPy Developers; numpy.random:       *
 * Copyright (c) 2019 Kevin Sheppard; 3-Clause BSD License): see file BSD-NumPy.txt, which reproduces NumPy's          *
 * copyright notices, licence conditions and disclaimer. The algorithm is Hoermann's (1993). The other samplers are    *
 * written from the publications cited.                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SAMPLING_HPP
#define PHONOMETRICA_SAMPLING_HPP

#include <cstdint>
#include <random>

namespace phonometrica::stats {

// Why own samplers. The C++ standard specifies the generators (std::mt19937_64 must give 9981545732273789042 at its
// 10000th call from the default seed), but not the distributions: std::normal_distribution, std::poisson_distribution,
// std::gamma_distribution and the others are implemented differently by libstdc++ (GCC), libc++ (Clang) and the
// Microsoft library, so the same seed gave other simulated responses, hence other scaled residuals, on another
// platform. The samplers below use the 64-bit integers of std::mt19937_64 only, through algorithms written here.
//
// What is guaranteed across platforms: for a given key, the same sequence of 64-bit integers, the same uniforms
// (exact conversions), the same algorithm and the same order of use. The decisions of the rejection steps are made
// with +, -, *, / and sqrt, which IEEE 754 rounds correctly, wherever an algorithm allows it (polar normal and
// Student t, the squeeze of the gamma and Poisson samplers, Bernoulli); the files that use them are compiled without
// contraction into fused multiply-adds (-ffp-contract=off), which would change the last bit of a*b + c on processors
// that have them.
//
// What is not guaranteed: log, exp, expm1 and pow come from the platform's mathematical library, which is not required
// to round correctly, so a continuous draw may differ in its last bit, and an integer draw (Poisson, negative binomial)
// may differ where an acceptance test that needs log or exp (the full test of the gamma and Poisson samplers, the
// search of the Poisson inversion, which needs exp(-mu)) falls within that bit of equality: of the order of 1e-16 per
// draw. The parameters given to the samplers (fitted means, scale) come from a fit that is itself computed with the
// mathematical library and with vectorised sums whose order depends on the processor, so they are not identical to the
// last bit across platforms either. A scaled residual changes only when a simulated value crosses the observed value,
// which these last-bit differences make extremely rare, but identity across platforms is not guaranteed.
//
// log Gamma is computed here (log_gamma_fn) rather than by std::lgamma, which writes a global (signgam) in the C
// library of Linux and macOS and is therefore not safe to call from several threads.

// The finaliser of SplitMix64 (Steele, Lea & Flood 2014): a bijection of 64-bit integers whose outputs for
// consecutive inputs are statistically independent; used to derive the seeds of independent streams.
inline uint64_t mix64(uint64_t z)
{
	z += 0x9e3779b97f4a7c15ull;
	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
	return z ^ (z >> 31);
}

// The seed of stream `index` of the use `kind` under the user's `seed`. For a given seed and kind, distinct indices
// give distinct seeds (mix64 is a bijection).
inline uint64_t stream_key(uint64_t seed, uint64_t kind, uint64_t index)
{
	return mix64(mix64(mix64(seed) ^ kind) ^ index);
}

// One stream of random numbers: std::mt19937_64 seeded with a 64-bit key (the standard's seeding procedure), and the
// samplers. Not thread-safe: one stream per thread or per unit of work.
class RandomStream
{
public:

	explicit RandomStream(uint64_t key) : m_engine(key) { }

	uint64_t bits() { return m_engine(); }

	// Uniform on [0, 1): the 53 high bits of a draw times 2^-53 (exact).
	double uniform() { return double(m_engine() >> 11) * 0x1.0p-53; }

	// Uniform on (0, 1): (k + 1/2) 2^-53, never 0 or 1 (exact).
	double uniform_open() { return (double(m_engine() >> 11) + 0.5) * 0x1.0p-53; }

	// Standard normal: Marsaglia's polar method (Marsaglia & Bray 1964); the second value of each pair is kept for
	// the next call.
	double normal();

	// Gamma(shape, 1), shape > 0: Marsaglia & Tsang (2000) for shape >= 1; for shape < 1, Gamma(shape + 1) U^(1/shape)
	// (Marsaglia & Tsang, section 6), which can underflow to 0 for very small shapes.
	double gamma(double shape);

	// log of a Gamma(shape, 1) variate, computed in logarithms for shape < 1 (no underflow).
	double log_gamma_variate(double shape);

	// Beta(a, b), a, b > 0: X / (X + Y), X ~ Gamma(a), Y ~ Gamma(b); in logarithms when a or b is below 1.
	double beta(double a, double b);

	// Student t with nu > 0 degrees of freedom: Bailey's polar method (Bailey 1994), exact.
	double student_t(double nu);

	// Poisson(mu), mu >= 0, as a double: inversion by sequential search from 0 for mu < 10, the transformed
	// rejection method PTRS (Hoermann 1993) for mu >= 10. mu above 1e17 is taken as 1e17.
	double poisson(double mu);

	// Negative binomial with mean mu and variance mu + mu^2 / theta: Poisson(lambda), lambda ~ Gamma(theta, mu/theta)
	// (as R's rnbinom with mu).
	double negative_binomial(double mu, double theta);

	// Bernoulli(p): 1 if a uniform on [0, 1) is below p.
	double bernoulli(double p) { return uniform() < p ? 1.0 : 0.0; }

private:

	std::mt19937_64 m_engine;
	double m_spare = 0;
	bool m_has_spare = false;
};

// log Gamma(x), x > 0: Stirling's series after shifting x to at least 7, relative accuracy about 1e-15.
// log_gamma_fn(k + 1) = log(k!). Adapted from NumPy's random_loggam (3-Clause BSD License; see the header and
// BSD-NumPy.txt).
double log_gamma_fn(double x);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_SAMPLING_HPP
