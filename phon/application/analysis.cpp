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
 * Created: 30/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <iomanip>
#include <limits>
#include <string>
#include <string_view>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/fitting.hpp>
#include <phon/statistics/formula.hpp>
#include <phon/statistics/predict.hpp>
#include <phon/utils/xml.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/helpers.hpp>

namespace phonometrica {

// =====================================================================
// Constructors
// =====================================================================

Analysis::Analysis(Directory *parent, Handle<DataTable> source) :
	Document(parent, String()),
	m_source(std::move(source))
{
	m_source->open();
	m_source_path = m_source->path();
	m_modified = true; // new analysis, needs saving
	m_content_modified = true;
	m_loaded = true; // already initialized — don't try to load from disk
}

Analysis::Analysis(Directory *parent, const String &path) :
	Document(parent, path)
{

}


// =====================================================================
// Fitting
// =====================================================================

int Analysis::fit(const String &formula_str, const String &family, stats::FittingCallback progress, const stats::PriorSpec *priors, int max_iter, const stats::FitOptions *opts)
{
	if (!m_source) {
		throw error("Cannot fit model: source data is not available");
	}

	auto formula = stats::Formula::parse(formula_str);
	stats::Model model;
	if (priors) {
		model = stats::fit(*m_source, formula, family, *priors,
		                    m_coding, std::move(progress), max_iter);
	} else if (opts) {
		model = stats::fit(*m_source, formula, family, *opts,
		                    m_coding, std::move(progress), max_iter);
	} else {
		model = stats::fit(*m_source, formula, family, m_coding, std::move(progress), max_iter);
	}
	model.formula = formula.to_string();
	model.compute_pseudo_r2();
	m_models.push_back(std::move(model));
	m_modified = true;
	m_content_modified = true;
	return (int)m_models.size() - 1;
}

int Analysis::add_model(stats::Model model)
{
	m_models.push_back(std::move(model));
	m_modified = true;
	m_content_modified = true;
	return (int)m_models.size() - 1;
}

void Analysis::remove_model(int index)
{
	if (index >= 0 && index < (int)m_models.size())
	{
		m_models.erase(m_models.begin() + index);
		m_modified = true;
		m_content_modified = true;
	}
}

void Analysis::refit(int index, stats::FittingCallback progress, int max_iter)
{
	if (!m_source) {
		throw error("Cannot refit model: source data is not available");
	}
	if (index < 0 || index >= (int)m_models.size()) {
		throw error("Cannot refit model: invalid index");
	}

	// Reproduce the model from its own stored spec — formula, family, and
	// (when Bayesian) priors all live on the existing Model. The GUI is
	// not consulted, so refit is well-defined regardless of which model is
	// currently displayed. The estimation method (ML/REML) also round-trips
	// via Model::method.
	const stats::Model &existing = m_models[index];
	auto formula = stats::Formula::parse(existing.formula);
	String family = existing.family;
	bool bayesian = existing.is_bayesian();

	// Build the new model first; only commit to m_models[index] after a
	// successful fit so the original is preserved on any thrown exception.
	stats::Model model;
	if (bayesian) {
		model = stats::fit(*m_source, formula, family, existing.priors,
		                    m_coding, std::move(progress), max_iter);
	} else if (existing.method == stats::Method::REML || existing.has_ar() || existing.has_smooth_terms()
	           || (existing.has_random_effects() && existing.is_gaussian()) || existing.quadrature > 1) {
		// A Gaussian mixed model fitted by ML is refitted by ML: the default
		// of fit() for these models is REML (audit A3a-F4).
		// A GAM keeps its smoothing criterion: REML, ML, or GCV/UBRE (also a GAM
		// saved by a version whose default that was; the default is now REML,
		// audit A4-F4).
		// AR(1) residuals: refit with the same series specification, and
		// re-estimate ρ if it was estimated.
		stats::FitOptions opts;
		opts.method = existing.method;
		if (existing.has_smooth_terms())
			opts.method = existing.smoothing_by_gcv() ? stats::Method::GCV
			              : (existing.smoothing_by_ml() ? stats::Method::ML : stats::Method::REML);
		opts.ar = existing.ar;
		// The likelihood by quadrature: with the same number of nodes.
		opts.quadrature = (int) existing.quadrature;
		model = stats::fit(*m_source, formula, family, opts,
		                    m_coding, std::move(progress), max_iter);
	} else {
		model = stats::fit(*m_source, formula, family, m_coding, std::move(progress), max_iter);
	}
	model.formula = formula.to_string();
	model.compute_pseudo_r2();

	// Carry over the user-defined display label so renames survive a refit.
	model.label = std::move(m_models[index].label);

	m_models[index] = std::move(model);
	m_modified = true;
	m_content_modified = true;
}

Array<String> Analysis::column_names() const
{
	if (!m_source) return {};
	Array<String> names;
	intptr_t nc = m_source->column_count();
	for (intptr_t j = 0; j < nc; j++) {
		names.append(m_source->get_header(j));
	}
	return names;
}

void Analysis::write_recovery_copy(const String &path)
{
	// write() marks the models as saved.
	bool modified = m_modified;
	Document::write_recovery_copy(path);
	m_modified = modified;
}

void Analysis::restore_content(const String &path)
{
	// load() leaves the source of an analysis that has one (an unsaved concordance, given at construction).
	Document::restore_content(path);
	m_modified = true;
}

bool Analysis::content_modified() const
{
	return m_modified || Document::content_modified();
}


// =====================================================================
// Reference levels and contrasts
// =====================================================================

void Analysis::set_reference_level(const String &variable, const String &level)
{
	m_coding.reference_levels[variable] = level;
	m_modified = true;
	m_content_modified = true;
}

void Analysis::clear_reference_level(const String &variable)
{
	auto it = m_coding.reference_levels.find(variable);
	if (it != m_coding.reference_levels.end())
	{
		m_coding.reference_levels.erase(it);
		m_modified = true;
		m_content_modified = true;
	}
}

String Analysis::reference_level(const String &variable) const
{
	auto it = m_coding.reference_levels.find(variable);
	return (it != m_coding.reference_levels.end()) ? it->second : String();
}

void Analysis::set_sum_contrasts(const String &variable, bool sum)
{
	if (sum == sum_contrasts(variable)) return;
	if (sum) m_coding.sum_contrasts[variable] = true;
	else m_coding.sum_contrasts.erase(variable);
	m_modified = true;
	m_content_modified = true;
}


// =====================================================================
// Order of the levels in plots
// =====================================================================

void Analysis::set_level_orders(LevelOrders orders)
{
	std::erase_if(orders, [](const auto &item) { return item.second.empty(); });
	auto same = [](const auto &a, const auto &b) {
		return a.first == b.first && std::equal(a.second.begin(), a.second.end(), b.second.begin(), b.second.end());
	};
	if (std::equal(orders.begin(), orders.end(), m_level_orders.begin(), m_level_orders.end(), same)) return;
	m_level_orders = std::move(orders);
	m_modified = true;
	m_content_modified = true;
}


// =====================================================================
// Append model values to source
// =====================================================================

void Analysis::append_columns_to_source(const AppendColumnsRequest &request)
{
	if (!m_source) {
		throw error("Source data is not available");
	}
	if (request.columns.empty()) {
		return; // nothing to do
	}

	intptr_t nr = m_source->row_count();

	// Pre-flight validation: check for collisions and length mismatches up
	// front, so we either succeed completely or leave the source untouched.
	// (add_numeric_column on Dataset/Concordance mutates state incrementally,
	// so we cannot rely on them to roll back on a mid-request failure.)
	Array<String> headers;
	for (auto &col : request.columns)
	{
		if (col.values.size() != nr) {
			throw error("Cannot append column '%': expected % values, got %",
			            col.header, nr, col.values.size());
		}
		headers.append(col.header);
	}
	m_source->check_new_column_names(headers, "Cannot append columns");

	// Dispatch by concrete type. Both Dataset and Concordance expose an
	// identically-signed add_numeric_column(header, std::vector<double>).
	auto *ds   = dynamic_cast<Dataset*>(m_source.get());
	auto *conc = dynamic_cast<Concordance*>(m_source.get());
	if (!ds && !conc) {
		throw error("Source is not a dataset or a concordance; cannot append columns");
	}

	for (auto &col : request.columns)
	{
		// Copy the Array<double> into the std::vector<double> expected by
		// add_numeric_column; NaN entries flow through unchanged.
		std::vector<double> vals;
		vals.reserve(nr);
		for (intptr_t i = 0; i < nr; i++)
			vals.push_back(col.values[i]);

		if (ds) {
			ds->add_numeric_column(col.header, vals);
		} else {
			conc->add_numeric_column(col.header, vals);
		}
	}

	// Intentionally do NOT flip m_modified: the Analysis itself hasn't
	// changed, only its source. Dataset::add_numeric_column and
	// Concordance::add_numeric_column have already marked the source document
	// modified (m_content_modified / modify()).
}


// =====================================================================
// Source resolution
// =====================================================================

void Analysis::resolve_source()
{
	if (m_source) return;
	if (m_source_path.empty()) return;

	auto project = Project::get();

	// Try exact path match first.
	try
	{
		auto doc = project->get(m_source_path);
		if (doc)
		{
			m_source = handle_cast<DataTable>(doc);
			if (m_source) {
				m_source->open();
				return;
			}
		}
	}
	catch (...) { }

	// Fallback: search all registered files by matching filename.
	auto target = filesystem::base_name(m_source_path);
	for (auto &kv : project->files())
	{
		auto &doc = kv.second;
		if (filesystem::base_name(doc->path()) == target)
		{
			m_source = handle_cast<DataTable>(doc);
			if (m_source) {
				m_source_path = doc->path(); // update to the resolved path
				m_source->open();
				return;
			}
		}
	}
}


// =====================================================================
// Serialization helpers
// =====================================================================

namespace {

// Write a vector of doubles as space-separated text with full precision.
String doubles_to_string(const Array<double> &arr)
{
	std::ostringstream oss;
	oss << std::setprecision(17);
	for (intptr_t i = 0; i < arr.size(); i++)
	{
		if (i > 0) oss << ' ';
		double v = arr[i];
		if (std::isnan(v))
			oss << "nan";
		else if (std::isinf(v))
			oss << (v < 0 ? "-inf" : "inf");
		else
			oss << v;
	}
	return String(oss.str());
}

// Write a scalar double with the same conventions as doubles_to_string.
// NaN and Inf get portable tokens instead of the runtime-dependent output
// of %.17g (which renders "-nan(ind)" / "1.#INF" on some Windows builds);
// parse_double_safe() is the symmetric reader.
String format_scalar(double v)
{
	if (std::isnan(v)) return String("nan");
	if (std::isinf(v)) return String(v < 0 ? "-inf" : "inf");
	return String::format("%.17g", v);
}

// Write a vector of strings as comma-separated text.
String strings_to_csv(const Array<String> &arr)
{
	String result;
	for (intptr_t i = 0; i < arr.size(); i++)
	{
		if (i > 0) result.append(",");
		result.append(arr[i]);
	}
	return result;
}

// The number at the start of a text, or NaN. Not std::stod(), which throws for the numbers below 2.2e-308: the p-value of
// a very large t statistic can be one of them.
double read_number(const char *text)
{
	char *end = nullptr;
	double v = std::strtod(text, &end);
	return end == text ? std::nan("") : v;
}

// Parse space-separated doubles, handling NaN and Inf.
Array<double> parse_doubles(const char *text)
{
	Array<double> result;
	std::istringstream iss(text);
	std::string token;
	while (iss >> token)
	{
		if (token == "nan" || token == "-nan" || token == "NaN" || token == "-NaN")
			result.append(std::nan(""));
		else if (token == "inf" || token == "Inf")
			result.append(std::numeric_limits<double>::infinity());
		else if (token == "-inf" || token == "-Inf")
			result.append(-std::numeric_limits<double>::infinity());
		else
			result.append(read_number(token.c_str()));
	}
	return result;
}

// Overload of doubles_to_string for std::vector<double>. Used for serialising
// the Z_design field of RandomEffectGroup, which is stored as a flat vector
// rather than an Array.
String doubles_to_string(const std::vector<double> &vec)
{
	std::ostringstream oss;
	oss << std::setprecision(17);
	for (size_t i = 0; i < vec.size(); i++)
	{
		if (i > 0) oss << ' ';
		double v = vec[i];
		if (std::isnan(v))
			oss << "nan";
		else if (std::isinf(v))
			oss << (v < 0 ? "-inf" : "inf");
		else
			oss << v;
	}
	return String(oss.str());
}

// Counterpart reader returning std::vector<double>.
std::vector<double> parse_doubles_vector(const char *text)
{
	std::vector<double> result;
	std::istringstream iss(text);
	std::string token;
	while (iss >> token)
	{
		if (token == "nan" || token == "-nan" || token == "NaN" || token == "-NaN")
			result.push_back(std::nan(""));
		else if (token == "inf" || token == "Inf")
			result.push_back(std::numeric_limits<double>::infinity());
		else if (token == "-inf" || token == "-Inf")
			result.push_back(-std::numeric_limits<double>::infinity());
		else
			result.push_back(read_number(token.c_str()));
	}
	return result;
}

// Base64 (RFC 4648, with padding), written one byte at a time so that no
// copy of the bytes is made.
class Base64Writer
{
public:

