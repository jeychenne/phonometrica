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
 * Created: 07/05/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * Note: The core architecture and integration logic were designed and authored by Julien Eychenne. Portions of the    *
 * statistical estimation logic in this file were developed with the assistance of Claude Opus 4.7 (Anthropic), based  *
 * on published statistical literature and reference implementations (notably bayesplot's ppc_dens_overlay,            *
 * ppc_bars and ppc_rootogram).  All AI-assisted logic has been manually audited, refactored, and validated against a  *
 * diverse suite of datasets and reference R packages to ensure mathematical accuracy and implementation integrity.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

// Compiled with -ffp-contract=off (CMakeLists.txt), like sampling.cpp and scaled_residuals.cpp.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <stdexcept>
#include <vector>
#include <Eigen/Cholesky>
#include <Eigen/Dense>
#include <Eigen/Eigenvalues>
#include <phon/statistics/posterior_predictive.hpp>
#include <phon/statistics/simulate_response.hpp>

namespace phonometrica::stats {
namespace {

// ── Tunables ─────────────────────────────────────────────────────────

constexpr int    N_OVERLAY      = 30;      // replicate density curves shown
constexpr int    MIN_KDE_GRID   = 200;     // density evaluation points: three per bandwidth,
constexpr int    MAX_KDE_GRID   = 1024;    // between these bounds
constexpr int    ROOTOGRAM_CAP  = 50;      // largest count shown one by one, and largest number of bars
constexpr double TAIL           = 0.005;   // part of the replicated values left out on each side of a density plot

// Kinds of the random streams (sampling.hpp, stream_key): ASCII words.
constexpr uint64_t STREAM_PPC_PARAMETERS = 0x7070637061726d73ull;   // "ppcparms"
constexpr uint64_t STREAM_PPC_RESPONSE = 0x7070637265737073ull;     // "ppcresps"

const char *refit_message =
	"Posterior predictive checks need the model to be refitted: it was saved by an earlier version, which did not "
	"keep the whole posterior distribution of its parameters.";

const char *degenerate_message =
	"Posterior predictive checks are not available for this model: the covariance matrix of its posterior "
	"distribution is not valid. See the warnings of the fit.";


// =====================================================================
// The posterior of the parameters
// =====================================================================

int dispersion_count(SimFamily f)
{
	switch (f)
	{
	case SimFamily::Gaussian:
	case SimFamily::NegBin:
	case SimFamily::Beta:
		return 1;
	case SimFamily::Student:
		return 2;
	default:
		return 0;
	}
}

// A matrix F with F F' = V: the Cholesky factor, or, for a covariance that is singular to machine precision (the
// coefficients of a smooth shrunk to a straight line), the symmetric eigendecomposition with its rounding errors set
// to zero.
Eigen::MatrixXd covariance_root(const Eigen::MatrixXd &V)
{
	if (!V.allFinite()) throw std::runtime_error(degenerate_message);
	Eigen::LLT<Eigen::MatrixXd> llt(V);
	if (llt.info() == Eigen::Success) return llt.matrixL();
	Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(0.5 * (V + V.transpose()));
	const Eigen::VectorXd ev = es.eigenvalues();
	if (es.info() != Eigen::Success || ev.minCoeff() < -1e-6 * ev.maxCoeff()) throw std::runtime_error(degenerate_message);
	return es.eigenvectors() * ev.cwiseMax(0.0).cwiseSqrt().asDiagonal();
}

// The posterior of a model as a list of components: weight, mean and covariance of the coefficients, dispersion, and
// covariance of the random effects. A fit without integration over hyperparameters has one, N(beta, vcov).
class PosteriorComponents
{
public:

