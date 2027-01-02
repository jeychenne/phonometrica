// Phonometrica — the posterior of a Bayesian model as a list of components, from which its parameters are drawn: shared by
// the posterior predictive check (posterior_predictive.cpp) and the draws of the posterior (posterior_draws.cpp).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_POSTERIOR_COMPONENTS_HPP
#define PHONOMETRICA_POSTERIOR_COMPONENTS_HPP

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>
#include <Eigen/Cholesky>
#include <Eigen/Dense>
#include <Eigen/Eigenvalues>
#include <phon/statistics/simulate_response.hpp>

// Included only by files compiled with -ffp-contract=off (CMakeLists.txt; see random_stream.hpp).

namespace phonometrica::stats {

// The messages of a model that does not hold what the draws need. `what` names the computation ("Posterior predictive
// checks").
inline std::string refit_message(const char *what)
{
	return std::string(what) + " need the model to be refitted: it was saved by an earlier version, which did not keep the "
	       "whole posterior distribution of its parameters.";
}

inline std::string degenerate_message(const char *what)
{
	return std::string(what) + " are not available for this model: the covariance matrix of its posterior distribution is "
	       "not valid. See the warnings of the fit.";
}

inline int dispersion_count(SimFamily f)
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
inline Eigen::MatrixXd covariance_root(const Eigen::MatrixXd &V, const char *what)
{
	if (!V.allFinite()) throw std::runtime_error(degenerate_message(what));
	Eigen::LLT<Eigen::MatrixXd> llt(V);
	if (llt.info() == Eigen::Success) return llt.matrixL();
	Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(0.5 * (V + V.transpose()));
	const Eigen::VectorXd ev = es.eigenvalues();
	if (es.info() != Eigen::Success || ev.minCoeff() < -1e-6 * ev.maxCoeff()) throw std::runtime_error(degenerate_message(what));
	return es.eigenvectors() * ev.cwiseMax(0.0).cwiseSqrt().asDiagonal();
}

// The posterior of a model as a list of components: weight, mean and covariance of the coefficients, dispersion, and
// covariance of the random effects. A fit without integration over hyperparameters has one, N(beta, vcov).
class PosteriorComponents
{
public:

	// `what`: the name of the computation, for the error messages. It must outlive the object (a literal).
	PosteriorComponents(const Model &model, SimFamily family, const char *what) : m(model), pf(model.posterior), what(what), n_disp(dispersion_count(family)),
		gaussian(family == SimFamily::Gaussian)
	{
		p = m.beta.size();
		if (pf.is_mixture())
		{
			K = pf.ncomp;
			if (pf.dim != p || (intptr_t) pf.weight.size() != K || (intptr_t) pf.mean.size() != K * p
			    || pf.cov.dim() != p || pf.cov.components() != K || (intptr_t) pf.disp.size() != K * n_disp
			    || (!pf.hyper_weight.empty() && (intptr_t) pf.hyper_weight.size() != K))
				throw std::runtime_error(refit_message(what));
			weight = pf.hyper_weight.empty() ? pf.weight : pf.hyper_weight;
		}
		else if (pf.kind == "gaussian")
		{
			if (m.vcov.ndim() != 2 || m.vcov.nrow() != p || m.vcov.ncol() != p) throw std::runtime_error(refit_message(what));
			K = 1;
			weight.assign(1, 1.0);
		}
		else
		{
			throw std::runtime_error(refit_message(what));
		}
		double sum = 0;
		cdf.resize((size_t) K);
		for (intptr_t k = 0; k < K; k++)
		{
			// A weight below the smallest normal double comes back as NaN from a saved analysis.
			if (std::isnan(weight[(size_t) k])) weight[(size_t) k] = 0;
			if (!(weight[(size_t) k] >= 0)) throw std::runtime_error(degenerate_message(what));
			sum += weight[(size_t) k];
			cdf[(size_t) k] = sum;
		}
		if (!(sum > 0) || !std::isfinite(sum)) throw std::runtime_error(degenerate_message(what));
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
				throw std::runtime_error(refit_message(what));
		}
		else if (n_lambda > 0 && m.smooth_log_lambda.size() != n_lambda)
		{
			throw std::runtime_error(refit_message(what));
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

	intptr_t count() const { return K; }
	int dispersions() const { return n_disp; }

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
			if (!std::isfinite(disp[j]) || disp[j] < 0) throw std::runtime_error(degenerate_message(what));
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
		return redrawn_smooth_factor(m.smooth_terms[t], ll, gaussian ? disp[0] * disp[0] : 1.0, refit_message(what).c_str());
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
			const Eigen::MatrixXd F = covariance_root(cov(k, cols), what);
			for (intptr_t r : at[(size_t) k]) B.col(r) = mk + F * z.col(r);
		}
		if (pf.is_mixture() && pf.rescaled)
		{
			if (m.vcov.ndim() != 2 || m.vcov.nrow() != p || m.vcov.ncol() != p) throw std::runtime_error(refit_message(what));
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
	const char *what;
	int n_disp = 0;
	bool gaussian = false;
	intptr_t p = 0, K = 0, n_chol = 0, n_lambda = 0;
	std::vector<double> weight, cdf;
};

} // namespace phonometrica::stats

#endif // PHONOMETRICA_POSTERIOR_COMPONENTS_HPP