	explicit Base64Writer(size_t bytes) { m_out.reserve((bytes + 2) / 3 * 4); }

	void put_byte(uint8_t byte)
	{
		m_group = (m_group << 8) | byte;
		if (++m_bytes < 3) return;
		for (int shift = 18; shift >= 0; shift -= 6) m_out += digits[(m_group >> shift) & 63];
		m_group = 0;
		m_bytes = 0;
	}

	// A double as its 8 bytes, least significant byte first.
	void put_double(double v)
	{
		uint64_t u;
		std::memcpy(&u, &v, sizeof u);
		for (int b = 0; b < 8; b++) put_byte((uint8_t) ((u >> (8 * b)) & 0xff));
	}

	std::string finish()
	{
		if (m_bytes > 0)
		{
			const int padding = 3 - m_bytes;
			for (int b = 0; b < padding; b++) put_byte(0);
			for (int b = 0; b < padding; b++) m_out[m_out.size() - 1 - (size_t) b] = '=';
		}
		return std::move(m_out);
	}

private:

	static constexpr const char *digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string m_out;
	uint32_t m_group = 0;
	int m_bytes = 0;
};

// The number of bytes of base64 text, or -1 if its length is not that of
// base64 (empty text included).
intptr_t base64_size(std::string_view text)
{
	if (text.empty() || text.size() % 4 != 0) return -1;
	size_t padding = 0;
	while (padding < 2 && text[text.size() - 1 - padding] == '=') padding++;
	return (intptr_t) (text.size() / 4 * 3 - padding);
}

// Decode base64 text, giving its bytes one by one to sink(byte), without a
// copy of them. False at the first character that is not base64 (the bytes
// given until then are to be thrown away).
template<class Sink>
bool decode_base64(std::string_view text, Sink &&sink)
{
	const intptr_t count = base64_size(text);
	if (count < 0) return false;
	const size_t padding = text.size() / 4 * 3 - (size_t) count;
	intptr_t done = 0;
	uint32_t group = 0;
	for (size_t i = 0; i < text.size(); i++)
	{
		const char c = text[i];
		uint32_t digit = 0;
		if (c >= 'A' && c <= 'Z') digit = (uint32_t) (c - 'A');
		else if (c >= 'a' && c <= 'z') digit = (uint32_t) (c - 'a') + 26;
		else if (c >= '0' && c <= '9') digit = (uint32_t) (c - '0') + 52;
		else if (c == '+') digit = 62;
		else if (c == '/') digit = 63;
		else if (c != '=' || i < text.size() - padding) return false;
		group = (group << 6) | digit;
		if (i % 4 != 3) continue;
		for (int shift = 16; shift >= 0 && done < count; shift -= 8, done++)
			sink((uint8_t) ((group >> shift) & 0xff));
		group = 0;
	}
	return true;
}

// Bytes given one by one, as doubles of 8 bytes, least significant first.
struct DoubleBytes
{
	uint64_t u = 0;
	int filled = 0;

	// True when a double is complete, then in v.
	bool add(uint8_t byte, double &v)
	{
		u |= (uint64_t) byte << (8 * filled);
		if (++filled < 8) return false;
		std::memcpy(&v, &u, sizeof v);
		u = 0;
		filled = 0;
		return true;
	}
};

// Doubles as base64 of their 8 bytes, least significant byte first: exact,
// and less than half the size of the decimal text. For the covariances of the
// components of a Bayesian posterior.
std::string doubles_to_base64(const std::vector<double> &vec)
{
	Base64Writer out(vec.size() * 8);
	for (double v : vec) out.put_double(v);
	return out.finish();
}

// The counterpart reader. False, and nothing read, when the text is not the
// base64 of a whole number of doubles.
bool base64_to_doubles(std::string_view text, std::vector<double> &vec)
{
	vec.clear();
	const intptr_t count = base64_size(text);
	if (count < 0 || count % 8 != 0) return false;
	vec.reserve((size_t) count / 8);
	DoubleBytes bytes;
	double v;
	if (decode_base64(text, [&](uint8_t byte) { if (bytes.add(byte, v)) vec.push_back(v); })) return true;
	vec = std::vector<double>();
	return false;
}

// Single-precision numbers as base64 of their 4 bytes, least significant byte
// first: the draws of a Bayesian posterior (stats::ShapeDraws), whose
// precision this is.
std::string floats_to_base64(const std::vector<float> &vec)
{
	Base64Writer out(vec.size() * 4);
	for (float v : vec)
	{
		uint32_t u;
		std::memcpy(&u, &v, sizeof u);
		for (int b = 0; b < 4; b++) out.put_byte((uint8_t) (u >> (8 * b)));
	}
	return out.finish();
}

// The counterpart reader. False, and nothing read, when the text is not the
// base64 of a whole number of values.
bool base64_to_floats(std::string_view text, std::vector<float> &vec)
{
	vec.clear();
	const intptr_t count = base64_size(text);
	if (count < 0 || count % 4 != 0) return false;
	vec.reserve((size_t) count / 4);
	uint32_t u = 0;
	int filled = 0;
	auto sink = [&](uint8_t byte) {
		u |= (uint32_t) byte << (8 * filled);
		if (++filled < 4) return;
		float v;
		std::memcpy(&v, &u, sizeof v);
		vec.push_back(v);
		u = 0;
		filled = 0;
	};
	if (decode_base64(text, sink)) return true;
	vec = std::vector<float>();
	return false;
}

constexpr const char *DRAW_ENCODING = "base64-float32-le";

// The layout of <Covariances> (stats::ComponentCovariances), and its encoding.
// Files saved before fix batch 23b have no such attribute: whole matrices, as
// decimal text.
constexpr const char *COVARIANCE_LAYOUT = "levels-1";
constexpr const char *COVARIANCE_ENCODING = "base64-float64-le";

// The large arrays of a model (fix batch 27): the design matrix, vcov, the
// arrays with one value per observation, the design of the random effects,
// the means of the components of a posterior, the constraint matrices of
// smooths. They are written by add_array_node() and read by read_array_node(),
// nothing else; small arrays (coefficients, standard errors, knots...) stay
// decimal text, which can be read.
//
// The node has encoding="base64-float64-le" and its dimensions: nrow and ncol
// for a matrix (the values in the order of Array, column after column), size
// otherwise. The text is the base64 of the values, as for <Covariances>, or of
// a mask followed by the values the mask does not give:
//   - layout="zero-mask": a bit per value, 0 for +0, 1 for a value that
//     follows;
//   - layout="zero-one-mask": two bits per value, 0 for +0, 1 for a value
//     that follows, 2 for 1.
// The bits of a value come after those of the values before it, from the
// least significant bit of each byte; the last byte is padded with 0. The
// writer takes the shortest of the three: a mask for the design matrices,
// mostly zeros (random effects and random smooths) and ones (intercept,
// factors), which decimal text writes in two bytes each.
//
// Files saved before have decimal text and no encoding attribute, which is
// still read. A node with another encoding or layout, text that is not
// base64, or a number of values other than its dimensions is not read: the
// array is left empty, as a design matrix or vcov of the wrong size always
// was, and what needs it says so.
constexpr const char *ARRAY_ENCODING = COVARIANCE_ENCODING;
constexpr const char *ARRAY_LAYOUTS[3] = { nullptr, "zero-mask", "zero-one-mask" };

// The code of a value in a mask of `bits` bits per value (see above).
unsigned array_code(double v, int bits)
{
	uint64_t u;
	std::memcpy(&u, &v, sizeof u);
	if (u == 0) return 0;
	return bits == 2 && v == 1.0 ? 2 : 1;
}

void add_array_node(xml_node parent, const char *name, const double *v, intptr_t n, intptr_t nrow, intptr_t ncol)
{
	size_t zeros = 0, ones = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		const unsigned code = array_code(v[i], 2);
		zeros += code == 0;
		ones += code == 2;
	}
	// Bytes of each form, and the bits per value of the mask of the shortest (0: none).
	const size_t size[3] = { 8 * (size_t) n, ((size_t) n + 7) / 8 + 8 * ((size_t) n - zeros),
	                         ((size_t) n + 3) / 4 + 8 * ((size_t) n - zeros - ones) };
	int bits = 0;
	for (int b = 1; b <= 2; b++) if (size[b] < size[bits]) bits = b;

	auto node = parent.append_child(name);
	if (ncol >= 0)
	{
		node.append_attribute("nrow").set_value(std::to_string((long long) nrow).c_str());
		node.append_attribute("ncol").set_value(std::to_string((long long) ncol).c_str());
	}
	else node.append_attribute("size").set_value(std::to_string((long long) n).c_str());
	node.append_attribute("encoding").set_value(ARRAY_ENCODING);
	if (bits > 0) node.append_attribute("layout").set_value(ARRAY_LAYOUTS[bits]);