	PosteriorComponents(const Model &model, SimFamily family) : m(model), pf(model.posterior), n_disp(dispersion_count(family)),
		gaussian(family == SimFamily::Gaussian)
	{
		p = m.beta.size();
		if (pf.is_mixture())
		{
			K = pf.ncomp;
			if (pf.dim != p || (intptr_t) pf.weight.size() != K || (intptr_t) pf.mean.size() != K * p
			    || pf.cov.dim() != p || pf.cov.components() != K || (intptr_t) pf.disp.size() != K * n_disp
			    || (!pf.hyper_weight.empty() && (intptr_t) pf.hyper_weight.size() != K))
				throw std::runtime_error(refit_message);
			weight = pf.hyper_weight.empty() ? pf.weight : pf.hyper_weight;
		}
		else if (pf.kind == "gaussian")
		{
			if (m.vcov.ndim() != 2 || m.vcov.nrow() != p || m.vcov.ncol() != p) throw std::runtime_error(refit_message);
			K = 1;
			weight.assign(1, 1.0);
		}
		else
		{
			throw std::runtime_error(refit_message);
		}
		double sum = 0;
		cdf.resize((size_t) K);
		for (intptr_t k = 0; k < K; k++)
		{
			// A weight below the smallest normal double comes back as NaN from a saved analysis.
			if (std::isnan(weight[(size_t) k])) weight[(size_t) k] = 0;
			if (!(weight[(size_t) k] >= 0)) throw std::runtime_error(degenerate_message);
			sum += weight[(size_t) k];
			cdf[(size_t) k] = sum;
		}
		if (!(sum > 0) || !std::isfinite(sum)) throw std::runtime_error(degenerate_message);
		for (intptr_t k = 0; k < K; k++) { cdf[(size_t) k] /= sum; weight[(size_t) k] /= sum; }

		// The factors of the (... | g) terms, one after the other.
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			const intptr_t q = m.random_effects[g].nterms;
			n_chol += q * (q + 1) / 2;
		}
		n_lambda = m.has_random_smooth_term() ? m.smooth_lambda_count() : 0;
		if (pf.is_mixture())
		{
			if ((n_chol > 0 && (intptr_t) pf.re_chol.size() != K * n_chol)
			    || (n_lambda > 0 && (intptr_t) pf.log_lambda.size() != K * n_lambda))
				throw std::runtime_error(refit_message);
		}
		else if (n_lambda > 0 && m.smooth_log_lambda.size() != n_lambda)
		{
			throw std::runtime_error(refit_message);
		}
	}

	// The component of a uniform number on [0, 1).
	intptr_t draw(double u) const
	{
		const auto it = std::upper_bound(cdf.begin(), cdf.end(), u);
		return std::min<intptr_t>(it - cdf.begin(), K - 1);
	}

	// Mean and covariance of the coefficients `cols` in component k.
	Eigen::VectorXd mean(intptr_t k, const std::vector<intptr_t> &cols) const
	{
		Eigen::VectorXd v((intptr_t) cols.size());
		for (size_t j = 0; j < cols.size(); j++)
			v[(intptr_t) j] = pf.is_mixture() ? pf.mean[(size_t) (k * p + cols[j])] : m.beta[cols[j]];
		return v;
	}

	Eigen::MatrixXd cov(intptr_t k, const std::vector<intptr_t> &cols) const
	{
		const intptr_t q = (intptr_t) cols.size();
		Eigen::MatrixXd V(q, q);
		for (intptr_t c = 0; c < q; c++)
		{
			for (intptr_t r = 0; r < q; r++)
			{
				const intptr_t i = cols[(size_t) r], j = cols[(size_t) c];
				V(r, c) = pf.is_mixture() ? pf.cov.at(k, i, j) : m.vcov(i, j);
			}
		}
		return V;
	}

	// sigma; theta; phi; (sigma, nu) of component k.
	void dispersion(intptr_t k, double *disp) const
	{
		if (pf.is_mixture())
		{
			for (int j = 0; j < n_disp; j++) disp[j] = pf.disp[(size_t) (k * n_disp + j)];
		}
		else if (m.is_gaussian()) disp[0] = m.rse;
		else if (m.is_negbin()) disp[0] = m.theta;
		else if (m.is_beta()) disp[0] = m.phi;
		else if (m.is_student()) { disp[0] = m.sigma; disp[1] = m.nu; }
		for (int j = 0; j < n_disp; j++)
			if (!std::isfinite(disp[j]) || disp[j] < 0) throw std::runtime_error(degenerate_message);
	}

