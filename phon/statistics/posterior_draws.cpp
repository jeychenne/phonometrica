// Phonometrica — implementation of posterior_draws.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

// Compiled with -ffp-contract=off (CMakeLists.txt), like posterior_predictive.cpp.

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string>
#include <phon/statistics/posterior_components.hpp>
#include <phon/statistics/posterior_draws.hpp>

namespace phonometrica::stats {
namespace {

// The name of the computation, for the error messages.
constexpr const char *DRAWS = "Draws from the posterior distribution";

std::string text(const String &s) { return std::string(s.data(), (size_t) s.size()); }

// The draws that the fit has kept, resampled with their weights.
void resample(const Model &m, RandomStream &random, PosteriorDraws &out)
{
	const ShapeDraws &kept = m.posterior.draws;
	const intptr_t n = out.count, p = m.beta.size(), T = kept.count;
	std::vector<double> cdf((size_t) T);
	double sum = 0;
	for (intptr_t t = 0; t < T; t++)
	{
		const double w = kept.weight[(size_t) t];
		if (w > 0) sum += w;   // also leaves out a NaN
		cdf[(size_t) t] = sum;
	}
	if (!(sum > 0) || !std::isfinite(sum) || m.se.size() < p) throw std::runtime_error(degenerate_message(DRAWS));
	out.values.resize((size_t) (n * p));
	for (intptr_t i = 0; i < n; i++)
	{
		const auto it = std::upper_bound(cdf.begin(), cdf.end(), random.uniform() * sum);
		const intptr_t t = std::min<intptr_t>(it - cdf.begin(), T - 1);
		for (intptr_t j = 0; j < p; j++)
			out.values[(size_t) (j * n + i)] = m.beta[j] + m.se[j] * (double) kept.z[(size_t) (j * T + t)];
	}
}

// Names of the hyperparameters of the components, in the order of component_hyper().
std::vector<String> hyper_names(const Model &m, SimFamily family)
{
	std::vector<String> names;
	for (intptr_t g = 0; g < m.random_effects.size(); g++)
	{
		const auto &re = m.random_effects[g];
		const std::string group = "|" + text(re.group_name) + ")";
		for (intptr_t t = 0; t < re.nterms; t++) names.push_back(String("sd(" + text(re.term_names[t]) + group));
		for (intptr_t i = 1; i < re.nterms; i++)
			for (intptr_t j = 0; j < i; j++)
				names.push_back(String("cor(" + text(re.term_names[j]) + "," + text(re.term_names[i]) + group));
	}
	switch (family)
	{
	case SimFamily::Gaussian: names.push_back("sd(residual)"); break;
	case SimFamily::NegBin: names.push_back("theta(NB)"); break;
	case SimFamily::Beta: names.push_back("phi(beta)"); break;
	case SimFamily::Student: names.push_back("sigma(student)"); names.push_back("nu(student)"); break;
	default: break;
	}
	return names;
}

std::vector<double> component_hyper(const Model &m, const PosteriorComponents &posterior, intptr_t k)
{
	std::vector<double> values;
	for (intptr_t g = 0; g < m.random_effects.size(); g++)
	{
		const Eigen::MatrixXd L = posterior.group_factor(k, g);
		const Eigen::MatrixXd V = L * L.transpose();
		for (intptr_t t = 0; t < V.rows(); t++) values.push_back(std::sqrt(V(t, t)));
		for (intptr_t i = 1; i < V.rows(); i++)
			for (intptr_t j = 0; j < i; j++) values.push_back(V(i, j) / std::sqrt(std::max(V(i, i) * V(j, j), 1e-300)));
	}
	double disp[2] = {0, 0};
	posterior.dispersion(k, disp);
	for (int j = 0; j < posterior.dispersions(); j++) values.push_back(disp[j]);
	return values;
}

Eigen::MatrixXd vcov_block(const Model &m, const std::vector<intptr_t> &rows, const std::vector<intptr_t> &cols)
{
	Eigen::MatrixXd V((intptr_t) rows.size(), (intptr_t) cols.size());
	for (size_t b = 0; b < cols.size(); b++)
		for (size_t a = 0; a < rows.size(); a++) V((intptr_t) a, (intptr_t) b) = m.vcov(rows[a], cols[b]);
	return V;
}

Eigen::VectorXd means(const Model &m, const std::vector<intptr_t> &cols)
{
	Eigen::VectorXd v((intptr_t) cols.size());
	for (size_t a = 0; a < cols.size(); a++) v[(intptr_t) a] = m.beta[cols[a]];
	return v;
}

} // namespace


PosteriorDraws draw_posterior(const Model &m, intptr_t count, RandomStream &random)
{
	if (!m.is_bayesian()) throw std::runtime_error("Draws from the posterior distribution need a Bayesian model.");
	const SimFamily family = sim_family(m.family, DRAWS);
	const intptr_t p = m.beta.size();
	PosteriorDraws out;
	out.count = count;
	for (intptr_t j = 0; j < p; j++) out.names.push_back(m.coef_names[j]);
	if (m.posterior.draws.consistent(p))
	{
		resample(m, random, out);
		return out;
	}

	const PosteriorComponents posterior(m, family, DRAWS);
	// The hyperparameters, if the fit has integrated over them: otherwise they are single values.
	const bool mixture = m.posterior.is_mixture();
	if (mixture)
		for (auto &name : hyper_names(m, family)) out.names.push_back(name);

	// The levels of the random-effect smooths are drawn after the other coefficients.
	std::vector<char> is_level((size_t) p, 0);
	if (mixture)
	{
		for (intptr_t t = 0; t < m.smooth_terms.size(); t++)
		{
			const auto &sm = m.smooth_terms[t];
			if (!sm.is_random_smooth()) continue;
			for (intptr_t c = sm.col_start; c < std::min(p, sm.col_start + sm.col_count); c++) is_level[(size_t) c] = 1;
		}
	}
	std::vector<intptr_t> first, levels;
	for (intptr_t c = 0; c < p; c++) (is_level[(size_t) c] ? levels : first).push_back(c);
	const intptr_t q = (intptr_t) first.size(), nl = (intptr_t) levels.size();

	out.values.resize((size_t) count * out.names.size());
	std::vector<intptr_t> comp((size_t) count);
	Eigen::MatrixXd z(q, count), zl(nl, count);
	for (intptr_t i = 0; i < count; i++)
	{
		comp[(size_t) i] = posterior.draw(random.uniform());
		for (intptr_t j = 0; j < q; j++) z(j, i) = random.normal();
		for (intptr_t j = 0; j < nl; j++) zl(j, i) = random.normal();
	}
	const Eigen::MatrixXd B = posterior.draw_coefficients(comp, z, first);
	for (intptr_t j = 0; j < q; j++)
		for (intptr_t i = 0; i < count; i++) out.values[(size_t) (first[(size_t) j] * count + i)] = B(j, i);

	if (nl > 0)
	{
		if (m.vcov.ndim() != 2 || m.vcov.nrow() != p || m.vcov.ncol() != p) throw std::runtime_error(refit_message(DRAWS));
		Eigen::MatrixXd V = vcov_block(m, levels, levels);
		Eigen::MatrixXd D(nl, count);
		D.colwise() = means(m, levels);
		if (q > 0)
		{
			// Regression of the levels on the other coefficients.
			const Eigen::LDLT<Eigen::MatrixXd> f(vcov_block(m, first, first));
			const Eigen::MatrixXd C = vcov_block(m, first, levels);
			const Eigen::MatrixXd A = f.solve(C);
			if (f.info() != Eigen::Success || !A.allFinite()) throw std::runtime_error(degenerate_message(DRAWS));
			V -= C.transpose() * A;
			D.noalias() += A.transpose() * (B.colwise() - means(m, first));
		}
		D.noalias() += covariance_root(V, DRAWS) * zl;
		for (intptr_t j = 0; j < nl; j++)
			for (intptr_t i = 0; i < count; i++) out.values[(size_t) (levels[(size_t) j] * count + i)] = D(j, i);
	}

	if (mixture)
	{
		std::map<intptr_t, std::vector<double>> hyper;
		for (intptr_t i = 0; i < count; i++)
		{
			const intptr_t k = comp[(size_t) i];
			auto it = hyper.find(k);
			if (it == hyper.end()) it = hyper.emplace(k, component_hyper(m, posterior, k)).first;
			for (size_t h = 0; h < it->second.size(); h++) out.values[((size_t) p + h) * (size_t) count + (size_t) i] = it->second[h];
		}
	}
	return out;
}

} // namespace phonometrica::stats