	Base64Writer out(size[bits]);
	if (bits > 0)
	{
		const intptr_t per_byte = 8 / bits;
		for (intptr_t first = 0; first < n; first += per_byte)
		{
			unsigned byte = 0;
			for (intptr_t i = first; i < std::min(n, first + per_byte); i++)
				byte |= array_code(v[i], bits) << (bits * (i - first));
			out.put_byte((uint8_t) byte);
		}
	}
	for (intptr_t i = 0; i < n; i++)
		if (bits == 0 || array_code(v[i], bits) == 1) out.put_double(v[i]);
	node.append_child(node_pcdata).set_value(out.finish().c_str());
}

void add_array_node(xml_node parent, const char *name, const Array<double> &a)
{
	if (a.ndim() == 2) add_array_node(parent, name, a.data(), a.size(), a.nrow(), a.ncol());
	else add_array_node(parent, name, a.data(), a.size(), -1, -1);
}

void add_array_node(xml_node parent, const char *name, const std::vector<double> &v)
{
	add_array_node(parent, name, v.data(), (intptr_t) v.size(), -1, -1);
}

// Read a node written by add_array_node(), or the decimal text of a file
// saved before (nrow and ncol are then those of the node, if any, as for the
// design matrix). False when the node cannot be read (see above): values is
// then empty.
bool read_array_node(xml_node node, std::vector<double> &values, intptr_t &nrow, intptr_t &ncol)
{
	values.clear();
	nrow = ncol = -1;
	auto r = node.attribute("nrow"), c = node.attribute("ncol");
	if (r && c)
	{
		nrow = std::atoll(r.as_string());
		ncol = std::atoll(c.as_string());
	}
	auto encoding = node.attribute("encoding");
	if (!encoding)
	{
		values = parse_doubles_vector(node.text().get());
		return true;
	}
	if (std::string_view(encoding.as_string()) != ARRAY_ENCODING) return false;
	int bits = 0;
	if (auto layout = node.attribute("layout"))
	{
		const std::string_view name(layout.as_string());
		while (++bits <= 2 && name != ARRAY_LAYOUTS[bits]) { }
		if (bits > 2) return false;
	}
	// The number of values: at most 6 a character of base64 (one bit each).
	const std::string_view text(node.text().get());
	const intptr_t most = 6 * (intptr_t) text.size();
	intptr_t n = -1;
	if (r && c) { if (nrow >= 0 && ncol >= 0 && nrow <= most && (ncol == 0 || nrow <= most / ncol)) n = nrow * ncol; }
	else if (auto size = node.attribute("size")) n = std::atoll(size.as_string());
	if (n < 0 || n > most) return false;
	if (n == 0) return text.empty();
	// The mask comes first: once it is read, the values that follow it are
	// counted, and the size of the text checked, before they are read.
	const intptr_t count = base64_size(text);
	const size_t mask_size = bits == 0 ? 0 : ((size_t) n * (size_t) bits + 7) / 8;
	if (count < (intptr_t) mask_size) return false;
	std::vector<uint8_t> mask;
	mask.reserve(mask_size);
	auto code = [&](size_t i) { return bits == 0 ? 1u : (unsigned) (mask[i * bits / 8] >> (i * bits % 8)) & ((1u << bits) - 1); };
	bool ok = true;
	size_t next = 0;   // the value the next double goes to
	DoubleBytes bytes;
	double v;
	auto start = [&]() {
		size_t follow = bits == 0 ? (size_t) n : 0;
		for (size_t i = 0; bits > 0 && i < (size_t) n; i++)
		{
			const unsigned k = code(i);
			if (k == 3) return false;
			follow += k == 1;
		}
		if (bits > 0 && (size_t) n * bits % 8 != 0 && (mask.back() >> ((size_t) n * bits % 8)) != 0) return false;
		if ((size_t) count != mask_size + 8 * follow) return false;
		values.assign((size_t) n, 0.0);
		for (size_t i = 0; i < (size_t) n; i++) if (code(i) == 2) values[i] = 1.0;
		return true;
	};
	if (bits == 0) ok = start();
	auto sink = [&](uint8_t byte) {
		if (!ok) return;
		if (mask.size() < mask_size)
		{
			mask.push_back(byte);
			if (mask.size() == mask_size) ok = start();
			return;
		}
		if (!bytes.add(byte, v)) return;
		while (code(next) != 1) next++;
		values[next++] = v;
	};
	if (ok && decode_base64(text, sink) && ok) return true;
	values = std::vector<double>();
	return false;
}

// read_array_node() for a field held in an Array: a vector (or the flat
// values of a matrix written as text before, which their reader reshapes).
// Empty when the node cannot be read.
Array<double> read_array_values(xml_node node)
{
	std::vector<double> values;
	intptr_t nrow, ncol;
	if (!read_array_node(node, values, nrow, ncol)) return Array<double>();
	Array<double> out((intptr_t) values.size(), 0.0);
	if (!values.empty()) std::memcpy(out.data(), values.data(), values.size() * sizeof(double));
	return out;
}

// Write a vector of intptr_t as space-separated decimal text. Used for the
// per-observation level indices of RandomEffectGroup.
String intptr_vector_to_string(const std::vector<intptr_t> &vec)
{
	std::ostringstream oss;
	for (size_t i = 0; i < vec.size(); i++)
	{
		if (i > 0) oss << ' ';
		oss << vec[i];
	}
	return String(oss.str());
}

std::vector<intptr_t> parse_intptr_vector(const char *text)
{
	std::vector<intptr_t> result;
	std::istringstream iss(text);
	std::string token;
	while (iss >> token)
	{
		try {
			result.push_back((intptr_t) std::stoll(token));
		} catch (...) {
			// Skip malformed tokens silently — robust against partial files.
		}
	}
	return result;
}

// Write a 0-indexed vector of intptr_t as space-separated integers.
String intptrs_to_string(const std::vector<intptr_t> &arr)
{
	std::ostringstream oss;
	for (size_t i = 0; i < arr.size(); i++)
	{
		if (i > 0) oss << ' ';
		oss << arr[i];
	}
	return String(oss.str());
}

// Parse space-separated intptr_t values.
std::vector<intptr_t> parse_intptrs(const char *text)
{
	std::vector<intptr_t> result;
	std::istringstream iss(text);
	std::string token;
	while (iss >> token)
	{
		try {
			result.push_back((intptr_t)std::stoll(token));
		} catch (...) {
			result.push_back((intptr_t)0);
		}
	}
	return result;
}

// Parse a single double value, handling NaN and Inf.
double parse_double_safe(const char *text)
{
	std::string s(text);
	// Trim whitespace.
	size_t start = s.find_first_not_of(" \t\r\n");
	if (start == std::string::npos) return std::nan("");
	s = s.substr(start);

	if (s == "nan" || s == "-nan" || s == "NaN" || s == "-NaN")
		return std::nan("");
	if (s == "inf" || s == "Inf")
		return std::numeric_limits<double>::infinity();
	if (s == "-inf" || s == "-Inf")
		return -std::numeric_limits<double>::infinity();

	return read_number(s.c_str());
}

// Parse comma-separated strings.
Array<String> parse_csv_strings(const char *text)
{
	Array<String> result;
	String s(text);
	auto parts = s.split(",");
	for (auto &part : parts) {
		if (!part.empty()) result.append(part);
	}
	return result;
}

// Write a list of strings (coefficient names, levels...): comma-separated
// text, as files have always held them, unless one of them contains a comma
// or is empty, which that form cannot hold (a level "a,b" would come back as
// two levels): then one <Item> per string, with format="items" on the node.
// Files without such a label are unchanged.
void add_string_list(xml_node parent, const char *name, const Array<String> &arr)
{
	bool plain = true;
	for (intptr_t i = 0; i < arr.size(); i++)
	{
		std::string_view v(arr[i].data(), (size_t) arr[i].size());
		if (v.empty() || v.find(',') != std::string_view::npos) plain = false;
	}
	if (plain)
	{
		add_data_node(parent, name, strings_to_csv(arr));
		return;
	}
	auto node = parent.append_child(name);
	node.append_attribute("format").set_value("items");
	for (intptr_t i = 0; i < arr.size(); i++)
	{
		auto item = node.append_child("Item");
		item.append_child(node_pcdata).set_value(arr[i].data());
	}
}

// Read a list written by add_string_list (either form).
Array<String> read_string_list(xml_node node)
{
	if (std::string_view(node.attribute("format").as_string()) == "items")
	{
		Array<String> result;
		for (auto item = node.first_child(); item; item = item.next_sibling())
			if (std::string_view(item.name()) == "Item") result.append(String(item.text().get()));
		return result;
	}
	return parse_csv_strings(node.text().get());
}

} // anonymous namespace


// =====================================================================
// XML Write
// =====================================================================