	// Factor of the covariance of the random effects of group g in component k.
	Eigen::MatrixXd group_factor(intptr_t k, intptr_t g) const
	{
		const intptr_t q = m.random_effects[g].nterms;
		if (!pf.is_mixture()) return unpack_lower_triangle(m.random_effects[g].cov_chol.data(), q);
		intptr_t pos = 0;
		for (intptr_t h = 0; h < g; h++) pos += m.random_effects[h].nterms * (m.random_effects[h].nterms + 1) / 2;
		return unpack_lower_triangle(pf.re_chol.data() + k * n_chol + pos, q);
	}

	// Factor of the coefficients of the random-effect smooth t in component k.
	Eigen::MatrixXd smooth_factor(intptr_t k, intptr_t t) const
	{
		const double *ll = (pf.is_mixture() ? pf.log_lambda.data() + k * n_lambda : m.smooth_log_lambda.data())
		                   + m.smooth_lambda_offset(t);
		double disp[2] = {0, 0};
		if (gaussian) dispersion(k, disp);
		return redrawn_smooth_factor(m.smooth_terms[t], ll, gaussian ? disp[0] * disp[0] : 1.0, refit_message);
	}

	// One draw of the coefficients `cols` per replicate, in the columns of the result: replicate r takes the
	// component comp[r] and the standard normal numbers of the column r of z.
	//
	// `rescaled` (Bayesian GAMs): the table's mean m and covariance V are those of the mixture corrected by
	// importance sampling; with m0 and V0 the mean and covariance of the mixture, a draw b becomes
	// m + F F0^-1 (b - m0), V = F F' and V0 = F0 F0' the Cholesky factorisations, which has mean m and covariance V.
	// (The table moves and rescales the CDF of one linear function at a time; rescaling every coefficient by its own
	// factor would not give the variance of their sums.)
	Eigen::MatrixXd draw_coefficients(const std::vector<intptr_t> &comp, const Eigen::MatrixXd &z,
	                                  const std::vector<intptr_t> &cols) const
	{
		const intptr_t q = (intptr_t) cols.size(), R = (intptr_t) comp.size();
		Eigen::MatrixXd B(q, R);
		if (q == 0) return B;
		std::vector<std::vector<intptr_t>> at((size_t) K);
		for (intptr_t r = 0; r < R; r++) at[(size_t) comp[(size_t) r]].push_back(r);
		for (intptr_t k = 0; k < K; k++)
		{
			if (at[(size_t) k].empty()) continue;
			const Eigen::VectorXd mk = mean(k, cols);
			const Eigen::MatrixXd F = covariance_root(cov(k, cols));
			for (intptr_t r : at[(size_t) k]) B.col(r) = mk + F * z.col(r);
		}
		if (pf.is_mixture() && pf.rescaled)
		{
			if (m.vcov.ndim() != 2 || m.vcov.nrow() != p || m.vcov.ncol() != p) throw std::runtime_error(refit_message);
			Eigen::VectorXd m0 = Eigen::VectorXd::Zero(q), m1(q);
			Eigen::MatrixXd V0 = Eigen::MatrixXd::Zero(q, q), V1(q, q);
			for (intptr_t k = 0; k < K; k++)
				if (weight[(size_t) k] > 0) m0 += weight[(size_t) k] * mean(k, cols);
			for (intptr_t k = 0; k < K; k++)
			{
				if (!(weight[(size_t) k] > 0)) continue;
				const Eigen::VectorXd d = mean(k, cols) - m0;
				V0 += weight[(size_t) k] * (cov(k, cols) + d * d.transpose());
			}
			for (intptr_t a = 0; a < q; a++)
			{
				m1[a] = m.beta[cols[(size_t) a]];
				for (intptr_t b = 0; b < q; b++) V1(a, b) = m.vcov(cols[(size_t) a], cols[(size_t) b]);
			}
			B.colwise() -= m0;
			Eigen::LLT<Eigen::MatrixXd> f0(V0), f1(V1);
			if (f0.info() == Eigen::Success && f1.info() == Eigen::Success)
			{
				f0.matrixL().solveInPlace(B);
				B = (f1.matrixL() * B).eval();
			}
			else
			{
				for (intptr_t a = 0; a < q; a++)
					if (V0(a, a) > 0 && V1(a, a) > 0) B.row(a) *= std::sqrt(V1(a, a) / V0(a, a));
			}
			B.colwise() += m1;
		}
		return B;
	}

private:

	const Model &m;
	const PosteriorForm &pf;
	int n_disp = 0;
	bool gaussian = false;
	intptr_t p = 0, K = 0, n_chol = 0, n_lambda = 0;
	std::vector<double> weight, cdf;
};


// =====================================================================
// Replicated data sets
// =====================================================================

// A random effect redrawn in every replicate: its design, and its factor in each component.
struct RedrawnEffect
{
	RedrawnDesign design;
	std::map<intptr_t, Eigen::MatrixXd> factor;
};

// Simulates the replicates `which` (numbers among opt.replicates) and calls use(position in `which`, response) on each
// in order. Replicate r depends on the seed and on r only, not on the others simulated.
template<class Use>
void simulate_replicates(const Model &m, SimFamily family, unsigned int seed, const std::vector<int> &which, Use &&use)
{
	const intptr_t n = m.nobs, p = m.beta.size(), R = (intptr_t) which.size();
	const PosteriorComponents posterior(m, family);

	// ── Terms redrawn, and the coefficients that are not ─────────────
	std::vector<RedrawnEffect> effects;
	std::vector<char> redrawn((size_t) p, 0);
	for (intptr_t g = 0; g < m.random_effects.size(); g++)
		effects.push_back({redrawn_group_design(m.random_effects[g], n, refit_message), {}});
	const intptr_t n_groups = (intptr_t) effects.size();
	std::vector<intptr_t> smooths;
	for (intptr_t t = 0; t < m.smooth_terms.size(); t++)
	{
		const auto &sm = m.smooth_terms[t];
		if (!sm.is_random_smooth()) continue;
		effects.push_back({redrawn_smooth_design(m, sm, refit_message), {}});
		smooths.push_back(t);
		for (intptr_t c = sm.col_start; c < sm.col_start + sm.col_count; c++) redrawn[(size_t) c] = 1;
	}
	std::vector<intptr_t> cols;
	for (intptr_t c = 0; c < p; c++)
		if (!redrawn[(size_t) c]) cols.push_back(c);
	const intptr_t q = (intptr_t) cols.size();

	// ── Parameters of every replicate ────────────────────────────────
	std::vector<intptr_t> comp((size_t) R);
	Eigen::MatrixXd z(q, R);
	for (intptr_t r = 0; r < R; r++)
	{
		RandomStream par(stream_key(seed, STREAM_PPC_PARAMETERS, (uint64_t) which[(size_t) r]));
		comp[(size_t) r] = posterior.draw(par.uniform());
		for (intptr_t j = 0; j < q; j++) z(j, r) = par.normal();
	}
	const Eigen::MatrixXd B = posterior.draw_coefficients(comp, z, cols);
	for (intptr_t r = 0; r < R; r++)
	{
		const intptr_t k = comp[(size_t) r];
		for (size_t e = 0; e < effects.size(); e++)
		{
			if (effects[e].factor.count(k)) continue;
			effects[e].factor[k] = (intptr_t) e < n_groups ? posterior.group_factor(k, (intptr_t) e)
			                                               : posterior.smooth_factor(k, smooths[e - (size_t) n_groups]);
			if (!effects[e].factor[k].allFinite()) throw std::runtime_error(degenerate_message);
		}
	}

	// ── Responses, a few replicates at a time ────────────────────────
	Eigen::Map<const Eigen::MatrixXd> X(m.X.data(), n, p);
	Eigen::MatrixXd X_sub;
	if (q < p)
	{
		X_sub.resize(n, q);
		for (intptr_t j = 0; j < q; j++) X_sub.col(j) = X.col(cols[(size_t) j]);
	}
	std::vector<double> u, y((size_t) n);
	constexpr intptr_t BLOCK = 16;
	for (intptr_t r0 = 0; r0 < R; r0 += BLOCK)
	{
		const intptr_t size = std::min(BLOCK, R - r0);
		Eigen::MatrixXd eta(n, size);
		if (q == 0) eta.setZero();
		else if (q < p) eta.noalias() = X_sub * B.middleCols(r0, size);
		else eta.noalias() = X * B.middleCols(r0, size);
		for (intptr_t b = 0; b < size; b++)
		{
			const intptr_t r = r0 + b, k = comp[(size_t) r];
			RandomStream stream(stream_key(seed, STREAM_PPC_RESPONSE, (uint64_t) which[(size_t) r]));
			double *e = eta.col(b).data();
			if (!m.offset.empty())
				for (intptr_t i = 0; i < n; i++) e[i] += m.offset[i];
			for (const auto &effect : effects)
			{
				const auto &d = effect.design;
				const Eigen::MatrixXd &L = effect.factor.at(k);
				const intptr_t nt = d.nterms;
				u.assign((size_t) (d.nlevels * nt), 0.0);
				for (intptr_t l = 0; l < d.nlevels; l++)
				{
					for (intptr_t c = 0; c < nt; c++)
					{
						const double zc = stream.normal();
						for (intptr_t t = c; t < nt; t++) u[(size_t) (l * nt + t)] += L(t, c) * zc;
					}
				}
				for (intptr_t i = 0; i < n; i++)
				{
					const double *ul = u.data() + d.indices[(size_t) i] * nt, *zi = d.Z.data() + i * nt;
					for (intptr_t t = 0; t < nt; t++) e[i] += zi[t] * ul[t];
				}
			}
			double disp[2] = {0, 0};
			posterior.dispersion(k, disp);
			for (intptr_t i = 0; i < n; i++)
				y[(size_t) i] = simulate_response(stream, sim_linkinv(e[i], family), family, disp[0], disp[1]);
			use((int) r, y);
		}
	}
}


// =====================================================================
// Summaries
// =====================================================================

// Sample quantile by linear interpolation (R's default, type 7). Reorders v.
double quantile_of(std::vector<double> &v, double q)
{
	if (v.empty()) return 0;
	const double pos = q * (double) (v.size() - 1);
	const size_t lo = (size_t) std::floor(pos);
	std::nth_element(v.begin(), v.begin() + (intptr_t) lo, v.end());
	const double a = v[lo];
	if (lo + 1 >= v.size() || pos == (double) lo) return a;
	const double b = *std::min_element(v.begin() + (intptr_t) lo + 1, v.end());
	return a + (pos - (double) lo) * (b - a);
}

// Bandwidth of the densities: 0.9 min(SD, IQR / 1.34) n^(-1/5) (Silverman 1986, eq. 3.31), from the SD alone when
// the quartiles are equal; 0 for a constant response.
double silverman_bandwidth(std::vector<double> y)
{
	const double n = (double) y.size();
	if (y.size() < 2) return 0;
	double mean = 0, ss = 0;
	for (double v : y) mean += v;
	mean /= n;
	for (double v : y) ss += (v - mean) * (v - mean);
	const double sd = std::sqrt(ss / (n - 1));
	const double iqr = (quantile_of(y, 0.75) - quantile_of(y, 0.25)) / 1.34;
	const double s = iqr > 0 ? std::min(sd, iqr) : sd;
	return 0.9 * s * std::pow(n, -0.2);
}

// Gaussian kernel density estimate on the points `x` (equally spaced). Kernels are cut at 8 bandwidths, where they
// are 1e-14 of their height.
std::vector<double> density_on(const std::vector<double> &y, const std::vector<double> &x, double bw)
{
	const intptr_t G = (intptr_t) x.size();
	std::vector<double> out((size_t) G, 0.0);
	const double x0 = x.front(), dx = (x.back() - x0) / (double) (G - 1);
	for (double v : y)
	{
		if (v + 8 * bw < x0 || v - 8 * bw > x.back()) continue;
		const intptr_t a = std::max<intptr_t>(0, (intptr_t) std::ceil((v - 8 * bw - x0) / dx));
		const intptr_t b = std::min<intptr_t>(G - 1, (intptr_t) std::floor((v + 8 * bw - x0) / dx));
		for (intptr_t g = a; g <= b; g++)
		{
			const double z = (x[(size_t) g] - v) / bw;
			out[(size_t) g] += std::exp(-0.5 * z * z);
		}
	}
	const double norm = 1.0 / ((double) y.size() * bw * std::sqrt(2.0 * M_PI));
	for (auto &d : out) d *= norm;
	return out;
}

// The number of observations with each value of a count response.
class CountTable
{
public:

