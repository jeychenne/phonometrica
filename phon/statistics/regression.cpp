// Phonometrica — implementation of regression.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// mgcv. The generalized additive models of this file (penalized_lm, penalized_glm and their helpers) reimplement
// parts of the R package mgcv, version 1.9-3, by Simon N. Wood (Copyright (C) Simon N. Wood; GNU General Public
// License version 2 or later, "GPL (>= 2)"; https://CRAN.R-project.org/package=mgcv). Four routines are translated or
// adapted from mgcv's source, and are included here under the GNU GPL version 3 or later, which mgcv's licence
// allows:
//
//   - wood_test_stat is translated, statement by statement, from testStat (R/mgcv.r; Wood 2013a), with a factor of
//     the smooth's block of X'WX in place of the QR factor of its columns and Imhof's method in place of Davies'
//     algorithm;
//   - random_effect_test is adapted from reTest and recov (Wood 2013b): the tail of reTest is translated, the two
//     branches of recov are redone with a Schur complement;
//   - smooth_term_tests is adapted from the loop over the smooth terms of summary.gam (with the edf1 of
//     gam.fit3.post.proc);
//   - the AR(1) transform of penalized_lm and its log-determinant correction of the REML score and the AIC are
//     adapted from bam.fit and bam (R/bam.r).
//
// The rest of the GAM code reimplements the methods of gam, gam.fit3 and magic and of the extended families nb, betar
// and scat from Wood's publications (Wood 2004, 2011; Wood, Pya & Säfken 2016), with mgcv's source consulted for
// conventions (sigma^2 under REML and ML, the REML and ML scores reported, the expected-weight covariance and EDF of
// the extended families). The P-IRLS has step halving as in gam.fit3, with its own weights, convergence rule and
// thresholds; the smoothing-parameter searches are Phonometrica's own: a Newton iteration on the derivatives of the
// criteria with
// respect to the log smoothing parameters, which follow Wood (2004, 2011) (newton_box_search, gaussian_derivs,
// log_pdet_derivs and the Newton searches of penalized_lm and penalized_glm_core; no code of mgcv's gam.outer, newton
// or gam.fit3 was translated), with the earlier derivative-free search as its fallback; psum_chisq evaluates the
// probability of psum.chisq by Imhof's method (Imhof 1961). Results are validated against mgcv 1.9-3. See the
// comments at each routine and
// docs/about/adapted-code.rst.
//
// lmerTest. Satterthwaite's degrees of freedom of the parametric terms of Gaussian GAMs fitted by REML with a random
// term (gam_satterthwaite_setup) are adapted from the R package lmerTest, version 3.1-3, by Alexandra Kuznetsova, Per
// Bruun Brockhoff and Rune Haubo Bojesen Christensen, who hold its copyright (GNU General Public License version 2 or
// later, "GPL (>= 2)"; https://CRAN.R-project.org/package=lmerTest): the inversion of the Hessian of the REML
// criterion in the variance parameters through its eigen-decomposition (a Moore-Penrose inverse over the eigenvalues
// above 1e-8 of the deviance Hessian) and the warning about the eigenvalues dropped follow as_lmerModLT, as in
// mixed_model.cpp; included here under the GNU GPL version 3 or later, which lmerTest's licence allows. The Hessian
// and the derivatives of the covariance are Phonometrica's own analytic ones (Kuznetsova, Brockhoff & Christensen
// 2017, for the method).
//
// R and MASS. The GLM fit (glm) uses the conventions of R's stats package (R Core Team; GPL-2 | GPL-3): the starting
// values of the binomial and Poisson families (initialize), the convergence rule and step halving of glm.fit, the
// perfect-fit rule of summary.lm; the algorithms are Phonometrica's own (McCullagh & Nelder 1989). The negative
// binomial is validated against MASS 7.3-65 (glm.nb; Brian Ripley and Bill Venables; GPL-2 | GPL-3; Venables & Ripley
// 2002).
//
// References:
//   - Imhof, J. P. (1961). Computing the distribution of quadratic forms in normal variables. Biometrika 48(3/4),
//     419-426.
//   - Kuznetsova, A., Brockhoff, P. B. & Christensen, R. H. B. (2017). lmerTest package: tests in linear mixed
//     effects models. Journal of Statistical Software 82(13), 1-26.
//   - McCullagh, P. & Nelder, J. A. (1989). Generalized Linear Models (2nd ed.). Chapman and Hall.
//   - Nocedal, J. & Wright, S. J. (2006). Numerical Optimization (2nd ed.). Springer.
//   - Venables, W. N. & Ripley, B. D. (2002). Modern Applied Statistics with S (4th ed.). Springer.
//   - Wood, S. N. (2004). Stable and efficient multiple smoothing parameter estimation for generalized additive
//     models. Journal of the American Statistical Association 99(467), 673-686.
//   - Wood, S. N. (2011). Fast stable restricted maximum likelihood and marginal likelihood estimation of
//     semiparametric generalized linear models. Journal of the Royal Statistical Society, Series B 73(1), 3-36.
//   - Wood, S. N. (2013a). On p-values for smooth components of an extended generalized additive model. Biometrika
//     100(1), 221-228.
//   - Wood, S. N. (2013b). A simple test for random effects in regression models. Biometrika 100(4), 1005-1010.
//   - Wood, S. N., Pya, N. & Säfken, B. (2016). Smoothing parameter and model selection for general smooth models.
//     Journal of the American Statistical Association 111(516), 1548-1563.
//
// Note: The core architecture and integration logic were designed and authored by Julien Eychenne. The statistical
// estimation logic in this file was developed with the assistance of Claude Opus 4.6 and later (Anthropic), based on
// published statistical literature and reference R implementations. All AI-assisted logic has been manually audited,
// refactored, and validated against a diverse suite of datasets and reference R packages to ensure mathematical
// accuracy and implementation integrity. While every effort has been made to ensure reliability, this software is
// provided without a guarantee of being bug-free. In the event that discrepancies or errors are discovered, the author
// will do his best to address them.

#include <boost/math/distributions/students_t.hpp>
#include <boost/math/distributions/chi_squared.hpp>
#include <boost/math/distributions/fisher_f.hpp>
#include <boost/math/quadrature/gauss_kronrod.hpp>
#include <boost/math/special_functions/digamma.hpp>
#include <boost/math/special_functions/trigamma.hpp>
#include <boost/math/distributions/normal.hpp>
#include <phon/statistics/regression.hpp>
#include <phon/statistics/mixed_model.hpp>
#include <phon/statistics/hyper_rule.hpp>
#include <phon/statistics/parallel.hpp>
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/statistics.hpp>
#include <phon/statistics/waic.hpp>
#include <phon/statistics/psis.hpp>
#include <phon/utils/matrix.hpp>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <numeric>
#include <optional>
#include <random>
#include <string>

namespace phonometrica::stats {

// =====================================================================
// Diagnostic env-var: PHON_DIAG_FIXED_LOG_LAMBDA
// =====================================================================
//
// When set, this env-var overrides the GCV smoothing-parameter search in
// penalized_lm and penalized_glm. Value is a comma-separated list of
// log10(λ) values. penalized_lm expects exactly K values (one per
// penalty); penalized_glm accepts K values or a single one applied to all
// penalties. On parse failure or count mismatch, a warning is printed to
// stderr and the override is ignored.
//
// Same gating discipline as PHON_DIAG_LAPLACE: read once at fitter entry,
// no perf cost when unset.
static std::optional<std::vector<double>> read_diag_fixed_log_lambda()
{
	const char *env = std::getenv("PHON_DIAG_FIXED_LOG_LAMBDA");
	if (!env || !*env) return std::nullopt;
	std::vector<double> out;
	std::string s = env;
	size_t pos = 0;
	while (pos <= s.size())
	{
		size_t comma = s.find(',', pos);
		size_t end = (comma == std::string::npos) ? s.size() : comma;
		std::string tok = s.substr(pos, end - pos);
		// trim whitespace
		while (!tok.empty() && std::isspace(static_cast<unsigned char>(tok.front()))) tok.erase(tok.begin());
		while (!tok.empty() && std::isspace(static_cast<unsigned char>(tok.back())))  tok.pop_back();
		if (tok.empty())
		{
			std::fprintf(stderr,
				"[PHON_DIAG_FIXED_LOG_LAMBDA] empty token in '%s'; ignoring override.\n", env);
			return std::nullopt;
		}
		char *endp = nullptr;
		double v = std::strtod(tok.c_str(), &endp);
		if (endp == tok.c_str() || *endp != '\0')
		{
			std::fprintf(stderr,
				"[PHON_DIAG_FIXED_LOG_LAMBDA] invalid value '%s'; ignoring override.\n", tok.c_str());
			return std::nullopt;
		}
		out.push_back(v);
		if (comma == std::string::npos) break;
		pos = comma + 1;
	}
	return out;
}

// =====================================================================
// Validation
// =====================================================================

static void validate_inputs(const Array<double> &y, const Array<double> &X)
{
	if (y.ndim() != 1) {
		throw error("y must be a one-dimensional array");
	}
	if (X.ndim() != 2) {
		throw error("X must be a two-dimensional array");
	}
	if (X.nrow() != y.size()) {
		throw error("Inconsistent number of observations in y and X");
	}
	if (X.nrow() <= X.ncol()) {
		throw error("Not enough data points to perform regression");
	}
}

// GAMs: at least as many coefficients as observations. mgcv fits such models
// (the penalty makes the coefficients estimable), but the GAM fitters here
// factor the n × p model matrix and need n > p; the message says what to do
// (audit A4-F11, item 1).
static void validate_penalized_inputs(const Array<double> &y, const Array<double> &X)
{
	if (X.ndim() == 2 && y.ndim() == 1 && X.nrow() == y.size() && X.nrow() <= X.ncol())
	{
		throw error("Too few observations for this model: it has % coefficients for % observations. Reduce k in the "
		            "smooth terms (s(x, k=5), for example) or remove terms.", X.ncol(), X.nrow());
	}
	validate_inputs(y, X);
}

// =====================================================================
// Store design matrices in model (for diagnostics and predict)
// =====================================================================

static void store_matrices(Model &model, const Array<double> &y, const Array<double> &X)
{
	model.y = y;
	model.X = X;
	model.nobs = y.size();
	model.nfixed = X.ncol();
}

// Store the variance-covariance matrix of fixed-effect coefficients in the model.
static void store_vcov(Model &model, const Eigen::MatrixXd &cov)
{
	intptr_t p = cov.rows();
	model.vcov = Array<double>(p, p, 0.0);
	for (intptr_t i = 0; i < p; i++) {
		for (intptr_t j = 0; j < p; j++) {
			model.vcov(i, j) = cov(i, j);
		}
	}
}

// =====================================================================
// p-values, warnings
// =====================================================================

double two_sided_p(double stat, double df)
{
	const double nan = std::numeric_limits<double>::quiet_NaN();
	if (std::isnan(stat) || std::isnan(df) || !(df > 0)) return nan;
	const double a = std::abs(stat);
	if (std::isinf(a)) return 0.0;
	try
	{
		if (std::isinf(df))
			return 2.0 * boost::math::cdf(boost::math::complement(boost::math::normal_distribution<double>(), a));
		return 2.0 * boost::math::cdf(boost::math::complement(boost::math::students_t_distribution<double>(df), a));
	}
	catch (...)
	{
		return nan;
	}
}

// Appends a line to the fit's warning text.
static void add_fit_warning(Model &model, const std::string &text)
{
	if (!model.fit_warning.empty()) model.fit_warning.append("\n");
	model.fit_warning.append(String(text.data(), (intptr_t) text.size()));
}

// Standard errors, statistics and two-sided p-values from the covariance of the
// coefficients (scaled by `dispersion`); df is the degrees of freedom of the
// reference t distribution, +∞ for the standard normal. A variance that is not
// finite and positive gives an SE, a statistic and a p-value of NaN, and the
// returned list names those coefficients by index (empty if none).
static std::vector<intptr_t> coefficient_tests(Model &model, const Eigen::MatrixXd &cov, double df)
{
	const intptr_t m = model.beta.size();
	const double nan = std::numeric_limits<double>::quiet_NaN();
	std::vector<intptr_t> bad;
	model.se = Array<double>(m, 0.0);
	model.stat = Array<double>(m, 0.0);
	model.p = Array<double>(m, 0.0);
	for (intptr_t i = 0; i < m; i++)
	{
		const double v = cov(i, i);
		if (std::isfinite(v) && v >= 0 && std::isfinite(model.beta[i]))
		{
			model.se[i] = std::sqrt(v);
			model.stat[i] = model.beta[i] / model.se[i];   // ±∞ (p = 0) or NaN when SE = 0
			model.p[i] = two_sided_p(model.stat[i], df);
		}
		else
		{
			model.se[i] = model.stat[i] = model.p[i] = nan;
			bad.push_back(i);
		}
	}
	return bad;
}

static std::string index_list(const std::vector<intptr_t> &idx)
{
	std::string s;
	for (size_t k = 0; k < idx.size(); k++)
	{
		if (k) s += ", ";
		s += "#" + std::to_string(idx[k] + 1);
	}
	return s;
}


// =====================================================================
// Least squares on scaled columns (audit A2-F3, A2-F6, A2-F14)
// =====================================================================
//
// min_d ‖sw ∘ (r − X d)‖² (sw = √w; unit weights when sw is null) is solved by
// a Householder QR factorisation of A = (sw ∘ X) S⁻¹, where S is the diagonal of
// the Euclidean norms of the columns of sw ∘ X, so that every column of A has
// unit length. The factorisation then depends on the collinearity of the
// columns and not on their units: a column in units of 1e−12 next to one in
// units of 1e12 is as harmless as two columns in the same units, and the
// accuracy lost is about log10 κ(A) digits, where the normal equations lose
// twice as many (Golub & Van Loan 2013, sec. 5.3–5.4). With A = QR,
//   d = S⁻¹ R⁻¹ (Qᵀ (sw ∘ r))_{1..p},   (XᵀWX)⁻¹ = S⁻¹ R⁻¹ R⁻ᵀ S⁻¹.
// If a diagonal entry of R is negligible (a column that is zero once weighted,
// as when the weights of a separated level vanish, or one that is numerically a
// combination of the others), a column-pivoted QR is used instead: the
// coefficients outside its numerical rank get a zero step and a NaN variance.
struct ScaledLs
{
	Eigen::VectorXd solution;   // d
	Eigen::VectorXd sd;         // √diag((XᵀWX)⁻¹), NaN outside the rank
	Eigen::MatrixXd cov;        // (XᵀWX)⁻¹, if requested (NaN rows/columns outside the rank)
	intptr_t rank = 0;
};

static ScaledLs scaled_least_squares(const Eigen::Ref<const Eigen::MatrixXd> &X, const Eigen::VectorXd *sw,
                                     const Eigen::VectorXd &r, bool want_cov)
{
	using namespace Eigen;
	const intptr_t n = X.rows(), p = X.cols();
	const double nan = std::numeric_limits<double>::quiet_NaN();
	// Relative size of a diagonal entry of R (columns of unit length) below which
	// the column is taken as dependent on the previous ones.
	constexpr double rank_tol = 1e-12;

	VectorXd s(p);
	auto make_scaled = [&]() {
		MatrixXd A = sw ? MatrixXd(sw->asDiagonal() * X) : MatrixXd(X);
		for (intptr_t j = 0; j < p; j++)
		{
			const double nj = A.col(j).norm();
			s[j] = (nj > 0 && std::isfinite(nj)) ? nj : 1.0;
			A.col(j) /= s[j];
		}
		return A;
	};
	const VectorXd b = sw ? VectorXd(sw->cwiseProduct(r)) : VectorXd(r);

	ScaledLs out;
	out.solution = VectorXd::Zero(p);
	out.sd = VectorXd::Constant(p, nan);
	if (want_cov) out.cov = MatrixXd::Constant(p, p, nan);

	MatrixXd R;                 // rank × rank, upper triangular, columns in the order of perm
	VectorXd qtb;               // (Qᵀ b)_{1..rank}
	std::vector<intptr_t> perm((size_t) p);
	std::iota(perm.begin(), perm.end(), intptr_t(0));
	intptr_t rank = 0;

	MatrixXd A = make_scaled();
	bool plain = n >= p && A.allFinite() && b.allFinite();
	if (plain)
	{
		HouseholderQR<Ref<MatrixXd>> qr(A);   // in place: A now holds the factor
		double dmin = std::numeric_limits<double>::infinity();
		for (intptr_t j = 0; j < p; j++) dmin = std::min(dmin, std::abs(qr.matrixQR()(j, j)));
		if (dmin > rank_tol && std::isfinite(dmin))
		{
			R = qr.matrixQR().topRows(p).triangularView<Upper>();
			qtb = (qr.householderQ().adjoint() * b).head(p);
			rank = p;
		}
		else
		{
			plain = false;
		}
	}
	if (!plain)
	{
		A = make_scaled();
		if (!A.allFinite() || !b.allFinite())
		{
			out.solution.setConstant(nan);
			return out;
		}
		ColPivHouseholderQR<MatrixXd> qr(A);
		qr.setThreshold(rank_tol);
		rank = qr.rank();
		R = qr.matrixR().topLeftCorner(rank, rank).triangularView<Upper>();
		qtb = (qr.householderQ().adjoint() * b).head(rank);
		for (intptr_t k = 0; k < p; k++) perm[(size_t) k] = qr.colsPermutation().indices()[k];
	}
	out.rank = rank;
	if (rank == 0) return out;

	const VectorXd dt = R.triangularView<Upper>().solve(qtb);
	const MatrixXd Rinv = R.triangularView<Upper>().solve(MatrixXd::Identity(rank, rank));
	for (intptr_t k = 0; k < rank; k++)
	{
		const intptr_t j = perm[(size_t) k];
		out.solution[j] = dt[k] / s[j];
		out.sd[j] = Rinv.row(k).norm() / s[j];
	}
	if (want_cov)
	{
		const MatrixXd C = Rinv * Rinv.transpose();
		for (intptr_t a = 0; a < rank; a++)
			for (intptr_t c = 0; c < rank; c++)
			{
				const intptr_t i = perm[(size_t) a], j = perm[(size_t) c];
				out.cov(i, j) = C(a, c) / (s[i] * s[j]);
			}
	}
	return out;
}


// =====================================================================
// Linear model (OLS)
// =====================================================================

Model lm(const Array<double> &y, const Array<double> &X, const Array<double> &offset)
{
	using namespace Eigen;

	validate_inputs(y, X);

	intptr_t m = X.ncol();
	intptr_t n = X.nrow();

	Model model;
	model.family = "gaussian";
	model.link = "identity";
	store_matrices(model, y, X);
	if (!offset.empty()) model.offset = offset;

	// If an offset is present, solve OLS on y_adj = y - offset.
	Map<ColVector<double>> y1(const_cast<double*>(y.data()), n);
	ColVector<double> y_work = y1;
	if (!offset.empty()) {
		Map<const ColVector<double>> off(offset.data(), n);
		y_work -= off;
	}

	// One QR factorisation of X with scaled columns gives the coefficients and
	// (XᵀX)⁻¹ (audit A2-F6, A2-F14: the covariance used to come from an explicit
	// inverse of XᵀX, evaluated again for every coefficient, and the SVD was
	// taken on unscaled columns).
	Map<Matrix<double>> X1(const_cast<double*>(X.data()), n, m);
	const ScaledLs ls = scaled_least_squares(X1, nullptr, y_work, true);
	model.beta = Array<double>(m, 0.0);
	for (intptr_t j = 0; j < m; j++) model.beta[j] = ls.solution[j];

	// Fitted values and residuals
	model.fitted = Array<double>(n, 0.0);
	model.residuals = Array<double>(n, 0.0);

	for (intptr_t i = 0; i < n; i++)
	{
		double val = 0.0;
		for (intptr_t j = 0; j < m; j++) {
			val += X(i, j) * model.beta[j];
		}
		if (!offset.empty()) val += offset[i];
		model.fitted[i] = val;
	}

	// Residual variance
	intptr_t df = n - m;
	model.df_residual = df;
	long double sse = 0.0;

	for (intptr_t i = 0; i < n; i++)
	{
		auto e = y[i] - model.fitted[i];
		model.residuals[i] = e;
		sse += e * e;
	}
	auto rv = sse / df;
	model.rse = sqrt(static_cast<double>(rv));

	// Covariance σ̂²(XᵀX)⁻¹; t tests on n − p df.
	const MatrixXd cov = static_cast<double>(rv) * ls.cov;
	store_vcov(model, cov);
	auto bad = coefficient_tests(model, cov, double(df));
	if (!bad.empty())
		add_fit_warning(model, "the standard errors of coefficients " + index_list(bad)
		                       + " could not be computed: the design matrix is numerically singular");
	else
	{
		// R's rule (summary.lm): the residual variance is zero to machine
		// precision when it is below 1e-30 (mean(f)² + var(f)), f the fitted
		// values without the offset (audit A1-F11). The fit is kept: its
		// coefficients are the exact solution, but the standard errors, the
		// tests and the log-likelihood (of a Gaussian with a variance of
		// zero) are not meaningful.
		double fm = 0.0, fv = 0.0;
		for (intptr_t i = 0; i < n; i++) fm += model.fitted[i] - (offset.empty() ? 0.0 : offset[i]);
		fm /= (double) n;
		for (intptr_t i = 0; i < n; i++)
		{
			const double d = model.fitted[i] - (offset.empty() ? 0.0 : offset[i]) - fm;
			fv += d * d;
		}
		fv /= (double) std::max<intptr_t>(n - 1, 1);
		if (!(static_cast<double>(rv) >= 1e-30 * (fm * fm + fv)))
			add_fit_warning(model, "essentially perfect fit: the residual variance is zero to machine precision (the "
			                       "response is an exact linear function of the predictors), so the standard errors, "
			                       "the tests and the log-likelihood are not meaningful");
	}

	// R² on the response minus the offset (audit A2-F10), with the centred total
	// sum of squares whether or not the formula has an intercept (so that y ~ 0 + a
	// and y ~ a, the same model, have the same R²; without an intercept and
	// without a factor, R² can then be negative: the model fits worse than a
	// constant). Adjusted R² = 1 − [RSS/(n − p)] / [TSS/(n − 1)], p the number of
	// coefficients.
	double ybar = y_work.mean();
	long double ssr = 0.0;
	long double sst = 0.0;

	for (intptr_t i = 0; i < n; i++)
	{
		ssr += model.residuals[i] * model.residuals[i];
		sst += (y_work[i] - ybar) * (y_work[i] - ybar);
	}
	model.r2 = 1 - double(ssr / sst);
	model.adj_r2 = 1 - (1 - model.r2) * (double(n - 1) / double(n - m));

	// Log-likelihood (Gaussian profile log-likelihood)
	Map<ColVector<double>> y_eig(const_cast<double*>(y.data()), n);
	Map<ColVector<double>> mu_eig(model.fitted.data(), n);
	model.loglik = detail::gaussian_loglik(y_eig, mu_eig);
	model.compute_information_criteria();

	// OLS always converges
	model.niter = 0;
	model.converged = true;

	return model;
}


// =====================================================================
// Generalized linear model (IRLS)
// =====================================================================

Model glm(const Array<double> &y, const Array<double> &X, const Family &fam, bool robust, int max_iter,
          const Array<double> &offset)
{
	validate_inputs(y, X);

	intptr_t m = X.ncol();
	intptr_t n = X.nrow();

	Model model;
	model.family = fam.name;
	model.link = fam.link_name;
	store_matrices(model, y, X);
	if (!offset.empty()) model.offset = offset;

	// Eigen views over the input arrays
	Eigen::Map<Matrix<double>> Xm(const_cast<double *>(X.data()), n, m);
	Eigen::Map<ColVector<double>> ym(const_cast<double *>(y.data()), n);
	const bool has_off = !offset.empty();
	Eigen::VectorXd off_eig;
	if (has_off) {
		off_eig = Eigen::Map<const ColVector<double>>(offset.data(), n);
	}

	// Diagnostic flag (PHON_DIAG_IRLS=1) — one-shot env-var read,
	// matches the PHON_DIAG_LAPLACE / PHON_DIAG_PIRLS idiom in
	// mixed_model.cpp. Zero cost when off.
	static const bool diag_irls_on = []() {
		const char *e = std::getenv("PHON_DIAG_IRLS");
		return e && e[0] && e[0] != '0';
	}();

	// ── R-style data-informed initialization ────────────────────────
	//
	// We use R's `mustart` values (those of the stats families'
	// initialize), with a first step of our own: start from the
	// data-informed μ, take its link-scale, then regress on X to get β₀.
	// Reduces typical IRLS iteration count by 1–2 and matches what users
	// debugging against stats::glm() expect.
	//
	//   Gaussian: μ_start = y                       (identity link)
	//   Binomial: μ_start = (y + 0.5) / 2           (avoids 0/1 boundary)
	//   Poisson:  μ_start = y + 0.1                 (avoids log(0))
	//
	// Falls back to β=0 if that regression cannot be solved.
	//
	// custom_weights families (Student-t) and dispersion-parameter
	// families (NB, Beta) never reach glm() from fit() — they route
	// through mixed_model_multistart in fit_impl (with empty groups),
	// which calls glm() only for its starting values. So we only handle
	// canonical-link families here.
	Eigen::VectorXd mu_start(n);
	if (fam.name == "binomial") {
		for (intptr_t i = 0; i < n; i++) mu_start[i] = (ym[i] + 0.5) / 2.0;
	}
	else if (fam.name == "poisson") {
		for (intptr_t i = 0; i < n; i++) mu_start[i] = ym[i] + 0.1;
	}
	else {
		// gaussian and any other identity-link family routed here
		mu_start = ym;
	}
	Eigen::VectorXd eta_start = fam.link(mu_start);
	if (has_off) eta_start -= off_eig;

	Eigen::VectorXd beta = scaled_least_squares(Xm, nullptr, eta_start, false).solution;
	if (!beta.allFinite()) beta = Eigen::VectorXd::Zero(m);

	// ── Negative log-likelihood at an iterate (for the line search) ──
	// +∞ on any non-finite intermediate (e.g. μ saturating → log 0 in
	// loglik) so the step-halver treats overflow identically to a
	// rejected step.
	auto nll_at = [&](const Eigen::VectorXd &b) -> double {
		Eigen::VectorXd eta = Xm * b;
		if (has_off) eta += off_eig;
		Eigen::VectorXd mu = fam.linkinv(eta);
		double d = -fam.loglik_at(ym, eta, mu);
		return std::isfinite(d) ? d : std::numeric_limits<double>::infinity();
	};
	// Residual deviance (R's deviance()) at an iterate, for the convergence rule.
	// Bernoulli: −2ℓ (the saturated log-likelihood is 0), from η, so that it is
	// accurate for every η (audit A1-F7).
	auto deviance_at = [&](const Eigen::VectorXd &b) -> double {
		Eigen::VectorXd eta = Xm * b;
		if (has_off) eta += off_eig;
		if (fam.loglik_eta) return -2.0 * fam.loglik_eta(ym, eta);
		Eigen::VectorXd mu = fam.linkinv(eta);
		return fam.deviance_residuals(ym, mu).squaredNorm();
	};
	double nll_curr = nll_at(beta);

	// ── IRLS with step-halving ────────────────────────────────────
	// One outer iteration:
	//   * compute η = Xβ + offset, μ = linkinv(η)
	//   * w_i  = (dμ/dη)² / V(μ)                  [IRLS weight]
	//   * r_i  = (y_i − μ_i) / (dμ/dη)_i          [working residual]
	//   * d = argmin ‖√w ∘ (r − X d)‖², by QR of √W X with columns
	//     scaled to unit length (scaled_least_squares): the Fisher-scoring
	//     (Newton, for these canonical links) step, solved without forming
	//     XᵀWX, so that the digits lost grow as κ(X), not κ(X)² (A2-F3)
	//   * line-search β + α·d, α ∈ {1, 0.5, …, 2⁻¹⁰}, accepting a finite
	//     deviance that does not go up by more than a small slack
	//
	// Convergence (scale invariant, audit A2-F3): after a full step,
	//     |D − D_old| / (|D| + 0.1) < 1e−8        (R's glm.fit rule, D the
	//                                               residual deviance), and
	//     s = max_j |d_j| / (|β_j| + SE_j) < 1e−8 (the step is small against
	//                                               the coefficient and its SE)
	// Both quantities are unchanged when a predictor or the coefficients are
	// rescaled. The second keeps the accuracy of the estimates: Fisher scoring
	// converges quadratically for these links, so the error left is far below
	// 1e−8 SE. Rounding puts a floor under s, near κ(X)·ε relative to the SE
	// (5e−11 at κ = 2e6, n = 300): if s has stopped decreasing (it did not fall
	// below half its previous value) while it is below 1e−6, the iteration has
	// reached that floor and stops as well. The rule used to be
	// max_j |d_j| < 1e−8, an absolute tolerance that could not be met when the
	// coefficients are large (rounding noise above 1e−8) and was met at once
	// when they are tiny.
	constexpr int MAX_HALVINGS = 10;
	constexpr double DEV_TOL = 1e-8;
	constexpr double STEP_TOL = 1e-8;
	constexpr double STEP_FLOOR_TOL = 1e-6;
	double prev_step_crit = std::numeric_limits<double>::infinity();
	int niter = 0;
	bool converged = false;
	std::string stop_reason;
	double dev_curr = deviance_at(beta);

	for (int iter = 0; iter < max_iter; iter++)
	{
		niter = iter + 1;

		Eigen::VectorXd eta = Xm * beta;
		if (has_off) eta += off_eig;
		Eigen::VectorXd mu = fam.linkinv(eta);
		Eigen::VectorXd mu_eta_v, V, resid;
		if (fam.derivs_eta)
		{
			// Binomial: y − μ and dμ/dη = V(μ) from η (audit A1-F7).
			fam.derivs_eta(ym, eta, &resid, &mu_eta_v);
			V = mu_eta_v;
		}
		else
		{
			mu_eta_v = fam.mu_eta(mu);
			V = fam.variance(mu);
			resid = ym - mu;
		}

		Eigen::VectorXd sw(n), r(n);
		for (intptr_t i = 0; i < n; i++)
		{
			double me = mu_eta_v[i];
			double v = V[i];
			// μ_η and V both → 0 at the boundary of μ's support
			// (binomial μ=0/1; Poisson μ=0). For canonical-link
			// families the algebraic limit of w·r is finite, but
			// r would be ±∞ from y/0. We zero the contribution of
			// degenerate observations and let step-halving / next
			// iteration correct.
			//
			// Binomial (quantities from η, audit A1-F7): the weight is
			// floored at 1e-15 instead, and the score y − μ kept, so that
			// w·r is the score of every observation. A misclassified
			// observation at |η| > 34.5 has a score of ±1, which zeroing
			// would drop from the step: the iteration would then converge
			// to a point that is not the maximum. (The inner solvers of the
			// mixed-model and GAM paths floor the weight in the same way, at
			// 1e-10.) Correctly classified observations there have a score
			// below 1e-15, and contribute nothing either way.
			//
			// So for a Poisson count above 0 whose μ is below 1e-15 (an offset at
			// odds with the counts), whose score is y.
			if ((fam.derivs_eta || (fam.name == "poisson" && ym[i] > 0)) && std::abs(me) < 1e-15) {
				sw[i] = std::sqrt(1e-15);
				r[i] = resid[i] / 1e-15;
			}
			else if (std::abs(me) < 1e-15 || v < 1e-30) {
				sw[i] = 0;
				r[i] = 0;
			}
			else {
				sw[i] = std::abs(me) / std::sqrt(v);
				r[i] = resid[i] / me;
			}
		}

		const ScaledLs ls = scaled_least_squares(Xm, &sw, r, false);
		const Eigen::VectorXd &d_beta = ls.solution;
		if (!d_beta.allFinite())
		{
			stop_reason = "the weighted least-squares step could not be computed";
			converged = false;
			break;
		}

		// Size of the step against the scale of each coefficient.
		double step_crit = 0;
		for (intptr_t j = 0; j < m; j++)
		{
			if (!std::isfinite(ls.sd[j])) continue;   // outside the numerical rank: no step
			step_crit = std::max(step_crit, std::abs(d_beta[j]) / (std::abs(beta[j] + d_beta[j]) + ls.sd[j]));
		}

		// ── Step-halving line search ────────────────────────────
		double alpha = 1.0;
		int halvings = 0;
		bool accepted = false;
		Eigen::VectorXd beta_try;
		double nll_try = 0;
		for (; halvings <= MAX_HALVINGS; halvings++)
		{
			beta_try = beta + alpha * d_beta;
			nll_try = nll_at(beta_try);
			constexpr double LS_TOL_ABS = 1e-3;
			constexpr double LS_TOL_REL = 1e-6;
			double ls_slack = std::max(LS_TOL_ABS,
			                            LS_TOL_REL * std::abs(nll_curr));
			if (std::isfinite(nll_try) && (nll_try - nll_curr) < ls_slack)
			{
				accepted = true;
				break;
			}
			alpha *= 0.5;
		}

		if (!accepted) {
			// 10 halvings exhausted — solver stuck. β stays at
			// the last accepted iterate.
			stop_reason = "step halving could not find a step that does not increase the deviance";
			converged = false;
			break;
		}

		beta = beta_try;
		nll_curr = nll_try;
		const double dev_new = deviance_at(beta);
		const double dev_crit = std::abs(dev_new - dev_curr) / (std::abs(dev_new) + 0.1);
		dev_curr = dev_new;

		if (diag_irls_on) {
			std::fprintf(stderr,
			    "[irls_diag] iter=%d alpha=%.6g halvings=%d "
			    "deviance=%.12g dev_crit=%.3g step_crit=%.3g rank=%ld\n",
			    iter, alpha, halvings, dev_curr, dev_crit, step_crit, (long) ls.rank);
		}

		const bool at_floor = step_crit < STEP_FLOOR_TOL && step_crit > 0.5 * prev_step_crit;
		prev_step_crit = halvings == 0 ? step_crit : std::numeric_limits<double>::infinity();
		if (halvings == 0 && dev_crit < DEV_TOL && (step_crit < STEP_TOL || at_floor)) {
			converged = true;
			break;
		}
	}

	model.niter = niter;
	model.converged = converged;

	// ── Coefficients ──
	model.beta = Array<double>(m, 0.0);
	std::copy(beta.data(), beta.data() + m, model.beta.data());

	// ── Variance-covariance matrix ──
	// (XᵀŴX)⁻¹ at the final estimate, from the QR factor of √Ŵ X with scaled
	// columns (expected information; equal to the observed information for
	// these canonical links); with `robust`, the sandwich estimator.
	Eigen::MatrixXd cov;
	{
		Eigen::VectorXd eta = Xm * beta;
		if (has_off) eta += off_eig;
		Eigen::VectorXd mu = fam.linkinv(eta);
		Eigen::VectorXd sw(n), resid;
		if (fam.derivs_eta)
		{
			Eigen::VectorXd w;
			fam.derivs_eta(ym, eta, &resid, &w);
			for (intptr_t i = 0; i < n; i++)
				sw[i] = (std::isfinite(w[i]) && w[i] > 0) ? std::sqrt(w[i]) : 0.0;
		}
		else
		{
			Eigen::VectorXd mu_eta_v = fam.mu_eta(mu);
			Eigen::VectorXd V = fam.variance(mu);
			for (intptr_t i = 0; i < n; i++)
			{
				const double w = mu_eta_v[i] * mu_eta_v[i] / V[i];
				sw[i] = (std::isfinite(w) && w > 0) ? std::sqrt(w) : 0.0;
			}
			resid = ym - mu;
		}
		cov = scaled_least_squares(Xm, &sw, Eigen::VectorXd::Zero(n), true).cov;
		if (robust)
		{
			Eigen::VectorXd e2 = resid.array().square().matrix();
			Eigen::MatrixXd meat = Xm.transpose() * e2.asDiagonal() * Xm;
			cov = (cov * meat * cov).eval();
		}
	}
	store_vcov(model, cov);

	// ── Standard errors, Wald statistics (z), p-values ──
	auto bad = coefficient_tests(model, cov, std::numeric_limits<double>::infinity());

	// ── Fitted values, log-likelihood, information criteria ──
	model.compute_fitted(fam.linkinv);
	Eigen::Map<ColVector<double>> mu_eig(model.fitted.data(), n);
	{
		Eigen::VectorXd eta = Xm * beta;
		if (has_off) eta += off_eig;
		model.loglik = fam.loglik_at(ym, eta, mu_eig);
	}
	model.compute_information_criteria();
	model.df_residual = n - m;   // audit A2-F9 (was left at 0)

	// A fit that did not converge always says so, and why (audit A2-F7).
	if (!converged)
	{
		std::string why = stop_reason.empty() ? "the iteration limit was reached" : stop_reason;
		add_fit_warning(model, "the IRLS algorithm did not converge after " + std::to_string(niter)
		                       + " iterations (" + why + "): the estimates may not be the maximum-likelihood ones");
	}
	if (!bad.empty())
		add_fit_warning(model, "the standard errors of coefficients " + index_list(bad)
		                       + " could not be computed: the information matrix XᵀWX is numerically singular "
		                         "(weights that vanish, as with separated data)");

	return model;
}


// =====================================================================
// Separation, residual and null deviance (audit A2-F7, A2-F9)
// =====================================================================

std::vector<intptr_t> separated_coefficients(const Array<double> &y, const Array<double> &X,
                                             const Array<double> &fitted, const String &family,
                                             intptr_t *n_boundary)
{
	using namespace Eigen;
	std::vector<intptr_t> out;
	if (n_boundary) *n_boundary = 0;
	const intptr_t n = X.nrow(), p = X.ncol();
	if (n == 0 || p == 0 || y.size() != n || fitted.size() != n) return out;
	const bool binomial = family == "binomial";
	const bool counts = family == "poisson" || family == "negbin";
	if (!binomial && !counts) return out;

	double ybar = 0;
	for (intptr_t i = 0; i < n; i++) ybar += y[i];
	ybar /= double(n);
	const double tol = 1e-8;
	const double count_tol = tol * std::max(1.0, ybar);

	std::vector<intptr_t> keep;
	intptr_t nb = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		const double mu = fitted[i];
		bool boundary = false;
		if (binomial)
			boundary = (y[i] == 1 && 1.0 - mu < tol) || (y[i] == 0 && mu < tol);
		else
			boundary = y[i] == 0 && mu < count_tol;
		if (boundary) nb++;
		else keep.push_back(i);
	}
	if (n_boundary) *n_boundary = nb;
	if (nb == 0) return out;

	// Design of the rows off the boundary, columns scaled to unit length (zero
	// columns stay zero); its null space gives the directions along which the
	// likelihood can still increase.
	const intptr_t nk = (intptr_t) keep.size();
	if (nk == 0)
	{
		// Complete separation: no row constrains any coefficient.
		for (intptr_t j = 0; j < p; j++) out.push_back(j);
		return out;
	}
	MatrixXd B(nk, p);
	for (intptr_t a = 0; a < nk; a++)
		for (intptr_t j = 0; j < p; j++) B(a, j) = X(keep[(size_t) a], j);
	for (intptr_t j = 0; j < p; j++)
	{
		const double nj = B.col(j).norm();
		if (nj > 0 && std::isfinite(nj)) B.col(j) /= nj;
	}
	MatrixXd small = B;
	if (nk > p)
	{
		HouseholderQR<MatrixXd> qr(B);
		small = qr.matrixQR().topRows(p).triangularView<Upper>();
	}
	JacobiSVD<MatrixXd> svd(small, ComputeFullV);
	const VectorXd &sv = svd.singularValues();
	const double smax = sv.size() > 0 ? sv[0] : 0.0;
	std::vector<intptr_t> null_cols;
	for (intptr_t k = 0; k < p; k++)
		if (k >= sv.size() || !(sv[k] > 1e-7 * smax)) null_cols.push_back(k);
	for (intptr_t j = 0; j < p; j++)
	{
		double proj = 0;
		for (auto k : null_cols) proj += svd.matrixV()(j, k) * svd.matrixV()(j, k);
		if (proj > 1e-6) out.push_back(j);
	}
	return out;
}

double residual_deviance(const Array<double> &y, const Array<double> &fitted, const Family &fam)
{
	if (fam.name == "beta" || fam.name == "student" || !fam.deviance_residuals || y.size() != fitted.size())
		return std::numeric_limits<double>::quiet_NaN();
	Eigen::Map<const ColVector<double>> ym(y.data(), y.size());
	Eigen::Map<const ColVector<double>> mu(fitted.data(), fitted.size());
	return fam.deviance_residuals(ym, mu).squaredNorm();

}

double null_deviance(const Array<double> &y, const Array<double> &offset, const Family &fam, bool intercept)
{
	const double nan = std::numeric_limits<double>::quiet_NaN();
	if (fam.name == "beta" || fam.name == "student" || !fam.deviance_residuals) return nan;
	const intptr_t n = y.size();
	if (n == 0) return nan;
	const bool has_off = !offset.empty();
	Eigen::Map<const ColVector<double>> ym(y.data(), n);
	Eigen::VectorXd o = has_off ? Eigen::VectorXd(Eigen::Map<const ColVector<double>>(offset.data(), n))
	                            : Eigen::VectorXd::Zero(n);
	Eigen::VectorXd mu;
	if (!intercept)
	{
		mu = fam.linkinv(o);
	}
	else if (!has_off)
	{
		mu = Eigen::VectorXd::Constant(n, ym.mean());
	}
	else if (fam.name == "gaussian")
	{
		mu = o.array() + (ym - o).mean();
	}
	else
	{
		// Intercept-only model with an offset: Fisher scoring on the intercept a,
		// η = a + o, with step halving on the log-likelihood.
		Eigen::VectorXd mu0 = Eigen::VectorXd::Constant(n, ym.mean());
		if (fam.name == "binomial") mu0 = ((ym.array() + 0.5) / 2.0).matrix();
		else mu0 = (ym.array() + 0.1).matrix();
		double a = (fam.link(mu0) - o).mean();
		auto ll = [&](double aa) {
			Eigen::VectorXd e = (o.array() + aa).matrix();
			Eigen::VectorXd m = fam.linkinv(e);
			double v = fam.loglik_at(ym, e, m);
			return std::isfinite(v) ? v : -std::numeric_limits<double>::infinity();
		};
		double ll_curr = ll(a);
		for (int it = 0; it < 100; it++)
		{
			Eigen::VectorXd m = fam.linkinv((o.array() + a).matrix());
			Eigen::VectorXd me = fam.mu_eta(m), V = fam.variance(m);
			double score = 0, info = 0;
			for (intptr_t i = 0; i < n; i++)
			{
				if (!(V[i] > 0)) continue;
				score += (ym[i] - m[i]) * me[i] / V[i];
				info += me[i] * me[i] / V[i];
			}
			if (!(info > 0) || !std::isfinite(score)) break;
			double step = score / info, t = 1.0, a_new = a, ll_new = ll_curr;
			for (int h = 0; h < 30; h++, t *= 0.5)
			{
				a_new = a + t * step;
				ll_new = ll(a_new);
				if (ll_new >= ll_curr - 1e-12 * std::abs(ll_curr)) break;
			}
			const bool done = std::abs(a_new - a) < 1e-12 * (1.0 + std::abs(a));
			a = a_new;
			ll_curr = ll_new;
			if (done) break;
		}
		mu = fam.linkinv((o.array() + a).matrix());
		if (fam.loglik_eta) return -2.0 * fam.loglik_eta(ym, (o.array() + a).matrix());
	}
	return fam.deviance_residuals(ym, mu).squaredNorm();
}

// =====================================================================
// Convenience wrappers
// =====================================================================

Model logit(const Array<double> &y, const Array<double> &X, int max_iter, const Array<double> &offset)
{
	for (auto value : y)
	{
		if (value != 0 && value != 1) {
			throw error("Response array can only contain the values 0 and 1");
		}
	}

	return glm(y, X, Family::binomial(), false, max_iter, offset);
}


Model poisson(const Array<double> &y, const Array<double> &X, bool robust, int max_iter,
              const Array<double> &offset)
{
	return glm(y, X, Family::poisson(), robust, max_iter, offset);
}


// =====================================================================
// Penalized linear model (Gaussian GAM) with GCV
// =====================================================================
//
// Generalized additive models (penalized_lm, penalized_glm and their helpers, to the end of this file). These
// methods reimplement parts of the R package mgcv, version 1.9-3 (Copyright (C) Simon N. Wood; GNU GPL version 2 or
// later; https://CRAN.R-project.org/package=mgcv), with Wood's publications, mgcv's documentation and its source code
// as the reference: smoothing-parameter selection by GCV/UBRE and by (Laplace) REML as gam(method = "GCV.Cp" /
// "REML") (Wood 2011), a P-IRLS with step halving as in gam.fit3 (own weights, convergence rule and thresholds), the
// expected-weight covariance and EDF of the extended families (nb, betar, scat), the AR(1) residuals of bam()
// (bam.fit, AR.resid), and the tests of summary.gam. Four routines are taken from mgcv's source (see the header):
// wood_test_stat is translated from testStat (Wood 2013a), statement by statement; random_effect_test is adapted
// from reTest with recov (Wood 2013b): the reTest part translated, recov's linear algebra redone with a Schur
// complement; smooth_term_tests is adapted from the loop of summary.gam; the AR(1) transform of penalized_lm is
// adapted from bam.fit. psum_chisq evaluates the same probability as psum.chisq by another method (Imhof). See
// docs/about/adapted-code.rst.

// Search range for log10(λ), shared by the GAM engines. With penalties
// scaled as in mgcv (scale.penalty) the optimum grows roughly with n, and
// smooths at their linear limit have very large optima (mgcv reports
// log10(sp) > 10 for some), hence the asymmetric range. The upper bound also
// stops the searches from drifting on rounding noise: as λ → ∞ the criteria
// flatten out, and under REML log|X'WX + S_λ| − log|S_λ|₊ only cancels to
// within rounding error, while (X'WX + S_λ) becomes too ill-conditioned for
// an accurate EDF. At 10¹² a smooth is already a straight line (EDF = null
// space dimension to 4 decimals on every model in the test suite).
static constexpr double LOG_LAMBDA_MIN = -5.0;
static constexpr double LOG_LAMBDA_MAX = 12.0;

// Nelder–Mead minimization of f from x0 (with f(x0) = f0), initial simplex
// step `step` along each axis. Stops when the simplex is smaller than
// x_tol and its values agree to f_rtol, or after max_iter iterations.
// Used to polish the smoothing-parameter searches: the coordinate searches
// stop at a 0.05 resolution in log10(λ), and their coordinates can be
// strongly correlated. f is expected to record its best point itself.
static void nelder_mead(const std::function<double(const Eigen::VectorXd &)> &f,
                        const Eigen::VectorXd &x0, double f0, double step,
                        double x_tol = 1e-3, double f_rtol = 1e-9, int max_iter = 300)
{
	using Eigen::VectorXd;
	const intptr_t d = x0.size();
	if (d == 0) return;
	std::vector<VectorXd> simplex(d + 1, x0);
	std::vector<double> fv(d + 1);
	fv[0] = f0;
	for (intptr_t j = 0; j < d; j++)
	{
		simplex[j + 1][j] += step;
		fv[j + 1] = f(simplex[j + 1]);
	}
	for (int it = 0; it < max_iter; it++)
	{
		std::vector<intptr_t> order(d + 1);
		std::iota(order.begin(), order.end(), 0);
		std::sort(order.begin(), order.end(), [&](intptr_t a, intptr_t b) { return fv[a] < fv[b]; });
		std::vector<VectorXd> sx;
		std::vector<double> sf;
		for (auto o : order) { sx.push_back(simplex[o]); sf.push_back(fv[o]); }
		simplex = std::move(sx);
		fv = std::move(sf);

		double size = 0;
		for (intptr_t j = 1; j <= d; j++) size = std::max(size, (simplex[j] - simplex[0]).cwiseAbs().maxCoeff());
		if (size < x_tol && std::abs(fv[d] - fv[0]) <= f_rtol * (1.0 + std::abs(fv[0]))) break;

		VectorXd centroid = VectorXd::Zero(d);
		for (intptr_t j = 0; j < d; j++) centroid += simplex[j];
		centroid /= (double) d;
		VectorXd xr = centroid + (centroid - simplex[d]);
		double fr = f(xr);
		if (fr < fv[0])
		{
			VectorXd xe = centroid + 2.0 * (centroid - simplex[d]);
			double fe = f(xe);
			if (fe < fr) { simplex[d] = xe; fv[d] = fe; } else { simplex[d] = xr; fv[d] = fr; }
		}
		else if (fr < fv[d - 1])
		{
			simplex[d] = xr; fv[d] = fr;
		}
		else
		{
			VectorXd xc = centroid + 0.5 * (simplex[d] - centroid);
			double fc = f(xc);
			if (fc < fv[d]) { simplex[d] = xc; fv[d] = fc; }
			else
			{
				for (intptr_t j = 1; j <= d; j++)
				{
					simplex[j] = simplex[0] + 0.5 * (simplex[j] - simplex[0]);
					fv[j] = f(simplex[j]);
				}
			}
		}
	}
}

// The smoothing penalties of a GAM, flattened over the smooth ranges.
//
// Penalty m acts on the columns of one smooth range and has its own
// smoothing parameter λ_m: log10(λ_m) is ll[m], ordered by range, then by
// the range's own order of penalties. Penalties of different ranges do not
// overlap, so S_λ = Σ_m λ_m S_m is block diagonal over the ranges and
//   log|S_λ|₊ = Σ_r log|S_λ,r|₊,
// which the REML criterion needs at every candidate λ.
//
// For a range with a single penalty (every one-dimensional smooth),
//   log|λ S|₊ = rank(S) log λ + log|S|₊,
// with the rank and log|S|₊ computed once, which avoids an
// eigendecomposition per evaluation. A range with several penalties (a
// tensor product smooth) has no such shortcut: its block Σ_m λ_m S_m is
// formed at each evaluation and its log determinant taken on the range
// space of Σ_m S_m. That space does not depend on λ: the penalties are
// positive semi-definite, so the null space of any positive combination is
// the intersection of their null spaces. Projecting on it once fixes the
// rank, so no eigenvalue threshold is needed at evaluation time.
//
// The λ_m of one block can differ by many orders of magnitude (one margin
// of a te() or ti() close to its null space, λ ~ 1e12, another wiggly).
// Summing λ_m S_m and taking eigenvalues then loses the small ones to
// rounding in the large ones, and the REML search exploits the error. So
// the determinant is computed as in Wood (2011, JRSS-B 73(1), Appendix B):
// see stable_log_det.

// log|Σ_m λ_m S_m| for symmetric positive semi-definite S_m (q × q) whose
// sum is positive definite, robust to λ_m of very different magnitudes
// (Wood 2011, JRSS-B 73(1), Appendix B). Repeatedly: split the terms into
// dominant ones (λ_m ‖S_m‖ within a factor 1e-7 of the largest) and the
// rest; on the range space of the dominant terms, take the log determinant
// of the whole sum (well conditioned there, the rest being relatively
// tiny); then continue on their null space with the remaining terms only,
// which the dominant ones do not touch. The terms dropped by the split
// (the Schur complement correction) are of relative order 1e-7 at most.
static double stable_log_det(std::vector<Eigen::MatrixXd> S, std::vector<double> lam)
{
	using namespace Eigen;
	const double dominance = 1e-7, rank_tol = 1e-10;
	double total = 0;
	while (!S.empty() && S[0].rows() > 0)
	{
		intptr_t q = S[0].rows();
		std::vector<double> norm(S.size()), omega(S.size());
		double omega_max = 0;
		for (size_t k = 0; k < S.size(); k++)
		{
			norm[k] = S[k].norm();
			omega[k] = lam[k] * norm[k];
			omega_max = std::max(omega_max, omega[k]);
		}
		if (!(omega_max > 0)) return -std::numeric_limits<double>::infinity();
		std::vector<size_t> dom, rest;
		for (size_t k = 0; k < S.size(); k++) (omega[k] >= dominance * omega_max ? dom : rest).push_back(k);

		MatrixXd A = MatrixXd::Zero(q, q);
		for (size_t k = 0; k < S.size(); k++) A += lam[k] * S[k];
		if (rest.empty())
		{
			SelfAdjointEigenSolver<MatrixXd> es(A, EigenvaluesOnly);
			for (intptr_t i = 0; i < q; i++)
			{
				if (!(es.eigenvalues()[i] > 0)) return -std::numeric_limits<double>::infinity();
				total += std::log(es.eigenvalues()[i]);
			}
			return total;
		}

		// Range space of the dominant terms, from their scale-free sum.
		MatrixXd D = MatrixXd::Zero(q, q);
		for (auto k : dom) if (norm[k] > 0) D += S[k] / norm[k];
		SelfAdjointEigenSolver<MatrixXd> ed(D);
		auto ev = ed.eigenvalues();
		double tol = std::max(ev.maxCoeff(), 0.0) * rank_tol;
		std::vector<intptr_t> rng, nul;
		for (intptr_t i = 0; i < q; i++) (ev[i] > tol ? rng : nul).push_back(i);
		MatrixXd Ur(q, rng.size()), Un(q, nul.size());
		for (size_t j = 0; j < rng.size(); j++) Ur.col(j) = ed.eigenvectors().col(rng[j]);
		for (size_t j = 0; j < nul.size(); j++) Un.col(j) = ed.eigenvectors().col(nul[j]);

		MatrixXd Ar = Ur.transpose() * A * Ur;
		Ar = 0.5 * (Ar + Ar.transpose()).eval();
		SelfAdjointEigenSolver<MatrixXd> er(Ar, EigenvaluesOnly);
		for (intptr_t i = 0; i < er.eigenvalues().size(); i++)
		{
			if (!(er.eigenvalues()[i] > 0)) return -std::numeric_limits<double>::infinity();
			total += std::log(er.eigenvalues()[i]);
		}
		if (nul.empty()) return total;

		std::vector<MatrixXd> S_next;
		std::vector<double> lam_next;
		for (auto k : rest)
		{
			MatrixXd Sn = Un.transpose() * S[k] * Un;
			S_next.push_back(0.5 * (Sn + Sn.transpose()));
			lam_next.push_back(lam[k]);
		}
		S = std::move(S_next);
		lam = std::move(lam_next);
	}
	// Null space left with no penalty: the sum was not positive definite.
	return S.empty() ? -std::numeric_limits<double>::infinity() : total;
}

struct PenaltySet
{
	struct Penalty
	{
		intptr_t col_start = 0, col_count = 0;
		Eigen::MatrixXd S;    // col_count × col_count
		Eigen::MatrixXd Sr;   // U' S U on the block's range space (several penalties only)
		Eigen::MatrixXd E;    // rank(S) × col_count square root: E'E = S
		Eigen::VectorXd d;    // diagonal of S, when every penalty of the block is diagonal
	};
	struct Block
	{
		intptr_t first = 0, count = 0; // its penalties: [first, first + count)
		intptr_t rank = 0;
		double logdet = 0;    // log|S|₊ (single penalty only)
		// Every penalty of the block is diagonal (a random smooth s(x, g,
		// bs=fs)): Σ_m λ_m S_m is diagonal and its log pseudo-determinant is
		// the sum of the logs of its positive entries, with no
		// eigendecomposition at each evaluation.
		bool diagonal = false;
	};
	std::vector<Penalty> penalties;
	std::vector<Block> blocks;
	intptr_t rank = 0;        // rank of S_λ (the same for any positive λ)

	intptr_t size() const { return (intptr_t) penalties.size(); }

	// S_λ (p × p) for log10(λ) values ll.
	Eigen::MatrixXd build(const std::vector<double> &ll, intptr_t p) const
	{
		Eigen::MatrixXd Sl = Eigen::MatrixXd::Zero(p, p);
		for (size_t m = 0; m < penalties.size(); m++)
		{
			auto &pm = penalties[m];
			Sl.block(pm.col_start, pm.col_start, pm.col_count, pm.col_count) += std::pow(10.0, ll[m]) * pm.S;
		}
		return Sl;
	}

	// β'S_λβ = Σ_m λ_m ‖E_m β_m‖², from the square roots. Not as β'(S_λβ):
	// for a smooth close to its null space (λ near 1e12, β nearly in the
	// null space) that quadratic form is rounding error of order
	// 1e-16 λ ‖S‖ ‖β‖², tens of log-likelihood units for a response in
	// the thousands, and of either sign; a sum of squares has no such
	// cancellation.
	double quad(const std::vector<double> &ll, const Eigen::VectorXd &beta) const
	{
		double v = 0;
		for (size_t m = 0; m < penalties.size(); m++)
		{
			auto &pm = penalties[m];
			v += std::pow(10.0, ll[m]) * (pm.E * beta.segment(pm.col_start, pm.col_count)).squaredNorm();
		}
		return v;
	}

	// log|S_λ|₊ for log10(λ) values ll.
	double log_pdet(const std::vector<double> &ll) const
	{
		double v = 0;
		for (auto &b : blocks)
		{
			if (b.count == 1)
			{
				v += (double) b.rank * ll[b.first] * M_LN10 + b.logdet;
				continue;
			}
			if (b.rank == 0) continue;
			if (b.diagonal)
			{
				const intptr_t q = penalties[b.first].col_count;
				for (intptr_t i = 0; i < q; i++)
				{
					double sum = 0, ref = 0;
					for (intptr_t m = b.first; m < b.first + b.count; m++)
					{
						sum += std::pow(10.0, ll[m]) * penalties[m].d[i];
						ref += penalties[m].d[i];
					}
					if (ref > 0)
					{
						if (!(sum > 0)) return -std::numeric_limits<double>::infinity();
						v += std::log(sum);
					}
				}
				continue;
			}
			std::vector<Eigen::MatrixXd> Sr;
			std::vector<double> lam;
			for (intptr_t m = b.first; m < b.first + b.count; m++)
			{
				Sr.push_back(penalties[m].Sr);
				lam.push_back(std::pow(10.0, ll[m]));
			}
			double ld = stable_log_det(std::move(Sr), std::move(lam));
			if (!std::isfinite(ld)) return -std::numeric_limits<double>::infinity();
			v += ld;
		}
		return v;
	}
};

static PenaltySet make_penalty_set(const std::vector<SmoothColumnRange> &smooth_ranges, intptr_t p)
{
	using namespace Eigen;
	PenaltySet ps;
	for (auto &sr : smooth_ranges)
	{
		if (sr.col_start < 0 || sr.col_count < 0 || sr.col_start + sr.col_count > p)
			throw error("Smooth term columns [%, %) out of range for a design matrix with % columns",
			            sr.col_start, sr.col_start + sr.col_count, p);
		PenaltySet::Block b;
		b.first = ps.size();
		b.count = (intptr_t) sr.penalties.size();
		MatrixXd S_sum = MatrixXd::Zero(sr.col_count, sr.col_count);
		for (auto &S : sr.penalties)
		{
			if (S.nrow() != sr.col_count || S.ncol() != sr.col_count)
				throw error("Penalty matrix of smooth term '%' is % × %, expected % × %",
				            sr.variable, S.nrow(), S.ncol(), sr.col_count, sr.col_count);
			PenaltySet::Penalty pm;
			pm.col_start = sr.col_start;
			pm.col_count = sr.col_count;
			pm.S = Map<const MatrixXd>(S.data(), sr.col_count, sr.col_count);
			S_sum += pm.S;
			if ((pm.S - MatrixXd(pm.S.diagonal().asDiagonal())).cwiseAbs().maxCoeff() == 0.0
			    && pm.S.diagonal().minCoeff() >= 0.0)
			{
				// A diagonal penalty (random smooths): E has one row √s_ii e_i'
				// per positive entry.
				std::vector<intptr_t> pos;
				for (intptr_t i = 0; i < sr.col_count; i++) if (pm.S(i, i) > 0) pos.push_back(i);
				pm.E = MatrixXd::Zero((intptr_t) pos.size(), sr.col_count);
				for (size_t j = 0; j < pos.size(); j++) pm.E((intptr_t) j, pos[j]) = std::sqrt(pm.S(pos[j], pos[j]));
			}
			else
			{
				// Square root E (E'E = S) from the positive eigenvalues.
				SelfAdjointEigenSolver<MatrixXd> ep(0.5 * (pm.S + pm.S.transpose()));
				auto ev = ep.eigenvalues();
				double tol = (ev.size() > 0) ? std::max(ev.maxCoeff(), 0.0) * 1e-10 : 0.0;
				std::vector<intptr_t> pos;
				for (intptr_t i = 0; i < ev.size(); i++) if (ev[i] > tol) pos.push_back(i);
				pm.E.resize((intptr_t) pos.size(), sr.col_count);
				for (size_t j = 0; j < pos.size(); j++)
					pm.E.row((intptr_t) j) = std::sqrt(ev[pos[j]]) * ep.eigenvectors().col(pos[j]).transpose();
			}
			ps.penalties.push_back(std::move(pm));
		}

		// Several penalties that are all diagonal (a random smooth): the rank is
		// the number of positive entries of their sum, and log|S_λ|₊ is
		// computed from the diagonals at each λ (PenaltySet::log_pdet).
		if (b.count > 1)
		{
			b.diagonal = true;
			for (intptr_t m = b.first; m < b.first + b.count && b.diagonal; m++)
			{
				auto &S = ps.penalties[m].S;
				b.diagonal = (S - MatrixXd(S.diagonal().asDiagonal())).cwiseAbs().maxCoeff() == 0.0
				             && S.diagonal().minCoeff() >= 0.0;
			}
			if (b.diagonal)
			{
				for (intptr_t m = b.first; m < b.first + b.count; m++)
					ps.penalties[m].d = ps.penalties[m].S.diagonal();
				b.rank = 0;
				for (intptr_t i = 0; i < sr.col_count; i++) if (S_sum(i, i) > 0) b.rank++;
				ps.rank += b.rank;
				ps.blocks.push_back(b);
				continue;
			}
		}

		// Rank (and, for a single penalty, log|S|₊) at λ = 1.
		SelfAdjointEigenSolver<MatrixXd> es(S_sum, b.count == 1 ? EigenvaluesOnly : ComputeEigenvectors);
		auto ev = es.eigenvalues();
		double tol = (ev.size() > 0) ? std::max(ev.maxCoeff(), 0.0) * 1e-10 : 0.0;
		std::vector<intptr_t> pos;
		for (intptr_t i = 0; i < ev.size(); i++)
		{
			if (ev[i] > tol)
			{
				pos.push_back(i);
				b.logdet += std::log(ev[i]);
			}
		}
		b.rank = (intptr_t) pos.size();
		if (b.count > 1)
		{
			b.logdet = 0;   // not used: computed at each λ
			MatrixXd U(sr.col_count, b.rank);
			for (intptr_t j = 0; j < b.rank; j++) U.col(j) = es.eigenvectors().col(pos[j]);
			for (intptr_t m = b.first; m < b.first + b.count; m++)
			{
				auto &pm = ps.penalties[m];
				pm.Sr = U.transpose() * pm.S * U;
				pm.Sr = 0.5 * (pm.Sr + pm.Sr.transpose()).eval();
			}
		}
		ps.rank += b.rank;
		ps.blocks.push_back(b);
	}
	return ps;
}

// ── Stable penalized least squares (mgcv-style QR) ─────────────────
//
// The penalized least-squares problems of GAM fitting,
//   min_β ‖√w ∘ (z − Xβ)‖² + β'S_λβ,
// are solved through QR factorisations rather than the normal equations
// (X'WX + S_λ)β = X'Wz, as mgcv does. With a λ near 1e12 (a smooth close to
// its penalty null space) X'WX + S_λ has a condition number near 1e12, and
// forming and solving it loses about six digits; the smoothing-parameter
// search then settles in rounding noise. Instead, √W X = Q R once, and
//   [R; √λ_1 E_1; √λ_2 E_2; ...] = Q̃ R̃,   E_m'E_m = S_m,
// so that R̃'R̃ = X'WX + S_λ without forming the sum (each penalty keeps its
// own square root, however large or small its λ). Then
//   β̂ = R̃⁻¹ (Q̃'[f; 0])_{1..p},  f = (Q'√w ∘ z)_{1..p},
//   log|X'WX + S_λ| = 2 Σ log|R̃_ii|,
//   (X'WX + S_λ)⁻¹ = R̃⁻¹R̃⁻ᵀ,  tr((X'WX + S_λ)⁻¹ X'WX) = ‖R R̃⁻¹‖²_F,
//   ‖√w ∘ (z − Xβ̂)‖² + β̂'S_λβ̂ = r0 + ‖(Q̃'[f; 0])_{p+1..}‖²,
// where r0 = ‖√w ∘ z‖² − ‖f‖² is the part of the response outside the
// column space of √W X.

// QR of √W X (sw = √w, or empty for unit weights): R (min(n, p) × p, upper
// triangular), and for a response z, f = (Q' sw ∘ z)_{1..min(n,p)} and r0.
static void weighted_qr(const Eigen::Ref<const Eigen::MatrixXd> &X, const Eigen::VectorXd &sw, const Eigen::VectorXd *z,
                        Eigen::MatrixXd &R, Eigen::VectorXd *f = nullptr, double *r0 = nullptr)
{
	using namespace Eigen;
	const intptr_t n = X.rows(), p = X.cols(), m0 = std::min(n, p);
	HouseholderQR<MatrixXd> qr(sw.size() > 0 ? MatrixXd(sw.asDiagonal() * X) : MatrixXd(X));
	R = qr.matrixQR().topRows(m0).triangularView<Upper>();
	if (z && f)
	{
		VectorXd qtz = qr.householderQ().adjoint() * (sw.size() > 0 ? VectorXd(sw.cwiseProduct(*z)) : *z);
		*f = qtz.head(m0);
		if (r0) *r0 = qtz.tail(n - m0).squaredNorm();
	}
}

// The same for unit weights and a tall X (n > p), by blocks of rows: the R
// of [R_prev; X_block] for successive blocks of 4p rows (at least 1024) is
// the R of X (up to signs of its rows, which change neither R'R, f'f nor
// any quantity derived from them), and f and r0 are carried along. Only a
// block is copied at a time, not the whole n × p matrix, at the price of
// about 15 % more operations. For large designs (penalized_lm).
static void blocked_qr(const Eigen::Ref<const Eigen::MatrixXd> &X, const Eigen::VectorXd &z, Eigen::MatrixXd &R,
                       Eigen::VectorXd &f, double &r0)
{
	using namespace Eigen;
	const intptr_t n = X.rows(), p = X.cols();
	const intptr_t block = std::max<intptr_t>(4 * p, 1024);
	R.resize(0, p);
	f.resize(0);
	r0 = 0;
	for (intptr_t i0 = 0; i0 < n; i0 += block)
	{
		const intptr_t c = std::min(block, n - i0), m = R.rows();
		MatrixXd M(m + c, p);
		VectorXd rhs(m + c);
		M.topRows(m) = R;
		M.bottomRows(c) = X.middleRows(i0, c);
		rhs.head(m) = f;
		rhs.tail(c) = z.segment(i0, c);
		HouseholderQR<MatrixXd> qr(M);
		const intptr_t k = std::min(m + c, p);
		VectorXd t = qr.householderQ().adjoint() * rhs;
		R = qr.matrixQR().topRows(k).triangularView<Upper>();
		f = t.head(k);
		r0 += t.tail(m + c - k).squaredNorm();
	}
}

struct PriorRows;

// QR of [R; √λ_1 E_1; ...] for log10(λ) values ll; with f, also
// t = Q̃'[f; 0] (else t is left empty). Returns false if there are fewer
// rows than coefficients (no factorisation is then made).
//
// With `prior` (Bayesian fits), the Gaussian priors of the parametric
// coefficients are appended as one more row each, prior_scale · e_j / s_j
// with response prior_scale · μ_j / s_j, so that R̃'R̃ also carries the prior
// precision and the solution is the posterior mode. prior_scale is the
// residual standard deviation for the Gaussian family, whose least-squares
// problem is in units of σ² (the prior is not), and 1 otherwise.
static bool stacked_qr(const Eigen::MatrixXd &R, const PenaltySet &pen, const std::vector<double> &ll,
                       Eigen::HouseholderQR<Eigen::MatrixXd> &qr, const Eigen::VectorXd *f = nullptr,
                       Eigen::VectorXd *t = nullptr, const PriorRows *prior = nullptr, double prior_scale = 1.0);

// 2 Σ log|R̃_ii| = log|X'WX + S_λ| from a stacked_qr factor, or +∞ if a
// diagonal entry is zero (singular).
static double stacked_log_det(const Eigen::HouseholderQR<Eigen::MatrixXd> &qr, intptr_t p)
{
	double v = 0;
	for (intptr_t i = 0; i < p; i++)
	{
		double d = std::abs(qr.matrixQR()(i, i));
		if (!(d > 0)) return std::numeric_limits<double>::infinity();
		v += 2.0 * std::log(d);
	}
	return v;
}


// Log-determinant of a symmetric positive definite matrix, or +∞ if the
// Cholesky factorization fails (not positive definite).
static double log_det_spd(const Eigen::MatrixXd &M)
{
	Eigen::LLT<Eigen::MatrixXd> llt(M);
	if (llt.info() != Eigen::Success) return std::numeric_limits<double>::infinity();
	return 2.0 * llt.matrixL().toDenseMatrix().diagonal().array().log().sum();
}

// ── ML selection of smoothing parameters (mgcv's method = "ML") ─────
//
// The REML criterion integrates every coefficient out, the unpenalized ones
// under a flat prior; the ML criterion (Wood 2011, §2.1 and §4) integrates
// out only the penalized ones and treats the M_p unpenalized coefficients
// (the parametric terms and the null spaces of the penalties) as fixed
// parameters, maximised over. Its Laplace approximation has the Hessian of
// the penalized part, U_r'HU_r (U_r: an orthonormal basis of the range
// space of S_λ, H = X'WX + S_λ), in place of H, and no M_p/2 log(2πφ)
// term, so that for the Gaussian family
//   V_ML = D/(2φ) + n/2 log(2πφ) + ½ log|U_r'HU_r| − ½ log|S_λ|₊,
// minimised at φ̂ = D/n (mgcv's reml.scale under ML), and for families of
// known scale V_ML = −ℓ + ½ β̂'S_λβ̂ + ½ log|U_r'HU_r| − ½ log|S_λ|₊.
// This is mgcv's ML score (m$gcv.ubre of gam(..., method = "ML"); the
// formula of gam.fit3 with remlInd = 0), checked against mgcv 1.9-3; the
// code is Phonometrica's own. With T₀ an orthonormal basis of the null
// space ([U_r T₀] orthogonal),
//   log|U_r'HU_r| = log|H| + log|T₀'H⁻¹T₀|
// (the block of H⁻¹ on the null space is the inverse of the Schur
// complement of U_r'HU_r), which costs a triangular solve with the factor
// of H that the REML criterion already has, and its derivatives are those
// of log|H| with H⁻¹ replaced by
//   P = H⁻¹ − H⁻¹T₀(T₀'H⁻¹T₀)⁻¹T₀'H⁻¹ = U_r(U_r'HU_r)⁻¹U_r'.
//
// The null space of S_λ (the same for any positive λ): the columns outside
// the smooths, and in each smooth the directions its penalties leave free,
// with the rank tolerances of make_penalty_set, so that its dimension is
// p − pen.rank.
static Eigen::MatrixXd null_space_basis(const PenaltySet &pen, intptr_t p)
{
	using namespace Eigen;
	std::vector<VectorXd> cols;
	std::vector<char> covered((size_t) p, 0);
	for (auto &b : pen.blocks)
	{
		if (b.count == 0) continue;
		const auto &p0 = pen.penalties[(size_t) b.first];
		const intptr_t cs = p0.col_start, cc = p0.col_count;
		for (intptr_t c = 0; c < cc; c++) covered[(size_t) (cs + c)] = 1;
		MatrixXd S_sum = MatrixXd::Zero(cc, cc);
		for (intptr_t m = b.first; m < b.first + b.count; m++) S_sum += pen.penalties[(size_t) m].S;
		if (b.diagonal)
		{
			for (intptr_t c = 0; c < cc; c++)
				if (!(S_sum(c, c) > 0))
				{
					VectorXd v = VectorXd::Zero(p);
					v[cs + c] = 1.0;
					cols.push_back(std::move(v));
				}
			continue;
		}
		SelfAdjointEigenSolver<MatrixXd> es(0.5 * (S_sum + S_sum.transpose()));
		auto ev = es.eigenvalues();
		const double tol = (ev.size() > 0) ? std::max(ev.maxCoeff(), 0.0) * 1e-10 : 0.0;
		for (intptr_t i = 0; i < ev.size(); i++)
		{
			if (ev[i] > tol) continue;
			VectorXd v = VectorXd::Zero(p);
			v.segment(cs, cc) = es.eigenvectors().col(i);
			cols.push_back(std::move(v));
		}
	}
	for (intptr_t j = 0; j < p; j++)
	{
		if (covered[(size_t) j]) continue;
		VectorXd v = VectorXd::Zero(p);
		v[j] = 1.0;
		cols.push_back(std::move(v));
	}
	MatrixXd T0(p, (intptr_t) cols.size());
	for (size_t j = 0; j < cols.size(); j++) T0.col((intptr_t) j) = cols[j];
	if (T0.cols() != p - pen.rank)
		throw error("Internal error: the null space of the penalties has dimension % rather than %", T0.cols(), p - pen.rank);
	return T0;
}

// log|T₀'H⁻¹T₀| for H = R̃'R̃ (R̃ upper triangular, p × p), or +∞ if it is
// not positive. With Y = R̃⁻ᵀT₀ = Q_Y R_Y (thin QR), T₀'H⁻¹T₀ = R_Y'R_Y; if Z
// is given, it receives H⁻¹T₀R_Y⁻¹ = R̃⁻¹Q_Y (p × M_p), so that ZZ' is the
// term of P above: H⁻¹T₀(T₀'H⁻¹T₀)⁻¹T₀'H⁻¹.
static double ml_null_log_det(const Eigen::Ref<const Eigen::MatrixXd> &Rt, const Eigen::MatrixXd &T0,
                              Eigen::MatrixXd *Z = nullptr)
{
	using namespace Eigen;
	if (T0.cols() == 0)
	{
		if (Z) Z->resize(Rt.cols(), 0);
		return 0.0;
	}
	MatrixXd Y = Rt.triangularView<Upper>().transpose().solve(T0);
	HouseholderQR<MatrixXd> qy(Y);
	double v = 0;
	for (intptr_t i = 0; i < T0.cols(); i++)
	{
		const double d = std::abs(qy.matrixQR()(i, i));
		if (!(d > 0) || !std::isfinite(d)) return std::numeric_limits<double>::infinity();
		v += 2.0 * std::log(d);
	}
	if (Z)
	{
		MatrixXd Q = qy.householderQ() * MatrixXd::Identity(Y.rows(), T0.cols());
		*Z = Rt.triangularView<Upper>().solve(Q);
	}
	return v;
}


// ── Smooth-term significance tests (mgcv's summary.gam) ──────────────
//
// Spline smooths use Wood (2013a, Biometrika 100(1):221–228), as mgcv's
// testStat(): a pseudo-inverse of the smooth's covariance whose rank
// follows the EDF, with the fractional part of the rank handled by a
// rank-2 block, and p-values from the matching weighted sum of χ²
// (or its ratio with a χ²/df for an estimated scale). Random-effect smooths
// (bs = "re", no unpenalized null space) use the random-effect test of
// Wood (2013b, Biometrika 100(4):1005–1010), as mgcv's reTest().

// Upper tail P(Σ_j λ_j χ²_{h_j} > q) of a weighted sum of independent
// central χ² variables, by numerical inversion of the characteristic
// function (Imhof 1961):
//   P = ½ + (1/π) ∫₀^∞ sin θ(u) / (u ρ(u)) du
//   θ(u) = ½ Σ h_j atan(λ_j u) − ½ q u,   ρ(u) = Π (1 + λ_j² u²)^{h_j/4}.
// mgcv's psum.chisq() evaluates the same probability by Davies' (1980)
// algorithm with absolute accuracy 2e-5; this agrees with it to that
// accuracy and is accurate to about 1e-11 itself (absolute error at most
// 7.8e-12 over 3,450 test cases, fix batch 15; tighter quadrature tolerances
// do not converge in reasonable time, the error being set by the cancellation
// in ½ + integral/π).
static double psum_chisq(double q, const std::vector<double> &lambda_in, const std::vector<double> &df_in)
{
	namespace bq = boost::math::quadrature;
	std::vector<double> lb, h;
	double lmax = 0;
	for (size_t j = 0; j < lambda_in.size(); j++)
	{
		if (lambda_in[j] != 0 && df_in[j] > 0)
		{
			lb.push_back(lambda_in[j]);
			h.push_back(df_in[j]);
			lmax = std::max(lmax, std::abs(lambda_in[j]));
		}
	}
	if (lb.empty()) return q < 0 ? 1.0 : 0.0;
	bool any_neg = false;
	for (double l : lb) any_neg |= (l < 0);
	if (!any_neg && q <= 0) return 1.0;

	auto theta = [&](double u) {
		double s = 0;
		for (size_t j = 0; j < lb.size(); j++) s += h[j] * std::atan(lb[j] * u);
		return 0.5 * (s - q * u);
	};
	auto dtheta = [&](double u) {
		double s = 0;
		for (size_t j = 0; j < lb.size(); j++) s += h[j] * lb[j] / (1 + lb[j] * lb[j] * u * u);
		return 0.5 * (s - q);
	};
	// Envelope 1/(u ρ(u)). Its log-slope −1 − s(u), s(u) = ½ Σ h λ²u²/(1+λ²u²),
	// steepens with u, so ∫_U^∞ envelope ≤ envelope(U) · U / s(U).
	auto envelope = [&](double u) {
		double lr = 0;
		for (size_t j = 0; j < lb.size(); j++) lr += 0.25 * h[j] * std::log1p(lb[j] * lb[j] * u * u);
		return std::exp(-lr) / u;
	};
	auto tail_bound = [&](double u) {
		double s = 0;
		for (size_t j = 0; j < lb.size(); j++) {
			double z = lb[j] * lb[j] * u * u;
			s += 0.5 * h[j] * z / (1 + z);
		}
		return s > 0 ? envelope(u) * u / s : HUGE_VAL;
	};
	auto f = [&](double u) {
		if (u <= 0) return dtheta(0.0);
		return std::sin(theta(u)) * envelope(u);
	};
	auto integrate = [&](double a, double b) {
		return bq::gauss_kronrod<double, 31>::integrate(f, a, b, 15, 1e-12);
	};
	auto prob = [](double integral) { return std::clamp(0.5 + integral / M_PI, 0.0, 1.0); };

	const double eps = 1e-12;
	double total = 0;

	if (q <= 0)
	{
		// No linear phase (the estimated-scale tests, where q = 0): the
		// integrand does not oscillate in the tail. Geometric segments.
		double a = 0, b = 1.0 / lmax;
		for (int it = 0; it < 200; it++)
		{
			total += integrate(a, b);
			if (tail_bound(b) < eps) break;
			a = b;
			b *= 2;
		}
		return prob(total);
	}

	// q > 0: θ eventually decreases like −q u/2, so the tail oscillates with
	// half-period → 2π/q and decays slowly when Σ h is small. Integrate up
	// to the point u_m past which θ is monotone, then between successive
	// zeros of sin θ, and sum that alternating series with Wynn's ε-algorithm.
	double um = 0;
	if (dtheta(0) >= 0)
	{
		double lo = 0, hi = 1.0 / lmax;
		while (dtheta(hi) >= 0) { lo = hi; hi *= 2; }
		for (int it = 0; it < 100; it++) {
			double mid = 0.5 * (lo + hi);
			(dtheta(mid) >= 0 ? lo : hi) = mid;
		}
		um = hi;
	}
	const double half = 2 * M_PI / q;
	double a = 0;
	while (a < um)
	{
		double b = std::min(um, a + half);
		total += integrate(a, b);
		a = b;
	}
	if (a > 0 && tail_bound(a) < eps) return prob(total);

	// θ is strictly decreasing on [a, ∞): find u ≥ from with θ(u) = target.
	auto next_zero = [&](double from, double target) {
		double lo = from, hi = from + half;
		while (theta(hi) > target) { lo = hi; hi += half; }
		for (int it = 0; it < 200 && hi - lo > 1e-15 * hi; it++) {
			double mid = 0.5 * (lo + hi);
			(theta(mid) > target ? lo : hi) = mid;
		}
		return 0.5 * (lo + hi);
	};
	double m = std::floor(theta(a) / M_PI);
	if (m * M_PI == theta(a)) m -= 1;

	std::vector<double> sums;
	double S = total, best = S, prev_best = HUGE_VAL;
	int stable = 0;
	for (int it = 0; it < 400; it++)
	{
		double b = next_zero(a, m * M_PI);
		S += integrate(a, b);
		a = b;
		m -= 1;
		if (tail_bound(a) < eps) { best = S; break; }
		sums.push_back(S);

		// Wynn's ε-algorithm on the last (up to) 40 partial sums:
		// ε_{k+1}(i) = ε_{k−1}(i+1) + 1 / (ε_k(i+1) − ε_k(i)); even columns
		// are the accelerated estimates.
		size_t start = sums.size() > 40 ? sums.size() - 40 : 0;
		std::vector<double> cur(sums.begin() + (std::ptrdiff_t) start, sums.end());
		std::vector<double> prevcol(cur.size() + 1, 0.0);
		double est = cur.back();
		for (size_t col = 1; cur.size() > 1; col++)
		{
			std::vector<double> nxt(cur.size() - 1);
			bool degenerate = false;
			for (size_t i = 0; i + 1 < cur.size(); i++) {
				double d = cur[i + 1] - cur[i];
				if (d == 0) { degenerate = true; break; }
				nxt[i] = prevcol[i + 1] + 1.0 / d;
			}
			if (degenerate) break;
			prevcol = std::move(cur);
			cur = std::move(nxt);
			if (col % 2 == 0) est = cur.back();
		}
		best = est;
		if (std::abs(best - prev_best) < 1e-11) { if (++stable >= 3) break; }
		else stable = 0;
		prev_best = best;
	}
	return prob(best);
}

// p-values of smooth terms below this are reported as 0 (see smooth_term_tests).
static constexpr double SMOOTH_P_FLOOR = 1e-10;

struct SmoothTest
{
	double stat = 0;   // Chi.sq (the F statistic is stat / rank for an estimated scale)
	double pval = 1;
	double rank = 0;   // Ref.df
};

// mgcv's testStat(p, X, V, rank, type = 0, res.df): Wood (2013a).
//   Translated from testStat (R/mgcv.r) of mgcv 1.9-3 (Copyright (C) Simon N.
//   Wood; GNU GPL version 2 or later), statement by statement and with its
//   variable names; see the header of this file.
//   beta_s: the smooth's coefficients; Rt: any k×k factor with Rt'Rt equal
//   to the smooth's block of X'WX (mgcv: R factor of the QR of those columns
//   of the model's R); V: the smooth's block of Vp; rank: min(k, edf1);
//   res_df: residual df if the scale is estimated, ≤ 0 otherwise.
static SmoothTest wood_test_stat(const Eigen::VectorXd &beta_s, const Eigen::MatrixXd &Rt,
                                 const Eigen::MatrixXd &V, double rank, double res_df)
{
	using namespace Eigen;
	intptr_t nc = beta_s.size();
	MatrixXd Vt = Rt * V * Rt.transpose();
	Vt = 0.5 * (Vt + Vt.transpose()).eval();
	SelfAdjointEigenSolver<MatrixXd> es(Vt);
	// Decreasing order, with the first entry of each eigenvector made
	// non-negative, as mgcv (the sign matters in the fractional-rank block).
	VectorXd ev = es.eigenvalues().reverse();
	MatrixXd U = es.eigenvectors().rowwise().reverse();
	for (intptr_t j = 0; j < nc; j++) {
		if (U(0, j) < 0) U.col(j) *= -1.0;
	}

	intptr_t k = std::max<intptr_t>(0, (intptr_t) std::floor(rank));
	double nu = std::abs(rank - (double) k);
	intptr_t k1 = (nu > 0) ? k + 1 : k;
	double ev_max = ev.maxCoeff();
	intptr_t r_est = 0;
	for (intptr_t j = 0; j < nc; j++) {
		if (ev[j] > ev_max * std::pow(std::numeric_limits<double>::epsilon(), 0.9)) r_est++;
	}
	if (r_est < k1) {
		k1 = k = r_est;
		nu = 0;
		rank = (double) r_est;
	}
	if (k1 == 0) return {0.0, 1.0, 0.0};

	MatrixXd vec = U.leftCols(k1);
	MatrixXd vec1;
	if (nu > 0 && k > 0)
	{
		for (intptr_t j = 0; j < k - 1; j++) vec.col(j) /= std::sqrt(ev[j]);
		double b12 = std::sqrt(std::max(0.0, 0.5 * nu * (1 - nu)));
		Matrix2d B;
		B << 1, b12, b12, nu;
		Matrix2d ev2 = Vector2d(1.0 / std::sqrt(ev[k - 1]), 1.0 / std::sqrt(ev[k1 - 1])).asDiagonal();
		B = ev2 * B * ev2;
		SelfAdjointEigenSolver<Matrix2d> eb(B);
		Matrix2d rB = eb.eigenvectors() * eb.eigenvalues().cwiseMax(0.0).cwiseSqrt().asDiagonal()
		              * eb.eigenvectors().transpose();
		MatrixXd pair = vec.middleCols(k - 1, 2);
		vec1 = vec;
		vec1.middleCols(k - 1, 2) = pair * Vector2d(-1.0, 1.0).asDiagonal() * rB;
		vec.middleCols(k - 1, 2) = pair * rB;
	}
	else
	{
		intptr_t nscale = (k == 0) ? 1 : k;
		for (intptr_t j = 0; j < vec.cols(); j++) vec.col(j) /= std::sqrt(ev[std::min(j, nscale - 1)]);
		vec1 = vec;
		if (k == 1) rank = 1;
	}

	VectorXd Rp = Rt * beta_s;
	double d = (vec.transpose() * Rp).squaredNorm();
	double d1 = (vec1.transpose() * Rp).squaredNorm();

	double rank1 = rank;
	double pval = 2;
	if (nu > 0)
	{
		std::vector<double> val;
		if (k1 == 1) {
			rank1 = 1;
			val = {1.0};
		}
		else {
			val.assign((size_t) k1, 1.0);
			double rp = nu + 1;
			val[k - 1] = (rp + std::sqrt(rp * (2 - rp))) / 2;
			val[k1 - 1] = rp - val[k - 1];
		}
		std::vector<double> df(val.size(), 1.0);
		if (res_df <= 0) {
			pval = 0.5 * (psum_chisq(d, val, df) + psum_chisq(d1, val, df));
		}
		else {
			double k0 = std::max(1.0, std::round(res_df));
			auto with_scale = [&](double dd) {
				std::vector<double> l = val, h = df;
				l.push_back(-dd / k0);
				h.push_back(k0);
				return psum_chisq(0.0, l, h);
			};
			pval = 0.5 * (with_scale(d) + with_scale(d1));
		}
	}
	if (pval > 1)
	{
		if (res_df <= 0) {
			boost::math::chi_squared chisq(rank1);
			pval = 0.5 * (boost::math::cdf(boost::math::complement(chisq, d)) +
			              boost::math::cdf(boost::math::complement(chisq, d1)));
		}
		else {
			boost::math::fisher_f fdist(rank1, res_df);
			pval = 0.5 * (boost::math::cdf(boost::math::complement(fdist, d / rank1)) +
			              boost::math::cdf(boost::math::complement(fdist, d1 / rank1)));
		}
	}
	return {d, std::min(1.0, pval), rank};
}

static Eigen::MatrixXd submatrix(const Eigen::MatrixXd &A, const std::vector<intptr_t> &rows, const std::vector<intptr_t> &cols)
{
	Eigen::MatrixXd B((intptr_t) rows.size(), (intptr_t) cols.size());
	for (size_t i = 0; i < rows.size(); i++) {
		for (size_t j = 0; j < cols.size(); j++) B((intptr_t) i, (intptr_t) j) = A(rows[i], cols[j]);
	}
	return B;
}

// Adapted from reTest and recov of mgcv 1.9-3 (Copyright (C) Simon N. Wood;
// GNU GPL version 2 or later; see the header): the statistic, the eigenvalues
// and the two psum.chisq calls of reTest are translated; recov's two branches
// are followed in order, with the linear algebra redone (Schur complement).
// mgcv's reTest(b, m) (with recov()): Wood (2013b). The other random-effect
// smooths are integrated out, i.e. treated as part of the error, and the
// test statistic is β_m' (Rm'Rm) β_m / σ², with Rm'Rm the Schur complement
// of the remaining penalized normal matrix on smooth m. Its null
// distribution is Σ ev_j χ²₁ (ev: eigenvalues of Ve_m Rm'Rm / σ²), divided
// by χ²_k/k for an estimated scale.
static SmoothTest random_effect_test(intptr_t m, const std::vector<SmoothColumnRange> &ranges,
                                     const Eigen::VectorXd &beta, const Eigen::MatrixXd &Vp,
                                     const Eigen::MatrixXd &XtWX, const Eigen::MatrixXd &S_lambda,
                                     double sig2, bool est_scale, double res_df)
{
	using namespace Eigen;
	intptr_t p = beta.size();
	const double eps08 = std::pow(std::numeric_limits<double>::epsilon(), 0.8);
	const auto &sm = ranges[(size_t) m];

	std::vector<bool> rind((size_t) p, false);
	bool other_re = false;
	for (size_t i = 0; i < ranges.size(); i++)
	{
		if ((intptr_t) i == m || ranges[i].basis != "re") continue;
		other_re = true;
		for (intptr_t j = 0; j < ranges[i].col_count; j++) rind[(size_t) (ranges[i].col_start + j)] = true;
	}

	MatrixXd Ve, G;
	std::vector<intptr_t> keep;  // columns of G (all but the other random effects)
	if (!other_re)
	{
		// Frequentist covariance Ve = Vp X'WX Vp / σ²; G = X'WX + S_λ.
		Ve = Vp * XtWX * Vp / sig2;
		G = XtWX + S_lambda;
		for (intptr_t j = 0; j < p; j++) keep.push_back(j);
	}
	else
	{
		// R with R'R = X'WX (any square root will do: everything below is
		// invariant to R → QR), then Σ = I + R₂ S₂⁻ R₂' for the other random
		// effects (columns 2), Ve = Vp R'ΣR Vp / σ², G = R₁'ΣR₁ + S₁.
		SelfAdjointEigenSolver<MatrixXd> ex(0.5 * (XtWX + XtWX.transpose()));
		MatrixXd R = ex.eigenvalues().cwiseMax(0.0).cwiseSqrt().asDiagonal() * ex.eigenvectors().transpose();
		std::vector<intptr_t> idx2;
		for (intptr_t j = 0; j < p; j++) (rind[(size_t) j] ? idx2 : keep).push_back(j);
		std::vector<intptr_t> all(p);
		std::iota(all.begin(), all.end(), 0);
		MatrixXd S2 = submatrix(S_lambda, idx2, idx2);
		SelfAdjointEigenSolver<MatrixXd> es2(0.5 * (S2 + S2.transpose()));
		VectorXd d2 = es2.eigenvalues();
		double d2max = d2.maxCoeff();
		for (intptr_t j = 0; j < d2.size(); j++) d2[j] = (d2[j] > d2max * eps08) ? 1.0 / d2[j] : 0.0;
		MatrixXd S2inv = es2.eigenvectors() * d2.asDiagonal() * es2.eigenvectors().transpose();
		MatrixXd R2 = submatrix(R, all, idx2);
		MatrixXd Sigma = MatrixXd::Identity(p, p) + R2 * S2inv * R2.transpose();
		MatrixXd RtSR = R.transpose() * Sigma * R;
		Ve = Vp * RtSR * Vp / sig2;
		G = submatrix(RtSR, keep, keep) + submatrix(S_lambda, keep, keep);
	}
	Ve = 0.5 * (Ve + Ve.transpose()).eval();

	// Schur complement of G on smooth m's columns.
	std::vector<intptr_t> im, io;
	for (size_t i = 0; i < keep.size(); i++)
	{
		bool in_m = keep[i] >= sm.col_start && keep[i] < sm.col_start + sm.col_count;
		(in_m ? im : io).push_back((intptr_t) i);
	}
	MatrixXd Gmm = submatrix(G, im, im);
	MatrixXd Schur = Gmm;
	if (!io.empty())
	{
		MatrixXd Goo = submatrix(G, io, io);
		MatrixXd Gom = submatrix(G, io, im);
		LDLT<MatrixXd> ldoo(Goo);
		Schur -= Gom.transpose() * ldoo.solve(Gom);
	}
	Schur = 0.5 * (Schur + Schur.transpose()).eval();

	std::vector<intptr_t> cols_m;
	for (intptr_t j = 0; j < sm.col_count; j++) cols_m.push_back(sm.col_start + j);
	VectorXd b_m = beta.segment(sm.col_start, sm.col_count);
	MatrixXd Ve_m = submatrix(Ve, cols_m, cols_m);

	SmoothTest res;
	res.stat = b_m.dot(Schur * b_m) / sig2;

	// Eigenvalues of Rm Ve_m Rm' / σ², Rm'Rm = Schur.
	SelfAdjointEigenSolver<MatrixXd> esS(Schur);
	MatrixXd Rm = esS.eigenvalues().cwiseMax(0.0).cwiseSqrt().asDiagonal() * esS.eigenvectors().transpose();
	MatrixXd C = Rm * Ve_m * Rm.transpose() / sig2;
	SelfAdjointEigenSolver<MatrixXd> esC(0.5 * (C + C.transpose()));
	VectorXd ev = esC.eigenvalues().cwiseMax(0.0);
	double ev_max = ev.maxCoeff();
	std::vector<double> lam;
	// The rank (Ref.df, and the divisor of F) counts the eigenvalues above
	// 1e-9 of the largest. mgcv's ε^0.8 (about 3e-13) sits on the rounding
	// noise of an eigenvalue that is zero in exact arithmetic (with an
	// intercept in the model, the modes of s(g, bs=re) sum to zero), so the
	// count then depends on the route of the computation: 11 or 12 for 12
	// speakers (audit A4-F10). The p-value uses every eigenvalue and does not
	// depend on this count.
	const double rank_tol = 1e-9;
	for (intptr_t j = 0; j < ev.size(); j++)
	{
		if (ev[j] > ev_max * rank_tol) res.rank += 1;
		lam.push_back(ev[j]);
	}
	if (ev_max <= 0) return {res.stat, 1.0, 0.0};

	if (est_scale)
	{
		double k = std::max(1.0, std::round(res_df));
		std::vector<double> h(lam.size(), 1.0);
		lam.push_back(-res.stat / k);
		h.push_back(k);
		res.pval = psum_chisq(0.0, lam, h);
	}
	else
	{
		res.pval = psum_chisq(res.stat, lam, std::vector<double>(lam.size(), 1.0));
	}
	return res;
}

// Dimension of the space that the penalties of a smooth leave free: its number
// of coefficients minus the rank of their sum (each scaled to a norm of 1).
static intptr_t free_dimension(const SmoothColumnRange &sr)
{
	using namespace Eigen;
	if (sr.basis == "re" || sr.basis == "fs") return 0;
	const intptr_t q = sr.col_count;
	MatrixXd sum = MatrixXd::Zero(q, q);
	for (size_t m = 0; m < sr.penalties.size(); m++)
	{
		Map<const Matrix<double>> S(sr.penalties[m].data(), q, q);
		const double norm = S.norm();
		if (norm > 0) sum += S / norm;
	}
	SelfAdjointEigenSolver<MatrixXd> es(0.5 * (sum + sum.transpose()).eval(), EigenvaluesOnly);
	const double tol = std::max(es.eigenvalues().maxCoeff(), 0.0) * 1e-10;
	intptr_t k = 0;
	for (intptr_t i = 0; i < q; i++) if (!(es.eigenvalues()[i] > tol)) k++;
	return k;
}

// Per-smooth EDF and significance test, as mgcv's summary.gam. Adapted from
// the loop over the smooth terms of summary.gam and the edf1 of
// gam.fit3.post.proc, mgcv 1.9-3 (Copyright (C) Simon N. Wood; GNU GPL version
// 2 or later; see the header); the choice between the two tests is made here
// on the basis type ("re" and "fs": no unpenalised null space).
//   F_infl: (X'WX + S_λ)⁻¹ X'WX, whose diagonal gives the EDF;
//   Vp: Bayesian covariance; sig2: scale (1 if fixed);
//   est_scale: Gaussian (F test against res_df = n − Σ edf) or not (χ²).
static Array<Model::SmoothResult>
smooth_term_tests(const std::vector<SmoothColumnRange> &ranges, const Eigen::VectorXd &beta,
                  const Eigen::MatrixXd &Vp, const Eigen::MatrixXd &XtWX, const Eigen::MatrixXd &S_lambda,
                  const Eigen::MatrixXd &F_infl, double sig2, bool est_scale, double res_df)
{
	using namespace Eigen;
	Array<Model::SmoothResult> out;
	for (size_t i = 0; i < ranges.size(); i++)
	{
		auto &sr = ranges[i];
		Model::SmoothResult sm;
		sm.variable = sr.variable;
		sm.by = sr.by;
		sm.basis = sr.basis;
		sm.k = sr.k;
		sm.col_start = sr.col_start;
		sm.col_count = sr.col_count;
		sm.n_penalties = (intptr_t) sr.penalties.size();
		sm.free_dim = free_dimension(sr);
		sm.factor = sr.factor;

		// edf = Σ diag(F); edf1 = Σ (2F − F²)_jj, the alternative EDF that
		// sets the rank of the test (mgcv's edf1).
		sm.edf = 0;
		double edf1 = 0;
		for (intptr_t j = sr.col_start; j < sr.col_start + sr.col_count; j++)
		{
			sm.edf += F_infl(j, j);
			edf1 += 2 * F_infl(j, j) - F_infl.row(j).dot(F_infl.col(j));
		}

		SmoothTest t;
		// mgcv's summary.gam uses reTest for every smooth without an
		// unpenalised null space (null.space.dim == 0): s(g, bs=re) and the
		// random smooths s(x, g, bs=fs).
		if (sr.basis == "re" || sr.basis == "fs")
		{
			t = random_effect_test((intptr_t) i, ranges, beta, Vp, XtWX, S_lambda, sig2, est_scale, res_df);
		}
		else
		{
			MatrixXd Ablk = XtWX.block(sr.col_start, sr.col_start, sr.col_count, sr.col_count);
			Ablk = 0.5 * (Ablk + Ablk.transpose()).eval();
			MatrixXd Rt;
			LLT<MatrixXd> llt(Ablk);
			if (llt.info() == Success) {
				Rt = llt.matrixU();
			}
			else {
				SelfAdjointEigenSolver<MatrixXd> ea(Ablk);
				Rt = ea.eigenvalues().cwiseMax(0.0).cwiseSqrt().asDiagonal() * ea.eigenvectors().transpose();
			}
			VectorXd b_s = beta.segment(sr.col_start, sr.col_count);
			MatrixXd V_s = Vp.block(sr.col_start, sr.col_start, sr.col_count, sr.col_count);
			double rank = std::min((double) sr.col_count, edf1);
			t = wood_test_stat(b_s, Rt, V_s, rank, est_scale ? res_df : -1.0);
		}

		// The F_stat field carries F = Chi.sq / Ref.df for an estimated
		// scale (Gaussian) and Chi.sq otherwise, as mgcv's s.table.
		sm.ref_df = t.rank;
		sm.F_stat = (est_scale && t.rank > 0) ? t.stat / t.rank : t.stat;
		// Below 1e-10 a p-value is reported as 0 (as mgcv reports the values
		// below the accuracy of its Davies routine). psum_chisq is accurate to
		// about 1e-11 in absolute terms: over 3,450 weighted sums of χ²
		// (equal weights against pchisq/pf, unequal weights against Ruben's
		// series; known and estimated scale), the largest error was 7.8e-12,
		// so its digits below 1e-10 are noise (audit A4-F11, item 4).
		sm.p_value = t.pval < SMOOTH_P_FLOOR ? 0.0 : t.pval;
		out.append(std::move(sm));
	}
	return out;
}


// =====================================================================
// Bayesian GAMs: integration over the smoothing parameters
// =====================================================================
//
// A penalized smooth is a Gaussian prior on its coefficients: block r of β
// has the (improper) prior N(0, (Σ_m λ_m S_m)⁻), times 1/σ² for the
// Gaussian family. The smoothing parameters λ, the residual standard
// deviation and the extra parameters of the negative binomial, beta and
// Student t families are the hyperparameters of the model, and the REML
// criterion is, up to its sign, the log marginal likelihood of the data
// given them (Wood 2011; 2017, §6.2.6). A frequentist fit maximises it and
// conditions on the result. A Bayesian fit gives the hyperparameters priors
// and integrates over their posterior, as the mixed-model engine does for
// variance components (Rue, Martino & Chopin 2009): the mode, a set of
// hyperparameter values around it, and the mixture of the conditional
// posteriors of β at those values (see hyper_integrate for the rule).
//
// Parameterisation. Each penalty m is handled through the standard
// deviation of its smooth,
//   τ_m = c_m σ / √λ_m   (Gaussian),   τ_m = c_m / √λ_m   (other families),
// where c_m is a reference standard deviation (penalty_reference_sd): the
// typical marginal standard deviation, over the data, of a function drawn
// from N(0, S_m⁻). So τ_m is on the scale of the linear predictor: it is
// roughly the standard deviation of the penalized ("wiggly") part of the
// smooth, whatever the basis, its dimension or the scaling of S_m, and a
// prior on it means the same thing for every smooth (Sørbye & Rue 2014, the
// scaling INLA applies to intrinsic models). τ → 0 is the penalty null
// space: a straight line for a cubic regression spline. For a random-effect
// basis c_m = 1 and τ_m is the standard deviation of the random effect.
// The prior on τ_m is PriorSpec::variance_components, as for the variance
// components of a mixed model; by default a penalised complexity prior,
// which shrinks towards the null space.
//
// The working coordinates are φ = (log τ_1, ..., log τ_K, log of each other
// hyperparameter), with the Jacobian of the log in each prior.

// Gaussian priors N(μ_j, s_j²) on c_j'β for the parametric coefficients
// (FixedEffectPrior in prior.hpp: c_j = e_j for a prior set by the user; the
// automatic priors are at the means of the numeric predictors), as extra
// rows of the penalized least-squares problem: the prior adds
// ((c_j'β − μ_j) / s_j)² to −2 log posterior, which is the squared residual
// of a pseudo-observation μ_j / s_j with design row c_j' / s_j (see
// stacked_qr). Smooth coefficients get none: their prior is the smoothing
// penalty.
struct PriorRows
{
	FixedEffectPrior fp;

	intptr_t size() const { return fp.p; }

	// Σ ((c_j'β − μ_j) / s_j)²
	double quad(const Eigen::VectorXd &beta) const { return fp.quad(beta); }

	// Σ log s_j
	double log_sd_sum() const { return fp.log_sd_sum(); }

	// Row r (c_r' / s_r) times `scale` into row `row` of B.
	void put_row(intptr_t r, Eigen::MatrixXd &B, intptr_t row, double scale) const
	{
		const double w = scale / fp.sd[r];
		for (auto &[k, v] : fp.row(r)) B(row, k) = w * v;
	}
	// Its target, μ_r / s_r times `scale`.
	double target(intptr_t r, double scale) const { return scale * fp.mean[r] / fp.sd[r]; }

	// Λ (the prior precision) added to the top-left block of M.
	void add_precision(Eigen::MatrixXd &M) const { fp.add_to(M, nullptr); }
};

static PriorRows make_prior_rows(const PriorSpec &priors, const Array<String> *coef_names, intptr_t n_parametric)
{
	PriorRows pr;
	if (coef_names && coef_names->size() >= n_parametric)
	{
		pr.fp = resolve_fixed_prior(priors, *coef_names, n_parametric);
	}
	else
	{
		// No names: the default prior for every coefficient.
		Array<String> none;
		for (intptr_t j = 0; j < n_parametric; j++) none.append(String());
		pr.fp = resolve_fixed_prior(priors, none, n_parametric);
	}
	return pr;
}

static bool stacked_qr(const Eigen::MatrixXd &R, const PenaltySet &pen, const std::vector<double> &ll,
                       Eigen::HouseholderQR<Eigen::MatrixXd> &qr, const Eigen::VectorXd *f,
                       Eigen::VectorXd *t, const PriorRows *prior, double prior_scale)
{
	using namespace Eigen;
	const intptr_t m0 = R.rows(), p = R.cols();
	const intptr_t n_prior = prior ? prior->size() : 0;
	intptr_t rows = m0 + n_prior;
	for (auto &pm : pen.penalties) rows += pm.E.rows();
	if (rows < p) return false;
	MatrixXd B = MatrixXd::Zero(rows, p);
	B.topRows(m0) = R;
	intptr_t r = m0;
	for (size_t m = 0; m < pen.penalties.size(); m++)
	{
		auto &pm = pen.penalties[m];
		B.block(r, pm.col_start, pm.E.rows(), pm.col_count) = std::sqrt(std::pow(10.0, ll[m])) * pm.E;
		r += pm.E.rows();
	}
	for (intptr_t i = 0; i < n_prior; i++)
		prior->put_row(i, B, r + i, prior_scale);
	qr.compute(B);
	if (f && t)
	{
		VectorXd rhs = VectorXd::Zero(rows);
		rhs.head(m0) = *f;
		for (intptr_t i = 0; i < n_prior; i++)
			rhs[r + i] = prior->target(i, prior_scale);
		*t = qr.householderQ().adjoint() * rhs;
	}
	return true;
}

// Reference standard deviation c_m of each penalty (Sørbye & Rue 2014): for
// f = B β with β ~ N(0, S_m⁻) on the range space of S_m, the geometric mean
// over the observations of the marginal variances b_i' S_m⁻ b_i is c_m².
// Observations the smooth does not touch (the other levels of a by-factor
// smooth) are left out. 1 for a random-effect basis, whose smoothing
// parameter already is a variance ratio.
static std::vector<double> penalty_reference_sd(const Eigen::Ref<const Eigen::MatrixXd> &X, const PenaltySet &pen,
                                                const std::vector<SmoothColumnRange> &ranges)
{
	using namespace Eigen;
	std::vector<double> c((size_t) pen.size(), 1.0);
	for (size_t r = 0; r < pen.blocks.size() && r < ranges.size(); r++)
	{
		if (ranges[r].basis == "re") continue;
		auto &b = pen.blocks[r];
		for (intptr_t m = b.first; m < b.first + b.count; m++)
		{
			auto &pm = pen.penalties[m];
			SelfAdjointEigenSolver<MatrixXd> es(0.5 * (pm.S + pm.S.transpose()));
			auto ev = es.eigenvalues();
			double tol = (ev.size() > 0) ? std::max(ev.maxCoeff(), 0.0) * 1e-10 : 0.0;
			std::vector<intptr_t> pos;
			for (intptr_t i = 0; i < ev.size(); i++) if (ev[i] > tol) pos.push_back(i);
			if (pos.empty()) continue;
			MatrixXd U((intptr_t) pm.col_count, (intptr_t) pos.size());
			for (size_t j = 0; j < pos.size(); j++) U.col((intptr_t) j) = es.eigenvectors().col(pos[j]) / std::sqrt(ev[pos[j]]);
			VectorXd v = (X.middleCols(pm.col_start, pm.col_count) * U).rowwise().squaredNorm();
			double vmax = v.maxCoeff();
			if (!(vmax > 0)) continue;
			double sum = 0;
			intptr_t count = 0;
			for (intptr_t i = 0; i < v.size(); i++)
			{
				if (v[i] > 1e-12 * vmax) { sum += std::log(v[i]); count++; }
			}
			if (count > 0) c[(size_t) m] = std::exp(0.5 * sum / (double) count);
		}
	}
	return c;
}

static bool penalty_is_diagonal(const Eigen::MatrixXd &S);

// Keep on the model the penalties of a Bayesian fit and their reference
// standard deviations (Model::smooth_penalties): the export to Stan states the
// priors of the smooths from them.
static void store_smooth_penalties(Model &model, const PenaltySet &pen, const std::vector<double> &ref_sd)
{
	model.smooth_penalties.clear();
	for (size_t m = 0; m < pen.penalties.size(); m++)
	{
		auto &pm = pen.penalties[m];
		const intptr_t q = pm.col_count;
		Model::SmoothPenalty sp;
		sp.col_start = pm.col_start;
		sp.col_count = q;
		sp.ref_sd = ref_sd[m];
		if (penalty_is_diagonal(pm.S))
		{
			sp.S = Array<double>(q, 0.0);
			for (intptr_t i = 0; i < q; i++) sp.S[i] = pm.S(i, i);
		}
		else
		{
			sp.S = Array<double>(q, q, 0.0);
			for (intptr_t i = 0; i < q; i++)
				for (intptr_t j = 0; j < q; j++) sp.S(i, j) = 0.5 * (pm.S(i, j) + pm.S(j, i));
		}
		model.smooth_penalties.push_back(std::move(sp));
	}
}

// One reported hyperparameter: coordinate k of φ is its logarithm. lower and
// upper are the bounds of its support (they only matter for Student's ν).
struct HyperCoord
{
	String name;
	double lower = 0.0;
	double upper = std::numeric_limits<double>::infinity();
};

// Names of the smooth standard deviations, one per penalty, in penalty order:
//   sd(s(x))              a spline smooth (sd(s(x:a)) for level a of a by-factor)
//   sd(te(x*z))[x]        the margin x of a tensor product smooth
//   sd(Intercept|g)       s(g, bs=re), named as the same term of a mixed model
//   sd(x|g)               s(g, by=x, bs=re)
// No name contains a comma: saved analyses store the names of the
// hyperparameters as one comma-separated list.
static std::vector<HyperCoord> smooth_sd_coords(const std::vector<SmoothColumnRange> &ranges)
{
	std::vector<HyperCoord> out;
	for (auto &sr : ranges)
	{
		auto text = [](const String &s) { return std::string(s.data(), s.size()); };
		const bool tensor = sr.basis == "te" || sr.basis == "ti";
		for (size_t m = 0; m < sr.penalties.size(); m++)
		{
			std::string name;
			if (sr.basis == "re")
			{
				name = "sd(" + (sr.by.empty() ? std::string("Intercept") : text(sr.by)) + "|" + text(sr.variable) + ")";
			}
			else if (sr.basis == "fs")
			{
				// A random smooth: sd(s(x|g))[1] for the wiggliness of the
				// curves, [2] and [3] for the two straight-line directions
				// (mgcv's smoothing parameters s(x,g)1, 2, 3); with ":h[a]" or
				// ":h[b-a]" for the slice of a by-factor level.
				std::string x = text(sr.variable), suffix;
				auto colon = x.find(':');
				if (!sr.by.empty() && colon != std::string::npos)
				{
					std::string level = x.substr(colon + 1);
					x = x.substr(0, colon);
					suffix = ":" + text(sr.by) + "[" + level +
					         (sr.difference_from.empty() ? std::string() : "-" + text(sr.difference_from)) + "]";
				}
				name = "sd(s(" + x + "|" + text(sr.factor) + ")" + suffix + ")[" + std::to_string(m + 1) + "]";
			}
			else if ((!sr.difference_from.empty() || sr.by_numeric) && !sr.label.empty())
			{
				// A difference smooth or a numeric-by smooth, by its label:
				// sd(s(x):g[b-a]), sd(s(x):z).
				name = "sd(" + text(sr.label) + ")";
				if (sr.penalties.size() > 1)
					name += "[" + (m < sr.margins.size() ? text(sr.margins[m]) : std::to_string(m + 1)) + "]";
			}
			else
			{
				name = std::string("sd(") + (tensor ? text(sr.basis) : std::string("s")) + "(" + text(sr.variable) + "))";
				if (sr.penalties.size() > 1)
					name += "[" + (m < sr.margins.size() ? text(sr.margins[m]) : std::to_string(m + 1)) + "]";
			}
			for (auto &ch : name) if (ch == ',') ch = tensor ? '*' : ';';
			HyperCoord hc;
			hc.name = String(name);
			out.push_back(std::move(hc));
		}
	}
	return out;
}

// The conditional posterior of the coefficients at one value of the
// hyperparameters, with the (unnormalised) negative log posterior density of
// that value.
struct HyperPoint
{
	double nlp = std::numeric_limits<double>::infinity();   // −log p(φ | y) + constant
	Eigen::VectorXd beta;       // conditional posterior mode
	Eigen::VectorXd shift;      // skewness correction to the conditional mean (empty: none)
	Eigen::MatrixXd vcov;       // conditional posterior covariance
	double disp[2] = {0, 0};    // dispersion of the pointwise likelihood: σ; θ; φ; (σ, ν)
	std::vector<double> log_lambda;   // log10 of the smoothing parameters
	// WAIC and LOO without draws (non-Gaussian families; fix batch 25b): η̂
	// with the offset, Var(η_i) = x_i'Σx_i, and the observed weights W of
	// Σ = (X'WX + S_λ + prior)⁻¹. Empty if not kept (see hyper_integrate).
	Eigen::VectorXd eta_mean, eta_var, site_w;

	// hyper_integrate keeps several hundred points: pack() puts the lower
	// triangle of vcov in the place of the matrix, covariance() gives the
	// matrix back, to the last bit: a matrix whose two triangles differ by a
	// rounding error (P-IRLS fits with negative weights) is kept whole.
	std::vector<double> packed;

	void pack()
	{
		const intptr_t p = vcov.rows();
		for (intptr_t c = 0; c < p; c++)
			for (intptr_t r = c + 1; r < p; r++)
				if (!(vcov(r, c) == vcov(c, r))) return;
		packed.reserve((size_t) (p * (p + 1) / 2));
		for (intptr_t c = 0; c < p; c++)
			for (intptr_t r = c; r < p; r++) packed.push_back(vcov(r, c));
		vcov.resize(0, 0);
	}

	Eigen::MatrixXd covariance() const
	{
		if (packed.empty()) return vcov;
		const intptr_t p = beta.size();
		Eigen::MatrixXd V(p, p);
		size_t i = 0;
		for (intptr_t c = 0; c < p; c++)
			for (intptr_t r = c; r < p; r++) V(r, c) = V(c, r) = packed[i++];
		return V;
	}

	double variance(intptr_t j) const
	{
		return packed.empty() ? vcov(j, j) : packed[(size_t) (j * beta.size() - j * (j - 1) / 2)];
	}

	void drop_covariance()
	{
		std::vector<double>().swap(packed);
		vcov.resize(0, 0);
	}

	bool valid(intptr_t p) const
	{
		if (!std::isfinite(nlp) || beta.size() != p || vcov.rows() != p || !beta.allFinite()) return false;
		for (intptr_t j = 0; j < p; j++)
			if (!std::isfinite(vcov(j, j)) || vcov(j, j) < 0) return false;
		return true;
	}

	Eigen::VectorXd mean() const { return shift.size() == beta.size() ? Eigen::VectorXd(beta + shift) : beta; }
};

// Evaluates one value of φ; without `fit`, only nlp is filled. Calls
// without `fit` may be made from several threads at once (the second stage
// of hyper_integrate, on the threads of for_each_index): they must read what
// they share and write nothing of it, so that a value does not depend on
// what is evaluated beside it.
using HyperEval = std::function<HyperPoint(const Eigen::VectorXd &phi, bool fit)>;

// Log prior density of the coefficients β given the hyperparameters φ, up to
// a constant that does not depend on β: the smoothing penalties and the
// priors of the parametric coefficients. Used to correct the Gaussian
// approximation of each conditional posterior (see hyper_integrate); empty
// for the Gaussian family, whose conditional posterior is exactly Gaussian.
using HyperBetaPrior = std::function<double(const Eigen::VectorXd &phi, const Eigen::VectorXd &beta)>;

// The evaluation of the hyperparameters for the data without one row (LooRowOut).
using HyperRowOut = std::function<HyperEval(intptr_t row)>;

// The posterior mode of the hyperparameters and the Gaussian approximation
// around it: Σ = H⁻¹ for the Hessian H of the negative log posterior, and
// T = V Λ^{-1/2} (H = V Λ V'), which maps standardised coordinates z to φ.
//
// on_bound: the mode is on a bound of the box it was searched in (see
// hyper_find_mode). Each coordinate on a bound is then decoupled from the
// others in H, so that it is an axis of its own (a column of T along that
// coordinate only) and the other axes leave it at its bound.
struct HyperMode
{
	Eigen::VectorXd phi;
	double nlp = std::numeric_limits<double>::infinity();
	Eigen::VectorXd eigenvalues;
	Eigen::MatrixXd T, Sigma;
	bool on_bound = false;
};

// Bounds of the hyperparameters on the scale they are searched on; a
// coordinate whose bounds are infinite is free. Empty vectors: no bounds.
struct HyperBox
{
	Eigen::VectorXd lower, upper;

	bool empty() const { return lower.size() == 0; }
};

// Above this many hyperparameters only the diagonal of the Hessian is
// computed (2d + 1 evaluations rather than 2d² + 1).
static constexpr intptr_t HYPER_FULL_HESSIAN_MAX = 10;

// HYPER_MIN_CURVATURE: hyper_rule.hpp.

// Mode of the hyperparameter posterior from a starting point (the REML
// estimate, which is usually close): Newton steps on finite-difference
// derivatives, no longer than 2 in any coordinate (a factor e² on the
// hyperparameter), until the step is a small fraction of a posterior
// standard deviation. If they stall, or end where a curvature had to be
// clamped (a kink where a smoothing parameter is clamped; a plateau), a
// Nelder–Mead pass, which needs no derivatives, then Newton again. The last
// Hessian is the one of the Gaussian approximation.
//
// With a box (Student's log ν, whose model is restricted to [2, 1000]),
// f is +∞ outside it, and the search stays inside: the finite-difference
// stencil is moved inside near a bound (the gradient at the point itself is
// then extrapolated to first order), steps are projected onto the box, and
// a coordinate on a bound whose gradient points outwards is held there
// (projected Newton). Without the box the posterior was flat beyond the
// bounds, where the family is evaluated at the clamped ν (audit A1-F1 in
// its GAM form): a search that stepped there stopped on the plateau with a
// clamped curvature, and the posterior of ν came out as a point mass.
static HyperMode hyper_find_mode(const std::function<double(const Eigen::VectorXd &)> &f, const Eigen::VectorXd &start,
                                 double h, const HyperBox &box = HyperBox())
{
	using namespace Eigen;
	const intptr_t d = start.size();
	const bool boxed = !box.empty();
	auto project = [&](VectorXd x) -> VectorXd {
		if (boxed) x = x.cwiseMax(box.lower).cwiseMin(box.upper);
		return x;
	};
	HyperMode mode;
	mode.phi = project(start);
	mode.nlp = f(mode.phi);
	if (!std::isfinite(mode.nlp))
		throw error("Bayesian GAM: the posterior density of the hyperparameters is not finite at the REML estimate");

	const bool full = d <= HYPER_FULL_HESSIAN_MAX;
	MatrixXd H = MatrixXd::Zero(d, d);
	VectorXd g = VectorXd::Zero(d);
	std::vector<bool> active((size_t) d, false);
	bool clamped = false;
	auto derivatives = [&]() {
		// Centre of the stencil: the point, or near a bound the nearest point
		// a step h inside it.
		VectorXd x = mode.phi;
		double fx = mode.nlp;
		if (boxed)
		{
			for (intptr_t j = 0; j < d; j++)
				if (box.upper[j] - box.lower[j] > 2.0 * h)
					x[j] = std::clamp(x[j], box.lower[j] + h, box.upper[j] - h);
			if (x != mode.phi) fx = f(x);
		}
		H.setZero();
		for (intptr_t j = 0; j < d; j++)
		{
			VectorXd xp = x, xm = x;
			xp[j] += h;
			xm[j] -= h;
			double fp = f(xp), fm = f(xm);
			g[j] = (fp - fm) / (2.0 * h);
			H(j, j) = (fp - 2.0 * fx + fm) / (h * h);
		}
		if (full)
		{
			for (intptr_t j = 0; j < d; j++)
			{
				for (intptr_t k = j + 1; k < d; k++)
				{
					VectorXd xpp = x, xpm = x, xmp = x, xmm = x;
					xpp[j] += h; xpp[k] += h;
					xpm[j] += h; xpm[k] -= h;
					xmp[j] -= h; xmp[k] += h;
					xmm[j] -= h; xmm[k] -= h;
					H(j, k) = H(k, j) = (f(xpp) - f(xpm) - f(xmp) + f(xmm)) / (4.0 * h * h);
				}
			}
		}
		if (x != mode.phi) g += H * (mode.phi - x);
		// Coordinates held on a bound: those whose gradient points out of the box.
		for (intptr_t j = 0; j < d; j++)
		{
			active[j] = boxed && ((mode.phi[j] <= box.lower[j] && g[j] > 0) ||
			                      (mode.phi[j] >= box.upper[j] && g[j] < 0));
		}
	};
	// Gaussian approximation at the current point; false if H is unusable.
	// A coordinate held on a bound is decoupled from the others: it is an
	// axis of T of its own (exactly, not through an eigensolver, so that the
	// other axes do not move it off its bound by rounding).
	auto decompose = [&]() -> bool {
		if (!H.allFinite() || !g.allFinite()) return false;
		std::vector<intptr_t> fr, on;
		for (intptr_t j = 0; j < d; j++) (active[j] ? on : fr).push_back(j);
		mode.on_bound = !on.empty();
		mode.eigenvalues.resize(d);
		mode.T = MatrixXd::Zero(d, d);
		clamped = false;
		const intptr_t nf = (intptr_t) fr.size();
		if (nf > 0)
		{
			MatrixXd Hf(nf, nf);
			for (intptr_t a = 0; a < nf; a++)
				for (intptr_t b = 0; b < nf; b++) Hf(a, b) = H(fr[a], fr[b]);
			SelfAdjointEigenSolver<MatrixXd> es(Hf);
			clamped = es.eigenvalues().minCoeff() < HYPER_MIN_CURVATURE;
			VectorXd ev = es.eigenvalues().cwiseMax(HYPER_MIN_CURVATURE);
			for (intptr_t a = 0; a < nf; a++)
			{
				mode.eigenvalues[a] = ev[a];
				for (intptr_t b = 0; b < nf; b++) mode.T(fr[b], a) = es.eigenvectors()(b, a) * (1.0 / std::sqrt(ev[a]));
			}
		}
		for (size_t a = 0; a < on.size(); a++)
		{
			const intptr_t j = on[a], c = nf + (intptr_t) a;
			mode.eigenvalues[c] = std::max(H(j, j), HYPER_MIN_CURVATURE);
			mode.T(j, c) = 1.0 / std::sqrt(mode.eigenvalues[c]);
		}
		mode.Sigma = mode.T * mode.T.transpose();
		return true;
	};
	// True once the Newton step is negligible at a point of positive
	// curvature; derivatives and the Gaussian approximation are then those
	// of the final point.
	auto newton = [&]() -> bool {
		for (int it = 0; it < 12; it++)
		{
			derivatives();
			if (!decompose()) return false;
			VectorXd step = -(mode.Sigma * g);
			for (intptr_t j = 0; j < d; j++) if (active[j]) step[j] = 0.0;
			// Length of the step in posterior standard deviations.
			if (std::sqrt(std::max(0.0, -g.dot(step))) < 0.02) return !clamped;
			double longest = step.cwiseAbs().maxCoeff();
			if (longest > 2.0) step *= 2.0 / longest;
			bool moved = false;
			for (int half = 0; half < 8 && !moved; half++, step *= 0.5)
			{
				VectorXd x = project(mode.phi + step);
				double v = f(x);
				if (std::isfinite(v) && v < mode.nlp)
				{
					mode.phi = x;
					mode.nlp = v;
					moved = true;
				}
			}
			if (!moved) return false;
		}
		return false;
	};

	if (!newton())
	{
		auto record = [&](const VectorXd &x) -> double {
			double v = f(x);
			if (!std::isfinite(v)) return 1e30;
			if (v < mode.nlp) { mode.nlp = v; mode.phi = x; }
			return v;
		};
		const VectorXd x0 = mode.phi;
		nelder_mead(record, x0, mode.nlp, 0.25, 1e-3, 1e-9, 60 * (int) d);
		if (!newton())
		{
			// Keep the best point found, with the approximation around it.
			derivatives();
			if (!decompose())
				throw error("Bayesian GAM: the posterior density of the hyperparameters is not finite around its mode");
		}
	}
	return mode;
}

// AxisDensity, NormalStream, axis_latin_hypercube, weighted_log_quantile:
// hyper_rule.hpp (shared with the mixed-model engine).

// Seed of the rule (the Latin hypercube; the candidates of the correction
// use the next one). PHON_HYPER_SEED (undocumented, as for the rule of mixed
// models) changes it, for measuring the spread of the rule over seeds only.
static unsigned int gam_rule_seed()
{
	static const unsigned int seed = []() -> unsigned int {
		const char *e = std::getenv("PHON_HYPER_SEED");
		if (e && e[0]) return (unsigned int) std::strtoul(e, nullptr, 10);
		return 20261206u;
	}();
	return seed;
}

// Number of hyperparameter values the conditional posteriors are mixed
// over, for d hyperparameters.
static intptr_t hyper_sample_size(intptr_t d)
{
	return std::min<intptr_t>(128 + 64 * d, 512);
}

// The grouping factor and the level of every coefficient of a random-effect
// basis ("re": one coefficient per level; "fs": a block per level), for the
// covariances that the posterior of a Bayesian GAM keeps. Terms with the
// same factor share its levels, by name. A range without its level names
// counts as no random term: all its covariances are kept.
static ComponentCovariances::Levels smooth_levels(const std::vector<SmoothColumnRange> &ranges, intptr_t p)
{
	ComponentCovariances::Levels out;
	out.factor.assign((size_t) p, -1);
	out.level.assign((size_t) p, -1);
	std::map<String, intptr_t> factors;
	std::vector<std::map<String, intptr_t>> levels;   // of each factor
	for (auto &sr : ranges)
	{
		const intptr_t J = sr.levels.size();
		if ((sr.basis != "re" && sr.basis != "fs") || J == 0 || sr.col_count % J != 0) continue;
		const intptr_t f = factors.emplace(sr.basis == "fs" ? sr.factor : sr.variable, (intptr_t) factors.size()).first->second;
		if (f == (intptr_t) levels.size()) levels.emplace_back();
		const intptr_t per_level = sr.col_count / J;
		for (intptr_t c = 0; c < sr.col_count; c++)
		{
			auto &names = levels[(size_t) f];
			out.factor[(size_t) (sr.col_start + c)] = f;
			out.level[(size_t) (sr.col_start + c)] = names.emplace(sr.levels[c / per_level], (intptr_t) names.size()).first->second;
		}
	}
	return out;
}

// The proposal from which hyper_integrate draws the hyperparameters.
struct HyperProposal
{
	const HyperMode &mode;
	// One tabulated density per axis.
	// An axis is cut where the posterior cannot be evaluated (Student's ν
	// outside [2, 1000]) while its density is still above e^-10 of the mode's.
	// (A mode on a bound makes that coordinate an axis of its own, which the
	// other axes leave alone: the box is then aligned with the axes.)
	std::vector<AxisDensity> axes;
	bool cut = false;
	// With an axis cut, the product of the axis densities is 0 in parts of
	// the region where the posterior is defined, when that region is not
	// aligned with the axes: on a Student t GAM with ν close to its bound of
	// 2 (audit A5b-F9, against Stan: the posterior SD of σ 19 % too small,
	// 88 % of Stan's draws inside its 95 % interval) the eigen-axis that
	// carries log ν is cut at z = 0.25 while the posterior extends beyond
	// it at smaller σ. 30 % of the points are then drawn from a multivariate t
	// with 5 degrees of freedom and scale 1.6 in z, as in the rule of mixed
	// models with three or more hyperparameters (inla_hyper_rule), weighted by
	// the posterior over the mixture 0.7 q_axes + 0.3 q_t; a point outside the
	// region gets no weight (fix batch 26). Against Stan on that GAM: the
	// posterior SD of σ 1.02 of Stan's, of ν 1.02, the slope's 1.01.
	// The mixture is less efficient than the axes alone (on that GAM the
	// effective sample size fell from 96 % of the points to about half):
	// twice as many points, which brings the spread over seeds of the
	// posterior SDs of σ and ν from 0.86-1.08 and 0.93-1.05 of Stan's to
	// 0.91-1.03 and 0.93-1.01.
	static constexpr double T_DF = 5.0, T_SCALE = 1.6, T_SHARE = 0.3;

	HyperProposal(const HyperEval &eval, const HyperMode &mode_) : mode(mode_), axes((size_t) mode_.phi.size())
	{
		for (intptr_t j = 0; j < mode.phi.size(); j++)
		{
			double last[2] = {0.0, 0.0};
			auto logdens = [&](double z) {
				const double v = mode.nlp - eval(mode.phi + z * mode.T.col(j), false).nlp;
				const int side = z > 0 ? 1 : 0;
				if (!std::isfinite(v) && last[side] > -10.0 && !mode.on_bound) cut = true;
				if (std::isfinite(v)) last[side] = v;
				return v;
			};
			if (!axes[(size_t) j].tabulate(logdens, 0.25, 10.0, 15.0, mode.on_bound))
			{
				// Unusable slice: fall back on the Gaussian approximation.
				axes[(size_t) j].tabulate([](double z) { return -0.5 * z * z; }, 0.25, 10.0, 15.0);
			}
		}
	}

	// `count` points (in z): a Latin hypercube on the axis densities and, with an axis cut, the share of the t component.
	std::vector<Eigen::VectorXd> draw(intptr_t count, unsigned int seed_axes, unsigned int seed_t) const
	{
		const intptr_t d = mode.phi.size(), from_t = cut ? (intptr_t) std::llround(T_SHARE * (double) count) : 0;
		std::vector<Eigen::VectorXd> out = axis_latin_hypercube(axes, count - from_t, seed_axes);
		if (from_t > 0)
		{
			NormalStream normal(seed_t);
			for (intptr_t k = 0; k < from_t; k++)
			{
				Eigen::VectorXd g(d);
				for (intptr_t c = 0; c < d; c++) g[c] = normal();
				double chi2 = 0;
				for (int c = 0; c < (int) T_DF; c++) { const double e = normal(); chi2 += e * e; }
				out.push_back(g * (T_SCALE / std::sqrt(chi2 / T_DF)));
			}
		}
		return out;
	}

	// The density at z.
	double density(const Eigen::VectorXd &z) const
	{
		double q = 1.0;
		for (size_t j = 0; j < axes.size(); j++) q *= axes[j].density(z[(intptr_t) j]);
		if (cut) q = (1.0 - T_SHARE) * q + T_SHARE * std::exp(mvt_log_density(z, T_DF, T_SCALE));
		return q;
	}
};

// Gaussian GAMs: WAIC and LOO without draws up to this many points × rows ×
// coefficients² (about a minute on one thread). 20,000 rows and four smooths,
// 1.2e10, take 0.4 s on 8 threads, less than the draws, which leave a Monte
// Carlo error of 0.6 in LOO-IC.
static constexpr double GAM_LOO_OPERATIONS = 5e11;

// Integrates the conditional posteriors of the coefficients over the
// hyperparameter posterior and writes the Bayesian results to the model
// (already built at the mode): the mixture posterior of β, the marginal
// posterior of each hyperparameter, the Laplace log marginal likelihood,
// WAIC and LOO.
//
// The integration rule. A central composite design (the mode and a few
// points at a fixed distance from it) was tried first and is not enough: β
// includes the smooth coefficients, and the conditional variance of a
// smooth that is close to its null space grows as τ², by orders of
// magnitude over the posterior of τ, whose logarithm is skewed with an
// exponential tail towards zero. Against Stan, the design left the posterior
// SD of such coefficients 5 to 40% too small (test/statistics/bayesian/
// test_gam.phon). (It was not enough for the fixed effects of mixed models
// either, with few groups or a binary response, audit A5b-F1: they now use
// the deterministic rules of one and two hyperparameters and, from three on,
// this rule with a heavy-tailed component added, inla_hyper_rule in
// mixed_model.cpp.)
//
// So the conditional posteriors are mixed over N values of φ, drawn by
// importance sampling from a proposal shaped on the posterior itself:
//   1. In the standardised coordinates z of the Gaussian approximation
//      (φ = φ* + T z), the log posterior is tabulated along each axis, as far
//      as it stays within 10 of its maximum: d one-dimensional densities q_j.
//   2. The proposal is their product, q(z) = Π_j q_j(z_j): exact if the
//      posterior factorises along the axes, and with the right skewness and
//      tails along each of them in any case.
//   3. N points are drawn from q as a Latin hypercube (each q_j is cut into N
//      slices of equal probability, used once each), which integrates the
//      part of any integrand that is additive over the axes without sampling
//      error. Point i gets the weight w_i ∝ p(φ_i | y) / q(z_i).
// The rule is deterministic: the hypercube uses a fixed seed and its own
// shuffle, so the results do not depend on the standard library.
//
// The same weighted sample gives the marginal posterior of each
// hyperparameter. (Integrating along one axis at a time, the others
// following their conditional means, as the mixed-model engine once did for
// Student's ν, was the less accurate of the two wherever the posterior is
// not close to Gaussian, e.g. between the two margins of a tensor product.)
//
// X, y: design and response on their original scale; offset may be empty.
// without_row, eval_cost: for LooRowOut; the time of an evaluation of the
// density on one thread, in nanoseconds (an estimate). box: that of the search.
static void hyper_integrate(Model &model, const HyperEval &eval, const HyperMode &mode,
                            const std::vector<HyperCoord> &coords, intptr_t n_parametric,
                            const Eigen::Ref<const Eigen::MatrixXd> &X, const Eigen::Ref<const Eigen::VectorXd> &y,
                            const Array<double> &offset, const PriorSpec &priors,
                            const std::vector<SmoothColumnRange> &ranges, int density_threads,
                            const HyperBetaPrior &beta_prior, const HyperRowOut &without_row, double eval_cost, const HyperBox &box = HyperBox())
{
	using namespace Eigen;
	const intptr_t d = mode.phi.size(), n = X.rows(), p = X.cols();
	intptr_t N = hyper_sample_size(d);

	// ── Proposal and its Latin hypercube sample (HyperProposal) ──
	const HyperProposal from(eval, mode);
	// Twice as many points where an axis is cut: see HyperProposal.
	if (from.cut) N = std::min<intptr_t>(2 * N, 1024);
	const std::vector<AxisDensity> &axes = from.axes;
	auto draw_rule = [&](intptr_t count, unsigned int seed_axes, unsigned int seed_t) { return from.draw(count, seed_axes, seed_t); };
	std::vector<VectorXd> zs = draw_rule(N, gam_rule_seed(), gam_rule_seed() + 2u);

	auto proposal = [&](const VectorXd &z) { return from.density(z); };
	std::vector<HyperPoint> pts((size_t) N);
	std::vector<VectorXd> phis((size_t) N);
	std::vector<double> log_w((size_t) N, -std::numeric_limits<double>::infinity());
	std::vector<double> log_q((size_t) N, 0.0);
	double max_log_w = -std::numeric_limits<double>::infinity();
	for (intptr_t k = 0; k < N; k++)
	{
		phis[k] = mode.phi + mode.T * zs[k];
		pts[k] = eval(phis[k], true);
		const double q = proposal(zs[k]);
		const bool valid = pts[k].valid(p) && q > 0;
		pts[k].pack();
		if (!valid) continue;
		log_q[k] = std::log(q);
		log_w[k] = -(pts[k].nlp - mode.nlp) - log_q[k];
		max_log_w = std::max(max_log_w, log_w[k]);
	}
	if (!std::isfinite(max_log_w))
		throw error("Bayesian GAM: the model could not be evaluated around the posterior mode of its hyperparameters");
	// The integral over φ for the log marginal likelihood (see below), from
	// the ratios before they are normalised.
	const ImportanceMean phi_integral = importance_log_mean(log_w, N);

	std::vector<double> w((size_t) N, 0.0);
	double sum_w = 0;
	for (intptr_t k = 0; k < N; k++)
	{
		if (std::isfinite(log_w[k])) w[k] = std::exp(log_w[k] - max_log_w);
		sum_w += w[k];
	}
	for (auto &v : w) v /= sum_w;
	for (intptr_t k = 0; k < N; k++)
		if (w[k] <= 0) pts[k].drop_covariance();

	// ── Second stage: a denser sample of the hyperparameters ─────
	//
	// The N points are enough for the coefficients and too few for the
	// marginal posteriors of the hyperparameters. The standard deviation of a
	// smooth has a long right tail, about ten points fall in its upper 2.5 %,
	// and the product of the axis densities can hold less mass there than the
	// posterior (0.9 % for a tensor product among six hyperparameters), so
	// that these few points also have the largest weights. Against long runs
	// of Stan (80,000 to 100,000 draws) over 40 seeds of the rule, the upper
	// bound of such a standard deviation was off by 0.3 to 0.5 of a posterior
	// SD (root mean square; up to +1.9), and its posterior SD by 7 to 14 %
	// (finding D4 of the validation plan, 2026-12-23).
	//
	// The remedy is a second set of 8N values of φ at which the density alone
	// is evaluated: no covariance matrix, no moments of the linear predictor,
	// nothing stored but the value. It has two halves:
	//   A. 4N more points of the rule itself (another Latin hypercube on the
	//      axis densities, with the share of the t component if an axis is
	//      cut): where the proposal q₁ of the rule is close to the posterior,
	//      nothing does better than more of it;
	//   B. 4N points from a mixture q₂ of Student t kernels (KernelMixture,
	//      hyper_rule.hpp) with 5 degrees of freedom, centered on the points
	//      of the first set in proportion to their weights, whose scale
	//      matrix is the weighted covariance of these points: a copy of the
	//      posterior found so far with heavier tails in every direction,
	//      whatever its shape, for the regions where q₁ has too little mass.
	//
	// Weights. The points of the rule (the first set and A, N_A = 5N in all)
	// and those of the kernels (N_B = 4N) are combined by multiple importance
	// sampling (Veach & Guibas 1995): with p the posterior density, a point
	// of the rule has the weight α p / (N_A q₁) and a point of the kernels
	// (1 − α) p / (N_B q₂), which is unbiased for any function α of φ with
	// values in [0, 1]. Here
	//   α = c N_A q₁ / (c N_A q₁ + h N_B q₂),
	//   h = min(1, (r / κ)²),   r = p / (Z q₁),
	// Z being the mean of p / q₁ over the first set, so that r is 1 where the
	// rule samples the posterior in its right proportion. c = h = 1 is the
	// balance heuristic, the best choice for independent points (the rule of
	// mixed models uses it for its integral, inla_hyper_rule). It is not the
	// best one here, for two reasons. The points of the rule are a Latin
	// hypercube, worth more than their number: they count c = RULE_COUNT = 4
	// times. And the kernels are wider than the posterior, so that the
	// balance heuristic hands them the tails even where q₁ is exact there,
	// and replaces a stratified sample of an easy posterior with a noisier
	// one: h takes their share away where r is below κ = RULE_RATIO = 2, and
	// leaves it where the rule has less than half the mass it should have,
	// or none (q₁ = 0: h = 1).
	//
	// Measures, against Stan over 40 seeds (root mean square error of the
	// upper bounds of the smooth SDs, in posterior SDs, then of the ratio of
	// their posterior SDs to Stan's; mean over the smooths of the model). The
	// models: a tensor product (Gaussian, d = 3); two smooths and their
	// tensor product interaction (Gaussian, d = 5); three tensor products by
	// the levels of a factor (Poisson, d = 6); M_K of test_gam.phon (binomial,
	// d = 3):
	//                   first set     8N kernels    4N + 4N       4N + 4N
	//                                 c = 4         c = 4         c = 4, κ = 2
	//   te, d = 3       0.145 0.022   0.081 0.019   0.069 0.015   0.069 0.014
	//   ti, d = 5       0.282 0.082   0.118 0.026   0.099 0.024   0.103 0.026
	//   te by, d = 6    0.257 0.069   0.111 0.033   0.092 0.031   0.089 0.031
	//   M_K             0.161 0.032   0.107 0.022   0.077 0.018   0.075 0.018
	// The worst smooth SD of the four models (the second margin of the first
	// tensor product of the third), with the first set and with the last
	// design: upper bound 0.52 and 0.19 (largest error over the seeds +1.9
	// and -0.4; mean error -0.11 and -0.12), SD ratio 0.14 and 0.05.
	// Easy cases, where the first set is nearly exact: five single smooths of
	// three models of test_gam.phon with two to four hyperparameters (M_RE,
	// M_BY, M_POIS), 30 seeds. Spread over the seeds of the upper bound of
	// their SDs, in posterior SDs: 0.007 to 0.017 with the first set, 0.07
	// to 0.09 with 8N kernels, 0.04 to 0.05 with 4N + 4N, 0.011 to 0.029 with
	// κ = 2; their errors against the reference (0.02 to 0.10, most of it
	// the Monte Carlo error of the reference) change by 0.01 at most.
	//
	// Other choices, measured on an independent evaluation of the same
	// densities (200 seeds on the second model, 80 on the third; errors of
	// the upper bounds as above). Number of kernel points alone, with c = 1:
	// 0.34 without, 0.16 with 3N, 0.12 with 8N, 0.09 with 16N on the second
	// model; 0.39, 0.16 (3N) and 0.11 (8N) on the third. Bandwidths of 0.7
	// and 1 times the covariance and 3, 5 or 10 degrees of freedom give the
	// same errors within their noise; a bandwidth of 0.5 or 1.3 is worse by a
	// tenth to a fifth. c = 2 and 4 give the same upper bounds and c = 8 or
	// 16 worse ones (0.14 and 0.16 for 0.12), while the mean of a
	// well-behaved hyperparameter (the residual SD) gains from c = 1 to 4
	// (0.018 to 0.014 posterior SD). κ = 1.5 and 2 give the same errors as no
	// h on these two models, κ = 3 errors larger by a tenth. Tried and
	// rejected: centers chosen in proportion to their share of the posterior
	// variances, or taken more often from the upper tenth of each marginal
	// (no gain); two rounds of kernels, the second around the points of the
	// first (worse); kernels on the scale of the standard deviations or of
	// their square or cube roots instead of their logarithms (worse by a
	// factor of 1.5 to 3, and unstable); α a function of r alone (the same
	// upper bounds, SDs worse by a tenth); the 8N points all from the rule
	// (0.14 for 0.10 on the second model, and single seeds far off on the
	// third, where a few points keep large weights).
	//
	// Uses. The summaries of the hyperparameters come from the 9N points.
	// The mixture of the coefficients keeps the N points of the first set
	// and their weights, and with it WAIC, LOO, the posterior predictive
	// check and the posterior that is stored: a point of the second set has
	// no conditional posterior, and the coefficients do not need it. On the
	// second model (24 coefficients, 100 seeds, against 58,000 points): the
	// means of the coefficients are within 0.017 posterior SD and their SDs
	// within 1.0 % with the first set alone (root mean square; 2.1 % for the
	// worst coefficient); giving each component the weight of the points of
	// both sets nearest to it does not improve the means (0.014) and biases
	// the SDs (-0.8 % on average, -5 % at worst). The integral of the log
	// marginal likelihood also keeps the first set: where q₁ is close to the
	// posterior its ratios are nearly constant, and those of a set with
	// kernel points vary more (with 8N kernel points and c = 1, standard
	// errors of 0.014 to 0.016 against 0.001 to 0.004 on seven GAMs of the
	// test suite, the values differing by 0.002 to 0.018).
	//
	// A point beyond 15 in a standardized coordinate is not evaluated and
	// counts as zero, as in the rule of mixed models: the tails of the t reach
	// values of φ where the density is not computed reliably (an independent
	// evaluation of the Gaussian density returned e^126 at a standard
	// deviation of 1e-7, once in 1.4 million points, and that one point took
	// all the weight), and the first set, whose axis tables stop at 15, would
	// have reported mass there.
	//
	// Cost. A density is a QR factorization of the stacked design for the
	// Gaussian family (50 to 90 microseconds for 20 to 30 coefficients) and
	// a P-IRLS fit without its covariance for the others (3 ms for 840 rows
	// and 48 coefficients, nearly the cost of a point of the first set). The
	// evaluations do not depend on one another and run on the threads of
	// for_each_index (parallel.hpp): every one starts from the same fit and
	// writes its own value, so that the results are the same to the last bit
	// whatever the number of threads. With one hyperparameter the first set
	// is a stratified sample of the tabulated posterior itself, and there is
	// no second stage.
	constexpr intptr_t MORE_RULE_POINTS = 4, KERNEL_POINTS = 4;   // times N
	constexpr int KERNEL_DF = 5;
	constexpr double KERNEL_BANDWIDTH = 1.0, Z_MAX = 15.0, RULE_COUNT = 4.0, RULE_RATIO = 2.0;
	struct DenseSample
	{
		std::vector<VectorXd> phi, z;   // the points of both stages that count
		std::vector<double> w;          // their normalized weights
		intptr_t drawn = 0, evaluated = 0;
		double ess = 0;                 // effective sample size of the weights
		bool empty() const { return w.empty(); }
	} dense;
	if (d >= 2)
	{
		KernelMixture kernels;
		const intptr_t MA = MORE_RULE_POINTS * N, MB = KERNEL_POINTS * N, M = MA + MB;
		if (kernels.build(zs, w, KERNEL_BANDWIDTH, KERNEL_DF))
		{
			// Seeds after those of the candidates (+1) and of the t component
			// of the first set (+2): the kernels (+3), then the points of the
			// rule (+4, and +5 for their share of the t component).
			std::vector<VectorXd> z2 = draw_rule(MA, gam_rule_seed() + 4u, gam_rule_seed() + 5u);
			{
				NormalStream normal(gam_rule_seed() + 3u);
				std::vector<VectorXd> zk = kernels.draw(MB, normal);
				z2.insert(z2.end(), zk.begin(), zk.end());
			}
			// Up to a constant, a point of the rule has the weight
			// c p / (a1 q₁ + a2 h q₂) and a point of the kernels
			// h p / (a1 q₁ + a2 h q₂), with a1 = c N_A and a2 = N_B.
			const double a1 = RULE_COUNT * (double) (N + MA), a2 = (double) MB, log_count = std::log(RULE_COUNT);
			const double none = -std::numeric_limits<double>::infinity();
			// h at a point whose log density (relative to the mode) is lf and
			// where the proposal of the rule is q1.
			const double log_z = phi_integral.log_mean;
			auto share = [&](double lf, double q1) {
				if (!(q1 > 0)) return 1.0;
				const double r = std::exp(lf - std::log(q1) - log_z) / RULE_RATIO;
				return std::min(1.0, r * r);
			};
			std::vector<double> log_r((size_t) (N + M), none);
			std::vector<char> tried((size_t) M, 0);
			for_each_index(density_threads, N + M, [&](intptr_t i) {
				if (i < N)
				{
					const size_t k = (size_t) i;
					if (std::isfinite(log_w[k]))
						log_r[k] = log_count + log_w[k] + log_q[k]
						           - std::log(a1 * std::exp(log_q[k]) + a2 * kernels.density(zs[k]) * share(log_w[k] + log_q[k], std::exp(log_q[k])));
					return;
				}
				const VectorXd &z = z2[(size_t) (i - N)];
				if (!(z.cwiseAbs().maxCoeff() <= Z_MAX)) return;
				tried[(size_t) (i - N)] = 1;
				const double nlp = eval(mode.phi + mode.T * z, false).nlp;
				if (std::isfinite(nlp))
				{
					const double lf = -(nlp - mode.nlp), q1 = proposal(z), h = share(lf, q1);
					log_r[(size_t) i] = (i - N < MA ? log_count : std::log(h)) + lf - std::log(a1 * q1 + a2 * kernels.density(z) * h);
				}
			});
			double top = none, total = 0, squares = 0;
			for (intptr_t i = 0; i < N + M; i++)
			{
				if (i >= N) dense.evaluated += tried[(size_t) (i - N)];
				if (!std::isfinite(log_r[(size_t) i])) continue;
				dense.z.push_back(i < N ? zs[(size_t) i] : z2[(size_t) (i - N)]);
				dense.phi.push_back(mode.phi + mode.T * dense.z.back());
				dense.w.push_back(log_r[(size_t) i]);
				top = std::max(top, log_r[(size_t) i]);
			}
			dense.drawn = M;
			for (auto &v : dense.w) total += v = std::exp(v - top);
			if (total > 0 && std::isfinite(total))
			{
				for (auto &v : dense.w) { v /= total; squares += v * v; }
				dense.ess = 1.0 / squares;
			}
			else
				dense = DenseSample();
		}
	}

	// ── Mixture posterior of β ───────────────────────────────────
	//   E[β] = Σ_k w_k β_k,   Var[β] = Σ_k w_k [Σ_k + (β_k − E[β])(β_k − E[β])']
	std::vector<VectorXd> means((size_t) N);
	VectorXd mix_mean = VectorXd::Zero(p);
	for (intptr_t k = 0; k < N; k++)
	{
		if (w[k] <= 0) continue;
		means[k] = pts[k].mean();
		mix_mean += w[k] * means[k];
	}
	MatrixXd mix_var = MatrixXd::Zero(p, p);
	for (intptr_t k = 0; k < N; k++)
	{
		if (w[k] <= 0) continue;
		VectorXd diff = means[k] - mix_mean;
		mix_var += w[k] * (pts[k].covariance() + diff * diff.transpose());
	}

	// ── Correction of the components (non-Gaussian families) ─────
	//
	// Outside the Gaussian family each component N(m_k, Σ_k) is a Laplace
	// approximation of p(β | φ_k, y), and its weight rests on the Laplace
	// approximation of p(y | φ_k). Both are excellent with enough data and
	// poor on a small binary sample, where the posterior of the coefficients
	// is skewed and heavy-tailed wherever the smoothing is light: against
	// Stan, on 83 binary observations and three smooths (kyphosis, under the
	// data-scaled prior PC(14, 0.05) binomial GAMs then had on their smooths),
	// posterior SDs were off by 9% on average and 27% at worst (too small),
	// and WAIC by 19.
	//
	// The mixture is therefore used as the proposal of an importance sampler
	// on (φ, β) jointly, whose target is the posterior itself. T candidates
	// are drawn, component k getting a number M_k in proportion to its
	// weight (at least one pair), as antithetic pairs m_k ± L_k z. A
	// candidate has the weight
	//   W ∝ (w_k / M_k) · r,   r = exp(L(β) − L(β̂_k) + ½‖z‖²),
	// where L = log-likelihood + log prior of β given φ_k, and β̂_k is the
	// mode: r is the ratio of the true joint density to the one the mixture
	// assumes (the determinants cancel), 1 everywhere if the conditional
	// posterior is Gaussian. Weights are truncated at their mean times √T
	// (Ionides 2008), which bounds their variance at the cost of a small bias.
	//
	// The moments of β are then corrected by control variates: the analytic
	// moment of the mixture, plus the difference between the same moment
	// taken over the candidates with weights W and with the weights
	// U = w_k / M_k they have under the mixture. The two share their
	// candidates, so the difference is far less noisy than either, and it
	// vanishes with the non-Gaussianity: a model with plenty of data is left
	// as it was. The marginal posteriors of the hyperparameters are corrected
	// too, each component's weight becoming the total weight of its
	// candidates. The candidates also provide the draws for WAIC and LOO.
	//
	// How many candidates. A first pass measures the effective sample size
	// of the weights: as many candidates as about a quarter of a second
	// allows, between 4000 and 32 000 (fix batch 26: the quantiles and pd
	// below come from the candidates, and with 4000 the bounds of the
	// interval of a binary GAM with 6 to 30 groups were 0.035 posterior SD
	// off on average over seeds and up to 0.3; with 32 000, 0.025 and 0.11).
	// If it is at least half of T the posterior
	// is close to the mixture and the pass is enough. Otherwise the weights
	// are heavy-tailed (r grows where the curvature of the likelihood decays
	// away from the mode) and the estimates converge slowly, so a second pass
	// replaces the first with as many candidates as about a second of
	// computing allows, up to 256 000: many on a small sample, where they
	// are both needed and cheap. On the kyphosis data (103 000 candidates)
	// the errors against Stan came down to 4% on average and 10% at worst
	// for the SDs, and to less than 1 for WAIC; under the prior binomial
	// GAMs have now, PC(2.5, 0.05), the SDs are within 5% (see
	// test/statistics/bayesian/test_gam.phon, M_K). A proposal with heavier
	// tails (multivariate t) and radii stratified over the candidates were
	// tried and did no better.
	//
	// Too few candidates that count. The second pass does not always help: on
	// 40 to 60 binary observations with three to five smooths and a wide prior
	// on their standard deviations, the effective sample size stays between
	// 10 and 600 of 80 000 to 256 000. Against Stan on nine such models
	// (2026-12-22; root mean square error of the means of the coefficients, then of the
	// hyperparameters, in posterior SDs, without and with the correction):
	//   effective size   10        174       371       405       558       1602      4178
	//   coefficients   2.67 0.81 0.68 0.33 0.60 0.27 1.60 0.50 1.42 0.43 0.26 0.02 0.39 0.14
	//   hyperpar.      0.21 1.23 0.24 0.60 0.31 0.58 0.18 0.90 0.20 0.68 0.09 0.06 0.21 0.21
	// The correction always brings the coefficients closer, although not close
	// enough below 1000 (their SDs are off by up to a factor of 2); that of
	// the hyperparameters, which gives each component the weight of its few
	// candidates, is then worse than none. Below RELIABLE_DRAWS_ESS (1000), the
	// hyperparameters keep the weights of the components and the fit carries a
	// warning; below USABLE_DRAWS_ESS (10), a handful of candidates says nothing
	// (rounding noise in the weights of counts near 1e14 gives 1 or 2) and the
	// correction is dropped altogether. The Pareto k of the weights is not
	// the criterion: it is 0.7 to 0.9 for models whose correction is accurate.
	const std::vector<double> w_rule = w;   // the weights of the rule itself
	bool reweighted = false;                // the components took the weights of their candidates (see below)
	VectorXd post_mean = mix_mean;
	MatrixXd post_var = mix_var;
	MatrixXd cand_beta;                  // T × p
	std::vector<intptr_t> cand_comp;     // component of each candidate
	VectorXd cand_w;                     // normalised importance weights W
	VectorXd cand_base;                  // normalised weights U under the mixture
	double cand_ess = 0;
	// log Σ_t W_t of the raw weights (w_k the normalised weights of the
	// components): log Σ_k w_k r̄_k, r̄_k the mean ratio of component k, the
	// correction of the log marginal likelihood (see below); its standard
	// error (+∞ when a handful of candidates make the sum).
	ImportanceMean cand_integral;
	if (beta_prior)
	{
		Family fam = Family::from_name(model.family);
		const bool has_off = !offset.empty();
		Map<const VectorXd> off(has_off ? offset.data() : nullptr, has_off ? n : 0);
		auto log_joint = [&](intptr_t k, const VectorXd &b) -> double {
			VectorXd eta = X * b;
			if (has_off) eta += off;
			VectorXd mu = fam.linkinv(eta);
			double ll = 0;
			// Binomial: from η, as the fit computes it (Family::loglik_eta): the
			// log-likelihood of a mean kept above 1e-10 is flat in η beyond −23.
			if (fam.loglik_eta) ll = fam.loglik_eta(y, eta);
			else for (intptr_t i = 0; i < n; i++) ll += pointwise_loglik(y[i], mu[i], model.family, pts[k].disp);
			return ll + beta_prior(phis[k], b);
		};

		// Draws about `budget` candidates; false if a component could not be
		// factorised or evaluated.
		auto draw = [&](double budget) -> bool {
			std::vector<intptr_t> M((size_t) N, 0);
			intptr_t T = 0;
			for (intptr_t k = 0; k < N; k++)
			{
				if (w[k] <= 0) continue;
				M[k] = 2 * std::max<intptr_t>(1, (intptr_t) std::llround(0.5 * budget * w[k]));
				T += M[k];
			}
			cand_beta.resize(T, p);
			cand_comp.assign((size_t) T, 0);
			cand_base.resize(T);
			VectorXd log_W(T);
			NormalStream normal_draw(gam_rule_seed() + 1u);
			intptr_t t = 0;
			for (intptr_t k = 0; k < N; k++)
			{
				if (M[k] == 0) continue;
				LLT<MatrixXd> chol(pts[k].covariance());
				double at_mode = log_joint(k, pts[k].beta);
				if (chol.info() != Eigen::Success || !std::isfinite(at_mode)) return false;
				VectorXd zd(p);
				for (intptr_t c = 0; c < M[k]; c++, t++)
				{
					if (c % 2 == 0)
						for (intptr_t j = 0; j < p; j++) zd[j] = normal_draw();
					else
						zd = -zd;
					VectorXd b = means[k] + chol.matrixL() * zd;
					double lj = log_joint(k, b);
					cand_beta.row(t) = b.transpose();
					cand_comp[(size_t) t] = k;
					cand_base[t] = w[k] / (double) M[k];
					// The proposal N(m_k, Σ_k) has log density −½‖z‖² + constant.
					log_W[t] = std::isfinite(lj) ? std::log(cand_base[t]) + lj - at_mode + 0.5 * zd.squaredNorm()
					                             : -std::numeric_limits<double>::infinity();
				}
			}
			if (T == 0 || !std::isfinite(log_W.maxCoeff())) return false;
			cand_integral = importance_log_mean(std::vector<double>(log_W.data(), log_W.data() + T), T);
			cand_integral.log_mean += std::log((double) T);
			cand_w = (log_W.array() - log_W.maxCoeff()).exp();
			cand_w /= cand_w.sum();
			cand_w = cand_w.cwiseMin(std::sqrt((double) T) / (double) T);
			cand_w /= cand_w.sum();
			cand_base /= cand_base.sum();
			cand_ess = 1.0 / cand_w.squaredNorm();
			return true;
		};

		// Cost of a candidate, in units of about a nanosecond: X β, n
		// likelihood terms, and the p × p products.
		const double cost = (double) n * ((double) p + 60.0) + 3.0 * (double) p * (double) p;
		const double FIRST_PASS = std::clamp(2.5e8 / cost, 4000.0, 32000.0);
		constexpr double LARGEST_PASS = 256000.0;
		bool ok = draw(FIRST_PASS);
		if (ok && cand_ess < 0.5 * (double) cand_w.size())
		{
			// Also keep the candidates under 240 MB.
			double budget = std::min({1e9 / cost, LARGEST_PASS, 3e7 / (double) p});
			if (budget > 1.5 * FIRST_PASS) ok = draw(budget);
		}
		if (ok && cand_ess < RELIABLE_DRAWS_ESS)
		{
			const bool dropped = cand_ess < USABLE_DRAWS_ESS;
			String warn = String::format(
				"The posterior of the coefficients is far from normal, and its correction by importance sampling rests on "
				"too few draws (effective sample size %.0f of %ld)%s: the estimates and the credible intervals are "
				"unreliable. ", cand_ess, (long) cand_w.size(), dropped ? ", so that it was not applied" : "");
			// The likely cause depends on the family: a small binary sample, or an
			// offset in a model of counts (test_gam_correction.phon has both).
			if (model.family == "binomial")
				warn.append("This happens when few observations, binary ones in particular, have to support several "
				            "smooths. Reduce the number of smooths or their k, set a narrower prior on their standard "
				            "deviations (variance components), or confirm the results with Stan (Export to R).");
			else if (has_off && (model.family == "poisson" || model.is_negbin()))
				warn.append("This can happen when the offset is at odds with the counts: check that it is on the scale of "
				            "the link (log), and that the counts are consistent with it. Otherwise, simplify the model, or "
				            "confirm the results with Stan (Export to R).");
			else
				warn.append("This can happen when the model is too complex for the data, or does not suit the response. "
				            "Simplify the model, set a narrower prior on the standard deviations of the smooths (variance "
				            "components), or confirm the results with Stan (Export to R).");
			if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
			model.fit_warning.append(warn);
			if (dropped) ok = false;
		}
		// A mixture that is no reference. The mode of a component can lie where
		// the likelihood has next to no curvature (a negative binomial model
		// whose offset is at odds with the counts: a log-likelihood made of
		// straight lines, with their kinks away from the mode), and its Laplace
		// approximation is then arbitrarily wide: SDs of 1e7, with a weight to match, for
		// coefficients near 1. The candidates of such a component have no
		// weight, but the control variates below start from the moments of the
		// mixture, and cannot come back from there. When the weighted
		// candidates are enough and one of their SDs is less than half that of the
		// mixture, the components take the weights that their candidates give
		// them, here and in the posterior that is stored, before the correction.
		if (ok && cand_ess >= RELIABLE_DRAWS_ESS)
		{
			const VectorXd m = cand_beta.transpose() * cand_w;
			const VectorXd v = (cand_beta.rowwise() - m.transpose()).cwiseAbs2().transpose() * cand_w;
			bool too_wide = false;
			for (intptr_t j = 0; j < p; j++) too_wide = too_wide || v[j] < 0.25 * mix_var(j, j);
			if (too_wide)
			{
				std::vector<double> share((size_t) N, 0.0);
				std::vector<intptr_t> count((size_t) N, 0);
				for (intptr_t t = 0; t < cand_w.size(); t++)
				{
					share[(size_t) cand_comp[(size_t) t]] += cand_w[t];
					count[(size_t) cand_comp[(size_t) t]]++;
				}
				for (intptr_t t = 0; t < cand_w.size(); t++)
				{
					const size_t k = (size_t) cand_comp[(size_t) t];
					cand_base[t] = share[k] / (double) count[k];
				}
				cand_base /= cand_base.sum();
				w = share;
				reweighted = true;
				mix_mean.setZero();
				for (intptr_t k = 0; k < N; k++) if (w[(size_t) k] > 0) mix_mean += w[(size_t) k] * means[(size_t) k];
				mix_var.setZero();
				for (intptr_t k = 0; k < N; k++)
				{
					if (!(w[(size_t) k] > 0)) continue;
					const VectorXd diff = means[(size_t) k] - mix_mean;
					mix_var += w[(size_t) k] * (pts[(size_t) k].covariance() + diff * diff.transpose());
				}
				post_mean = mix_mean;
				post_var = mix_var;
				if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
				model.fit_warning.append(String(
					"The normal approximation of the coefficients is much wider than their posterior, which comes from "
					"weighted draws instead: the intervals of the curves and of the predictions are less accurate than "
					"usual. This can happen when an offset is at odds with the response: check its scale (that of the "
					"link)."));
			}
		}
		if (ok)
		{
			VectorXd mean_W = cand_beta.transpose() * cand_w;
			VectorXd mean_U = cand_beta.transpose() * cand_base;
			MatrixXd cW = cand_beta.rowwise() - mean_W.transpose();
			MatrixXd cU = cand_beta.rowwise() - mean_U.transpose();
			MatrixXd var_W = cW.transpose() * cand_w.asDiagonal() * cW;
			MatrixXd var_U = cU.transpose() * cand_base.asDiagonal() * cU;
			post_mean = mix_mean + (mean_W - mean_U);
			MatrixXd corrected = mix_var + (var_W - var_U);
			corrected = 0.5 * (corrected + corrected.transpose()).eval();
			if (LLT<MatrixXd>(corrected).info() == Eigen::Success)
			{
				post_var = corrected;
			}
			else
			{
				// The difference of two estimates need not be positive
				// definite: correct the standard deviations and keep the
				// correlations of the mixture.
				VectorXd scale(p);
				for (intptr_t j = 0; j < p; j++)
				{
					double v = mix_var(j, j) + var_W(j, j) - var_U(j, j);
					scale[j] = (mix_var(j, j) > 0 && v > 0) ? std::clamp(std::sqrt(v / mix_var(j, j)), 0.5, 3.0) : 1.0;
				}
				post_var = scale.asDiagonal() * mix_var * scale.asDiagonal();
			}
		}
		else
		{
			// No correction, and the WAIC draws come from the mixture.
			cand_beta.resize(0, 0);
			cand_w.resize(0);
			cand_integral = ImportanceMean();
		}
	}

	// Weights of the components for the hyperparameters: corrected ones if
	// there are enough candidates that count (see "Too few candidates that count").
	std::vector<double> w_hyper = w;
	if (cand_w.size() > 0 && cand_ess >= RELIABLE_DRAWS_ESS)
	{
		std::fill(w_hyper.begin(), w_hyper.end(), 0.0);
		for (intptr_t t = 0; t < cand_w.size(); t++) w_hyper[(size_t) cand_comp[(size_t) t]] += cand_w[t];
	}

	// The summary arrays cover the parametric coefficients, as their
	// consumers expect; beta, se and vcov cover all of them. On entry
	// model.beta is the conditional mode at the mode of the hyperparameters.
	const intptr_t p_par = std::min(n_parametric, p);
	model.posterior_mean = Array<double>(p_par, 0.0);
	model.posterior_mode = Array<double>(p_par, 0.0);
	model.posterior_median = Array<double>(p_par, 0.0);
	model.posterior_sd = Array<double>(p_par, 0.0);
	model.ci_lower = Array<double>(p_par, 0.0);
	model.ci_upper = Array<double>(p_par, 0.0);
	model.pd = Array<double>(p_par, 0.0);
	// The median, the interval and pd come from the posterior that is stored
	// (posterior_distribution), at the end of this function.
	for (intptr_t j = 0; j < p_par; j++)
	{
		model.posterior_mode[j] = model.beta[j];
		model.posterior_mean[j] = post_mean[j];
		model.posterior_sd[j] = std::sqrt(std::max(post_var(j, j), 0.0));
	}
	for (intptr_t j = 0; j < p; j++)
	{
		model.beta[j] = post_mean[j];
		model.se[j] = std::sqrt(std::max(post_var(j, j), 0.0));
		model.stat[j] = (model.se[j] > 0) ? model.beta[j] / model.se[j] : 0.0;
		// p-values are not meaningful in a Bayesian context.
		model.p[j] = std::numeric_limits<double>::quiet_NaN();
	}
	store_vcov(model, post_var);

	// ── Marginal posterior of each hyperparameter ────────────────
	//
	// From the weighted sample: mean and SD of the hyperparameter itself
	// (not of its logarithm), and an equal-tailed 95% interval.
	//
	// With a second stage, from the points of both. In a non-Gaussian model
	// these have the weights of the Laplace approximation of p(y | φ), and
	// only the N components have candidates to correct theirs. The correction
	// ρ_k = w_hyper_k / w_k is the ratio of the exact p(y | φ_k) to its Laplace
	// approximation, up to a constant: a smooth function of φ, known at each
	// component with the noise of its own candidates. On M_K (83 binary
	// observations, three smooths, 103,562 candidates) log ρ_k has a weighted
	// SD of 0.16, of which a quadratic function of the standardized
	// coordinates z of φ, without cross terms, leaves 0.10, the noise of the
	// components (a linear one leaves 0.11 and a bias). That function,
	// fitted by least squares with the weights of the components (the number
	// of candidates of a component, hence the precision of its ratio, is
	// proportional to its weight) and evaluated at each point of both sets,
	// multiplies their weights; it is kept within the range of its values at
	// the components, so that it is not extrapolated to the far points of the
	// second set. Against 100,000 draws of Stan on M_K, over 40 seeds (root
	// mean square errors of the three smooth SDs: mean in posterior SDs, SD
	// ratio, upper bound in posterior SDs; then the mean error of the mean).
	// The form of the correction was chosen with a second set of kernel
	// points alone and the balance heuristic:
	//   first set, corrected weights (before)       0.017  0.032  0.161  -0.009
	//   3N kernel points, no correction             0.078  0.053  0.237  -0.075
	//   3N, summaries scaled by the ratio of the
	//     first set's with and without it           0.025  0.032  0.180  -0.005
	//   3N, linear function                         0.032  0.032  0.157  -0.024
	//   3N, quadratic function                      0.024  0.027  0.142  -0.006
	//   8N, quadratic function                      0.020  0.023  0.110  -0.006
	//   the second set as it is, quadratic function 0.013  0.018  0.075  -0.009
	// A model whose components took the weights of their candidates ("A
	// mixture that is no reference"), or whose function cannot be fitted,
	// keeps the summaries of the first set with the corrected weights.
	double sum_w2 = 0;
	for (double v : w) sum_w2 += v * v;
	const double ess = 1.0 / sum_w2;
	model.hyper_names = Array<String>(d, String());
	model.hyper_posterior_mean = Array<double>(d, 0.0);
	model.hyper_posterior_sd = Array<double>(d, 0.0);
	model.hyper_ci_lower = Array<double>(d, 0.0);
	model.hyper_ci_upper = Array<double>(d, 0.0);
	struct HyperSummary { double mean, sd, lower, upper; };
	auto summary = [&](const std::vector<VectorXd> &at, const std::vector<double> &weight, intptr_t c) {
		const HyperCoord &hc = coords[(size_t) c];
		std::vector<std::pair<double, double>> xs;
		double m1 = 0, m2 = 0;
		for (size_t k = 0; k < at.size(); k++)
		{
			if (weight[k] <= 0) continue;
			double v = std::clamp(std::exp(at[k][c]), hc.lower, hc.upper);
			xs.emplace_back(v, weight[k]);
			m1 += weight[k] * v;
			m2 += weight[k] * v * v;
		}
		std::sort(xs.begin(), xs.end());
		return HyperSummary{m1, std::sqrt(std::max(m2 - m1 * m1, 0.0)), weighted_log_quantile(xs, 0.025),
		                    weighted_log_quantile(xs, 0.975)};
	};
	const bool corrected = cand_w.size() > 0 && cand_ess >= RELIABLE_DRAWS_ESS;
	bool use_dense = !dense.empty() && !reweighted;
	double tilt_residual = 0;
	VectorXd tilt;   // coefficients of 1, z_1..z_d, z_1²..z_d²
	if (use_dense && corrected)
	{
		const intptr_t cols = 1 + 2 * d;
		auto row = [&](const VectorXd &z) {
			VectorXd a(cols);
			a[0] = 1.0;
			a.segment(1, d) = z;
			a.segment(1 + d, d) = z.cwiseAbs2();
			return a;
		};
		std::vector<intptr_t> use;
		for (intptr_t k = 0; k < N; k++) if (w_rule[(size_t) k] > 0 && w_hyper[(size_t) k] > 0) use.push_back(k);
		const intptr_t rows = (intptr_t) use.size();
		use_dense = false;
		if (rows >= 4 * cols)
		{
			MatrixXd A(rows, cols);
			VectorXd b(rows), lr(rows);
			for (intptr_t i = 0; i < rows; i++)
			{
				const size_t k = (size_t) use[(size_t) i];
				const double sw = std::sqrt(w_rule[k]);
				lr[i] = std::log(w_hyper[k] / w_rule[k]);
				A.row(i) = sw * row(zs[k]).transpose();
				b[i] = sw * lr[i];
			}
			ColPivHouseholderQR<MatrixXd> qr(A);
			if (qr.rank() == cols)
			{
				tilt = qr.solve(b);
				double lo = std::numeric_limits<double>::infinity(), hi = -lo, sw = 0;
				for (intptr_t i = 0; i < rows; i++)
				{
					const size_t k = (size_t) use[(size_t) i];
					const double v = tilt.dot(row(zs[k]));
					lo = std::min(lo, v);
					hi = std::max(hi, v);
					tilt_residual += w_rule[k] * (lr[i] - v) * (lr[i] - v);
					sw += w_rule[k];
				}
				tilt_residual = std::sqrt(tilt_residual / sw);
				double total = 0;
				for (size_t i = 0; i < dense.w.size(); i++)
					total += dense.w[i] *= std::exp(std::clamp(tilt.dot(row(dense.z[i])), lo, hi));
				use_dense = tilt.allFinite() && total > 0 && std::isfinite(total);
				if (use_dense)
					for (auto &v : dense.w) v /= total;
			}
		}
	}
	for (intptr_t c = 0; c < d; c++)
	{
		const HyperSummary hs = use_dense ? summary(dense.phi, dense.w, c) : summary(phis, w_hyper, c);
		model.hyper_names[c] = coords[(size_t) c].name;
		model.hyper_posterior_mean[c] = hs.mean;
		model.hyper_posterior_sd[c] = hs.sd;
		model.hyper_ci_lower[c] = hs.lower;
		model.hyper_ci_upper[c] = hs.upper;
	}

	model.integration_points = N;
	model.integration_ess = ess;

	// A few dominant weights mean the proposal missed the shape of the
	// posterior (a strongly curved ridge, for instance): say so.
	if (ess < 0.15 * (double) N)
	{
		String warn = String::format(
			"The posterior of the hyperparameters was hard to integrate (effective sample size %.0f of %ld): "
			"credible intervals are less accurate than usual.", ess, (long) N);
		if (!model.fit_warning.empty())
		{
			String both = model.fit_warning;
			both.append(String("\n"));
			both.append(warn);
			warn = both;
		}
		model.fit_warning = warn;
	}

	// ── Diagnostic dump (set the environment variable PHON_DIAG_HYPER=1) ──
	{
		static const bool diag_on = []() {
			const char *e = std::getenv("PHON_DIAG_HYPER");
			return e && e[0] && e[0] != '0';
		}();
		if (diag_on)
		{
			std::fprintf(stderr, "\n=== PHON_DIAG_HYPER: d=%ld N=%ld effective sample size=%.1f%s ===\n",
			             (long) d, (long) N, ess, from.cut ? " (an axis cut: with the t component)" : "");
			std::fprintf(stderr, "log marginal: over phi %.6f (SE %.4g, Pareto k %.3f), candidates %.6f (SE %.4g, Pareto k %.3f)\n",
			             phi_integral.log_mean, phi_integral.se, phi_integral.k, cand_integral.log_mean, cand_integral.se,
			             cand_integral.k);
			if (dense.drawn > 0)
				std::fprintf(stderr, "second stage: %ld points, %ld evaluated, %ld of both sets kept, effective sample size %.1f%s\n",
				             (long) dense.drawn, (long) dense.evaluated, (long) dense.w.size(), dense.ess,
				             use_dense ? "" : "; not used for the summaries");
			if (tilt.size() > 0)
			{
				std::fprintf(stderr, "correction of the weights as a function of z: residual SD %.4f, coefficients", tilt_residual);
				for (intptr_t j = 0; j < tilt.size(); j++) std::fprintf(stderr, " %.4f", tilt[j]);
				std::fprintf(stderr, "\n");
			}
			std::fprintf(stderr, "curvatures (eigenvalues of H, clamped):");
			for (intptr_t j = 0; j < d; j++) std::fprintf(stderr, " %.4g", mode.eigenvalues[j]);
			std::fprintf(stderr, "\naxis ranges in z:");
			for (intptr_t j = 0; j < d; j++)
				std::fprintf(stderr, " [%.2f, %.2f]", axes[j].z0, axes[j].z0 + axes[j].step * (double) (axes[j].pdf.size() - 1));
			std::fprintf(stderr, "\n%-34s %10s %10s | %10s %10s %10s %10s\n", "hyperparameter", "mode", "Laplace sd",
			             "mean", "sd", "2.5%", "97.5%");
			for (intptr_t c = 0; c < d; c++)
			{
				std::fprintf(stderr, "%-34s %10.4f %10.4f | %10.4f %10.4f %10.4f %10.4f\n",
				             std::string(coords[(size_t) c].name.data(), coords[(size_t) c].name.size()).c_str(),
				             std::exp(mode.phi[c]), std::sqrt(mode.Sigma(c, c)),
				             model.hyper_posterior_mean[c], model.hyper_posterior_sd[c], model.hyper_ci_lower[c],
				             model.hyper_ci_upper[c]);
			}
			if (cand_w.size() > 0)
			{
				double worst = 0;
				for (intptr_t j = 0; j < p; j++)
					if (mix_var(j, j) > 0) worst = std::max(worst, std::abs(std::sqrt(post_var(j, j) / mix_var(j, j)) - 1.0));
				std::fprintf(stderr, "correction of the components: %ld candidates, effective sample size %.1f, "
				             "largest change of a posterior SD %.1f%%\n", (long) cand_w.size(), cand_ess, 100.0 * worst);
			}
			std::fprintf(stderr, "mode phi:");
			for (intptr_t c = 0; c < d; c++) std::fprintf(stderr, " %.6g", mode.phi[c]);
			std::fprintf(stderr, "\nT (rows):");
			for (intptr_t r = 0; r < d; r++)
			{
				std::fprintf(stderr, "\n ");
				for (intptr_t c = 0; c < d; c++) std::fprintf(stderr, " %.6g", mode.T(r, c));
			}
			std::fprintf(stderr, "\n");
			if (std::getenv("PHON_DIAG_HYPER")[0] == '2')
			{
				// The posterior without and with the correction of the components.
				for (intptr_t c = 0; c < d; c++)
				{
					double m1 = 0, m2 = 0;
					for (intptr_t k = 0; k < N; k++)
					{
						const double v = w[k] > 0 ? std::clamp(std::exp(phis[k][c]), coords[(size_t) c].lower, coords[(size_t) c].upper) : 0.0;
						m1 += w[k] * v;
						m2 += w[k] * v * v;
					}
					std::fprintf(stderr, "hyper %ld mixture %.8g %.8g corrected %.8g %.8g\n", (long) c + 1, m1,
					             std::sqrt(std::max(m2 - m1 * m1, 0.0)), model.hyper_posterior_mean[c], model.hyper_posterior_sd[c]);
				}
				for (intptr_t j = 0; j < p; j++)
					std::fprintf(stderr, "beta %ld mixture %.8g %.8g corrected %.8g %.8g\n", (long) j + 1, mix_mean[j],
					             std::sqrt(mix_var(j, j)), post_mean[j], std::sqrt(post_var(j, j)));
			}
			if (std::getenv("PHON_DIAG_HYPER")[0] == '2')
				for (intptr_t k = 0; k < N; k++)
				{
					std::fprintf(stderr, "point %ld w %.6g w_hyper %.6g phi", (long) k, w[k], w_hyper[(size_t) k]);
					for (intptr_t c = 0; c < d; c++) std::fprintf(stderr, " %.6g", phis[k][c]);
					std::fprintf(stderr, "\n");
				}
			std::fprintf(stderr, "=== end PHON_DIAG_HYPER ===\n\n");
		}
	}

	// ── Log marginal likelihood ──────────────────────────────────
	//
	// log p(y) = −f(φ*) + log ∫ p̃(y, φ) / p̃(y, φ*) dφ (fix batch 24, audit
	// A6-F7): the integral is |det T| times the mean of the N importance
	// ratios above before they were normalised, every point that failed or
	// fell outside the box counted as 0 (importance_log_mean, which gives its
	// Monte Carlo error). Until batch 24 it was the Laplace approximation at
	// the mode, −f(φ*) + (d/2) log 2π − ½ log|H|, which is kept if the
	// importance sum is not finite.
	//
	// Other families: p̃(y, φ_k) itself is the Laplace approximation of
	// ∫ p(y, β | φ_k) dβ, and the candidates of the correction above
	// estimate the ratio of the two: the mean of r over the candidates of
	// component k is ∫ p(y, β | φ_k) dβ / [p(y, β̂_k | φ_k) (2π)^{p/2} |Σ_k|^{1/2}],
	// whatever the shift of the proposal, and the sum of the raw weights W is
	// Σ_k w_k r̄_k. Its logarithm is added (with its Monte Carlo error) when
	// there are candidates.
	{
		const double log_det_T = std::log(std::abs(mode.T.determinant()));
		double se2 = phi_integral.se * phi_integral.se;
		if (std::isfinite(phi_integral.log_mean))
		{
			model.log_marginal = -mode.nlp + phi_integral.log_mean + log_det_T;
			if (std::isfinite(cand_integral.log_mean))
			{
				model.log_marginal += cand_integral.log_mean;
				se2 += cand_integral.se * cand_integral.se;
			}
			model.log_marginal_se = std::sqrt(se2);
		}
		else
		{
			model.log_marginal = -mode.nlp + 0.5 * (double) d * std::log(2.0 * M_PI)
			                     - 0.5 * mode.eigenvalues.array().log().sum();
			model.log_marginal_se = 0.0;
		}
	}

	// ── WAIC and LOO ─────────────────────────────────────────────
	//
	// From S draws of the posterior, each with the dispersion of its
	// component, so that the hyperparameter uncertainty reaches the pointwise
	// likelihoods. Gaussian family: each component gets its share of the
	// draws (largest remainders). Other families: the draws are resampled
	// from the weighted candidates above (systematic resampling), i.e. from
	// the posterior itself rather than from its Gaussian approximations,
	// whose tails matter here: on the kyphosis data, components with little
	// smoothing put draws where the fit separates the data, and p_WAIC came
	// out at 22 against Stan's 13.
	// Without draws first (fix batch 25b, audit A6-F5): the cavity of each row
	// at each component (waic_loo_from_moments, in mixed_model.cpp), with the
	// component weights of the hyperparameters (corrected by the candidates).
	// Non-Gaussian families: the moments of η kept by the points; Gaussian:
	// computed when they are wanted, η ~ N(Xβ_k, x_i'Σ_k x_i), unless that costs
	// more than GAM_LOO_OPERATIONS (then, and if anything is missing, the draws).
	// The observations whose removal moves the posterior of the hyperparameters
	// beyond the points of the rule are integrated again without them (LooRowOut).
	bool without_draws = false;
	const bool gauss = model.family == "gaussian";
	LooRowOut row_out;
	double log_ml_full = 0;
	if (without_row && std::isfinite(phi_integral.log_mean) && std::isfinite(phi_integral.se))
	{
		// log p(y) for the evaluation f of the hyperparameters and its mode m: |det T| times the mean of the
		// ratios over the points of the proposal, as for the log marginal likelihood above, with more points.
		// Without the factor of the candidates (cand_integral) outside the Gaussian family: it is the same
		// with and without the row, within its noise.
		const intptr_t POINTS = gauss ? 2048 : 512;
		auto log_integral = [&, d, POINTS](const HyperEval &f, const HyperMode &m, int threads, double &log_ml, double &se) {
			const HyperProposal q(f, m);
			const std::vector<VectorXd> z = q.draw(POINTS, gam_rule_seed(), gam_rule_seed() + 2u);
			std::vector<double> lr((size_t) POINTS, -std::numeric_limits<double>::infinity());
			for_each_index(threads, POINTS, [&](intptr_t k) {
				const double at = q.density(z[(size_t) k]), v = f(m.phi + m.T * z[(size_t) k], false).nlp;
				if (at > 0 && std::isfinite(v)) lr[(size_t) k] = m.nlp - v - std::log(at);
			});
			const ImportanceMean im = importance_log_mean(lr, POINTS);
			log_ml = -m.nlp + im.log_mean + std::log(std::abs(m.T.determinant()));
			se = im.se;
			return std::isfinite(log_ml) && std::isfinite(se);
		};
		row_out.threads = density_threads;
		row_out.least = 0.5;
		row_out.begin = [&, log_integral]() {
			double se = 0;
			try
			{
				if (log_integral(eval, mode, density_threads, log_ml_full, se)) return se;
			}
			catch (const std::exception &) {}
			return std::numeric_limits<double>::infinity();
		};
		// The factorisation without the row, then the evaluations of the density; one more integral for the data.
		const double evals = (double) POINTS + 2.0 * (double) (d * d) + 80.0 * (double) d + 100.0;
		row_out.most = (intptr_t) std::max(LOO_AGAIN_NANOSECONDS / (4.0 * (double) n * (double) (p * p) + evals * eval_cost) - 1.0, 1.0);
		row_out.value = [&, log_integral](intptr_t i, double dist, int threads, double &elpd, double &se) {
			try
			{
				const HyperEval f = without_row(i);
				auto nlp = [&](const VectorXd &phi) { return f(phi, false).nlp; };
				VectorXd start = mode.phi;
				if (gauss)
				{
					// Without the row, the residual sum of squares falls by dist² σ²: where the search starts.
					start[d - 1] += 0.5 * std::log(std::max(1.0 - dist * dist / (double) n, 0.05));
				}
				else
				{
					// Without an outlier the dispersion is smaller: θ and φ larger, σ smaller.
					const bool student = model.family == "student";
					const intptr_t j = student ? d - 2 : d - 1;
					double best = nlp(start);
					for (double shift : {0.5, 1.0, 1.5, 2.0, 3.0})
					{
						VectorXd moved = mode.phi;
						moved[j] += student ? -0.5 * shift : shift;
						const double v = nlp(moved);
						if (!(v < best)) break;
						best = v;
						start = moved;
					}
				}
				const HyperMode m = hyper_find_mode(nlp, start, 0.02, box);
				double without = 0;
				if (!log_integral(f, m, threads, without, se)) return false;
				elpd = log_ml_full - without;
				return true;
			}
			catch (const std::exception &) { return false; }
		};
	}
	const LooRowOut *const rows_again = row_out.value ? &row_out : nullptr;
	{
		const bool has_off = !offset.empty();
		Map<const VectorXd> off(has_off ? offset.data() : nullptr, has_off ? n : 0);
		intptr_t n_pos = 0;
		for (intptr_t k = 0; k < N; k++) if (w_hyper[(size_t) k] > 0) n_pos++;
		bool ok = !gauss || (double) n_pos * (double) n * (double) p * (double) p <= GAM_LOO_OPERATIONS;
		std::vector<VectorXd> em((size_t) N), ev((size_t) N), sw((size_t) N), ld((size_t) N);
		for (intptr_t k = 0; k < N && ok; k++)
		{
			if (!(w_hyper[(size_t) k] > 0)) continue;
			HyperPoint &pt = pts[(size_t) k];
			VectorXd lt = VectorXd::Zero(2);
			if (model.family == "gaussian" || model.family == "negbin" || model.family == "beta" || model.family == "student")
				lt[0] = std::log(pt.disp[0]);
			if (model.family == "student") lt[1] = std::log(pt.disp[1]);
			ld[(size_t) k] = lt;
			if (gauss) continue;   // gaussian_moments below
			if (pt.eta_var.size() == n && pt.eta_mean.size() == n && pt.site_w.size() == n)
			{
				em[(size_t) k] = std::move(pt.eta_mean);
				ev[(size_t) k] = std::move(pt.eta_var);
				sw[(size_t) k] = std::move(pt.site_w);
			}
			else
				ok = false;
		}
		// One s(g, bs=re) term and nothing else smooth (binomial, Poisson,
		// negative binomial): the level effects integrated over as in the mixed
		// models, so that the model gives what (1|g) gives (the cavity
		// linearises the other rows of a level, which is off with few rows per
		// level). Each row must have one non-zero column of the term (its
		// level); the prior precision of the level effects must be the same
		// for every level.
		if (ok && beta_prior && ranges.size() == 1 && ranges[0].basis == "re" && ranges[0].col_start == n_parametric
		    && ranges[0].col_start + ranges[0].col_count == p
		    && (model.family == "binomial" || model.family == "poisson" || model.family == "negbin"))
		{
			OneReTerm re;
			const intptr_t c0 = ranges[0].col_start, J = ranges[0].col_count, pf = n_parametric;
			re.J = J;
			re.Xp = X.leftCols(pf);
			if (has_off) re.offset = off;
			re.level.assign((size_t) n, -1);
			re.z = VectorXd::Zero(n);
			bool fits = true;
			for (intptr_t i = 0; i < n && fits; i++)
				for (intptr_t j = 0; j < J; j++)
				{
					const double v = X(i, c0 + j);
					if (v == 0.0) continue;
					if (re.level[(size_t) i] >= 0) { fits = false; break; }
					re.level[(size_t) i] = j;
					re.z[i] = v;
				}
			for (intptr_t i = 0; i < n && fits; i++) fits = re.level[(size_t) i] >= 0;
			if (fits)
			{
				re.beta.resize((size_t) N);
				re.u.resize((size_t) N);
				re.vcov.resize((size_t) N);
				re.precision.assign((size_t) N, 0.0);
				VectorXd zero = VectorXd::Zero(p);
				for (intptr_t k = 0; k < N && fits; k++)
				{
					if (!(w_hyper[(size_t) k] > 0)) continue;
					const HyperPoint &pt = pts[(size_t) k];
					const MatrixXd V = pt.covariance();
					if (V.rows() != p) { fits = false; break; }
					re.beta[(size_t) k] = pt.beta.head(pf);
					re.u[(size_t) k] = pt.beta.segment(c0, J);
					re.vcov[(size_t) k] = V.topLeftCorner(pf, pf);
					// −2 [log p(e_j | φ) − log p(0 | φ)]: the precision of level j.
					const double base = beta_prior(phis[(size_t) k], zero);
					for (intptr_t j : {(intptr_t) 0, J - 1})
					{
						VectorXd e = zero;
						e[c0 + j] = 1.0;
						const double prec = -2.0 * (beta_prior(phis[(size_t) k], e) - base);
						if (j == 0) re.precision[(size_t) k] = prec;
						else if (!(std::abs(prec - re.precision[(size_t) k]) <= 1e-9 * std::abs(prec))) fits = false;
					}
					if (!(re.precision[(size_t) k] > 0)) fits = false;
				}
			}
			if (fits)
			{
				const VectorXd phi0 = phis[0];
				re.log_prior = [&, phi0, p, pf](const VectorXd &b) {
					VectorXd full = VectorXd::Zero(p);
					full.head(pf) = b;
					return beta_prior(phi0, full);
				};
				// beta_prior may keep the smoothing parameters of its last φ: called
				// once with phi0 first, it only reads them on the threads below.
				re.log_prior(VectorXd::Zero(pf));
				without_draws = waic_loo_one_re_term(model, w_hyper, w_rule, em, ev, sw, ld, VectorXd(y), re, density_threads, rows_again);
			}
		}
		// The cavity rests on the normal approximation of β given φ. Where the
		// importance sampler above found it far off (effective sample size of
		// its candidates below half their number: a small binary sample with
		// little smoothing), the draws from its candidates, which are draws of
		// the posterior itself, give the better WAIC and LOO (kyphosis, 83
		// rows: WAIC 1.6 below Stan's with the cavity, 0.7 above with the
		// draws).
		const bool far_from_normal = cand_w.size() > 0 && cand_ess < 0.5 * (double) cand_w.size();
		if (ok && !without_draws && !far_from_normal)
		{
			// Gaussian: Var(η_i) = x_i'Σ_k x_i = 2 x_i'H x_i, H the lower triangle
			// of Σ_k with half its diagonal, by blocks of rows that fit in the
			// cache; one point per thread, and only the moments of the points in
			// hand are held.
			LooMoments gaussian_moments;
			if (gauss)
				gaussian_moments = [&](intptr_t k, VectorXd &mean, VectorXd &var) {
					const HyperPoint &pt = pts[(size_t) k];
					MatrixXd H = pt.covariance();
					if (H.rows() != p) return;   // no moments: the draws
					H.diagonal() *= 0.5;
					mean.noalias() = X * pt.beta;
					if (has_off) mean += off;
					var.resize(n);
					constexpr intptr_t BLOCK = 256;
					MatrixXd XH;
					for (intptr_t r = 0; r < n; r += BLOCK)
					{
						const intptr_t b = std::min(BLOCK, n - r);
						const MatrixXd Xb = X.middleRows(r, b);
						XH.noalias() = Xb * H.triangularView<Lower>();
						var.segment(r, b) = 2.0 * XH.cwiseProduct(Xb).rowwise().sum();
					}
				};
			without_draws = waic_loo_from_moments(model, w_hyper, std::move(em), std::move(ev), std::move(sw), ld, VectorXd(y),
			                                      gaussian_moments, density_threads, rows_again);
		}
	}
	if (!without_draws)
	{
		constexpr int S = 1000;
		Family fam = Family::from_name(model.family);
		const bool has_off = !offset.empty();
		Map<const VectorXd> off(has_off ? offset.data() : nullptr, has_off ? n : 0);
		std::vector<double> loglik_matrix((size_t) n * S);
		auto pointwise = [&](int s, intptr_t k, const VectorXd &b) {
			VectorXd eta = X * b;
			if (has_off) eta += off;
			VectorXd mu = fam.linkinv(eta);
			for (intptr_t i = 0; i < n; i++)
				loglik_matrix[(size_t) i * S + s] = pointwise_loglik_at(y[i], eta[i], mu[i], model.family, pts[k].disp);
		};
		bool ok = true;
		int s = 0;
		if (cand_w.size() > 0)
		{
			const intptr_t T = cand_w.size();
			double acc = cand_w[0];
			intptr_t c = 0;
			for (; s < S; s++)
			{
				double u = ((double) s + 0.5) / (double) S;
				while (acc < u && c < T - 1) acc += cand_w[++c];
				pointwise(s, cand_comp[(size_t) c], cand_beta.row(c).transpose());
			}
		}
		else
		{
			std::vector<int> share((size_t) N, 0);
			{
				std::vector<std::pair<double, intptr_t>> rem;
				int given = 0;
				for (intptr_t k = 0; k < N; k++)
				{
					double exact = w[k] * S;
					share[k] = (int) std::floor(exact);
					given += share[k];
					rem.emplace_back(exact - share[k], k);
				}
				std::sort(rem.begin(), rem.end(), [](auto &a, auto &b) { return a.first > b.first; });
				for (size_t i = 0; given < S && i < rem.size(); i++, given++) share[rem[i].second]++;
			}
			NormalStream normal_draw(12345u);
			for (intptr_t k = 0; k < N && ok; k++)
			{
				if (share[k] == 0) continue;
				LLT<MatrixXd> chol(pts[k].covariance());
				if (chol.info() != Eigen::Success) { ok = false; break; }
				for (int r = 0; r < share[k]; r++, s++)
				{
					VectorXd zd(p);
					for (intptr_t j = 0; j < p; j++) zd[j] = normal_draw();
					pointwise(s, k, means[k] + chol.matrixL() * zd);
				}
			}
		}
		if (ok && s == S)
		{
			compute_waic_from_loglik(model, loglik_matrix, n, S);
			compute_loo_from_loglik(model, loglik_matrix, n, S);
			if (rows_again) loo_rows_again(model, *rows_again);
		}
	}

	// The mixture the table summarises, for the post hoc functions and
	// predict() (audit A7-F9): the components of positive weight, over every
	// coefficient (the basis coefficients of the smooths included), and the
	// table's mean and covariance (model.beta, model.vcov) to which its CDF is
	// moved and rescaled (`rescaled`), with the draws that give the shape of
	// the posterior (below). For the posterior predictive check,
	// the dispersion and the smoothing parameters of each component, and the
	// weights that the summaries of the hyperparameters use. Last, since the
	// covariances between the levels of a random smooth are left out here
	// (ComponentCovariances) and every step above needs whole matrices.
	{
		const int n_disp = model.is_student() ? 2 : (model.is_gaussian() || model.is_negbin() || model.is_beta()) ? 1 : 0;
		PosteriorForm pf;
		pf.kind = "mixture";
		pf.rescaled = true;
		pf.dim = p;
		pf.cov = ComponentCovariances(smooth_levels(ranges, p));
		pf.cov.reserve(N);
		for (intptr_t k = 0; k < N; k++)
		{
			if (w[k] <= 0) continue;
			pf.ncomp++;
			pf.weight.push_back(w[k]);
			for (intptr_t j = 0; j < p; j++) pf.mean.push_back(means[k][j]);
			pf.cov.append(pts[k].covariance());
			pts[k].drop_covariance();
			if (cand_w.size() > 0) pf.hyper_weight.push_back(w_hyper[k]);
			for (int j = 0; j < n_disp; j++) pf.disp.push_back(pts[k].disp[j]);
			pf.log_lambda.insert(pf.log_lambda.end(), pts[k].log_lambda.begin(), pts[k].log_lambda.end());
		}

		// The rescaled mixture keeps the mean and the SD of the corrected
		// posterior but not its skewness, which comes from the candidates of
		// the correction, for every linear function l'β: the coefficients (fix
		// batch 26, audit A5b-F7), the curves of the smooths, the predictions
		// and the post hoc functions (2026-12-23). See posterior_distribution in
		// emmeans.hpp. Against Stan (100,000 draws), for the 95% bounds of the
		// three curves and of the fitted values of M_K (83 binary observations,
		// test/statistics/bayesian/test_gam.phon), the root mean square gaps are
		// 0.13, 0.11, 0.27 and 0.16 posterior SD with the rescaled mixture
		// alone, 0.05, 0.07, 0.10 and 0.07 with all the candidates.
		//
		// A sample of them is kept (make_shape_draws in hyper_rule.hpp). Each is kept with a
		// probability proportional to the larger of its two weights, so that
		// neither of the two distributions rests on a few draws with a large
		// weight. On M_K (103,562 candidates), the bounds of the curves, the
		// fitted values and the coefficients move from one sample to the next
		// by 0.07 to 0.13 SD with 1000 draws, 0.05 to 0.07 with 2000, 0.03 to
		// 0.05 with 4000 and 0.02 to 0.04 with 8000; with a sample that
		// ignores the weights, by 0.04 to 0.17 SD, whatever its size.
		// SHAPE_VALUES bounds the size of a model with up to 500 coefficients
		// (4 MB in memory, 5.3 MB in a file). Beyond, MIN_SHAPE_DRAWS are kept,
		// since fewer would add more noise than they remove error (a binary GAM
		// with 303 coefficients: 0.02 to 0.04 SD with 2000 draws, 0.03 to 0.07
		// with 1000); from 1000 coefficients on, vcov takes more room.
		if (cand_w.size() > 0 && cand_base.size() == cand_w.size())
		{
			std::mt19937_64 rng(gam_rule_seed() + 2u);
			const double u = std::ldexp((double) (rng() >> 11), -53);
			pf.draws = make_shape_draws(cand_beta, cand_w, cand_base, post_mean, post_var, u);
		}
		model.posterior = std::move(pf);
	}

	// The median, the interval and pd of the parametric coefficients, from
	// the same distribution as those of any other linear function.
	{
		std::vector<double> l((size_t) p, 0.0);
		for (intptr_t j = 0; j < p_par; j++)
		{
			l[(size_t) j] = 1.0;
			const PosteriorDistribution dist = posterior_distribution(model, l.data(), p);
			l[(size_t) j] = 0.0;
			const auto q = dist.quantiles({0.025, 0.5, 0.975});
			model.ci_lower[j] = q[0];
			model.posterior_median[j] = q[1];
			model.ci_upper[j] = q[2];
			model.pd[j] = dist.probability_of_direction();
		}
	}

	model.estimation = Estimation::Bayesian;
	model.priors = priors;
}


// Evaluate GCV score for a given smoothing parameter λ.
// Returns {gcv_score, edf, rss} for the penalized OLS:
//   β̂(λ) = (X'X + λS)⁻¹ X'y
//   GCV(λ) = n · RSS(λ) / (n − edf(λ))²
//   edf(λ) = tr(X (X'X + λS)⁻¹ X') = tr((X'X + λS)⁻¹ X'X)
//
static std::tuple<double, double, double>
gcv_score(const Matrix<double> &XtX, const ColVector<double> &Xty,
          const Matrix<double> &Sm, const Matrix<double> &Xm,
          const ColVector<double> &ym, double lambda, intptr_t n, intptr_t p)
{
	using namespace Eigen;

	// Penalized normal equations: (X'X + λS) β = X'y
	MatrixXd M = XtX + lambda * Sm;
	LLT<MatrixXd> llt(M);
	if (llt.info() != Eigen::Success)
	{
		// Fallback to LDLT for near-singular cases
		LDLT<MatrixXd> ldlt(M);
		VectorXd beta = ldlt.solve(Xty);
		VectorXd resid = ym - Xm * beta;
		double rss = resid.squaredNorm();
		// EDF via trace: solve M Z = X'X, edf = tr(Z)
		MatrixXd Z = ldlt.solve(XtX);
		double edf = Z.trace();
		double denom = (double)n - edf;
		double gcv = (denom > 0.5) ? (double)n * rss / (denom * denom) : 1e30;
		return {gcv, edf, rss};
	}

	VectorXd beta = llt.solve(Xty);
	VectorXd resid = ym - Xm * beta;
	double rss = resid.squaredNorm();

	// EDF: solve M Z = X'X, then edf = tr(Z)
	MatrixXd Z = llt.solve(XtX);
	double edf = Z.trace();

	double denom = (double)n - edf;
	double gcv = (denom > 0.5) ? (double)n * rss / (denom * denom) : 1e30;

	return {gcv, edf, rss};
}


// The label of a smooth term in messages: the one fit() gives it, or one
// built from its fields.
static String range_label(const SmoothColumnRange &sr)
{
	if (!sr.label.empty()) return sr.label;
	String l(sr.basis == "te" ? "te(" : sr.basis == "ti" ? "ti(" : "s(");
	l.append(sr.variable);
	if (sr.basis == "fs")
	{
		l.append(", ");
		l.append(sr.factor);
		l.append(", bs=fs)");
	}
	else if (sr.basis == "re")
	{
		if (sr.by.empty()) l.append(", bs=re)");
		else { l.append("):"); l.append(sr.by); }
	}
	else l.append(")");
	return l;
}

static std::string join_names(const std::vector<std::string> &names)
{
	std::string out;
	for (size_t k = 0; k < names.size(); k++)
	{
		if (k) out += (k + 1 == names.size()) ? " and " : ", ";
		out += names[k];
	}
	return out;
}

// Smoothing parameters that ended on a bound of the search (audit A4-F11,
// item 2), checked on the criterion `score` (smaller is better) at the
// selected log10(λ) values ll, after a frequentist search:
//   - on the lower bound with the criterion still decreasing beyond it (a
//     step of 0.25 outwards, by more than 1e-8 relative) and the fit moving
//     with it (the linear predictor by more than 1e-5 of its spread), the
//     search was cut short: the optimum is a wigglier curve than the bound
//     allows, and the fit returned is not the selected model. A smooth
//     already at its unpenalized fit is not flagged (the fit no longer
//     depends on λ there). A warning, and the fit is not
//     well identified (the one-sided test of ν on its bound in the Student-t
//     GAM). With the penalties scaled as mgcv's and the response of a
//     Student-t GAM rescaled (penalized_glm), this should not happen for a
//     reason of units.
//   - on the upper bound: a straight line (the null space of the penalty)
//     is a legitimate estimate. For a random-effect smooth it means that its
//     variance is estimated as zero: a note, in the words of the mixed
//     models' boundary fits, and the fit stays well identified (frequentist
//     fits only: zero_note).
// A Bayesian fit is checked in the same way at the posterior mode of the
// hyperparameters (fix batch 19), on its negative log posterior (see
// penalized_glm_core): beyond the bound of the search the likelihood of the
// smoothing parameter is held at its value on the bound, so that the
// posterior of the smooth's standard deviation continues as its prior.
struct BoundTrial
{
	double score = std::numeric_limits<double>::quiet_NaN();
	Eigen::VectorXd eta;   // linear predictor at the rows of the fit (without the offset)
};

static void check_lambda_bounds(Model &model, const std::vector<SmoothColumnRange> &ranges, const PenaltySet &pen,
                                const std::vector<double> &ll,
                                const std::function<BoundTrial(const std::vector<double> &)> &trial,
                                bool ratio_criterion, bool zero_note = true)
{
	if (pen.blocks.size() != ranges.size()) return;
	std::vector<std::string> cut, zero;
	double v0 = std::numeric_limits<double>::quiet_NaN();
	BoundTrial t0;
	for (size_t b = 0; b < pen.blocks.size(); b++)
	{
		auto &blk = pen.blocks[b];
		auto &sr = ranges[b];
		const String lab = range_label(sr);
		bool all_upper = blk.count > 0;
		for (intptr_t m = blk.first; m < blk.first + blk.count; m++)
		{
			if (ll[(size_t) m] < LOG_LAMBDA_MAX - 1e-9) all_upper = false;
			if (ll[(size_t) m] > LOG_LAMBDA_MIN + 1e-9) continue;
			if (std::isnan(v0)) { t0 = trial(ll); v0 = t0.score; }
			std::vector<double> out = ll;
			out[(size_t) m] = LOG_LAMBDA_MIN - 0.25;
			const BoundTrial t1 = trial(out);
			const double v1 = t1.score;
			// GCV is a ratio in the units of the response squared (it is tiny
			// for a response that the smooth nearly interpolates): relative
			// tolerance. REML and UBRE are on the scale of a log-likelihood.
			const double tol = ratio_criterion ? 1e-8 * std::abs(v0) : 1e-8 * (1.0 + std::abs(v0));
			// Stopping at the bound only matters if the fit would move beyond
			// it: the RMS change of the linear predictor at the rows of the fit
			// over 0.25 decade, relative to the RMS of the centred linear
			// predictor, must exceed 1e-5. A smooth that is already at its
			// unpenalized fit (EDF at its maximum, typically a response with
			// very little noise, which the criterion keeps "improving" in the
			// last digits) moves by about 1e-7 and is not flagged. (The EDF at
			// the bound is not used: it can stay below its maximum for
			// directions of the basis that the data do not reach, which no
			// smoothing parameter changes.)
			bool moves = false;
			if (t0.eta.size() > 0 && t1.eta.size() == t0.eta.size() && t1.eta.allFinite())
			{
				const double c = t0.eta.mean();
				const double ref = std::sqrt((t0.eta.array() - c).square().mean());
				const double d = std::sqrt((t1.eta - t0.eta).array().square().mean());
				moves = ref > 0 ? d > 1e-5 * ref : d > 0;
			}
			if (std::isfinite(v0) && std::isfinite(v1) && v1 < v0 - tol && moves)
			{
				std::string name(lab.data(), (size_t) lab.size());
				if (blk.count > 1 && (size_t) (m - blk.first) < sr.margins.size())
				{
					auto &mg = sr.margins[(size_t) (m - blk.first)];
					name += " (along " + std::string(mg.data(), (size_t) mg.size()) + ")";
				}
				cut.push_back(name);
			}
		}
		// A random smooth (bs=fs) has two or three variances: zero when all are.
		if (zero_note && (sr.basis == "re" || sr.basis == "fs") && all_upper)
			zero.emplace_back(lab.data(), (size_t) lab.size());
	}
	if (!cut.empty())
	{
		const bool pl = cut.size() > 1;
		std::string msg = "The smoothing parameter" + std::string(pl ? "s of " : " of ") + join_names(cut) +
		                  (pl ? " stopped" : " stopped") + " on the lower bound of the search although the smoothing "
		                  "criterion still decreases beyond it: the search could not reach the optimum, so " +
		                  (pl ? "these terms are" : "this term is") + " smoother than the data call for, and the "
		                  "estimates, standard errors and tests are not those of the selected model.";
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(String(msg.data(), (intptr_t) msg.size()));
		model.well_identified = false;
	}
	if (!zero.empty())
	{
		const bool pl = zero.size() > 1;
		std::string msg = "Boundary (singular) fit: the standard deviation of the random-effect smooth" +
		                  std::string(pl ? "s " : " ") + join_names(zero) + (pl ? " is" : " is") +
		                  " estimated as zero (smoothing parameter on the upper bound of the search). The optimum "
		                  "lies on the boundary of the parameter space: the model without " +
		                  (pl ? "these terms" : "this term") + " fits the data as well.";
		if (pl) msg.replace(msg.find(" is estimated"), 3, " are");
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(String(msg.data(), (intptr_t) msg.size()));
	}
}

// A fit whose effective degrees of freedom are not finite, negative or above
// the number of coefficients, or whose criterion is not finite, is not a fit
// (audit A4-F1: an aliased design gave a total EDF of 1e14 and was reported
// as converged). fit() refuses aliased designs before the search; this is
// the last line of defence.
static void check_penalized_fit(double edf_total, intptr_t p, const Array<Model::SmoothResult> &terms, double score,
                                bool score_expected)
{
	bool bad = !std::isfinite(edf_total) || edf_total < -1e-6 || edf_total > (double) p * (1.0 + 1e-8) + 1e-6;
	for (intptr_t i = 0; i < terms.size(); i++)
		if (!std::isfinite(terms[i].edf)) bad = true;
	if (score_expected && !(std::isfinite(score) && std::abs(score) < 1e29)) bad = true;
	if (bad)
	{
		throw error("Internal error: the penalized fit is degenerate (total effective degrees of freedom %, for % "
		            "coefficients; criterion %). The model is probably not identifiable from the data; please "
		            "report this", edf_total, p, score);
	}
}

// ── Block structure of random smooths ──────────────────────────────
//
// A random smooth s(x, g, bs=fs) (and a random effect s(g, bs=re)) gives each
// level of g its own columns, and a row of X has non-zero entries only in the
// columns of its own level: X'X restricted to the term is block diagonal, one
// block of K columns per level. With these columns first, the triangular
// factor of X is block-arrow shaped: a K × K triangle per level, the coupling
// of each level with the other columns, and a triangle for the other columns
// (the "rest"); and the penalties of these terms are diagonal. Both QR
// factorisations of the fit can then be made level by level: a small QR of
// each level's rows on its own K columns, whose leftover rows (on the rest
// columns only) are stacked with the rows of the rest and factorised once.
// The result is the same factor (Householder transformations are orthogonal
// whatever their order), at a fraction of the cost when the levels hold most
// of the columns: about 2nK(K + p_r) + 2n p_r² operations for X instead of
// 2np², and much less than the dense stacked QR of [R; √λ₁E₁; ...] at each λ.
//
// Several such terms can be grouped only if no row touches two of them (a
// random smooth by a factor, s(x, g, by=w, bs=fs), gives two ranges whose
// rows are disjoint; a random smooth of speakers and one of words cross):
// the largest terms are taken first, and a term whose rows meet those of a
// term already taken stays with the rest.
struct BlockPlan
{
	bool active = false;
	intptr_t p = 0, pF = 0, pR = 0;        // all columns, grouped columns (first), the rest
	std::vector<intptr_t> perm;            // new column → old column
	std::vector<intptr_t> inv;             // old column → new column
	std::vector<intptr_t> gstart, gsize;   // the groups, in the new order: [gstart, gstart + gsize)
	std::vector<int> row_group;            // row of X → its group, or −1 (no grouped column)
	std::vector<char> pen_grouped;         // penalty m acts on grouped columns (it is then diagonal)
};

static bool penalty_is_diagonal(const Eigen::MatrixXd &S)
{
	return (S - Eigen::MatrixXd(S.diagonal().asDiagonal())).cwiseAbs().maxCoeff() == 0.0 && S.diagonal().minCoeff() >= 0.0;
}

static BlockPlan make_block_plan(const Eigen::Ref<const Eigen::MatrixXd> &X, const PenaltySet &pen)
{
	BlockPlan bp;
	const intptr_t n = X.rows(), p = X.cols();
	std::vector<size_t> cand;
	for (size_t b = 0; b < pen.blocks.size(); b++)
	{
		auto &blk = pen.blocks[b];
		bool diag = blk.count > 0;
		for (intptr_t m = blk.first; m < blk.first + blk.count && diag; m++) diag = penalty_is_diagonal(pen.penalties[(size_t) m].S);
		if (diag) cand.push_back(b);
	}
	if (cand.empty()) return bp;
	std::stable_sort(cand.begin(), cand.end(), [&](size_t a, size_t b) {
		return pen.penalties[(size_t) pen.blocks[a].first].col_count > pen.penalties[(size_t) pen.blocks[b].first].col_count;
	});
	std::vector<int> row_group((size_t) n, -1);
	std::vector<std::vector<intptr_t>> groups;   // old columns of each group
	std::vector<char> block_taken(pen.blocks.size(), 0);
	for (size_t b : cand)
	{
		auto &pm = pen.penalties[(size_t) pen.blocks[b].first];
		const intptr_t cs = pm.col_start, cc = pm.col_count;
		std::vector<intptr_t> parent((size_t) cc);
		std::iota(parent.begin(), parent.end(), 0);
		std::function<intptr_t(intptr_t)> find = [&](intptr_t a) {
			while (parent[(size_t) a] != a) a = parent[(size_t) a] = parent[(size_t) parent[(size_t) a]];
			return a;
		};
		std::vector<intptr_t> row_first((size_t) n, -1);
		bool conflict = false;
		for (intptr_t i = 0; i < n && !conflict; i++)
		{
			for (intptr_t c = 0; c < cc; c++)
			{
				if (X(i, cs + c) == 0.0) continue;
				if (row_group[(size_t) i] >= 0) { conflict = true; break; }
				if (row_first[(size_t) i] < 0) row_first[(size_t) i] = c;
				else parent[(size_t) find(c)] = find(row_first[(size_t) i]);
			}
		}
		if (conflict) continue;
		std::map<intptr_t, std::vector<intptr_t>> comp;
		for (intptr_t c = 0; c < cc; c++) comp[find(c)].push_back(cs + c);
		bool small = true;
		for (auto &kv : comp) small = small && kv.second.size() <= 64;
		if (!small) continue;
		std::map<intptr_t, int> id;
		for (auto &kv : comp)
		{
			id[kv.first] = (int) groups.size();
			groups.push_back(kv.second);
		}
		for (intptr_t i = 0; i < n; i++)
			if (row_first[(size_t) i] >= 0) row_group[(size_t) i] = id[find(row_first[(size_t) i])];
		block_taken[b] = 1;
	}
	intptr_t pF = 0;
	for (auto &g : groups) pF += (intptr_t) g.size();
	// Only worth it when the groups hold a good part of the columns.
	if (pF < 50 || 4 * pF < p) return bp;
	bp.p = p;
	bp.pF = pF;
	bp.pR = p - pF;
	std::vector<char> grouped((size_t) p, 0);
	for (auto &g : groups)
	{
		bp.gstart.push_back((intptr_t) bp.perm.size());
		bp.gsize.push_back((intptr_t) g.size());
		for (intptr_t c : g) { bp.perm.push_back(c); grouped[(size_t) c] = 1; }
	}
	for (intptr_t c = 0; c < p; c++) if (!grouped[(size_t) c]) bp.perm.push_back(c);
	bp.inv.assign((size_t) p, 0);
	for (intptr_t j = 0; j < p; j++) bp.inv[(size_t) bp.perm[(size_t) j]] = j;
	bp.row_group = std::move(row_group);
	bp.pen_grouped.assign((size_t) pen.size(), 0);
	for (size_t b = 0; b < pen.blocks.size(); b++)
		if (block_taken[b])
			for (intptr_t m = pen.blocks[b].first; m < pen.blocks[b].first + pen.blocks[b].count; m++) bp.pen_grouped[(size_t) m] = 1;
	bp.active = true;
	return bp;
}

// Rows of a tall least-squares problem on q columns, factorised in chunks:
// R (at most q rows, upper triangular) and Q'z of the rows added, and the sum
// of squares r0 of the part of z outside the column space.
struct TallAccumulator
{
	intptr_t q = 0, chunk = 0, used = 0;
	Eigen::MatrixXd R, buf;
	Eigen::VectorXd f, bz;
	double r0 = 0;

	explicit TallAccumulator(intptr_t q_) : q(q_), chunk(std::max<intptr_t>(4 * q_, 1024))
	{
		R.resize(0, q);
		f.resize(0);
		buf.resize(chunk, q);
		bz.resize(chunk);
	}
	void flush()
	{
		using namespace Eigen;
		if (used == 0) return;
		const intptr_t m = R.rows();
		MatrixXd M(m + used, q);
		VectorXd rhs(m + used);
		M.topRows(m) = R;
		M.bottomRows(used) = buf.topRows(used);
		rhs.head(m) = f;
		rhs.tail(used) = bz.head(used);
		HouseholderQR<MatrixXd> qr(M);
		const intptr_t k = std::min(m + used, q);
		VectorXd t = qr.householderQ().adjoint() * rhs;
		R = qr.matrixQR().topRows(k).triangularView<Upper>();
		f = t.head(k);
		r0 += t.tail(m + used - k).squaredNorm();
		used = 0;
	}
	template <class Rows, class Rhs> void add(const Rows &rows, const Rhs &rhs)
	{
		for (intptr_t i = 0; i < rows.rows(); i++)
		{
			if (used == chunk) flush();
			buf.row(used) = rows.row(i);
			bz[used] = rhs[i];
			used++;
		}
	}
	void add_row(const Eigen::Ref<const Eigen::RowVectorXd> &row, double rhs)
	{
		if (used == chunk) flush();
		buf.row(used) = row;
		bz[used] = rhs;
		used++;
	}
};

// QR of √W X (sw = √w, or empty for unit weights) by the block plan: Rp (p × p,
// upper triangular, in the plan's column order) and fp = (Q'(sw ∘ z))_{1..p},
// r0 the rest of the sum of squares; R0 = Rp with its columns put back in the
// original order (R0'R0 = X'WX; R0 is not triangular), which is what the
// dense code (stacked_qr and the derivatives) takes. A group with fewer rows
// than columns leaves rows of zeros in Rp.
static void grouped_tall_qr(const Eigen::Ref<const Eigen::MatrixXd> &X, const Eigen::VectorXd &sw, const Eigen::VectorXd *z,
                            const BlockPlan &bp, Eigen::MatrixXd &R0, Eigen::VectorXd *f, double *r0,
                            Eigen::MatrixXd *Rp_out = nullptr, Eigen::VectorXd *fp_out = nullptr)
{
	using namespace Eigen;
	const intptr_t n = X.rows(), p = bp.p, pF = bp.pF, pR = bp.pR;
	const intptr_t ng = (intptr_t) bp.gstart.size();
	std::vector<std::vector<intptr_t>> rows((size_t) ng);
	std::vector<intptr_t> rest_rows;
	for (intptr_t i = 0; i < n; i++)
	{
		const int g = bp.row_group[(size_t) i];
		(g >= 0 ? rows[(size_t) g] : rest_rows).push_back(i);
	}
	auto weight = [&](intptr_t i) { return sw.size() > 0 ? sw[i] : 1.0; };
	MatrixXd Rp = MatrixXd::Zero(p, p);
	VectorXd fp = VectorXd::Zero(p);
	TallAccumulator acc(pR);
	for (intptr_t g = 0; g < ng; g++)
	{
		const intptr_t k = bp.gsize[(size_t) g], gs = bp.gstart[(size_t) g], m = (intptr_t) rows[(size_t) g].size();
		if (m == 0) continue;
		MatrixXd L(m, k), Rt(m, pR);
		VectorXd rhs = VectorXd::Zero(m);
		for (intptr_t r = 0; r < m; r++)
		{
			const intptr_t i = rows[(size_t) g][(size_t) r];
			const double wi = weight(i);
			for (intptr_t c = 0; c < k; c++) L(r, c) = wi * X(i, bp.perm[(size_t) (gs + c)]);
			for (intptr_t c = 0; c < pR; c++) Rt(r, c) = wi * X(i, bp.perm[(size_t) (pF + c)]);
			if (z) rhs[r] = wi * (*z)[i];
		}
		HouseholderQR<MatrixXd> qr(L);
		const intptr_t kk = std::min(m, k);
		MatrixXd QtR = qr.householderQ().adjoint() * Rt;
		VectorXd Qtz = qr.householderQ().adjoint() * rhs;
		Rp.block(gs, gs, kk, k) = qr.matrixQR().topRows(kk).triangularView<Upper>();
		Rp.block(gs, pF, kk, pR) = QtR.topRows(kk);
		fp.segment(gs, kk) = Qtz.head(kk);
		if (m > kk) acc.add(QtR.bottomRows(m - kk), Qtz.tail(m - kk));
	}
	RowVectorXd row(pR);
	for (intptr_t i : rest_rows)
	{
		const double wi = weight(i);
		for (intptr_t c = 0; c < pR; c++) row[c] = wi * X(i, bp.perm[(size_t) (pF + c)]);
		acc.add_row(row, z ? wi * (*z)[i] : 0.0);
	}
	acc.flush();
	const intptr_t kr = acc.R.rows();
	Rp.block(pF, pF, kr, pR) = acc.R;
	fp.segment(pF, kr) = acc.f;
	R0.resize(p, p);
	for (intptr_t j = 0; j < p; j++) R0.col(bp.perm[(size_t) j]) = Rp.col(j);
	if (f) *f = fp;
	if (r0) *r0 = acc.r0;
	if (Rp_out) *Rp_out = std::move(Rp);
	if (fp_out) *fp_out = std::move(fp);
}

// log|R'R + S_λ| and D = r0 + ‖tail of Q̃'[f; 0]‖² of the stacked problem
// [R; √λ₁E₁; ...] at log10(λ) values ll, by the block plan (Rp, fp from
// grouped_tall_qr), without the dense p × p factorisation. False if the
// factor is singular.
// With T0r (the rows of the null-space basis on the rest columns, in the plan's
// order, when the null space has no direction on the grouped columns), also
// ld_null = log|T₀'H⁻¹T₀| for the ML criterion: the block of H⁻¹ on the rest
// columns is the inverse of the Schur complement of the grouped columns,
// which is the rest's factor R'R (see ml_null_log_det).
static bool grouped_stacked_value(const Eigen::MatrixXd &Rp, const Eigen::VectorXd &fp, double r0, const PenaltySet &pen,
                                  const std::vector<double> &ll, const BlockPlan &bp, double &ldH, double &D,
                                  const Eigen::MatrixXd *T0r = nullptr, double *ld_null = nullptr)
{
	using namespace Eigen;
	const intptr_t pF = bp.pF, pR = bp.pR;
	VectorXd w = VectorXd::Zero(pF);
	for (intptr_t m = 0; m < pen.size(); m++)
	{
		if (!bp.pen_grouped[(size_t) m]) continue;
		auto &pm = pen.penalties[(size_t) m];
		const double lam = std::pow(10.0, ll[(size_t) m]);
		for (intptr_t c = 0; c < pm.col_count; c++) w[bp.inv[(size_t) (pm.col_start + c)]] += lam * pm.S(c, c);
	}
	ldH = 0;
	TallAccumulator acc(pR);
	for (size_t g = 0; g < bp.gstart.size(); g++)
	{
		const intptr_t k = bp.gsize[g], gs = bp.gstart[g];
		intptr_t q = 0;
		for (intptr_t c = 0; c < k; c++) if (w[gs + c] > 0) q++;
		MatrixXd L = MatrixXd::Zero(k + q, k), Rt = MatrixXd::Zero(k + q, pR);
		VectorXd rhs = VectorXd::Zero(k + q);
		L.topRows(k) = Rp.block(gs, gs, k, k);
		Rt.topRows(k) = Rp.block(gs, pF, k, pR);
		rhs.head(k) = fp.segment(gs, k);
		intptr_t r = k;
		for (intptr_t c = 0; c < k; c++) if (w[gs + c] > 0) L(r++, c) = std::sqrt(w[gs + c]);
		HouseholderQR<MatrixXd> qr(L);
		for (intptr_t c = 0; c < k; c++)
		{
			const double d = std::abs(qr.matrixQR()(c, c));
			if (!(d > 0)) return false;
			ldH += 2.0 * std::log(d);
		}
		MatrixXd QtR = qr.householderQ().adjoint() * Rt;
		VectorXd Qtz = qr.householderQ().adjoint() * rhs;
		if (q > 0) acc.add(QtR.bottomRows(q), Qtz.tail(q));
	}
	acc.add(Rp.block(pF, pF, pR, pR), fp.tail(pR));
	RowVectorXd row(pR);
	for (intptr_t m = 0; m < pen.size(); m++)
	{
		if (bp.pen_grouped[(size_t) m]) continue;
		auto &pm = pen.penalties[(size_t) m];
		const double s = std::sqrt(std::pow(10.0, ll[(size_t) m]));
		for (intptr_t e = 0; e < pm.E.rows(); e++)
		{
			row.setZero();
			for (intptr_t c = 0; c < pm.col_count; c++) row[bp.inv[(size_t) (pm.col_start + c)] - pF] = s * pm.E(e, c);
			acc.add_row(row, 0.0);
		}
	}
	acc.flush();
	if (acc.R.rows() < pR) return false;
	for (intptr_t c = 0; c < pR; c++)
	{
		const double d = std::abs(acc.R(c, c));
		if (!(d > 0)) return false;
		ldH += 2.0 * std::log(d);
	}
	D = r0 + acc.r0;
	if (T0r && ld_null)
	{
		*ld_null = ml_null_log_det(acc.R.topRows(pR), *T0r);
		if (!std::isfinite(*ld_null)) return false;
	}
	return true;
}

// ── Derivative-based smoothing-parameter search ─────────────────────
//
// The smoothing parameters of a GAM were selected by a derivative-free
// search: a common λ on a grid, cycles of one-dimensional grid searches,
// then a Nelder–Mead polish (`old search` below). It needs thousands of
// evaluations of the criterion when there are many smoothing parameters
// (random smooths s(x, g, bs=fs) have three each), each a QR factorisation
// of [R; √λ_1 E_1; ...] (or a whole P-IRLS fit outside the Gaussian family).
// The search now uses the derivatives of the criterion with respect to the
// log smoothing parameters, which follow from the same factorisation
// (Wood 2011, JRSS-B 73(1), §3 and Appendix B; Wood 2004, JASA 99(467) for
// GCV), in a Newton iteration with bounds (newton_box_search), inside a
// global search that keeps the exploration of the old one on coarse grids
// (coordinate cycles from a common λ, and after every Newton convergence an
// escape test: every coordinate swept over its whole range, pair moves
// within a term, a fine sweep near the point, and the other minima of each
// smoothing parameter's profile, re-estimating the others where that may
// pay (rival_basin_sweep); the search ends when the escape test finds
// nothing lower). The many evaluations of the criterion
// these take are made cheap by the block structure of random smooths
// (BlockPlan) where there are any. The old search is kept: it is the
// fallback when the Newton iteration fails (the lower of the two results is
// kept), and the diagnostic environment variable PHON_DIAG_SMOOTH_SEARCH
// selects it:
//
//   PHON_DIAG_SMOOTH_SEARCH=old      the derivative-free search only (as
//                                    before this change)
//   PHON_DIAG_SMOOTH_SEARCH=compare  both searches; their criterion values,
//                                    smoothing parameters, evaluation counts
//                                    and times are printed on stderr, and
//                                    the lower criterion is kept
//   PHON_DIAG_SMOOTH_DERIVS=1        the analytic derivatives are compared
//                                    with central differences of the
//                                    criterion at the start of the search and
//                                    at its end (stderr, and
//                                    smoothing_derivative_checks())
//
// Bayesian GAMs keep the old search for their starting point (the REML
// estimate), so that they are not affected.

enum class SmoothSearch { newton, old, compare };

static SmoothSearch read_diag_smooth_search()
{
	const char *env = std::getenv("PHON_DIAG_SMOOTH_SEARCH");
	if (!env || !*env) return SmoothSearch::newton;
	std::string s(env);
	if (s == "old") return SmoothSearch::old;
	if (s == "compare") return SmoothSearch::compare;
	if (s != "new")
		std::fprintf(stderr, "[PHON_DIAG_SMOOTH_SEARCH] unknown value '%s' (old, new or compare); using new.\n", env);
	return SmoothSearch::newton;
}

static bool read_diag_smooth_derivs()
{
	const char *env = std::getenv("PHON_DIAG_SMOOTH_DERIVS");
	return env && *env && std::string(env) != "0";
}

static std::vector<SmoothingDerivativeCheck> &derivative_check_log()
{
	static std::vector<SmoothingDerivativeCheck> log;
	return log;
}

const std::vector<SmoothingDerivativeCheck> &smoothing_derivative_checks() { return derivative_check_log(); }

void clear_smoothing_derivative_checks() { derivative_check_log().clear(); }

static double seconds_since(std::chrono::steady_clock::time_point t0)
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

// A criterion value with its gradient and Hessian (or an approximation of
// the Hessian) with respect to log10(λ) (and the extra parameters).
struct CriterionPoint
{
	bool ok = false;
	double v = std::numeric_limits<double>::infinity();
	Eigen::VectorXd g;
	Eigen::MatrixXd H;
};

struct NewtonOutcome
{
	bool converged = false;
	int iterations = 0;
};

// Newton minimisation of a criterion over the box lo ≤ x ≤ hi, from x (with
// value v = fgh(x).v); x and v receive the best point. fgh gives the value,
// gradient and Hessian, fval the value alone (for step halving).
//
// At each iteration a coordinate on a bound whose gradient points outwards
// is held there; on the others, the Newton step uses the eigendecomposition
// of the Hessian with each eigenvalue replaced by its absolute value, and by
// at least 1e-8 times the largest (a standard way of making a Newton step a
// descent direction where the criterion is not convex or is flat; Nocedal &
// Wright 2006, §3.4). A step is at most `max_step` in any
// coordinate (three decades of λ), is projected on the box, and is halved
// until the criterion decreases. Converged when the decrease that the
// quadratic model predicts, ½ g'H̃⁻¹g, is below `ftol`, or when neither the
// Newton step (halved down to 1e-12) nor a step of ±0.1 or ±0.01 in any free
// coordinate lowers the criterion (a minimum to the precision of its
// evaluation, where the gradient is rounding noise), or when five iterations
// together have lowered it by less than ten times `ftol` (stalled in a flat
// region). Not converged after max_iter iterations or if the criterion cannot
// be evaluated.
static NewtonOutcome newton_box_search(const std::function<CriterionPoint(const Eigen::VectorXd &)> &fgh,
                                       const std::function<double(const Eigen::VectorXd &)> &fval,
                                       Eigen::VectorXd &x, double &v, const Eigen::VectorXd &lo,
                                       const Eigen::VectorXd &hi, const std::function<double(double)> &ftol_of,
                                       int max_iter, const std::function<void()> &tick, double max_step = 3.0)
{
	using namespace Eigen;
	NewtonOutcome out;
	const intptr_t d = x.size();
	const double bound_eps = 1e-9;
	const char *trace_env = std::getenv("PHON_DIAG_SMOOTH_STATS");
	const bool trace = trace_env && std::string(trace_env) == "2";
	CriterionPoint cp = fgh(x);
	if (!cp.ok || !std::isfinite(cp.v)) return out;
	v = cp.v;
	std::vector<double> history;
	for (int it = 0; it < max_iter; it++)
	{
		out.iterations = it + 1;
		if (tick) tick();
		// Stalled: five iterations have lowered the criterion by less than ten
		// times the tolerance together (a flat region where the gradient is
		// rounding noise and the steps make no progress). The coordinate sweeps
		// that follow every convergence are the test that nothing better lies
		// elsewhere.
		history.push_back(v);
		if (history.size() > 5 && history[history.size() - 6] - v < 10.0 * ftol_of(v))
		{
			out.converged = true;
			return out;
		}
		std::vector<intptr_t> fr;
		for (intptr_t i = 0; i < d; i++)
		{
			const bool held_lo = x[i] <= lo[i] + bound_eps && cp.g[i] > 0;
			const bool held_hi = x[i] >= hi[i] - bound_eps && cp.g[i] < 0;
			if (!held_lo && !held_hi) fr.push_back(i);
		}
		if (fr.empty())
		{
			out.converged = true;
			return out;
		}
		const intptr_t nf = (intptr_t) fr.size();
		VectorXd gf(nf);
		MatrixXd Hf(nf, nf);
		for (intptr_t a = 0; a < nf; a++)
		{
			gf[a] = cp.g[fr[(size_t) a]];
			for (intptr_t b = 0; b < nf; b++) Hf(a, b) = cp.H(fr[(size_t) a], fr[(size_t) b]);
		}
		if (!gf.allFinite() || !Hf.allFinite()) return out;
		SelfAdjointEigenSolver<MatrixXd> es(0.5 * (Hf + Hf.transpose()));
		VectorXd ev = es.eigenvalues().cwiseAbs();
		const double emax = ev.size() > 0 ? ev.maxCoeff() : 0.0;
		const double floor = std::max(1e-8 * emax, 1e-30);
		for (intptr_t a = 0; a < nf; a++) ev[a] = std::max(ev[a], floor);
		VectorXd ug = es.eigenvectors().transpose() * gf;
		VectorXd df = -(es.eigenvectors() * ug.cwiseQuotient(ev));
		const double decrement = 0.5 * ug.cwiseAbs2().cwiseQuotient(ev).sum();
		const double ftol = ftol_of(v);
		if (trace)
		{
			std::fprintf(stderr, "[PHON_DIAG_SMOOTH_STATS] Newton %d: V = %.15g, predicted decrease %.3g, %ld free, x =", it, v,
			             decrement, (long) nf);
			for (intptr_t i = 0; i < d; i++) std::fprintf(stderr, " %.5f", x[i]);
			std::fprintf(stderr, ", g =");
			for (intptr_t i = 0; i < d; i++) std::fprintf(stderr, " %.3g", cp.g[i]);
			std::fprintf(stderr, "\n");
		}
		if (decrement < ftol)
		{
			out.converged = true;
			return out;
		}
		const double big = df.cwiseAbs().maxCoeff();
		if (big > max_step) df *= max_step / big;

		VectorXd dir = VectorXd::Zero(d);
		for (intptr_t a = 0; a < nf; a++) dir[fr[(size_t) a]] = df[a];
		bool moved = false;
		double t = 1.0;
		for (int half = 0; half < 40; half++, t *= 0.5)
		{
			VectorXd xn = (x + t * dir).cwiseMax(lo).cwiseMin(hi);
			if ((xn - x).cwiseAbs().maxCoeff() < 1e-12) break;
			if (half == 0)
			{
				CriterionPoint cn = fgh(xn);
				if (cn.ok && cn.v < v)
				{
					x = xn;
					v = cn.v;
					cp = std::move(cn);
					moved = true;
					break;
				}
			}
			else
			{
				const double vn = fval(xn);
				if (vn < v)
				{
					CriterionPoint cn = fgh(xn);
					if (!cn.ok) break;
					x = xn;
					v = cn.v;
					cp = std::move(cn);
					moved = true;
					break;
				}
			}
		}
		if (!moved && decrement >= 1e3 * ftol)
		{
			// No Newton step lowers the criterion although the quadratic
			// model predicts a decrease: where the criterion is flat to the
			// precision of its evaluation (a P-IRLS fit is converged to about
			// 1e-7 relative for the Poisson and binomial families), its
			// gradient is rounding noise. Try each free coordinate a little
			// on either side; if none of these lowers the criterion either,
			// this is a minimum to that precision.
			for (double delta : {0.1, -0.1, 0.01, -0.01})
			{
				for (intptr_t a = 0; a < nf && !moved; a++)
				{
					VectorXd xn = x;
					xn[fr[(size_t) a]] = std::clamp(xn[fr[(size_t) a]] + delta, lo[fr[(size_t) a]], hi[fr[(size_t) a]]);
					if (xn == x) continue;
					const double vn = fval(xn);
					if (vn < v)
					{
						CriterionPoint cn = fgh(xn);
						if (!cn.ok) continue;
						x = xn;
						v = cn.v;
						cp = std::move(cn);
						moved = true;
					}
				}
				if (moved) break;
			}
			if (moved) continue;
			out.converged = true;
			return out;
		}
		if (!moved)
		{
			// No step lowers the criterion: a minimum to rounding (the
			// quadratic model agrees).
			out.converged = true;
			return out;
		}
	}
	return out;
}

// The global part of the search: each coordinate in turn is tried at every
// value of its grid (for a smoothing parameter, every decade of the whole
// range of the search, bounds included; for an extra parameter, steps around
// its current value), the others held, and moved to the best value if the
// criterion is lower there (Gauss–Seidel: later coordinates are swept from
// the point the earlier ones moved to). True if a coordinate moved.
//
// The Newton iteration only finds the minimum of the basin it starts in, and
// a coordinate held on a bound (the criterion flat along it, its gradient
// zero to rounding) is never moved again by it. A sweep after each Newton
// convergence is the escape test: the search ends only when no coordinate,
// anywhere on its range, lowers the criterion. This is the exploration that
// the cycles of one-dimensional grid searches of the old search made (over
// ±3.5 decades around the current value; here over the whole range), and it
// also takes a smoothing parameter along which the criterion keeps
// decreasing, however slowly, to the bound, as that search did (any lower
// point is taken).
// Grids for coordinate_sweep. Coarse: every decade of [LOG_LAMBDA_MIN,
// LOG_LAMBDA_MAX] for a smoothing parameter. Fine: steps of 0.25 within ±2
// decades of the current value (about the resolution of the old search's
// coarse pass), which finds narrow dips of the criterion that a decade grid
// steps over (a binomial fit near separation had one 0.15 decade wide). Extra
// parameters (n_lambda onwards): ±0.5, ±1, ±2 around the current value, then
// steps of 0.25 within ±2, inside their bounds.
static std::vector<std::vector<double>> sweep_grids(const Eigen::VectorXd &x, intptr_t n_lambda, const Eigen::VectorXd &lo,
                                                    const Eigen::VectorXd &hi, bool fine)
{
	std::vector<std::vector<double>> grids((size_t) x.size());
	for (intptr_t j = 0; j < x.size(); j++)
	{
		auto &gr = grids[(size_t) j];
		if (j < n_lambda && !fine)
			for (int g = (int) LOG_LAMBDA_MIN; g <= (int) LOG_LAMBDA_MAX; g++) gr.push_back((double) g);
		else if (j < n_lambda)
			for (int g = -8; g <= 8; g++) gr.push_back(std::clamp(x[j] + 0.25 * g, lo[j], hi[j]));
		else if (!fine)
			for (double o : {-2.0, -1.0, -0.5, 0.5, 1.0, 2.0}) gr.push_back(std::clamp(x[j] + o, lo[j], hi[j]));
		else
			for (int g = -8; g <= 8; g++) gr.push_back(std::clamp(x[j] + 0.25 * g, lo[j], hi[j]));
		std::sort(gr.begin(), gr.end());
		gr.erase(std::unique(gr.begin(), gr.end()), gr.end());
	}
	return grids;
}

// Golden-section search of coordinate j of x over [a, b] (the others held), 8
// steps; returns the lowest value seen and sets *at to where it was seen
// (x[j] itself is not evaluated). Used around the best point of a grid: a dip
// of the criterion narrower than the grid step (binomial fits near
// separation have dips 0.15 to 0.3 decade wide) is then found when a grid
// point lies on its flank.
static double golden_refine(const std::function<double(const Eigen::VectorXd &)> &fval, Eigen::VectorXd x, intptr_t j,
                            double a, double b, double *at)
{
	const double r = 0.5 * (std::sqrt(5.0) - 1.0);
	double best = std::numeric_limits<double>::infinity();
	auto f = [&](double t) {
		x[j] = t;
		const double vt = fval(x);
		if (vt < best) { best = vt; *at = t; }
		return vt;
	};
	double c = b - r * (b - a), d = a + r * (b - a), fc = f(c), fd = f(d);
	for (int it = 0; it < 6; it++)
	{
		if (fc < fd) { b = d; d = c; fd = fc; c = b - r * (b - a); fc = f(c); }
		else { a = c; c = d; fc = fd; d = a + r * (b - a); fd = f(d); }
	}
	return best;
}

// The values of the criterion that a coordinate sweep evaluated, per
// coordinate (grid value, criterion), at the point x where it started; kept
// only for the coordinates swept before any of them moved, so that every
// value is a profile through x (rival_basin_sweep reuses them).
struct SweepProfile
{
	Eigen::VectorXd x;
	std::vector<std::vector<std::pair<double, double>>> values;
};

// Gauss–Seidel cycles from the starting point, before any Newton step, as the
// old search made them: each coordinate searched within ±3.5 of its current
// value (steps of 0.5) with the others held, until no coordinate moves by
// 0.25 or more in a cycle (at most `max_cycles`). The Newton iteration alone,
// from a common λ, can settle in another basin than these cycles lead to (in
// a te() or ti() term the margins can trade roles: two minima that no move of
// one coordinate connects).
static void coordinate_cycles(const std::function<double(const Eigen::VectorXd &)> &fval, Eigen::VectorXd &x, double &v,
                              intptr_t n_lambda, const Eigen::VectorXd &lo, const Eigen::VectorXd &hi, int max_cycles);

static bool coordinate_sweep(const std::function<double(const Eigen::VectorXd &)> &fval, Eigen::VectorXd &x, double &v,
                             const std::vector<std::vector<double>> &grids, const std::function<void()> &tick,
                             double refine = 0.0, double min_gain = 0.0, SweepProfile *profile = nullptr)
{
	bool moved = false;
	if (profile)
	{
		profile->x = x;
		profile->values.assign((size_t) x.size(), {});
	}
	for (intptr_t j = 0; j < x.size(); j++)
	{
		double best_v = v, best_x = x[j];
		double grid_v = std::numeric_limits<double>::infinity(), grid_x = x[j];
		for (double g : grids[(size_t) j])
		{
			if (std::abs(g - x[j]) < 1e-9) continue;
			Eigen::VectorXd xt = x;
			xt[j] = g;
			const double vt = fval(xt);
			if (tick) tick();
			if (profile && !moved) profile->values[(size_t) j].emplace_back(g, vt);
			if (vt < grid_v) { grid_v = vt; grid_x = g; }
		}
		if (grid_v < best_v) { best_v = grid_v; best_x = grid_x; }
		// With `refine`, a golden-section search within ±refine of the best grid
		// point (other than the current value), whether or not it is lower.
		if (refine > 0 && std::isfinite(grid_v) && !grids[(size_t) j].empty())
		{
			const double lo = *std::min_element(grids[(size_t) j].begin(), grids[(size_t) j].end());
			const double hi = *std::max_element(grids[(size_t) j].begin(), grids[(size_t) j].end());
			double t = grid_x;
			const double vr = golden_refine(fval, x, j, std::max(grid_x - refine, lo), std::min(grid_x + refine, hi), &t);
			if (vr < best_v) { best_v = vr; best_x = t; }
		}
		if (best_v < v - min_gain)
		{
			x[j] = best_x;
			v = best_v;
			moved = true;
		}
	}
	return moved;
}

// Moves within a term that has several smoothing parameters (a random smooth:
// wiggliness and two ridges; a te() or ti() term: one per margin): one of
// them is put on a bound and another is tried at every decade of the range
// and at its current value, then refined by a golden-section search within
// half a decade of the best of these, the rest held. Such terms can split their variance between components in
// more than one way, and the minima are then not connected by moving one
// coordinate at a time (a random smooth with the variance on one ridge or on
// the other; a ti() term wiggly along x or along z): a single-coordinate sweep
// does not see the other minimum, this move does. True if a move lowered the
// criterion. `blocks`: the [first, first + count) coordinate ranges of the
// terms.
static bool block_pair_sweep(const std::function<double(const Eigen::VectorXd &)> &fval, Eigen::VectorXd &x, double &v,
                             const std::vector<std::pair<intptr_t, intptr_t>> &blocks, double min_gain)
{
	bool moved = false;
	for (auto &b : blocks)
	{
		if (b.second < 2) continue;
		for (intptr_t i = b.first; i < b.first + b.second; i++)
			for (double bound : {LOG_LAMBDA_MAX, LOG_LAMBDA_MIN})
			{
				if (std::abs(x[i] - bound) < 1e-9) continue;
				for (intptr_t j = b.first; j < b.first + b.second; j++)
				{
					if (j == i) continue;
					double best_v = v, best_x = x[j];
					std::vector<double> grid;
					for (int g = (int) LOG_LAMBDA_MIN; g <= (int) LOG_LAMBDA_MAX; g++) grid.push_back((double) g);
					grid.push_back(x[j]);
					double grid_v = std::numeric_limits<double>::infinity(), grid_x = x[j];
					for (double gv : grid)
					{
						Eigen::VectorXd xt = x;
						xt[i] = bound;
						xt[j] = gv;
						const double vt = fval(xt);
						if (vt < grid_v) { grid_v = vt; grid_x = gv; }
					}
					if (grid_v < best_v) { best_v = grid_v; best_x = grid_x; }
					{
						Eigen::VectorXd xt = x;
						xt[i] = bound;
						double t = grid_x;
						const double vr = golden_refine(fval, xt, j, std::max(grid_x - 0.5, (double) LOG_LAMBDA_MIN),
						                                std::min(grid_x + 0.5, (double) LOG_LAMBDA_MAX), &t);
						if (vr < best_v) { best_v = vr; best_x = t; }
					}
					if (best_v < v - min_gain)
					{
						x[i] = bound;
						x[j] = best_x;
						v = best_v;
						moved = true;
					}
				}
			}
	}
	return moved;
}

// The last part of the escape test (fix batch 15b): the other basins of each
// smoothing parameter. A smooth with little or no effect often has two
// minima in its smoothing parameter, a straight line (the plateau at the
// upper bound) and a wiggly curve, and the wiggly basin can be narrow: in
// simulations of a null smooth, its part below the plateau was 0.2 to 0.3
// decade wide, with walls above the plateau at the whole decades on either
// side, so that the profile looked monotone on the decade grid of the sweeps
// and the search stayed on the plateau while mgcv found the lower curve. And
// a basin is compared at the other coordinates of the current point, which
// are tuned to the current basin: the 1-D minimum of the other basin can be
// above the current value although its joint minimum is below (the smooth of
// the other covariate then takes another smoothing parameter).
//
// For each smoothing parameter, the profile of the criterion along it (the
// others held) is evaluated at every half decade of the range; every local
// minimum of that profile other than the current point's own basin (bounds
// included, a minimum that stands out of its neighbours by more than
// `prominence`) is refined by a golden-section search between its grid
// neighbours. If one is lower than the current value by more than
// `min_gain`, the coordinate moves there. Otherwise each other minimum is
// judged by the quadratic model of the whole criterion at it: with g and H̃
// (the Hessian with its eigenvalues made positive, as in newton_box_search)
// on the coordinates that are not held on a bound, a Newton step there
// predicts a decrease ½ g'H̃⁻¹g; if the value minus that predicted decrease is
// below the current value, the Newton iteration is run from it, and the point
// it reaches is taken if lower. True if the point moved.
static bool rival_basin_sweep(const std::function<CriterionPoint(const Eigen::VectorXd &)> &fgh,
                              const std::function<double(const Eigen::VectorXd &)> &fval, Eigen::VectorXd &x, double &v,
                              intptr_t n_lambda, const Eigen::VectorXd &lo, const Eigen::VectorXd &hi, double min_gain,
                              const std::function<bool(Eigen::VectorXd &, double &)> &newton,
                              const SweepProfile *known = nullptr)
{
	using namespace Eigen;
	struct Rival { double v; intptr_t j; double at; };
	std::vector<Rival> rivals;
	const double prominence = 1e-9 * (1.0 + std::abs(v));
	for (intptr_t j = 0; j < n_lambda; j++)
	{
		// The grid of half decades, with the current value in its place.
		std::vector<double> gx, gv;
		bool inserted = false;
		// Values the coarse sweep already computed at this point (the whole
		// decades) are reused.
		const std::vector<std::pair<double, double>> *cached = nullptr;
		if (known && known->x.size() == x.size() && known->x == x && (size_t) j < known->values.size())
			cached = &known->values[(size_t) j];
		for (int k = 2 * (int) LOG_LAMBDA_MIN; k <= 2 * (int) LOG_LAMBDA_MAX; k++)
		{
			const double g = 0.5 * k;
			if (!inserted && x[j] <= g + 1e-9)
			{
				gx.push_back(x[j]);
				gv.push_back(v);
				inserted = true;
				if (std::abs(g - x[j]) < 1e-9) continue;
			}
			double vg = std::numeric_limits<double>::quiet_NaN();
			if (cached)
				for (auto &cv : *cached) if (cv.first == g) { vg = cv.second; break; }
			if (std::isnan(vg))
			{
				VectorXd xt = x;
				xt[j] = g;
				vg = fval(xt);
			}
			gx.push_back(g);
			gv.push_back(vg);
		}
		if (!inserted) { gx.push_back(x[j]); gv.push_back(v); }
		const intptr_t m = (intptr_t) gx.size();
		intptr_t cur = 0;
		for (intptr_t k = 0; k < m; k++) if (gx[k] == x[j]) { cur = k; break; }
		// The current basin: the grid points reached by going downhill from
		// the current point, and the stretch of the profile that is flat with
		// it (a plateau).
		intptr_t b_lo = cur, b_hi = cur;
		while (b_lo > 0 && gv[b_lo - 1] <= gv[b_lo] + prominence) b_lo--;
		while (b_hi < m - 1 && gv[b_hi + 1] <= gv[b_hi] + prominence) b_hi++;
		for (intptr_t k = 0; k < m; k++)
		{
			if (k >= b_lo && k <= b_hi) continue;
			const bool below_left = k == 0 || gv[k] < gv[k - 1] - prominence;
			const bool below_right = k == m - 1 || gv[k] < gv[k + 1] - prominence;
			if (!below_left || !below_right || !std::isfinite(gv[k])) continue;
			double t = gx[k], r = gv[k];
			const double a = gx[std::max<intptr_t>(k - 1, 0)], b = gx[std::min<intptr_t>(k + 1, m - 1)];
			if (b > a)
			{
				double tt = t;
				const double rr = golden_refine(fval, x, j, a, b, &tt);
				if (rr < r) { r = rr; t = tt; }
			}
			rivals.push_back({r, j, t});
		}
	}
	if (rivals.empty()) return false;
	std::sort(rivals.begin(), rivals.end(), [](const Rival &a, const Rival &b) { return a.v < b.v; });
	if (rivals.front().v < v - min_gain)
	{
		x[rivals.front().j] = rivals.front().at;
		v = rivals.front().v;
		return true;
	}
	const double bound_eps = 1e-9;
	for (auto &rv : rivals)
	{
		VectorXd xc = x;
		xc[rv.j] = rv.at;
		CriterionPoint cp = fgh(xc);
		if (!cp.ok) continue;
		std::vector<intptr_t> fr;
		for (intptr_t i = 0; i < xc.size(); i++)
		{
			const bool held = (xc[i] <= lo[i] + bound_eps && cp.g[i] > 0) || (xc[i] >= hi[i] - bound_eps && cp.g[i] < 0);
			if (!held) fr.push_back(i);
		}
		if (fr.empty()) continue;
		const intptr_t nf = (intptr_t) fr.size();
		VectorXd gf(nf);
		MatrixXd Hf(nf, nf);
		for (intptr_t a = 0; a < nf; a++)
		{
			gf[a] = cp.g[fr[(size_t) a]];
			for (intptr_t b = 0; b < nf; b++) Hf(a, b) = cp.H(fr[(size_t) a], fr[(size_t) b]);
		}
		if (!gf.allFinite() || !Hf.allFinite()) continue;
		SelfAdjointEigenSolver<MatrixXd> es(0.5 * (Hf + Hf.transpose()));
		VectorXd ev = es.eigenvalues().cwiseAbs();
		const double floor = std::max(1e-8 * (ev.size() ? ev.maxCoeff() : 0.0), 1e-30);
		for (intptr_t a = 0; a < nf; a++) ev[a] = std::max(ev[a], floor);
		const VectorXd ug = es.eigenvectors().transpose() * gf;
		const double decrement = 0.5 * ug.cwiseAbs2().cwiseQuotient(ev).sum();
		if (!(cp.v - decrement < v - min_gain)) continue;
		double vc = cp.v;
		if (!newton(xc, vc)) continue;
		if (vc < v - min_gain)
		{
			x = xc;
			v = vc;
			return true;
		}
	}
	return false;
}

static void coordinate_cycles(const std::function<double(const Eigen::VectorXd &)> &fval, Eigen::VectorXd &x, double &v,
                              intptr_t n_lambda, const Eigen::VectorXd &lo, const Eigen::VectorXd &hi, int max_cycles)
{
	for (int cycle = 0; cycle < max_cycles; cycle++)
	{
		const Eigen::VectorXd x0 = x;
		std::vector<std::vector<double>> grids((size_t) x.size());
		for (intptr_t j = 0; j < x.size(); j++)
		{
			const int reach = j < n_lambda ? 7 : 4;   // ±3.5 for log10 λ, ±2 for an extra parameter
			for (int g = -reach; g <= reach; g++) grids[(size_t) j].push_back(std::clamp(x[j] + 0.5 * g, lo[j], hi[j]));
		}
		// The grids are centred on the values at the start of the cycle; a
		// coordinate is searched around its value when its turn comes.
		for (intptr_t j = 0; j < x.size(); j++)
		{
			const int reach = j < n_lambda ? 7 : 4;
			auto &gr = grids[(size_t) j];
			gr.clear();
			for (int g = -reach; g <= reach; g++) gr.push_back(std::clamp(x[j] + 0.5 * g, lo[j], hi[j]));
			std::vector<std::vector<double>> one((size_t) x.size());
			one[(size_t) j] = gr;
			coordinate_sweep(fval, x, v, one, nullptr);
		}
		if ((x - x0).cwiseAbs().maxCoeff() < 0.25) break;
	}
}

// Square roots F_m (F_m'F_m = Sr_m, on the block's range space) of the
// penalties of each block with several non-diagonal penalties (tensor
// product smooths), for the derivatives of log|S_λ|₊.
static std::vector<Eigen::MatrixXd> range_space_roots(const PenaltySet &pen)
{
	using namespace Eigen;
	std::vector<MatrixXd> F((size_t) pen.size());
	for (auto &b : pen.blocks)
	{
		if (b.count < 2 || b.diagonal || b.rank == 0) continue;
		for (intptr_t m = b.first; m < b.first + b.count; m++)
		{
			const MatrixXd &Sr = pen.penalties[(size_t) m].Sr;
			SelfAdjointEigenSolver<MatrixXd> es(0.5 * (Sr + Sr.transpose()));
			auto ev = es.eigenvalues();
			const double tol = (ev.size() > 0) ? std::max(ev.maxCoeff(), 0.0) * 1e-12 : 0.0;
			std::vector<intptr_t> pos;
			for (intptr_t i = 0; i < ev.size(); i++) if (ev[i] > tol) pos.push_back(i);
			F[(size_t) m].resize((intptr_t) pos.size(), Sr.cols());
			for (size_t j = 0; j < pos.size(); j++)
				F[(size_t) m].row((intptr_t) j) = std::sqrt(ev[pos[j]]) * es.eigenvectors().col(pos[j]).transpose();
		}
	}
	return F;
}

// First and second derivatives of log|S_λ|₊ with respect to ρ_m = ln λ_m.
// One penalty: rank(S) and 0. Diagonal penalties (random smooths): from the
// diagonal s_i = Σ_m λ_m d_mi, ∂/∂ρ_m = Σ_i λ_m d_mi / s_i. Several
// penalties: ∂/∂ρ_m = λ_m tr(S_b⁻¹S_m) and
// ∂²/∂ρ_m∂ρ_k = δ_mk λ_m tr(S_b⁻¹S_m) − λ_mλ_k tr(S_b⁻¹S_m S_b⁻¹S_k), on the
// range space, with S_b = R_b'R_b from the QR factorisation of the stacked
// roots [√λ_1 F_1; √λ_2 F_2; ...]: as for X'X + S_λ, the sum is not formed,
// so that λ_m of very different magnitudes keep their precision (the
// problem stable_log_det solves for the value; Wood 2011, Appendix B).
static void log_pdet_derivs(const PenaltySet &pen, const std::vector<Eigen::MatrixXd> &F,
                            const std::vector<double> &lam, Eigen::VectorXd &d1, Eigen::MatrixXd &d2)
{
	using namespace Eigen;
	const intptr_t K = pen.size();
	d1 = VectorXd::Zero(K);
	d2 = MatrixXd::Zero(K, K);
	for (auto &b : pen.blocks)
	{
		if (b.rank == 0) continue;
		if (b.count == 1)
		{
			d1[b.first] = (double) b.rank;
			continue;
		}
		if (b.diagonal)
		{
			const intptr_t q = pen.penalties[(size_t) b.first].col_count;
			VectorXd a(b.count);
			for (intptr_t i = 0; i < q; i++)
			{
				double s = 0, ref = 0;
				for (intptr_t m = 0; m < b.count; m++)
				{
					const double dm = pen.penalties[(size_t) (b.first + m)].d[i];
					s += lam[(size_t) (b.first + m)] * dm;
					ref += dm;
				}
				if (!(ref > 0) || !(s > 0)) continue;
				for (intptr_t m = 0; m < b.count; m++)
					a[m] = lam[(size_t) (b.first + m)] * pen.penalties[(size_t) (b.first + m)].d[i] / s;
				for (intptr_t m = 0; m < b.count; m++)
				{
					d1[b.first + m] += a[m];
					d2(b.first + m, b.first + m) += a[m];
					for (intptr_t k = 0; k < b.count; k++) d2(b.first + m, b.first + k) -= a[m] * a[k];
				}
			}
			continue;
		}
		intptr_t rows = 0, q = 0;
		for (intptr_t m = b.first; m < b.first + b.count; m++)
		{
			rows += F[(size_t) m].rows();
			q = F[(size_t) m].cols();
		}
		if (rows < q || q == 0) continue;
		MatrixXd G(rows, q);
		intptr_t r = 0;
		for (intptr_t m = b.first; m < b.first + b.count; m++)
		{
			G.middleRows(r, F[(size_t) m].rows()) = std::sqrt(lam[(size_t) m]) * F[(size_t) m];
			r += F[(size_t) m].rows();
		}
		HouseholderQR<MatrixXd> qr(G);
		MatrixXd Rb = qr.matrixQR().topRows(q).triangularView<Upper>();
		MatrixXd Rb_inv = Rb.triangularView<Upper>().solve(MatrixXd::Identity(q, q));
		std::vector<MatrixXd> B((size_t) b.count);
		for (intptr_t m = 0; m < b.count; m++)
		{
			B[(size_t) m] = F[(size_t) (b.first + m)] * Rb_inv;
			d1[b.first + m] = lam[(size_t) (b.first + m)] * B[(size_t) m].squaredNorm();
		}
		for (intptr_t m = 0; m < b.count; m++)
		{
			d2(b.first + m, b.first + m) += d1[b.first + m];
			for (intptr_t k = 0; k < b.count; k++)
				d2(b.first + m, b.first + k) -= lam[(size_t) (b.first + m)] * lam[(size_t) (b.first + k)] *
				                                 (B[(size_t) m] * B[(size_t) k].transpose()).squaredNorm();
		}
	}
}

// The pieces of the Gaussian criteria and their derivatives with respect to
// ρ_m = ln λ_m, at log10(λ) values ll, for the penalized least-squares
// problem min ‖Q'z − Rβ‖² + r0 + β'S_λβ with R̃'R̃ = R'R + S_λ = H from
// stacked_qr (Wood 2011, §3.1 and Appendix B, for the REML terms; Wood
// 2004, §3, for GCV):
//
//   D = ‖z − Xβ̂‖² + β̂'S_λβ̂ (penalized residual sum of squares):
//     D_m = λ_m β̂'S_mβ̂ (β̂ minimises D),
//     D_mk = δ_mk D_m − 2 u_m'H⁻¹u_k,  u_m = λ_m S_m β̂ (∂β̂/∂ρ_m = −H⁻¹u_m);
//   log|H|:
//     ∂_m = λ_m tr(H⁻¹S_m) = λ_m ‖A_m‖²_F,  A_m = E_m R̃⁻¹ (E_m'E_m = S_m),
//     ∂_mk = δ_mk ∂_m − λ_mλ_k ‖A_m A_k'‖²_F;
//   log|S_λ|₊: log_pdet_derivs;
//   GCV only: RSS = ‖z − Xβ̂‖² and τ = tr(H⁻¹R'R) = p − Σ_m λ_m tr(H⁻¹S_m):
//     RSS_k = −2 s'b_k,  s = S_λβ̂ = X'(z − Xβ̂),  b_k = ∂β̂/∂ρ_k = −H⁻¹u_k,
//     RSS_km = 2 (Rb_m)'(Rb_k) − 2 s'b_km,
//       s'b_km = δ_km s'b_k − v_m'b_k − v_k'b_m,  v_m = λ_m S_m H⁻¹s,
//     τ_k = −λ_k (tr(H⁻¹S_k) − Σ_m λ_m tr(H⁻¹S_kH⁻¹S_m)),
//     τ_km = δ_km τ_k + 2λ_kλ_m (tr(H⁻¹S_kH⁻¹S_m) − Σ_j λ_j tr(H⁻¹S_mH⁻¹S_kH⁻¹S_j)),
//   with every trace taken on the blocks of G = A A' (A = [A_1; A_2; ...]):
//   tr(H⁻¹S_mH⁻¹S_k) = ‖G_mk‖²_F and Σ_j λ_j tr(...S_j) = Σ (G_mk ∘ (GΛG)_mk).
struct GaussianDerivs
{
	bool ok = false;
	double D = 0, ldH = 0, rss = 0, tau = 0;
	Eigen::VectorXd D1, H1, S1, rss1, tau1;
	Eigen::MatrixXd D2, H2, S2, rss2, tau2;
	Eigen::VectorXd beta;
};

// With T0 (the null-space basis of null_space_basis; not with gcv), ldH, H1
// and H2 are those of the ML criterion: log|U_r'HU_r| = log|H| + log|T₀'H⁻¹T₀|
// and its derivatives, the same formulas with G = E P E' (P = H⁻¹ − ZZ', see
// ml_null_log_det) in place of E H⁻¹ E'. D and its derivatives do not change.
static GaussianDerivs gaussian_derivs(const Eigen::MatrixXd &R0, const Eigen::VectorXd &f0, double r0,
                                      const PenaltySet &pen, const std::vector<Eigen::MatrixXd> &F,
                                      const std::vector<double> &ll, bool gcv, const Eigen::MatrixXd *T0 = nullptr)
{
	using namespace Eigen;
	GaussianDerivs o;
	const intptr_t p = R0.cols(), K = pen.size();
	HouseholderQR<MatrixXd> qr;
	VectorXd z;
	if (!stacked_qr(R0, pen, ll, qr, &f0, &z)) return o;
	for (intptr_t i = 0; i < p; i++)
	{
		const double d = std::abs(qr.matrixQR()(i, i));
		if (!(d > 0)) return o;
		o.ldH += 2.0 * std::log(d);
	}
	o.D = r0 + z.tail(z.size() - p).squaredNorm();
	MatrixXd Rinv = MatrixXd(qr.matrixQR().topRows(p).triangularView<Upper>())
	                    .triangularView<Upper>().solve(MatrixXd::Identity(p, p));
	o.beta = Rinv * z.head(p);
	const bool ml = T0 != nullptr && !gcv;
	MatrixXd Zml;
	if (ml)
	{
		const double ld0 = ml_null_log_det(qr.matrixQR().topRows(p), *T0, &Zml);
		if (!std::isfinite(ld0)) return o;
		o.ldH += ld0;
	}
	std::vector<double> lam((size_t) K);
	for (intptr_t m = 0; m < K; m++) lam[(size_t) m] = std::pow(10.0, ll[(size_t) m]);

	std::vector<intptr_t> off((size_t) K + 1, 0);
	for (intptr_t m = 0; m < K; m++) off[(size_t) m + 1] = off[(size_t) m] + pen.penalties[(size_t) m].E.rows();
	const intptr_t rtot = off[(size_t) K];
	MatrixXd A(rtot, p);
	VectorXd row_lam(rtot);
	MatrixXd U = MatrixXd::Zero(p, K), W(p, K);
	o.D1.resize(K);
	o.H1.resize(K);
	for (intptr_t m = 0; m < K; m++)
	{
		auto &pm = pen.penalties[(size_t) m];
		const intptr_t cs = pm.col_start, cc = pm.col_count, rm = pm.E.rows();
		VectorXd e = pm.E * o.beta.segment(cs, cc);
		o.D1[m] = lam[(size_t) m] * e.squaredNorm();
		U.col(m).segment(cs, cc) = lam[(size_t) m] * (pm.E.transpose() * e);
		W.col(m) = Rinv.middleRows(cs, cc).transpose() * U.col(m).segment(cs, cc);
		A.middleRows(off[(size_t) m], rm) = pm.E * Rinv.middleRows(cs, cc);
		row_lam.segment(off[(size_t) m], rm).setConstant(lam[(size_t) m]);
		o.H1[m] = lam[(size_t) m] * A.middleRows(off[(size_t) m], rm).squaredNorm();
	}
	MatrixXd G = MatrixXd::Zero(rtot, rtot);
	G.selfadjointView<Lower>().rankUpdate(A);
	if (ml && Zml.cols() > 0)
	{
		// G = E H⁻¹E' − (EZ)(EZ)' = E P E', and ∂_m log|U_r'HU_r| = λ_m tr(G_mm).
		MatrixXd EZ(rtot, Zml.cols());
		for (intptr_t m = 0; m < K; m++)
		{
			auto &pm = pen.penalties[(size_t) m];
			EZ.middleRows(off[(size_t) m], pm.E.rows()) = pm.E * Zml.middleRows(pm.col_start, pm.col_count);
			o.H1[m] -= lam[(size_t) m] * EZ.middleRows(off[(size_t) m], pm.E.rows()).squaredNorm();
		}
		G.selfadjointView<Lower>().rankUpdate(EZ, -1.0);
	}
	G = G.selfadjointView<Lower>();
	MatrixXd G2(K, K);
	for (intptr_t m = 0; m < K; m++)
		for (intptr_t k = 0; k < K; k++)
			G2(m, k) = G.block(off[(size_t) m], off[(size_t) k], off[(size_t) m + 1] - off[(size_t) m],
			                   off[(size_t) k + 1] - off[(size_t) k]).squaredNorm();
	MatrixXd LL(K, K);
	for (intptr_t m = 0; m < K; m++)
		for (intptr_t k = 0; k < K; k++) LL(m, k) = lam[(size_t) m] * lam[(size_t) k];
	o.D2 = MatrixXd(o.D1.asDiagonal()) - 2.0 * W.transpose() * W;
	o.H2 = MatrixXd(o.H1.asDiagonal()) - LL.cwiseProduct(G2);
	log_pdet_derivs(pen, F, lam, o.S1, o.S2);

	if (gcv)
	{
		o.rss = r0 + (f0 - R0 * o.beta).squaredNorm();
		o.tau = (R0 * Rinv).squaredNorm();   // R0 need not be triangular (BlockPlan)
		MatrixXd B = -(Rinv * W);   // b_k = −H⁻¹u_k = −R̃⁻¹(R̃⁻ᵀu_k)
		VectorXd s = U.rowwise().sum();
		VectorXd h = Rinv * (Rinv.transpose() * s);
		MatrixXd V = MatrixXd::Zero(p, K);
		for (intptr_t m = 0; m < K; m++)
		{
			auto &pm = pen.penalties[(size_t) m];
			V.col(m).segment(pm.col_start, pm.col_count) =
			    lam[(size_t) m] * (pm.E.transpose() * (pm.E * h.segment(pm.col_start, pm.col_count)));
		}
		MatrixXd RB = R0 * B;
		VectorXd sb = B.transpose() * s;
		MatrixXd VB = V.transpose() * B;   // (m, k) = v_m'b_k
		o.rss1 = -2.0 * sb;
		o.rss2 = 2.0 * RB.transpose() * RB + 2.0 * (VB + VB.transpose());
		for (intptr_t k = 0; k < K; k++) o.rss2(k, k) -= 2.0 * sb[k];
		MatrixXd Q = (G * row_lam.asDiagonal()) * G;
		o.tau1.resize(K);
		for (intptr_t k = 0; k < K; k++)
		{
			double t = A.middleRows(off[(size_t) k], off[(size_t) k + 1] - off[(size_t) k]).squaredNorm();
			for (intptr_t m = 0; m < K; m++) t -= lam[(size_t) m] * G2(k, m);
			o.tau1[k] = -lam[(size_t) k] * t;
		}
		o.tau2.resize(K, K);
		for (intptr_t k = 0; k < K; k++)
			for (intptr_t m = 0; m < K; m++)
			{
				const intptr_t rk = off[(size_t) k + 1] - off[(size_t) k], rm = off[(size_t) m + 1] - off[(size_t) m];
				const double t3 = G.block(off[(size_t) m], off[(size_t) k], rm, rk)
				                      .cwiseProduct(Q.block(off[(size_t) m], off[(size_t) k], rm, rk)).sum();
				o.tau2(k, m) = (k == m ? o.tau1[k] : 0.0) + 2.0 * LL(k, m) * (G2(k, m) - t3);
			}
	}
	o.ok = o.D1.allFinite() && o.H1.allFinite() && o.D2.allFinite() && o.H2.allFinite();
	return o;
}

// Central-difference check of an analytic gradient and Hessian (log10
// units) against the criterion values: the largest error of each relative
// to the largest entry, recorded and printed (PHON_DIAG_SMOOTH_DERIVS).
static void check_criterion_derivatives(const char *what, const std::function<CriterionPoint(const Eigen::VectorXd &)> &fgh,
                                        const std::function<double(const Eigen::VectorXd &)> &fval,
                                        const Eigen::VectorXd &x, double h = 1e-4)
{
	using namespace Eigen;
	CriterionPoint c = fgh(x);
	if (!c.ok) return;
	const intptr_t d = x.size();
	VectorXd gfd(d);
	MatrixXd Hfd(d, d);
	for (intptr_t i = 0; i < d; i++)
	{
		VectorXd xp = x, xm = x;
		xp[i] += h;
		xm[i] -= h;
		gfd[i] = (fval(xp) - fval(xm)) / (2.0 * h);
		// The Hessian from differences of the analytic gradient (the
		// gradient has been checked against the values just above).
		const double hh = 1e-3;
		VectorXd xp2 = x, xm2 = x;
		xp2[i] += hh;
		xm2[i] -= hh;
		CriterionPoint cp = fgh(xp2), cm = fgh(xm2);
		if (cp.ok && cm.ok) Hfd.col(i) = (cp.g - cm.g) / (2.0 * hh);
		else Hfd.col(i).setConstant(std::numeric_limits<double>::quiet_NaN());
	}
	SmoothingDerivativeCheck rec;
	rec.criterion = what;
	rec.dimension = (int) d;
	rec.gradient_scale = std::max(c.g.cwiseAbs().maxCoeff(), gfd.cwiseAbs().maxCoeff());
	rec.gradient_error = (c.g - gfd).cwiseAbs().maxCoeff();
	MatrixXd Hs = 0.5 * (Hfd + Hfd.transpose());
	rec.hessian_scale = std::max(c.H.cwiseAbs().maxCoeff(), Hs.cwiseAbs().maxCoeff());
	rec.hessian_error = (c.H - Hs).cwiseAbs().maxCoeff();
	rec.value = c.v;
	derivative_check_log().push_back(rec);
	std::fprintf(stderr, "[PHON_DIAG_SMOOTH_DERIVS] %s, %ld coordinates, V = %.10g: gradient max |analytic − FD| = %.3g "
	             "(max |g| %.3g); Hessian max error %.3g (max |H| %.3g)\n",
	             what, (long) d, c.v, rec.gradient_error, rec.gradient_scale, rec.hessian_error, rec.hessian_scale);
	std::fprintf(stderr, "[PHON_DIAG_SMOOTH_DERIVS]   x:");
	for (intptr_t i = 0; i < d; i++) std::fprintf(stderr, " %.4f", x[i]);
	std::fprintf(stderr, "\n[PHON_DIAG_SMOOTH_DERIVS]   analytic g:");
	for (intptr_t i = 0; i < d; i++) std::fprintf(stderr, " %.6g", c.g[i]);
	std::fprintf(stderr, "\n[PHON_DIAG_SMOOTH_DERIVS]   differences:");
	for (intptr_t i = 0; i < d; i++) std::fprintf(stderr, " %.6g", gfd[i]);
	std::fprintf(stderr, "\n");
}

// ── Satterthwaite's degrees of freedom of GAMs (audit A4-F12) ─────
//
// A Gaussian GAM is a Gaussian mixed model (Wood 2011; 2017, §6.10): the
// penalized part of each smooth is a random effect with covariance
// σ² (λ_k S_k)⁻ (S_k's pseudo-inverse), the null space of the penalties is
// fixed, and the REML criterion of the GAM is the restricted likelihood of
// that model (audit V12: equal to lmer's for s(g, bs=re)). The Bayesian
// covariance V = σ²(X'X + S_λ)⁻¹ is, for the parametric coefficients, the
// covariance (X'Σ⁻¹X)⁻¹ of their GLS estimate given the variance parameters.
// Where the model has a random term (s(g, bs=re), s(g, by=x, bs=re),
// s(x, g, bs=fs)), a parametric term that varies between the levels of the
// grouping factor rests on the number of levels, not on n − EDF, so its
// t test and intervals need the df of the mixed model: Satterthwaite's
// approximation, as the Gaussian mixed models have it (method of Kuznetsova,
// Brockhoff & Christensen 2017; lmerTest):
//
//     df(l) = 2 (lᵀVl)² / (gᵀ A g),   g = ∂(lᵀVl)/∂ϑ,   A = H⁻¹,
//
// with ϑ = (ln λ_k for the penalties not on a bound of the search, ln σ²),
// H the Hessian of the REML criterion (the negative restricted
// log-likelihood, half the deviance) in ϑ at the estimate. The df does not
// depend on the parameterisation of ϑ at an interior optimum (g transforms
// with the Jacobian J of the change of coordinates and A with J⁻¹ J⁻ᵀ), so
// these are lmerTest's df: for s(g, bs=re) the variance of the random
// effect is σ²/λ (V12), a smooth reparameterisation of lmerTest's (θ, σ).
//
// The criterion with σ² = e^τ not profiled out (D = min_β ‖y − Xβ‖² +
// β'S_λβ, N = n − M_p):
//     V(ρ, τ) = D(ρ) e^{−τ}/2 + (N/2)(τ + ln 2π) + ½ ln|X'X + S_λ| − ½ ln|S_λ|₊,
// ρ_k = ln λ_k. Its derivatives at τ̂ = ln(D/N), from those of the search
// (gaussian_derivs: D_m, D_mk, the derivatives of the two log-determinants):
//     ∂²V/∂ρ_m∂ρ_k = N D_mk/(2D) + ½ ∂_mk ln|X'X + S_λ| − ½ ∂_mk ln|S_λ|₊,
//     ∂²V/∂ρ_m∂τ   = −N D_m/(2D),     ∂²V/∂τ² = N/2.
// (The Schur complement of the τ block gives back the Hessian of the
// profiled criterion that the search uses, N/2 (D_mk/D − D_mD_k/D²) + ...)
// The covariance as a function of ϑ: ∂V/∂ρ_k = −σ² H_λ⁻¹ λ_k S_k H_λ⁻¹ =
// −(λ_k/σ²) V S_k V, ∂V/∂τ = V; Model::gam_satterthwaite_df forms g from
// V l and the roots of the S_k (see Model::satt_gam_pen).
//
// Smoothing parameters on a bound of the search are left out of ϑ: on the
// upper bound the variance of the term is zero (a boundary fit, where in
// lmerTest's coordinates the direction drops out of gᵀAg because ∂V/∂θ = 0
// at θ = 0), on the lower bound the term is in effect unpenalized (fixed).
// As for the mixed models (satterthwaite_setup, adapted from lmerTest's
// as_lmerModLT), H is inverted through its eigen-decomposition over the
// eigenvalues above 0.5e-8 (lmerTest's 1e-8 on the deviance Hessian), with
// a warning about the eigenvalues dropped; if the derivatives cannot be
// computed, the df and p-values are NaN with a warning, as there.
// Adapted from lmerTest 3.1-3 (Alexandra Kuznetsova, Per Bruun Brockhoff,
// Rune Haubo Bojesen Christensen; GNU GPL version 2 or later): the
// Moore–Penrose inverse of the Hessian and the wording of its warning, as in
// satterthwaite_setup (mixed_model.cpp); the Hessian and the Jacobian are
// analytic here, not numerical.
struct GamSatterthwaite
{
	bool ok = false;
	std::vector<intptr_t> free;   // penalties in ϑ
	Eigen::MatrixXd H;            // Hessian in ϑ ((m + 1) × (m + 1))
	Eigen::MatrixXd A;            // its (generalized) inverse
	String warning;
};

// N is the divisor of D in σ̂²: n − M_p for REML; n for ML, with T0 (see gaussian_derivs).
static GamSatterthwaite gam_satterthwaite_setup(const Eigen::MatrixXd &R0, const Eigen::VectorXd &f0, double r0,
                                                const PenaltySet &pen, const std::vector<Eigen::MatrixXd> &F,
                                                const std::vector<double> &ll, double N, const Eigen::MatrixXd *T0 = nullptr)
{
	using namespace Eigen;
	GamSatterthwaite out;
	const intptr_t K = pen.size();
	GaussianDerivs gd = gaussian_derivs(R0, f0, r0, pen, F, ll, false, T0);
	if (!gd.ok || !(gd.D > 0) || !(N > 0) || !gd.S1.allFinite() || !gd.S2.allFinite()) return out;
	for (intptr_t k = 0; k < K; k++)
		if (ll[(size_t) k] > LOG_LAMBDA_MIN + 1e-6 && ll[(size_t) k] < LOG_LAMBDA_MAX - 1e-6) out.free.push_back(k);
	const intptr_t m = (intptr_t) out.free.size();
	const double D = gd.D;
	MatrixXd H(m + 1, m + 1);
	for (intptr_t a = 0; a < m; a++)
	{
		const intptr_t ka = out.free[(size_t) a];
		for (intptr_t b = 0; b < m; b++)
		{
			const intptr_t kb = out.free[(size_t) b];
			H(a, b) = 0.5 * N * gd.D2(ka, kb) / D + 0.5 * gd.H2(ka, kb) - 0.5 * gd.S2(ka, kb);
		}
		H(a, m) = H(m, a) = -0.5 * N * gd.D1[ka] / D;
	}
	H(m, m) = 0.5 * N;
	H = 0.5 * (H + H.transpose()).eval();
	if (!H.allFinite()) return out;
	constexpr double TOL = 0.5e-8;
	SelfAdjointEigenSolver<MatrixXd> eig(H);
	if (eig.info() != Success) return out;
	const VectorXd ev = eig.eigenvalues();
	MatrixXd Ainv = MatrixXd::Zero(m + 1, m + 1);
	intptr_t n_negative = 0, n_zero = 0;
	for (intptr_t a = 0; a <= m; a++)
	{
		if (ev[a] > TOL)
			Ainv += eig.eigenvectors().col(a) * eig.eigenvectors().col(a).transpose() / ev[a];
		else if (ev[a] < -TOL)
			n_negative++;
		else
			n_zero++;
	}
	out.H = H;
	out.A = Ainv;
	out.ok = true;
	if (n_negative > 0 || n_zero > 0)
	{
		String parts;
		if (n_negative > 0) parts = String::format("%d negative", (int) n_negative);
		if (n_zero > 0)
		{
			if (!parts.empty()) parts.append(String(" and "));
			parts.append(String::format("%d near-zero", (int) n_zero));
		}
		out.warning = String::format(
			"The Hessian of the REML criterion in the variance parameters (the smoothing parameters and the residual "
			"variance) has %s eigenvalue(s): as lmerTest does, the Satterthwaite degrees of freedom were computed with "
			"its generalized inverse, which ignores the uncertainty of the variance parameters in those directions; "
			"the degrees of freedom and p-values may be too large.", parts.data());
	}
	return out;
}

// ── EDF of the AIC and BIC of a GAM ─────────────────────────────────────
//
// The AIC of a penalized fit with p' = tr(F), F = (X'WX + S_λ)⁻¹X'WX, treats
// the smoothing parameters as known, and prefers the larger model too often,
// above all when a smooth or a random effect is close to zero. Wood, Pya &
// Säfken (2016, Journal of the American Statistical Association 111, §4 and 5)
// count p' = tr(V' X'WX)/φ, where V' = V_β + J V_ρ J' + V'' adds the uncertainty
// of the estimated ρ = ln λ (and of the other parameters of the criterion: σ²,
// or those of the family) to the covariance V_β = φ (X'WX + S_λ)⁻¹:
//   J = ∂β̂/∂ρ, V_ρ the inverse of the Hessian H of the REML or ML criterion;
//   V'' = φ Σ_ij V_ρ,ij (∂R̃⁻¹/∂ρ_i)(∂R̃⁻¹/∂ρ_j)', R̃'R̃ = X'WX + S_λ.
// As in mgcv, the weights are held fixed in V'', V_ρ is there the inverse of
// H + I/10 (a vague prior, since H can be singular), the negative eigenvalues
// of H are ignored, and p' does not exceed 2 tr(F) − tr(FF).
//
// Only the trace is needed. With Q = R_x R̃⁻¹ (R_x'R_x = X'WX), A_i = E_i R̃⁻¹
// (E_i'E_i = S_i) and Φ the upper triangle of a matrix with half its diagonal,
// ∂R̃⁻¹/∂ρ_i = −R̃⁻¹ Φ(λ_i A_i'A_i), so that, with V_ρ = Σ_l v_l v_l',
// tr(V'' X'WX)/φ = Σ_l ‖Q Φ(Σ_i v_li λ_i A_i'A_i)‖²: one p × p matrix at a time.
//
// Adapted from gam.fit3.post.proc(), Vb.corr() and logLik.gam() of mgcv 1.9-4
// (Copyright (C) Simon N. Wood; GNU GPL version 2 or later): the definition,
// the prior of V'' and the limit. bam(), which leaves V'' out, gives slightly
// lower values.
//
// penalties: those of the first rows of H, which are not on a bound of the
// search: on a bound, J and ∂R̃⁻¹/∂ρ are zero. The other rows are the other
// parameters. Ja has the columns of Ha. Returns tr(F) if it cannot be computed.
static double corrected_edf(double edf, const Eigen::MatrixXd &Rx, const Eigen::MatrixXd &Rt_inv, double phi,
                            const PenaltySet &pen, const std::vector<double> &ll, const std::vector<intptr_t> &penalties,
                            const Eigen::MatrixXd &Ha, const Eigen::MatrixXd &Ja)
{
	using namespace Eigen;
	if (!(phi > 0) || !Ha.allFinite() || !Ja.allFinite()) return edf;

	// The parameters without curvature are left out. Where the criterion is flat because a term is reduced to its null
	// space (λ → ∞) or is not penalized (λ → 0), J_i and H_ii are proportional, so that the term J_i²/H_ii is of
	// the order of H_ii, but its rounding error is not.
	std::vector<intptr_t> keep, free;
	for (intptr_t i = 0; i < Ha.rows(); i++)
	{
		if (!(Ha(i, i) > 1e-6)) continue;
		keep.push_back(i);
		if (i < (intptr_t) penalties.size()) free.push_back(penalties[(size_t) i]);
	}
	const intptr_t p = Rt_inv.cols(), m = (intptr_t) free.size();
	if (m == 0) return edf;
	MatrixXd H((intptr_t) keep.size(), (intptr_t) keep.size()), J(p, (intptr_t) keep.size());
	for (size_t i = 0; i < keep.size(); i++)
	{
		J.col((intptr_t) i) = Ja.col(keep[i]);
		for (size_t j = 0; j < keep.size(); j++) H((intptr_t) i, (intptr_t) j) = Ha(keep[i], keep[j]);
	}
	SelfAdjointEigenSolver<MatrixXd> eig(H);
	if (eig.info() != Success) return edf;
	const VectorXd ev = eig.eigenvalues();
	const intptr_t d = ev.size();

	VectorXd a(d), b(d);
	for (intptr_t i = 0; i < d; i++)
	{
		a[i] = ev[i] > 0 ? 1.0 / std::sqrt(ev[i]) : 0.0;
		b[i] = 1.0 / std::sqrt(std::max(ev[i], 0.0) + 0.1);
	}
	const double first = (Rx * (J * (eig.eigenvectors() * a.asDiagonal()))).squaredNorm() / phi;

	const MatrixXd Q = Rx * Rt_inv;
	const MatrixXd V = eig.eigenvectors().topRows(m) * b.asDiagonal();
	std::vector<MatrixXd> A((size_t) m);
	for (intptr_t i = 0; i < m; i++)
	{
		auto &pm = pen.penalties[(size_t) free[(size_t) i]];
		A[(size_t) i] = std::sqrt(std::pow(10.0, ll[(size_t) free[(size_t) i]])) * (pm.E * Rt_inv.middleRows(pm.col_start, pm.col_count));
	}
	// The covariance of the ρ is VV', also the sum over the d eigenvectors: m columns are enough.
	SelfAdjointEigenSolver<MatrixXd> cov(V * V.transpose());
	if (cov.info() != Success) return edf;
	double second = 0;
	for (intptr_t l = 0; l < m; l++)
	{
		if (!(cov.eigenvalues()[l] > 0)) continue;
		MatrixXd M = MatrixXd::Zero(p, p);
		for (intptr_t i = 0; i < m; i++)
			M.selfadjointView<Upper>().rankUpdate(A[(size_t) i].transpose(), cov.eigenvectors()(i, l));
		M.diagonal() *= 0.5;
		second += cov.eigenvalues()[l] * (Q * M.triangularView<Upper>()).squaredNorm();
	}
	const double limit = 2.0 * edf - (Q.transpose() * Q).squaredNorm();
	const double corrected = std::min(edf + first + second, limit);
	return std::isfinite(corrected) ? std::max(corrected, edf) : edf;
}

// PHON_DIAG_GAM_SATT=1: the analytic Hessian of gam_satterthwaite_setup
// against central differences of the unprofiled criterion (printed).
static void check_gam_satterthwaite_hessian(const GamSatterthwaite &st, const Eigen::MatrixXd &R0,
                                            const Eigen::VectorXd &f0, double r0, const PenaltySet &pen,
                                            const std::vector<Eigen::MatrixXd> &F, const std::vector<double> &ll,
                                            double N)
{
	using namespace Eigen;
	const intptr_t m = (intptr_t) st.free.size();
	GaussianDerivs g0 = gaussian_derivs(R0, f0, r0, pen, F, ll, false);
	if (!g0.ok) return;
	const double tau0 = std::log(g0.D / N);
	auto value = [&](const VectorXd &x) -> double {
		std::vector<double> l2 = ll;
		for (intptr_t a = 0; a < m; a++) l2[(size_t) st.free[(size_t) a]] += x[a] / M_LN10;
		GaussianDerivs g = gaussian_derivs(R0, f0, r0, pen, F, l2, false);
		if (!g.ok) return std::numeric_limits<double>::quiet_NaN();
		const double tau = tau0 + x[m];
		return 0.5 * g.D * std::exp(-tau) + 0.5 * N * (tau + std::log(2.0 * M_PI)) + 0.5 * g.ldH - 0.5 * pen.log_pdet(l2);
	};
	const double h = 1e-3;
	MatrixXd Hfd(m + 1, m + 1);
	VectorXd z = VectorXd::Zero(m + 1), grad(m + 1);
	const double f00 = value(z);
	for (intptr_t a = 0; a <= m; a++)
	{
		VectorXd xp = z, xm = z;
		xp[a] += h;
		xm[a] -= h;
		const double fp = value(xp), fm = value(xm);
		grad[a] = (fp - fm) / (2.0 * h);
		Hfd(a, a) = (fp - 2.0 * f00 + fm) / (h * h);
		for (intptr_t b = a + 1; b <= m; b++)
		{
			VectorXd pp = z, pm = z, mp = z, mm = z;
			pp[a] += h; pp[b] += h; pm[a] += h; pm[b] -= h; mp[a] -= h; mp[b] += h; mm[a] -= h; mm[b] -= h;
			Hfd(a, b) = Hfd(b, a) = (value(pp) - value(pm) - value(mp) + value(mm)) / (4.0 * h * h);
		}
	}
	std::fprintf(stderr, "[PHON_DIAG_GAM_SATT] %ld variance parameters (%ld smoothing parameters in, %ld on a bound); "
	             "max |H analytic - FD| = %.3g (max |H| %.3g); max |gradient| = %.3g\n", (long) (m + 1), (long) m,
	             (long) (pen.size() - m), (st.H - Hfd).cwiseAbs().maxCoeff(), st.H.cwiseAbs().maxCoeff(),
	             grad.cwiseAbs().maxCoeff());
	for (intptr_t a = 0; a <= m; a++)
	{
		std::fprintf(stderr, "[PHON_DIAG_GAM_SATT]  ");
		for (intptr_t b = 0; b <= m; b++) std::fprintf(stderr, " %12.6g/%-12.6g", st.H(a, b), Hfd(a, b));
		std::fprintf(stderr, "\n");
	}
}

Model penalized_lm(const Array<double> &y, const Array<double> &X,
                   intptr_t n_parametric,
                   const std::vector<SmoothColumnRange> &smooth_ranges,
                   FittingCallback progress,
                   const Array<double> &offset,
                   Method method,
                   double ar_rho,
                   const std::vector<intptr_t> &ar_starts,
                   const PriorSpec *priors,
                   const Array<String> *coef_names,
                   bool satterthwaite)
{
	using namespace Eigen;

	validate_penalized_inputs(y, X);
	if (!(std::abs(ar_rho) < 1.0))
		throw error("The AR(1) coefficient rho must lie strictly between -1 and 1 (got %)", ar_rho);

	// The criterion: GCV, or a Laplace marginal likelihood (`marginal`), REML
	// or, with `ml`, ML (see "ML selection of smoothing parameters").
	// A Bayesian fit starts from the REML estimate of the smoothing
	// parameters: REML is their marginal likelihood (see "Bayesian GAMs").
	bool ml = method == Method::ML;
	bool marginal = method != Method::GCV;
	const bool bayes = priors != nullptr;
	if (bayes)
	{
		if (ar_rho != 0.0) throw error("AR(1) residuals are not available for Bayesian models");
		marginal = true;
		ml = false;
	}
	const char *crit_name = ml ? "ML" : (marginal ? "REML" : "GCV");

	intptr_t n = y.size();
	intptr_t p = X.ncol();
	const PenaltySet pen = make_penalty_set(smooth_ranges, p);
	intptr_t K = pen.size(); // number of penalties (smoothing parameters)

	Map<Matrix<double>> Xm(const_cast<double *>(X.data()), n, p);
	Map<ColVector<double>> ym(const_cast<double *>(y.data()), n);

	// For Gaussian with identity link, absorb offset into the response:
	// y_work = y - offset, then solve (X'X + λS)β = X'y_work.
	VectorXd ym_work = ym;
	if (!offset.empty()) {
		Map<const VectorXd> off(offset.data(), n);
		ym_work -= off;
	}

	// ── AR(1) residuals (mgcv's bam(rho, AR.start)) ─────────────
	//
	// Acknowledgement: this is adapted from the AR(1) model of mgcv's bam(),
	// by Simon N. Wood (R package mgcv, Copyright (C) Simon N. Wood, GPL-2 or
	// later; https://CRAN.R-project.org/package=mgcv), read in mgcv 1.9-3
	// (R/bam.r): the row weights of bam.fit() (leading diagonal
	// ld = 1/√(1 − ρ²), sub-diagonal −ρ·ld, reset to 1 and 0 at each
	// AR.start, applied there with rwMatrix(), here by a direct recurrence)
	// and the log-determinant correction bam() makes to its REML score and AIC.
	//
	// With e ~ AR(1), Cov(e) = σ² C, and the transform L with L'L = C⁻¹
	// keeps the first row of each series and maps every later row to
	// (z_t − ρ z_{t−1}) / √(1 − ρ²): L e is then i.i.d. N(0, σ²). The whole
	// penalized fit runs on (L y, L X); the offset was already absorbed into
	// y. The Jacobian of the transform, log|L| = (n − n_series) log(ld),
	// ld = 1/√(1 − ρ²), is added to the log-likelihood and subtracted from
	// the REML score (mgcv's bam does the same to m$gcv.ubre and the AIC).
	// Xw, yw are the working (transformed) design and response; without AR
	// they are X (not copied) and y − offset.
	const bool has_ar = ar_rho != 0.0;
	std::vector<char> ar_start(n, 0);
	double ar_logdet = 0;
	MatrixXd Xw_ar;
	VectorXd yw = ym_work;
	if (has_ar)
	{
		Xw_ar = Xm;
		ar_start[0] = 1;
		for (auto i : ar_starts) if (i >= 0 && i < n) ar_start[i] = 1;
		intptr_t n_series = 0;
		for (char c : ar_start) n_series += c;
		const double ld = 1.0 / std::sqrt(1.0 - ar_rho * ar_rho);
		// Bottom-up, so that row i − 1 is still untransformed when row i is.
		for (intptr_t i = n - 1; i > 0; i--)
		{
			if (ar_start[i]) continue;
			Xw_ar.row(i) = (Xw_ar.row(i) - ar_rho * Xw_ar.row(i - 1)) * ld;
			yw[i] = (yw[i] - ar_rho * yw[i - 1]) * ld;
		}
		ar_logdet = (double) (n - n_series) * std::log(ld);
	}

	const Eigen::Ref<const MatrixXd> Xw = has_ar ? Eigen::Ref<const MatrixXd>(Xw_ar) : Eigen::Ref<const MatrixXd>(Xm);

	// ── Per-penalty λ optimization ───────────────────────────────
	//
	// Criterion, as mgcv's gam():
	//   GCV (method = "GCV.Cp", the default):
	//     V(λ) = n RSS / (n − τ)²,  τ = tr((X'X + S_λ)⁻¹ X'X)
	//   REML (method = "REML"), with the scale φ profiled out:
	//     V(λ) = (n − M_p)/2 · (1 + log(2π φ̂)) + ½ log|X'X + S_λ| − ½ log|S_λ|₊
	//     φ̂ = (RSS + β̂'S_λβ̂) / (n − M_p)
	//   where M_p = p − rank(S_λ) is the dimension of the unpenalized space.
	//   This is mgcv's REML score (m$gcv.ubre) at its optimum: the same
	//   expression with φ free reduces to it at φ = φ̂.
	//   ML (method = "ML"; see "ML selection of smoothing parameters"):
	//     V(λ) = n/2 · (1 + log(2π φ̂)) + ½ log|U_r'(X'X + S_λ)U_r| − ½ log|S_λ|₊
	//     φ̂ = (RSS + β̂'S_λβ̂) / n
	//   with log|U_r'(X'X + S_λ)U_r| = log|X'X + S_λ| + log|T₀'(X'X + S_λ)⁻¹T₀|.
	//
	// For K=1 or K=0 this reduces to the single-λ case.
	// For K>1, we cycle: optimize λ_j holding others fixed, repeat.

	std::vector<double> log_lambda(K, 0.0); // log10(λ_j), initialized to 0.0 (λ=1)

	auto build_S = [&](const std::vector<double> &ll) -> MatrixXd { return pen.build(ll, p); };

	const double n_minus_Mp = (double) n - (double) (p - pen.rank);
	// The divisor of D in φ̂ and the factor of the log-likelihood part of the
	// criterion: n − M_p under REML, n under ML.
	const double n_crit = ml ? (double) n : n_minus_Mp;
	const MatrixXd T0 = ml ? null_space_basis(pen, p) : MatrixXd();

	// The criterion is evaluated through QR factorisations rather than the
	// normal equations, as mgcv does: with λ near 1e12 (a smooth close to
	// its penalty null space), X'X + S_λ has a condition number near 1e12
	// and solving it loses ~6 digits of RSS + β'S_λβ, enough for the search
	// to settle in rounding noise. Here Xw = Q R once, and at each λ
	//   [R; √λ_1 E_1; √λ_2 E_2; ...] = Q̃ R̃,   E_m'E_m = S_m,
	// so that R̃'R̃ = X'X + S_λ without forming the sum (each penalty keeps
	// its own root, however large or small its λ). Then
	//   log|X'X + S_λ| = 2 Σ log|R̃_ii|,
	//   RSS + β̂'S_λβ̂ = ‖y − Q f‖² + ‖tail of Q̃'[f; 0]‖²,   f = Q'y,
	//   β̂ = R̃⁻¹ (Q̃'[f; 0])_{1..p},  τ = tr((X'X + S_λ)⁻¹ X'X) = ‖R R̃⁻¹‖²_F.
	// (See weighted_qr and stacked_qr.)
	const intptr_t m0 = std::min(n, p);
	MatrixXd R0;
	VectorXd f0;
	double r0 = 0;
	// A large design (more than 4 million entries, 32 MB) is factorised by
	// blocks of rows (blocked_qr), which needs no copy of it. A Bayesian fit
	// keeps the factorisation it had.
	// With random smooths or random effects that hold a good part of the
	// columns, by their block structure (BlockPlan); a Bayesian fit keeps the
	// factorisation it had.
	const BlockPlan bplan = bayes ? BlockPlan() : make_block_plan(Xw, pen);
	MatrixXd Rp;   // the plan's triangular factor (in its column order)
	VectorXd fp;
	const bool large_design = !bayes && (double) n * (double) p > 4e6 && n > 8 * p;
	if (bplan.active)
		grouped_tall_qr(Xw, VectorXd(), &yw, bplan, R0, &f0, &r0, &Rp, &fp);
	else if (large_design)
		blocked_qr(Xw, yw, R0, f0, r0);
	else
		weighted_qr(Xw, VectorXd(), &yw, R0, &f0, &r0);
	// X'X (of the working model) for the EDF and the tests: R'R, a product of
	// p × p triangular matrices, rather than the n × p product (the same
	// matrix to rounding); a Bayesian fit keeps the n × p product.
	MatrixXd XtX;
	if (bayes)
		XtX = Xw.transpose() * Xw;
	else
	{
		XtX = MatrixXd::Zero(p, p);
		XtX.selfadjointView<Lower>().rankUpdate(R0.transpose());
		XtX = XtX.selfadjointView<Lower>();
	}
	intptr_t extra_rows = 0;
	for (auto &pm : pen.penalties) extra_rows += pm.E.rows();

	// QR of [R; √λ_1 E_1; ...] and Q̃'[f; 0] at log10(λ) values ll.
	const intptr_t qr_rows = m0 + extra_rows;
	auto factor = [&](const std::vector<double> &ll, VectorXd &z) -> HouseholderQR<MatrixXd> {
		HouseholderQR<MatrixXd> qr;
		stacked_qr(R0, pen, ll, qr, &f0, &z);
		return qr;
	};

	// ML by the block structure: the null space must have no direction on
	// the grouped columns (random effects and random smooths are fully
	// penalized); its rows on the rest columns, in the plan's order.
	MatrixXd T0_rest;
	bool grouped_value = bplan.active && marginal;
	if (grouped_value && ml)
	{
		for (intptr_t j = 0; j < bplan.pF && grouped_value; j++)
			grouped_value = T0.row(bplan.perm[(size_t) j]).cwiseAbs().maxCoeff() == 0.0;
		if (grouped_value)
		{
			T0_rest.resize(bplan.pR, T0.cols());
			for (intptr_t c = 0; c < bplan.pR; c++) T0_rest.row(c) = T0.row(bplan.perm[(size_t) (bplan.pF + c)]);
		}
	}

	int n_score = 0;   // evaluations of the criterion (PHON_DIAG_SMOOTH_SEARCH=compare)
	auto score = [&](const std::vector<double> &ll) -> double {
		n_score++;
		const intptr_t rows = qr_rows;
		if (rows < p) return 1e30;
		if (grouped_value)
		{
			// The same criterion by the block structure (grouped_stacked_value).
			double ldM = 0, D = 0, ld0 = 0;
			if (!grouped_stacked_value(Rp, fp, r0, pen, ll, bplan, ldM, D, ml ? &T0_rest : nullptr, ml ? &ld0 : nullptr))
				return 1e30;
			const double phi = D / n_crit;
			if (!(phi > 0) || n_crit <= 0) return 1e30;
			const double ldS = pen.log_pdet(ll);
			if (!std::isfinite(ldS)) return 1e30;
			if (ml) ldM += ld0;
			return 0.5 * n_crit * (1.0 + std::log(2.0 * M_PI * phi)) + 0.5 * ldM - 0.5 * ldS - ar_logdet;
		}
		VectorXd z;
		HouseholderQR<MatrixXd> qr = factor(ll, z);
		auto Rt = qr.matrixQR().topRows(p).triangularView<Upper>();
		if (!marginal)
		{
			VectorXd b = Rt.solve(z.head(p));
			double rss = r0 + (f0 - R0 * b).squaredNorm();
			// τ = ‖R R̃⁻¹‖²_F = ‖R̃⁻ᵀ R'‖²_F.
			MatrixXd T = Rt.transpose().solve(R0.transpose());
			double edf = T.squaredNorm();
			double denom = (double) n - edf;
			return (denom > 0.5) ? (double) n * rss / (denom * denom) : 1e30;
		}
		double rss_pen = r0 + z.tail(rows - p).squaredNorm();
		double phi = rss_pen / n_crit;
		if (!(phi > 0) || n_crit <= 0) return 1e30;
		double ldM = 0;
		for (intptr_t i = 0; i < p; i++)
		{
			double d = std::abs(qr.matrixQR()(i, i));
			if (!(d > 0)) return 1e30;
			ldM += 2.0 * std::log(d);
		}
		if (ml)
		{
			const double ld0 = ml_null_log_det(qr.matrixQR().topRows(p), T0);
			if (!std::isfinite(ld0)) return 1e30;
			ldM += ld0;
		}
		double ldS = pen.log_pdet(ll);
		if (!std::isfinite(ldS)) return 1e30;
		return 0.5 * n_crit * (1.0 + std::log(2.0 * M_PI * phi)) + 0.5 * ldM - 0.5 * ldS
		       - ar_logdet;
	};

	auto fixed_ll = read_diag_fixed_log_lambda();
	bool gcv_overridden = false;
	if (fixed_ll.has_value())
	{
		if ((intptr_t) fixed_ll->size() != K)
		{
			std::fprintf(stderr,
				"[PHON_DIAG_FIXED_LOG_LAMBDA] expected %lld value(s) for this model, got %lld; ignoring override.\n",
				(long long) K, (long long) fixed_ll->size());
		}
		else
		{
			log_lambda = std::move(*fixed_ll);
			gcv_overridden = true;
		}
	}

	// The derivative-free search (the only one before the derivative-based
	// search was added; see "Derivative-based smoothing-parameter search"):
	// the fallback of the Newton search, the search of Bayesian fits (whose
	// starting point stays as it was), and PHON_DIAG_SMOOTH_SEARCH=old.
	auto old_search = [&]() {
	// Step 1: Initialize with a common λ.
	//
	// The penalties are scaled as in mgcv (scale.penalty), on which the optimal
	// λ grows roughly in proportion to n, and near-linear smooths have large
	// optima (mgcv reports log10(sp) > 10 for some). Hence the asymmetric range
	// log10(λ) ∈ [−5, 12].
	if (K > 0)
	{
		double best = std::numeric_limits<double>::max();
		for (int g = -50; g <= 120; g++)
		{
			std::vector<double> ll(K, 0.1 * g);
			double v = score(ll);
			if (v < best)
			{
				best = v;
				log_lambda = ll;
			}
		}
	}

	// Step 2: Alternating optimization.
	int total_steps = std::max(K * 41 * 5, (intptr_t)1);
	int step = 0;
	if (progress) progress(0, total_steps);

	int max_cycles = (K > 1) ? 10 : 1; // single smooth needs no alternating

	for (int cycle = 0; cycle < max_cycles; cycle++)
	{
		double max_change = 0;

		for (intptr_t j = 0; j < K; j++)
		{
			double best = std::numeric_limits<double>::max();
			double best_log_lam = log_lambda[j];
			std::vector<double> ll = log_lambda;

			// Coarse grid: 31 points around current value ± 3.45
			double center = log_lambda[j];
			for (int g = -15; g <= 15; g++)
			{
				ll[j] = std::clamp(center + 0.23 * g, LOG_LAMBDA_MIN, LOG_LAMBDA_MAX);
				double v = score(ll);
				if (v < best)
				{
					best = v;
					best_log_lam = ll[j];
				}
			}

			// Fine grid: 11 points around best
			double lo = best_log_lam - 0.25;
			double hi = best_log_lam + 0.25;
			for (int g = 0; g <= 10; g++)
			{
				ll[j] = std::clamp(lo + (hi - lo) * g / 10.0, LOG_LAMBDA_MIN, LOG_LAMBDA_MAX);
				double v = score(ll);
				if (v < best)
				{
					best = v;
					best_log_lam = ll[j];
				}
			}

			double change = std::abs(best_log_lam - log_lambda[j]);
			if (change > max_change) max_change = change;
			log_lambda[j] = best_log_lam;

			step += 41;
			if (progress) progress(std::min(step, total_steps), total_steps);
		}

		// Convergence: all log(λ) changed by less than 0.05 (≈ 12% in λ)
		if (max_change < 0.05 && cycle > 0) break;
	}

	// Step 3: Nelder–Mead polish of all log10(λ_j) jointly (see the GLM
	// path), below the coordinate search's 0.05 resolution.
	if (K > 0)
	{
		double best = score(log_lambda);
		auto eval = [&](const VectorXd &x) -> double {
			std::vector<double> ll(K);
			for (intptr_t j = 0; j < K; j++) ll[j] = std::clamp(x[j], LOG_LAMBDA_MIN, LOG_LAMBDA_MAX);
			double v = score(ll);
			if (v < best) { best = v; log_lambda = ll; }
			return v;
		};
		VectorXd x0(K);
		for (intptr_t j = 0; j < K; j++) x0[j] = log_lambda[j];
		nelder_mead(eval, x0, best, 0.1);
	}

	if (progress) progress(total_steps, total_steps);

	};

	// The search (see "Derivative-based smoothing-parameter search"): the best
	// common λ on a grid of whole decades; coordinate cycles from there
	// (coordinate_cycles); then rounds of Newton steps with the analytic
	// gradient and Hessian of the criterion (gaussian_derivs) followed by the
	// escape test (a sweep of every coordinate over every decade of its range,
	// the pair moves within terms of several smoothing parameters, a fine
	// sweep near the current point, the other basins of each smoothing
	// parameter: coordinate_sweep, block_pair_sweep, rival_basin_sweep), until
	// the escape test finds nothing lower. The
	// REML criterion with the scale profiled out,
	//   V = N/2 (1 + log(2π D/N)) + ½ log|H| − ½ log|S_λ|₊,  N = n − M_p,
	// has ∂V/∂ρ_m = N D_m/(2D) + ½ ∂_m log|H| − ½ ∂_m log|S_λ|₊ and
	//   ∂²V/∂ρ_m∂ρ_k = N/2 (D_mk/D − D_m D_k/D²) + ½ ∂_mk log|H| − ½ ∂_mk log|S_λ|₊;
	// GCV, V = n RSS/(n − τ)², has ∂V/∂ρ_k = V a_k, a_k = RSS_k/RSS + 2τ_k/(n − τ), and
	//   ∂²V/∂ρ_k∂ρ_m = V a_k a_m + V (RSS_km/RSS − RSS_k RSS_m/RSS² + 2τ_km/(n − τ) + 2τ_kτ_m/(n − τ)²)
	// (ρ = ln λ; the search is in log10 λ, hence the factors ln 10).
	//
	// Flat directions. Where the criterion keeps decreasing, ever more slowly,
	// as a smoothing parameter grows (a term reduced to its null space; a
	// random-effect or random smooth whose variance is zero), the Newton
	// iteration stops once the remaining decrease is negligible, and where it
	// stops depends on the tolerance. The derivative-free search went on to
	// the bound of the search in such cases (any grid point with a lower
	// value was taken), and what is reported depends on it: the note on a
	// zero variance, the check of the bounds, well_identified. The sweeps of
	// the escape test include the bounds and take any lower point, as that
	// search did, so such a smoothing parameter ends on the bound too.
	const std::vector<MatrixXd> penalty_roots = range_space_roots(pen);
	std::vector<std::pair<intptr_t, intptr_t>> term_blocks;
	for (auto &b : pen.blocks) term_blocks.emplace_back(b.first, b.count);
	int n_derivs = 0, newton_iterations = 0;
	auto gauss_point = [&](const VectorXd &x) -> CriterionPoint {
		CriterionPoint c;
		n_score++;
		n_derivs++;
		std::vector<double> ll(x.data(), x.data() + K);
		GaussianDerivs gd = gaussian_derivs(R0, f0, r0, pen, penalty_roots, ll, !marginal, ml ? &T0 : nullptr);
		if (!gd.ok) return c;
		const double L1 = M_LN10, L2 = M_LN10 * M_LN10;
		if (marginal)
		{
			const double phi = gd.D / n_crit;
			if (!(phi > 0) || n_crit <= 0) return c;
			const double ldS = pen.log_pdet(ll);
			if (!std::isfinite(ldS)) return c;
			const double N = n_crit, D = gd.D;
			c.v = 0.5 * N * (1.0 + std::log(2.0 * M_PI * phi)) + 0.5 * gd.ldH - 0.5 * ldS - ar_logdet;
			c.g = L1 * (0.5 * N / D * gd.D1 + 0.5 * gd.H1 - 0.5 * gd.S1);
			c.H = L2 * (0.5 * N * (gd.D2 / D - gd.D1 * gd.D1.transpose() / (D * D)) + 0.5 * gd.H2 - 0.5 * gd.S2);
		}
		else
		{
			const double denom = (double) n - gd.tau;
			if (!(denom > 0.5) || !(gd.rss > 0)) return c;
			const double V = (double) n * gd.rss / (denom * denom);
			VectorXd a = gd.rss1 / gd.rss + 2.0 * gd.tau1 / denom;
			c.v = V;
			c.g = L1 * V * a;
			c.H = L2 * V * (a * a.transpose() + gd.rss2 / gd.rss - gd.rss1 * gd.rss1.transpose() / (gd.rss * gd.rss)
			                + 2.0 * gd.tau2 / denom + 2.0 * gd.tau1 * gd.tau1.transpose() / (denom * denom));
		}
		c.H = 0.5 * (c.H + c.H.transpose()).eval();
		// With a block plan, the value of the search is the grouped one (the same
		// to rounding): every comparison of the search is then between values
		// computed the same way.
		if (grouped_value) c.v = score(ll);
		c.ok = std::isfinite(c.v) && c.g.allFinite() && c.H.allFinite();
		return c;
	};
	auto gauss_value = [&](const VectorXd &x) -> double {
		std::vector<double> ll(x.data(), x.data() + K);
		return score(ll);
	};
	const bool diag_derivs = read_diag_smooth_derivs();
	auto newton_search = [&]() -> bool {
		const VectorXd lo = VectorXd::Constant(K, LOG_LAMBDA_MIN), hi = VectorXd::Constant(K, LOG_LAMBDA_MAX);
		double v = std::numeric_limits<double>::infinity(), common = 0;
		for (int g = -5; g <= 12; g++)
		{
			std::vector<double> ll(K, (double) g);
			const double s = score(ll);
			if (s < v) { v = s; common = (double) g; }
		}
		if (!std::isfinite(v) || v >= 1e30) return false;
		VectorXd x = VectorXd::Constant(K, common);
		if (diag_derivs) check_criterion_derivatives(crit_name, gauss_point, gauss_value, x);
		const bool trace_search = std::getenv("PHON_DIAG_SMOOTH_STATS") && std::string(std::getenv("PHON_DIAG_SMOOTH_STATS")) == "2";
		auto trace_at = [&](const char *what) {
			if (!trace_search) return;
			std::fprintf(stderr, "[PHON_DIAG_SMOOTH_STATS] %s: V = %.12g, x =", what, v);
			for (intptr_t i = 0; i < K; i++) std::fprintf(stderr, " %.4f", x[i]);
			std::fprintf(stderr, "\n");
		};
		trace_at("common start");
		coordinate_cycles(gauss_value, x, v, K, lo, hi, 6);
		trace_at("after coordinate cycles");
		// Stopping rule (audit A4-F5): a predicted decrease below 1e-14 of the
		// REML criterion's scale (1e-12 before batch 14: λ then stopped up to
		// 4e-5 short in ln λ where the criterion is flat, enough to move
		// standard errors and Satterthwaite's df by 1e-5), or 1e-12 of the GCV
		// score, which is relative to the score itself and so does not depend
		// on the unit of the response.
		auto ftol_of = [&](double val) { return marginal ? 1e-14 * (1.0 + std::abs(val)) : 1e-12 * std::abs(val); };
		int it_total = 0;
		auto tick = [&]() { newton_iterations++; if (progress) progress(std::min(++it_total, 99), 100); };
		// Newton, then the coarse sweep, until the sweep finds nothing better;
		// then the fine sweep, and if it finds better, again from the start.
		bool settled = false;
		for (int round = 0; round < 16 && !settled; round++)
		{
			NewtonOutcome r = newton_box_search(gauss_point, gauss_value, x, v, lo, hi, ftol_of, 200, tick);
			if (!r.converged) return false;
			trace_at("after Newton");
			SweepProfile coarse;
			if (coordinate_sweep(gauss_value, x, v, sweep_grids(x, K, lo, hi, false), nullptr, 0.0, 0.0, &coarse)) { trace_at("coarse sweep moved"); continue; }
			// The escape moves count only if they gain more than rounding (else
			// flat stretches would start round after round).
			const double gain = 1e-11 * (1.0 + std::abs(v));
			if (block_pair_sweep(gauss_value, x, v, term_blocks, gain)) { trace_at("pair moves moved"); continue; }
			settled = !coordinate_sweep(gauss_value, x, v, sweep_grids(x, K, lo, hi, true), nullptr, 0.25, gain);
			trace_at(settled ? "fine sweep: nothing" : "fine sweep moved");
			if (settled)
			{
				auto newton_from = [&](VectorXd &xs, double &vs) {
					return newton_box_search(gauss_point, gauss_value, xs, vs, lo, hi, ftol_of, 200, tick).converged;
				};
				settled = !rival_basin_sweep(gauss_point, gauss_value, x, v, K, lo, hi, gain, newton_from, &coarse);
				trace_at(settled ? "other basins: nothing" : "other basins moved");
			}
		}
		for (intptr_t j = 0; j < K; j++) log_lambda[j] = x[j];
		if (diag_derivs) check_criterion_derivatives(crit_name, gauss_point, gauss_value, x);
		return true;
	};

	if (!gcv_overridden && K > 0)
	{
		const SmoothSearch mode = bayes ? SmoothSearch::old : read_diag_smooth_search();
		if (mode == SmoothSearch::old)
			old_search();
		else
		{
			const auto t0 = std::chrono::steady_clock::now();
			const int e0 = n_score;
			const bool ok = newton_search();
			if (progress) progress(100, 100);
			if (std::getenv("PHON_DIAG_SMOOTH_STATS"))
				std::fprintf(stderr, "[PHON_DIAG_SMOOTH_STATS] gaussian %s p=%ld K=%ld: %s, %d criterion evaluations, "
				             "%d Newton iterations, %d with derivatives, %.2f s\n", crit_name, (long) p,
				             (long) K, ok ? "converged" : "failed", n_score - e0, newton_iterations, n_derivs,
				             seconds_since(t0));
			if (mode == SmoothSearch::compare)
			{
				const double t_new = seconds_since(t0);
				const int e_new = n_score - e0;
				const std::vector<double> ll_new = log_lambda;
				const double v_new = ok ? score(ll_new) : std::numeric_limits<double>::infinity();
				const auto t1 = std::chrono::steady_clock::now();
				const int e1 = n_score;
				std::fill(log_lambda.begin(), log_lambda.end(), 0.0);
				old_search();
				const double t_old = seconds_since(t1);
				const int e_old = n_score - e1;
				const double v_old = score(log_lambda);
				std::fprintf(stderr, "[PHON_DIAG_SMOOTH_SEARCH] gaussian %s n=%ld p=%ld K=%ld: new %s V=%.12g (%d evaluations, "
				             "%.2f s); old V=%.12g (%d evaluations, %.2f s); new - old = %.3g\n",
				             crit_name, (long) n, (long) p, (long) K, ok ? "converged" : "FAILED", v_new,
				             e_new, t_new, v_old, e_old, t_old, v_new - v_old);
				std::fprintf(stderr, "[PHON_DIAG_SMOOTH_SEARCH]   log10(lambda) new:");
				for (double v : ll_new) std::fprintf(stderr, " %.4f", v);
				std::fprintf(stderr, "\n[PHON_DIAG_SMOOTH_SEARCH]   log10(lambda) old:");
				for (double v : log_lambda) std::fprintf(stderr, " %.4f", v);
				std::fprintf(stderr, "\n");
				if (ok && v_new <= v_old) log_lambda = ll_new;
			}
			else if (!ok)
			{
				// Fallback: the old search, keeping whichever point is lower (the
				// Newton iteration may have failed after improving on it).
				const std::vector<double> ll_new = log_lambda;
				const double v_new = score(ll_new);
				std::fill(log_lambda.begin(), log_lambda.end(), 0.0);
				old_search();
				if (std::isfinite(v_new) && v_new < score(log_lambda)) log_lambda = ll_new;
			}
		}
	}

	// ── Bayesian fit: posterior mode of the hyperparameters ──────
	//
	// The hyperparameters are the standard deviation τ_m = c_m σ / √λ_m of
	// each penalty's smooth and the residual standard deviation σ, with
	// coordinates φ = (log τ_1, ..., log τ_K, log σ) (see "Bayesian GAMs").
	// With σ a hyperparameter in its own right (not profiled out) and the
	// priors N(μ_j, s_j²) of the parametric coefficients as P extra rows of
	// the least-squares problem (stacked_qr), the marginal likelihood of
	// the data is exact:
	//   −log p(y | λ, σ) = ½(n − M) log 2π + (n − p + r) log σ + D/(2σ²)
	//                      + ½ log|H| − ½ log|S_λ|₊ + Σ_j log s_j
	//   D = min_β ‖y − Xβ‖² + β'S_λβ + σ² Σ_j ((β_j − μ_j)/s_j)²
	//   H = X'X + S_λ + σ² diag(1/s_j²),  r = rank(S_λ),  M = p − r − P
	// (the REML criterion above is this expression at s_j = ∞, minimised
	// over σ), and β | y, λ, σ ~ N(β̂, σ² H⁻¹) with β̂ the minimiser.
	PriorRows prior_rows;
	std::vector<double> ref_sd;
	HyperEval hyper_eval;
	HyperRowOut without_row;
	HyperMode hyper_mode;
	double sigma_mode = 0;
	if (bayes)
	{
		prior_rows = make_prior_rows(*priors, coef_names, n_parametric);
		ref_sd = penalty_reference_sd(Xm, pen, smooth_ranges);
		const double M0 = (double) (p - pen.rank - prior_rows.size());

		// Called on several threads at once by the second stage of
		// hyper_integrate: it reads what it captures and writes nothing of it.
		// R0, f0, r0, n: the factorisation of the data and their number of rows.
		auto hyper_point = [&, M0](const MatrixXd &R0, const VectorXd &f0, double r0, intptr_t n, const VectorXd &phi,
		                           bool fit) -> HyperPoint {
			HyperPoint pt;
			const double log_sigma = phi[K], sigma = std::exp(log_sigma);
			if (!(sigma > 0) || !std::isfinite(sigma)) return pt;
			std::vector<double> ll(K);
			for (intptr_t m = 0; m < K; m++)
				ll[m] = std::clamp(2.0 * (std::log(ref_sd[m]) + log_sigma - phi[m]) / M_LN10,
				                   LOG_LAMBDA_MIN, LOG_LAMBDA_MAX);
			HouseholderQR<MatrixXd> qr;
			VectorXd t;
			if (!stacked_qr(R0, pen, ll, qr, &f0, &t, &prior_rows, sigma)) return pt;
			double ldH = stacked_log_det(qr, p);
			double ldS = pen.log_pdet(ll);
			if (!std::isfinite(ldH) || !std::isfinite(ldS)) return pt;
			double D = r0 + t.tail(t.size() - p).squaredNorm();
			double nll = 0.5 * ((double) n - M0) * std::log(2.0 * M_PI)
			             + (double) (n - p + pen.rank) * log_sigma + 0.5 * D / (sigma * sigma)
			             + 0.5 * ldH - 0.5 * ldS + prior_rows.log_sd_sum();
			// Priors, on the log scale of each hyperparameter (hence the Jacobians).
			double lp = priors->residual.log_density(sigma) + log_sigma;
			for (intptr_t m = 0; m < K; m++)
				lp += priors->variance_components.log_density(std::exp(phi[m])) + phi[m];
			pt.nlp = nll - lp;
			if (fit && std::isfinite(pt.nlp))
			{
				MatrixXd Rt = qr.matrixQR().topRows(p).triangularView<Upper>();
				MatrixXd Rt_inv = Rt.triangularView<Upper>().solve(MatrixXd::Identity(p, p));
				pt.beta = Rt_inv * t.head(p);
				pt.vcov = (sigma * sigma) * (Rt_inv * Rt_inv.transpose());
				pt.disp[0] = sigma;
				pt.log_lambda = ll;
			}
			return pt;
		};
		hyper_eval = [&, hyper_point](const VectorXd &phi, bool fit) { return hyper_point(R0, f0, r0, n, phi, fit); };
		without_row = [&, hyper_point](intptr_t row) -> HyperEval {
			struct Data { MatrixXd R; VectorXd f; double r = 0; };
			const auto data = std::make_shared<Data>();
			MatrixXd Xo(n - 1, p);
			VectorXd yo(n - 1);
			Xo << Xw.topRows(row), Xw.bottomRows(n - 1 - row);
			yo << yw.head(row), yw.tail(n - 1 - row);
			weighted_qr(Xo, VectorXd(), &yo, data->R, &data->f, &data->r);
			return [&, hyper_point, data](const VectorXd &phi, bool fit) { return hyper_point(data->R, data->f, data->r, n - 1, phi, fit); };
		};

		// Start from the REML estimate (σ̂² = D/(n − M_p) at the selected λ).
		VectorXd start(K + 1);
		{
			VectorXd z;
			factor(log_lambda, z);
			double sigma2 = (n_minus_Mp > 0) ? (r0 + z.tail(qr_rows - p).squaredNorm()) / n_minus_Mp : 0.0;
			if (!(sigma2 > 0)) sigma2 = 1e-10;
			start[K] = 0.5 * std::log(sigma2);
			for (intptr_t m = 0; m < K; m++)
				start[m] = std::log(ref_sd[m]) + start[K] - 0.5 * M_LN10 * log_lambda[m];
		}
		hyper_mode = hyper_find_mode([&](const VectorXd &phi) { return hyper_eval(phi, false).nlp; }, start, 0.02);
		sigma_mode = std::exp(hyper_mode.phi[K]);
		for (intptr_t m = 0; m < K; m++)
			log_lambda[m] = std::clamp(2.0 * (std::log(ref_sd[m]) + hyper_mode.phi[K] - hyper_mode.phi[m]) / M_LN10,
			                           LOG_LAMBDA_MIN, LOG_LAMBDA_MAX);
	}

	// ── Final fit at converged λ values ──────────────────────────

	// From the same QR factor as the criterion: R̃'R̃ = X'X + S_λ, so
	// β̂ = R̃⁻¹ z, (X'X + S_λ)⁻¹ = R̃⁻¹R̃⁻ᵀ, without solving the normal
	// equations (ill-conditioned when a λ is very large, see `score`).
	// A Bayesian fit is reported at the posterior mode of its
	// hyperparameters, with the priors of the parametric coefficients in the
	// factor; the integration over the hyperparameters comes last.
	MatrixXd S_final = build_S(log_lambda);
	if (qr_rows < p) throw error("Penalized regression: fewer observations and penalty rows than coefficients");
	VectorXd z_final;
	HouseholderQR<MatrixXd> qr_final;
	if (bayes)
		stacked_qr(R0, pen, log_lambda, qr_final, &f0, &z_final, &prior_rows, sigma_mode);
	else
		qr_final = factor(log_lambda, z_final);
	MatrixXd Rt_final = qr_final.matrixQR().topRows(p).triangularView<Upper>();
	MatrixXd Rt_inv = Rt_final.triangularView<Upper>().solve(MatrixXd::Identity(p, p));
	VectorXd beta_vec = Rt_inv * z_final.head(p);
	// RSS of the working (AR-transformed) model, which the scale, the
	// log-likelihood and the criterion use; raw_rss is on the original scale.
	double rss = (yw - Xw * beta_vec).squaredNorm();
	double raw_rss = (ym_work - Xm * beta_vec).squaredNorm();
	// Not reported for a Bayesian fit, whose λ does not minimise it: the
	// matching quantity there is the log marginal likelihood.
	double final_score = bayes ? std::numeric_limits<double>::quiet_NaN() : score(log_lambda);

	// EDF and influence matrix: A = (X'X + S_final)⁻¹ X'X
	MatrixXd Minv = Rt_inv * Rt_inv.transpose();
	MatrixXd Minv_XtX = Minv * XtX;
	double edf_total = Minv_XtX.trace();

	// Bayesian posterior covariance: Vp = σ² (X'X + S)⁻¹
	// This is the default in mgcv (Wood, 2017 §6.10). It gives correct coverage
	// for parametric terms when penalized smooth/random-effect terms are present,
	// because the off-diagonal blocks of (X'X + S)⁻¹ propagate the smooth
	// uncertainty into the parametric SEs.
	// Scale: RSS/(n − τ) under GCV and ML (mgcv's sig2 for method = "ML"
	// too: the ML estimate D/n is only the criterion's); under REML the REML
	// estimate (RSS + β̂'S_λβ̂)/(n − M_p), as mgcv's sig2 for method = "REML", with
	// β̂'S_λβ̂ as a sum of squares (see PenaltySet::quad: as a quadratic
	// form it is rounding error times λ when λ is near 1e12).
	double sigma2 = (marginal && !ml) ? (rss + pen.quad(log_lambda, beta_vec)) / n_minus_Mp
	                                  : rss / ((double)n - edf_total);
	if (bayes) sigma2 = sigma_mode * sigma_mode;
	if (sigma2 <= 0) sigma2 = 1e-10;
	MatrixXd Vb = sigma2 * Minv;

	// ── Build Model ──────────────────────────────────────────────

	Model model;
	model.family = "gaussian";
	model.link = "identity";
	store_matrices(model, y, X);
	if (!offset.empty()) model.offset = offset;
	model.smoothing_score = final_score;
	if (has_ar)
	{
		model.ar.rho = ar_rho;
		for (intptr_t i = 0; i < n; i++)
			if (ar_start[i]) model.ar_starts.push_back(i);
	}

	// Store full variance-covariance matrix
	store_vcov(model, Vb);

	model.beta = Array<double>(p, 0.0);
	model.se = Array<double>(p, 0.0);
	model.stat = Array<double>(p, 0.0);
	model.p = Array<double>(p, 0.0);

	for (intptr_t j = 0; j < p; j++)
	{
		model.beta[j] = beta_vec[j];
		model.se[j] = std::sqrt(std::max(Vb(j, j), 0.0));
	}

	// ── Per-smooth EDF and test (mgcv's summary.gam) ─────────────
	// (Before the coefficient tests: Model::has_gam_satterthwaite needs them.)

	model.smooth_terms = smooth_term_tests(smooth_ranges, beta_vec, Vb, XtX, S_final, Minv_XtX,
	                                       sigma2, true, (double)n - edf_total);

	// Satterthwaite's df (a REML fit with a random term; see "Satterthwaite's
	// degrees of freedom of GAMs" above): the information is stored on the
	// model, which gives the df of any linear function of the coefficients.
	bool has_random_term = false;
	for (auto &sr : smooth_ranges)
		if (sr.basis == "re" || sr.basis == "fs") has_random_term = true;
	const bool use_satt = satterthwaite && marginal && !ml && !bayes && has_random_term;
	String satt_warning;
	if (use_satt)
	{
		GamSatterthwaite st = gam_satterthwaite_setup(R0, f0, r0, pen, penalty_roots, log_lambda, n_minus_Mp);
		if (st.ok && std::getenv("PHON_DIAG_GAM_SATT"))
			check_gam_satterthwaite_hessian(st, R0, f0, r0, pen, penalty_roots, log_lambda, n_minus_Mp);
		if (st.ok)
		{
			const intptr_t m = (intptr_t) st.free.size();
			model.satt_varpar = Array<double>(m + 1, m + 1, 0.0);
			for (intptr_t a = 0; a <= m; a++)
				for (intptr_t b = 0; b <= m; b++) model.satt_varpar(a, b) = st.A(a, b);
			model.satt_gam_pen = Array<double>(4 * m, 0.0);
			std::vector<double> roots;
			for (intptr_t a = 0; a < m; a++)
			{
				auto &pm = pen.penalties[(size_t) st.free[(size_t) a]];
				// A diagonal penalty (random effects, random smooths) is kept as
				// its diagonal, rows = 0 (see Model::satt_gam_pen).
				const bool diag = penalty_is_diagonal(pm.S);
				model.satt_gam_pen[4 * a] = (double) pm.col_start;
				model.satt_gam_pen[4 * a + 1] = (double) pm.col_count;
				model.satt_gam_pen[4 * a + 2] = diag ? 0.0 : (double) pm.E.rows();
				model.satt_gam_pen[4 * a + 3] = std::pow(10.0, log_lambda[(size_t) st.free[(size_t) a]]) / sigma2;
				if (diag)
					for (intptr_t c = 0; c < pm.col_count; c++) roots.push_back(pm.S(c, c));
				else
					for (intptr_t r = 0; r < pm.E.rows(); r++)
						for (intptr_t c = 0; c < pm.E.cols(); c++) roots.push_back(pm.E(r, c));
			}
			model.satt_gam_roots = Array<double>((intptr_t) roots.size(), 0.0);
			for (size_t i = 0; i < roots.size(); i++) model.satt_gam_roots[(intptr_t) i] = roots[i];
			satt_warning = st.warning;
		}
		else
		{
			satt_warning = String("The Satterthwaite degrees of freedom could not be computed (the derivatives of the "
			                      "REML criterion in the variance parameters are not available at the estimates), so "
			                      "no p-values are given for the parametric coefficients.");
		}
	}

	// t-statistics and p-values for parametric terms only.
	boost::math::students_t tdist(std::max(1.0, (double)n - edf_total));
	// The df of each coefficient's test (Model::coef_df): n − edf for the
	// parametric terms (Satterthwaite's with a random term under REML), none
	// for the basis coefficients of the smooths.
	model.coef_df = Array<double>(p, std::numeric_limits<double>::quiet_NaN());
	for (intptr_t j = 0; j < n_parametric; j++) model.coef_df[j] = std::max(1.0, (double)n - edf_total);
	for (intptr_t j = 0; j < n_parametric; j++)
	{
		if (use_satt)
		{
			std::vector<double> e((size_t) p, 0.0);
			e[(size_t) j] = 1.0;
			const double df = model.gam_satterthwaite_df(e.data(), p);
			model.coef_df[j] = df;
			if (model.se[j] > 0)
			{
				model.stat[j] = model.beta[j] / model.se[j];
				if (std::isfinite(df) && df > 0)
				{
					boost::math::students_t_distribution<double> td(df);
					model.p[j] = 2.0 * boost::math::cdf(boost::math::complement(td, std::abs(model.stat[j])));
				}
				else
					model.p[j] = std::numeric_limits<double>::quiet_NaN();
			}
			continue;
		}
		if (model.se[j] > 0)
		{
			model.stat[j] = model.beta[j] / model.se[j];
			model.p[j] = 2.0 * boost::math::cdf(boost::math::complement(tdist, std::abs(model.stat[j])));
		}
	}
	if (!satt_warning.empty())
	{
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(satt_warning);
	}

	// Surface the selected log10(λ) per penalty on the model so
	// callers (and the diagnostic env-var override) can introspect what the
	// inner loop converged to.
	model.smooth_log_lambda = Array<double>((intptr_t) log_lambda.size(), 0.0);
	for (intptr_t j = 0; j < (intptr_t) log_lambda.size(); j++) {
		model.smooth_log_lambda[j] = log_lambda[j];
	}

	// Fitted values and residuals
	model.fitted = Array<double>(n, 0.0);
	model.residuals = Array<double>(n, 0.0);
	for (intptr_t i = 0; i < n; i++)
	{
		double yhat = 0;
		for (intptr_t j = 0; j < p; j++) {
			yhat += Xm(i, j) * beta_vec[j];
		}
		if (!offset.empty()) yhat += offset.data()[i];
		model.fitted[i] = yhat;
		model.residuals[i] = ym[i] - yhat;
	}

	// Fit statistics
	model.rse = std::sqrt(sigma2);
	model.df_residual = std::max((intptr_t)1, (intptr_t)std::round((double)n - edf_total));
	model.nobs = n;
	model.nfixed = p;

	// Log-likelihood uses the ML scale estimate (RSS/n), not the unbiased estimate
	// (RSS/(n-edf)) which is used for standard errors. This matches mgcv's convention.
	// With AR(1) residuals, RSS is that of the transformed model and the
	// log-determinant of the transform is added (as bam's AIC).
	double sigma2_ml = rss / (double)n;
	if (sigma2_ml <= 0) sigma2_ml = 1e-10;
	model.loglik = -0.5 * n * (std::log(2.0 * M_PI) + std::log(sigma2_ml) + 1.0) + ar_logdet;
	// The parameters: the EDF, corrected for the uncertainty of the smoothing parameters when they are estimated by
	// REML or ML (see corrected_edf), at most the number of coefficients, and the estimated scale σ², as in mgcv's
	// logLik.gam (df = sum(edf2) + 1 for the Gaussian family) and in lm().
	double edf_ic = edf_total;
	if (marginal && !bayes && !gcv_overridden && K > 0)
	{
		const GamSatterthwaite st = gam_satterthwaite_setup(R0, f0, r0, pen, penalty_roots, log_lambda, n_crit, ml ? &T0 : nullptr);
		if (st.ok)
		{
			MatrixXd J = MatrixXd::Zero(p, st.H.cols());   // σ² has no effect on β̂
			for (size_t a = 0; a < st.free.size(); a++)
			{
				auto &pm = pen.penalties[(size_t) st.free[a]];
				J.col((intptr_t) a) = -Minv.middleCols(pm.col_start, pm.col_count) *
				    (std::pow(10.0, log_lambda[(size_t) st.free[a]]) * (pm.E.transpose() * (pm.E * beta_vec.segment(pm.col_start, pm.col_count))));
			}
			edf_ic = corrected_edf(edf_total, R0, Rt_inv, sigma2, pen, log_lambda, st.free, st.H, J);
		}
	}
	const double df_ic = std::min(edf_ic, (double) p) + 1.0;
	model.aic = -2.0 * model.loglik + 2.0 * df_ic;
	model.bic = -2.0 * model.loglik + std::log((double)n) * df_ic;
	// Deviance and R² on the original scale (mgcv's m$deviance, r.sq). R² is that of the response minus the
	// offset, as in lm(): the variance of an offset is not explained by the model (mgcv's r.sq includes it).
	model.deviance = raw_rss;

	double ss_total = (ym_work.array() - ym_work.mean()).square().sum();
	model.r2 = (ss_total > 0) ? 1.0 - raw_rss / ss_total : 0.0;
	double adj_denom = (double)n - edf_total;
	model.adj_r2 = (adj_denom > 0 && ss_total > 0)
		? 1.0 - (raw_rss / adj_denom) / (ss_total / ((double)n - 1.0))
		: 0.0;

	model.converged = true;
	model.niter = 0;
	model.method = ml ? Method::ML : (marginal ? Method::REML : Method::GCV);   // GCV: GCV or UBRE (Model::fit_method_name)

	check_penalized_fit(edf_total, p, model.smooth_terms, final_score, !bayes);
	if (!bayes && !gcv_overridden && K > 0)
	{
		check_lambda_bounds(model, smooth_ranges, pen, log_lambda, [&](const std::vector<double> &ll) {
			BoundTrial t;
			t.score = score(ll);
			VectorXd z;
			HouseholderQR<MatrixXd> qr = factor(ll, z);
			VectorXd b = qr.matrixQR().topRows(p).triangularView<Upper>().solve(z.head(p));
			if (b.allFinite()) t.eta = Xm * b;
			return t;
		}, !marginal);
	}

	// ── Bayesian fit: integration over the hyperparameters ───────
	if (bayes)
	{
		store_smooth_penalties(model, pen, ref_sd);
		std::vector<HyperCoord> coords = smooth_sd_coords(smooth_ranges);
		HyperCoord residual;
		residual.name = "sd(residual)";
		coords.push_back(residual);
		hyper_integrate(model, hyper_eval, hyper_mode, coords, n_parametric, Xm, ym, offset, *priors, smooth_ranges,
		                stats_threads(), nullptr, without_row, 3.0 * (double) (p * p * p) + 20000.0);
	}

	return model;
}

// Per-observation derivatives of the log-likelihood with respect to the
// linear predictor η, for each family's (only supported) default link:
//   d1     = ∂ℓ_i/∂η_i                   (score)
//   w_iter = P-IRLS weight: expected information, or for Student t the
//            EM-type weight (ν+1)/(νσ² + r²), which is always positive
//   w_obs  = −∂²ℓ_i/∂η_i²                (observed information)
//   w_exp  = E[−∂²ℓ_i/∂η_i²]             (expected information)
// P-IRLS iterates β ← (X'W X + S)⁻¹ X'W z with z = η + d1/w_iter, whose fixed
// point solves the penalized score equations X'd1 = Sβ for any positive
// weights, i.e. it converges to the penalized MLE of the family itself.
// (A working response built from V(μ) and dμ/dη alone would instead give a
// quasi-likelihood estimate for beta, and least squares for Student t.)
// For canonical links (Poisson log, binomial logit) all three weights
// coincide. w_obs is what the Laplace approximation in REML needs, as in
// mgcv's extended families (full Newton weights); w_exp is what mgcv uses
// for the covariance and EDF it reports (Dd()$EDmu2).
struct EtaDerivs
{
	Eigen::VectorXd d1, w_iter, w_obs, w_exp;
};

static void eta_derivs(const Family &fam, const Eigen::VectorXd &y, const Eigen::VectorXd &mu,
                       const Eigen::VectorXd &eta, EtaDerivs &o)
{
	// Binomial: score and weight from η, accurate for every η (audit A1-F7).
	Eigen::VectorXd bin_score, bin_w;
	if (fam.derivs_eta) fam.derivs_eta(y, eta, &bin_score, &bin_w);
	intptr_t n = y.size();
	o.d1.resize(n);
	o.w_iter.resize(n);
	o.w_obs.resize(n);
	o.w_exp.resize(n);
	const String &f = fam.name;
	for (intptr_t i = 0; i < n; i++)
	{
		double yi = y[i], m = mu[i];
		double d1, wi, wo, we = -1;
		if (f == "poisson")
		{
			d1 = yi - m;  wi = wo = m;
		}
		else if (f == "binomial")
		{
			d1 = bin_score[i];  wi = wo = bin_w[i];
		}
		else if (f == "negbin")
		{
			double th = fam.theta, q = m + th;
			d1 = th * (yi - m) / q;
			wi = m * th / q;
			wo = m * th * (yi + th) / (q * q);
		}
		else if (f == "beta")
		{
			double phi = fam.phi;
			m = std::clamp(m, 1e-10, 1.0 - 1e-10);
			double yc = yi;   // not clamped (audit A1-F5); μ is, as in Family::beta
			double a = m * phi, b = (1.0 - m) * phi, g1 = m * (1.0 - m);
			double dl_dmu = phi * (std::log(yc) - std::log1p(-yc)
			                       - boost::math::digamma(a) + boost::math::digamma(b));
			double info_mu = phi * phi * (boost::math::trigamma(a) + boost::math::trigamma(b));
			d1 = dl_dmu * g1;
			wi = info_mu * g1 * g1;
			wo = wi - dl_dmu * g1 * (1.0 - 2.0 * m);   // − d²ℓ/dη², with d²μ/dη² = g1(1 − 2μ)
		}
		else if (f == "student")
		{
			double nu = fam.nu, s2 = fam.sigma * fam.sigma, r = yi - m, q = nu * s2 + r * r;
			d1 = (nu + 1.0) * r / q;
			wi = (nu + 1.0) / q;
			wo = (nu + 1.0) * (nu * s2 - r * r) / (q * q);
			we = (nu + 1.0) / ((nu + 3.0) * s2);
		}
		else   // gaussian, identity link
		{
			d1 = yi - m;  wi = wo = 1.0;
		}
		o.d1[i] = d1;
		o.w_iter[i] = std::max(wi, 1e-10);
		o.w_obs[i] = wo;
		o.w_exp[i] = (we < 0) ? o.w_iter[i] : we;   // w_iter is the expected information but for Student t
	}
}


// The fit itself (see penalized_glm, which rescales the response of a
// Student-t GAM first). fixed_ll_shift is added to the values of the
// diagnostic override PHON_DIAG_FIXED_LOG_LAMBDA, which are on the reported
// scale; M_p_out receives the dimension of the unpenalized space.
static Model penalized_glm_core(const Array<double> &y, const Array<double> &X,
                                const Family &fam,
                                intptr_t n_parametric,
                                const std::vector<SmoothColumnRange> &smooth_ranges,
                                FittingCallback progress,
                                int max_iter,
                                const Array<double> &offset,
                                Method method,
                                const PriorSpec *priors,
                                const Array<String> *coef_names,
                                double fixed_ll_shift,
                                double *M_p_out)
{
	using namespace Eigen;

	validate_penalized_inputs(y, X);

	intptr_t n = y.size();
	intptr_t p = X.ncol();

	Map<Matrix<double>> Xm(const_cast<double *>(X.data()), n, p);
	Map<ColVector<double>> ym(const_cast<double *>(y.data()), n);

	bool has_off = !offset.empty();
	Map<const VectorXd> off(has_off ? offset.data() : nullptr, has_off ? n : 0);

	// Initialize μ via family-specific mustart: for Poisson and binomial the
	// values of R's stats families' initialize (which mgcv's gam uses too);
	// the starts of the negative binomial, beta and Student t, here and
	// below, are Phonometrica's own and differ from those of mgcv's nb, betar
	// and scat.  This avoids degenerate eta (e.g. log(0) = −∞
	// for Poisson when y has zeros, or logit(0/1) = ±∞ for binomial),
	// which otherwise produce zero-weighted observations in the first
	// PIRLS step and make convergence both slow and prone to landing
	// on a sub-optimal stationary point of the (otherwise strictly
	// convex) penalized objective.
	VectorXd mu(n);
	if (fam.name == "poisson")
	{
		// R's poisson()$initialize (used by mgcv too): mustart = y + 0.1
		for (intptr_t i = 0; i < n; i++) mu[i] = ym[i] + 0.1;
	}
	else if (fam.name == "binomial")
	{
		// R's binomial()$initialize (used by mgcv too): mustart = (y + 0.5) / 2
		// (works for 0/1-coded y)
		for (intptr_t i = 0; i < n; i++) mu[i] = (ym[i] + 0.5) / 2.0;
	}
	else if (fam.name == "negbin")
	{
		// Same shrink-from-zero trick as Poisson; identical link form.
		for (intptr_t i = 0; i < n; i++) mu[i] = ym[i] + 0.1;
	}
	else if (fam.name == "beta")
	{
		// Beta is constrained to (0, 1); pull strictly inside.
		for (intptr_t i = 0; i < n; i++) {
			double v = ym[i];
			if (v <= 0.0) v = 1e-3;
			else if (v >= 1.0) v = 1.0 - 1e-3;
			mu[i] = v;
		}
	}
	else
	{
		// Gaussian, Student-t, etc.: mustart = y is fine (identity link).
		mu = ym;
	}
	VectorXd eta = fam.link(mu);
	if (has_off) eta -= off;   // subtract offset so eta represents Xβ alone
	{
		VectorXd eta_full = eta;
		if (has_off) eta_full += off;
		mu = fam.linkinv(eta_full);
	}

	const VectorXd eta_start = eta;   // Xβ scale (offset removed)
	const VectorXd mu_start = mu;

	auto full_eta = [&](const VectorXd &e) -> VectorXd {
		if (has_off) return e + off;
		return e;
	};

	// ── Penalties (one smoothing parameter each) ─────────────────

	const PenaltySet pen = make_penalty_set(smooth_ranges, p);
	intptr_t K = pen.size();
	auto build_S = [&](const std::vector<double> &ll) -> MatrixXd { return pen.build(ll, p); };
	const double M_p = (double) (p - pen.rank);

	// QR factorisations of √W X: by the block structure of random smooths and
	// random effects when they hold a good part of the columns (BlockPlan; the
	// factor is then R'R = X'WX without being triangular, which stacked_qr and
	// the derivatives accept). A Bayesian fit keeps the dense factorisation.
	const BlockPlan gplan = priors ? BlockPlan() : make_block_plan(Xm, pen);
	auto design_qr = [&](const VectorXd &sw, const VectorXd *z, MatrixXd &R, VectorXd *f) {
		if (gplan.active) grouped_tall_qr(Xm, sw, z, gplan, R, f, nullptr);
		else weighted_qr(Xm, sw, z, R, f);
	};
	if (M_p_out) *M_p_out = M_p;

	// ── Selection criterion ──────────────────────────────────────
	//
	// Smoothing parameters are selected by "outer" iteration, as in mgcv's
	// gam() (default optimizer): every candidate is scored on the fit P-IRLS
	// converges to, not on the working linear model of one IRLS step
	// ("performance iteration", which mgcv has dropped and which lands on a
	// different λ). The criteria are mgcv's:
	//
	//   UBRE (method = "GCV.Cp", known scale: Poisson, binomial)
	//     V = D/n + 2τ/n − 1,   τ = tr((X'WX + S_λ)⁻¹ X'WX)
	//   REML (method = "REML"; always for negative binomial, beta and Student
	//   t, as for mgcv's extended families), the Laplace approximate
	//   marginal likelihood with the scale fixed at 1:
	//     V = −ℓ(β̂) + ½β̂'S_λβ̂ + ½ log|X'W_obs X + S_λ| − ½ log|S_λ|₊ − (M_p/2) log 2π
	//   ML (method = "ML", every family; see "ML selection of smoothing
	//   parameters"), the same with the Hessian of the penalized part and
	//   without the last term:
	//     V = −ℓ(β̂) + ½β̂'S_λβ̂ + ½ log|U_r'(X'W_obs X + S_λ)U_r| − ½ log|S_λ|₊
	//
	// D is taken as −2ℓ, which differs from the deviance by a constant that
	// does not move the minimum. The extra parameters of the extended
	// families (log θ; log φ; log σ and log ν) are REML coordinates too (ML
	// ones under ML) and are estimated jointly with λ, as mgcv does.
	const bool extended = fam.name == "negbin" || fam.name == "beta" || fam.name == "student";
	// A Bayesian fit starts from the REML estimate of the smoothing
	// parameters, with the priors of the parametric coefficients in the
	// penalized likelihood from the start (see "Bayesian GAMs").
	const bool bayes = priors != nullptr;
	PriorRows prior_rows;
	if (bayes) prior_rows = make_prior_rows(*priors, coef_names, n_parametric);
	const PriorRows *pr = bayes ? &prior_rows : nullptr;
	// Dimension of the space with a flat prior.
	const double M_flat = M_p - (double) prior_rows.size();
	// reml: a Laplace marginal likelihood, REML or (ml) ML, rather than UBRE.
	const bool ml = method == Method::ML && !bayes;
	const bool reml = method != Method::GCV || extended || bayes;
	const MatrixXd T0 = ml ? null_space_basis(pen, p) : MatrixXd();
	if (!reml && fam.name != "poisson" && fam.name != "binomial")
		throw error("Smoothing-parameter selection is not defined for the '%' family", fam.name);

	// Extra-parameter coordinates (natural log scale) and the family they define.
	std::vector<double> log_theta;
	if (fam.name == "negbin" || fam.name == "beta")
	{
		// Moment-based start, ignoring the smooth (so the dispersion is
		// overstated); the search corrects it.
		double m = ym.mean();
		double v = (ym.array() - m).square().sum() / std::max<double>(1.0, (double) n - 1.0);
		double start;
		if (fam.name == "negbin")
			start = (v > m) ? m * m / (v - m) : 100.0;
		else
			start = (v > 0) ? m * (1.0 - m) / v - 1.0 : 10.0;
		log_theta.push_back(std::log(std::clamp(start, 0.05, 1e4)));
	}
	else if (fam.name == "student")
	{
		// σ from the MAD (robust to the heavy tails), ν = 5.
		std::vector<double> dev(ym.data(), ym.data() + n);
		std::nth_element(dev.begin(), dev.begin() + n / 2, dev.end());
		double med = dev[n / 2];
		for (auto &v : dev) v = std::abs(v - med);
		std::nth_element(dev.begin(), dev.begin() + n / 2, dev.end());
		double sd = 1.4826 * dev[n / 2];
		if (!(sd > 0)) sd = std::max(1e-6, std::sqrt((ym.array() - ym.mean()).square().mean()));
		log_theta.push_back(std::log(sd));
		log_theta.push_back(std::log(5.0));
	}
	const intptr_t n_theta = (intptr_t) log_theta.size();
	// Frequentist negative binomial: log θ ≤ LOG_NB_THETA_MAX (see NB_THETA_MAX).
	// A Bayesian fit keeps θ free: its prior keeps it finite.
	const bool nb_bounded = fam.name == "negbin" && !bayes;

	auto make_family = [&](const std::vector<double> &lt) -> Family {
		if (fam.name == "negbin") return Family::negbin(std::exp(lt[0]));
		if (fam.name == "beta") return Family::beta(std::exp(lt[0]));
		if (fam.name == "student")
			return Family::student(std::exp(lt[0]), std::clamp(std::exp(lt[1]), NU_MIN, NU_MAX));
		return fam;
	};

	// ── P-IRLS at fixed λ (and θ) ────────────────────────────────

	// A Bayesian fit differentiates the criterion numerically, so it needs
	// it as accurately as the extended families do.
	const double pirls_tol = (extended || bayes) ? 1e-11 : 1e-7;
	const int pirls_max_iter = (extended || bayes) ? std::max(max_iter, 200) : max_iter;

	struct PirlsFit
	{
		VectorXd beta, eta, mu;
		MatrixXd cov;   // (X'W_obs X + S_λ + prior precision)⁻¹, on request (want_cov)
		VectorXd w_obs; // W_obs of cov, with it
		double ll = -std::numeric_limits<double>::infinity();
		double score = std::numeric_limits<double>::infinity();
		bool converged = false;
		int iter = 0;
	};

	// The rows of a fit: those of the data, or the data without one (LooRowOut).
	struct PirlsRows
	{
		Map<Matrix<double>> X;
		Map<ColVector<double>> y;
		VectorXd offset;   // empty: none
	};
	const PirlsRows all_rows{Xm, ym, has_off ? VectorXd(off) : VectorXd()};

	bool want_cov = false;
	auto pirls_on = [&](const PirlsRows &rows, const Family &F, const std::vector<double> &ll_lambda, const VectorXd &eta0,
	                    const VectorXd &mu0, const VectorXd &beta0, bool have_beta0) -> PirlsFit
	{
		const Map<Matrix<double>> &Xm = rows.X;
		const Map<ColVector<double>> &ym = rows.y;
		const intptr_t n = Xm.rows();
		auto full_eta = [&](const VectorXd &e) -> VectorXd {
			if (rows.offset.size() > 0) return e + rows.offset;
			return e;
		};
		auto design_qr = [&](const VectorXd &sw, const VectorXd *z, MatrixXd &R, VectorXd *f) {
			if (gplan.active) grouped_tall_qr(Xm, sw, z, gplan, R, f, nullptr);   // all_rows: no plan for a Bayesian fit
			else weighted_qr(Xm, sw, z, R, f);
		};
		PirlsFit f;
		f.eta = eta0;
		f.mu = mu0;
		f.beta = beta0;
		bool have_beta = have_beta0;
		double pdev_prev = std::numeric_limits<double>::infinity();
		double dev_prev = std::numeric_limits<double>::infinity();
		EtaDerivs dv;
		VectorXd z(n);

		for (f.iter = 0; f.iter < pirls_max_iter; f.iter++)
		{
			eta_derivs(F, ym, f.mu, full_eta(f.eta), dv);
			z = f.eta + (dv.d1.array() / dv.w_iter.array()).matrix();
			// β = argmin ‖√w ∘ (z − Xβ)‖² + β'S_λβ, by QR (see stacked_qr):
			// the P-IRLS weights are positive.
			VectorXd sw = dv.w_iter.cwiseMax(0.0).cwiseSqrt();
			MatrixXd Rw;
			VectorXd fw, tw;
			design_qr(sw, &z, Rw, &fw);
			HouseholderQR<MatrixXd> qr;
			if (!stacked_qr(Rw, pen, ll_lambda, qr, &fw, &tw, pr)) return f;
			VectorXd beta_new = qr.matrixQR().topRows(p).triangularView<Upper>().solve(tw.head(p));

			// Step halving (as in mgcv's gam.fit3): back off towards the
			// previous β while the penalized deviance is non-finite or rises.
			VectorXd eta_new, mu_new;
			double dev_new = 0, pdev_new = 0;
			bool too_long = false;   // negative binomial: left to Newton's method below
			for (int half = 0; half < 30; half++)
			{
				if (F.name == "negbin" && have_beta && f.iter > 0 && half == 10) { too_long = true; break; }
				eta_new = Xm * beta_new;
				mu_new = F.linkinv(full_eta(eta_new));
				dev_new = -2.0 * F.loglik_at(ym, full_eta(eta_new), mu_new);
				pdev_new = dev_new + pen.quad(ll_lambda, beta_new) + (pr ? pr->quad(beta_new) : 0.0);
				bool bad = !std::isfinite(pdev_new) ||
				           (have_beta && pdev_new > pdev_prev + 1e-7 * (0.1 + std::abs(pdev_prev)));
				if (!bad || !have_beta) break;
				beta_new = 0.5 * (beta_new + f.beta);
			}
			if (too_long) break;
			if (!std::isfinite(pdev_new)) return f;   // diverged: score stays +inf

			f.beta = beta_new;
			f.eta = eta_new;
			f.mu = mu_new;
			f.ll = -0.5 * dev_new;
			have_beta = true;

			// Convergence: relative change in deviance below pirls_tol (β can
			// plateau in flat regions before the deviance does). mgcv's
			// gam.fit3 uses 1e-7, but it takes full Newton steps; with
			// expected-information or EM weights convergence is linear, and
			// the criteria are compared to ~1e-6 absolute on deviances in the
			// thousands, so the extended families get a tighter tolerance.
			double dev_change = std::abs(dev_new - dev_prev) / (0.1 + std::abs(dev_new));
			dev_prev = dev_new;
			pdev_prev = pdev_new;
			if (f.iter > 0 && dev_change < pirls_tol)
			{
				f.converged = true;
				break;
			}
		}

		// Negative binomial: is this the mode? The step above uses the
		// expected information, which vanishes for a count above 0 whose mean
		// is far below 1 (a row at odds with the offset) while its score is
		// about y: the step is then many orders of magnitude too long, 30
		// halvings do not bring it back, and the deviance stops changing far
		// from the mode, where the curvature can be nil in some direction
		// (posterior SDs of 1e7 for coefficients near 1). The log-likelihood
		// is concave in η, so Newton's method on the observed information,
		// with a line search that ends on a decrease in proportion to the
		// slope, reaches the mode from anywhere. It is not used where the
		// iteration above has converged, that is, if the Newton decrement
		// (twice the gain the quadratic model expects) is negligible.
		if (F.name == "negbin")
		{
			constexpr double DECREMENT_START = 1e-5, DECREMENT_END = 1e-11;
			constexpr int NEWTON_MAX_ITER = 200, NEWTON_MAX_HALVINGS = 100;
			double pdev = -2.0 * f.ll + pen.quad(ll_lambda, f.beta) + (pr ? pr->quad(f.beta) : 0.0);
			for (int it = 0; it < NEWTON_MAX_ITER; it++)
			{
				eta_derivs(F, ym, f.mu, full_eta(f.eta), dv);
				// The step solves H d = g, g the gradient of the penalized
				// log-likelihood. (Not as least squares on a working response: its
				// entries d1/w reach 1e30 and more here.)
				VectorXd g = Xm.transpose() * dv.d1;
				for (size_t m = 0; m < pen.penalties.size(); m++)
				{
					auto &pm = pen.penalties[m];
					g.segment(pm.col_start, pm.col_count) -=
						std::pow(10.0, ll_lambda[m]) * (pm.E.transpose() * (pm.E * f.beta.segment(pm.col_start, pm.col_count)));
				}
				if (pr) pr->fp.for_each_term([&](intptr_t k, intptr_t l, double v) { g[k] -= v * f.beta[l]; },
				                             [&](intptr_t k, double v) { g[k] += v; });
				MatrixXd Rw;
				design_qr(VectorXd(dv.w_obs.cwiseMax(0.0).cwiseSqrt()), nullptr, Rw, nullptr);
				HouseholderQR<MatrixXd> qr;
				if (!stacked_qr(Rw, pen, ll_lambda, qr, nullptr, nullptr, pr)) break;
				const MatrixXd Rh = qr.matrixQR().topRows(p).triangularView<Upper>();
				const VectorXd half = Rh.triangularView<Upper>().transpose().solve(g);
				const VectorXd d = Rh.triangularView<Upper>().solve(half);
				if (!d.allFinite()) break;
				const double dec = half.squaredNorm();
				if (!(dec > (it == 0 ? DECREMENT_START : DECREMENT_END))) break;
				bool moved = false;
				double alpha = 1.0;
				for (int h = 0; h < NEWTON_MAX_HALVINGS && !moved; h++, alpha *= 0.5)
				{
					const VectorXd b = f.beta + alpha * d;
					const VectorXd e = Xm * b, m = F.linkinv(full_eta(e));
					const double dev = -2.0 * F.loglik_at(ym, full_eta(e), m);
					const double pd = dev + pen.quad(ll_lambda, b) + (pr ? pr->quad(b) : 0.0);
					if (!std::isfinite(pd) || pd > pdev - 2e-4 * alpha * dec) continue;
					f.beta = b;
					f.eta = e;
					f.mu = m;
					f.ll = -0.5 * dev;
					pdev = pd;
					moved = true;
				}
				if (!moved) break;   // rounding: no decrease left
				f.converged = true;
			}
		}

		// Score the converged fit.
		eta_derivs(F, ym, f.mu, full_eta(f.eta), dv);
		if (reml)
		{
			// log|X'W_obs X + S_λ| without forming it (see stacked_qr). The
			// observed weights can be negative for non-canonical links
			// (negative binomial, beta, Student t), so split W_obs = W₊ − W₋:
			// with X'W₊X + S_λ = R̃'R̃ from the stacked QR,
			//   log|X'W_obs X + S_λ| = 2 Σ log|R̃_ii| + log|I − C C'|,
			//   C = R̃⁻ᵀ X'√W₋  (p × number of negative weights),
			// and I − CC' is well conditioned whenever the Hessian is positive
			// definite (else its factorisation fails: not a maximum).
			double ldH = std::numeric_limits<double>::infinity();
			{
				VectorXd wp = dv.w_obs.cwiseMax(0.0);
				MatrixXd Ro;
				design_qr(VectorXd(wp.cwiseSqrt()), nullptr, Ro, nullptr);
				HouseholderQR<MatrixXd> qr;
				if (stacked_qr(Ro, pen, ll_lambda, qr, nullptr, nullptr, pr))
				{
					ldH = stacked_log_det(qr, p);
					std::vector<intptr_t> neg;
					for (intptr_t i = 0; i < n; i++) if (dv.w_obs[i] < 0) neg.push_back(i);
					MatrixXd Rt, G;
					if (std::isfinite(ldH) && (want_cov || ml || !neg.empty()))
						Rt = qr.matrixQR().topRows(p).triangularView<Upper>();
					if (std::isfinite(ldH) && !neg.empty())
					{
						MatrixXd Xn((intptr_t) neg.size(), p);
						for (size_t k = 0; k < neg.size(); k++)
							Xn.row((intptr_t) k) = std::sqrt(-dv.w_obs[neg[k]]) * Xm.row(neg[k]);
						MatrixXd C = Rt.triangularView<Upper>().transpose().solve(Xn.transpose());
						G = MatrixXd::Identity(p, p) - C * C.transpose();
						G = 0.5 * (G + G.transpose()).eval();
						ldH += log_det_spd(G);
					}
					// ML: log|U_r'HU_r| = log|H| + log|T₀'H⁻¹T₀|, with
					// T₀'H⁻¹T₀ = Y'(I − CC')⁻¹Y, Y = R̃⁻ᵀT₀, when there are
					// negative weights (ml_null_log_det otherwise).
					if (ml && std::isfinite(ldH))
					{
						if (neg.empty())
							ldH += ml_null_log_det(Rt, T0);
						else if (T0.cols() > 0)
						{
							MatrixXd Y = Rt.triangularView<Upper>().transpose().solve(T0);
							LLT<MatrixXd> gl(G);
							if (gl.info() != Success) ldH = std::numeric_limits<double>::infinity();
							else
							{
								MatrixXd M0 = Y.transpose() * gl.solve(Y);
								ldH += log_det_spd(0.5 * (M0 + M0.transpose()));
							}
						}
					}
					if (want_cov && std::isfinite(ldH))
					{
						// H⁻¹ = R̃⁻¹R̃⁻ᵀ, or R̃⁻¹ (I − CC')⁻¹ R̃⁻ᵀ with negative weights.
						MatrixXd Rt_inv = Rt.triangularView<Upper>().solve(MatrixXd::Identity(p, p));
						if (neg.empty())
							f.cov = Rt_inv * Rt_inv.transpose();
						else
							f.cov = Rt_inv * G.llt().solve(MatrixXd(Rt_inv.transpose()));
						f.w_obs = dv.w_obs;
					}
				}
			}
			if (!std::isfinite(ldH)) return f;   // not a maximum: score stays +inf
			double ldS = pen.log_pdet(ll_lambda);
			if (!std::isfinite(ldS)) return f;
			// With priors N(μ_j, s_j²) on the parametric coefficients (a
			// Bayesian fit), the same Laplace approximation of the marginal
			// likelihood has their precision in H (through stacked_qr) and
			//   + ½ Σ_j ((β̂_j − μ_j)/s_j)² + Σ_j log s_j,
			// and the flat-prior dimension M_p loses one per prior.
			// ML has no such term (the unpenalized coefficients are not
			// integrated out).
			f.score = -f.ll + 0.5 * pen.quad(ll_lambda, f.beta) + 0.5 * ldH
			          - 0.5 * ldS;
			if (!ml) f.score -= 0.5 * M_flat * std::log(2.0 * M_PI);
			if (pr) f.score += 0.5 * pr->quad(f.beta) + pr->log_sd_sum();
		}
		else
		{
			// τ = tr((X'WX + S_λ)⁻¹ X'WX) = ‖R R̃⁻¹‖²_F (see stacked_qr).
			MatrixXd Rw;
			design_qr(VectorXd(dv.w_iter.cwiseMax(0.0).cwiseSqrt()), nullptr, Rw, nullptr);
			HouseholderQR<MatrixXd> qr;
			if (!stacked_qr(Rw, pen, ll_lambda, qr)) return f;
			MatrixXd Rt = qr.matrixQR().topRows(p).triangularView<Upper>();
			double tau = Rt.triangularView<Upper>().transpose().solve(Rw.transpose()).squaredNorm();
			f.score = -2.0 * f.ll / (double) n + 2.0 * tau / (double) n - 1.0;
		}
		return f;
	};
	auto pirls = [&](const Family &F, const std::vector<double> &ll_lambda, const VectorXd &eta0, const VectorXd &mu0,
	                 const VectorXd &beta0, bool have_beta0) -> PirlsFit {
		return pirls_on(all_rows, F, ll_lambda, eta0, mu0, beta0, have_beta0);
	};

	// ── Search over log10(λ_j) and the extra parameters ──────────

	std::vector<double> log_lambda(K, 0.0);

	// Diagnostic override: one value per penalty, or a single value
	// applied to all of them. The extra parameters are still estimated.
	auto fixed_ll_glm = read_diag_fixed_log_lambda();
	bool lambda_fixed = false;
	if (fixed_ll_glm.has_value())
	{
		if ((intptr_t) fixed_ll_glm->size() == K) {
			log_lambda = *fixed_ll_glm;
			for (auto &v : log_lambda) v += fixed_ll_shift;
			lambda_fixed = true;
		} else if (fixed_ll_glm->size() == 1) {
			std::fill(log_lambda.begin(), log_lambda.end(), (*fixed_ll_glm)[0] + fixed_ll_shift);
			lambda_fixed = true;
		} else {
			std::fprintf(stderr,
				"[PHON_DIAG_FIXED_LOG_LAMBDA] expected 1 or %lld value(s) for this model, got %lld; ignoring override.\n",
				(long long) K, (long long) fixed_ll_glm->size());
		}
	}

	PirlsFit best;
	best.eta = eta_start;
	best.mu = mu_start;
	best.beta = VectorXd::Zero(p);
	bool have_best = false;
	Family fam_cur = make_family(log_theta);

	const intptr_t n_coord = (lambda_fixed ? 0 : K) + n_theta;
	int max_cycles = (n_coord > 1) ? 15 : 1;
	int total_steps = std::max<int>(1, 69 + (int) n_coord * 40 * std::min(max_cycles, 4));
	int step = 0;
	auto tick = [&]() {
		step++;
		if (progress && step % 5 == 0) progress(std::min(step, total_steps), total_steps);
	};

	// Step 1: a common λ for all blocks, log10(λ) ∈ [−5, 12] (see
	// penalized_lm for the range), swept from the smoothest end so that
	// each fit starts from its neighbour's (and from a near-linear,
	// well-conditioned fit at the start). True if it improved on `best`.
	// (stride: in quarter decades; the Newton search sweeps whole decades.)
	auto sweep_common_lambda = [&](int stride) -> bool {
		PirlsFit prev;
		bool have_prev = false, improved = false;
		for (int g = 48; g >= -20; g -= stride)
		{
			std::vector<double> ll(K, 0.25 * g);
			PirlsFit f = have_prev ? pirls(fam_cur, ll, prev.eta, prev.mu, prev.beta, true)
			                       : pirls(fam_cur, ll, eta_start, mu_start, VectorXd::Zero(p), false);
			tick();
			if (std::isfinite(f.ll)) { prev = f; have_prev = true; }
			if (f.score < best.score)
			{
				best = f;
				log_lambda = ll;
				have_best = true;
				improved = true;
			}
		}
		return improved;
	};

	// Step 2: coordinate search, one coordinate at a time with the others
	// held fixed (as in penalized_lm): a coarse pass (λ: ±3.5 decades in
	// steps of 0.25; θ: ±2 on the log scale in steps of 0.25) then a fine pass
	// (±0.25 in steps of 0.05). A single smooth with no extra parameter only
	// needs the fine pass around the grid optimum.
	auto coordinate_search = [&]() {
	for (int cycle = 0; have_best && n_coord > 0 && cycle < max_cycles; cycle++)
	{
		double max_change = 0;
		for (intptr_t c = 0; c < n_coord; c++)
		{
			bool is_theta = lambda_fixed || c >= K;
			intptr_t idx = is_theta ? c - (lambda_fixed ? 0 : K) : c;
			auto get = [&]() { return is_theta ? log_theta[idx] : log_lambda[idx]; };
			const double cycle_start = get();

			std::vector<double> coarse;
			if (is_theta) {
				for (int g = -8; g <= 8; g++) coarse.push_back(0.25 * g);
			} else if (n_coord > 1) {
				for (int g = -14; g <= 14; g++) coarse.push_back(0.25 * g);
			}
			std::vector<double> fine;
			for (int g = -5; g <= 5; g++) fine.push_back(0.05 * g);

			for (int pass = 0; pass < 2; pass++)
			{
				const std::vector<double> &offsets = (pass == 0) ? coarse : fine;
				double center = get();
				PirlsFit start = best;
				for (double off_g : offsets)
				{
					if (off_g == 0.0) continue;
					std::vector<double> ll = log_lambda, lt = log_theta;
					if (is_theta) {
						lt[idx] = center + off_g;
						// Student t: log ν stays in [log 2, log 1000], where
						// the family is not clamped (beyond, the criterion is
						// flat and the search could stop there: audit A1-F1).
						if (fam.name == "student" && idx == 1)
						{
							lt[idx] = std::clamp(lt[idx], LOG_NU_MIN, LOG_NU_MAX);
							if (lt[idx] == log_theta[idx]) continue;
						}
						// Negative binomial (frequentist): θ ≤ NB_THETA_MAX
						// (audit A1-F3; the likelihood rises towards the
						// Poisson limit when the counts are not overdispersed).
						if (nb_bounded && idx == 0)
						{
							lt[idx] = std::min(lt[idx], LOG_NB_THETA_MAX);
							if (lt[idx] == log_theta[idx]) continue;
						}
					} else {
						ll[idx] = std::clamp(center + off_g, LOG_LAMBDA_MIN, LOG_LAMBDA_MAX);
						if (ll[idx] == log_lambda[idx]) continue;
					}
					Family F = is_theta ? make_family(lt) : fam_cur;
					PirlsFit f = pirls(F, ll, start.eta, start.mu, start.beta, true);
					tick();
					if (f.score < best.score)
					{
						best = f;
						log_lambda = ll;
						log_theta = lt;
						fam_cur = F;
					}
				}
			}
			max_change = std::max(max_change, std::abs(get() - cycle_start));
		}
		if (max_change < 0.05) break;
	}
	};
	// The derivative-free search (the only one before the derivative-based
	// search was added; see "Derivative-based smoothing-parameter search"):
	// the fallback of the Newton search, the search of Bayesian fits and of
	// fits with λ fixed by PHON_DIAG_FIXED_LOG_LAMBDA, and
	// PHON_DIAG_SMOOTH_SEARCH=old. Step 1 comes first.
	auto old_glm_search = [&]() {
		if (!lambda_fixed && K > 0)
		{
			sweep_common_lambda(1);
		}
		else
		{
			best = pirls(fam_cur, log_lambda, eta_start, mu_start, VectorXd::Zero(p), false);
			have_best = std::isfinite(best.score);
		}
		coordinate_search();
		// Step 2b (extended families): the sweep of step 1 was made at the
		// starting values of the extra parameters (θ from the moments, Student's
		// ν = 5), which can be far from their estimates. Where the criterion
		// has a plateau towards λ → ∞ (a smooth reduced to its null space, its
		// value then constant to 1e-6) and the sweep at those values preferred
		// it, the coordinate search, which moves λ by at most 3.5 decades at a
		// time, cannot leave it even when the criterion is lower at a moderate
		// λ once θ is estimated (Student t y ~ s(x): log10(λ) 12 instead of
		// 0.7, REML criterion 0.4 higher than mgcv's). So the sweep is made
		// again at the estimated θ, and the search resumed if it found better.
		if (n_theta > 0 && !lambda_fixed && K > 0 && have_best)
		{
			if (sweep_common_lambda(1)) coordinate_search();
		}
		// Step 3: Nelder–Mead polish over all coordinates jointly. The extra
		// parameters are often strongly correlated with each other (σ and ν for
		// Student t) or with λ, which one-at-a-time search approaches only
		// slowly; the simplex settles the joint optimum well below the
		// coordinate search's 0.05 resolution.
		if (have_best && n_coord > 0)
		{
			const intptr_t nl = lambda_fixed ? 0 : K;
			auto eval = [&](const VectorXd &x) -> double {
				std::vector<double> ll = log_lambda, lt = log_theta;
				for (intptr_t j = 0; j < nl; j++) ll[j] = std::clamp(x[j], LOG_LAMBDA_MIN, LOG_LAMBDA_MAX);
				for (intptr_t j = 0; j < n_theta; j++) lt[j] = x[nl + j];
				if (fam.name == "student") lt[1] = std::clamp(lt[1], LOG_NU_MIN, LOG_NU_MAX);
				if (nb_bounded) lt[0] = std::min(lt[0], LOG_NB_THETA_MAX);
				Family F = make_family(lt);
				PirlsFit f = pirls(F, ll, best.eta, best.mu, best.beta, true);
				tick();
				if (f.score < best.score)
				{
					best = f;
					log_lambda = ll;
					log_theta = lt;
					fam_cur = F;
				}
				return f.score;
			};
			VectorXd x0(n_coord);
			for (intptr_t j = 0; j < nl; j++) x0[j] = log_lambda[j];
			for (intptr_t j = 0; j < n_theta; j++) x0[nl + j] = log_theta[j];
			nelder_mead(eval, x0, best.score, 0.1);
		}

	};

	// ── Newton search (see "Derivative-based smoothing-parameter search") ──
	//
	// Coordinates x = (log10 λ_1, ..., log10 λ_K, the extra parameters). Each
	// evaluation is a P-IRLS fit warm-started from the best fit so far.
	//
	// Gradient with respect to ρ_k = ln λ_k, at the converged fit β̂ (which
	// solves X'∂ℓ/∂η = S_λβ̂, so that ∂β̂/∂ρ_k = b_k = −H⁻¹u_k, u_k = λ_k S_kβ̂,
	// H = X'WX + S_λ; Wood 2011, §3.2, for the Laplace approximation):
	//   Laplace REML, V = −ℓ(β̂) + ½β̂'S_λβ̂ + ½ log|X'W_obs X + S_λ| − ½ log|S_λ|₊:
	//     ∂V/∂ρ_k = ½ λ_k β̂'S_kβ̂ + ½ λ_k tr(H⁻¹S_k) + ½ Σ_i w'_i (Xb_k)_i h_i − ½ ∂_k log|S_λ|₊,
	//     with W = W_obs, h_i = x_i'H⁻¹x_i and w'_i = ∂w_i/∂η_i;
	//   UBRE, V = D/n + 2τ/n − 1, τ = tr(H⁻¹X'WX) = p − tr(H⁻¹S_λ), W = W_iter:
	//     ∂D/∂ρ_k = −2 (S_λβ̂)'b_k,
	//     ∂τ/∂ρ_k = Σ_i w'_i (Xb_k)_i q_i − λ_k tr(H⁻¹S_kH⁻¹X'WX),  q_i = x_i'H⁻¹S_λH⁻¹x_i.
	// The derivative w'_i of each weight is taken by a central difference of
	// that weight in η_i (eta_derivs, so that it is exactly the weight the
	// criterion uses, with its clamps). The Hessian is approximated by that of
	// the same criterion with the weights held fixed (the formulas of
	// gaussian_derivs, from H⁻¹): exact for the Gaussian family, and close
	// near the optimum otherwise; the step control of newton_box_search does
	// not need more. The extra parameters (log θ; log φ; log σ, log ν) are
	// differentiated numerically (steps of 0.001 on their log scale, three
	// points per parameter, one more for the pair σ, ν), and so are their
	// rows of the Hessian (from the analytic λ-gradients at those points).
	// The global part of the search is that of penalized_lm (coordinate cycles
	// from the common start, then rounds of Newton and the escape test; the
	// extra parameters are swept around their values); the extended families
	// then sweep a common λ again at the estimated extra parameters, as the
	// old search does (step 2b), and resume if it found better.
	const std::vector<MatrixXd> glm_roots = range_space_roots(pen);
	std::vector<std::pair<intptr_t, intptr_t>> term_blocks;
	for (auto &b : pen.blocks) term_blocks.emplace_back(b.first, b.count);
	const intptr_t d_all = K + n_theta;
	VectorXd lo_all(d_all), hi_all(d_all);
	for (intptr_t j = 0; j < K; j++) { lo_all[j] = LOG_LAMBDA_MIN; hi_all[j] = LOG_LAMBDA_MAX; }
	for (intptr_t j = 0; j < n_theta; j++)
	{
		lo_all[K + j] = -std::numeric_limits<double>::infinity();
		hi_all[K + j] = std::numeric_limits<double>::infinity();
	}
	if (fam.name == "student") { lo_all[K + 1] = LOG_NU_MIN; hi_all[K + 1] = LOG_NU_MAX; }
	if (nb_bounded) hi_all[K] = LOG_NB_THETA_MAX;
	int glm_evals = 0, glm_derivs = 0, glm_newton_it = 0;

	auto glm_fit_at = [&](const VectorXd &x, bool cov) -> PirlsFit {
		std::vector<double> ll(x.data(), x.data() + K), lt(x.data() + K, x.data() + d_all);
		Family F = make_family(lt);
		want_cov = cov && reml;
		PirlsFit f = have_best ? pirls(F, ll, best.eta, best.mu, best.beta, true)
		                       : pirls(F, ll, eta_start, mu_start, VectorXd::Zero(p), false);
		want_cov = false;
		glm_evals++;
		tick();
		if (f.score < best.score)
		{
			best = f;
			log_lambda = ll;
			log_theta = lt;
			fam_cur = F;
			have_best = true;
		}
		return f;
	};

	// Analytic gradient (log10 units) of the criterion with respect to
	// log10 λ at the fit f, and the fixed-weight approximation of its Hessian.
	auto glm_lambda_derivs = [&](const PirlsFit &f, const VectorXd &x, VectorXd &g, MatrixXd &Hs) -> bool {
		std::vector<double> ll(x.data(), x.data() + K), lt(x.data() + K, x.data() + d_all);
		const Family F = make_family(lt);
		EtaDerivs dv, dp, dm;
		eta_derivs(F, ym, f.mu, full_eta(f.eta), dv);
		const VectorXd &w = reml ? dv.w_obs : dv.w_iter;
		VectorXd delta(n);
		for (intptr_t i = 0; i < n; i++) delta[i] = 1e-5 * (1.0 + std::abs(f.eta[i]));
		VectorXd ep = f.eta + delta, em = f.eta - delta;
		eta_derivs(F, ym, F.linkinv(full_eta(ep)), full_eta(ep), dp);
		eta_derivs(F, ym, F.linkinv(full_eta(em)), full_eta(em), dm);
		VectorXd dw = reml ? VectorXd((dp.w_obs - dm.w_obs).cwiseQuotient(2.0 * delta))
		                   : VectorXd((dp.w_iter - dm.w_iter).cwiseQuotient(2.0 * delta));
		if (!dw.allFinite()) return false;
		MatrixXd Hinv, XtWX;
		if (reml)
		{
			if (f.cov.rows() != p) return false;
			Hinv = f.cov;
		}
		else
		{
			MatrixXd Rw;
			design_qr(VectorXd(w.cwiseMax(0.0).cwiseSqrt()), nullptr, Rw, nullptr);
			HouseholderQR<MatrixXd> qr;
			if (!stacked_qr(Rw, pen, ll, qr)) return false;
			MatrixXd Rinv = MatrixXd(qr.matrixQR().topRows(p).triangularView<Upper>())
			                    .triangularView<Upper>().solve(MatrixXd::Identity(p, p));
			Hinv = Rinv * Rinv.transpose();
			XtWX = Rw.transpose() * Rw;
		}
		std::vector<double> lam((size_t) K);
		for (intptr_t m = 0; m < K; m++) lam[(size_t) m] = std::pow(10.0, ll[(size_t) m]);
		std::vector<intptr_t> off((size_t) K + 1, 0);
		for (intptr_t m = 0; m < K; m++) off[(size_t) m + 1] = off[(size_t) m] + pen.penalties[(size_t) m].E.rows();
		const intptr_t rtot = off[(size_t) K];
		MatrixXd U = MatrixXd::Zero(p, K);
		VectorXd D1(K);
		for (intptr_t m = 0; m < K; m++)
		{
			auto &pm = pen.penalties[(size_t) m];
			VectorXd e = pm.E * f.beta.segment(pm.col_start, pm.col_count);
			D1[m] = lam[(size_t) m] * e.squaredNorm();
			U.col(m).segment(pm.col_start, pm.col_count) = lam[(size_t) m] * (pm.E.transpose() * e);
		}
		MatrixXd B = -(Hinv * U);
		MatrixXd XB = Xm * B;
		// The log-determinant terms: H⁻¹, or under ML P = H⁻¹ − H⁻¹T₀(T₀'H⁻¹T₀)⁻¹T₀'H⁻¹
		// (see "ML selection of smoothing parameters"); the terms of β̂ keep H⁻¹.
		MatrixXd Pml;
		if (ml && T0.cols() > 0)
		{
			MatrixXd HT = Hinv * T0;
			MatrixXd M0 = T0.transpose() * HT;
			LLT<MatrixXd> ml_llt(0.5 * (M0 + M0.transpose()));
			if (ml_llt.info() != Success) return false;
			Pml = Hinv - HT * ml_llt.solve(MatrixXd(HT.transpose()));
		}
		const MatrixXd &Hld = (ml && T0.cols() > 0) ? Pml : Hinv;
		// G = E H⁻¹ E' (E = [E_1; E_2; ...]): tr(H⁻¹S_mH⁻¹S_k) = ‖G_mk‖²_F (P for H⁻¹ under ML).
		MatrixXd G(rtot, rtot);
		for (intptr_t m = 0; m < K; m++)
		{
			auto &pm = pen.penalties[(size_t) m];
			MatrixXd EH = pm.E * Hld.middleRows(pm.col_start, pm.col_count);
			for (intptr_t k = 0; k < K; k++)
			{
				auto &pk = pen.penalties[(size_t) k];
				G.block(off[(size_t) m], off[(size_t) k], pm.E.rows(), pk.E.rows()) =
				    EH.middleCols(pk.col_start, pk.col_count) * pk.E.transpose();
			}
		}
		VectorXd trG(K);
		MatrixXd G2(K, K), LL(K, K);
		for (intptr_t m = 0; m < K; m++)
		{
			const intptr_t rm = off[(size_t) m + 1] - off[(size_t) m];
			trG[m] = G.block(off[(size_t) m], off[(size_t) m], rm, rm).trace();
			for (intptr_t k = 0; k < K; k++)
			{
				G2(m, k) = G.block(off[(size_t) m], off[(size_t) k], rm, off[(size_t) k + 1] - off[(size_t) k]).squaredNorm();
				LL(m, k) = lam[(size_t) m] * lam[(size_t) k];
			}
		}
		VectorXd S1;
		MatrixXd S2;
		log_pdet_derivs(pen, glm_roots, lam, S1, S2);
		VectorXd gr(K);
		MatrixXd Hr(K, K);
		if (reml)
		{
			VectorXd h = (Xm * Hld).cwiseProduct(Xm).rowwise().sum();
			VectorXd hw = h.cwiseProduct(dw);
			for (intptr_t k = 0; k < K; k++)
				gr[k] = 0.5 * D1[k] + 0.5 * (lam[(size_t) k] * trG[k] + XB.col(k).dot(hw)) - 0.5 * S1[k];
			Hr = 0.5 * (MatrixXd(D1.asDiagonal()) - 2.0 * U.transpose() * Hinv * U)
			     + 0.5 * (MatrixXd(VectorXd(VectorXd::Map(lam.data(), K).cwiseProduct(trG)).asDiagonal()) - LL.cwiseProduct(G2))
			     - 0.5 * S2;
		}
		else
		{
			VectorXd s = U.rowwise().sum();
			MatrixXd SH = MatrixXd::Zero(p, p);
			for (intptr_t m = 0; m < K; m++)
			{
				auto &pm = pen.penalties[(size_t) m];
				SH.middleRows(pm.col_start, pm.col_count) += lam[(size_t) m] * (pm.S * Hinv.middleRows(pm.col_start, pm.col_count));
			}
			MatrixXd Mq = Hinv * SH;   // H⁻¹S_λH⁻¹
			VectorXd q = (Xm * Mq).cwiseProduct(Xm).rowwise().sum();
			VectorXd qw = q.cwiseProduct(dw);
			VectorXd sb = B.transpose() * s;
			VectorXd tau_fix(K);
			for (intptr_t k = 0; k < K; k++)
			{
				double t = trG[k];
				for (intptr_t m = 0; m < K; m++) t -= lam[(size_t) m] * G2(k, m);
				tau_fix[k] = -lam[(size_t) k] * t;
				gr[k] = (-2.0 * sb[k] + 2.0 * (XB.col(k).dot(qw) + tau_fix[k])) / (double) n;
			}
			VectorXd hs = Hinv * s;
			MatrixXd V = MatrixXd::Zero(p, K);
			for (intptr_t m = 0; m < K; m++)
			{
				auto &pm = pen.penalties[(size_t) m];
				V.col(m).segment(pm.col_start, pm.col_count) =
				    lam[(size_t) m] * (pm.S * hs.segment(pm.col_start, pm.col_count));
			}
			MatrixXd VB = V.transpose() * B;
			MatrixXd D2 = 2.0 * B.transpose() * XtWX * B + 2.0 * (VB + VB.transpose());
			for (intptr_t k = 0; k < K; k++) D2(k, k) -= 2.0 * sb[k];
			VectorXd row_lam(rtot);
			for (intptr_t m = 0; m < K; m++) row_lam.segment(off[(size_t) m], off[(size_t) m + 1] - off[(size_t) m]).setConstant(lam[(size_t) m]);
			MatrixXd Q = (G * row_lam.asDiagonal()) * G;
			MatrixXd T2(K, K);
			for (intptr_t k = 0; k < K; k++)
				for (intptr_t m = 0; m < K; m++)
				{
					const intptr_t rk = off[(size_t) k + 1] - off[(size_t) k], rm = off[(size_t) m + 1] - off[(size_t) m];
					const double t3 = G.block(off[(size_t) m], off[(size_t) k], rm, rk)
					                      .cwiseProduct(Q.block(off[(size_t) m], off[(size_t) k], rm, rk)).sum();
					T2(k, m) = (k == m ? tau_fix[k] : 0.0) + 2.0 * LL(k, m) * (G2(k, m) - t3);
				}
			Hr = (D2 + 2.0 * T2) / (double) n;
		}
		g = M_LN10 * gr;
		Hs = M_LN10 * M_LN10 * 0.5 * (Hr + Hr.transpose());
		glm_derivs++;
		return g.allFinite() && Hs.allFinite();
	};

	auto glm_point = [&](const VectorXd &x) -> CriterionPoint {
		CriterionPoint c;
		PirlsFit f0 = glm_fit_at(x, true);
		if (!std::isfinite(f0.score)) return c;
		VectorXd gl;
		MatrixXd Hl;
		if (!glm_lambda_derivs(f0, x, gl, Hl)) return c;
		c.v = f0.score;
		c.g = VectorXd::Zero(d_all);
		c.H = MatrixXd::Zero(d_all, d_all);
		c.g.head(K) = gl;
		c.H.topLeftCorner(K, K) = Hl;
		const double h = 1e-3;
		std::vector<double> step((size_t) n_theta);
		for (intptr_t j = 0; j < n_theta; j++)
		{
			// Three points a < b < c, with x at one of them, inside the bounds.
			const intptr_t jj = K + j;
			double o[3] = {-h, 0.0, h};
			if (x[jj] + h > hi_all[jj]) { o[0] = -2 * h; o[1] = -h; o[2] = 0.0; }
			else if (x[jj] - h < lo_all[jj]) { o[0] = 0.0; o[1] = h; o[2] = 2 * h; }
			double fv[3];
			VectorXd gv[3];
			for (int k = 0; k < 3; k++)
			{
				if (o[k] == 0.0) { fv[k] = c.v; gv[k] = gl; continue; }
				VectorXd xk = x;
				xk[jj] += o[k];
				PirlsFit fk = glm_fit_at(xk, true);
				MatrixXd Hk;
				if (!std::isfinite(fk.score) || !glm_lambda_derivs(fk, xk, gv[k], Hk)) return c;
				fv[k] = fk.score;
			}
			// Derivatives at x of the parabola through the three points.
			const double x0 = 0.0, a = o[0], b = o[1], cc = o[2];
			const double la = ((x0 - b) + (x0 - cc)) / ((a - b) * (a - cc));
			const double lb = ((x0 - a) + (x0 - cc)) / ((b - a) * (b - cc));
			const double lc = ((x0 - a) + (x0 - b)) / ((cc - a) * (cc - b));
			const double qa = 2.0 / ((a - b) * (a - cc)), qb = 2.0 / ((b - a) * (b - cc)), qc = 2.0 / ((cc - a) * (cc - b));
			c.g[jj] = la * fv[0] + lb * fv[1] + lc * fv[2];
			c.H(jj, jj) = qa * fv[0] + qb * fv[1] + qc * fv[2];
			VectorXd cross = la * gv[0] + lb * gv[1] + lc * gv[2];
			c.H.block(0, jj, K, 1) = cross;
			c.H.block(jj, 0, 1, K) = cross.transpose();
			step[(size_t) j] = (o[2] == 0.0) ? -h : h;
		}
		if (n_theta == 2)
		{
			VectorXd x1 = x, x2 = x, x12 = x;
			x1[K] += step[0];
			x2[K + 1] += step[1];
			x12[K] += step[0];
			x12[K + 1] += step[1];
			const double v1 = glm_fit_at(x1, false).score, v2 = glm_fit_at(x2, false).score,
			             v12 = glm_fit_at(x12, false).score;
			if (!std::isfinite(v1) || !std::isfinite(v2) || !std::isfinite(v12)) return c;
			c.H(K, K + 1) = c.H(K + 1, K) = (v12 - v1 - v2 + c.v) / (step[0] * step[1]);
		}
		c.ok = std::isfinite(c.v) && c.g.allFinite() && c.H.allFinite();
		return c;
	};
	auto glm_value = [&](const VectorXd &x) -> double { return glm_fit_at(x, false).score; };
	auto current_x = [&]() {
		VectorXd x(d_all);
		for (intptr_t j = 0; j < K; j++) x[j] = log_lambda[(size_t) j];
		for (intptr_t j = 0; j < n_theta; j++) x[K + j] = log_theta[(size_t) j];
		return x;
	};
	const bool glm_diag_derivs = read_diag_smooth_derivs();
	auto glm_newton = [&]() -> bool {
		sweep_common_lambda(4);
		if (!have_best) return false;
		auto ftol_of = [&](double val) { return 1e-12 * (1.0 + std::abs(val)); };
		auto ntick = [&]() { glm_newton_it++; };
		const char *crit = ml ? "Laplace ML" : (reml ? "Laplace REML" : "UBRE");
		if (glm_diag_derivs)
		{
			check_criterion_derivatives(crit, glm_point, glm_value, current_x(), 1e-3);
			derivative_check_log().back().hessian_exact = false;
		}
		{
			VectorXd x = current_x();
			double v = best.score;
			coordinate_cycles(glm_value, x, v, K, lo_all, hi_all, 6);
		}
		for (int sweep = 0; sweep < 2; sweep++)
		{
			bool settled = false;
			for (int round = 0; round < 16 && !settled; round++)
			{
				VectorXd x = current_x();
				double v = best.score;
				NewtonOutcome r = newton_box_search(glm_point, glm_value, x, v, lo_all, hi_all, ftol_of, 100, ntick);
				if (!r.converged) return false;
				// The best fit seen may be a point of a difference: continue from it.
				x = current_x();
				v = best.score;
				SweepProfile coarse;
				if (coordinate_sweep(glm_value, x, v, sweep_grids(x, K, lo_all, hi_all, false), nullptr, 0.0, 0.0, &coarse)) continue;
				x = current_x();
				v = best.score;
				const double gain = 1e-11 * (1.0 + std::abs(v));
				if (block_pair_sweep(glm_value, x, v, term_blocks, gain)) continue;
				x = current_x();
				v = best.score;
				settled = !coordinate_sweep(glm_value, x, v, sweep_grids(x, K, lo_all, hi_all, true), nullptr, 0.25, gain);
				if (settled)
				{
					x = current_x();
					v = best.score;
					auto newton_from = [&](VectorXd &xs, double &vs) {
						return newton_box_search(glm_point, glm_value, xs, vs, lo_all, hi_all, ftol_of, 100, ntick).converged;
					};
					settled = !rival_basin_sweep(glm_point, glm_value, x, v, K, lo_all, hi_all, gain, newton_from, &coarse);
				}
			}
			if (n_theta == 0 || !sweep_common_lambda(4)) break;
		}
		if (glm_diag_derivs)
		{
			check_criterion_derivatives(crit, glm_point, glm_value, current_x(), 1e-3);
			derivative_check_log().back().hessian_exact = false;
		}
		return true;
	};

	const SmoothSearch glm_mode = (bayes || lambda_fixed || K == 0) ? SmoothSearch::old : read_diag_smooth_search();
	if (glm_mode == SmoothSearch::old)
		old_glm_search();
	else
	{
		// The starting state, for the fallback and for the comparison.
		const std::vector<double> theta0 = log_theta;
		const Family fam0 = fam_cur;
		auto reset = [&]() {
			best = PirlsFit();
			best.eta = eta_start;
			best.mu = mu_start;
			best.beta = VectorXd::Zero(p);
			have_best = false;
			log_lambda.assign(K, 0.0);
			log_theta = theta0;
			fam_cur = fam0;
		};
		const auto t0 = std::chrono::steady_clock::now();
		const bool ok = glm_newton();
		if (std::getenv("PHON_DIAG_SMOOTH_STATS"))
			std::fprintf(stderr, "[PHON_DIAG_SMOOTH_STATS] %s %s p=%ld K=%ld: %s, %d P-IRLS fits, %d Newton iterations, "
			             "%d gradients, %.2f s\n", std::string(fam.name.data(), (size_t) fam.name.size()).c_str(),
			             ml ? "ML" : (reml ? "REML" : "UBRE"), (long) p, (long) K, ok ? "converged" : "failed", glm_evals,
			             glm_newton_it, glm_derivs, seconds_since(t0));
		if (glm_mode == SmoothSearch::compare)
		{
			const double t_new = seconds_since(t0);
			const int e_new = glm_evals;
			PirlsFit best_new = best;
			const std::vector<double> ll_new = log_lambda, lt_new = log_theta;
			const Family fam_new = fam_cur;
			const bool have_new = have_best;
			reset();
			const auto t1 = std::chrono::steady_clock::now();
			const int s0 = step;
			old_glm_search();
			const double t_old = seconds_since(t1);
			std::fprintf(stderr, "[PHON_DIAG_SMOOTH_SEARCH] %s %s n=%ld p=%ld K=%ld: new %s V=%.12g (%d fits, %.2f s); "
			             "old V=%.12g (%d fits, %.2f s); new - old = %.3g\n",
			             std::string(fam.name.data(), (size_t) fam.name.size()).c_str(), ml ? "ML" : (reml ? "REML" : "UBRE"),
			             (long) n, (long) p, (long) K, ok ? "converged" : "FAILED", best_new.score, e_new, t_new,
			             best.score, step - s0, t_old, best_new.score - best.score);
			std::fprintf(stderr, "[PHON_DIAG_SMOOTH_SEARCH]   new:");
			for (double v : ll_new) std::fprintf(stderr, " %.4f", v);
			for (double v : lt_new) std::fprintf(stderr, " | %.5f", v);
			std::fprintf(stderr, "\n[PHON_DIAG_SMOOTH_SEARCH]   old:");
			for (double v : log_lambda) std::fprintf(stderr, " %.4f", v);
			for (double v : log_theta) std::fprintf(stderr, " | %.5f", v);
			std::fprintf(stderr, "\n");
			if (ok && have_new && best_new.score <= best.score)
			{
				best = best_new;
				log_lambda = ll_new;
				log_theta = lt_new;
				fam_cur = fam_new;
				have_best = true;
			}
		}
		else if (!ok)
		{
			// Fallback: the old search, keeping whichever fit is lower (the Newton
			// iteration may have failed after improving on it).
			PirlsFit best_new = best;
			const std::vector<double> ll_new = log_lambda, lt_new = log_theta;
			const Family fam_new = fam_cur;
			const bool have_new = have_best;
			reset();
			old_glm_search();
			if (have_new && (!have_best || best_new.score < best.score))
			{
				best = best_new;
				log_lambda = ll_new;
				log_theta = lt_new;
				fam_cur = fam_new;
				have_best = true;
			}
		}
	}

	if (progress) progress(total_steps, total_steps);

	// ── Bayesian fit: posterior mode of the hyperparameters ──────
	//
	// The hyperparameters are the standard deviation τ_m = c_m / √λ_m of
	// each penalty's smooth and the family's extra parameters, with
	// coordinates φ = (log τ_1, ..., log τ_K, log θ...) (see "Bayesian
	// GAMs"). Their negative log posterior is the REML criterion above (the
	// Laplace approximation of −log p(y | λ, θ), here with the priors of the
	// parametric coefficients) minus their log priors, and
	// β | y, λ, θ ≈ N(β̂, H⁻¹), with H the observed information plus the
	// prior precisions, and a skewness correction to the mean.
	std::vector<double> ref_sd;
	HyperEval hyper_eval;
	HyperMode hyper_mode;
	// The moments of η are kept for every point of the integration of a
	// Bayesian fit while they fit in 256 MB (up to 512 points, three vectors
	// of n each); otherwise WAIC and LOO are drawn (hyper_integrate).
	const bool keep_moments = 512.0 * 3.0 * 8.0 * (double) n <= 256.0 * 1024.0 * 1024.0;
	PirlsFit anchor;   // the fit every evaluation is warm-started from
	HyperBox box;
	HyperRowOut without_row;
	if (bayes)
	{
		if (!have_best)
			throw error("Bayesian GAM: the penalized fit failed for every smoothing parameter tried");
		ref_sd = penalty_reference_sd(Xm, pen, smooth_ranges);
		anchor = best;

		// With `fit`, for all the rows only.
		auto hyper_on = [&](const PirlsRows &rows, const PirlsFit &from, const VectorXd &phi, bool fit) -> HyperPoint {
			HyperPoint pt;
			std::vector<double> ll(K), lt(n_theta);
			double lp = 0;
			for (intptr_t m = 0; m < K; m++)
			{
				ll[m] = std::clamp(2.0 * (std::log(ref_sd[m]) - phi[m]) / M_LN10, LOG_LAMBDA_MIN, LOG_LAMBDA_MAX);
				lp += priors->variance_components.log_density(std::exp(phi[m])) + phi[m];
			}
			for (intptr_t j = 0; j < n_theta; j++) lt[j] = phi[K + j];
			// Student t: the model has ν in [2, 1000], so the posterior
			// density is zero outside (hyper_find_mode searches inside these
			// bounds; draws of hyper_integrate outside them get no weight).
			// Evaluated at the clamped ν, as before, the density was flat
			// beyond the bounds instead, and a mode found there made the
			// posterior of ν a point mass.
			if (fam.name == "student" && (lt[1] < LOG_NU_MIN || lt[1] > LOG_NU_MAX)) return pt;
			// Without a fit, this is called on several threads at once (the
			// second stage of hyper_integrate): such a call writes nothing that
			// it shares with the others, and does not copy the family (a copy
			// of its name would touch a reference count that belongs to the
			// calling thread).
			Family own;
			if (n_theta > 0) own = make_family(lt);
			const Family &F = n_theta > 0 ? own : fam;
			// Priors of the extra parameters, with the Jacobian of the log.
			// Student t: σ takes the residual prior, as in the mixed-model
			// engine.
			if (fam.name == "negbin") lp += priors->negbin_theta.log_density(F.theta) + lt[0];
			if (fam.name == "beta") lp += priors->beta_phi.log_density(F.phi) + lt[0];
			if (fam.name == "student")
			{
				lp += priors->residual.log_density(F.sigma) + lt[0];
				lp += log_density(priors->student_nu, F.nu) + std::log(F.nu);
			}
			if (!std::isfinite(lp)) return pt;

			if (fit) want_cov = true;
			PirlsFit f = pirls_on(rows, F, ll, from.eta, from.mu, from.beta, true);
			if (fit) want_cov = false;
			if (!std::isfinite(f.score)) return pt;
			pt.nlp = f.score - lp;
			if (fit)
			{
				pt.beta = f.beta;
				pt.vcov = f.cov;
				pt.log_lambda = ll;
				if (fam.name == "negbin") pt.disp[0] = F.theta;
				if (fam.name == "beta") pt.disp[0] = F.phi;
				if (fam.name == "student") { pt.disp[0] = F.sigma; pt.disp[1] = F.nu; }
				// Simplified Laplace correction (Rue, Martino & Chopin 2009,
				// §3.2.2; Tierney & Kadane 1986), as bayesian_adjust applies
				// to a GLM: the conditional posterior is skewed, and to
				// first order its mean is the mode plus
				//   δ = ½ Σ_i ℓ'''(η̂_i) (Σ x_i) (x_i'Σ x_i).
				MatrixXd A;
				VectorXd var_eta;
				if (pt.vcov.rows() == p && (F.loglik_d3 || keep_moments))
				{
					A = Xm * pt.vcov;
					var_eta = A.cwiseProduct(Xm).rowwise().sum();
				}
				if (F.loglik_d3 && pt.vcov.rows() == p)
				{
					VectorXd ell3 = F.loglik_d3(ym, f.mu, full_eta(f.eta));
					VectorXd delta = A.transpose() * (0.5 * ell3.cwiseProduct(var_eta));
					if (delta.allFinite()) pt.shift = delta;
				}
				// The moments of η for WAIC and LOO without draws.
				if (keep_moments && var_eta.size() == n && f.w_obs.size() == n)
				{
					pt.eta_mean = full_eta(f.eta);
					pt.eta_var = std::move(var_eta);
					pt.site_w = f.w_obs;
				}
			}
			return pt;
		};

		hyper_eval = [&, hyper_on](const VectorXd &phi, bool fit) { return hyper_on(all_rows, anchor, phi, fit); };
		// The same basis, penalties and reference SDs, warm-started from the same fit.
		without_row = [&, hyper_on](intptr_t row) -> HyperEval {
			struct Data { Matrix<double> X; ColVector<double> y; PirlsFit from; };
			const auto data = std::make_shared<Data>();
			auto drop = [&](const VectorXd &v) -> VectorXd {
				VectorXd out(n - 1);
				out << v.head(row), v.tail(n - 1 - row);
				return out;
			};
			data->X.resize(n - 1, p);
			data->X << Xm.topRows(row), Xm.bottomRows(n - 1 - row);
			data->y = drop(ym);
			data->from.eta = drop(anchor.eta);
			data->from.mu = drop(anchor.mu);
			data->from.beta = anchor.beta;
			const PirlsRows rows{Map<Matrix<double>>(data->X.data(), n - 1, p), Map<ColVector<double>>(data->y.data(), n - 1),
			                     has_off ? drop(off) : VectorXd()};
			return [&, hyper_on, data, rows](const VectorXd &phi, bool) { return hyper_on(rows, data->from, phi, false); };
		};

		VectorXd start(K + n_theta);
		for (intptr_t m = 0; m < K; m++) start[m] = std::log(ref_sd[m]) - 0.5 * M_LN10 * log_lambda[m];
		for (intptr_t j = 0; j < n_theta; j++) start[K + j] = log_theta[j];
		// The REML search leaves log ν free beyond its bounds, where nothing
		// changes any more: start inside them, and search inside them.
		if (fam.name == "student")
		{
			const double inf = std::numeric_limits<double>::infinity();
			box.lower = VectorXd::Constant(K + n_theta, -inf);
			box.upper = VectorXd::Constant(K + n_theta, inf);
			box.lower[K + 1] = LOG_NU_MIN;
			box.upper[K + 1] = LOG_NU_MAX;
			start[K + 1] = std::clamp(start[K + 1], LOG_NU_MIN, LOG_NU_MAX);
		}
		hyper_mode = hyper_find_mode([&](const VectorXd &phi) { return hyper_eval(phi, false).nlp; }, start, 0.02, box);

		// The model is reported at the mode.
		for (intptr_t m = 0; m < K; m++)
			log_lambda[m] = std::clamp(2.0 * (std::log(ref_sd[m]) - hyper_mode.phi[m]) / M_LN10,
			                           LOG_LAMBDA_MIN, LOG_LAMBDA_MAX);
		for (intptr_t j = 0; j < n_theta; j++) log_theta[j] = hyper_mode.phi[K + j];
		fam_cur = make_family(log_theta);
		best = pirls(fam_cur, log_lambda, anchor.eta, anchor.mu, anchor.beta, true);
		have_best = std::isfinite(best.score);
		if (have_best) anchor = best;
	}

	// Student t with ν on a bound of the model (−1 lower, +1 upper), as in
	// the mixed-model engine: ν is not estimated there. A frequentist
	// estimate on a bound is checked one-sidedly: if moving log ν inwards
	// lowers the criterion, the search stopped short of the optimum and the
	// fit is reported as not converged. (The Bayesian mode search holds a
	// coordinate on a bound only when its gradient points outwards.)
	int nu_on_bound = 0;
	bool nu_bound_not_optimal = false;
	if (fam.name == "student" && have_best)
	{
		if (log_theta[1] <= LOG_NU_MIN) nu_on_bound = -1;
		else if (log_theta[1] >= LOG_NU_MAX) nu_on_bound = 1;
		if (nu_on_bound != 0 && !bayes)
		{
			std::vector<double> lt = log_theta;
			lt[1] -= 1e-3 * (double) nu_on_bound;
			PirlsFit f = pirls(make_family(lt), log_lambda, best.eta, best.mu, best.beta, true);
			nu_bound_not_optimal = std::isfinite(f.score) && f.score < best.score - 1e-8 * (1.0 + std::abs(best.score));
		}
	}

	// Negative binomial with θ on its upper bound (frequentist), checked in
	// the same way: on the bound with the criterion still decreasing inwards
	// is a fit of the Poisson limit (the counts are not overdispersed); a
	// lower criterion just inside means the search stopped short.
	//
	// The Poisson-limit rule of the mixed-model engine (see mixed_model.cpp,
	// after Phase 2): the criterion is flat in log θ near the bound, so the
	// search can stop short of it; if the criterion at θ = NB_THETA_MAX, with
	// λ held (β re-estimated by P-IRLS), is not higher than at θ̂ (to 1e-10
	// relative), θ is put on the bound.
	if (nb_bounded && have_best && log_theta[0] < LOG_NB_THETA_MAX)
	{
		std::vector<double> lt = log_theta;
		lt[0] = LOG_NB_THETA_MAX;
		Family F = make_family(lt);
		PirlsFit f = pirls(F, log_lambda, best.eta, best.mu, best.beta, true);
		if (std::isfinite(f.score) && f.score <= best.score + 1e-10 * std::max(1.0, std::abs(best.score)))
		{
			best = f;
			log_theta = lt;
			fam_cur = F;
		}
	}
	bool theta_on_bound = false, theta_bound_not_optimal = false;
	if (nb_bounded && have_best && log_theta[0] >= LOG_NB_THETA_MAX - 1e-9)
	{
		theta_on_bound = true;
		std::vector<double> lt = log_theta;
		lt[0] = LOG_NB_THETA_MAX - 1e-3;
		PirlsFit f = pirls(make_family(lt), log_lambda, best.eta, best.mu, best.beta, true);
		theta_bound_not_optimal = std::isfinite(f.score) && f.score < best.score - 1e-8 * (1.0 + std::abs(best.score));
	}

	// Final fit at the selected λ (and θ), warm-started from the best
	// candidate, so the reported β, μ, convergence flag and iteration count
	// are those of a complete P-IRLS run at exactly these values.
	MatrixXd S_lambda = build_S(log_lambda);
	PirlsFit final_fit = have_best ? pirls(fam_cur, log_lambda, best.eta, best.mu, best.beta, true)
	                               : pirls(fam_cur, log_lambda, eta_start, mu_start, VectorXd::Zero(p), false);
	VectorXd beta = final_fit.beta;
	mu = final_fit.mu;
	bool converged = final_fit.converged;
	// Iterations of the final P-IRLS run (f.iter is the 0-based index of the
	// iteration at which it stopped).
	int iter = std::min(final_fit.iter + 1, pirls_max_iter);

	// ── Final quantities at convergence ──────────────────────────
	//
	// Covariance and EDF from the expected information (X'W_exp X + S_λ), as
	// mgcv reports them: for its extended families (nb, betar, scat) Vp, R
	// and edf use the expected weights Dd()$EDmu2 at convergence, not the
	// Newton weights of the fit (checked against mgcv 1.9-3 to 1e-12). The
	// two coincide for canonical links (Poisson, binomial). The expected
	// weights are positive, so X'W_exp X + S_λ is positive definite.

	EtaDerivs dv;
	eta_derivs(fam_cur, ym, mu, full_eta(final_fit.eta), dv);
	MatrixXd XtWX = Xm.transpose() * dv.w_exp.asDiagonal() * Xm;
	// (X'WX + S_λ)⁻¹ = R̃⁻¹R̃⁻ᵀ from the QR factor (see stacked_qr), not by
	// solving the normal equations, which are ill-conditioned when a λ is
	// very large.
	MatrixXd Minv, Rw, Rt_inv;
	{
		design_qr(VectorXd(dv.w_exp.cwiseMax(0.0).cwiseSqrt()), nullptr, Rw, nullptr);
		HouseholderQR<MatrixXd> qr;
		if (stacked_qr(Rw, pen, log_lambda, qr, nullptr, nullptr, pr))
		{
			MatrixXd Rt = qr.matrixQR().topRows(p).triangularView<Upper>();
			Rt_inv = Rt.triangularView<Upper>().solve(MatrixXd::Identity(p, p));
			Minv = Rt_inv * Rt_inv.transpose();
		}
		else
		{
			MatrixXd M = XtWX + S_lambda;
			prior_rows.add_precision(M);
			Minv = M.ldlt().solve(MatrixXd::Identity(p, p));
		}
	}
	MatrixXd Minv_XtWX = Minv * XtWX;
	double edf_total = Minv_XtWX.trace();

	// The EDF of AIC and BIC, corrected for the uncertainty of the smoothing parameters and of the extra parameters of
	// the family (see corrected_edf). ∂β̂/∂ρ_k = −H⁻¹λ_kS_kβ̂ with the observed weights; the derivatives in the extra
	// parameters are differences of fits. Parameters on a bound are left out.
	double edf_ic = edf_total;
	if (reml && !bayes && !lambda_fixed && K > 0 && final_fit.converged && Rt_inv.rows() == p)
	{
		const PirlsFit best0 = best;
		const std::vector<double> ll0 = log_lambda, lt0 = log_theta;
		const Family fam0 = fam_cur;
		const VectorXd x = current_x();
		CriterionPoint c = glm_point(x);
		const PirlsFit f = c.ok ? glm_fit_at(x, true) : PirlsFit();
		std::vector<intptr_t> free;
		for (intptr_t k = 0; k < K && c.ok; k++)
		{
			// Without curvature: see corrected_edf. The differences below are not precise enough to detect it.
			if (std::abs(c.H(k, k)) <= 1e-6 * M_LN10 * M_LN10) continue;
			if (x[k] > LOG_LAMBDA_MIN + 1e-6 && x[k] < LOG_LAMBDA_MAX - 1e-6) free.push_back(k);
		}
		// The block of the smoothing parameters in glm_point holds the weights fixed, which is enough for a search but
		// can change the EDF by 0.1: here, differences of the exact gradient.
		MatrixXd Hl = c.H.size() > 0 ? MatrixXd(c.H.topLeftCorner(K, K)) : MatrixXd();
		for (size_t a = 0; a < free.size() && c.ok; a++)
		{
			VectorXd up = x, down = x, gu, gd;
			MatrixXd unused;
			up[free[a]] += 1e-3;
			down[free[a]] -= 1e-3;
			const PirlsFit fu = glm_fit_at(up, true), fd = glm_fit_at(down, true);
			c.ok = std::isfinite(fu.score) && std::isfinite(fd.score) && glm_lambda_derivs(fu, up, gu, unused) && glm_lambda_derivs(fd, down, gd, unused);
			if (c.ok) Hl.col(free[a]) = (gu - gd) / 2e-3;
		}
		if (c.ok) c.H.topLeftCorner(K, K) = 0.5 * (Hl + Hl.transpose());
		if (c.ok && f.cov.rows() == p)
		{
			std::vector<intptr_t> in = free;
			for (intptr_t j = K; j < d_all; j++) if (x[j] > lo_all[j] + 1e-6 && x[j] < hi_all[j] - 1e-6) in.push_back(j);
			const intptr_t m = (intptr_t) in.size();
			MatrixXd Hc(m, m), J(p, m);
			for (intptr_t a = 0; a < m; a++)
			{
				const intptr_t ka = in[(size_t) a];
				for (intptr_t b = 0; b < m; b++)
					Hc(a, b) = c.H(ka, in[(size_t) b]) / ((ka < K ? M_LN10 : 1.0) * (in[(size_t) b] < K ? M_LN10 : 1.0));
				if (ka < K)
				{
					auto &pm = pen.penalties[(size_t) ka];
					J.col(a) = -f.cov.middleCols(pm.col_start, pm.col_count) *
					    (std::pow(10.0, x[ka]) * (pm.E.transpose() * (pm.E * f.beta.segment(pm.col_start, pm.col_count))));
				}
				else
				{
					VectorXd up = x, down = x;
					up[ka] = std::min(x[ka] + 1e-3, hi_all[ka]);
					down[ka] = std::max(x[ka] - 1e-3, lo_all[ka]);
					J.col(a) = (glm_fit_at(up, false).beta - glm_fit_at(down, false).beta) / (up[ka] - down[ka]);
				}
			}
			edf_ic = corrected_edf(edf_total, Rw, Rt_inv, 1.0, pen, ll0, free, Hc, J);
		}
		best = best0;
		log_lambda = ll0;
		log_theta = lt0;
		fam_cur = fam0;
	}

	// Bayesian posterior covariance: Vp = (X'WX + S_λ)⁻¹
	// Matches mgcv's default. See penalized_lm for rationale.
	MatrixXd Vb = Minv;

	// ── Per-smooth EDF and test (mgcv's summary.gam) ─────────────
	//
	// The scale is fixed (1 for Poisson and binomial; θ, φ, σ enter the
	// likelihood directly for the extended families), so, as mgcv, the
	// tests report Chi.sq against a (weighted) χ² reference.

	Array<Model::SmoothResult> smooth_results =
		smooth_term_tests(smooth_ranges, beta, Vb, XtWX, S_lambda, Minv_XtWX, 1.0, false, -1.0);

	// ── Build Model ──────────────────────────────────────────────

	Model model;
	model.family = fam.name;
	model.link = fam.link_name;
	store_matrices(model, y, X);
	if (has_off) model.offset = offset;

	// Store full variance-covariance matrix
	store_vcov(model, Vb);

	model.beta = Array<double>(p, 0.0);
	model.se = Array<double>(p, 0.0);
	model.stat = Array<double>(p, 0.0);
	model.p = Array<double>(p, 0.0);

	for (intptr_t j = 0; j < p; j++)
	{
		model.beta[j] = beta[j];
		model.se[j] = std::sqrt(std::max(Vb(j, j), 0.0));
	}

	// z-statistics and p-values for parametric terms (Wald z, two-sided,
	// from the upper tail: 1 − cdf of the χ²₁ was 0 below about 1e-16).
	// Model::coef_df: +∞ (Wald z) for the parametric terms, none for the
	// basis coefficients of the smooths.
	model.coef_df = Array<double>(p, std::numeric_limits<double>::quiet_NaN());
	for (intptr_t j = 0; j < n_parametric; j++) model.coef_df[j] = std::numeric_limits<double>::infinity();
	for (intptr_t j = 0; j < n_parametric; j++)
	{
		if (model.se[j] > 0)
		{
			model.stat[j] = model.beta[j] / model.se[j];
			model.p[j] = two_sided_p(model.stat[j], std::numeric_limits<double>::infinity());
		}
	}

	// Fitted values and residuals
	model.fitted = Array<double>(n, 0.0);
	model.residuals = Array<double>(n, 0.0);
	for (intptr_t i = 0; i < n; i++)
	{
		model.fitted[i] = mu[i];
		model.residuals[i] = ym[i] - mu[i];
	}

	// Extra parameters. They count as parameters in AIC/BIC (mgcv adds
	// n.theta to the degrees of freedom of logLik.gam for extended families).
	if (fam.name == "negbin") model.theta = fam_cur.theta;
	if (fam.name == "beta") model.phi = fam_cur.phi;
	if (fam.name == "student") { model.sigma = fam_cur.sigma; model.nu = fam_cur.nu; }
	double df_model = std::min(edf_ic, (double) p) + (double) n_theta;

	model.nobs = n;
	model.nfixed = p;
	model.loglik = fam_cur.loglik_at(ym, full_eta(final_fit.eta), mu);
	model.aic = -2.0 * model.loglik + 2.0 * df_model;
	model.bic = -2.0 * model.loglik + std::log((double)n) * df_model;
	model.deviance = -2.0 * model.loglik;
	model.niter = iter;
	model.converged = converged && !nu_bound_not_optimal && !theta_bound_not_optimal;
	if (theta_on_bound)
	{
		model.well_identified = false;
		String msg = theta_bound_not_optimal
		    ? String::format("The fit stopped on the bound theta = %g although the likelihood still increases inside "
		                     "it: the estimates are not a maximum and the fit is reported as not converged.",
		                     NB_THETA_MAX)
		    : negbin_theta_bound_warning(mu.size() > 0 ? mu.maxCoeff() : 0.0);
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(msg);
	}
	model.method = ml ? Method::ML : (reml ? Method::REML : Method::GCV);   // GCV: GCV or UBRE (Model::fit_method_name)
	if (nu_on_bound != 0)
	{
		// Same wording as the mixed-model engine.
		model.well_identified = false;
		String msg;
		if (nu_bound_not_optimal)
		{
			msg = String::format(
				"The fit stopped on the bound nu = %g although the likelihood still increases "
				"inside it: the estimates are not a maximum and the fit is reported as not converged.",
				nu_on_bound < 0 ? NU_MIN : NU_MAX);
		}
		else if (nu_on_bound < 0)
		{
			msg = String::format(
				"The degrees of freedom are at the lower bound of the model (nu = %g): the residuals "
				"have heavier tails than a Student t with finite variance allows, so nu is not "
				"estimated and the scale sigma is inflated to compensate.", NU_MIN);
		}
		else
		{
			msg = String::format(
				"The degrees of freedom are at the upper bound of the model (nu = %g): the residuals "
				"show no evidence of tails heavier than Gaussian, so nu is not estimated and the "
				"model is in effect a Gaussian regression.", NU_MAX);
		}
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(msg);
	}
	model.smooth_terms = std::move(smooth_results);
	// REML criterion at the optimum (the negative Laplace REML
	// log-likelihood, with the extra parameters at their estimates), as
	// mgcv's m$gcv.ubre. Not reported for UBRE: Phonometrica's uses −2ℓ in
	// place of the deviance, so it differs from mgcv's by a constant (the
	// saturated log-likelihood), which does not move the minimum but would
	// make the value misleading to compare.
	// Nor for a Bayesian fit, whose λ does not minimise it (see penalized_lm).
	if (reml && !bayes) model.smoothing_score = final_fit.score;

	// One log10(λ) per penalty, in smooth_ranges order (as penalized_lm).
	model.smooth_log_lambda = Array<double>(K, 0.0);
	for (intptr_t j = 0; j < K; j++) {
		model.smooth_log_lambda[j] = log_lambda[j];
	}

	check_penalized_fit(edf_total, p, model.smooth_terms, final_fit.score, !bayes);
	if (!lambda_fixed && K > 0)
	{
		// A Bayesian fit: the negative log posterior of the hyperparameters
		// at the mode of the extra parameters (hyper_eval without their
		// priors, which do not change here), with the smoothing parameters
		// not clamped to the bounds.
		check_lambda_bounds(model, smooth_ranges, pen, log_lambda, [&](const std::vector<double> &ll) {
			PirlsFit f = pirls(fam_cur, ll, final_fit.eta, final_fit.mu, final_fit.beta, true);
			BoundTrial t;
			t.score = f.score;
			if (bayes && std::isfinite(t.score))
			{
				for (intptr_t m = 0; m < K; m++)
				{
					const double lt = std::log(ref_sd[m]) - 0.5 * M_LN10 * ll[m];
					t.score -= priors->variance_components.log_density(std::exp(lt)) + lt;
				}
			}
			if (std::isfinite(f.score)) t.eta = f.eta;
			return t;
		}, false, !bayes);
	}

	// ── Bayesian fit: integration over the hyperparameters ───────
	if (bayes)
	{
		store_smooth_penalties(model, pen, ref_sd);
		std::vector<HyperCoord> coords = smooth_sd_coords(smooth_ranges);
		auto add = [&](const char *name, double lower, double upper) {
			HyperCoord hc;
			hc.name = name;
			hc.lower = lower;
			hc.upper = upper;
			coords.push_back(hc);
		};
		const double inf = std::numeric_limits<double>::infinity();
		// Named as the mixed-model engine names them.
		if (fam.name == "negbin") add("theta(NB)", 1e-10, inf);
		if (fam.name == "beta") add("phi(beta)", 1e-10, inf);
		if (fam.name == "student") { add("sigma(student)", 1e-10, inf); add("nu(student)", NU_MIN, NU_MAX); }

		// log p(β | φ) + constant = −½ β'S_λβ − ½ Σ_j ((β_j − μ_j)/s_j)², with
		// the λ of φ kept for as long as φ stays the same (it is asked for
		// one component at a time). β'S_λβ as a sum of squares: see
		// PenaltySet::quad.
		VectorXd cached_phi;
		std::vector<double> cached_ll(K);
		HyperBetaPrior beta_prior = [&](const VectorXd &phi, const VectorXd &b) -> double {
			if (cached_phi.size() != phi.size() || cached_phi != phi)
			{
				for (intptr_t m = 0; m < K; m++)
					cached_ll[m] = std::clamp(2.0 * (std::log(ref_sd[m]) - phi[m]) / M_LN10, LOG_LAMBDA_MIN, LOG_LAMBDA_MAX);
				cached_phi = phi;
			}
			return -0.5 * pen.quad(cached_ll, b) - 0.5 * prior_rows.quad(b);
		};
		hyper_integrate(model, hyper_eval, hyper_mode, coords, n_parametric, Xm, ym, offset, *priors, smooth_ranges,
		                stats_threads(), beta_prior, fam.name == "negbin" || fam.name == "beta" || fam.name == "student" ? without_row : HyperRowOut(),
		                // 2 to 5 ms for 840 rows and 48 coefficients, 0.4 ms for 120 and 11.
		                2.0 * (double) n * (double) (p * p) + 10.0 * (double) (p * p * p) + 300000.0, box);
		// The prior of ν, restricted to its box, as a density (fix batch 24).
		if (fam.name == "student") model.log_marginal -= student_nu_box_log_mass(priors->student_nu);
	}

	return model;
}

// Student-t GAMs are fitted on the response divided by a fixed scale s₀ and
// carried back (audit A4-F2). σ is a free parameter of the likelihood and
// the penalty ½λβ'Sβ is not divided by a scale, so with y → cy the same fit
// has β → cβ, σ → cσ and λ → λ/c²: in large units the optimum left the box
// of the search (log10 λ ≥ −5) and the fit was oversmoothed without warning.
// On y/s₀ the box is in units of s₀, whatever the unit of y, and the result
// is the same model in every unit. s₀ is 1.4826 times the MAD of the
// residuals of the least-squares fit of the parametric part (their root mean
// square if the MAD is 0): exactly proportional to the unit, as the scale of
// the Student-t mixed models (mixed_model.cpp, student_scale). Carried back,
// with β = s₀β̃: β, the standard errors and the fitted values and residuals
// × s₀, the covariance × s₀², σ × s₀, ℓ − n log s₀ (and AIC, BIC and −2ℓ
// accordingly), the REML criterion + (n − M_p) log s₀ (the Hessian in β is
// H̃/s₀² and S_λ = S̃_λ/s₀², so ½ log|H + S_λ| − ½ log|S_λ|₊ changes by
// −M_p log s₀; the ML criterion + n log s₀, its two determinants being on the
// same range space), and log10 λ − 2 log10 s₀, so that λ stays on mgcv's scale
// (scat; constants checked against mgcv). EDF, ν and the tests are unchanged.
//
// A Bayesian fit is rescaled too (fix batch 19, audit A5a-F4): τ_m = c_m/√λ_m
// is in the units of the response, so the same box confined it. Its priors
// are stated in the units of the data (the data-scaled defaults as well as
// the user's), and are carried to y/s₀ by scale_response_priors: the mean
// and SD of every normal prior of a parametric coefficient, the scale of the
// priors of the smooths' SDs and of σ, all divided by s₀. The densities of
// log τ and log σ are then the same functions of the same quantities (the
// Jacobians of the log coordinates are unchanged), the prior of ν is
// unit-free, and the posterior on y/s₀ is the posterior on y with β, τ and σ
// divided by s₀. Carried back, besides the above: the posterior summaries of
// the coefficients (means, modes, medians, SDs and intervals × s₀, pd
// unchanged), the mixture of PosteriorForm (means × s₀, covariances × s₀²),
// the summaries of τ and σ (× s₀; ν unchanged), WAIC and LOO (each pointwise
// log density − log s₀; the effective numbers of parameters, standard errors
// and Pareto k unchanged), and the log marginal likelihood −(n − M_flat) log s₀,
// M_flat the number of directions with a flat prior (the null spaces of the
// penalties: with y → cy, dβ there becomes c dβ, so −n log c holds only when
// every coefficient has a proper prior). The model keeps the priors as the
// user stated them.
static PriorSpec scale_response_priors(const PriorSpec &priors, double s0)
{
	PriorSpec q = priors;
	auto normal = [s0](NormalPrior &np) {
		np.mean /= s0;
		np.sd /= s0;
	};
	// PC: P(τ > u) = α; half-Cauchy, half-normal: scale. All scale families.
	auto sd_prior = [s0](VariancePrior &vp) { vp.param1 /= s0; };
	normal(q.fixed_effects);
	for (auto &kv : q.coefficient_priors) normal(kv.second);
	for (auto &kv : q.auto_coefficient_priors) normal(kv.second);
	sd_prior(q.variance_components);
	sd_prior(q.residual);
	for (auto &kv : q.variance_term_priors) sd_prior(kv.second);
	q.default_scale /= s0;
	return q;
}

static double student_response_scale(const Array<double> &y, const Array<double> &X, intptr_t n_parametric,
                                     const Array<double> &offset)
{
	using namespace Eigen;
	const intptr_t n = y.size();
	if (n == 0) return 1.0;
	VectorXd r(n);
	for (intptr_t i = 0; i < n; i++) r[i] = y[i] - (offset.empty() ? 0.0 : offset[i]);
	if (n_parametric > 0)
	{
		Map<const Matrix<double>> Xm(X.data(), n, X.ncol());
		MatrixXd Xp = Xm.leftCols(n_parametric);
		ColPivHouseholderQR<MatrixXd> qr(Xp);
		VectorXd b = qr.solve(r);
		if (b.allFinite()) r -= Xp * b;
	}
	std::vector<double> v(r.data(), r.data() + n);
	std::nth_element(v.begin(), v.begin() + n / 2, v.end());
	const double med = v[(size_t) (n / 2)];
	for (auto &x : v) x = std::abs(x - med);
	std::nth_element(v.begin(), v.begin() + n / 2, v.end());
	double s = 1.4826 * v[(size_t) (n / 2)];
	if (!(std::isfinite(s) && s > 0.0)) s = std::sqrt(r.squaredNorm() / (double) n);
	return (std::isfinite(s) && s > 0.0) ? s : 1.0;
}

Model penalized_glm(const Array<double> &y, const Array<double> &X,
                    const Family &fam,
                    intptr_t n_parametric,
                    const std::vector<SmoothColumnRange> &smooth_ranges,
                    FittingCallback progress,
                    int max_iter,
                    const Array<double> &offset,
                    Method method,
                    const PriorSpec *priors,
                    const Array<String> *coef_names)
{
	if (fam.name != "student")
		return penalized_glm_core(y, X, fam, n_parametric, smooth_ranges, progress, max_iter, offset, method,
		                          priors, coef_names, 0.0, nullptr);

	validate_penalized_inputs(y, X);
	const intptr_t n = y.size();
	const double s0 = student_response_scale(y, X, n_parametric, offset);
	Array<double> ys(n, 0.0), offs;
	for (intptr_t i = 0; i < n; i++) ys[i] = y[i] / s0;
	if (!offset.empty())
	{
		offs = Array<double>(offset.size(), 0.0);
		for (intptr_t i = 0; i < offset.size(); i++) offs[i] = offset[i] / s0;
	}
	const double shift = 2.0 * std::log10(s0);
	double M_p = 0;
	PriorSpec scaled_priors;
	if (priors) scaled_priors = scale_response_priors(*priors, s0);
	Model model = penalized_glm_core(ys, X, fam, n_parametric, smooth_ranges, progress, max_iter, offs, method,
	                                 priors ? &scaled_priors : nullptr, coef_names, shift, &M_p);

	const double ls = std::log(s0);
	model.y = y;
	if (!offset.empty()) model.offset = offset;
	for (intptr_t j = 0; j < model.beta.size(); j++) model.beta[j] *= s0;
	for (intptr_t j = 0; j < model.se.size(); j++) model.se[j] *= s0;
	for (intptr_t j = 0; j < model.vcov.size(); j++) model.vcov.data()[j] *= s0 * s0;
	for (intptr_t i = 0; i < model.fitted.size(); i++) model.fitted[i] *= s0;
	for (intptr_t i = 0; i < model.residuals.size(); i++) model.residuals[i] *= s0;
	model.sigma *= s0;
	model.loglik -= (double) n * ls;
	model.aic += 2.0 * (double) n * ls;
	model.bic += 2.0 * (double) n * ls;
	model.deviance += 2.0 * (double) n * ls;
	// The ML criterion has no M_p term: + n log s₀ (see "ML selection of smoothing parameters").
	const double M_shift = (method == Method::ML && !priors) ? 0.0 : M_p;
	if (std::isfinite(model.smoothing_score)) model.smoothing_score += ((double) n - M_shift) * ls;
	for (intptr_t j = 0; j < model.smooth_log_lambda.size(); j++) model.smooth_log_lambda[j] -= shift;
	if (priors)
	{
		auto times = [](Array<double> &a, double c) {
			for (intptr_t j = 0; j < a.size(); j++) a.data()[j] *= c;
		};
		auto plus = [](Array<double> &a, double c) {
			for (intptr_t j = 0; j < a.size(); j++) a.data()[j] += c;
		};
		times(model.posterior_mean, s0);
		times(model.posterior_mode, s0);
		times(model.posterior_median, s0);
		times(model.posterior_sd, s0);
		times(model.ci_lower, s0);
		times(model.ci_upper, s0);
		for (auto &v : model.posterior.mean) v *= s0;
		model.posterior.cov.scale(s0 * s0);
		for (size_t j = 0; j < model.posterior.disp.size(); j += 2) model.posterior.disp[j] *= s0;   // σ; ν unchanged
		for (auto &v : model.posterior.log_lambda) v -= shift;
		for (intptr_t j = 0; j < model.hyper_names.size(); j++)
		{
			if (model.hyper_names[j] == "nu(student)") continue;   // the SDs of the smooths and σ
			model.hyper_posterior_mean[j] *= s0;
			model.hyper_posterior_sd[j] *= s0;
			model.hyper_ci_lower[j] *= s0;
			model.hyper_ci_upper[j] *= s0;
		}
		// Every coefficient but the parametric ones has a flat prior on the
		// null spaces of the penalties (see M_flat in penalized_glm_core).
		const double M_flat = M_p - (double) n_parametric;
		model.log_marginal -= ((double) n - M_flat) * ls;
		model.waic += 2.0 * (double) n * ls;
		model.lppd -= (double) n * ls;
		plus(model.elpd_i, -ls);
		model.loo_ic += 2.0 * (double) n * ls;
		plus(model.elpd_loo_i, -ls);
		model.priors = *priors;
	}
	return model;
}

Model refit_gam_ml(const Model &m, FittingCallback progress)
{
	if (!m.gam_refit)
		throw error("This GAM cannot be refitted by ML here: the penalties of its smooth terms are not stored with it (a "
		            "model loaded from a saved analysis). Refit it with fit_method = \"ML\"");
	if (m.y.size() != m.nobs || m.X.ndim() != 2 || m.X.nrow() != m.nobs)
		throw error("This GAM cannot be refitted by ML here: its data are not stored with it. Refit it with "
		            "fit_method = \"ML\"");
	const GamRefit &g = *m.gam_refit;
	Model r;
	if (m.family == "gaussian")
	{
		r = penalized_lm(m.y, m.X, g.n_parametric, g.ranges, std::move(progress), m.offset, Method::ML, m.has_ar() ? m.ar.rho : 0.0,
		                 m.ar_starts);
		if (m.has_ar())
		{
			r.ar = m.ar;
			r.ar_starts = m.ar_starts;
			// As fit(): an estimated ρ counts in AIC and BIC.
			if (m.ar.estimate)
			{
				r.aic += 2.0;
				r.bic += std::log((double) r.nobs);
			}
		}
	}
	else
	{
		r = penalized_glm(m.y, m.X, Family::from_name(m.family), g.n_parametric, g.ranges, std::move(progress), 50,
		                  m.offset, Method::ML);
	}
	r.formula = m.formula;
	r.label = m.label;
	r.coef_names = m.coef_names;
	r.nfixed = g.n_parametric;   // as fit() reports a GAM: the parametric columns
	r.source_rows = m.source_rows;
	r.source_row_count = m.source_row_count;
	r.response_levels = m.response_levels;
	r.gam_refit = m.gam_refit;
	return r;
}

} // namespace phonometrica::stats