void Analysis::write()
{
	xml_document doc;

	auto root = doc.append_child("Phonometrica");
	root.append_attribute("class").set_value("Analysis");
	// The version of the application that writes the file: the models are saved with their numerical results, and a
	// later version can tell from it how they were computed and stored. Files written before version 1.0 have none.
	m_file_version = String(utils::get_version().c_str());
	root.append_attribute("version").set_value(m_file_version.data());

	// Source reference
	{
		// The data table may have been saved to another file since the analysis was made.
		if (m_source && m_source->has_path()) m_source_path = m_source->path();
		String rel_path = m_source_path;
		Project::compress(rel_path, Project::get()->directory());
		add_data_node(root, "Source", rel_path);
	}

	// Reference levels
	if (!m_coding.reference_levels.empty())
	{
		auto rl_node = root.append_child("ReferenceLevels");
		for (auto &kv : m_coding.reference_levels)
		{
			auto entry = rl_node.append_child("Ref");
			entry.append_attribute("variable").set_value(kv.first.data());
			entry.append_attribute("level").set_value(kv.second.data());
		}
	}

	// Factors with sum contrasts (treatment contrasts are not written)
	if (!m_coding.sum_contrasts.empty())
	{
		auto contrasts_node = root.append_child("Contrasts");
		for (auto &kv : m_coding.sum_contrasts)
		{
			if (!kv.second) continue;
			auto entry = contrasts_node.append_child("Factor");
			entry.append_attribute("variable").set_value(kv.first.data());
			entry.append_attribute("coding").set_value("sum");
		}
	}

	// Order of the levels in plots
	if (!m_level_orders.empty())
	{
		auto orders_node = root.append_child("LevelOrders");
		for (auto &[variable, levels] : m_level_orders)
		{
			auto entry = orders_node.append_child("Variable");
			entry.append_attribute("name").set_value(variable.data());
			for (auto &level : levels)
				entry.append_child("Level").append_attribute("value").set_value(level.data());
		}
	}

	// Models
	auto models_node = root.append_child("Models");

	for (auto &m : m_models)
	{
		auto mn = models_node.append_child("Model");

		add_data_node(mn, "Formula", m.formula);
		if (!m.label.empty())
			add_data_node(mn, "Label", m.label);
		add_data_node(mn, "Family", m.family);
		add_data_node(mn, "Link", m.link);
		add_data_node(mn, "Nobs", String::convert(m.nobs));
		add_data_node(mn, "Nfixed", String::convert(m.nfixed));

		add_string_list(mn, "CoefNames", m.coef_names);
		add_data_node(mn, "Beta", doubles_to_string(m.beta));
		add_data_node(mn, "Se", doubles_to_string(m.se));
		add_data_node(mn, "Stat", doubles_to_string(m.stat));
		add_data_node(mn, "P", doubles_to_string(m.p));
		add_array_node(mn, "Fitted", m.fitted);
		add_array_node(mn, "Residuals", m.residuals);
		add_array_node(mn, "Y", m.y);
		if (!m.source_rows.empty())
			add_data_node(mn, "SourceRows", intptrs_to_string(m.source_rows));
		if (m.source_row_count > 0)
			add_data_node(mn, "SourceRowCount", String::convert(m.source_row_count));
		// The offset at the rows of the fit, and its mean (the value of the
		// offset in marginal means and effect plots), so that predict(model)
		// and the post hoc tables of a reloaded model add it (audit A7-F3).
		if (!m.offset.empty())
			add_array_node(mn, "Offset", m.offset);
		if (std::isfinite(m.offset_mean))
			add_data_node(mn, "OffsetMean", format_scalar(m.offset_mean));
		// GAMs: log10(λ) of every penalty (scaled residuals redraw the random-effect smooths from them; Export to R
		// compares them with mgcv's). Not saved before fix batch 13b, although model.hpp said it was.
		if (!m.smooth_log_lambda.empty())
			add_data_node(mn, "SmoothLogLambda", doubles_to_string(m.smooth_log_lambda));
		// Bayesian GAMs: the penalty of each smooth and its reference standard deviation, from which the export to
		// Stan states the priors (Model::smooth_penalties). A file without them opens; the export asks for a refit.
		if (!m.smooth_penalties.empty())
		{
			auto sp_node = mn.append_child("SmoothPenalties");
			for (auto &sp : m.smooth_penalties)
			{
				auto pn = sp_node.append_child("Penalty");
				add_data_node(pn, "ColStart", String::convert(sp.col_start));
				add_data_node(pn, "ColCount", String::convert(sp.col_count));
				add_data_node(pn, "RefSd", format_scalar(sp.ref_sd));
				add_array_node(pn, sp.diagonal() ? "Diagonal" : "S", sp.S);
			}
		}
		// The criterion at the optimum (GAMs): compare() tests ML scores.
		if (std::isfinite(m.smoothing_score))
			add_data_node(mn, "SmoothingScore", format_scalar(m.smoothing_score));

		// Fixed-effects design matrix. Saving X lets the reload path reach
		// residual diagnostics through the same Eigen X·β + offset pipeline
		// as a freshly-fit model — important for Bayesian fits where m.beta
		// is the posterior mean (not the MAP β baked into m.fitted), so
		// reconstructing η_fixed via link(fitted) − Z·u_BLUP would silently
		// use the MAP β and produce slightly different residuals.
		if (!m.X.empty() && m.X.ndim() == 2)
			add_array_node(mn, "X", m.X);

		add_data_node(mn, "LogLik", format_scalar(m.loglik));
		add_data_node(mn, "AIC", format_scalar(m.aic));
		add_data_node(mn, "BIC", format_scalar(m.bic));
		add_data_node(mn, "Deviance", format_scalar(m.deviance));
		add_data_node(mn, "ResidualDeviance", format_scalar(m.residual_deviance));
		add_data_node(mn, "NullDeviance", format_scalar(m.null_deviance));
		add_data_node(mn, "DfNull", String::convert(m.df_null));
		add_data_node(mn, "LogMarginal", format_scalar(m.log_marginal));
		if (!std::isnan(m.log_marginal_se)) add_data_node(mn, "LogMarginalSE", format_scalar(m.log_marginal_se));
		if (m.integration_points > 0)
		{
			// Bayesian fits: the integration over the hyperparameters.
			add_data_node(mn, "IntegrationPoints", String::convert(m.integration_points));
			add_data_node(mn, "IntegrationESS", format_scalar(m.integration_ess));
		}
		add_data_node(mn, "WAIC", format_scalar(m.waic));
		add_data_node(mn, "PWAIC", format_scalar(m.p_waic));
		add_data_node(mn, "LPPD", format_scalar(m.lppd));
		add_data_node(mn, "SEWAIC", format_scalar(m.se_waic));
		if (!m.elpd_i.empty())
			add_array_node(mn, "ElpdI", m.elpd_i);
		if (!m.p_waic_i.empty())
			add_array_node(mn, "PWaicI", m.p_waic_i);
		add_data_node(mn, "LOOIC", format_scalar(m.loo_ic));
		add_data_node(mn, "PLOO", format_scalar(m.p_loo));
		add_data_node(mn, "SELOO", format_scalar(m.se_loo));
		if (!std::isnan(m.mcse_loo)) add_data_node(mn, "MCSELOO", format_scalar(m.mcse_loo));
		if (!m.elpd_loo_i.empty())
			add_array_node(mn, "ElpdLooI", m.elpd_loo_i);
		if (!m.pareto_k.empty())
		{
			add_array_node(mn, "ParetoK", m.pareto_k);
			add_data_node(mn, "ParetoKThreshold", format_scalar(m.pareto_k_threshold));
		}
		if (!m.loo_flagged.empty())
			add_array_node(mn, "LooFlagged", m.loo_flagged);
		add_data_node(mn, "RSE", format_scalar(m.rse));
		add_data_node(mn, "DfResidual", String::convert(m.df_residual));
		add_data_node(mn, "R2", format_scalar(m.r2));
		add_data_node(mn, "AdjR2", format_scalar(m.adj_r2));
		add_data_node(mn, "R2Marginal", format_scalar(m.r2_marginal));
		add_data_node(mn, "R2Conditional", format_scalar(m.r2_conditional));
		add_data_node(mn, "Theta", format_scalar(m.theta));
		add_data_node(mn, "Phi", format_scalar(m.phi));
		add_data_node(mn, "StudentSigma", format_scalar(m.sigma));
		add_data_node(mn, "StudentNu", format_scalar(m.nu));
		add_data_node(mn, "Niter", String::convert(intptr_t(m.niter)));
		add_data_node(mn, "Converged", m.converged ? "true" : "false");
		// The warnings of the fit (one per line), so that the summary, the report and the exported scripts still show
		// them when the analysis is reopened. A file written before they were saved has none.
		if (!m.fit_warning.empty())
			add_data_node(mn, "FitWarning", m.fit_warning);
		if (!m.optimizer.empty())
			add_data_node(mn, "Optimizer", m.optimizer);
		// Frequentist estimation method (REML for GAMs and LMMs; GCV for GAMs
		// whose smoothing parameters were selected by GCV or UBRE; ML for GAMs
		// whose smoothing parameters were selected by ML), so that a
		// reloaded model refits the way it was fitted. A GAM saved without it
		// (by a version whose default was GCV/UBRE) reads as GCV.
		if (m.method == stats::Method::REML)
			add_data_node(mn, "FitMethod", "REML");
		else if (m.method == stats::Method::GCV)
			add_data_node(mn, "FitMethod", "GCV");
		else if (m.smoothing_by_ml())
			add_data_node(mn, "FitMethod", "ML");
		// The likelihood by quadrature (frequentist non-Gaussian mixed models): the
		// number of nodes, so that the model is described and refitted as it was
		// fitted. Absent: the Laplace approximation, as in the files of earlier
		// versions. The result of the check against a finer rule, which a fit by
		// the Laplace approximation has as well.
		if (m.quadrature > 1) add_data_node(mn, "Quadrature", String::convert(intptr_t(m.quadrature)));
		if (std::isfinite(m.quadrature_error)) add_data_node(mn, "QuadratureError", format_scalar(m.quadrature_error));
		if (std::isfinite(m.quadrature_shift)) add_data_node(mn, "QuadratureShift", format_scalar(m.quadrature_shift));

		// AR(1) residuals (Gaussian GAMs): ρ, how it was chosen, the series
		// specification (for refit and Export to R) and the series starts
		// (for the normalized residuals, recomputed on load).
		if (m.has_ar())
		{
			auto ar_node = mn.append_child("AR1");
			add_data_node(ar_node, "Rho", format_scalar(m.ar.rho));
			add_data_node(ar_node, "Estimated", m.ar.estimate ? "true" : "false");
			if (!m.ar.start.empty()) add_data_node(ar_node, "StartColumn", m.ar.start);
			if (!m.ar.series.empty()) add_data_node(ar_node, "SeriesColumn", m.ar.series);
			if (!m.ar.time.empty()) add_data_node(ar_node, "TimeColumn", m.ar.time);
			if (m.ar.table_series) add_data_node(ar_node, "TableSeries", "true");
			add_data_node(ar_node, "Starts", intptrs_to_string(m.ar_starts));
			if (m.ar_series_values > 0) add_data_node(ar_node, "SeriesValues", std::to_string(m.ar_series_values));
		}

		if (!m.response_unit.unit.empty())
			add_data_node(mn, "ResponseUnit", m.response_unit.unit);
		if (m.response_unit.transformed())
		{
			add_data_node(mn, "ResponseOriginSource", m.response_unit.source);
			add_data_node(mn, "ResponseOriginExpression", m.response_unit.expression);
			add_data_node(mn, "ResponseOriginUnit", m.response_unit.source_unit);
		}
		if (!m.response_levels.empty()) {
			add_string_list(mn, "ResponseLevels", m.response_levels);
		}

		// Random effects
		if (m.has_random_effects())
		{
			auto re_node = mn.append_child("RandomEffects");

			for (intptr_t g = 0; g < m.random_effects.size(); g++)
			{
				auto &re = m.random_effects[g];
				auto gn = re_node.append_child("Group");
				add_data_node(gn, "Name", re.group_name);
				add_string_list(gn, "TermNames", re.term_names);
				add_string_list(gn, "LevelNames", re.level_names);
				add_data_node(gn, "Nlevels", String::convert(re.nlevels));
				add_data_node(gn, "Nterms", String::convert(re.nterms));
				add_data_node(gn, "Variance", doubles_to_string(re.variance));
				add_data_node(gn, "CovChol", doubles_to_string(re.cov_chol));
				add_data_node(gn, "ConditionalModes", doubles_to_string(re.conditional_modes));

				// Z design info needed by the scaled residuals (hat values of
				// the random effects, unconditional simulation). Saving these makes the residuals the same
				// after a save and a reload. For a model of an older file
				// without these fields the residuals are refused and the user
				// is asked to refit (scaled_residuals.cpp).
				if (!re.Z_design.empty())
					add_array_node(gn, "ZDesign", re.Z_design);
				if (!re.indices.empty())
					add_data_node(gn, "Indices", intptr_vector_to_string(re.indices));
			}
		}

		// Smooth terms
		if (m.has_smooth_terms())
		{
			auto sm_node = mn.append_child("SmoothTerms");

			for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			{
				auto &sm = m.smooth_terms[i];
				auto sn = sm_node.append_child("Smooth");
				add_data_node(sn, "Variable", sm.variable);
				if (!sm.by.empty())
					add_data_node(sn, "By", sm.by);
				// Difference smooths: the reference level of the by-factor.
				if (sm.is_difference())
					add_data_node(sn, "DifferenceFrom", sm.difference_from);
				// Spline smooth with a numeric by-variable s(x, by=z).
				if (sm.by_numeric)
					add_data_node(sn, "ByNumeric", String("true"));
				// Random smooth s(x, g, bs=fs): the grouping factor g.
				if (!sm.factor.empty())
					add_data_node(sn, "Factor", sm.factor);
				add_data_node(sn, "Basis", sm.basis);
				add_data_node(sn, "K", String::convert(sm.k));
				if (sm.free_dim >= 0)
					add_data_node(sn, "FreeDim", String::convert(sm.free_dim));
				add_data_node(sn, "Edf", format_scalar(sm.edf));
				add_data_node(sn, "RefDf", format_scalar(sm.ref_df));
				add_data_node(sn, "FStat", format_scalar(sm.F_stat));
				add_data_node(sn, "PValue", format_scalar(sm.p_value));
				add_data_node(sn, "ColStart", String::convert(sm.col_start));
				add_data_node(sn, "ColCount", String::convert(sm.col_count));

				// Persisted basis state for predict() at new x-values.
				// Emitted only when non-empty: omitted for empty basis_data
				// (e.g. models built directly without going through fit()).
				auto &bd = sm.basis_data;
				if (!bd.type.empty())
				{
					add_data_node(sn, "BasisType", bd.type);
					// The covariate (the term's label "x:level" of a by-factor
					// slice is Variable), so that the label is split at the
					// right place on reload.
					if (!bd.variable.empty() && bd.variable != sm.variable)
						add_data_node(sn, "BasisVariable", bd.variable);
					add_data_node(sn, "BasisKEff", String::convert(bd.k_eff));
					add_data_node(sn, "BasisPenaltyRank", String::convert(bd.penalty_rank));
					add_data_node(sn, "BasisNullDim", String::convert(bd.null_dim));
					if (bd.knots.size() > 0)
						add_data_node(sn, "BasisKnots", doubles_to_string(bd.knots));
					if (bd.F_deriv2.size() > 0)
						add_data_node(sn, "BasisFDeriv2", doubles_to_string(bd.F_deriv2));
					if (bd.Z_absorb.size() > 0)
						add_array_node(sn, "BasisZAbsorb", bd.Z_absorb);
					if (bd.levels.size() > 0)
						add_string_list(sn, "BasisLevels", bd.levels);
					if (std::isfinite(bd.mean))
						add_data_node(sn, "BasisMean", String::format("%.17g", bd.mean));
					if (std::isfinite(bd.by_mean))
						add_data_node(sn, "BasisByMean", String::format("%.17g", bd.by_mean));
					// Random smooth on the thin plate basis (m = 1): the base,
					// the order and the shift of x (its knots are BasisKnots,
					// its matrix W BasisZAbsorb, (n_knots + m) × k).
					if (bd.is_thin_plate())
					{
						add_data_node(sn, "BasisFsBase", bd.fs_base);
						add_data_node(sn, "BasisOrder", String::convert(bd.p_order));
						add_data_node(sn, "BasisShift", String::format("%.17g", bd.shift));
					}
					// Random smooth: the diagonal of its scaled penalties (three
					// on the cubic basis, two on the thin plate one).
					if (!bd.penalty_diag.empty())
					{
						Array<double> pd;
						for (double v : bd.penalty_diag) pd.append(v);
						add_data_node(sn, "BasisPenaltyDiag", doubles_to_string(pd));
					}
					// te(), ti(): the cr basis of each margin, in order, with
					// its own centring constraint for ti() (k × (k − 1)).
					for (auto &mg : bd.margins)
					{
						auto mn_node = sn.append_child("BasisMargin");
						add_data_node(mn_node, "Variable", mg.variable);
						add_data_node(mn_node, "K", String::convert(mg.k));
						add_data_node(mn_node, "Knots", doubles_to_string(mg.knots));
						add_data_node(mn_node, "FDeriv2", doubles_to_string(mg.F_deriv2));
						if (mg.Z_absorb.size() > 0)
							add_data_node(mn_node, "ZAbsorb", doubles_to_string(mg.Z_absorb));
						if (std::isfinite(mg.mean))
							add_data_node(mn_node, "Mean", String::format("%.17g", mg.mean));
					}
				}
			}
		}

		// Variance-covariance matrix, P × P (nfixed × nfixed without smooth terms)
		if (m.has_vcov())
		{
			add_array_node(mn, "Vcov", m.vcov);
		}

		// Degrees of freedom of the coefficient tests, and Satterthwaite's
		// information for the df of any contrast (Gaussian mixed models).
		if (!m.coef_df.empty())
			add_data_node(mn, "CoefDf", doubles_to_string(m.coef_df));
		if (m.has_satterthwaite())
		{
			add_data_node(mn, "SattVarpar", doubles_to_string(m.satt_varpar));
			add_data_node(mn, "SattJacobian", doubles_to_string(m.satt_jacobian));
		}
		else if (m.has_gam_satterthwaite())
		{
			// Gaussian GAMs fitted by REML with a random term (see
			// Model::satt_gam_pen). SattGamPen may be empty (every smoothing
			// parameter on a bound): it is written all the same.
			add_data_node(mn, "SattVarpar", doubles_to_string(m.satt_varpar));
			add_data_node(mn, "SattGamPen", doubles_to_string(m.satt_gam_pen));
			add_data_node(mn, "SattGamRoots", doubles_to_string(m.satt_gam_roots));
		}

		// Column means of design matrix (for EMMs after reload)
		if (m.has_col_means())
		{
			add_data_node(mn, "ColMeans", doubles_to_string(m.col_means));
		}

		// Variable metadata for post-hoc analysis, and of the variables of
		// random slopes that are not in the fixed part (conditional
		// prediction, audit A7-F11)
		auto write_variables = [&](const char *node_name, const Array<stats::Model::VariableInfo> &infos)
		{
			if (infos.empty()) return;
			auto vi_node = mn.append_child(node_name);

			for (intptr_t i = 0; i < infos.size(); i++)
			{
				auto &vi = infos[i];
				auto vn = vi_node.append_child("Var");
				add_data_node(vn, "Name", vi.name);
				add_data_node(vn, "Numeric", vi.numeric ? "true" : "false");
				if (!vi.unit.unit.empty()) add_data_node(vn, "Unit", vi.unit.unit);
				if (vi.numeric && std::isfinite(vi.mean)) add_data_node(vn, "Mean", String::format("%.17g", vi.mean));
				if (vi.unit.transformed())
				{
					add_data_node(vn, "OriginSource", vi.unit.source);
					add_data_node(vn, "OriginExpression", vi.unit.expression);
					add_data_node(vn, "OriginUnit", vi.unit.source_unit);
				}
				if (!vi.numeric && !vi.levels.empty()) {
					add_string_list(vn, "Levels", vi.levels);
				}
				if (vi.sum_contrasts) add_data_node(vn, "Contrasts", "sum");   // treatment contrasts otherwise
			}
		};
		write_variables("VariableInfo", m.variable_info);
		write_variables("RandomVariableInfo", m.random_variable_info);

		// Estimation method and Bayesian posterior
		if (m.is_bayesian())
		{
			add_data_node(mn, "Estimation", "Bayesian");
			add_data_node(mn, "PosteriorMean", doubles_to_string(m.posterior_mean));
			if (!m.posterior_mode.empty())
				add_data_node(mn, "PosteriorMode", doubles_to_string(m.posterior_mode));
			if (!m.posterior_median.empty())
				add_data_node(mn, "PosteriorMedian", doubles_to_string(m.posterior_median));
			add_data_node(mn, "PosteriorSd", doubles_to_string(m.posterior_sd));
			add_data_node(mn, "CiLower", doubles_to_string(m.ci_lower));
			add_data_node(mn, "CiUpper", doubles_to_string(m.ci_upper));
			add_data_node(mn, "Pd", doubles_to_string(m.pd));

			// The posterior form the coefficient table summarises, for the post
			// hoc functions and predict() (audit A7-F9).
			if (m.posterior.recorded())
			{
				auto pf_node = mn.append_child("Posterior");
				auto &pf = m.posterior;
				add_data_node(pf_node, "Kind", pf.kind);
				if (pf.is_mixture() || pf.has_reference())
				{
					add_data_node(pf_node, "Components", String::convert(pf.ncomp));
					add_data_node(pf_node, "Dim", String::convert(pf.dim));
					add_data_node(pf_node, "Rescaled", pf.rescaled ? "true" : "false");
					add_data_node(pf_node, "Weights", doubles_to_string(pf.weight));
					add_array_node(pf_node, "Means", pf.mean);
					// The grouping factor and the level of every coefficient (none in models without random
					// smooths), which say which covariances are there; then the covariances.
					const auto &levels = pf.cov.levels();
					if (std::any_of(levels.factor.begin(), levels.factor.end(), [](intptr_t f) { return f >= 0; }))
					{
						add_data_node(pf_node, "CoefficientFactors", intptr_vector_to_string(levels.factor));
						add_data_node(pf_node, "CoefficientLevels", intptr_vector_to_string(levels.level));
					}
					add_data_node(pf_node, "Covariances", doubles_to_base64(pf.cov.values()));
					auto cov_node = pf_node.child("Covariances");
					cov_node.append_attribute("layout").set_value(COVARIANCE_LAYOUT);
					cov_node.append_attribute("encoding").set_value(COVARIANCE_ENCODING);
					// The draws that give its shape to the posterior of a non-Gaussian GAM, or of a binomial or
					// Poisson model without smooths or random effects.
					if (!pf.draws.empty())
					{
						auto dn = pf_node.append_child("Draws");
						dn.append_attribute("count").set_value(std::to_string((long long) pf.draws.count).c_str());
						dn.append_attribute("encoding").set_value(DRAW_ENCODING);
						add_data_node(dn, "Weights", floats_to_base64(pf.draws.weight));
						add_data_node(dn, "MixtureWeights", floats_to_base64(pf.draws.base_weight));
						add_data_node(dn, "Values", floats_to_base64(pf.draws.z));
					}
					// For the posterior predictive check.
					if (!pf.hyper_weight.empty()) add_data_node(pf_node, "HyperWeights", doubles_to_string(pf.hyper_weight));
					if (!pf.disp.empty())         add_data_node(pf_node, "Dispersion", doubles_to_string(pf.disp));
					if (!pf.re_chol.empty())      add_data_node(pf_node, "RandomChol", doubles_to_string(pf.re_chol));
					if (!pf.log_lambda.empty())   add_data_node(pf_node, "LogLambda", doubles_to_string(pf.log_lambda));
				}
			}

			if (!m.hyper_names.empty())
			{
				add_string_list(mn, "HyperNames", m.hyper_names);
				add_data_node(mn, "HyperPosteriorMean", doubles_to_string(m.hyper_posterior_mean));
				add_data_node(mn, "HyperPosteriorSd", doubles_to_string(m.hyper_posterior_sd));
				add_data_node(mn, "HyperCiLower", doubles_to_string(m.hyper_ci_lower));
				add_data_node(mn, "HyperCiUpper", doubles_to_string(m.hyper_ci_upper));
			}

			// Prior specification (the auto-scaled values actually used)
			{
				auto pr_node = mn.append_child("Priors");
				auto &pr = m.priors;

				auto fe_node = pr_node.append_child("FixedEffects");
				add_data_node(fe_node, "Mean", format_scalar(pr.fixed_effects.mean));
				add_data_node(fe_node, "Sd", format_scalar(pr.fixed_effects.sd));
				add_data_node(fe_node, "Auto", pr.fixed_auto ? "true" : "false");

				auto vc_node = pr_node.append_child("VarianceComponents");
				add_data_node(vc_node, "Type", stats::variance_prior_type_name(pr.variance_components.type));
				add_data_node(vc_node, "Param1", format_scalar(pr.variance_components.param1));
				add_data_node(vc_node, "Param2", format_scalar(pr.variance_components.param2));
				add_data_node(vc_node, "Auto", pr.variance_auto ? "true" : "false");

				auto res_node = pr_node.append_child("Residual");
				add_data_node(res_node, "Type", stats::variance_prior_type_name(pr.residual.type));
				add_data_node(res_node, "Param1", format_scalar(pr.residual.param1));
				add_data_node(res_node, "Param2", format_scalar(pr.residual.param2));
				add_data_node(res_node, "Auto", pr.residual_auto ? "true" : "false");

				// LKJ prior on random-effect correlation matrix (scalar).
				// η = 1 is the default (uniform over correlation matrices).
				add_data_node(pr_node, "LkjEta", format_scalar(pr.lkj_eta));
				add_data_node(pr_node, "LkjAuto", pr.lkj_auto ? "true" : "false");

				// Dispersion priors (audit A5a-F13): θ, φ, ν.
				auto nb_node = pr_node.append_child("NegbinTheta");
				add_data_node(nb_node, "Shape", format_scalar(pr.negbin_theta.shape));
				add_data_node(nb_node, "Rate", format_scalar(pr.negbin_theta.rate));
				auto phi_node = pr_node.append_child("BetaPhi");
				add_data_node(phi_node, "Shape", format_scalar(pr.beta_phi.shape));
				add_data_node(phi_node, "Rate", format_scalar(pr.beta_phi.rate));
				auto nu_node = pr_node.append_child("StudentNu");
				if (std::holds_alternative<stats::GammaPrior>(pr.student_nu))
				{
					const auto &g = std::get<stats::GammaPrior>(pr.student_nu);
					add_data_node(nu_node, "Type", "gamma");
					add_data_node(nu_node, "A", format_scalar(g.shape));
					add_data_node(nu_node, "B", format_scalar(g.rate));
				}
				else
				{
					const auto &u = std::get<stats::UniformPrior>(pr.student_nu);
					add_data_node(nu_node, "Type", "uniform");
					add_data_node(nu_node, "A", format_scalar(u.lower));
					add_data_node(nu_node, "B", format_scalar(u.upper));
				}

				// The priors set by name.
				auto add_normal = [&](xml_node parent, const char *tag, const String &name, const stats::NormalPrior &np) {
					auto node = parent.append_child(tag);
					add_data_node(node, "Name", name);
					add_data_node(node, "Mean", format_scalar(np.mean));
					add_data_node(node, "Sd", format_scalar(np.sd));
				};
				for (auto &[name, np] : pr.coefficient_priors) add_normal(pr_node, "CoefficientPrior", name, np);

				// The priors the fit used (the automatic ones depend on the
				// design), so that the summary shows them after reopening.
				if (pr.resolved)
				{
					auto rs_node = pr_node.append_child("Resolved");
					add_data_node(rs_node, "Scale", format_scalar(pr.default_scale));
					add_data_node(rs_node, "InterceptAtMeans", pr.intercept_at_means ? "true" : "false");
					add_data_node(rs_node, "HasRandomEffects", pr.has_random_effects ? "true" : "false");
					add_data_node(rs_node, "HasSmooths", pr.has_smooths ? "true" : "false");
					add_data_node(rs_node, "HasCorrelations", pr.has_correlations ? "true" : "false");
					add_string_list(rs_node, "CoefficientNames", pr.coefficient_names);
					for (auto &[name, np] : pr.auto_coefficient_priors) add_normal(rs_node, "AutoPrior", name, np);
					for (auto &[name, v] : pr.column_means)
					{
						auto node = rs_node.append_child("ColumnMean");
						add_data_node(node, "Name", name);
						add_data_node(node, "Value", format_scalar(v));
					}
					for (auto &[name, terms] : pr.centred_terms)
					{
						for (auto &[other, w] : terms)
						{
							auto node = rs_node.append_child("CentredTerm");
							add_data_node(node, "Name", name);
							add_data_node(node, "Other", other);
							add_data_node(node, "Weight", format_scalar(w));
						}
					}
					for (size_t g = 0; g < pr.random_centring.size(); g++)
					{
						auto node = rs_node.append_child("RandomCentring");
						add_data_node(node, "Values", doubles_to_string(pr.random_centring[g]));
					}
					for (auto &[name, vp] : pr.variance_term_priors)
					{
						auto node = rs_node.append_child("VarianceTerm");
						add_data_node(node, "Name", name);
						add_data_node(node, "Type", stats::variance_prior_type_name(vp.type));
						add_data_node(node, "Param1", format_scalar(vp.param1));
						add_data_node(node, "Param2", format_scalar(vp.param2));
					}
				}
			}
		}
	}

	write_xml(doc, m_path);
	m_modified = false;
}