	void add(double v, int64_t count = 1)
	{
		if (v < SMALL)
		{
			const size_t i = (size_t) v;
			if (i >= m_small.size()) m_small.resize(i + 1, 0);
			m_small[i] += count;
		}
		else
		{
			m_large[v] += count;
		}
		m_total += count;
	}

	void add(const CountTable &t) { t.for_each([this](double v, int64_t c) { add(v, c); return true; }); }

	// Number of observations in [lo, hi).
	int64_t between(double lo, double hi) const
	{
		int64_t s = 0;
		for (double v = std::max(lo, 0.0); v < hi && v < (double) m_small.size(); v++) s += m_small[(size_t) v];
		for (auto it = m_large.lower_bound(lo); it != m_large.end() && it->first < hi; ++it) s += it->second;
		return s;
	}

	// Smallest value with at least q of the observations at or below it; q = 0: the minimum, 1: the maximum.
	double quantile(double q) const
	{
		const double target = std::max(q * (double) m_total, 1.0);
		double out = 0, sum = 0;
		for_each([&](double v, int64_t c) { sum += (double) c; out = v; return sum < target; });
		return out;
	}

private:

	// Calls f(value, count) on the values present, in increasing order, until it returns false.
	template<class F>
	void for_each(F &&f) const
	{
		for (size_t i = 0; i < m_small.size(); i++)
			if (m_small[i] > 0 && !f((double) i, m_small[i])) return;
		for (auto &[v, c] : m_large)
			if (!f(v, c)) return;
	}

	static constexpr double SMALL = 4096;
	std::vector<int64_t> m_small;
	std::map<double, int64_t> m_large;
	int64_t m_total = 0;
};

void summarise_binary(PosteriorPredictiveResult &res, const std::vector<double> &y, std::vector<double> ones)
{
	res.kind = PpcKind::BinomialBars;
	res.title   = "Posterior predictive check";
	res.x_label = "y";
	res.y_label = "Proportion";
	double obs = 0;
	for (double v : y) obs += v;
	obs /= (double) y.size();
	std::vector<double> zeros;
	for (double v : ones) zeros.push_back(1.0 - v);
	PpcDiscretePoint p0, p1;
	p0.x = 0;
	p0.obs = 1.0 - obs;
	p0.exp_lo   = quantile_of(zeros, 0.05);
	p0.exp_mean = quantile_of(zeros, 0.50);
	p0.exp_hi   = quantile_of(zeros, 0.95);
	p1.x = 1;
	p1.obs = obs;
	p1.exp_lo   = quantile_of(ones, 0.05);
	p1.exp_mean = quantile_of(ones, 0.50);
	p1.exp_hi   = quantile_of(ones, 0.95);
	res.discrete = {p0, p1};
}

void summarise_counts(PosteriorPredictiveResult &res, const std::vector<double> &y, const std::vector<CountTable> &reps)
{
	res.kind = PpcKind::Rootogram;
	res.title   = "Posterior predictive rootogram";
	res.x_label = "y";
	res.y_label = "√(count)";  // √(count)

	CountTable obs;
	for (double v : y) obs.add(v);

	// The values shown: up to the larger of the observed maximum and of the median of the replicates' maxima, one by
	// one when that is at most ROOTOGRAM_CAP. Otherwise from the smallest value to the 99 % quantile, and as far as
	// ROOTOGRAM_CAP bars go at least, in groups of 1, 2, 5, 10, 20... values so that there are no more bars than that;
	// and one more bar for all that is above: an extreme count neither stretches the axis nor disappears.
	std::vector<double> lows, highs;
	for (auto &t : reps) { lows.push_back(t.quantile(0)); highs.push_back(t.quantile(1)); }
	const double hi = std::max(obs.quantile(1), std::floor(quantile_of(highs, 0.5)));
	std::vector<std::pair<double, double>> bars;
	if (hi <= ROOTOGRAM_CAP)
	{
		for (int k = 0; k <= (int) hi; k++) bars.emplace_back(k, k + 1);
	}
	else
	{
		CountTable pooled;
		for (auto &t : reps) pooled.add(t);
		const double lo = std::min(obs.quantile(0), std::floor(quantile_of(lows, 0.5)));
		const double top = std::min(hi, std::max({obs.quantile(0.99), pooled.quantile(0.99), lo + ROOTOGRAM_CAP - 1}));
		double width = 1, first = lo, count = 0;
		const double steps[3] = {2.0, 2.5, 2.0};   // 1, 2, 5, 10, 20, 50...
		for (int s = 0; ; s++)
		{
			first = std::floor(lo / width) * width;
			count = std::floor(top / width) - std::floor(lo / width) + 1;
			if (count <= ROOTOGRAM_CAP) break;
			width *= steps[s % 3];
		}
		for (int b = 0; b < (int) count; b++) bars.emplace_back(first + b * width, first + (b + 1) * width);
		const double end = first + count * width;
		if (hi >= end)
		{
			res.open_ended = true;
			bars.emplace_back(end, std::numeric_limits<double>::infinity());
		}
		res.bin_width = (int) std::min(width, 1e9);
		if (width > 1)
			res.x_label = String::format("y (groups of %.0f values, labeled by the first%s)", width,
			                             res.open_ended ? String::format("; last bar: %.0f or more", end).data() : "");
		else if (res.open_ended)
			res.x_label = String::format("y (last bar: %.0f or more)", end);
	}

	std::vector<double> counts(reps.size());
	for (auto &[a, b] : bars)
	{
		for (size_t r = 0; r < reps.size(); r++) counts[r] = (double) reps[r].between(a, b);
		PpcDiscretePoint pt;
		pt.x = a;
		pt.obs      = std::sqrt((double) obs.between(a, b));
		pt.exp_lo   = std::sqrt(quantile_of(counts, 0.05));
		pt.exp_mean = std::sqrt(quantile_of(counts, 0.50));
		pt.exp_hi   = std::sqrt(quantile_of(counts, 0.95));
		res.discrete.push_back(pt);
	}
}

void summarise_density(PosteriorPredictiveResult &res, const std::vector<double> &y,
                       const std::vector<std::vector<double>> &reps, bool unit_interval)
{
	res.kind = PpcKind::Density;
	res.title   = "Posterior predictive density overlay";
	res.x_label = "y";
	res.y_label = "Density";

	// The range: the observed values, and the replicated ones but for TAIL on each side.
	double lo = *std::min_element(y.begin(), y.end());
	double hi = *std::max_element(y.begin(), y.end());
	{
		std::vector<double> pooled;
		for (auto &r : reps) pooled.insert(pooled.end(), r.begin(), r.end());
		lo = std::min(lo, quantile_of(pooled, TAIL));
		hi = std::max(hi, quantile_of(pooled, 1.0 - TAIL));
	}
	double bw = silverman_bandwidth(y);
	if (!(bw > 0)) bw = hi > lo ? 0.05 * (hi - lo) : 1.0;

	// Three more bandwidths, where the curves of the observed values come down to zero; a proportion stays in (0, 1).
	lo -= 3.0 * bw;
	hi += 3.0 * bw;
	if (unit_interval) { lo = std::max(lo, 0.0); hi = std::min(hi, 1.0); }

	const int G = (int) std::clamp(std::ceil(3.0 * (hi - lo) / bw) + 1, (double) MIN_KDE_GRID, (double) MAX_KDE_GRID);
	std::vector<double> x((size_t) G);
	for (int g = 0; g < G; g++) x[(size_t) g] = lo + (hi - lo) * (double) g / (double) (G - 1);
	res.obs_density = {x, density_on(y, x, bw)};
	for (auto &r : reps) res.rep_densities.push_back({x, density_on(r, x, bw)});
	res.n_overlay = (int) reps.size();
}

} // anonymous namespace