// =====================================================================
// XML Read
// =====================================================================

void Analysis::load()
{
	xml_document doc;
	xml_node root;
	using str = std::string_view;

	try {
		root = read_xml(doc, m_path);
	}
	catch (...) {
		throw error("Cannot open analysis file \"%\"", m_path);
	}

	if (root.name() != str("Phonometrica")) {
		throw error("Invalid XML root in %", m_path);
	}

	auto attr = root.attribute("class");
	if (!attr || str(attr.as_string()) != str("Analysis")) {
		throw error("Expected an Analysis file, got %", attr.as_string());
	}

	m_models.clear();
	m_coding = {};
	m_level_orders.clear();
	m_file_version = String(root.attribute("version").as_string(""));

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Source"))
		{
			m_source_path = node.text().get();
			Project::interpolate(m_source_path, Project::get()->directory());
		}
		else if (node.name() == str("ReferenceLevels"))
		{
			for (auto entry = node.first_child(); entry; entry = entry.next_sibling())
			{
				if (entry.name() != str("Ref")) continue;
				auto var_attr = entry.attribute("variable");
				auto lvl_attr = entry.attribute("level");
				if (var_attr && lvl_attr) {
					m_coding.reference_levels[String(var_attr.as_string())] = String(lvl_attr.as_string());
				}
			}
		}
		else if (node.name() == str("Contrasts"))
		{
			for (auto entry = node.first_child(); entry; entry = entry.next_sibling())
			{
				if (entry.name() != str("Factor")) continue;
				if (str(entry.attribute("coding").as_string()) == str("sum"))
					m_coding.sum_contrasts[String(entry.attribute("variable").as_string())] = true;
			}
		}
		else if (node.name() == str("LevelOrders"))
		{
			for (auto entry : node.children("Variable"))
			{
				Array<String> levels;
				for (auto level : entry.children("Level"))
					levels.append(String(level.attribute("value").as_string()));
				if (!levels.empty())
					m_level_orders[String(entry.attribute("name").as_string())] = std::move(levels);
			}
		}
		else if (node.name() == str("Models"))
		{
			for (auto mn = node.first_child(); mn; mn = mn.next_sibling())
			{
				if (mn.name() != str("Model")) continue;

				stats::Model m;
				bool fit_method_read = false;

				for (auto field = mn.first_child(); field; field = field.next_sibling())
				{
					auto name = str(field.name());
					auto text = field.text().get();

					if (name == "Formula")      m.formula = text;
					else if (name == "Label")    m.label = text;
					else if (name == "Family")   m.family = text;
					else if (name == "Link")     m.link = text;
					else if (name == "Nobs")     m.nobs = String(text).to_int();
					else if (name == "Nfixed")   m.nfixed = String(text).to_int();
					else if (name == "CoefNames") m.coef_names = read_string_list(field);
					else if (name == "Beta")     m.beta = parse_doubles(text);
					else if (name == "Se")       m.se = parse_doubles(text);
					else if (name == "Stat")     m.stat = parse_doubles(text);
					else if (name == "P")        m.p = parse_doubles(text);
					else if (name == "Fitted")   m.fitted = read_array_values(field);
					else if (name == "Residuals") m.residuals = read_array_values(field);
					else if (name == "Y")        m.y = read_array_values(field);
					else if (name == "SourceRows") m.source_rows = parse_intptrs(text);
					else if (name == "SourceRowCount") m.source_row_count = std::max<intptr_t>(0, String(text).to_int());
					else if (name == "Offset")   m.offset = read_array_values(field);
					else if (name == "OffsetMean") m.offset_mean = parse_double_safe(text);
					else if (name == "SmoothLogLambda") m.smooth_log_lambda = parse_doubles(text);
					else if (name == "SmoothingScore") m.smoothing_score = parse_double_safe(text);
					else if (name == "SmoothPenalties")
					{
						for (auto pn = field.first_child(); pn; pn = pn.next_sibling())
						{
							if (pn.name() != str("Penalty")) continue;
							stats::Model::SmoothPenalty sp;
							for (auto pf = pn.first_child(); pf; pf = pf.next_sibling())
							{
								auto pfn = str(pf.name());
								if (pfn == "ColStart") sp.col_start = String(pf.text().get()).to_int();
								else if (pfn == "ColCount") sp.col_count = String(pf.text().get()).to_int();
								else if (pfn == "RefSd") sp.ref_sd = parse_double_safe(pf.text().get());
								else if (pfn == "Diagonal") sp.S = read_array_values(pf);
								else if (pfn == "S")
								{
									std::vector<double> values;
									intptr_t nr, nc;
									if (read_array_node(pf, values, nr, nc) && nr > 0 && nc > 0
									    && nr * nc == (intptr_t) values.size())
									{
										sp.S = Array<double>(nr, nc, 0.0);
										std::copy(values.begin(), values.end(), sp.S.data());
									}
								}
							}
							m.smooth_penalties.push_back(std::move(sp));
						}
					}
					else if (name == "X")
					{
						std::vector<double> values;
						intptr_t nr, nc;
						if (read_array_node(field, values, nr, nc) && nr > 0 && nc > 0
						    && (intptr_t) values.size() == nr * nc)
						{
							m.X = Array<double>(nr, nc);
							std::copy(values.begin(), values.end(), m.X.data());
						}
					}
					else if (name == "LogLik")   m.loglik = parse_double_safe(text);
					else if (name == "AIC")      m.aic = parse_double_safe(text);
					else if (name == "BIC")      m.bic = parse_double_safe(text);
					else if (name == "Deviance") m.deviance = parse_double_safe(text);
					else if (name == "ResidualDeviance") m.residual_deviance = parse_double_safe(text);
					else if (name == "NullDeviance") m.null_deviance = parse_double_safe(text);
					else if (name == "DfNull")   m.df_null = String(text).to_int();
					else if (name == "LogMarginal") m.log_marginal = parse_double_safe(text);
					else if (name == "LogMarginalSE") m.log_marginal_se = parse_double_safe(text);
					else if (name == "IntegrationPoints") m.integration_points = std::max<intptr_t>(0, String(text).to_int());
					else if (name == "IntegrationESS") m.integration_ess = parse_double_safe(text);
					else if (name == "WAIC")     m.waic = parse_double_safe(text);
					else if (name == "PWAIC")    m.p_waic = parse_double_safe(text);
					else if (name == "LPPD")     m.lppd = parse_double_safe(text);
					else if (name == "SEWAIC")   m.se_waic = parse_double_safe(text);
					else if (name == "ElpdI")    m.elpd_i = read_array_values(field);
					else if (name == "PWaicI")   m.p_waic_i = read_array_values(field);
					else if (name == "LOOIC")    m.loo_ic = parse_double_safe(text);
					else if (name == "PLOO")     m.p_loo = parse_double_safe(text);
					else if (name == "SELOO")    m.se_loo = parse_double_safe(text);
					else if (name == "MCSELOO")  m.mcse_loo = parse_double_safe(text);
					else if (name == "ElpdLooI") m.elpd_loo_i = read_array_values(field);
					else if (name == "ParetoK")  m.pareto_k = read_array_values(field);
					else if (name == "ParetoKThreshold") m.pareto_k_threshold = parse_double_safe(text);
					else if (name == "LooFlagged") m.loo_flagged = read_array_values(field);
					else if (name == "RSE")      m.rse = parse_double_safe(text);
					else if (name == "DfResidual") m.df_residual = String(text).to_int();
					else if (name == "R2")       m.r2 = parse_double_safe(text);
					else if (name == "AdjR2")    m.adj_r2 = parse_double_safe(text);
					else if (name == "R2Marginal")     m.r2_marginal = parse_double_safe(text);
					else if (name == "R2Conditional")   m.r2_conditional = parse_double_safe(text);
					else if (name == "Theta")    m.theta = parse_double_safe(text);
					else if (name == "Phi")      m.phi = parse_double_safe(text);
					else if (name == "StudentSigma") m.sigma = parse_double_safe(text);
					else if (name == "StudentNu")    m.nu = parse_double_safe(text);
					else if (name == "Niter")    m.niter = (int)String(text).to_int();
					else if (name == "Converged") m.converged = (str(text) == str("true"));
					else if (name == "FitWarning") m.fit_warning = String(text);
					else if (name == "Optimizer") m.optimizer = String(text);
					else if (name == "FitMethod")
					{
						fit_method_read = true;
						if (str(text) == str("REML")) m.method = stats::Method::REML;
						else if (str(text) == str("GCV")) m.method = stats::Method::GCV;
						else if (str(text) == str("ML")) m.method = stats::Method::ML;
					}
					else if (name == "AR1")
					{
						for (auto af = field.first_child(); af; af = af.next_sibling())
						{
							auto afn = str(af.name());
							auto aft = af.text().get();
							if (afn == "Rho")               m.ar.rho = parse_double_safe(aft);
							else if (afn == "Estimated")    m.ar.estimate = (str(aft) == str("true"));
							else if (afn == "StartColumn")  m.ar.start = aft;
							else if (afn == "SeriesColumn") m.ar.series = aft;
							else if (afn == "TimeColumn")   m.ar.time = aft;
							else if (afn == "TableSeries")  m.ar.table_series = (str(aft) == str("true"));
							else if (afn == "Starts")       m.ar_starts = parse_intptrs(aft);
							else if (afn == "SeriesValues") m.ar_series_values = (intptr_t) parse_double_safe(aft);
						}
					}
					else if (name == "ResponseLevels") m.response_levels = read_string_list(field);
					else if (name == "ResponseUnit") m.response_unit.unit = text;
					else if (name == "ResponseOriginSource") m.response_unit.source = text;
					else if (name == "ResponseOriginExpression") m.response_unit.expression = text;
					else if (name == "ResponseOriginUnit") m.response_unit.source_unit = text;

					// The chain is split in two: MSVC counts each "else if" as a nested block and
					// stops with C1061 (blocks nested too deeply) past 128 levels. The field names
					// are all different and nothing follows the chains, so this is the same as one chain.
					if (name == "RandomEffects")
					{
						for (auto gn = field.first_child(); gn; gn = gn.next_sibling())
						{
							if (gn.name() != str("Group")) continue;

							stats::RandomEffectGroup re;

							for (auto gf = gn.first_child(); gf; gf = gf.next_sibling())
							{
								auto gfn = str(gf.name());
								auto gft = gf.text().get();

								if (gfn == "Name")               re.group_name = gft;
								else if (gfn == "TermNames")      re.term_names = read_string_list(gf);
								else if (gfn == "LevelNames")     re.level_names = read_string_list(gf);
								else if (gfn == "Nlevels")         re.nlevels = String(gft).to_int();
								else if (gfn == "Nterms")          re.nterms  = String(gft).to_int();
								else if (gfn == "Variance")        re.variance = parse_doubles(gft);
								else if (gfn == "CovChol")         re.cov_chol = parse_doubles(gft);
								else if (gfn == "ConditionalModes") re.conditional_modes = parse_doubles(gft);
								else if (gfn == "ZDesign")
								{
									intptr_t nr, nc;
									read_array_node(gf, re.Z_design, nr, nc);
								}
								else if (gfn == "Indices")         re.indices  = parse_intptr_vector(gft);
							}

							// Defensive: derive `nterms` and `nlevels` from the
							// canonical name lists if the corresponding integer
							// elements are missing from the file (older saves) or
							// returned nonsensical values. The struct defaults
							// (nterms = 1, nlevels = 0) would silently give the
							// wrong layout for any random-slope model. term_names
							// and level_names are the canonical sources — they're
							// always written and their lengths determine the
							// per-level BLUP block size and group cardinality
							// respectively.
							if (re.nterms <= 0
							    || re.nterms != re.term_names.size())
							{
								re.nterms = re.term_names.size();
							}
							if (re.nlevels <= 0
							    || re.nlevels != re.level_names.size())
							{
								re.nlevels = re.level_names.size();
							}

							m.random_effects.append(std::move(re));
						}
					}
					else if (name == "SmoothTerms")
					{
						for (auto sn = field.first_child(); sn; sn = sn.next_sibling())
						{
							if (sn.name() != str("Smooth")) continue;

							stats::Model::SmoothResult sm;

							// Buffers for basis fields. We can't reshape until
							// k and k_eff have been read from the same XML node,
							// and the order in which children appear is not
							// guaranteed by pugixml.
							Array<double> flat_knots;
							Array<double> flat_fderiv2;
							Array<double> flat_zabsorb;
							Array<String> bd_levels;
							std::vector<stats::SmoothBasis> bd_margins;
							String bd_type, bd_variable;
							double bd_mean = std::numeric_limits<double>::quiet_NaN();
							double bd_by_mean = std::numeric_limits<double>::quiet_NaN();
							Array<double> bd_penalty_diag;
							String bd_fs_base;
							intptr_t bd_order = 0;
							double bd_shift = 0.0;
							intptr_t bd_k_eff = 0;
							intptr_t bd_penalty_rank = 0;
							intptr_t bd_null_dim = 0;
							bool have_basis_data = false;

							for (auto sf = sn.first_child(); sf; sf = sf.next_sibling())
							{
								auto sfn = str(sf.name());
								auto sft = sf.text().get();

								if (sfn == "Variable")       sm.variable = sft;
								else if (sfn == "By")        sm.by = sft;
								else if (sfn == "DifferenceFrom") sm.difference_from = sft;
								else if (sfn == "ByNumeric") sm.by_numeric = String(sft) == "true";
								else if (sfn == "Factor")    sm.factor = sft;
								else if (sfn == "Basis")     sm.basis = sft;
								else if (sfn == "K")         sm.k = String(sft).to_int();
								else if (sfn == "FreeDim")   sm.free_dim = std::max<intptr_t>(0, String(sft).to_int());
								else if (sfn == "Edf")       sm.edf = parse_double_safe(sft);
								else if (sfn == "RefDf")     sm.ref_df = parse_double_safe(sft);
								else if (sfn == "FStat")     sm.F_stat = parse_double_safe(sft);
								else if (sfn == "PValue")    sm.p_value = parse_double_safe(sft);
								else if (sfn == "ColStart")  sm.col_start = String(sft).to_int();
								else if (sfn == "ColCount")  sm.col_count = String(sft).to_int();
								else if (sfn == "BasisType")        { bd_type = sft; have_basis_data = true; }
								else if (sfn == "BasisVariable")    bd_variable = sft;
								else if (sfn == "BasisKEff")        bd_k_eff = String(sft).to_int();
								else if (sfn == "BasisPenaltyRank") bd_penalty_rank = String(sft).to_int();
								else if (sfn == "BasisNullDim")     bd_null_dim = String(sft).to_int();
								else if (sfn == "BasisKnots")       flat_knots = parse_doubles(sft);
								else if (sfn == "BasisFDeriv2")     flat_fderiv2 = parse_doubles(sft);
								else if (sfn == "BasisZAbsorb")     flat_zabsorb = read_array_values(sf);
								else if (sfn == "BasisLevels")      bd_levels = read_string_list(sf);
								else if (sfn == "BasisMean")        bd_mean = parse_double_safe(sft);
								else if (sfn == "BasisByMean")      bd_by_mean = parse_double_safe(sft);
								else if (sfn == "BasisPenaltyDiag") bd_penalty_diag = parse_doubles(sft);
								else if (sfn == "BasisFsBase")      bd_fs_base = sft;
								else if (sfn == "BasisOrder")       bd_order = String(sft).to_int();
								else if (sfn == "BasisShift")       bd_shift = parse_double_safe(sft);
								else if (sfn == "BasisMargin")
								{
									// One margin of a te() or ti() term: a cr basis,
									// centred for ti() (ZAbsorb, k × (k − 1)).
									stats::SmoothBasis mg;
									mg.type = "cr";
									Array<double> knots, fderiv2, zabsorb;
									for (auto mf = sf.first_child(); mf; mf = mf.next_sibling())
									{
										auto mfn = str(mf.name());
										auto mft = mf.text().get();
										if (mfn == "Variable")     mg.variable = mft;
										else if (mfn == "K")       mg.k = String(mft).to_int();
										else if (mfn == "Knots")   knots = parse_doubles(mft);
										else if (mfn == "FDeriv2") fderiv2 = parse_doubles(mft);
										else if (mfn == "ZAbsorb") zabsorb = parse_doubles(mft);
										else if (mfn == "Mean")    mg.mean = parse_double_safe(mft);
									}
									mg.k_eff = mg.k;
									if (mg.k > 1 && zabsorb.size() == mg.k * (mg.k - 1))
									{
										mg.k_eff = mg.k - 1;
										mg.Z_absorb = Array<double>(mg.k, mg.k_eff, 0.0);
										for (intptr_t kk = 0; kk < zabsorb.size(); kk++)
											mg.Z_absorb.data()[kk] = zabsorb[kk];
									}
									if (mg.k > 0 && knots.size() == mg.k && fderiv2.size() == mg.k * mg.k)
									{
										mg.knots = knots;
										mg.F_deriv2 = Array<double>(mg.k, mg.k, 0.0);
										for (intptr_t kk = 0; kk < fderiv2.size(); kk++)
											mg.F_deriv2.data()[kk] = fderiv2[kk];
									}
									bd_margins.push_back(std::move(mg));
								}
							}

							// Reconstruct basis_data if a BasisType was present.
							// Older save files predate this and yield an empty
							// basis_data; predict() will treat that as a refit
							// signal rather than crashing.
							if (have_basis_data)
							{
								auto &bd = sm.basis_data;
								bd.type = bd_type;
								bd.variable = bd_variable.empty() ? sm.variable : bd_variable;
								bd.k = sm.k;
								bd.k_eff = bd_k_eff;
								bd.penalty_rank = bd_penalty_rank;
								bd.null_dim = bd_null_dim;

								// knots: 1D length k; a thin plate random smooth: its
								// knots (n_knots ≥ k) and W, (n_knots + m) × k.
								const bool tp_fs = bd_type == "fs" && bd_fs_base == "tp";
								if (tp_fs)
								{
									bd.fs_base = bd_fs_base;
									bd.p_order = bd_order;
									bd.shift = bd_shift;
									const intptr_t nu = flat_knots.size();
									if (nu >= sm.k && sm.k > 0 && bd_order > 0 &&
									    flat_zabsorb.size() == (nu + bd_order) * sm.k)
									{
										bd.knots = flat_knots;
										bd.Z_absorb = Array<double>(nu + bd_order, sm.k, 0.0);
										for (intptr_t kk = 0; kk < flat_zabsorb.size(); kk++)
											bd.Z_absorb.data()[kk] = flat_zabsorb[kk];
									}
								}
								else if (flat_knots.size() == sm.k)
									bd.knots = flat_knots;
								// A random smooth without BasisFsBase is on the cubic basis
								// (models saved before the thin plate version existed too).
								if (bd_type == "fs" && !tp_fs) bd.fs_base = "cr";

								// F_deriv2: k × k
								if (sm.k > 0 && flat_fderiv2.size() == sm.k * sm.k)
								{
									bd.F_deriv2 = Array<double>(sm.k, sm.k, 0.0);
									for (intptr_t kk = 0; kk < flat_fderiv2.size(); kk++)
										bd.F_deriv2.data()[kk] = flat_fderiv2[kk];
								}

								// Z_absorb: k × k_eff; for a random smooth (bs=fs),
								// its reparameterisation P, k × k.
								if (tp_fs)
									;   // read above
								else if (bd_type == "fs" && sm.k > 0 && flat_zabsorb.size() == sm.k * sm.k)
								{
									bd.Z_absorb = Array<double>(sm.k, sm.k, 0.0);
									for (intptr_t kk = 0; kk < flat_zabsorb.size(); kk++)
										bd.Z_absorb.data()[kk] = flat_zabsorb[kk];
								}
								else if (sm.k > 0 && bd_k_eff > 0
								    && flat_zabsorb.size() == sm.k * bd_k_eff)
								{
									bd.Z_absorb = Array<double>(sm.k, bd_k_eff, 0.0);
									for (intptr_t kk = 0; kk < flat_zabsorb.size(); kk++)
										bd.Z_absorb.data()[kk] = flat_zabsorb[kk];
								}

								// Levels: re and fs bases only.
								bd.levels = bd_levels;
								bd.mean = bd_mean;
								bd.by_mean = bd_by_mean;
								for (intptr_t kk = 0; kk < bd_penalty_diag.size(); kk++)
									bd.penalty_diag.push_back(bd_penalty_diag[kk]);

								// Margins: te() and ti() only (sm.k is then Π k_i,
								// the row count of a te()'s Z_absorb; a ti() has
								// none).
								bd.margins = std::move(bd_margins);
							}
							if (sm.is_tensor())
								sm.n_penalties = std::max<intptr_t>(1, (intptr_t) sm.basis_data.margins.size());
							// A random smooth: the wiggliness and one ridge per
							// null-space direction (two on the cubic basis, one on
							// the thin plate basis with m = 1).
							if (sm.is_factor_smooth())
								sm.n_penalties = sm.basis_data.fs_penalty_count();

							m.smooth_terms.append(std::move(sm));
						}
					}
					else if (name == "Vcov")
					{
						std::vector<double> flat;
						intptr_t nr, nc;
						read_array_node(field, flat, nr, nc);
						// Reconstruct as a square 2D array: nfixed × nfixed, or
						// for a model with smooth terms, whose nfixed counts the
						// parametric coefficients only, P × P over all of them
						// (it was dropped on reload before, so that marginal
						// means and predict() of a reloaded GAM had no
						// covariance).
						const intptr_t size = (intptr_t) flat.size();
						intptr_t dim = 0;
						if (m.nfixed > 0 && size == m.nfixed * m.nfixed) dim = m.nfixed;
						else
						{
							intptr_t r = (intptr_t) std::llround(std::sqrt((double) size));
							if (r > m.nfixed && r * r == size) dim = r;
						}
						if (dim > 0)
						{
							m.vcov = Array<double>(dim, dim, 0.0);
							std::copy(flat.begin(), flat.end(), m.vcov.data());
						}
					}
					else if (name == "CoefDf")
					{
						auto flat = parse_doubles(text);
						// nfixed entries, or for a model with smooth terms one per
						// coefficient (NaN for the basis coefficients), whose
						// nfixed counts the parametric ones only: those were
						// dropped on reload, and the marginal means of a reloaded
						// Gaussian GAM used the normal quantile instead of n − edf.
						if (m.nfixed > 0 && flat.size() >= m.nfixed) m.coef_df = flat;
					}
					else if (name == "SattVarpar")
					{
						auto flat = parse_doubles(text);
						intptr_t k = (intptr_t) std::llround(std::sqrt((double) flat.size()));
						if (k > 0 && k * k == flat.size())
						{
							m.satt_varpar = Array<double>(k, k, 0.0);
							for (intptr_t i = 0; i < flat.size(); i++) m.satt_varpar.data()[i] = flat[i];
						}
					}
					else if (name == "SattGamPen")
					{
						auto flat = parse_doubles(text);
						if (flat.size() % 4 == 0) m.satt_gam_pen = flat;
					}
					else if (name == "SattGamRoots")
					{
						m.satt_gam_roots = parse_doubles(text);
					}
					else if (name == "SattJacobian")
					{
						auto flat = parse_doubles(text);
						const intptr_t pp = m.nfixed * m.nfixed;
						if (pp > 0 && flat.size() > 0 && flat.size() % pp == 0)
						{
							m.satt_jacobian = Array<double>(pp, flat.size() / pp, 0.0);
							for (intptr_t i = 0; i < flat.size(); i++) m.satt_jacobian.data()[i] = flat[i];
						}
					}
					else if (name == "ColMeans")
					{
						auto flat = parse_doubles(text);
						if (m.nfixed > 0 && flat.size() == m.nfixed)
						{
							m.col_means = Array<double>(m.nfixed, 0.0);
							for (intptr_t k = 0; k < flat.size(); k++) {
								m.col_means[k] = flat[k];
							}
						}
					}
					else if (name == "VariableInfo" || name == "RandomVariableInfo")
					{
						auto &infos = (name == "VariableInfo") ? m.variable_info : m.random_variable_info;
						for (auto vn = field.first_child(); vn; vn = vn.next_sibling())
						{
							if (vn.name() != str("Var")) continue;

							stats::Model::VariableInfo vi;

							for (auto vf = vn.first_child(); vf; vf = vf.next_sibling())
							{
								auto vfn = str(vf.name());
								auto vft = vf.text().get();

								if (vfn == "Name")         vi.name = vft;
								else if (vfn == "Numeric")  vi.numeric = (str(vft) == str("true"));
								else if (vfn == "Levels")   vi.levels = read_string_list(vf);
								else if (vfn == "Contrasts") vi.sum_contrasts = (str(vft) == str("sum"));
								else if (vfn == "Unit")     vi.unit.unit = vft;
								else if (vfn == "Mean")
								{
									bool ok = false;
									double v = String(vft).to_float(&ok);
									if (ok) vi.mean = v;
								}
								else if (vfn == "OriginSource") vi.unit.source = vft;
								else if (vfn == "OriginExpression") vi.unit.expression = vft;
								else if (vfn == "OriginUnit") vi.unit.source_unit = vft;
							}

							infos.append(std::move(vi));
						}
					}
					else if (name == "Estimation")
					{
						if (str(text) == str("Bayesian"))
							m.estimation = stats::Estimation::Bayesian;
					}
					else if (name == "PosteriorMean")   m.posterior_mean = parse_doubles(text);
					else if (name == "PosteriorMode")   m.posterior_mode = parse_doubles(text);
					else if (name == "PosteriorMedian") m.posterior_median = parse_doubles(text);
					else if (name == "PosteriorSd")     m.posterior_sd = parse_doubles(text);
					else if (name == "CiLower")         m.ci_lower = parse_doubles(text);
					else if (name == "CiUpper")         m.ci_upper = parse_doubles(text);
					else if (name == "Pd")              m.pd = parse_doubles(text);
					else if (name == "Posterior")
					{
						stats::PosteriorForm pf;
						stats::ComponentCovariances::Levels levels;
						std::vector<double> covariances;
						for (auto pn = field.first_child(); pn; pn = pn.next_sibling())
						{
							auto pfn = str(pn.name());
							auto pft = pn.text().get();
							if (pfn == "Kind")             pf.kind = pft;
							else if (pfn == "Components")  pf.ncomp = String(pft).to_int();
							else if (pfn == "Dim")         pf.dim = String(pft).to_int();
							else if (pfn == "Rescaled")    pf.rescaled = (str(pft) == str("true"));
							else if (pfn == "Weights")     pf.weight = parse_doubles_vector(pft);
							else if (pfn == "Means")
							{
								intptr_t nr, nc;
								read_array_node(pn, pf.mean, nr, nc);
							}
							else if (pfn == "CoefficientFactors") levels.factor = parse_intptr_vector(pft);
							else if (pfn == "CoefficientLevels")  levels.level = parse_intptr_vector(pft);
							else if (pfn == "Covariances")
							{
								// Another layout (an earlier version, or a later one) is not read.
								if (str(pn.attribute("layout").as_string()) == str(COVARIANCE_LAYOUT)
								    && str(pn.attribute("encoding").as_string()) == str(COVARIANCE_ENCODING))
									base64_to_doubles(pft, covariances);
							}
							else if (pfn == "Draws" && str(pn.attribute("encoding").as_string()) == str(DRAW_ENCODING))
							{
								pf.draws.count = String(pn.attribute("count").as_string()).to_int();
								base64_to_floats(pn.child("Weights").text().get(), pf.draws.weight);
								base64_to_floats(pn.child("MixtureWeights").text().get(), pf.draws.base_weight);
								base64_to_floats(pn.child("Values").text().get(), pf.draws.z);
							}
							else if (pfn == "HyperWeights") pf.hyper_weight = parse_doubles_vector(pft);
							else if (pfn == "Dispersion")  pf.disp = parse_doubles_vector(pft);
							else if (pfn == "RandomChol")  pf.re_chol = parse_doubles_vector(pft);
							else if (pfn == "LogLambda")   pf.log_lambda = parse_doubles_vector(pft);
						}
						// A mixture whose arrays do not have their sizes, or whose
						// covariances are in another layout, is not used (the post
						// hoc functions then say they approximate).
						if (pf.kind == "mixture" || pf.ncomp > 0)
						{
							const bool no_levels = levels.factor.empty() && levels.level.empty();
							bool ok = pf.ncomp > 0 && pf.dim > 0 && (intptr_t) pf.weight.size() == pf.ncomp
							          && (intptr_t) pf.mean.size() == pf.ncomp * pf.dim
							          && (no_levels || ((intptr_t) levels.factor.size() == pf.dim && (intptr_t) levels.level.size() == pf.dim));
							if (ok)
							{
								pf.cov = no_levels ? stats::ComponentCovariances(pf.dim) : stats::ComponentCovariances(std::move(levels));
								ok = (intptr_t) covariances.size() == pf.ncomp * pf.cov.entries() && pf.cov.set_values(std::move(covariances));
							}
							const bool gaussian = pf.kind == "gaussian";
							if (!ok && !gaussian) pf = stats::PosteriorForm();
							// Draws whose arrays do not have their sizes are not used: the
							// mixture remains, or N(beta, vcov), as in a file saved without draws.
							if (!pf.draws.consistent(pf.dim)) pf.draws = stats::ShapeDraws();
							if (gaussian && (!ok || !pf.has_reference())) pf.drop_reference();
						}
						m.posterior = std::move(pf);
					}
					else if (name == "Quadrature")      m.quadrature = (intptr_t) String(text).to_int();
					else if (name == "QuadratureError") m.quadrature_error = parse_double_safe(text);
					else if (name == "QuadratureShift") m.quadrature_shift = parse_double_safe(text);
					else if (name == "HyperNames")      m.hyper_names = read_string_list(field);
					else if (name == "HyperPosteriorMean") m.hyper_posterior_mean = parse_doubles(text);
					else if (name == "HyperPosteriorSd")   m.hyper_posterior_sd = parse_doubles(text);
					else if (name == "HyperCiLower")       m.hyper_ci_lower = parse_doubles(text);
					else if (name == "HyperCiUpper")       m.hyper_ci_upper = parse_doubles(text);
					else if (name == "Priors")
					{
						auto parse_var_type = [](const char *t) -> stats::VariancePriorType {
							std::string_view s(t);
							if (s == "Half-Cauchy") return stats::VariancePriorType::HalfCauchy;
							if (s == "Half-Normal") return stats::VariancePriorType::HalfNormal;
							return stats::VariancePriorType::PC;
						};
						// <Name>, <Mean>, <Sd> (a prior set by name, or an automatic one).
						auto read_normal = [&](xml_node node) {
							std::pair<String, stats::NormalPrior> out;
							for (auto f = node.first_child(); f; f = f.next_sibling())
							{
								auto fn = str(f.name());
								auto ft = f.text().get();
								if (fn == "Name")      out.first = String(ft);
								else if (fn == "Mean") out.second.mean = parse_double_safe(ft);
								else if (fn == "Sd")   out.second.sd = parse_double_safe(ft);
							}
							return out;
						};

						for (auto pr_child = field.first_child(); pr_child; pr_child = pr_child.next_sibling())
						{
							auto pr_name = str(pr_child.name());

							if (pr_name == "FixedEffects")
							{
								for (auto fe = pr_child.first_child(); fe; fe = fe.next_sibling())
								{
									auto fen = str(fe.name());
									auto fet = fe.text().get();
									if (fen == "Mean")       m.priors.fixed_effects.mean = parse_double_safe(fet);
									else if (fen == "Sd")    m.priors.fixed_effects.sd = parse_double_safe(fet);
									else if (fen == "Auto")  m.priors.fixed_auto = (str(fet) == str("true"));
								}
							}
							else if (pr_name == "VarianceComponents")
							{
								for (auto vc = pr_child.first_child(); vc; vc = vc.next_sibling())
								{
									auto vcn = str(vc.name());
									auto vct = vc.text().get();
									if (vcn == "Type")       m.priors.variance_components.type = parse_var_type(vct);
									else if (vcn == "Param1") m.priors.variance_components.param1 = parse_double_safe(vct);
									else if (vcn == "Param2") m.priors.variance_components.param2 = parse_double_safe(vct);
									else if (vcn == "Auto")   m.priors.variance_auto = (str(vct) == str("true"));
								}
							}
							else if (pr_name == "Residual")
							{
								for (auto rs = pr_child.first_child(); rs; rs = rs.next_sibling())
								{
									auto rsn = str(rs.name());
									auto rst = rs.text().get();
									if (rsn == "Type")       m.priors.residual.type = parse_var_type(rst);
									else if (rsn == "Param1") m.priors.residual.param1 = parse_double_safe(rst);
									else if (rsn == "Param2") m.priors.residual.param2 = parse_double_safe(rst);
									else if (rsn == "Auto")   m.priors.residual_auto = (str(rst) == str("true"));
								}
							}
							else if (pr_name == "LkjEta")
							{
								m.priors.lkj_eta = parse_double_safe(pr_child.text().get());
							}
							else if (pr_name == "LkjAuto")
							{
								m.priors.lkj_auto = (str(pr_child.text().get()) == str("true"));
							}
							else if (pr_name == "NegbinTheta" || pr_name == "BetaPhi")
							{
								auto &g = (pr_name == "NegbinTheta") ? m.priors.negbin_theta : m.priors.beta_phi;
								for (auto c = pr_child.first_child(); c; c = c.next_sibling())
								{
									auto cn = str(c.name());
									if (cn == "Shape")     g.shape = parse_double_safe(c.text().get());
									else if (cn == "Rate") g.rate = parse_double_safe(c.text().get());
								}
							}
							else if (pr_name == "StudentNu")
							{
								std::string type = "gamma";
								double a = 2.0, b = 0.1;
								for (auto c = pr_child.first_child(); c; c = c.next_sibling())
								{
									auto cn = str(c.name());
									if (cn == "Type")   type = c.text().get();
									else if (cn == "A") a = parse_double_safe(c.text().get());
									else if (cn == "B") b = parse_double_safe(c.text().get());
								}
								if (type == "uniform") m.priors.student_nu = stats::UniformPrior{a, b};
								else m.priors.student_nu = stats::GammaPrior{a, b};
							}
							else if (pr_name == "CoefficientPrior")
							{
								auto np = read_normal(pr_child);
								m.priors.coefficient_priors[np.first] = np.second;
							}
							else if (pr_name == "Resolved")
							{
								auto &pr = m.priors;
								pr.resolved = true;
								for (auto c = pr_child.first_child(); c; c = c.next_sibling())
								{
									auto cn = str(c.name());
									auto ct = c.text().get();
									if (cn == "Scale")                 pr.default_scale = parse_double_safe(ct);
									else if (cn == "InterceptAtMeans") pr.intercept_at_means = (str(ct) == str("true"));
									else if (cn == "HasRandomEffects") pr.has_random_effects = (str(ct) == str("true"));
									else if (cn == "HasSmooths")       pr.has_smooths = (str(ct) == str("true"));
									else if (cn == "HasCorrelations")  pr.has_correlations = (str(ct) == str("true"));
									else if (cn == "CoefficientNames") pr.coefficient_names = read_string_list(c);
									else if (cn == "AutoPrior")
									{
										auto np = read_normal(c);
										pr.auto_coefficient_priors[np.first] = np.second;
									}
									else if (cn == "ColumnMean")
									{
										String name;
										double v = 0.0;
										for (auto f = c.first_child(); f; f = f.next_sibling())
										{
											if (str(f.name()) == "Name") name = String(f.text().get());
											else if (str(f.name()) == "Value") v = parse_double_safe(f.text().get());
										}
										pr.column_means[name] = v;
									}
									else if (cn == "RandomCentring")
									{
										std::vector<double> v;
										for (auto f = c.first_child(); f; f = f.next_sibling())
											if (str(f.name()) == "Values") v = parse_doubles_vector(f.text().get());
										pr.random_centring.push_back(std::move(v));
									}
									else if (cn == "CentredTerm")
									{
										String name, other;
										double w = 0.0;
										for (auto f = c.first_child(); f; f = f.next_sibling())
										{
											auto fn = str(f.name());
											if (fn == "Name")        name = String(f.text().get());
											else if (fn == "Other")  other = String(f.text().get());
											else if (fn == "Weight") w = parse_double_safe(f.text().get());
										}
										pr.centred_terms[name].emplace_back(other, w);
									}
									else if (cn == "VarianceTerm")
									{
										String name;
										stats::VariancePrior vp;
										for (auto f = c.first_child(); f; f = f.next_sibling())
										{
											auto fn = str(f.name());
											auto ft = f.text().get();
											if (fn == "Name")        name = String(ft);
											else if (fn == "Type")   vp.type = parse_var_type(ft);
											else if (fn == "Param1") vp.param1 = parse_double_safe(ft);
											else if (fn == "Param2") vp.param2 = parse_double_safe(ft);
										}
										pr.variance_term_priors.emplace_back(name, vp);
									}
								}
							}
						}
					}
				}

				// Normalized residuals are not stored: rebuild them from the
				// residuals, ρ and the series starts.
				m.compute_ar_residuals();
				// The posterior medians were not saved before fix batch 23:
				// computed from the posterior of the model, as by the fit.
				if (m.is_bayesian() && m.posterior_median.empty() && m.nfixed > 0 && m.nfixed <= m.beta.size()
				    && m.vcov.ndim() == 2 && m.vcov.nrow() >= m.nfixed)
				{
					m.posterior_median = Array<double>(m.nfixed, 0.0);
					std::vector<double> l((size_t) m.nfixed, 0.0);
					for (intptr_t j = 0; j < m.nfixed; j++)
					{
						l[(size_t) j] = 1.0;
						m.posterior_median[j] = stats::posterior_distribution(m, l.data(), m.nfixed).quantile(0.5);
						l[(size_t) j] = 0.0;
					}
				}
				// PSIS-LOO computed by a version that fitted the Pareto
				// distribution to the logarithms of the weights (audit A6-F2; no
				// threshold was saved then): its k says nothing about
				// reliability, so that neither it nor the LOO-IC is kept. The
				// model has to be fitted again to have them.
				if (!m.pareto_k.empty() && !std::isfinite(m.pareto_k_threshold))
				{
					m.pareto_k = Array<double>();
					m.elpd_loo_i = Array<double>();
					m.loo_ic = m.p_loo = m.se_loo = m.mcse_loo = std::nan("");
				}
				// A frequentist GAM saved without its method was fitted by GCV/UBRE,
				// the default of the versions that did not save it.
				if (!fit_method_read && m.has_smooth_terms() && !m.is_bayesian())
					m.method = stats::Method::GCV;
				// Random smooths: a formula saved before the meaning of its
				// spelling changed (the default version of s(x, g, bs=fs), or
				// m=1 before the thin plate version) is spelled as the version
				// the model was fitted with, so that Refit, Copy as script and
				// Export to R give that model.
				if (m.has_smooth_terms())
				{
					try
					{
						auto f = stats::Formula::parse(m.formula);
						if (stats::spell_random_smooths_as_fitted(f, m)) m.formula = f.to_string();
					}
					catch (...) {}
				}
				m_models.push_back(std::move(m));
			}
		}
	}

	// Try to resolve the source
	resolve_source();

	// Reconstruct random-effects design info (Z_design, indices) for any
	// model that lacks it — typically because it was loaded from a save file
	// written before these fields were serialised. Reconstruction needs the
	// source data, the formula, and SourceRows; if any of those are missing
	// or malformed, the affected fields stay empty and residual diagnostics
	// will report unavailability when the user asks for them.
	if (m_source)
	{
		for (auto &m : m_models)
		{
			if (m.random_effects.empty()) continue;
			if (m.source_rows.empty()) continue;

			// Skip the model if every group already has its design info.
			bool any_missing = false;
			for (intptr_t g = 0; g < m.random_effects.size(); g++) {
				const auto &re = m.random_effects[g];
				if (re.indices.empty() || re.Z_design.empty()) {
					any_missing = true;
					break;
				}
			}
			if (!any_missing) continue;

			try
			{
				auto formula = stats::Formula::parse(m.formula);

				// SourceRows is std::vector<intptr_t> already — exactly what
				// build_re_design_info expects.
				const std::vector<intptr_t> &rows = m.source_rows;

				// The coding of the fit, which the analysis may have changed since.
				const auto coding = stats::fitted_coding(m, m_coding);

				for (intptr_t rt_idx = 0; rt_idx < formula.random.size(); rt_idx++)
				{
					const auto &rt = formula.random[rt_idx];

					// Match this random term to an RE group by name; rebuild
					// only the groups whose design info is missing.
					for (intptr_t g = 0; g < m.random_effects.size(); g++)
					{
						auto &re = m.random_effects[g];
						if (re.group_name != rt.group) continue;
						if (!re.indices.empty() && !re.Z_design.empty()) break;

						auto gi = stats::build_re_design_info(*m_source, rt, rows, coding);
						re.indices = std::move(gi.indices);
						re.Z_design = std::move(gi.Z_design);
						re.nterms = gi.nterms;
						break;
					}
				}
			}
			catch (...)
			{
				// Reconstruction failed — formula won't parse, columns
				// missing, level names changed in the source, etc. Leave
				// fields empty; the residual-diagnostic code will report
				// unavailability when (and only when) the user asks for it.
			}
		}
	}

	m_modified = false;
}

} // namespace phonometrica