// ── Public entry point ───────────────────────────────────────────────

PosteriorPredictiveResult compute_posterior_predictive(const Model &m, const PosteriorPredictiveOptions &opt)
{
	if (!m.is_bayesian())
		throw std::runtime_error("Posterior predictive checks are only available for Bayesian models.");
	if (m.nobs == 0 || m.y.empty())
		throw std::runtime_error("This model carries no fitted data: posterior predictive checks are not available.");
	if (opt.replicates < 1 || opt.replicates > 10000)
		throw std::runtime_error("The number of replicates of a posterior predictive check must be between 1 and 10000.");
	if (m.nfixed <= 0)
		throw std::runtime_error("This model has no fixed-effect coefficients: posterior predictive checks are not available.");
	const intptr_t n = m.nobs;
	if (m.X.ndim() != 2 || m.X.nrow() != n || m.X.ncol() != m.beta.size() || m.y.size() != n
	    || (!m.offset.empty() && m.offset.size() != n))
		throw std::runtime_error(refit_message);

	PosteriorPredictiveResult res;
	const SimFamily family = sim_family(m.family, "Posterior predictive checks");
	res.family = m.family;
	res.n_replicates = opt.replicates;
	const std::vector<double> y(m.y.data(), m.y.data() + n);
	if (opt.keep_replicates) res.replicates.reserve((size_t) n * (size_t) opt.replicates);
	auto keep = [&](const std::vector<double> &rep) {
		if (opt.keep_replicates) res.replicates.insert(res.replicates.end(), rep.begin(), rep.end());
	};
	std::vector<int> all((size_t) opt.replicates);
	for (int r = 0; r < opt.replicates; r++) all[(size_t) r] = r;

	if (family == SimFamily::Binomial)
	{
		std::vector<double> ones;
		simulate_replicates(m, family, opt.seed, all, [&](int, const std::vector<double> &rep) {
			double s = 0;
			for (double v : rep) s += v;
			ones.push_back(s / (double) n);
			keep(rep);
		});
		summarise_binary(res, y, std::move(ones));
	}
	else if (family == SimFamily::Poisson || family == SimFamily::NegBin)
	{
		std::vector<CountTable> tables((size_t) opt.replicates);
		simulate_replicates(m, family, opt.seed, all, [&](int r, const std::vector<double> &rep) {
			for (double v : rep) tables[(size_t) r].add(v);
			keep(rep);
		});
		summarise_counts(res, y, tables);
	}
	else
	{
		// The curves of N_OVERLAY replicates, spread over all of them. The others are not shown: they are
		// simulated only when they are asked for.
		const int shown = std::min(N_OVERLAY, opt.replicates);
		std::vector<int> overlay((size_t) shown);
		for (int s = 0; s < shown; s++) overlay[(size_t) s] = (int) ((int64_t) s * opt.replicates / shown);
		std::vector<std::vector<double>> reps;
		simulate_replicates(m, family, opt.seed, opt.keep_replicates ? all : overlay,
		                    [&](int r, const std::vector<double> &rep) {
			if (!opt.keep_replicates || (reps.size() < overlay.size() && overlay[reps.size()] == r)) reps.push_back(rep);
			keep(rep);
		});
		summarise_density(res, y, reps, family == SimFamily::Beta);
	}
	return res;
}

} // namespace phonometrica::stats
