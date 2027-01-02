// Phonometrica — implementation of data_table.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <cmath>
#include <cstring>
#include <numeric>
#include <phon/file.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/utils/text.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/xlsx.hpp>
#include <phon/runtime.hpp>
#include <phon/regex.hpp>
#include <phon/application/bindings.hpp>
#include <phon/application/constants.hpp>
#include <phon/engine/vm/interpreter.hpp> // stringify()
#include <phon/index_conversion.hpp>
#include <phon/application/project.hpp>
#include <phon/statistics/model_comparison.hpp>
#include <phon/statistics/mixed_model.hpp>
#include <phon/application/column_formula.hpp>
#include <phon/application/praat.hpp>
#include <boost/math/distributions/students_t.hpp>
#include <phon/statistics/column_metrics.hpp>
#include <phon/application/conc/column_import.hpp>
#include <phon/application/vowel_normalizer.hpp>
#include <phon/application/semitone_columns.hpp>
#include <phon/application/data_table.hpp>
#include <phon/application/model_functions.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/utils/file_system.hpp>
#include <cstdio>
#include <phon/statistics/fitting.hpp>
#include <phon/statistics/export_r.hpp>
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/collinearity.hpp>
#include <phon/statistics/posthoc_text.hpp>
#include <phon/statistics/predict.hpp>
#include <phon/statistics/text_table.hpp>
#include <phon/statistics/scaled_residuals.hpp>
#include <phon/statistics/statistics.hpp>

namespace phonometrica {


DataTable::DataTable(Directory *parent, String path) :
		Document(parent, std::move(path))
{

}

void write_origin_inputs(xml_node node, const ColumnOrigin &origin)
{
	for (intptr_t k = 0; k < origin.more_sources.size(); k++)
	{
		auto input = node.append_child("Input");
		input.append_attribute("column").set_value(origin.more_sources[k].data());
		if (k < origin.more_units.size() && !origin.more_units[k].empty())
			input.append_attribute("unit").set_value(origin.more_units[k].data());
	}
}

void read_origin_inputs(xml_node node, ColumnOrigin &origin)
{
	origin.more_sources.clear();
	origin.more_units.clear();
	for (auto input = node.child("Input"); input; input = input.next_sibling("Input"))
	{
		origin.more_sources.append(String(input.attribute("column").value()));
		origin.more_units.append(String(input.attribute("unit").value()));
	}
}

void DataTable::from_xml(xml_node root, const String &project_dir)
{
	static const std::string_view path_tag("Path");
	static const std::string_view metadata_tag("Metadata");

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == path_tag)
		{
			String path(node.text().get());
			Project::interpolate(path, project_dir);
			m_path = std::move(path);
		}
		else if (node.name() == metadata_tag)
		{
			metadata_from_xml(node);
		}
	}
}

void DataTable::save_metadata()
{
	// Metadata is now embedded in the project file for all file types.
	if (uses_external_metadata()) {
		Document::save_metadata();
	}
}

bool DataTable::uses_external_metadata() const
{
	// TODO: native datasets won't use external metadata
	return is<Dataset>();
}

bool DataTable::needs_metadata_node() const
{
	// Emit a <Metadata> node if there are filter rules or if the base class needs one.
	return !m_filter_rules.empty() || Document::needs_metadata_node();
}

void DataTable::metadata_to_xml(xml_node meta_node)
{
	// Write standard metadata (description, properties).
	Document::metadata_to_xml(meta_node);

	// Write filter rules.
	if (m_filter_rules.empty()) return;

	auto filter_node = meta_node.append_child("FilterRules");
	auto enabled_attr = filter_node.append_attribute("enabled");
	enabled_attr.set_value(m_filter_enabled ? "true" : "false");
	auto logic_attr = filter_node.append_attribute("logic");
	logic_attr.set_value((m_filter_logic == "or") ? "or" : "and");

	for (intptr_t i = 0; i < m_filter_rules.size(); i++)
	{
		auto &rule = m_filter_rules[i];
		auto rule_node = filter_node.append_child("Rule");
		rule_node.append_attribute("column").set_value(rule.column.data());
		rule_node.append_attribute("op").set_value(rule.op.data());

		if (rule.op == "in")
		{
			for (intptr_t k = 0; k < rule.set_values.size(); k++) {
				add_data_node(rule_node, "Value", rule.set_values[k]);
			}
		}
		else
		{
			rule_node.append_attribute("value").set_value(rule.value.data());
		}
	}
}

void DataTable::metadata_from_xml(xml_node meta_node)
{
	// Read standard metadata (description, properties).
	Document::metadata_from_xml(meta_node);

	// Read filter rules. Clear first so that repeated calls (preload, from_xml,
	// load) replace rather than accumulate.
	m_filter_rules.clear();

	static const std::string_view filter_rules_tag("FilterRules");
	static const std::string_view rule_tag("Rule");
	static const std::string_view value_tag("Value");

	for (auto node = meta_node.first_child(); node; node = node.next_sibling())
	{
		if (node.name() != filter_rules_tag) continue;

		auto enabled_attr = node.attribute("enabled");
		m_filter_enabled = !enabled_attr || std::string_view(enabled_attr.value()) != "false";

		auto logic_attr = node.attribute("logic");
		if (logic_attr && std::string_view(logic_attr.value()) == "or") {
			m_filter_logic = String("or");
		}
		else {
			m_filter_logic = String("and");  // default for older files
		}

		for (auto rule_node = node.first_child(); rule_node; rule_node = rule_node.next_sibling())
		{
			if (rule_node.name() != rule_tag) continue;

			FilterRuleData rule;
			rule.column = rule_node.attribute("column").value();
			rule.op = rule_node.attribute("op").value();

			if (rule.op == "in")
			{
				for (auto val_node = rule_node.first_child(); val_node; val_node = val_node.next_sibling())
				{
					if (val_node.name() == value_tag) {
						rule.set_values.append(String(val_node.text().get()));
					}
				}
			}
			else
			{
				auto val_attr = rule_node.attribute("value");
				if (val_attr) {
					rule.value = val_attr.value();
				}
			}

			m_filter_rules.append(std::move(rule));
		}
	}

	// Defensive deduplication: legacy data (from earlier versions, or any
	// future path that produces duplicates) can leave m_filter_rules with
	// repeated entries — typically the same rule N times. Drop exact dupes
	// while preserving first-occurrence order. O(n²) but n is tiny in practice.
	if (m_filter_rules.size() > 1)
	{
		Array<FilterRuleData> deduped;
		for (intptr_t i = 0; i < m_filter_rules.size(); i++)
		{
			auto &candidate = m_filter_rules[i];
			bool seen = false;
			for (intptr_t j = 0; j < deduped.size(); j++)
			{
				auto &existing = deduped[j];
				if (existing.column == candidate.column &&
				    existing.op == candidate.op &&
				    existing.value == candidate.value &&
				    existing.set_values == candidate.set_values)
				{
					seen = true;
					break;
				}
			}
			if (!seen) deduped.append(candidate);
		}
		if (deduped.size() != m_filter_rules.size())
			m_filter_rules = std::move(deduped);
	}
}

void DataTable::set_filter_rules(Array<FilterRuleData> rules, bool enabled, const String &logic)
{
	m_filter_rules = std::move(rules);
	m_filter_enabled = enabled;
	m_filter_logic = (logic == "or") ? String("or") : String("and");
	// Intentionally no modified flag: filter rules are view metadata, not data
	// changes. They live exclusively in the project file — see
	// Concordance::write/preload, which bypass filter-rule serialization in the
	// .phon-conc file. They are silently persisted when the project is saved.
}

void DataTable::clear_filter_rules()
{
	m_filter_rules.clear();
	m_filter_enabled = true;
	m_filter_logic = String("and");
}


String DataTable::header_with_unit(intptr_t j) const
{
	String header = get_header(j);
	String unit = get_unit(j);
	// Default names that already end with their unit ("Duration (ms)", "Intensity(dB)", "F1 [ERB]") are left as
	// they are.
	std::string h(header.data(), (size_t) header.size()), u(unit.data(), (size_t) unit.size());
	auto ends_with = [&](const std::string &tail) { return h.size() >= tail.size() && h.compare(h.size() - tail.size(), tail.size(), tail) == 0; };
	if (!unit.empty() && !ends_with("(" + u + ")") && !ends_with("[" + u + "]"))
	{
		header.append(" [");
		header.append(unit);
		header.append("]");
	}
	return header;
}

std::pair<String, String> DataTable::split_unit(const String &header)
{
	std::string h(header.data(), (size_t) header.size());
	auto trim = [](std::string s) {
		auto first = s.find_first_not_of(" \t");
		if (first == std::string::npos) return std::string();
		auto last = s.find_last_not_of(" \t");
		return s.substr(first, last - first + 1);
	};

	// "F1 [Hz]": a bracket at the end, after a space, with no other bracket inside.
	std::string t = trim(h);
	if (!t.empty() && t.back() == ']')
	{
		auto open = t.rfind(" [");
		if (open != std::string::npos)
		{
			std::string name = trim(t.substr(0, open));
			std::string unit = trim(t.substr(open + 2, t.size() - open - 3));
			if (!name.empty() && !unit.empty() && unit.find_first_of("[]") == std::string::npos)
				return {String(name.c_str()), String(unit.c_str())};
		}
	}

	// "F1::Hz"
	auto sep = t.rfind("::");
	if (sep != std::string::npos && sep > 0)
	{
		std::string name = trim(t.substr(0, sep));
		std::string unit = trim(t.substr(sep + 2));
		if (!name.empty() && !unit.empty())
			return {String(name.c_str()), String(unit.c_str())};
	}

	return {header, String()};
}

String DataTable::exact_number(double value)
{
	// Beyond 2^63, a whole number does not fit in an integer.
	if (value == std::floor(value) && std::abs(value) < 9.2e18)
		return String::convert(intptr_t(value));
	return String(praat::format_number(value));
}

void DataTable::to_csv(const String &path, const String &sep, bool units)
{
	AtomicFile atomic(path);
	File &file = atomic.file();
	auto nrow = this->row_count();
	auto ncol = this->column_count();

	for (intptr_t j = 0; j < ncol; j++)
	{
		file.write(utils::csv_field(units ? header_with_unit(j) : get_header(j), sep.view(), ncol == 1));
		if (j == ncol - 1) file.write('\n');
		else file.write(sep);
	}

	for (intptr_t i = 0; i < nrow; i++)
	{
		for (intptr_t j = 0; j < ncol; j++)
		{
			file.write(utils::csv_field(csv_cell(i, j), sep.view(), ncol == 1));
			if (j == ncol - 1) file.write('\n');
			else file.write(sep);
		}
	}

	atomic.commit();
}

bool DataTable::is_xlsx_file(const String &path)
{
	return filesystem::ext(path, true) == ".xlsx";
}

void DataTable::write_xlsx_cell(intptr_t i, intptr_t j, utils::XlsxRowWriter &row) const
{
	row.text(csv_cell(i, j).view());
}

String DataTable::default_sheet_name() const
{
	std::string text;
	{
		String name = label();
		for (const char *extension : { ".csv", ".tsv", ".txt", ".xlsx", PHON_EXT_CONCORDANCE })
			if (name.ends_with(extension)) { name.remove_last(extension); break; }
		text.assign(name.data(), size_t(name.size()));
	}

	// The characters that Excel refuses are replaced, and the name is cut at a whole character.
	std::string name;
	intptr_t length = 0;
	for (size_t i = 0; i < text.size(); )
	{
		auto c = static_cast<unsigned char>(text[i]);
		size_t size = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
		length += size == 4 ? 2 : 1;
		if (length > utils::XLSX_MAX_SHEET_NAME) break;
		if (c < 0x20 || c == 0x7F || std::strchr("[]:*?/\\", c)) name += '_';
		else name.append(text, i, size);
		i += size;
	}
	auto first = name.find_first_not_of(" '");
	if (first == std::string::npos) return String("Data");
	name = name.substr(first, name.find_last_not_of(" '") - first + 1);

	String result(name.data(), intptr_t(name.size()));
	try {
		utils::check_xlsx_sheet_name(result);
	}
	catch (std::exception &) {
		return String("Data");
	}
	return result;
}

void DataTable::to_xlsx(const String &path, const String &sheet, bool units) const
{
	const auto ncol = column_count();
	std::vector<String> header;
	for (intptr_t j = 0; j < ncol; j++)
		header.push_back(units ? header_with_unit(j) : get_header(j));

	utils::write_xlsx(path, sheet.empty() ? default_sheet_name() : sheet, header, row_count(), [&](intptr_t i, utils::XlsxRowWriter &row) {
		for (intptr_t j = 0; j < ncol; j++) write_xlsx_cell(i, j, row);
	});
}


// =====================================================================
// find_column: locate a column by header name (case-sensitive).
// =====================================================================

bool DataTable::has_column_named(const String &name, intptr_t except_col) const
{
	for (intptr_t j = 0; j < column_count(); j++)
	{
		if (j != except_col && get_header(j) == name) {
			return true;
		}
	}
	return false;
}

void DataTable::check_new_column_names(const Array<String> &names, const char *context) const
{
	for (intptr_t i = 0; i < names.size(); i++)
	{
		auto &name = names[i];
		if (name.empty()) {
			throw error("%: column names cannot be empty", context);
		}
		if (has_column_named(name)) {
			throw error("%: there is already a column named \"%\"", context, name);
		}
		for (intptr_t k = 0; k < i; k++)
		{
			if (names[k] == name) {
				throw error("%: the name \"%\" is used more than once", context, name);
			}
		}
	}
}

intptr_t DataTable::find_column(const String &name) const
{
	auto ncol = column_count();

	for (intptr_t j = 0; j < ncol; j++)
	{
		if (get_header(j) == name)
			return j;
	}

	return -1;
}


// =====================================================================
// Numeric cell serialization helpers.
// =====================================================================

bool DataTable::is_missing_value_token(std::string_view cell)
{
	// "--undefined--" is what Praat writes for a measurement it could not make.
	return cell.empty()
	    || cell == "nan"
	    || cell == "NaN"
	    || cell == "NA"
	    || cell == "undefined"
	    || cell == "--undefined--";
}

double DataTable::parse_numeric_cell(std::string_view cell)
{
	if (is_missing_value_token(cell)) return std::nan("");

	bool ok = false;
	double val = String::to_float(cell, &ok);
	return ok ? val : std::nan("");
}

String DataTable::format_numeric_cell(double value)
{
	// Canonical NaN token: "nan". Matches scripting-engine output and is
	// portable (some runtimes format NaN as "-nan(ind)" via %g).
	if (std::isnan(value)) return String("nan");
	return String::format("%.17g", value);
}


// =====================================================================
// get_field helper: build a List of column headers.
// =====================================================================

static Variant make_headers_list(Runtime &, DataTable &table)
{
	auto ncol = table.column_count();
	List result;

	for (intptr_t j = 0; j < ncol; j++) {
		result.append(Variant::make(table.get_header(j)));
	}

	return Variant::make(result);
}


// =====================================================================
// Summarize a fitted model: format and print to console.
// =====================================================================

// Prints a note before a long computation, at once.
static void print_notice(Isolate &iso, const String &notice)
{
	iso.write_output(String::format("Note: %s\n", notice.data()));
	std::fflush(stdout);   // also when the output of the headless host goes to a file
	iso.yield_now();       // the Output panel
}

// The notice of a Bayesian fit that is likely to take long (fix batch 30;
// stats::FitNoticeScope), printed at once; the fit goes on.
static stats::FitNoticeScope::Hook script_fit_notice(Isolate &iso)
{
	return [&iso](const String &notice) -> bool {
		print_notice(iso, notice);
		return true;
	};
}

static void print_model_summary(Runtime &rt, const stats::Model &m)
{
	const char *family_display = m.family.data();
	if (m.is_negbin()) family_display = "Negative binomial";
	if (m.is_beta()) family_display = "Beta";
	if (m.is_student()) family_display = "Student t (robust)";

	rt.printf("\nFamily: %s (%s)\n", family_display, m.link.data());
	if (m.is_negbin()) {
		rt.printf("Theta (overdispersion): %.4f\n", m.theta);
	}
	if (m.is_beta()) {
		rt.printf("Phi (precision): %.4f\n", m.phi);
	}
	if (m.is_student()) {
		rt.printf("Sigma (scale): %.4f\n", m.sigma);
		rt.printf("Nu (df): %.4f\n", m.nu);
		if (!m.laplace_method.empty()) {
			const char *method_label =
				(m.laplace_method == "exact")
				    ? "exact"
				    : "Fisher-information (robust fallback)";
			rt.printf("Laplace correction: %s\n", method_label);
		}
	}
	rt.printf("Formula: %s\n", m.formula.data());
	rt.printf("Estimation: %s\n", m.estimation_label());
	if (m.quadrature > 1) rt.printf("Quadrature: %ld nodes\n", (long) m.quadrature);
	rt.printf("Observations: %ld\n", (long)m.nobs);
	if (m.has_ar())
		rt.printf("AR(1) residuals: %s\n", m.ar_summary().c_str());

	if (m.is_bayesian())
	{
		auto prior_str = stats::format_prior_summary(m.priors, m.family);
		rt.printf("\n%s", prior_str.c_str());
	}

	if (!m.response_levels.empty())
	{
		rt.printf("Response levels: %s = 0, %s = 1\n",
		          m.response_levels[0].data(), m.response_levels[1].data());
	}

	rt.printf("\n");

	if (m.is_bayesian())
	{
		// ── Bayesian summary ────────────────────────────────────
		rt.printf("Fixed effects (posterior):\n");

		bool has_mode = !m.posterior_mode.empty();
		bool has_median = !m.posterior_median.empty();

		const size_t name_w = stats::label_column_width(m.coef_names, 24, 2);

		if (has_mode && has_median)
		{
			rt.printf("%*s %12s %12s %12s %12s %12s %12s %8s\n",
			          (int) name_w, "", "Post.Mean", "Post.Mode", "Post.Median",
			          "Post.SD", "CI.lower", "CI.upper", "pd");
		}
		else
		{
			rt.printf("%*s %12s %12s %12s %12s %8s\n",
			          (int) name_w, "", "Post.Mean", "Post.SD", "CI.lower", "CI.upper", "pd");
		}

		const char *row_full = "%s %12.4f %12.4f %12.4f %12.4f %12.4f %12.4f %8s%s\n";
		const char *row_brief = "%s %12.4f %12.4f %12.4f %12.4f %8s%s\n";

		for (intptr_t i = 0; i < m.nfixed; i++)
		{
			const std::string name = stats::pad_label((i < m.coef_names.size()) ? m.coef_names[i] : String("?"), name_w);

			double pd_val = (i < m.pd.size()) ? m.pd[i] : 0.0;
			char pdbuf[16];
			snprintf(pdbuf, sizeof(pdbuf), "%.4f", pd_val);

			const char *stars = "";
			if (pd_val > 0.999) stars = " ***";
			else if (pd_val > 0.99) stars = " **";
			else if (pd_val > 0.975) stars = " *";
			else if (pd_val > 0.95) stars = " .";

			if (has_mode && has_median)
			{
				rt.printf(row_full,
				          name.c_str(),
				          m.posterior_mean[i], m.posterior_mode[i], m.posterior_median[i],
				          m.posterior_sd[i],
				          m.ci_lower[i], m.ci_upper[i],
				          pdbuf, stars);
			}
			else
			{
				rt.printf(row_brief,
				          name.c_str(),
				          m.posterior_mean[i], m.posterior_sd[i],
				          m.ci_lower[i], m.ci_upper[i],
				          pdbuf, stars);
			}
		}

		rt.printf("---\n");
		rt.printf("pd thresholds: 0.999 '***' 0.99 '**' 0.975 '*' 0.95 '.' (two-sided equivalents)\n\n");

		// Hyperparameters
		if (!m.hyper_names.empty())
		{
			bool has_hyper_sd = !m.hyper_posterior_sd.empty()
			                 && m.hyper_posterior_sd.size() == m.hyper_names.size()
			                 && !std::isnan(m.hyper_posterior_sd[0]);

			const size_t hyper_w = stats::label_column_width(m.hyper_names, 30, 2);

			if (has_hyper_sd)
			{
				rt.printf("Hyperparameters (posterior):\n");
				rt.printf("%*s %12s %12s %12s %12s\n",
				          (int) hyper_w, "", "Post.Mean", "Post.SD", "CI.lower", "CI.upper");

				const char *hyper_row = "%s %12.4f %12.4f %12.4f %12.4f\n";
				for (intptr_t i = 0; i < m.hyper_names.size(); i++)
				{
					rt.printf(hyper_row,
					          stats::pad_label(m.hyper_names[i], hyper_w).c_str(),
					          m.hyper_posterior_mean[i], m.hyper_posterior_sd[i],
					          m.hyper_ci_lower[i], m.hyper_ci_upper[i]);
				}
				if (m.integration_points > 0)
				{
					if (std::isfinite(m.integration_ess))
						rt.printf("(integrated over %ld points, effective sample size %.0f)\n",
						          (long) m.integration_points, m.integration_ess);
					else
						rt.printf("(integrated over %ld points)\n", (long) m.integration_points);
				}
			}
			else
			{
				rt.printf("Hyperparameters (posterior):\n");
				rt.printf("%*s %12s\n", (int) hyper_w, "", "Post.Mean");

				const char *hyper_row = "%s %12.4f\n";
				for (intptr_t i = 0; i < m.hyper_names.size(); i++)
				{
					rt.printf(hyper_row,
					          stats::pad_label(m.hyper_names[i], hyper_w).c_str(), m.hyper_posterior_mean[i]);
				}
			}
			rt.printf("\n");
		}
	}
	else
	{
		// ── Frequentist summary ─────────────────────────────────
		// The headings name the reference distribution of the tests (audit
		// A3a-F4, A2-F13): t for Gaussian linear models, Gaussian GAMs and
		// Gaussian mixed models (these with Satterthwaite's df in a df column,
		// as lmerTest), z for every other family, the Student t included.
		const bool df_col = (m.has_random_effects() && m.is_gaussian()) || m.has_gam_satterthwaite();   // A4-F12
		const bool use_t = m.coef_tests_use_t();
		const char *stat_label = use_t ? "t value" : "z value";
		const char *p_label = use_t ? "Pr(>|t|)" : "Pr(>|z|)";
		auto df_text = [&](intptr_t i) -> std::string {
			const double df = i < m.coef_df.size() ? m.coef_df[i] : std::nan("");
			if (!std::isfinite(df)) return "NA";
			char b[32];
			snprintf(b, sizeof(b), "%.2f", df);
			return b;
		};
		rt.printf("Fixed effects%s:\n", m.gam_test_reference().c_str());

		const size_t name_w = stats::label_column_width(m.coef_names, 24, 2);

		if (df_col)
			rt.printf("%*s %12s %12s %8s %12s %12s\n",
			          (int) name_w, "", "Estimate", "Std.Error", "df", stat_label, p_label);
		else
			rt.printf("%*s %12s %12s %12s %12s\n",
			          (int) name_w, "", "Estimate", "Std.Error", stat_label, p_label);

		const char *row_fmt = "%s %12.4f %12.4f %12.3f %12s%s\n";
		const char *row_fmt_df = "%s %12.4f %12.4f %8s %12.3f %12s%s\n";

		for (intptr_t i = 0; i < m.nfixed; i++)
		{
			const std::string name = stats::pad_label((i < m.coef_names.size()) ? m.coef_names[i] : String("?"), name_w);
			char pbuf[16];
			if (std::isnan(m.p[i])) snprintf(pbuf, sizeof(pbuf), "NA");
			else if (m.p[i] < 0.001) snprintf(pbuf, sizeof(pbuf), "< 0.001");
			else snprintf(pbuf, sizeof(pbuf), "%.4f", m.p[i]);

			const char *stars = "";
			if (m.p[i] < 0.001) stars = " ***";
			else if (m.p[i] < 0.01) stars = " **";
			else if (m.p[i] < 0.05) stars = " *";
			else if (m.p[i] < 0.1) stars = " .";

			if (df_col)
				rt.printf(row_fmt_df,
				          name.c_str(), m.beta[i], m.se[i], df_text(i).c_str(), m.stat[i], pbuf, stars);
			else
				rt.printf(row_fmt,
				          name.c_str(), m.beta[i], m.se[i], m.stat[i], pbuf, stars);
		}

		rt.printf("---\n");
		rt.printf("Signif. codes: 0 '***' 0.001 '**' 0.01 '*' 0.05 '.' 0.1 ' ' 1\n\n");
	}

	if (String cnote = stats::sum_contrast_note(m); !cnote.empty())
		rt.printf("%s\n\n", cnote.data());

	// Collinearity and joint tests of the terms, as in the report of the analysis view.
	if (String terms = stats::format_summary_terms_text(m); !terms.empty())
		rt.printf("%s", terms.data());

	// ── Smooth terms (GAM / penalized regression) ───────────────
	// Mirrors the smooth-terms table shown in the GUI analysis view.
	// Applies to both frequentist and Bayesian GAMs; empty for plain
	// linear, GLM, and mixed-model fits.
	if (m.has_smooth_terms())
	{
		// Build labels first so we can both size the column and reuse them.
		// mgcv-style labels: s(x), s(x, bs=re), s(group):slope for
		// random slopes s(group, by=x, bs=re).
		// Difference smooths: s(x):g[b-a] (stats::smooth_term_label).
		Array<String> labels;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++) {
			labels.append(stats::smooth_term_label(m.smooth_terms[i]));
		}

		const size_t name_w = stats::label_column_width(labels, 24, 2);

		rt.printf("Approximate significance of smooth terms:\n");
		rt.printf("%*s %8s %8s %10s %12s\n",
		          (int) name_w, "", "edf", "Ref.df", m.is_gaussian() ? "F" : "Chi.sq", "p-value");

		const char *row_fmt = "%s %8.3f %8.3f %10.2f %12s%s\n";

		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
		{
			auto &sm = m.smooth_terms[i];

			char pbuf[16];
			if (sm.p_value < 0.001) snprintf(pbuf, sizeof(pbuf), "< 0.001");
			else snprintf(pbuf, sizeof(pbuf), "%.4f", sm.p_value);

			const char *stars = "";
			if (sm.p_value < 0.001) stars = " ***";
			else if (sm.p_value < 0.01) stars = " **";
			else if (sm.p_value < 0.05) stars = " *";
			else if (sm.p_value < 0.1) stars = " .";

			rt.printf(row_fmt,
			          stats::pad_label(labels[i], name_w).c_str(), sm.edf, sm.ref_df, sm.F_stat, pbuf, stars);
		}
		rt.printf("---\n");
		rt.printf("Signif. codes: 0 '***' 0.001 '**' 0.01 '*' 0.05 '.' 0.1 ' ' 1\n");
		String dnote = stats::difference_smooth_note(m);
		if (!dnote.empty()) rt.printf("%s\n", dnote.data());
		rt.printf("\n");
	}

	if (m.has_random_effects())
	{
		// Show a "Corr" column when any group has q > 1 (random slopes).
		// For q = 1 all the way through we keep the legacy header.
		bool show_corr = false;
		for (intptr_t g = 0; g < m.random_effects.size(); g++) {
			if (m.random_effects[g].term_names.size() > 1) {
				show_corr = true;
				break;
			}
		}

		// cov_chol is the packed lower-triangular raw Cholesky factor L (NOT
		// log-diagonal) stored row by row. Element (r, c) with
		// 0-indexed r ≥ c lives at cov_chol[r*(r+1)/2 + c].
		// Covariance  Σ(s, t) = Σ_{k ≤ min(s,t)} L(s,k) · L(t,k).
		auto chol_at = [](const Array<double> &cc, intptr_t r0, intptr_t c0) -> double {
			intptr_t idx = r0 * (r0 + 1) / 2 + c0;
			return (idx < cc.size()) ? cc[idx] : 0.0;
		};
		auto cov_st = [&](const Array<double> &cc, intptr_t s0, intptr_t t0) -> double {
			if (s0 > t0) std::swap(s0, t0);
			double sum = 0.0;
			for (intptr_t k = 0; k <= s0; k++) {
				sum += chol_at(cc, s0, k) * chol_at(cc, t0, k);
			}
			return sum;
		};

		// Compute first-column width.  Two kinds of labels share this slot:
		// the (un-indented) group name and the (indented by 2) term names.
		// We need w ≥ max(min, longest_group + pad, 2 + longest_term + pad)
		// so values stay aligned regardless of which row holds the longest
		// label.  "Residual" (8 chars) trivially fits any min ≥ 10.
		constexpr size_t re_min_w = 20;
		constexpr size_t re_pad = 2;
		constexpr size_t re_indent = 2;
		size_t name_w = re_min_w;
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			auto &re = m.random_effects[g];
			name_w = std::max(name_w, stats::display_width(re.group_name) + re_pad);
			name_w = std::max(name_w, re_indent + stats::label_column_width(re.term_names, 0, re_pad));
		}

		rt.printf("Random effects:\n");
		if (show_corr) {
			rt.printf("%-*s %12s %12s %8s   %s\n",
				(int) name_w, "Group", "Variance", "Std.Dev.", "Levels", "Corr");
		} else {
			rt.printf("%-*s %12s %12s %8s\n",
				(int) name_w, "Group", "Variance", "Std.Dev.", "Levels");
		}

		// A variance or SD that is not zero but below 1e-4 would print as
		// 0.0000: it is printed with 4 significant digits instead (audit
		// A3b-F7), so that a tiny estimate (a boundary fit, which the
		// warning below names) is not shown as an exact zero.
		auto re_num = [](double v) -> std::string {
			char b[32];
			if (v != 0 && std::isfinite(v) && std::abs(v) < 1e-4) snprintf(b, sizeof(b), "%.4g", v);
			else snprintf(b, sizeof(b), "%.4f", v);
			return b;
		};

		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			auto &re = m.random_effects[g];
			intptr_t q = re.term_names.size();
			for (intptr_t t = 0; t < q; t++)
			{
				double var = (t < re.variance.size()) ? re.variance[t] : 0.0;
				double sd = std::sqrt(std::max(var, 0.0));

				if (t == 0) {
					rt.printf("%s %12s %12s %8ld\n",
						stats::pad_label(re.group_name, name_w).c_str(), re_num(var).c_str(), re_num(sd).c_str(), (long)re.nlevels);
				} else {
					// Indented term name, blank Levels slot, then one corr per
					// previous term in the same group.
					rt.printf("  %s %12s %12s %8s",
						stats::pad_label(re.term_names[t], name_w - re_indent).c_str(), re_num(var).c_str(), re_num(sd).c_str(), "");
					for (intptr_t s = 0; s < t; s++) {
						double var_s = (s < re.variance.size()) ? re.variance[s] : 0.0;
						double denom = std::sqrt(std::max(var_s, 1e-30)
						                       * std::max(var,   1e-30));
						double corr  = cov_st(re.cov_chol, s, t) / denom;
						rt.printf(" %+7.4f", corr);
					}
					rt.printf("\n");
				}
			}
		}

		if (m.is_gaussian()) {
			rt.printf("%-*s %12s %12s\n", (int) name_w, "Residual", re_num(m.rse * m.rse).c_str(), re_num(m.rse).c_str());
		}
		rt.printf("\n");
	}
	else if (m.is_gaussian() && !m.is_bayesian())
	{
		rt.printf("Residual standard error: %.4f on %ld degrees of freedom\n", m.rse, (long)m.df_residual);
		rt.printf("R-squared: %.4f, Adjusted R-squared: %.4f\n", m.r2, m.adj_r2);
	}
	else if (!m.is_bayesian() && !m.has_smooth_terms() && std::isfinite(m.residual_deviance))
	{
		rt.printf("Null deviance: %.4f on %ld degrees of freedom\n", m.null_deviance, (long)m.df_null);
		rt.printf("Residual deviance: %.4f on %ld degrees of freedom\n", m.residual_deviance, (long)m.df_residual);
	}

	if (!m.is_bayesian())
	{
		rt.printf("AIC: %.1f  BIC: %.1f  logLik: %.1f\n", m.aic, m.bic, m.loglik);
	}
	else
	{
		if (!std::isnan(m.log_marginal))
			rt.printf("Log-marginal likelihood: %s  logLik: %.1f\n", stats::format_log_marginal(m).data(), m.loglik);
		else
			rt.printf("logLik: %.1f\n", m.loglik);

		if (!std::isnan(m.waic))
			rt.printf("WAIC: %.1f  p_WAIC: %.1f\n", m.waic, m.p_waic);
		if (!std::isnan(m.loo_ic))
			rt.printf("LOO-IC: %.1f  p_LOO: %.1f\n", m.loo_ic, m.p_loo);

		// Reliability of LOO-IC (Pareto k) and WAIC.
		rt.print(std::string(stats::format_loo_diagnostics(m).data()));
	}

	if (m.niter > 0)
	{
		const char *opt_suffix = "";
		if (m.optimizer == "newton")     opt_suffix = " (Newton)";
		else if (m.optimizer == "lbfgs") opt_suffix = " (L-BFGS)";

		if (m.converged)
			rt.printf("Converged in %d iterations%s\n", m.niter, opt_suffix);
		else
			rt.printf("WARNING: did not converge after %d iterations%s\n", m.niter, opt_suffix);
	}

	// Warnings of the fit (identifiability, boundary (singular) fit,
	// non-convergence, a Student-t nu on a bound, REML coerced to ML,
	// multistart summary...): printed whenever there are any, one per
	// line. (They used to be printed only when well_identified was false,
	// which hid, e.g., the REML and multistart messages: audit A3b-F5.)
	if (!m.fit_warning.empty())
	{
		for (auto &line : m.fit_warning.split("\n"))
		{
			if (!line.empty())
				rt.printf("Warning: %s\n", line.data());
		}
	}

	// Prior-scale diagnostic (Bayesian only).  Separate from the
	// identifiability warning: the fit can be well-identified yet still
	// have its posterior driven by a prior whose scale does not match
	// the response scale (see Model::prior_warning).
	if (!m.prior_warning.empty())
	{
		rt.printf("Warning (prior scale): %s\n", m.prior_warning.data());
	}

	rt.printf("\n");
}


// =====================================================================
// filter() — expression-based row filtering
// =====================================================================

enum class ScriptFilterOp
{
	Eq, Ne, Lt, Le, Gt, Ge, Contains, NotContains, Regex, IsMissing, IsNotMissing, In, NotIn
};

static ScriptFilterOp parse_filter_op(const String &op)
{
	if (op == "==") return ScriptFilterOp::Eq;
	if (op == "!=") return ScriptFilterOp::Ne;
	if (op == "<")  return ScriptFilterOp::Lt;
	if (op == "<=") return ScriptFilterOp::Le;
	if (op == ">")  return ScriptFilterOp::Gt;
	if (op == ">=") return ScriptFilterOp::Ge;
	if (op == "contains")  return ScriptFilterOp::Contains;
	if (op == "!contains") return ScriptFilterOp::NotContains;
	if (op == "matches")   return ScriptFilterOp::Regex;
	if (op == "is missing")     return ScriptFilterOp::IsMissing;
	if (op == "is not missing") return ScriptFilterOp::IsNotMissing;
	if (op == "in")        return ScriptFilterOp::In;
	if (op == "not in")    return ScriptFilterOp::NotIn;

	throw error("[Type error] Unknown filter operator \"%\". "
	            "Expected one of: ==, !=, <, <=, >, >=, contains, !contains, matches, in, not in, is missing, "
	            "is not missing", op);
}

// Empty, or a missing-value token, once surrounding white space is removed.
static bool is_missing_text(const String &text)
{
	String trimmed = text;
	trimmed.trim();
	return DataTable::is_missing_value_token(trimmed.view());
}

// `cell` is the cell's text and `cv` its number as stored (get_number(), NaN if it is not a number): numbers are
// compared at full precision, not as a concordance displays them. `value_missing` says that the value is a
// missing-value token ("nan", "NA"...): == and != then test whether the cell is missing, however that is written in
// the cell (nothing equals NaN, so a numeric comparison could never find it).
static bool test_cell(const String &cell, double cv, ScriptFilterOp op, const String &value,
                      double num_value, bool num_valid, bool value_missing, phonometrica::Regex *re)
{
	const bool ok = !std::isnan(cv);
	switch (op)
	{
	case ScriptFilterOp::Eq:
		if (value_missing) return !ok && is_missing_text(cell);
		if (num_valid && ok) return cv == num_value;
		return String::iequals(cell, value);
	case ScriptFilterOp::Ne:
		if (value_missing) return ok || !is_missing_text(cell);
		if (num_valid && ok) return cv != num_value;
		return !String::iequals(cell, value);
	case ScriptFilterOp::Lt: return ok && cv < num_value;
	case ScriptFilterOp::Le: return ok && cv <= num_value;
	case ScriptFilterOp::Gt: return ok && cv > num_value;
	case ScriptFilterOp::Ge: return ok && cv >= num_value;
	case ScriptFilterOp::Contains:    return cell.icontains(value);
	case ScriptFilterOp::NotContains: return !cell.icontains(value);
	case ScriptFilterOp::Regex:       return re && re->match(cell);
	case ScriptFilterOp::IsMissing:    return !ok && is_missing_text(cell);
	case ScriptFilterOp::IsNotMissing: return ok || !is_missing_text(cell);
	case ScriptFilterOp::In:
	case ScriptFilterOp::NotIn:        break; // tested value by value in filter_rows
	}
	return true;
}

static std::vector<String> tokenize_filter_expr(const String &expr)
{
	std::vector<String> tokens;
	const char *p = expr.data(), *end = p + expr.size();

	while (p < end)
	{
		while (p < end && std::isspace(static_cast<unsigned char>(*p))) p++;
		if (p >= end) break;

		if (*p == '\'') {
			p++;
			const char *start = p;
			while (p < end && *p != '\'') p++;
			if (p >= end) throw error("Unterminated quoted string in filter expression");
			tokens.emplace_back(start, intptr_t(p - start));
			p++;
		} else {
			const char *start = p;
			while (p < end && !std::isspace(static_cast<unsigned char>(*p)) && *p != '\'') p++;
			tokens.emplace_back(start, intptr_t(p - start));
		}
	}
	return tokens;
}

struct FilterClause { String column, op, value; };
using AndGroup = std::vector<FilterClause>;
using FilterExpr = std::vector<AndGroup>;

static FilterExpr parse_filter_expr(const String &expr)
{
	auto tokens = tokenize_filter_expr(expr);
	FilterExpr groups;
	AndGroup current_group;
	size_t i = 0;
	auto n = tokens.size();

	while (i < n)
	{
		if (i + 1 >= n) throw error("Incomplete filter clause at end of expression");
		FilterClause clause;
		clause.column = tokens[i++];
		clause.op = tokens[i++];
		if (clause.op == "!" && i < n && tokens[i] == "contains") { clause.op = "!contains"; i++; }
		// "is missing" and "is not missing" take no value.
		if (clause.op == "is")
		{
			if (i < n && tokens[i] == "missing") { clause.op = "is missing"; i++; }
			else if (i + 1 < n && tokens[i] == "not" && tokens[i + 1] == "missing") { clause.op = "is not missing"; i += 2; }
			else throw error("Expected \"is missing\" or \"is not missing\" after column \"%\"", clause.column);
			current_group.push_back(std::move(clause));
		}
		else
		{
			if (clause.op == "not" && i < n && tokens[i] == "in") { clause.op = "not in"; i++; }
			if (i >= n) throw error("Missing value after operator \"%\" in filter expression", clause.op);
			if (clause.op == "in" || clause.op == "not in")
			{
				// A list of values in brackets, separated by commas: the tokens up to the one that ends with ']'.
				if (!tokens[i].starts_with('[')) throw error("Expected a list in brackets after \"%\", e.g. [a, b]", clause.op);
				String list;
				bool closed = false;
				while (i < n && !closed)
				{
					if (!list.empty()) list.append(' ');
					list.append(tokens[i].view());
					closed = tokens[i].ends_with(']');
					i++;
				}
				if (!closed) throw error("Unterminated list in filter expression (missing \"]\")");
				clause.value = list;
			}
			else clause.value = tokens[i++];
			current_group.push_back(std::move(clause));
		}

		if (i < n) {
			if (tokens[i] == "and") { i++; if (i >= n) throw error("Trailing 'and'"); }
			else if (tokens[i] == "or") { i++; if (i >= n) throw error("Trailing 'or'"); groups.push_back(std::move(current_group)); current_group.clear(); }
			else throw error("Expected 'and' or 'or', got \"%\"", tokens[i]);
		}
	}
	if (!current_group.empty()) groups.push_back(std::move(current_group));
	if (groups.empty()) throw error("Empty filter expression");
	return groups;
}

struct PreparedClause
{
	intptr_t col;
	ScriptFilterOp op;
	String value;
	double num_value;
	bool num_valid;
	bool value_missing = false;
	std::unique_ptr<phonometrica::Regex> re;
	std::vector<String> values; // in, not in: compared as ==
};

// The rows (0-based) that match a filter expression.
static std::vector<int> filter_matching_rows(DataTable &table, const String &expr)
{
	table.open();
	auto groups = parse_filter_expr(expr);

	std::vector<std::vector<PreparedClause>> prepared_groups;
	prepared_groups.reserve(groups.size());

	for (auto &group : groups)
	{
		std::vector<PreparedClause> pg;
		pg.reserve(group.size());

		for (auto &c : group)
		{
			PreparedClause pc;
			pc.col = table.find_column(c.column);
			if (pc.col < 0) throw error("filter: no column named \"%\"", c.column);
			pc.op = parse_filter_op(c.op);
			pc.value = std::move(c.value);
			pc.num_value = 0.0;
			pc.num_valid = false;
			if (pc.op == ScriptFilterOp::In || pc.op == ScriptFilterOp::NotIn)
			{
				String inner = pc.value;
				inner.trim();
				inner = String(inner.data() + 1, inner.size() - 2); // without the brackets
				for (auto item : inner.split(","))
				{
					item.trim();
					if (!item.empty()) pc.values.push_back(item);
				}
				if (pc.values.empty()) throw error("Empty list after \"%\" in filter expression", c.op);
			}

			if (pc.op == ScriptFilterOp::Eq || pc.op == ScriptFilterOp::Ne ||
			    pc.op == ScriptFilterOp::Lt || pc.op == ScriptFilterOp::Le ||
			    pc.op == ScriptFilterOp::Gt || pc.op == ScriptFilterOp::Ge)
			{
				bool ok; pc.num_value = pc.value.to_float(&ok); pc.num_valid = ok && !std::isnan(pc.num_value);
				pc.value_missing = (pc.op == ScriptFilterOp::Eq || pc.op == ScriptFilterOp::Ne)
				                   && !pc.value.empty() && is_missing_text(pc.value);
				if (!pc.num_valid && (pc.op == ScriptFilterOp::Lt || pc.op == ScriptFilterOp::Le ||
				                      pc.op == ScriptFilterOp::Gt || pc.op == ScriptFilterOp::Ge))
					throw error("[Type error] Operator \"%\" requires a numeric value, got \"%\"", c.op, pc.value);
			}
			if (pc.op == ScriptFilterOp::Regex)
				pc.re = std::make_unique<phonometrica::Regex>(pc.value);
			pg.push_back(std::move(pc));
		}
		prepared_groups.push_back(std::move(pg));
	}

	auto nrow = table.row_count();
	std::vector<int> matching;
	matching.reserve(nrow);

	for (intptr_t i = 0; i < nrow; i++)
	{
		bool row_pass = false;
		for (auto &pg : prepared_groups) {
			bool group_pass = true;
			for (auto &pc : pg) {
				bool pass;
				auto cell = table.get_cell(i, pc.col);
				double cv = table.get_number(i, pc.col);
				if (pc.op == ScriptFilterOp::In || pc.op == ScriptFilterOp::NotIn)
				{
					bool found = false;
					for (auto &v : pc.values)
					{
						bool ok; double x = v.to_float(&ok);
						bool num_valid = ok && !std::isnan(x);
						bool missing = is_missing_text(v);
						if (test_cell(cell, cv, ScriptFilterOp::Eq, v, x, num_valid, missing, nullptr)) { found = true; break; }
					}
					pass = (pc.op == ScriptFilterOp::In) ? found : !found;
				}
				else pass = test_cell(cell, cv, pc.op, pc.value, pc.num_value, pc.num_valid, pc.value_missing, pc.re.get());
				if (!pass) { group_pass = false; break; }
			}
			if (group_pass) { row_pass = true; break; }
		}
		if (row_pass) matching.push_back(static_cast<int>(i));
	}
	return matching;
}

static Variant filter_rows(DataTable &table, const String &expr, const String &label)
{
	auto matching = filter_matching_rows(table, expr);
	if (table.is<Dataset>()) {
		auto &ds = dynamic_cast<Dataset &>(table);
		auto result = ds.subset(matching, label);
		Project::updated();
		return Variant::make(result);
	}
	else if (table.is<Concordance>()) {
		auto &conc = dynamic_cast<Concordance &>(table);
		auto result = conc.subset(matching, label);
		Project::updated();
		return Variant::make(result);
	}
	throw error("[Type error] filter() is not supported for this table type");
}


// =====================================================================
// Scripting bindings
// =====================================================================

void DataTable::initialize(Runtime &rt)
{
	using namespace bindings;
	using stats::Model;

	// ── Local helpers ───────────────────────────────────────────────────

	auto key = [](const char *k) { return Variant::make(String(k)); };

	// Format a p-value for display.
	auto format_p = [](double p) -> std::string {
		if (std::isnan(p)) return "NA";
		if (p < 0.001)     return "< 0.001";
		char buf[16];
		snprintf(buf, sizeof(buf), "%.4f", p);
		return buf;
	};

	// ── fit() ───────────────────────────────────────────────────────────
	//
	// Options-table validation is strict: any unknown key, or any
	// unrecognized value, is a hard error — silently ignoring typos like
	// "RELM" would silently demote the fit to ML without the user noticing.
	// The option key is "fit_method" rather than "method" because "method"
	// is a reserved keyword in the scripting language.

	// {variable: reference_level} table, shared by fit() and export_r() options.
	auto parse_reference_levels = [](Isolate &iso, const Variant &v, const char *where) {
		std::map<String, String> out;
		if (!v.is<Table>())
			iso.raise(String::format("[Type error] %s: \"reference_levels\" must be a table mapping "
			                         "variable names to levels", where), 0);
		Table t = v.to<Table>();
		List keys = t.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			try
			{
				out[k.to<String>()] = t.get(k).to<String>();
			}
			catch (std::exception &)
			{
				iso.raise(String::format("[Type error] %s: \"reference_levels\" keys and values must be "
				                         "strings", where), 0);
			}
		}
		return out;
	};

	// "contrasts": one coding for every factor ("treatment" or "sum"), or a table {variable: coding}.
	auto parse_factor_contrasts = [](Isolate &iso, const Variant &v, stats::FactorCoding &coding) {
		auto is_sum = [&iso](const Variant &value) {
			bool sum = false;
			if (!value.is<String>())
				iso.raise(String("[Type error] fit() options: \"contrasts\" must be \"treatment\" or \"sum\", or a table "
				                 "mapping variable names to one of them, e.g. { \"Vowel\": \"sum\" }"), 0);
			String name = value.to<String>();
			if (!stats::parse_contrasts(name, sum))
				iso.raise(String::format("[Value error] fit() options: \"contrasts\" must be \"treatment\" or \"sum\" "
				                         "(got \"%s\")", name.data()), 0);
			return sum;
		};
		if (!v.is<Table>())
		{
			coding.default_sum = is_sum(v);
			return;
		}
		Table t = v.to<Table>();
		List keys = t.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			if (!k.is<String>())
				iso.raise(String("[Type error] fit() options: the keys of \"contrasts\" must be names of variables"), 0);
			coding.sum_contrasts[k.to<String>()] = is_sum(t.get(k));
		}
		coding.strict_contrasts = true;
	};

	// "reference_levels" and "contrasts" are the scripting counterparts of the analysis view's
	// settings of the same names; they are parsed only when the caller asks for them.
	// What an options table of fit() asks for. With "prior", the fit is Bayesian: only "reference_levels",
	// "contrasts" and "max_iter" apply to it (the Bayesian fit takes no FitOptions), and the frequentist keys are refused by name.
	struct ScriptFitOptions
	{
		stats::FitOptions opts;
		stats::FactorCoding coding;
		int max_iter = 200;
		Handle<stats::PriorSpec> prior;
		String frequentist_key; // the first key that only applies to frequentist fits, if any
	};

	auto parse_fit_options = [parse_reference_levels, parse_factor_contrasts](
	                                 Isolate &iso, const Table &tab, stats::FactorCoding *coding = nullptr,
	                                 ScriptFitOptions *extra = nullptr)
	        -> stats::FitOptions {
		stats::FitOptions opts;
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			String key;
			try
			{
				key = k.to<String>();
			}
			catch (std::exception &)
			{
				iso.raise(String("[Type error] fit() options table: keys must be strings"), 0);
			}
			if (key == "fit_method")
			{
				String val = tab.get(k).to<String>();
				// Case-insensitive match on common spellings.
				String upper = val.to_upper();
				if (upper == "ML")
					opts.method = stats::Method::ML;
				else if (upper == "REML")
					opts.method = stats::Method::REML;
				// GAMs: the smoothing criterion (audit A4-F8); "UBRE" is a synonym
				// of "GCV" (the criterion is GCV or UBRE by family).
				else if (upper == "GCV" || upper == "UBRE")
					opts.method = stats::Method::GCV;
				else
					iso.raise(String::format("[Value error] fit() options: \"fit_method\" must be "
					                         "\"ML\" or \"REML\", or for a GAM \"REML\", \"ML\" or \"GCV\" (got \"%s\")", val.data()), 0);
			}
			else if (key == "rho")
			{
				// AR(1) residuals (Gaussian GAMs): a number in (-1, 1), or "auto"
				// to choose it by profile REML.
				Variant v = tab.get(k);
				if (v.is<String>())
				{
					String val = v.to<String>();
					if (val.to_lower() != "auto")
						iso.raise(String::format("[Value error] fit() options: \"rho\" must be a number "
						                         "between -1 and 1, or \"auto\" (got \"%s\")", val.data()), 0);
					opts.ar.estimate = true;
				}
				else
				{
					double rho = v.to<double>();
					if (!(std::abs(rho) < 1.0))
						iso.raise(String::format("[Value error] fit() options: \"rho\" must lie strictly "
						                         "between -1 and 1 (got %g)", rho), 0);
					opts.ar.rho = rho;
				}
			}
			else if (key == "ar_start")
				opts.ar.start = tab.get(k).to<String>();
			else if (key == "series")
				opts.ar.series = tab.get(k).to<String>();
			else if (key == "time")
				opts.ar.time = tab.get(k).to<String>();
			else if (key == "quadrature")
			{
				// The likelihood by adaptive Gauss-Hermite quadrature with this
				// number of nodes (lme4's nAGQ); 1 is the Laplace approximation.
				Variant v = tab.get(k);
				double x = v.is_number() ? v.to<double>() : 0;
				if (x != std::floor(x) || x < 1 || x > 101)
					iso.raise(String("[Value error] fit() options: \"quadrature\" must be a number of nodes from 1 to 101"), 0);
				opts.quadrature = (int) x;
			}
			else if (key == "reference_levels" && coding)
			{
				coding->reference_levels = parse_reference_levels(iso, tab.get(k), "fit() options");
				opts.strict_reference_levels = true;
			}
			else if (key == "contrasts" && coding)
				parse_factor_contrasts(iso, tab.get(k), *coding);
			else if (key == "max_iter" && extra)
			{
				// The analysis view's "Maximum iterations".
				Variant v = tab.get(k);
				double x = v.is_number() ? v.to<double>() : 0;
				if (x != std::floor(x) || x < 1 || x > 100000)
					iso.raise(String("[Value error] fit() options: \"max_iter\" must be a positive integer"), 0);
				extra->max_iter = (int) x;
			}
			else if (key == "prior" && extra)
			{
				try { extra->prior = tab.get(k).to<Handle<stats::PriorSpec>>(); }
				catch (std::exception &) {
					iso.raise(String("[Type error] fit() options: \"prior\" must be a Prior, e.g. prior = Prior()"), 0);
				}
			}
			else
			{
				iso.raise(String::format("[Value error] fit() options: unknown key \"%s\". "
				                         "Supported keys: \"fit_method\", \"reference_levels\", \"contrasts\", \"rho\", "
				                         "\"ar_start\", \"series\", \"time\", \"quadrature\", \"max_iter\", \"prior\".",
				                         key.data()), 0);
			}
			if (extra && extra->frequentist_key.empty() &&
			    (key == "fit_method" || key == "rho" || key == "ar_start" || key == "series" || key == "time"
			     || (key == "quadrature" && opts.quadrature > 1)))
				extra->frequentist_key = key;
		}
		return opts;
	};

	// Fit with an options table: frequentist, or Bayesian when the table has a prior.
	auto fit_with_options = [parse_fit_options](Isolate &iso, const String &formula, DataTable &data,
	                                            const String &family, const Table &options) -> Handle<Model> {
		ScriptFitOptions o;
		o.opts = parse_fit_options(iso, options, &o.coding, &o);
		if (o.prior && !o.frequentist_key.empty()) {
			iso.raise(String::format("[Value error] fit() options: \"%s\" does not apply to a Bayesian fit (with "
			                         "\"prior\"): only \"reference_levels\", \"contrasts\" and \"max_iter\" do",
			                         o.frequentist_key.data()), 0);
		}
		return guarded(iso, [&] {
			data.open();
			stats::Model model;
			if (o.prior)
			{
				stats::FitNoticeScope notice(script_fit_notice(iso));
				model = stats::fit(data, stats::Formula::parse(formula), family, *o.prior, o.coding, nullptr, o.max_iter);
			}
			else
			{
				model = stats::fit(data, stats::Formula::parse(formula), family, o.opts, o.coding, nullptr, o.max_iter);
			}
			model.compute_pseudo_r2();
			return Handle<Model>::make(std::move(model));
		});
	};

	// fit(formula, data) — Gaussian.
	rt.add_function("fit", [](Isolate &iso, const String &formula, DataTable &data) -> Handle<Model> {
		return guarded(iso, [&] {
			data.open();
			auto model = stats::fit(data, stats::Formula::parse(formula), "gaussian");
			model.compute_pseudo_r2();
			return Handle<Model>::make(std::move(model));
		});
	});
	// fit(formula, data, family).
	rt.add_function("fit",
	                [](Isolate &iso, const String &formula, DataTable &data, const String &family) -> Handle<Model> {
		return guarded(iso, [&] {
			data.open();
			auto model = stats::fit(data, stats::Formula::parse(formula), family);
			model.compute_pseudo_r2();
			return Handle<Model>::make(std::move(model));
		});
	});
	// fit(formula, data, options) — Gaussian + options.
	rt.add_function("fit",
	                [fit_with_options](Isolate &iso, const String &formula, DataTable &data,
	                                   const Table &options) -> Handle<Model> {
		return fit_with_options(iso, formula, data, String("gaussian"), options);
	});
	// fit(formula, data, family, options).
	rt.add_function("fit",
	                [fit_with_options](Isolate &iso, const String &formula, DataTable &data,
	                                   const String &family, const Table &options) -> Handle<Model> {
		return fit_with_options(iso, formula, data, family, options);
	});
	// fit(formula, data, prior) — Bayesian, Gaussian.
	rt.add_function("fit",
	                [](Isolate &iso, const String &formula, DataTable &data,
	                           const stats::PriorSpec &priors) -> Handle<Model> {
		return guarded(iso, [&] {
			data.open();
			stats::FitNoticeScope notice(script_fit_notice(iso));
			auto model = stats::fit(data, stats::Formula::parse(formula), "gaussian", priors);
			model.compute_pseudo_r2();
			return Handle<Model>::make(std::move(model));
		});
	});
	// fit(formula, data, family, prior) — Bayesian.
	rt.add_function("fit",
	                [](Isolate &iso, const String &formula, DataTable &data, const String &family,
	                           const stats::PriorSpec &priors) -> Handle<Model> {
		return guarded(iso, [&] {
			data.open();
			stats::FitNoticeScope notice(script_fit_notice(iso));
			auto model = stats::fit(data, stats::Formula::parse(formula), family, priors);
			model.compute_pseudo_r2();
			return Handle<Model>::make(std::move(model));
		});
	});

	// fit(formula, data [, family], prior, options): the prior by position, followed by options, as in
	// fit(f, data, "binomial", prior, max_iter = 500).
	auto fit_with_prior = [fit_with_options](Isolate &iso, const String &formula, DataTable &data, const String &family,
	                                         const Handle<stats::PriorSpec> &prior, Table options) -> Handle<Model> {
		const Variant k = Variant::make(String("prior"));
		if (options.contains(k))
			iso.raise(String("[Value error] fit(): the prior is given twice"), 0);
		options.set(k, Variant::make(prior));
		return fit_with_options(iso, formula, data, family, options);
	};
	rt.add_function("fit",
	                [fit_with_prior](Isolate &iso, const String &formula, DataTable &data,
	                                 const Handle<stats::PriorSpec> &prior, const Table &options) -> Handle<Model> {
		return fit_with_prior(iso, formula, data, String("gaussian"), prior, options);
	});
	rt.add_function("fit",
	                [fit_with_prior](Isolate &iso, const String &formula, DataTable &data, const String &family,
	                                 const Handle<stats::PriorSpec> &prior, const Table &options) -> Handle<Model> {
		return fit_with_prior(iso, formula, data, family, prior, options);
	});

	// ── export_r() ──────────────────────────────────────────────────────
	//
	// export_r(models, data, dir [, options]) -> String: write the "Export to R"
	// folder (data.csv, fit.R, phonometrica_estimates.csv, README.txt; for
	// Bayesian models fit_bayes.R, stan/ and bayesian_estimates.csv) and
	// return its path. `models` is a Model or a List of Models; a model in a
	// list that cannot be exported is left out with a note on the output (a
	// single Model raises instead). Options: "comparison" (Boolean, default
	// true: Phonometrica's estimates and the comparison blocks of fit.R and
	// fit_bayes.R; false leaves them out, and fit_bayes.R then prints Stan's
	// own summaries), "reference_levels" (the table passed to fit(); needed only for
	// categorical variables that appear solely as random slopes) and
	// "analysis" (String, shown in the script header).
	// r_export_blocker(model) -> String: "" if the model can be exported,
	// otherwise the reason it cannot (the GUI's tooltip text).

	auto parse_export_options = [parse_reference_levels](Isolate &iso, const Table &options) {
		stats::ExportROptions opts;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			String key = k.is<String>() ? k.to<String>() : String();
			if (key == "comparison")
				opts.include_comparison = options.get(k).to<bool>();
			else if (key == "reference_levels")
				opts.reference_levels = parse_reference_levels(iso, options.get(k), "export_r() options");
			else if (key == "analysis")
				opts.analysis_path = options.get(k).to<String>();
			else
				iso.raise(String::format("[Value error] export_r() options: unknown key \"%s\". Supported keys: "
				                         "\"comparison\", \"reference_levels\", \"analysis\".", key.data()), 0);
		}
		return opts;
	};
	auto export_models = [](Isolate &iso, const List &models, DataTable &data, const String &dir,
	                        const stats::ExportROptions &opts) -> String {
		std::vector<Handle<Model>> handles;
		for (intptr_t n = 1; n <= models.size(); n++)
			handles.push_back(guarded(iso, [&] { return models.get(n).to<Handle<Model>>(); }));
		std::vector<stats::ExportRModel> items;
		for (auto &h : handles)
			items.push_back({h.get(), h->label});
		return guarded(iso, [&] {
			data.open();
			auto res = stats::export_to_r(items, data, dir, opts);
			for (auto &s : res.skipped)
				iso.write_output(String::format("Not exported to R: %s: %s\n", s.label.data(), s.reason.data()));
			return res.directory;
		});
	};

	rt.add_function("export_r", [](Isolate &iso, const Model &m, DataTable &data, const String &dir) -> String {
		return guarded(iso, [&] {
			data.open();
			return stats::export_to_r(m, data, dir).directory;
		});
	});
	rt.add_function("export_r", [parse_export_options](Isolate &iso, const Model &m, DataTable &data,
	                                                   const String &dir, const Table &options) -> String {
		auto opts = parse_export_options(iso, options);
		return guarded(iso, [&] {
			data.open();
			return stats::export_to_r(m, data, dir, opts).directory;
		});
	});
	rt.add_function("export_r", [export_models](Isolate &iso, const List &models, DataTable &data,
	                                            const String &dir) -> String {
		return export_models(iso, models, data, dir, {});
	});
	rt.add_function("export_r", [export_models, parse_export_options](Isolate &iso, const List &models,
	                                                                  DataTable &data, const String &dir,
	                                                                  const Table &options) -> String {
		return export_models(iso, models, data, dir, parse_export_options(iso, options));
	});
	rt.add_function("r_export_blocker", [](const Model &m) -> String { return stats::r_export_blocker(m); });

	// ── filter() ────────────────────────────────────────────────────────

	// Options of the functions whose only option is the label of the new table (filter, create_dataset, subset, unite,
	// intersect, subtract): {"label": ...}, or label = ... as a named argument.
	auto label_option = [](Isolate &iso, const Table &options, const char *fn, const String &def) -> String {
		String label = def;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			auto v = options.get(k);
			if (!k.is<String>() || k.to<String>() != "label")
				iso.raise(String::format("[Value error] %s options: the only key is \"label\"", fn), 0);
			if (!v.is<String>()) iso.raise(String::format("[Type error] %s: \"label\" must be a string", fn), 0);
			label = v.to<String>();
		}
		return label;
	};
	rt.add_function("filter", [](Isolate &iso, DataTable &table, const String &expr) -> Variant {
		return guarded(iso, [&] {
			String label("filter: ");
			label.append(expr);
			return filter_rows(table, expr, label);
		});
	});
	// Options: "label" (of the new table), or "flag": the name of a 0/1 column added to the table itself (1 where
	// the row matches) instead of a new table; filter then returns the number of rows that match.
	rt.add_function("filter",
	                [](Isolate &iso, DataTable &table, const String &expr, const Table &options) -> Variant {
		String label("filter: ");
		label.append(expr);
		String flag;
		bool has_label = false;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			String key = k.is<String>() ? k.to<String>() : String("?");
			auto v = options.get(k);
			if ((key == "label" || key == "flag") && !v.is<String>())
				iso.raise(String::format("[Type error] filter: \"%s\" must be a string", key.data()), 0);
			if (key == "label") { label = v.to<String>(); has_label = true; }
			else if (key == "flag") flag = v.to<String>();
			else iso.raise(String::format("[Value error] filter options: unknown key \"%s\". Supported keys: "
			                              "\"label\", \"flag\".", key.data()), 0);
		}
		if (has_label && !flag.empty())
			iso.raise(String("[Value error] filter: \"label\" names a new table, \"flag\" adds a column instead: give one of them"), 0);
		return guarded(iso, [&]() -> Variant {
			if (flag.empty()) return filter_rows(table, expr, label);
			auto matching = filter_matching_rows(table, expr);
			std::vector<double> values(static_cast<size_t>(table.row_count()), 0.0);
			for (int i : matching) values[size_t(i)] = 1.0;
			table.check_new_column_names(Array<String>{ flag }, "filter");
			if (table.is<Dataset>()) static_cast<Dataset &>(table).add_numeric_column(flag, values);
			else static_cast<Concordance &>(table).add_numeric_column(flag, values);
			Project::updated();
			return Variant::make(intptr_t(matching.size()));
		});
	});

	// ── Model inspection ────────────────────────────────────────────────

	rt.add_function("summarize", [&rt](const Model &m) {
		print_model_summary(rt, m);
	});
	rt.add_function("get_coef", [](const Model &m) -> NumArray {
		return to_numarray(m.beta);
	});

	// compare(m1, m2 [, options]) and compare(models [, options]) return the comparison as a Table and print it only
	// with print = true. Frequentist fits: "models" (a Dataset, one row per model:
	// Model, npar, logLik, AIC, BIC, deviance, and ML score and ML df for GAMs compared by their ML scores) and
	// "tests" (Larger, Smaller, df, Chisq, p: the likelihood-ratio tests that apply). Bayesian fits: "models" (Model,
	// npar, logLik, log marginal, WAIC, p_WAIC, LOO-IC, p_LOO) and "pairs" (Model A, Model B, dWAIC, SE dWAIC, dLOO-IC,
	// SE dLOO-IC, log BF, SE log BF; a difference is A - B). Both have "notes" and "warnings" (Lists of strings). Model
	// numbers are the positions in the call.
	auto print_option = [](Isolate &iso, const Table &options, const char *fn) -> bool {
		bool print = false;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			auto v = options.get(k);
			if (!k.is<String>() || k.to<String>() != "print")
				iso.raise(String::format("[Value error] %s options: the only key is \"print\"", fn), 0);
			if (!v.is_bool()) iso.raise(String::format("[Type error] %s: \"print\" must be true or false", fn), 0);
			print = v.to<bool>();
		}
		return print;
	};
	auto string_list_of = [](const std::vector<String> &v) {
		List out;
		for (auto &s : v) out.append(Variant::make(s));
		return out;
	};
	auto compare_models = [&rt, key, string_list_of](Isolate &iso, const std::vector<const Model *> &models, bool print) -> Table {
		// REML and GCV fits that must be fitted by ML to be compared: this can take long, so say it before.
		const auto refits = stats::models_to_refit(models);
		for (size_t k = 0; k < refits.size(); k++)
		{
			print_notice(iso, String::format("compare: refitting model %d by maximum likelihood (ML) for the comparison (%d of %d)...",
			                                 refits[k] + 1, int(k) + 1, int(refits.size())));
			stats::ml_refit_for_comparison(*models[size_t(refits[k])]);
		}
		auto text = stats::format_comparison_text(models); // checks the estimation methods and the data
		if (print) rt.print(std::string(text.data()));
		Table out;
		if (models[0]->is_bayesian())
		{
			auto r = stats::bayesian_compare(models);
			auto n = intptr_t(r.rows.size());
			auto ds = Dataset::create_empty(n);
			std::vector<double> c[8];
			for (auto &row : r.rows)
			{
				c[0].push_back(row.original_index + 1); c[1].push_back(row.npar); c[2].push_back(row.loglik);
				c[3].push_back(row.log_marginal); c[4].push_back(row.waic); c[5].push_back(row.p_waic);
				c[6].push_back(row.loo_ic); c[7].push_back(row.p_loo);
			}
			const char *names[8] = { "Model", "npar", "logLik", "log marginal", "WAIC", "p_WAIC", "LOO-IC", "p_LOO" };
			for (int j = 0; j < 8; j++) ds->add_numeric_column(String(names[j]), c[j]);
			ds->set_label(String("compare: models"), false);
			auto np = intptr_t(r.pairs.size());
			auto pairs = Dataset::create_empty(np);
			std::vector<double> p[8];
			for (auto &pr : r.pairs)
			{
				p[0].push_back(r.rows[size_t(pr.index_a)].original_index + 1);
				p[1].push_back(r.rows[size_t(pr.index_b)].original_index + 1);
				p[2].push_back(pr.delta_waic); p[3].push_back(pr.se_diff); p[4].push_back(pr.delta_loo);
				p[5].push_back(pr.se_loo_diff); p[6].push_back(pr.log_bf); p[7].push_back(pr.se_log_bf);
			}
			const char *pnames[8] = { "Model A", "Model B", "dWAIC", "SE dWAIC", "dLOO-IC", "SE dLOO-IC", "log BF", "SE log BF" };
			for (int j = 0; j < 8; j++) pairs->add_numeric_column(String(pnames[j]), p[j]);
			pairs->set_label(String("compare: pairs"), false);
			out.set(key("models"), Variant::make(ds));
			out.set(key("pairs"), Variant::make(pairs));
			out.set(key("notes"), Variant::make(string_list_of(r.notes)));
			out.set(key("warnings"), Variant::make(string_list_of(r.warnings)));
		}
		else
		{
			auto r = stats::anova_compare(models);
			auto n = intptr_t(r.rows.size());
			auto ds = Dataset::create_empty(n);
			bool scores = std::any_of(r.rows.begin(), r.rows.end(), [](const stats::AnovaRow &row) { return std::isfinite(row.ml_score); });
			std::vector<double> c[8];
			for (auto &row : r.rows)
			{
				c[0].push_back(row.original_index + 1); c[1].push_back(row.npar); c[2].push_back(row.loglik);
				c[3].push_back(row.aic); c[4].push_back(row.bic); c[5].push_back(row.deviance);
				c[6].push_back(row.ml_score); c[7].push_back(row.ml_df);
			}
			const char *names[8] = { "Model", "npar", "logLik", "AIC", "BIC", "deviance", "ML score", "ML df" };
			for (int j = 0; j < (scores ? 8 : 6); j++) ds->add_numeric_column(String(names[j]), c[j]);
			ds->set_label(String("compare: models"), false);
			std::vector<double> t[5];
			for (auto &pr : r.pairs)
			{
				if (pr.status != stats::LrtStatus::Tested) continue;
				t[0].push_back(r.rows[size_t(pr.index_b)].original_index + 1);
				t[1].push_back(r.rows[size_t(pr.index_a)].original_index + 1);
				t[2].push_back(pr.df_diff); t[3].push_back(pr.chisq); t[4].push_back(pr.p_value);
			}
			auto tests = Dataset::create_empty(intptr_t(t[0].size()));
			const char *tnames[5] = { "Larger", "Smaller", "df", "Chisq", "p" };
			for (int j = 0; j < 5; j++) tests->add_numeric_column(String(tnames[j]), t[j]);
			tests->set_label(String("compare: tests"), false);
			out.set(key("models"), Variant::make(ds));
			out.set(key("tests"), Variant::make(tests));
			out.set(key("notes"), Variant::make(string_list_of(r.notes)));
			out.set(key("warnings"), Variant::make(string_list_of(r.warnings)));
		}
		return out;
	};
	auto models_of = [](Isolate &iso, const List &items) -> std::vector<const Model *> {
		std::vector<const Model *> models;
		for (intptr_t n = 1; n <= items.size(); n++)
		{
			try { models.push_back(items.get(n).to<Handle<Model>>().get()); }
			catch (std::exception &) { iso.raise(String::format("[Type error] compare: item %ld of the list is not a model", (long) n), 0); }
		}
		if (models.size() < 2) iso.raise(String("[Value error] compare: at least two models are needed"), 0);
		return models;
	};
	rt.add_function("compare", [compare_models](Isolate &iso, const Model &m1, const Model &m2) -> Table {
		return guarded(iso, [&] { return compare_models(iso, { &m1, &m2 }, false); });
	});
	rt.add_function("compare", [compare_models, print_option](Isolate &iso, const Model &m1, const Model &m2,
	                                                          const Table &options) -> Table {
		bool print = print_option(iso, options, "compare");
		return guarded(iso, [&] { return compare_models(iso, { &m1, &m2 }, print); });
	});
	rt.add_function("compare", [compare_models, models_of](Isolate &iso, const List &items) -> Table {
		auto models = models_of(iso, items);
		return guarded(iso, [&] { return compare_models(iso, models, false); });
	});
	rt.add_function("compare", [compare_models, models_of, print_option](Isolate &iso, const List &items,
	                                                                     const Table &options) -> Table {
		auto models = models_of(iso, items);
		bool print = print_option(iso, options, "compare");
		return guarded(iso, [&] { return compare_models(iso, models, print); });
	});

	// ── Diagnostic Laplace-NLL evaluation ───────────────────────────
	//
	// `evaluate(model)`               re-evaluate at the fitted point.
	// `evaluate(model, opts_table)`   evaluate at a user-supplied point
	//   (beta / Sigma / sigma / nu / theta_nb / phi / u / refit_u).
	// Returns a Table:
	//   { loglik, laplace_nll, cond_nll, prior_nll, log_det_Huu,
	//     const_term, reml_term, u, u_refit }

	auto build_eval_table = [key](Isolate &iso, const stats::EvaluationResult &result) -> Table {
		if (!result.ok) {
			iso.raise(String::format("evaluate(): %s", result.error.data()), 0);
		}
		Table out;
		// A model fitted by quadrature of the likelihood: the value of its rule.
		out.set(key("loglik"), Variant::make(std::isfinite(result.quadrature_nll) ? -result.quadrature_nll : -result.laplace_nll));
		out.set(key("laplace_nll"), Variant::make(result.laplace_nll));
		out.set(key("cond_nll"),    Variant::make(result.cond_nll));
		out.set(key("prior_nll"),   Variant::make(result.prior_nll));
		out.set(key("log_det_Huu"), Variant::make(result.log_det_Huu));
		out.set(key("const_term"),  Variant::make(result.const_term));
		out.set(key("reml_term"),   Variant::make(result.reml_term));
		out.set(key("u_refit"),     Variant::make(result.u_refit));
		out.set(key("laplace_method"), Variant::make(result.laplace_method));

		List u_items;
		for (intptr_t k = 0; k < result.u_used.size(); k++) {
			u_items.append(Variant::make(result.u_used.data()[k]));
		}
		out.set(key("u"), Variant::make(u_items));
		return out;
	};

	rt.add_function("evaluate", [build_eval_table](Isolate &iso, const Model &model) -> Table {
		stats::EvaluationOverrides ov;
		auto result = guarded(iso, [&] { return stats::evaluate_at(model, ov); });
		return build_eval_table(iso, result);
	});

	rt.add_function("evaluate", [build_eval_table, key](Isolate &iso, const Model &model, const Table &table) -> Table {
		// Storage outlasts evaluate_at — declared up front so override
		// pointers in `ov` stay valid until the call returns.
		Array<double> beta_arr;
		Array<double> u_arr;
		std::vector<Array<double>> sigma_vec;

		stats::EvaluationOverrides ov;

		return guarded(iso, [&] {
			// beta
			if (auto v = table.get(key("beta")); !v.is_null()) {
				auto lst = v.to<List>();
				beta_arr = Array<double>(lst.size(), 0.0);
				for (intptr_t k = 1; k <= lst.size(); k++) {
					beta_arr[k - 1] = lst.get(k).to<double>();
				}
				ov.beta = &beta_arr;
			}
			// Sigma: List of numeric matrices, one per RE group
			if (auto v = table.get(key("Sigma")); !v.is_null()) {
				auto lst = v.to<List>();
				sigma_vec.reserve(lst.size());
				for (intptr_t k = 1; k <= lst.size(); k++) {
					sigma_vec.push_back(to_array_double(lst.get(k).to<NumArray>()));
				}
				ov.Sigma = &sigma_vec;
			}
			// Scalar dispersion overrides
			if (auto v = table.get(key("sigma")); !v.is_null()) {
				ov.has_sigma = true;
				ov.sigma_val = v.to<double>();
			}
			if (auto v = table.get(key("nu")); !v.is_null()) {
				ov.has_nu = true;
				ov.nu_val = v.to<double>();
			}
			if (auto v = table.get(key("theta_nb")); !v.is_null()) {
				ov.has_theta_nb = true;
				ov.theta_nb_val = v.to<double>();
			}
			if (auto v = table.get(key("phi")); !v.is_null()) {
				ov.has_phi = true;
				ov.phi_val = v.to<double>();
			}
			// u
			if (auto v = table.get(key("u")); !v.is_null()) {
				auto lst = v.to<List>();
				u_arr = Array<double>(lst.size(), 0.0);
				for (intptr_t k = 1; k <= lst.size(); k++) {
					u_arr[k - 1] = lst.get(k).to<double>();
				}
				ov.u = &u_arr;
			}
			// refit_u
			if (auto v = table.get(key("refit_u")); !v.is_null()) {
				ov.refit_u = v.to<bool>();
			}

			auto result = stats::evaluate_at(model, ov);
			return build_eval_table(iso, result);
		});
	});

	// ── Diagnostic polish ──────────────────────────────────────────
	//
	// `polish(model)` re-runs the Student-t outer optimization from the
	// model's converged σ and ν with tighter tolerances; returns a Table
	// { delta, loglik, ok, message }. Only meaningful for Student-t.

	rt.add_function("polish", [key](const Model &model) -> Table {
		Table out;
		auto set = [&out, key](const char *k, Variant v) { out.set(key(k), std::move(v)); };

		if (model.family != "student") {
			set("ok", Variant::make(false));
			set("delta", Variant::make(0.0));
			set("loglik", Variant::make(model.loglik));
			set("message", Variant::make(String("polish() is only meaningful for "
			                                    "Student-t models in the current "
			                                    "iteration.")));
			return out;
		}

		if (model.X.empty() || model.y.empty()) {
			set("ok", Variant::make(false));
			set("delta", Variant::make(0.0));
			set("loglik", Variant::make(model.loglik));
			set("message", Variant::make(String("polish() requires a model with "
			                                    "stored X and y.")));
			return out;
		}

		// Reconstruct GroupingInfo from model.random_effects.
		std::vector<stats::GroupingInfo> groups;
		bool re_info_ok = true;
		for (intptr_t g = 0; g < model.random_effects.size(); g++) {
			auto &re = model.random_effects[g];
			if (re.indices.empty() || re.Z_design.empty()) {
				re_info_ok = false;
				break;
			}
			stats::GroupingInfo gi;
			gi.name = re.group_name;
			gi.levels = re.level_names;
			gi.indices = re.indices;
			gi.nlevels = re.nlevels;
			gi.nterms = re.nterms;
			gi.term_names = re.term_names;
			gi.Z_design = re.Z_design;
			groups.push_back(std::move(gi));
		}
		if (!re_info_ok) {
			set("ok", Variant::make(false));
			set("delta", Variant::make(0.0));
			set("loglik", Variant::make(model.loglik));
			set("message", Variant::make(String("polish() requires a model fitted "
			                                    "in the current session (Z design "
			                                    "info is not serialized to file).")));
			return out;
		}

		auto fam = stats::Family::student(model.sigma, model.nu);
		stats::FitOptions opts;
		opts.n_starts = 1;     // No multi-start; polish only.
		opts.polish = true;

		// Drive starting σ and ν from the converged values via overrides.
		stats::InitOverrides ov;
		ov.has_sigma_init = true;  ov.sigma_init = model.sigma;
		ov.has_nu_init    = true;  ov.nu_init    = model.nu;
		ov.tight_tolerance = true;

		try {
			auto polished = stats::mixed_model(model.y, model.X, groups, fam,
			                                    nullptr, nullptr, nullptr,
			                                    200, model.offset, &ov);

			double original_ll = model.loglik;
			double polished_ll = polished.loglik;
			double delta = polished_ll - original_ll;
			bool converged = polished.converged
			                 && std::isfinite(polished_ll);

			set("ok", Variant::make(converged));
			set("delta", Variant::make(delta));
			set("loglik", Variant::make(polished_ll));

			String msg;
			if (converged) {
				msg.append(String::format(
					"Polish: ΔlogLik = %+.4f (original %.4f → polished %.4f). ",
					delta, original_ll, polished_ll));
				if (delta > 0.5) {
					msg.append(Substring("Significant improvement: original "
					                     "convergence was likely FD-gradient-"
					                     "noise-limited."));
				} else if (delta > 0.05) {
					msg.append(Substring("Modest improvement: minor FD-noise "
					                     "effect on convergence."));
				} else {
					msg.append(Substring("No meaningful improvement: optimum "
					                     "is at the function-value precision "
					                     "floor."));
				}
			} else {
				msg.append(Substring("Polish optimization did not converge."));
			}
			set("message", Variant::make(msg));
		}
		catch (std::exception &e) {
			set("ok", Variant::make(false));
			set("delta", Variant::make(0.0));
			set("loglik", Variant::make(model.loglik));
			String msg("Polish failed: ");
			msg.append(Substring(e.what()));
			set("message", Variant::make(msg));
		}

		return out;
	});

	// ── Diagnostic Phase 2 retry ──────────────────────────────────
	//
	// `try_phase2(model)` re-fits the same Student-t model with Phase 2
	// (joint β + θ + σ + ν optimization) enabled; returns a Table
	// { ok, delta, loglik, message }.

	rt.add_function("try_phase2", [key](const Model &model) -> Table {
		Table out;
		auto set = [&out, key](const char *k, Variant v) { out.set(key(k), std::move(v)); };

		if (model.family != "student") {
			set("ok", Variant::make(false));
			set("delta", Variant::make(0.0));
			set("loglik", Variant::make(model.loglik));
			set("message", Variant::make(String("try_phase2() applies only to "
			                                    "Student-t models.")));
			return out;
		}

		if (model.X.empty() || model.y.empty()) {
			set("ok", Variant::make(false));
			set("delta", Variant::make(0.0));
			set("loglik", Variant::make(model.loglik));
			set("message", Variant::make(String("try_phase2() requires a model "
			                                    "with stored X and y.")));
			return out;
		}

		std::vector<stats::GroupingInfo> groups;
		bool re_info_ok = true;
		for (intptr_t g = 0; g < model.random_effects.size(); g++) {
			auto &re = model.random_effects[g];
			if (re.indices.empty() || re.Z_design.empty()) {
				re_info_ok = false;
				break;
			}
			stats::GroupingInfo gi;
			gi.name = re.group_name;
			gi.levels = re.level_names;
			gi.indices = re.indices;
			gi.nlevels = re.nlevels;
			gi.nterms = re.nterms;
			gi.term_names = re.term_names;
			gi.Z_design = re.Z_design;
			groups.push_back(std::move(gi));
		}
		if (!re_info_ok) {
			set("ok", Variant::make(false));
			set("delta", Variant::make(0.0));
			set("loglik", Variant::make(model.loglik));
			set("message", Variant::make(String("try_phase2() requires a model "
			                                    "fitted in the current session.")));
			return out;
		}

		auto fam = stats::Family::student(model.sigma, model.nu);

		stats::InitOverrides ov;
		ov.has_sigma_init  = true;  ov.sigma_init = model.sigma;
		ov.has_nu_init     = true;  ov.nu_init    = model.nu;
		ov.phase2_student  = true;

		try {
			auto refit = stats::mixed_model(model.y, model.X, groups, fam,
			                                 nullptr, nullptr, nullptr,
			                                 200, model.offset, &ov);

			double original_ll = model.loglik;
			double new_ll = refit.loglik;
			double delta = new_ll - original_ll;
			bool ok = refit.converged && std::isfinite(new_ll);

			set("ok", Variant::make(ok));
			set("delta", Variant::make(delta));
			set("loglik", Variant::make(new_ll));

			String msg;
			if (ok) {
				msg.append(String::format(
					"Phase 2: ΔlogLik = %+.4f (original %.4f → Phase 2 %.4f). ",
					delta, original_ll, new_ll));
				if (delta > 1.0) {
					msg.append(Substring("Significant improvement: Phase 2 "
					                     "joint optimization closes a real gap "
					                     "left by Phase 1 profiling."));
				} else if (delta > 0.05) {
					msg.append(Substring("Modest improvement."));
				} else if (delta > -0.05) {
					msg.append(Substring("No meaningful change: Phase 1 "
					                     "profiling was already at the joint "
					                     "optimum."));
				} else {
					msg.append(Substring("Phase 2 produced a worse fit, "
					                     "likely due to σ-ν correlation "
					                     "destabilizing the joint Hessian. "
					                     "Phase 1 result kept."));
				}
			} else {
				msg.append(Substring("Phase 2 did not converge. The σ-ν "
				                     "correlation in this dataset makes the "
				                     "joint optimization unstable; Phase 1 "
				                     "result was the right choice."));
			}
			set("message", Variant::make(msg));
		}
		catch (std::exception &e) {
			set("ok", Variant::make(false));
			set("delta", Variant::make(0.0));
			set("loglik", Variant::make(model.loglik));
			String msg("Phase 2 attempt failed: ");
			msg.append(Substring(e.what()));
			set("message", Variant::make(msg));
		}

		return out;
	});

	// ── predict() ───────────────────────────────────────────────────────
	//
	// `predict(model)`                 at training rows (in-session only).
	// `predict(model, newdata)`        at the rows of newdata (echoes columns).
	// `predict(model, newdata, opts)`  opts: scale / bare / ci_level / re_form / re_smooths.
	// Adds "Fit", "SE fit", "CI lower", "CI upper" columns; registers the
	// result Dataset under the project's Data folder.

	auto build_predict_options = [](const Table &opts_tbl) -> stats::PredictOptions {
		stats::PredictOptions opts;
		List names = opts_tbl.keys();
		for (intptr_t i = 1; i <= names.size(); i++)
		{
			Variant k = names.get(i);
			String name = k.is<String>() ? k.to<String>() : String();
			Variant v = opts_tbl.get(k);
			if (name == "scale") opts.scale = v.to<String>();
			else if (name == "bare") opts.bare = v.to<bool>();
			else if (name == "ci_level") opts.ci_level = v.to<double>();
			else if (name == "re_form") opts.re_form = v.to<String>();
			else if (name == "re_smooths") opts.re_smooths = v.to<String>();
			else throw error("predict options: unknown key \"%\". Supported keys: \"scale\", \"bare\", \"ci_level\", "
			                 "\"re_form\", \"re_smooths\"", name);
		}
		return opts;
	};

	// Append the four prediction columns to a Dataset (which already has
	// row_count() == result.fit.size() rows).
	auto append_prediction_columns = [](Dataset &ds, const stats::PredictResult &result)
	{
		intptr_t n = result.fit.size();
		std::vector<double> fit(n), se(n), lo(n), hi(n);
		for (intptr_t i = 0; i < n; i++) {
			fit[(size_t) i] = result.fit.data()[i];
			se [(size_t) i] = result.se_fit.data()[i];
			lo [(size_t) i] = result.ci_lower.data()[i];
			hi [(size_t) i] = result.ci_upper.data()[i];
		}
		ds.add_numeric_column(String("Fit"),      fit);
		ds.add_numeric_column(String("SE fit"),   se);
		ds.add_numeric_column(String("CI lower"), lo);
		ds.add_numeric_column(String("CI upper"), hi);
	};

	// The fit's warning, printed with a prediction of a fit whose standard
	// errors may not be meaningful (audit A7-F10).
	auto print_fit_warning = [](Isolate &iso, const Model &model) {
		String w = stats::posthoc_fit_warning(model);
		if (w.empty()) return;
		w.append("\n");
		iso.write_output(std::string_view(w.data(), (size_t) w.size()));
	};
	// The prediction's own note (rows of a by-factor level not seen in the fit).
	auto print_predict_note = [](Isolate &iso, const stats::PredictResult &result) {
		if (result.note.empty()) return;
		String w = result.note;
		w.append("\n");
		iso.write_output(std::string_view(w.data(), (size_t) w.size()));
	};

	auto register_result_dataset = [](Handle<Dataset> ds, const String &label)
	{
		ds->set_label(label, false);
		auto parent = Project::get()->data().get();
		parent->append(ds, false);
		return ds;
	};

	rt.add_function("predict",
	                [append_prediction_columns, register_result_dataset, print_fit_warning](Isolate &iso, const Model &model) -> Handle<Dataset> {
		return guarded(iso, [&] {
			stats::PredictOptions opts;
			auto result = stats::predict_at_training(model, opts);
			if (!result.ok) throw error("predict(): %", result.error);
			print_fit_warning(iso, model);

			auto ds = Dataset::create_empty(result.fit.size());
			append_prediction_columns(*ds, result);
			return register_result_dataset(std::move(ds), String("predict(model)"));
		});
	});
	rt.add_function("predict",
	                [append_prediction_columns, register_result_dataset, print_fit_warning, print_predict_note](Isolate &iso, const Model &model,
	                                                                     Dataset &newdata) -> Handle<Dataset> {
		return guarded(iso, [&] {
			newdata.open(); // a file that has not been used yet has no column
			stats::PredictOptions opts;
			auto result = stats::predict_at(model, newdata, opts);
			if (!result.ok) throw error("predict(): %", result.error);
			print_fit_warning(iso, model);
			print_predict_note(iso, result);

			// bare=false (default): clone newdata to echo all input columns,
			// then append predictions. The copy constructor leaves m_loaded
			// at the default false; mark_loaded() prevents .ncol / .nrow
			// access from triggering a spurious load().
			auto ds = Handle<Dataset>::make(newdata);
			ds->mark_loaded();
			append_prediction_columns(*ds, result);
			return register_result_dataset(std::move(ds), String("predict(model, newdata)"));
		});
	});
	rt.add_function("predict",
	                [build_predict_options, append_prediction_columns, register_result_dataset, print_fit_warning,
	                 print_predict_note]
	                (Isolate &iso, const Model &model, Dataset &newdata, const Table &opts_tbl) -> Handle<Dataset> {
		return guarded(iso, [&] {
			newdata.open();
			auto opts = build_predict_options(opts_tbl);
			auto result = stats::predict_at(model, newdata, opts);
			if (!result.ok) throw error("predict(): %", result.error);
			print_fit_warning(iso, model);
			print_predict_note(iso, result);

			Handle<Dataset> ds;
			if (opts.bare) {
				ds = Dataset::create_empty(result.fit.size());
			} else {
				ds = Handle<Dataset>::make(newdata);
				ds->mark_loaded();
			}
			append_prediction_columns(*ds, result);
			return register_result_dataset(std::move(ds), String("predict(model, newdata)"));
		});
	});

	// ── Cell and column access ──────────────────────────────────
	//
	// A column is given by its number (1-based, negative from the end) or its name, in every function.
	// A cell has the type of its column: a number (null when missing) in a numeric
	// column, true or false in a boolean column, a string otherwise.

	auto column_arg = [](DataTable &table, const Variant &col, const char *fn) -> intptr_t {
		table.open();
		auto n = table.column_count();
		if (col.is<String>())
		{
			auto name = col.to<String>();
			intptr_t j = table.find_column(name);
			if (j < 0) throw error("%: no column named \"%\"", fn, name);
			return j;
		}
		if (col.is_number())
		{
			double x = col.to<double>();
			auto i = (intptr_t) x;
			if (x != double(i) || i == 0 || i > n || i < -n) {
				throw error("%: column % is out of range (the table has % columns)", fn, col.to<double>(), n);
			}
			return i > 0 ? i - 1 : n + i;
		}
		throw error("%: a column is given by its number or its name", fn);
	};

	// The type of column j: from the dataset's column types; in a concordance, numeric columns are those whose cells
	// hold numbers (times, durations, measurements, numeric aux columns).
	enum class ColumnKind { Numeric, Boolean, Text };
	auto column_kind = [](DataTable &table, intptr_t j) -> ColumnKind {
		if (table.is<Dataset>())
		{
			auto &ds = static_cast<Dataset &>(table);
			if (ds.is_numeric(j)) return ColumnKind::Numeric;
			if (ds.is_boolean(j)) return ColumnKind::Boolean;
			return ColumnKind::Text;
		}
		if (table.is<Concordance>() && table.row_count() > 0)
		{
			double x;
			if (static_cast<Concordance &>(table).numeric_cell(0, j, x)) return ColumnKind::Numeric;
		}
		return ColumnKind::Text;
	};
	auto row_arg = [](DataTable &table, intptr_t i, const char *fn) -> intptr_t {
		auto n = table.row_count();
		if (i == 0 || i > n || i < -n) throw error("%: row % is out of range (the table has % rows)", fn, i, n);
		return i > 0 ? i - 1 : n + i;
	};

	auto read_cell = [column_kind](DataTable &table, intptr_t i, intptr_t j) -> Variant {
		switch (column_kind(table, j))
		{
			case ColumnKind::Numeric:
			{
				double x = table.get_number(i, j);
				return std::isnan(x) ? Variant() : Variant::make(x);
			}
			case ColumnKind::Boolean:
				return Variant::make(table.get_cell(i, j) == "true");
			default:
				return Variant::make(table.get_cell(i, j));
		}
	};
	// The value may be a string (read as the column's type), a number, a boolean, or null (a missing value).
	auto write_cell = [](DataTable &table, intptr_t i, intptr_t j, const Variant &value, const char *fn) {
		String text;
		if (value.is_null()) text = String("nan");
		else if (value.is_bool()) text = String(value.to<bool>() ? "true" : "false");
		else if (value.is_int()) text = String::convert(intptr_t(value.to<int64_t>()));
		else if (value.is_number()) text = String::format("%.17g", value.to<double>());
		else if (value.is<String>()) text = value.to<String>();
		else throw error("%: the value must be a string, a number, a boolean or null", fn);
		table.set_cell(i, j, text);
		table.set_content_modified(true); // saved with the project, as after the other functions
	};
	// The cells of column j in these rows. A numeric column is an Array (NaN where a value is missing); any other column a
	// List of its cells as strings.
	auto read_column = [column_kind](DataTable &table, const std::vector<int> &rows, intptr_t j) -> Variant {
		if (column_kind(table, j) == ColumnKind::Numeric)
		{
			NumArray result = NumArray::make_1d(intptr_t(rows.size()));
			double *d = result.detach();
			for (int i : rows) *d++ = table.get_number(i, j);
			return Variant::make(result);
		}
		List items;
		for (int i : rows) items.append(Variant::make(table.get_cell(i, j)));
		return Variant::make(items);
	};

	rt.add_function("get_cell", [column_arg, row_arg, read_cell](Isolate &iso, DataTable &table, intptr_t i,
	                                                             const Variant &col) -> Variant {
		return guarded(iso, [&] {
			table.open();
			auto j = column_arg(table, col, "get_cell");
			return read_cell(table, row_arg(table, i, "get_cell"), j);
		});
	});
	rt.add_function("set_cell", [column_arg, row_arg, write_cell](Isolate &iso, DataTable &table, intptr_t i,
	                                                              const Variant &col, const Variant &value) {
		guarded(iso, [&] {
			table.open();
			auto j = column_arg(table, col, "set_cell");
			write_cell(table, row_arg(table, i, "set_cell"), j, value, "set_cell");
			return 0;
		});
	});

	// ── Brackets: table[row, column] ────────────────────────────
	//
	// The row is a number or a slice; the column a number, a name, a slice, or a list of numbers and names. One row and
	// one column give a cell, as get_cell(); several rows of one column, its values, as get_column(). Any other selection
	// is a new table, which is not added to the project (subset() and filter() do it): a concordance stays a concordance
	// with `:` for the columns, and gives a dataset otherwise, since its columns follow from its matches.
	auto index_row = [row_arg](DataTable &table, const IndexAxis &axis) -> intptr_t {
		if (axis.index.is<List>()) {
			throw error("data table: a row is given by its number or a slice; use subset() for a list of rows");
		}
		if (!axis.index.is_int()) throw error("data table: a row is given by its number or a slice");
		return row_arg(table, intptr_t(axis.index.to<int64_t>()), "data table");
	};
	auto is_single_column = [](const IndexAxis &axis) -> bool {
		if (axis.is_slice || axis.index.is<List>()) return false;
		if (axis.index.is<String>() || (axis.index.is_number() && !axis.index.is_bool())) return true;
		throw error("data table: columns are given by a number, a name, a slice or a list of names");
	};
	auto slice_positions = []<class T>(const IndexAxis &axis, std::vector<T> &positions) {
		positions.reserve(size_t(axis.count));
		for (int64_t k = 0; k < axis.count; k++) positions.push_back(T(axis.first + k * axis.step));
	};
	rt.add_index<DataTable>(
		{ "rows", "columns" },
		"[Index error] a data table takes a row and a column, as in data[1, \"F1\"] or data[:, \"F1\"]",
		[](DataTable &table, int axis) -> int64_t {
			table.open();
			return axis == 0 ? table.row_count() : table.column_count();
		},
		[column_arg, read_cell, read_column, index_row, is_single_column, slice_positions]
		(DataTable &table, std::span<const IndexAxis> at) -> Variant {
			table.open();
			std::vector<int> rows;
			if (at[0].is_slice) slice_positions(at[0], rows);
			else rows.push_back(int(index_row(table, at[0])));

			if (is_single_column(at[1]))
			{
				auto j = column_arg(table, at[1].index, "data table");
				return at[0].is_slice ? read_column(table, rows, j) : read_cell(table, rows[0], j);
			}

			auto *conc = table.is<Concordance>() ? dynamic_cast<Concordance *>(&table) : nullptr;
			if (conc && at[1].is_full) return Variant::make(conc->subset(rows, table.label(), false));

			std::vector<intptr_t> columns;
			if (at[1].is_slice)
			{
				slice_positions(at[1], columns);
			}
			else
			{
				List names = at[1].index.to<List>();
				for (intptr_t k = 1; k <= names.size(); k++) columns.push_back(column_arg(table, names.get(k), "data table"));
			}
			if (columns.empty()) throw error("data table: no column is selected");
			if (conc) return Variant::make(conc->select(rows, columns, table.label()));
			return Variant::make(dynamic_cast<Dataset &>(table).select(rows, columns, table.label()));
		},
		[column_arg, write_cell, index_row, is_single_column]
		(DataTable &table, std::span<const IndexAxis> at, const Variant &value) {
			table.open();
			if (at[0].is_slice || !is_single_column(at[1])) {
				throw error("data table: only one cell can be modified at a time, as in data[1, \"F1\"] = 500");
			}
			auto j = column_arg(table, at[1].index, "data table");
			write_cell(table, index_row(table, at[0]), j, value, "data table");
		});

	rt.add_function("get_header", [column_arg](Isolate &iso, DataTable &table, const Variant &col) -> String {
		return guarded(iso, [&] {
			table.open();
			return table.get_header(column_arg(table, col, "get_header"));
		});
	});

	// Units: an empty unit removes it.
	rt.add_function("get_unit", [column_arg](Isolate &iso, DataTable &table, const Variant &col) -> String {
		return guarded(iso, [&] {
			table.open();
			return table.get_unit(column_arg(table, col, "get_unit"));
		});
	});
	rt.add_function("set_unit", [column_arg](Isolate &iso, DataTable &table, const Variant &col, const String &unit) {
		guarded(iso, [&] {
			table.open();
			table.set_unit(column_arg(table, col, "set_unit"), unit);
			return 0;
		});
	});

	// reset_unit(conc, col): the unit a concordance column has unless it was changed (from the query for measurement
	// columns), as "Reset unit" in the view.
	rt.add_function("reset_unit", [column_arg](Isolate &iso, Concordance &conc, const Variant &col) {
		guarded(iso, [&] {
			conc.open();
			auto j = column_arg(conc, col, "reset_unit");
			conc.set_unit(j, conc.default_unit(j));
			return 0;
		});
	});

	// A new text column, for recode() and format_column().
	auto add_text = [](DataTable &table, const String &name, const std::vector<String> &values, const char *fn) {
		if (name.empty()) throw error("%: the name of the new column is empty", fn);
		if (table.find_column(name) >= 0) throw error("%: the table already has a column named \"%\"", fn, name);
		if (table.is<Dataset>()) static_cast<Dataset &>(table).add_text_column(name, values);
		else if (table.is<Concordance>()) static_cast<Concordance &>(table).add_text_column(name, values);
		else throw error("%: unsupported table type", fn);
		Project::updated();
	};

	// recode(table, col, mapping, name): a new text column in which each value of `col` is replaced by its value in
	// `mapping` (a Table from old to new values, as strings); values the mapping does not list are kept. As "Recode
	// values" in the views.
	rt.add_function("recode", [column_arg, add_text](Isolate &iso, DataTable &table, const Variant &col, const Table &mapping,
	                                                 const String &name) {
		guarded(iso, [&] {
			table.open();
			auto j = column_arg(table, col, "recode");
			std::map<String, String> map;
			List keys = mapping.keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				auto v = mapping.get(k);
				if (!k.is<String>()) throw error("recode: the keys of the mapping must be strings (the values as shown in the table)");
				if (!v.is<String>()) throw error("recode: the new value of \"%\" must be a string", k.to<String>());
				map[k.to<String>()] = v.to<String>();
			}
			std::vector<String> values;
			values.reserve(size_t(table.row_count()));
			for (intptr_t i = 0; i < table.row_count(); i++)
			{
				auto cell = table.get_cell(i, j);
				auto it = map.find(cell);
				values.push_back(it == map.end() ? cell : it->second);
			}
			add_text(table, name, values, "recode");
			return 0;
		});
	});

	// format_column(table, template, columns, name): a new text column built from a template, as "Convert to text"
	// in the views: "%" is the value of the column (of the first one if there are several), "%1" to "%9" the value of
	// each column, "%%" a percent sign. `columns` is a column (number or name) or a List of them.
	rt.add_function("format_column", [column_arg, add_text](Isolate &iso, DataTable &table, const String &templ,
	                                                        const Variant &columns, const String &name) {
		guarded(iso, [&] {
			table.open();
			std::vector<intptr_t> cols;
			if (columns.is<List>())
			{
				auto list = columns.to<List>();
				for (intptr_t n = 1; n <= list.size(); n++) cols.push_back(column_arg(table, list.get(n), "format_column"));
			}
			else cols.push_back(column_arg(table, columns, "format_column"));
			if (cols.empty()) throw error("format_column: no column");
			if (cols.size() > 9) throw error("format_column: at most 9 columns");
			// Check the template once.
			std::string_view t = templ.view();
			for (size_t p = 0; p < t.size(); p++)
			{
				if (t[p] != '%' || p + 1 >= t.size()) continue;
				char c = t[p + 1];
				if (c >= '1' && c <= '9' && size_t(c - '0') > cols.size())
				{
					std::string placeholder{'%', c};
					throw error("format_column: the template uses % but there are % columns", String(placeholder), intptr_t(cols.size()));
				}
				if (c == '%' || (c >= '1' && c <= '9')) p++;
			}
			std::vector<String> values;
			values.reserve(size_t(table.row_count()));
			for (intptr_t i = 0; i < table.row_count(); i++)
			{
				std::string out;
				for (size_t p = 0; p < t.size(); p++)
				{
					if (t[p] != '%') { out += t[p]; continue; }
					char c = p + 1 < t.size() ? t[p + 1] : '\0';
					if (c == '%') { out += '%'; p++; }
					else if (c >= '1' && c <= '9') { auto v = table.get_cell(i, cols[size_t(c - '1')]); out.append(v.data(), size_t(v.size())); p++; }
					else { auto v = table.get_cell(i, cols[0]); out.append(v.data(), size_t(v.size())); }
				}
				values.push_back(String(out));
			}
			add_text(table, name, values, "format_column");
			return 0;
		});
	});

	// "numeric", "boolean" or "text".
	rt.add_function("get_column_type", [column_arg, column_kind](Isolate &iso, DataTable &table, const Variant &col) -> String {
		return guarded(iso, [&] {
			table.open();
			switch (column_kind(table, column_arg(table, col, "get_column_type")))
			{
				case ColumnKind::Numeric: return String("numeric");
				case ColumnKind::Boolean: return String("boolean");
				default: return String("text");
			}
		});
	});

	rt.add_function("get_column", [column_arg, read_column](Isolate &iso, DataTable &table, const Variant &col) -> Variant {
		return guarded(iso, [&] {
			table.open();
			auto j = column_arg(table, col, "get_column");
			std::vector<int> rows(static_cast<size_t>(table.row_count()));
			std::iota(rows.begin(), rows.end(), 0);
			return read_column(table, rows, j);
		});
	});

	// ── add_column(table, values, name) ─────────────────────────
	//
	// Not an overload of `append`: a generic has a single ref mask, and `append` takes its first argument by
	// reference, which these functions do not.

	rt.add_function("add_column",
	                [](Isolate &iso, DataTable &table, const List &list, const String &name) {
		guarded(iso, [&] {
			table.open();
			auto nrow = table.row_count();
			if (list.size() != nrow)
				throw error("add_column: list has % elements but table has % rows",
				            list.size(), nrow);

			// A List of numbers (null for a missing value) gives a numeric column, as in create_dataset; any other List
			// a text column, its items converted the way `print` and interpolation do.
			bool numeric = nrow > 0;
			for (intptr_t i = 1; i <= nrow && numeric; i++) {
				auto v = list.get(i);
				numeric = v.is_null() || (v.is_number() && !v.is_bool());
			}
			if (numeric)
			{
				std::vector<double> nums;
				nums.reserve((size_t)nrow);
				for (intptr_t i = 1; i <= nrow; i++) {
					auto v = list.get(i);
					nums.push_back(v.is_null() ? std::nan("") : v.to<double>());
				}
				if (table.is<Dataset>()) static_cast<Dataset &>(table).add_numeric_column(name, nums);
				else if (table.is<Concordance>()) static_cast<Concordance &>(table).add_numeric_column(name, nums);
				else throw error("add_column: unsupported table type");
				Project::updated();
				return 0;
			}

			std::vector<String> values;
			values.reserve((size_t)nrow);
			for (intptr_t i = 1; i <= nrow; i++)
				values.push_back(stringify(list.get(i).value()));

			if (table.is<Dataset>())
				static_cast<Dataset &>(table).add_text_column(name, values);
			else if (table.is<Concordance>())
				static_cast<Concordance &>(table).add_text_column(name, values);
			else
				throw error("add_column: unsupported table type");

			Project::updated();
			return 0;
		});
	});
	rt.add_function("add_column",
	                [](Isolate &iso, DataTable &table, const NumArray &arr, const String &name) {
		guarded(iso, [&] {
			table.open();
			auto nrow = table.row_count();
			if (arr.size() != nrow)
				throw error("add_column: array has % elements but table has % rows",
				            arr.size(), nrow);

			NumArray flat = arr.contiguous();
			const double *s = flat.data() + flat.offset();
			std::vector<double> values(s, s + flat.size());

			if (table.is<Dataset>())
				static_cast<Dataset &>(table).add_numeric_column(name, values);
			else if (table.is<Concordance>())
				static_cast<Concordance &>(table).add_numeric_column(name, values);
			else
				throw error("add_column: unsupported table type");

			Project::updated();
			return 0;
		});
	});

	// ── transform(table, formula, columns, name) ────────────────
	//
	// Add a numeric column computed from a formula over one to nine numeric columns (see FormulaEngine::parse_columns):
	// `columns` lists the columns of x, y, z (or x1 ... x9) by name or index; a single column can be given alone.

	auto transform = [](Isolate &iso, DataTable &table, const String &formula, const Array<intptr_t> &columns,
	                    const String &name) {
		guarded(iso, [&] {
			table.open();
			compute_formula_column(table, formula, columns, name);
			Project::updated();
		});
	};
	auto script_column = [column_arg](DataTable &table, const Variant &v) -> intptr_t {
		return column_arg(table, v, "transform"); // by number or name, with the messages of every column argument
	};
	rt.add_function("transform", [transform, script_column](Isolate &iso, DataTable &table, const String &formula,
	                                                        const List &list, const String &name) {
		Array<intptr_t> columns;
		guarded(iso, [&] {
			table.open();
			for (intptr_t k = 1; k <= list.size(); k++)
				columns.append(script_column(table, list.get(k)));
		});
		transform(iso, table, formula, columns, name);
	});
	rt.add_function("transform", [transform, script_column](Isolate &iso, DataTable &table, const String &formula,
	                                                        const String &column, const String &name) {
		Array<intptr_t> columns;
		guarded(iso, [&] {
			table.open();
			columns.append(script_column(table, Variant::make(column)));
		});
		transform(iso, table, formula, columns, name);
	});

	// ── create_dataset(names, columns [, label]) ───────────────
	//
	// A new dataset from columns computed in a script: `names` is a List of column names, `columns` a List of the
	// same length whose elements are Arrays (numeric columns) or Lists (numeric if every element is a number, text
	// otherwise), all of the same length. The dataset is added to the project's Data folder, in memory only.

	auto create_dataset = [](Isolate &iso, const List &names, const List &columns, const String &label) -> Handle<Dataset> {
		return guarded(iso, [&] {
			if (names.size() != columns.size())
				throw error("create_dataset: % names for % columns", names.size(), columns.size());
			if (names.size() == 0)
				throw error("create_dataset: a dataset needs at least one column");

			std::vector<String> headers;
			for (intptr_t j = 1; j <= names.size(); j++)
			{
				Variant v = names.get(j);
				if (!v.is<String>()) throw error("create_dataset: column names must be strings");
				String name = v.to<String>();
				if (name.empty()) throw error("create_dataset: column % has no name", j);
				for (auto &h : headers)
					if (h == name) throw error("create_dataset: two columns are named \"%\"", name);
				headers.push_back(name);
			}

			// Each column as numbers or as text.
			struct Column { bool numeric = true; std::vector<double> numbers; std::vector<String> texts; };
			std::vector<Column> cols;
			intptr_t nrow = -1;
			for (intptr_t j = 1; j <= columns.size(); j++)
			{
				Variant v = columns.get(j);
				Column col;
				if (v.is<List>())
				{
					List list = v.to<List>();
					for (intptr_t i = 1; i <= list.size(); i++)
					{
						Variant x = list.get(i);
						col.texts.push_back(stringify(x.value()));
						if (col.numeric && x.is_null())
						{
							col.numbers.push_back(std::nan("")); // null is a missing value, as in add_column
							continue;
						}
						if (col.numeric)
						{
							try { col.numbers.push_back(x.to<double>()); }
							catch (std::exception &) { col.numeric = false; }
							if (col.numeric && (x.is<String>() || x.is<bool>())) col.numeric = false;
						}
					}
				}
				else
				{
					if (!v.is<NumArray>())
						throw error("create_dataset: column \"%\" must be an Array or a List", headers[size_t(j - 1)]);
					NumArray flat = v.to<NumArray>().contiguous();
					const double *d = flat.data() + flat.offset();
					col.numbers.assign(d, d + flat.size());
				}
				intptr_t n = col.numeric ? (intptr_t) col.numbers.size() : (intptr_t) col.texts.size();
				if (nrow >= 0 && n != nrow)
					throw error("create_dataset: column \"%\" has % values, but column \"%\" has %",
					            headers[size_t(j - 1)], n, headers[0], nrow);
				nrow = n;
				cols.push_back(std::move(col));
			}

			auto ds = Dataset::create_empty(nrow);
			for (size_t j = 0; j < cols.size(); j++)
			{
				if (cols[j].numeric) ds->add_numeric_column(headers[j], cols[j].numbers);
				else ds->add_text_column(headers[j], cols[j].texts);
			}
			// Added to the project's Data folder, as the results of predict() and filter() are. It lives in memory: the
			// project does not save it (write it with to_csv() to keep it).
			ds->set_label(label, false);
			Project::get()->data()->append(ds, false);
			Project::updated();
			return ds;
		});
	};
	rt.add_function("create_dataset", [create_dataset](Isolate &iso, const List &names, const List &columns) -> Handle<Dataset> {
		return create_dataset(iso, names, columns, String("create_dataset"));
	});
	rt.add_function("create_dataset", [create_dataset, label_option](Isolate &iso, const List &names, const List &columns,
	                                                                 const Table &options) -> Handle<Dataset> {
		return create_dataset(iso, names, columns, label_option(iso, options, "create_dataset", String("create_dataset")));
	});

	// ── Table operations of the dataset and concordance views ───
	//
	// The operations of the views' menus, on the model functions they call. A column is given by its number (1-based,
	// negative from the end) or its name. In the long layout of a concordance, where a match spans several rows,
	// remove_rows() removes the match of each row given, as the view's "Remove match" does; subset() keeps the rows.


	// Rows as 0-based indices, sorted, without duplicates; with `matches`, the matches of those rows in a concordance.
	auto rows_arg = [](DataTable &table, const List &rows, const char *fn, bool matches) -> std::vector<int> {
		table.open();
		auto n = table.row_count();
		std::vector<int> result;
		result.reserve(size_t(rows.size()));
		auto *conc = table.is<Concordance>() ? dynamic_cast<Concordance *>(&table) : nullptr;
		for (intptr_t k = 1; k <= rows.size(); k++)
		{
			auto v = rows.get(k);
			double x = v.is_number() ? v.to<double>() : 0.5;
			auto i = (intptr_t) x;
			if (x != double(i) || i == 0 || i > n || i < -n) {
				throw error("%: row % is not a row of the table (the table has % rows)", fn,
				            v.is_number() ? String::convert(v.to<double>()) : String("?"), n);
			}
			intptr_t r = i > 0 ? i - 1 : n + i;
			if (matches && conc && conc->is_long_layout()) r = conc->match_for_row(r);
			result.push_back(int(r));
		}
		std::sort(result.begin(), result.end());
		result.erase(std::unique(result.begin(), result.end()), result.end());
		return result;
	};

	rt.add_function("remove_rows", [rows_arg](Isolate &iso, DataTable &table, const List &rows) {
		guarded(iso, [&] {
			auto indices = rows_arg(table, rows, "remove_rows", true);
			if (table.is<Dataset>())
			{
				auto &ds = dynamic_cast<Dataset &>(table);
				for (auto it = indices.rbegin(); it != indices.rend(); ++it) ds.remove_row(*it);
				ds.set_content_modified(true);
			}
			else
			{
				auto &conc = dynamic_cast<Concordance &>(table);
				for (auto it = indices.rbegin(); it != indices.rend(); ++it) conc.remove_match(*it);
				conc.modify();
			}
			Document::file_modified();
			return 0;
		});
	});

	rt.add_function("remove_column", [column_arg](Isolate &iso, DataTable &table, const Variant &col) {
		guarded(iso, [&] {
			auto j = column_arg(table, col, "remove_column");
			if (table.is<Dataset>())
			{
				auto &ds = dynamic_cast<Dataset &>(table);
				ds.remove_column(j);
				ds.set_content_modified(true);
			}
			else
			{
				auto &conc = dynamic_cast<Concordance &>(table);
				auto aux = conc.resolve_aux_column(j);
				if (aux < 0) {
					throw error("remove_column: only the columns added to a concordance can be removed, not \"%\"",
					            conc.get_header(j));
				}
				conc.remove_aux_column(aux);
			}
			Document::file_modified();
			return 0;
		});
	});

	rt.add_function("rename_column", [column_arg](Isolate &iso, DataTable &table, const Variant &col, const String &name) {
		guarded(iso, [&] {
			auto j = column_arg(table, col, "rename_column");
			if (name.empty()) throw error("rename_column: the new name is empty");
			if (table.is<Dataset>())
			{
				auto &ds = dynamic_cast<Dataset &>(table);
				ds.set_header(j, name);
				ds.set_content_modified(true);
			}
			else
			{
				// As the view does: a concordance column keeps its default name and gets an alias.
				auto &conc = dynamic_cast<Concordance &>(table);
				auto default_header = conc.get_default_header(j);
				if (name == default_header) {
					conc.clear_header_alias(default_header);
				}
				else {
					if (conc.has_column_named(name, j)) {
						throw error("rename_column: there is already a column named \"%\"", name);
					}
					conc.set_header_alias(default_header, name);
				}
			}
			Document::file_modified();
			return 0;
		});
	});

	auto dataset_only = [](DataTable &table, const char *fn) -> Dataset & {
		if (!table.is<Dataset>()) {
			throw error("%: a concordance's columns cannot be moved or duplicated (columns can be added with "
			            "add_column)", fn);
		}
		return dynamic_cast<Dataset &>(table);
	};

	rt.add_function("move_column", [column_arg, dataset_only](Isolate &iso, DataTable &table, const Variant &col,
	                                                          intptr_t position) {
		guarded(iso, [&] {
			auto &ds = dataset_only(table, "move_column");
			auto j = column_arg(table, col, "move_column");
			auto n = ds.column_count();
			if (position == 0 || position > n || position < -n) {
				throw error("move_column: position % is out of range (the table has % columns)", position, n);
			}
			intptr_t dest = position > 0 ? position - 1 : n + position;
			if (dest != j) ds.move_column(j, dest);
			ds.set_content_modified(true);
			Document::file_modified();
			return 0;
		});
	});

	rt.add_function("duplicate_column", [column_arg, dataset_only](Isolate &iso, DataTable &table, const Variant &col,
	                                                               const String &name) {
		guarded(iso, [&] {
			auto &ds = dataset_only(table, "duplicate_column");
			auto j = column_arg(table, col, "duplicate_column");
			ds.duplicate_column(j, j + 1, name);
			ds.set_content_modified(true);
			Document::file_modified();
			return 0;
		});
	});

	// A new table with the rows given, in the order of the table; added to the project as filter() results are.
	auto subset_rows = [rows_arg](DataTable &table, const List &rows, const String &label) -> Variant {
		auto indices = rows_arg(table, rows, "subset", false);
		Variant result;
		if (table.is<Dataset>()) result = Variant::make(dynamic_cast<Dataset &>(table).subset(indices, label));
		else result = Variant::make(dynamic_cast<Concordance &>(table).subset(indices, label));
		Project::updated();
		return result;
	};
	rt.add_function("subset", [subset_rows](Isolate &iso, DataTable &table, const List &rows) -> Variant {
		return guarded(iso, [&] { return subset_rows(table, rows, String("subset: ") + table.label()); });
	});
	rt.add_function("subset", [subset_rows, label_option](Isolate &iso, DataTable &table, const List &rows,
	                                                      const Table &options) -> Variant {
		auto label = label_option(iso, options, "subset", String("subset: ") + table.label());
		return guarded(iso, [&] { return subset_rows(table, rows, label); });
	});

	// Union, intersection and complement of two tables of the same kind (the view's Union... menu). The names are
	// those of the list functions: unite, intersect, subtract.
	enum class SetOp { Unite, Intersect, Complement };
	auto set_operation = [](DataTable &a, DataTable &b, const String &label, SetOp op, const char *fn) -> Variant {
		a.open();
		b.open();
		Variant result;
		if (a.is<Dataset>() && b.is<Dataset>())
		{
			auto &x = dynamic_cast<Dataset &>(a);
			auto &y = dynamic_cast<Dataset &>(b);
			if (op == SetOp::Unite) result = Variant::make(x.unite(y, label));
			else if (op == SetOp::Intersect) result = Variant::make(x.intersect(y, label));
			else result = Variant::make(x.complement(y, label));
		}
		else if (a.is<Concordance>() && b.is<Concordance>())
		{
			auto &x = dynamic_cast<Concordance &>(a);
			auto &y = dynamic_cast<Concordance &>(b);
			if (op == SetOp::Unite) result = Variant::make(x.unite(y, label));
			else if (op == SetOp::Intersect) result = Variant::make(x.intersect(y, label));
			else result = Variant::make(x.complement(y, label));
		}
		else
		{
			throw error("%: both tables must be datasets, or both concordances", fn);
		}
		Project::updated();
		return result;
	};
	struct SetOpName { const char *name; SetOp op; };
	for (auto entry : { SetOpName{ "unite", SetOp::Unite }, SetOpName{ "intersect", SetOp::Intersect },
	                    SetOpName{ "subtract", SetOp::Complement } })
	{
		auto op = entry.op;
		auto name = entry.name;
		rt.add_function(name, [set_operation, op, name](Isolate &iso, DataTable &a, DataTable &b) -> Variant {
			return guarded(iso, [&] {
				return set_operation(a, b, String(name) + ": " + a.label() + ", " + b.label(), op, name);
			});
		});
		rt.add_function(name, [set_operation, label_option, op, name](Isolate &iso, DataTable &a, DataTable &b,
		                                                              const Table &options) -> Variant {
			auto label = label_option(iso, options, name, String(name) + ": " + a.label() + ", " + b.label());
			return guarded(iso, [&] { return set_operation(a, b, label, op, name); });
		});
	}

	// Save a dataset (CSV or XLSX, according to the extension) or a concordance (.phon-conc) to its file, or to a new path: a
	// table that has no file yet (made by a script or a query) then joins the project's data, as with the view's Save as.
	auto save_table = [](DataTable &table, const String *path_arg) {
		table.open();
		auto *project = Project::get();
		bool is_new = !table.has_path();
		const String old_path = table.path();
		if (path_arg)
		{
			String path = *path_arg;
			Project::interpolate(path, project->directory());
			bool conc = table.is<Concordance>();
			if (conc && !path.ends_with(".phon-conc")) path.append(".phon-conc");
			if (!table.has_path() || path != table.path())
			{
				if (project->files().contains(path)) throw error("save: \"%\" is already a file of the project", path);
				table.set_path(path, true);
			}
		}
		else if (is_new)
		{
			throw error("save: the table has no file yet: give a path, e.g. save(table, \"%\")",
			            table.is<Concordance>() ? "results.phon-conc" : "results.xlsx");
		}
		// An XLSX file made by another program is never replaced: without a modification, there is nothing to save.
		auto *dataset = table.is<Dataset>() ? static_cast<Dataset *>(&table) : nullptr;
		if (dataset && !dataset->can_save_in_place())
		{
			if (dataset->data_modified())
				throw error("save: %, e.g. save(table, \"results.xlsx\")", dataset->save_in_place_error().what());
		}
		else
		{
			table.set_content_modified(true);
		}
		try
		{
			table.save();
		}
		catch (...)
		{
			table.set_path(old_path, false);
			throw;
		}

		if (is_new)
		{
			Handle<DataTable> handle(&table);
			bool listed = false;
			for (auto &node : *project->data()) {
				if (node.get() == &table) listed = true;
			}
			if (table.is<Concordance>()) project->remove_temp_concordance(handle_cast<Concordance>(handle));
			if (!listed) project->data()->append(handle, true);
			project->register_file(table.path(), handle);
		}
		else if (table.path() != old_path)
		{
			project->document_moved(old_path, handle_cast<Document>(Handle<DataTable>(&table)));
		}
		Project::updated();
	};
	rt.add_function("save", [save_table](Isolate &iso, DataTable &table) {
		guarded(iso, [&] { save_table(table, nullptr); return 0; });
	});
	rt.add_function("save", [save_table](Isolate &iso, DataTable &table, const String &path) {
		guarded(iso, [&] { save_table(table, &path); return 0; });
	});

	// ── Metric columns and vowel normalisation ──────────────────
	//
	// The Metric column and Normalise vowels dialogs of the dataset and concordance views, on the same functions.
	// Numbers are read with get_number (as stored, not rounded) and the result is appended as a numeric column.

	// One column, or a list of columns, each given by number or name.
	auto columns_arg = [column_arg](DataTable &table, const Variant &cols, const char *fn) -> std::vector<intptr_t> {
		std::vector<intptr_t> result;
		if (cols.is<List>())
		{
			List items = cols.to<List>();
			for (intptr_t k = 1; k <= items.size(); k++) result.push_back(column_arg(table, items.get(k), fn));
		}
		else
		{
			result.push_back(column_arg(table, cols, fn));
		}
		return result;
	};
	auto numeric_values = [](DataTable &table, intptr_t j, const char *fn) -> std::vector<double> {
		auto n = table.row_count();
		std::vector<double> values(static_cast<size_t>(n));
		bool any = false;
		for (intptr_t i = 0; i < n; i++)
		{
			values[size_t(i)] = table.get_number(i, j);
			if (std::isfinite(values[size_t(i)])) any = true;
		}
		if (!any && n > 0) throw error("%: column \"%\" is not numeric", fn, table.get_header(j));
		return values;
	};
	auto text_values = [](DataTable &table, const std::vector<intptr_t> &cols) -> std::vector<std::string> {
		std::vector<std::string> labels;
		if (cols.empty()) return labels;
		auto n = table.row_count();
		labels.resize(size_t(n));
		for (intptr_t i = 0; i < n; i++)
		{
			std::string key;
			for (auto j : cols)
			{
				auto cell = table.get_cell(i, j);
				if (j != cols.front()) key += '\x1f';   // no cell contains it: "a|b" and "c", "a" and "b|c" are different groups
				key.append(cell.data(), cell.size());
			}
			labels[size_t(i)] = std::move(key);
		}
		return labels;
	};
	auto append_numeric = [](DataTable &table, const String &name, const std::vector<double> &values) {
		if (table.is<Dataset>()) dynamic_cast<Dataset &>(table).add_numeric_column(name, values);
		else dynamic_cast<Concordance &>(table).add_numeric_column(name, values);
	};

	auto add_metric_column = [column_arg, columns_arg, numeric_values, text_values, append_numeric](
			DataTable &table, const Variant &cols, const String &metric_name, const String &name, const Table *options) {
		using M = stats::ColumnMetric;
		static const std::pair<const char *, M> metrics[] = {
			{ "zscore", M::ZScore }, { "modified_zscore", M::ModifiedZScore }, { "abs_zscore", M::AbsZScore },
			{ "abs_modified_zscore", M::AbsModifiedZScore }, { "percentile", M::Percentile },
			{ "euclidean", M::EuclideanDistance }, { "mahalanobis", M::MahalanobisDistance } };
		const M *metric = nullptr;
		for (auto &m : metrics) if (metric_name == m.first) metric = &m.second;
		if (!metric) {
			throw error("add_metric_column: unknown metric \"%\": expected \"zscore\", \"modified_zscore\", "
			            "\"abs_zscore\", \"abs_modified_zscore\", \"percentile\" (one column), \"euclidean\" or "
			            "\"mahalanobis\" (several columns)", metric_name);
		}

		std::vector<intptr_t> group_cols;
		if (options)
		{
			List keys = options->keys();
			for (intptr_t k = 1; k <= keys.size(); k++)
			{
				auto key = keys.get(k);
				if (!key.is<String>() || key.to<String>() != "groups") {
					throw error("add_metric_column options: the only key is \"groups\" (a column or a list of columns)");
				}
				group_cols = columns_arg(table, options->get(key), "add_metric_column");
			}
		}

		auto columns = columns_arg(table, cols, "add_metric_column");
		bool multi = stats::is_multivariate(*metric);
		if (multi && columns.size() < 2) throw error("add_metric_column: \"%\" needs at least two columns", metric_name);
		if (!multi && columns.size() != 1) throw error("add_metric_column: \"%\" takes one column", metric_name);
		table.check_new_column_names(Array<String>{ name }, "add_metric_column");

		auto groups = text_values(table, group_cols);
		std::vector<double> result;
		if (multi)
		{
			std::vector<std::vector<double>> data;
			for (auto j : columns) data.push_back(numeric_values(table, j, "add_metric_column"));
			result = stats::compute_multivariate_metric(data, groups, *metric);
		}
		else
		{
			result = stats::compute_column_metric(numeric_values(table, columns[0], "add_metric_column"), groups, *metric);
		}
		append_numeric(table, name, result);
		Project::updated();
	};
	rt.add_function("add_metric_column",
	                [add_metric_column](Isolate &iso, DataTable &table, const Variant &cols, const String &metric,
	                                    const String &name) {
		guarded(iso, [&] { table.open(); add_metric_column(table, cols, metric, name, nullptr); return 0; });
	});
	rt.add_function("add_metric_column",
	                [add_metric_column](Isolate &iso, DataTable &table, const Variant &cols, const String &metric,
	                                    const String &name, const Table &options) {
		guarded(iso, [&] { table.open(); add_metric_column(table, cols, metric, name, &options); return 0; });
	});

	// normalize_vowels(table, method, formants [, options]): options "speaker" (required), "vowel" (required by Watt &
	// Fabricius; gives each vowel the same weight with the other methods), "point_vowels" (Watt & Fabricius), "suffix" (the method's short name by default). Returns the names of the new columns.
	auto normalize_vowels = [column_arg, columns_arg, numeric_values, text_values, append_numeric](
			Isolate &iso, DataTable &table, const String &method_name, const Variant &formant_cols, const Table *options) -> List {
		VowelNormMethod method;
		if (method_name == "lobanov") method = VowelNormMethod::Lobanov;
		else if (method_name == "nearey1") method = VowelNormMethod::Nearey1;
		else if (method_name == "nearey2") method = VowelNormMethod::Nearey2;
		else if (method_name == "watt_fabricius") method = VowelNormMethod::WattFabricius;
		else throw error("normalize_vowels: unknown method \"%\": expected \"lobanov\", \"nearey1\", \"nearey2\" or "
		                 "\"watt_fabricius\"", method_name);

		std::vector<intptr_t> speaker, vowel;
		std::vector<String> point_vowels;
		String suffix(VowelNormalizer::method_suffix(method));
		if (options)
		{
			List keys = options->keys();
			for (intptr_t k = 1; k <= keys.size(); k++)
			{
				auto key = keys.get(k);
				String name = key.is<String>() ? key.to<String>() : String("?");
				auto v = options->get(key);
				if (name == "speaker") speaker = { column_arg(table, v, "normalize_vowels") };
				else if (name == "vowel") vowel = { column_arg(table, v, "normalize_vowels") };
				else if (name == "suffix") {
					if (!v.is<String>()) throw error("normalize_vowels: \"suffix\" must be a string");
					suffix = v.to<String>();
				}
				else if (name == "point_vowels") {
					List pv = v.is<List>() ? v.to<List>() : List();
					for (intptr_t i = 1; i <= pv.size(); i++) {
						if (pv.get(i).is<String>()) point_vowels.push_back(pv.get(i).to<String>());
					}
					if (point_vowels.size() != 2 || pv.size() != 2) {
						throw error("normalize_vowels: \"point_vowels\" must be the labels of /i/ and /a/, e.g. "
						            "[\"i\", \"a\"]");
					}
				}
				else throw error("normalize_vowels options: unknown key \"%\". Keys: \"speaker\", \"vowel\", "
				                 "\"point_vowels\", \"suffix\"", name);
			}
		}
		if (speaker.empty()) throw error("normalize_vowels: the option \"speaker\" (the speaker column) is required");
		bool wf = method == VowelNormMethod::WattFabricius;
		if (wf && vowel.empty()) throw error("normalize_vowels: Watt & Fabricius needs the option \"vowel\" (the vowel column)");
		if (!wf && !point_vowels.empty()) {
			throw error("normalize_vowels: \"point_vowels\" applies only to \"watt_fabricius\"");
		}
		if (wf && point_vowels.empty()) point_vowels = { String("i"), String("a") };

		auto cols = columns_arg(table, formant_cols, "normalize_vowels");
		if (wf && cols.size() != 2) throw error("normalize_vowels: Watt & Fabricius takes two formant columns (F1, F2)");

		Array<String> names;
		for (auto j : cols) names.append(table.get_header(j) + "_" + suffix);
		table.check_new_column_names(names, "normalize_vowels");

		std::vector<std::vector<double>> data;
		for (auto j : cols) data.push_back(numeric_values(table, j, "normalize_vowels"));
		std::vector<std::span<const double>> spans;
		for (auto &d : data) spans.emplace_back(d.data(), d.size());
		auto speakers = text_values(table, speaker);
		std::vector<std::string> vowels;
		if (!vowel.empty()) vowels = text_values(table, vowel);

		std::vector<std::vector<double>> result;
		switch (method)
		{
			case VowelNormMethod::Lobanov: result = VowelNormalizer::lobanov(spans, speakers, vowels); break;
			case VowelNormMethod::Nearey1: result = VowelNormalizer::nearey1(spans, speakers, vowels); break;
			case VowelNormMethod::Nearey2: result = VowelNormalizer::nearey2(spans, speakers, vowels); break;
			case VowelNormMethod::WattFabricius:
			{
				auto label = [](const String &s) { return std::string(s.data(), s.size()); };
				result = VowelNormalizer::watt_fabricius(spans, speakers, vowels, label(point_vowels[0]),
				                                         label(point_vowels[1]));
				break;
			}
		}
		List out;
		for (size_t f = 0; f < result.size(); f++)
		{
			append_numeric(table, names[intptr_t(f)], result[f]);
			out.append(Variant::make(names[intptr_t(f)]));
		}
		if (!wf)
		{
			auto warning = VowelNormalizer::missing_vowels_warning(spans, speakers, vowels);
			if (!warning.empty()) iso.write_output("Warning: " + warning + "\n");
		}
		Project::updated();
		return out;
	};
	rt.add_function("normalize_vowels",
	                [normalize_vowels](Isolate &iso, DataTable &table, const String &method, const Variant &formants,
	                                   const Table &options) -> List {
		return guarded(iso, [&] { table.open(); return normalize_vowels(iso, table, method, formants, &options); });
	});

	// hertz_to_semitones(table, columns [, options]): adds a column in semitones for each column of frequencies, and returns
	// their names. Options: "reference" (Hz, 100 by default; a table that gives the frequency of each group; or "median" for
	// that of each group), "groups" (a column or a list of columns, usually the gender or the speaker), "suffix" ("st").
	auto to_semitones = [columns_arg](DataTable &table, const Variant &cols, const Table *options) -> List {
		SemitoneReference reference;
		std::vector<intptr_t> groups;
		String suffix("st");
		const char *expected = "hertz_to_semitones: \"reference\" must be a frequency in Hz, a table with the frequency of "
		                       "each group, e.g. {\"F\": 150, \"M\": 100}, or \"median\"";
		if (options)
		{
			List keys = options->keys();
			for (intptr_t k = 1; k <= keys.size(); k++)
			{
				auto key = keys.get(k);
				String name = key.is<String>() ? key.to<String>() : String("?");
				auto v = options->get(key);
				if (name == "groups") groups = columns_arg(table, v, "hertz_to_semitones");
				else if (name == "suffix")
				{
					if (!v.is<String>()) throw error("hertz_to_semitones: \"suffix\" must be a string");
					suffix = v.to<String>();
				}
				else if (name == "reference")
				{
					if (v.is_number())
					{
						reference.value = v.to<double>();
					}
					else if (v.is<String>() && v.to<String>() == "median")
					{
						reference.kind = SemitoneReference::Kind::Median;
					}
					else if (v.is<Table>())
					{
						reference.kind = SemitoneReference::Kind::Groups;
						Table levels = v.to<Table>();
						List names = levels.keys();
						for (intptr_t i = 1; i <= names.size(); i++)
						{
							auto level = names.get(i);
							auto hz = levels.get(level);
							if (!level.is<String>() || !hz.is_number()) throw error(expected);
							String s = level.to<String>();
							reference.levels[std::string(s.data(), size_t(s.size()))] = hz.to<double>();
						}
					}
					else throw error(expected);
				}
				else throw error("hertz_to_semitones options: unknown key \"%\". Keys: \"reference\", \"groups\", "
				                 "\"suffix\"", name);
			}
		}
		if (reference.kind == SemitoneReference::Kind::Value && !groups.empty())
			throw error("hertz_to_semitones: \"groups\" applies only if \"reference\" is \"median\" or a table");

		List out;
		for (auto &name : add_semitone_columns(table, columns_arg(table, cols, "hertz_to_semitones"), groups, reference, suffix))
			out.append(Variant::make(name));
		Project::updated();
		return out;
	};
	rt.add_function("hertz_to_semitones", [to_semitones](Isolate &iso, DataTable &table, const Variant &cols) -> List {
		return guarded(iso, [&] { table.open(); return to_semitones(table, cols, nullptr); });
	});
	rt.add_function("hertz_to_semitones",
	                [to_semitones](Isolate &iso, DataTable &table, const Variant &cols, const Table &options) -> List {
		return guarded(iso, [&] { table.open(); return to_semitones(table, cols, &options); });
	});

	// merge(t1, t2 [, options]): a new table with the rows of t1 and its columns, then the columns of t2, row by row (the
	// tables must have the same number of rows), as the views' Merge. The result has the kind of t1 (put a concordance
	// first to keep a concordance). A column of t2 with the same name and the same values as a column of t1 is left
	// out; with the same name and other values, it is an error unless the options settle it:
	//   "columns":   the columns of t2 to take (numbers or names; all by default);
	//   "overwrite": names of columns of t1 whose values t2's replace (t1 a dataset);
	//   "suffix":    the other conflicting columns are added with this suffix, as "F1 (B)" for " (B)";
	//   "label":     the name of the new table.
	auto merge_tables = [columns_arg](DataTable &a, DataTable &b, const Table *options) -> Variant {
		a.open();
		b.open();
		String label = String("merge: ") + a.label() + ", " + b.label();
		String suffix;
		std::vector<intptr_t> b_columns;
		std::vector<String> overwrite;
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				String key = k.is<String>() ? k.to<String>() : String("?");
				auto v = options->get(k);
				if (key == "columns") b_columns = columns_arg(b, v, "merge");
				else if (key == "overwrite")
				{
					List names = v.is<List>() ? v.to<List>() : List();
					if (v.is<String>()) names.append(v);
					for (intptr_t i = 1; i <= names.size(); i++)
					{
						if (!names.get(i).is<String>()) throw error("merge: \"overwrite\" must be a column name or a list of names");
						overwrite.push_back(names.get(i).to<String>());
					}
					if (overwrite.empty()) throw error("merge: \"overwrite\" must be a column name or a list of names");
				}
				else if (key == "suffix" || key == "label")
				{
					if (!v.is<String>() || v.to<String>().empty()) throw error("merge: \"%\" must be a non-empty string", key);
					(key == "suffix" ? suffix : label) = v.to<String>();
				}
				else throw error("merge options: unknown key \"%\". Supported keys: \"columns\", \"overwrite\", \"suffix\", "
				                 "\"label\".", key);
			}
		}
		if (a.row_count() != b.row_count())
			throw error("merge: the tables have different numbers of rows (% and %)", a.row_count(), b.row_count());
		if (!overwrite.empty() && !a.is<Dataset>())
			throw error("merge: \"overwrite\" needs a dataset first; the columns of a concordance's query cannot be replaced");
		if (b_columns.empty())
			for (intptr_t j = 0; j < b.column_count(); j++) b_columns.push_back(j);

		auto nrow = a.row_count();
		Array<std::pair<String, intptr_t>> to_add;
		Array<std::pair<intptr_t, intptr_t>> to_overwrite;
		std::vector<String> used;
		for (auto j : b_columns)
		{
			auto header = b.get_header(j);
			auto ja = a.find_column(header);
			if (ja < 0) { to_add.append(std::make_pair(header, j)); continue; }
			bool same = true;
			for (intptr_t i = 0; i < nrow && same; i++) same = a.get_cell(i, ja) == b.get_cell(i, j);
			if (same) continue;
			if (std::find(overwrite.begin(), overwrite.end(), header) != overwrite.end())
			{
				to_overwrite.append(std::make_pair(ja, j));
				used.push_back(header);
			}
			else if (!suffix.empty()) to_add.append(std::make_pair(header + suffix, j));
			else throw error("merge: column \"%\" has other values in the second table: leave it out (\"columns\"), "
			                 "replace it (\"overwrite\"), or add it under another name (\"suffix\")", header);
		}
		for (auto &name : overwrite)
			if (std::find(used.begin(), used.end(), name) == used.end())
				throw error("merge: \"overwrite\" names \"%\", which is not a column of both tables with other values", name);

		Variant result;
		if (a.is<Dataset>()) result = Variant::make(static_cast<Dataset &>(a).merge(b, label, to_add, to_overwrite));
		else result = Variant::make(static_cast<Concordance &>(a).merge(b, label, to_add));
		Project::updated();
		return result;
	};
	rt.add_function("merge", [merge_tables](Isolate &iso, DataTable &a, DataTable &b) -> Variant {
		return guarded(iso, [&] { return merge_tables(a, b, nullptr); });
	});
	rt.add_function("merge", [merge_tables](Isolate &iso, DataTable &a, DataTable &b, const Table &options) -> Variant {
		return guarded(iso, [&] { return merge_tables(a, b, &options); });
	});

	// ── Concordance rows (get_match() is in script_events.cpp) ───

	// set_layout(conc, "wide" | "long"): one row per match, or one row per measurement point (acoustic queries with
	// several points), as the view's layout button.
	rt.add_function("set_layout", [](Isolate &iso, Concordance &conc, const String &layout) {
		guarded(iso, [&] {
			conc.open();
			if (layout != "wide" && layout != "long") throw error("set_layout: the layout is \"wide\" or \"long\"");
			if (!conc.can_toggle_layout()) throw error("set_layout: this concordance has one layout (only the measurements of several points have two)");
			conc.set_layout(layout == "long" ? Concordance::Layout::Long : Concordance::Layout::Wide);
			Document::file_modified();
			return 0;
		});
	});

	// import_columns(conc, path [, options]): columns of a delimited file added to the concordance, as the view's
	// Import columns. Options: "mode" ("id", "line", "lookup"; "id" if "key" is given, "line" otherwise), "key" (the
	// concordance's key column) and "file_key" (the file's; by default the column of the same name), "columns" (the
	// file's columns to import, by name; all but the key by default), "ignore_case", "missing" ("empty", "nan", "error",
	// or another string to write), "separator" (guessed by default), "header" (true). Returns a Table: matched,
	// unmatched, missing_cells, unused_rows.
	auto import_columns = [key, column_arg](Isolate &iso, Concordance &conc, const String &path, const Table *options) -> Table {
		conc.open();
		String mode_name, key_name, file_key, missing("empty"), separator, sheet;
		Variant conc_key;
		bool has_header = true, ignore_case = false, has_key = false;
		std::vector<String> wanted;
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				String name = k.is<String>() ? k.to<String>() : String("?");
				auto v = options->get(k);
				auto text = [&]() {
					if (!v.is<String>()) throw error("import_columns: \"%\" must be a string", name);
					return v.to<String>();
				};
				if (name == "mode") mode_name = text();
				else if (name == "key") { conc_key = v; has_key = true; }
				else if (name == "file_key") file_key = text();
				else if (name == "missing") missing = text();
				else if (name == "separator") separator = text();
				else if (name == "sheet") sheet = text();
				else if (name == "header" || name == "ignore_case")
				{
					if (!v.is_bool()) throw error("import_columns: \"%\" must be true or false", name);
					(name == "header" ? has_header : ignore_case) = v.to<bool>();
				}
				else if (name == "columns")
				{
					List items = v.is<List>() ? v.to<List>() : List();
					if (v.is<String>()) items.append(v);
					for (intptr_t i = 1; i <= items.size(); i++)
					{
						if (!items.get(i).is<String>()) throw error("import_columns: \"columns\" must be names of the file's columns");
						wanted.push_back(items.get(i).to<String>());
					}
				}
				else throw error("import_columns options: unknown key \"%\". Supported keys: \"mode\", \"key\", \"file_key\", "
				                 "\"columns\", \"ignore_case\", \"missing\", \"separator\", \"header\", \"sheet\".", name);
			}
		}
		if (!filesystem::exists(path)) throw error("import_columns: cannot read \"%\"", path);
		CsvTable csv;
		if (is_xlsx_file(path))
		{
			String notes;
			csv = read_xlsx_table(path, sheet, has_header, &notes);
			if (!notes.empty()) iso.write_error_output(utils::format("Warning: import_columns:\n%\n", notes));
		}
		else
		{
			if (!sheet.empty()) throw error("import_columns: only an XLSX file has sheets");
			if (separator.empty()) separator = guess_csv_file_separator(path);
			csv = read_csv_table(path, std::string_view(separator.data(), size_t(separator.size())), has_header);
		}

		ColumnImportOptions opts;
		if (mode_name.empty()) mode_name = has_key ? String("id") : String("line");
		if (mode_name == "id") opts.mode = ColumnImportMode::ById;
		else if (mode_name == "line") opts.mode = ColumnImportMode::ByLine;
		else if (mode_name == "lookup") opts.mode = ColumnImportMode::Lookup;
		else throw error("import_columns: \"mode\" must be \"id\", \"line\" or \"lookup\"");

		auto csv_column = [&](const String &name) -> intptr_t {
			for (intptr_t j = 0; j < csv.column_count(); j++) if (csv.headers[j] == name) return j;
			throw error("import_columns: the file has no column named \"%\"", name);
		};
		if (opts.mode != ColumnImportMode::ByLine)
		{
			if (!has_key) throw error("import_columns: mode \"%\" needs a \"key\" column", mode_name);
			opts.conc_key_column = column_arg(conc, conc_key, "import_columns");
			opts.csv_key_column = csv_column(file_key.empty() ? conc.get_header(opts.conc_key_column) : file_key);
		}
		else if (has_key || !file_key.empty())
		{
			throw error("import_columns: \"key\" and \"file_key\" do not apply to mode \"line\"");
		}
		if (wanted.empty())
		{
			for (intptr_t j = 0; j < csv.column_count(); j++)
				if (j != opts.csv_key_column) opts.columns.append(std::make_pair(csv.headers[j], j));
		}
		else
		{
			for (auto &name : wanted) opts.columns.append(std::make_pair(name, csv_column(name)));
		}
		opts.ignore_case = ignore_case;
		if (missing == "empty") opts.missing = MissingValuePolicy::Empty;
		else if (missing == "nan") opts.missing = MissingValuePolicy::NaN;
		else if (missing == "error") opts.missing = MissingValuePolicy::Error;
		else { opts.missing = MissingValuePolicy::Custom; opts.custom_value = missing; }

		auto plan = phonometrica::import_columns(conc, csv, opts);
		Document::file_modified();
		Table out;
		out.set(key("matched"), Variant::make(plan.matched));
		out.set(key("unmatched"), Variant::make(plan.unmatched));
		out.set(key("missing_cells"), Variant::make(plan.missing_cells));
		out.set(key("unused_rows"), Variant::make(plan.unused_rows));
		return out;
	};
	rt.add_function("import_columns", [import_columns](Isolate &iso, Concordance &conc, const String &path) -> Table {
		return guarded(iso, [&] { return import_columns(iso, conc, path, nullptr); });
	});
	rt.add_function("import_columns", [import_columns](Isolate &iso, Concordance &conc, const String &path,
	                                                   const Table &options) -> Table {
		return guarded(iso, [&] { return import_columns(iso, conc, path, &options); });
	});
	// ── CSV export ──────────────────────────────────────────────

	rt.add_function("to_csv", [](Isolate &iso, DataTable &table, const String &path) {
		guarded(iso, [&] {
			table.open();
			table.to_csv(path, ",");
			return 0;
		});
	});
	// Options: "separator" (",") and "units" (true: a column's unit is written in its header, as "F1 [Hz]").
	rt.add_function("to_csv", [](Isolate &iso, DataTable &table, const String &path, const Table &options) {
		String sep(",");
		bool units = true;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			String key = k.is<String>() ? k.to<String>() : String("?");
			auto v = options.get(k);
			if (key == "separator") {
				if (!v.is<String>() || v.to<String>().empty()) iso.raise(String("[Type error] to_csv: \"separator\" must be a non-empty string"), 0);
				sep = v.to<String>();
			}
			else if (key == "units") {
				if (!v.is_bool()) iso.raise(String("[Type error] to_csv: \"units\" must be true or false"), 0);
				units = v.to<bool>();
			}
			else iso.raise(String::format("[Value error] to_csv options: unknown key \"%s\". Supported keys: "
			                              "\"separator\", \"units\".", key.data()), 0);
		}
		guarded(iso, [&] {
			table.open();
			table.to_csv(path, sep, units);
			return 0;
		});
	});

	// ── XLSX export ─────────────────────────────────────────────

	// Options: "sheet" (the name of the sheet, by default the label of the table) and "units", as for to_csv().
	auto export_xlsx = [](Isolate &iso, DataTable &table, const String &path, const String &sheet, bool units) {
		guarded(iso, [&] {
			table.open();
			if (table.is<Dataset>() && path == table.path() && !static_cast<Dataset &>(table).can_save_in_place())
				throw error("to_xlsx: %", static_cast<Dataset &>(table).save_in_place_error().what());
			table.to_xlsx(path, sheet, units);
			return 0;
		});
	};
	rt.add_function("to_xlsx", [export_xlsx](Isolate &iso, DataTable &table, const String &path) {
		export_xlsx(iso, table, path, String(), true);
	});
	rt.add_function("to_xlsx", [export_xlsx](Isolate &iso, DataTable &table, const String &path, const Table &options) {
		String sheet;
		bool units = true;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			String key = k.is<String>() ? k.to<String>() : String("?");
			auto v = options.get(k);
			if (key == "sheet") {
				if (!v.is<String>() || v.to<String>().empty()) iso.raise(String("[Type error] to_xlsx: \"sheet\" must be a non-empty string"), 0);
				sheet = v.to<String>();
			}
			else if (key == "units") {
				if (!v.is_bool()) iso.raise(String("[Type error] to_xlsx: \"units\" must be true or false"), 0);
				units = v.to<bool>();
			}
			else iso.raise(String::format("[Value error] to_xlsx options: unknown key \"%s\". Supported keys: "
			                              "\"sheet\", \"units\".", key.data()), 0);
		}
		export_xlsx(iso, table, path, sheet, units);
	});

	// ── Estimated marginal means ────────────────────────────────

	// emmeans(model, factor [, options]) and emtrends(model, factor, variable [, options]) return a Table:
	// "means" (a Dataset, one row per level: Level, then on the link scale Estimate, SE,
	// Lower, Upper, then Response and df: the columns of the statistics host, see test/stats_host/bindings.cpp), with
	// "contrasts" when an adjustment is given (Contrast, Estimate, SE, df, Stat, p, or pd with Lower and Upper for a
	// Bayesian fit), and "warning" (the fit's warning about its standard errors, empty if none). Options: "adjust"
	// ("holm", "bonferroni", "none"), "by" (a conditioning factor: the rows of both datasets then start with By, and
	// the adjustment applies within each level), "level" (0.95) and "print" (false). The tables are printed by
	// posthoc_text.cpp, which the statistics host shares.
	struct PosthocOptions
	{
		String adjust;   // empty: no contrasts
		String by;
		double level = 0.95;
		bool print = false;
	};
	auto parse_posthoc_options = [](Isolate &iso, const Table &options, const char *fn) -> PosthocOptions {
		PosthocOptions o;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			String name = k.is<String>() ? k.to<String>() : String("?");
			auto v = options.get(k);
			auto str = [&]() {
				if (!v.is<String>()) iso.raise(String::format("[Type error] %s: \"%s\" must be a string", fn, name.data()), 0);
				return v.to<String>();
			};
			if (name == "adjust") o.adjust = str();
			else if (name == "by") o.by = str();
			else if (name == "level") {
				double x = v.is_number() ? v.to<double>() : -1;
				if (!(x > 0 && x < 1)) iso.raise(String::format("[Value error] %s: \"level\" must be between 0 and 1", fn), 0);
				o.level = x;
			}
			else if (name == "print") {
				if (!v.is_bool()) iso.raise(String::format("[Type error] %s: \"print\" must be true or false", fn), 0);
				o.print = v.to<bool>();
			}
			else iso.raise(String::format("[Value error] %s options: unknown key \"%s\". Supported keys: \"adjust\", "
			                              "\"by\", \"level\", \"print\".", fn, name.data()), 0);
		}
		return o;
	};

	auto emm_columns = [](Dataset &ds, const Array<String> &by, const Array<String> &level,
	                      const std::vector<double> *cols) {
		if (!by.empty()) ds.add_text_column(String("By"), std::vector<String>(by.begin(), by.end()));
		ds.add_text_column(String("Level"), std::vector<String>(level.begin(), level.end()));
		const char *names[6] = { "Estimate", "SE", "Lower", "Upper", "Response", "df" };
		for (int c = 0; c < 6; c++) ds.add_numeric_column(String(names[c]), cols[c]);
	};
	auto emm_dataset = [emm_columns](const Array<const stats::EMMResult *> &emms, const Array<String> &by_levels) {
		Array<String> by, level;
		std::vector<double> cols[6];
		for (intptr_t b = 0; b < emms.size(); b++)
		{
			auto &e = *emms[b];
			for (intptr_t i = 0; i < e.levels.size(); i++)
			{
				if (!by_levels.empty()) by.append(by_levels[b]);
				level.append(e.levels[i]);
				cols[0].push_back(e.emmean_link[i]); cols[1].push_back(e.se_link[i]);
				cols[2].push_back(e.lower_link[i]); cols[3].push_back(e.upper_link[i]);
				cols[4].push_back(e.emmean[i]); cols[5].push_back(i < e.dfs.size() ? e.dfs[i] : e.df);
			}
		}
		auto ds = Dataset::create_empty(level.size());
		emm_columns(*ds, by, level, cols);
		ds->set_label(String("means"), false);
		return ds;
	};
	auto contrast_dataset = [](const Array<const stats::ContrastResult *> &cons, const Array<String> &by_levels) {
		Array<String> by, label;
		std::vector<double> cols[8];
		bool bayes = false;
		for (intptr_t b = 0; b < cons.size(); b++)
		{
			auto &c = *cons[b];
			bayes = bayes || c.is_bayesian;
			for (intptr_t i = 0; i < c.label.size(); i++)
			{
				if (!by_levels.empty()) by.append(by_levels[b]);
				label.append(c.label[i]);
				cols[0].push_back(c.estimate[i]); cols[1].push_back(c.se[i]);
				cols[2].push_back(i < c.dfs.size() ? c.dfs[i] : c.df); cols[3].push_back(c.stat[i]);
				cols[4].push_back(c.p_value[i]);
				cols[5].push_back(i < c.lower.size() ? c.lower[i] : std::nan(""));
				cols[6].push_back(i < c.upper.size() ? c.upper[i] : std::nan(""));
			}
		}
		auto ds = Dataset::create_empty(label.size());
		if (!by.empty()) ds->add_text_column(String("By"), std::vector<String>(by.begin(), by.end()));
		ds->add_text_column(String("Contrast"), std::vector<String>(label.begin(), label.end()));
		const char *names[5] = { "Estimate", "SE", "df", "Stat", bayes ? "pd" : "p" };
		for (int c = 0; c < 5; c++) ds->add_numeric_column(String(names[c]), cols[c]);
		if (bayes)
		{
			ds->add_numeric_column(String("Lower"), cols[5]);
			ds->add_numeric_column(String("Upper"), cols[6]);
		}
		ds->set_label(String("contrasts"), false);
		return ds;
	};

	// `trend` empty: emmeans; otherwise emtrends of that variable.
	auto posthoc = [&rt, key, emm_dataset, contrast_dataset](const Model &model, const String &factor,
	                                                       const String &trend, const PosthocOptions &o) -> Table {
		Table out;
		out.set(key("warning"), Variant::make(stats::posthoc_fit_warning(model)));
		if (o.by.empty())
		{
			auto emm = trend.empty() ? stats::emmeans(model, factor, o.level)
			                         : stats::emtrends(model, factor, trend, o.level);
			out.set(key("means"), Variant::make(emm_dataset({ &emm }, {})));
			if (o.print) rt.printf("%s", stats::format_emm_text(model, emm).data());
			if (!o.adjust.empty())
			{
				auto con = stats::pairwise_contrasts(emm, model, o.adjust);
				out.set(key("contrasts"), Variant::make(contrast_dataset({ &con }, {})));
				if (o.print) rt.printf("%s", stats::format_contrast_text(model, emm, con, o.level).data());
			}
		}
		else
		{
			String adjust = o.adjust.empty() ? String("holm") : o.adjust;
			auto by = trend.empty() ? stats::emmeans_by(model, factor, o.by, adjust, o.level)
			                        : stats::emtrends_by(model, factor, trend, o.by, adjust, o.level);
			Array<const stats::EMMResult *> emms;
			Array<const stats::ContrastResult *> cons;
			for (intptr_t b = 0; b < by.emms.size(); b++) emms.append(&by.emms[b]);
			for (intptr_t b = 0; b < by.contrasts.size(); b++) cons.append(&by.contrasts[b]);
			out.set(key("means"), Variant::make(emm_dataset(emms, by.by_levels)));
			if (!o.adjust.empty()) out.set(key("contrasts"), Variant::make(contrast_dataset(cons, by.by_levels)));
			if (o.print)
			{
				for (intptr_t b = 0; b < by.emms.size(); b++)
				{
					rt.printf("\n%s = %s:\n", o.by.data(), by.by_levels[b].data());
					rt.printf("%s", stats::format_emm_text(model, by.emms[b]).data());
					if (!o.adjust.empty())
						rt.printf("%s", stats::format_contrast_text(model, by.emms[b], by.contrasts[b], o.level).data());
				}
			}
		}
		return out;
	};

	rt.add_function("emmeans", [posthoc](Isolate &iso, const Model &model, const String &factor) -> Table {
		return guarded(iso, [&] { return posthoc(model, factor, String(), PosthocOptions()); });
	});
	rt.add_function("emmeans", [posthoc, parse_posthoc_options](Isolate &iso, const Model &model, const String &factor,
	                                                            const Table &options) -> Table {
		auto o = parse_posthoc_options(iso, options, "emmeans");
		return guarded(iso, [&] { return posthoc(model, factor, String(), o); });
	});
	rt.add_function("emtrends", [posthoc](Isolate &iso, const Model &model, const String &factor,
	                                      const String &var) -> Table {
		return guarded(iso, [&] { return posthoc(model, factor, var, PosthocOptions()); });
	});
	rt.add_function("emtrends", [posthoc, parse_posthoc_options](Isolate &iso, const Model &model, const String &factor,
	                                                             const String &var, const Table &options) -> Table {
		auto o = parse_posthoc_options(iso, options, "emtrends");
		return guarded(iso, [&] { return posthoc(model, factor, var, o); });
	});

	// joint_tests(model [, options]): the joint tests of the terms of the fixed part (stats::joint_tests). Returns a
	// Table: "tests" (a Dataset, one row per term: Term, df1, df2, F, p; df2 is infinite for a Wald chi-square test,
	// whose statistic is F * df1) and "warning". Option: "print" (false).
	auto joint = [&rt, key](const Model &model, bool print) -> Table {
		Table out;
		out.set(key("warning"), Variant::make(stats::posthoc_fit_warning(model)));
		auto tests = stats::joint_tests(model);
		const intptr_t n = tests.term.size();
		auto ds = Dataset::create_empty(n);
		ds->add_text_column(String("Term"), std::vector<String>(tests.term.begin(), tests.term.end()));
		ds->add_numeric_column(String("df1"), std::vector<double>(tests.df1.begin(), tests.df1.end()));
		ds->add_numeric_column(String("df2"), std::vector<double>(tests.df2.begin(), tests.df2.end()));
		ds->add_numeric_column(String("F"), std::vector<double>(tests.stat.begin(), tests.stat.end()));
		ds->add_numeric_column(String("p"), std::vector<double>(tests.p_value.begin(), tests.p_value.end()));
		ds->set_label(String("tests"), false);
		out.set(key("tests"), Variant::make(ds));
		if (print) rt.printf("%s", stats::format_joint_tests_text(model, tests).data());
		return out;
	};
	rt.add_function("joint_tests", [joint](Isolate &iso, const Model &model) -> Table {
		return guarded(iso, [&] { return joint(model, false); });
	});
	rt.add_function("joint_tests", [joint](Isolate &iso, const Model &model, const Table &options) -> Table {
		bool print = false;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			String name = k.is<String>() ? k.to<String>() : String("?");
			auto v = options.get(k);
			if (name != "print")
				iso.raise(String::format("[Value error] joint_tests options: unknown key \"%s\". Supported key: \"print\".",
				                         name.data()), 0);
			if (!v.is_bool()) iso.raise(String("[Type error] joint_tests: \"print\" must be true or false"), 0);
			print = v.to<bool>();
		}
		return guarded(iso, [&] { return joint(model, print); });
	});

	// vif(model [, options]): the variance inflation factors of the terms of the parametric part (stats::collinearity).
	// Returns a Table: "terms" (a Dataset, one row per term: Term, df, GVIF, VIF, SE factor, VIF as coded, Source),
	// "notes" (their interpretation, a List of Strings) and "warning". Option: "print" (false).
	auto vif = [&rt, key, string_list_of](const Model &model, bool print) -> Table {
		Table out;
		out.set(key("warning"), Variant::make(stats::posthoc_fit_warning(model)));
		auto r = stats::collinearity(model);
		auto ds = Dataset::create_empty(r.term.size());
		auto numbers = [&ds](const char *name, const Array<double> &x) {
			ds->add_numeric_column(String(name), std::vector<double>(x.begin(), x.end()));
		};
		ds->add_text_column(String("Term"), std::vector<String>(r.term.begin(), r.term.end()));
		numbers("df", r.df);
		numbers("GVIF", r.gvif);
		numbers("VIF", r.vif);
		numbers("SE factor", r.se_factor);
		numbers("VIF as coded", r.vif_coded);
		ds->add_text_column(String("Source"), std::vector<String>(r.source.begin(), r.source.end()));
		ds->set_label(String("terms"), false);
		out.set(key("terms"), Variant::make(ds));
		out.set(key("notes"), Variant::make(string_list_of(stats::collinearity_notes(model, r))));
		if (print) rt.printf("%s", stats::format_collinearity_text(model, r).data());
		return out;
	};
	rt.add_function("vif", [vif](Isolate &iso, const Model &model) -> Table {
		return guarded(iso, [&] { return vif(model, false); });
	});
	rt.add_function("vif", [vif, print_option](Isolate &iso, const Model &model, const Table &options) -> Table {
		const bool print = print_option(iso, options, "vif");
		return guarded(iso, [&] { return vif(model, print); });
	});

	// ── DHARMa-style diagnostics ────────────────────────────────

	// dharma(model [, options]): the simulation-based scaled residuals and their tests (scaled_residuals.hpp), as
	// the Diagnostics tab shows them. Options: "nsim" (2 to 5000, default 1000), "seed" (0 to 4294967295, default 42),
	// "random_effects" ("conditional", the default: kept at their estimates; "unconditional": redrawn in every data set).
	// Returns a Table (H2): nsim, seed, random_effects, ks_statistic, ks_p, ks_reliable, dispersion_ratio, dispersion_p,
	// dispersion_ratio_raw, dispersion_informative, dispersion_reliable, outliers, outliers_expected, outlier_p,
	// outlier_direction (+1 more, -1 fewer than expected), outliers_reliable, scaled_residuals (an Array, one per
	// observation, as the Diagnostics tab's "Add to data"). Printed only with print = true.
	auto dharma = [&rt, format_p, key](Isolate &iso, const Model &model, const stats::ScaledResidualOptions &options,
	                                   bool print) -> Table {
		return guarded(iso, [&] {
			auto result = stats::compute_scaled_residuals(model, options);
			Table out;
			auto num = [&](const char *k, double x) { out.set(key(k), Variant::make(x)); };
			auto flag = [&](const char *k, bool b) { out.set(key(k), Variant::make(b)); };
			num("nsim", result.nsim); num("seed", double(result.seed));
			out.set(key("random_effects"), Variant::make(String(options.redraw_random_effects ? "unconditional" : "conditional")));
			num("ks_statistic", result.ks_statistic); num("ks_p", result.ks_pvalue); flag("ks_reliable", result.ks_reliable);
			num("dispersion_ratio", result.dispersion_ratio); num("dispersion_p", result.dispersion_pvalue);
			num("dispersion_ratio_raw", result.dispersion_ratio_raw);
			flag("dispersion_informative", result.dispersion_informative);
			flag("dispersion_reliable", result.dispersion_reliable);
			num("outliers", result.n_outliers); num("outliers_expected", result.outliers_expected);
			num("outlier_p", result.outlier_pvalue); num("outlier_direction", result.outlier_direction);
			flag("outliers_reliable", result.outliers_reliable);
			out.set(key("scaled_residuals"), Variant::make(to_numarray(result.residuals)));
			if (!print) return out;

			rt.printf("\nSimulation-based scaled residuals (after DHARMa)\n");
			rt.printf("=================================================\n");
			const String warning = stats::posthoc_fit_warning(model);
			if (!warning.empty()) rt.printf("%s\n\n", warning.data());
			rt.printf("%d simulated data sets (seed %u); the p-values of the uniformity and outlier tests are\n"
			          "Monte Carlo p-values among the simulated data sets.\n", result.nsim, result.seed);
			if (result.has_random_effects)
				rt.printf("%s\n", result.random_effects_redrawn
				          ? "Unconditional simulation: the random effects are redrawn for every data set."
				          : "Conditional simulation: the random effects are kept at their estimated values.");
			rt.printf("\n");
			const std::string &too_few = result.guard_note;   // not empty when a test is not reliable
			rt.printf("Uniformity test (Kolmogorov-Smirnov distance from U(0,1)):\n");
			rt.printf("  D = %.4f,  p-value = %s\n", result.ks_statistic, format_p(result.ks_pvalue).c_str());
			if (!result.ks_reliable) rt.printf("  %s No verdict.\n", too_few.c_str());
			rt.printf("\n");
			rt.printf("Dispersion test (variance of the raw residuals, observed / simulated):\n");
			if (result.dispersion_informative)
			{
				const char *verdict = !(result.dispersion_pvalue < 0.05) || !result.dispersion_reliable ? ""
				                      : result.dispersion_ratio > 1 ? "  (overdispersion)" : "  (underdispersion)";
				rt.printf("  ratio = %.4f,  p-value = %s%s\n",
				          result.dispersion_ratio, format_p(result.dispersion_pvalue).c_str(), verdict);
				if (result.dispersion_corrected)
					rt.printf("  The observed variance is corrected for the coefficients estimated from the data "
					          "(times %.4f); uncorrected ratio %.4f.\n", result.dispersion_correction,
					          result.dispersion_ratio_raw);
				if (!result.dispersion_reliable) rt.printf("  %s No verdict.\n", too_few.c_str());
				rt.printf("\n");
			}
			else
			{
				rt.printf("  ratio = %.4f,  p-value = %s\n  %s\n\n", result.dispersion_ratio,
				          format_p(result.dispersion_pvalue).c_str(), stats::dispersion_not_informative_note(model.family));
			}
			rt.printf("Outlier test:\n");
			const char *verdict = (result.outlier_pvalue < 0.05 && result.outlier_direction != 0 && result.outliers_reliable)
			                      ? (result.outlier_direction > 0 ? "  (more than expected)" : "  (fewer than expected)")
			                      : "";
			rt.printf("  outliers = %d (%.1f expected),  p-value = %s%s\n",
			          result.n_outliers, result.outliers_expected, format_p(result.outlier_pvalue).c_str(), verdict);
			if (!result.outliers_reliable) rt.printf("  %s No verdict.\n", too_few.c_str());
			rt.printf("\n");
			return out;
		});
	};
	rt.add_function("dharma", [dharma](Isolate &iso, const Model &model) -> Table {
		return dharma(iso, model, stats::ScaledResidualOptions(), false);
	});
	rt.add_function("dharma", [dharma](Isolate &iso, const Model &model, const Table &options) -> Table {
		stats::ScaledResidualOptions opt;
		bool print = false;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			String key = k.is<String>() ? k.to<String>() : String();
			const Variant v = options.get(k);
			double x = std::nan("");
			if (!v.is<bool>())
			{
				try { x = v.to<double>(); } catch (std::exception &) { }   // not a number: x stays NaN, refused below
			}
			if (key == "print")
			{
				if (!v.is_bool()) iso.raise(String("[Type error] dharma(): \"print\" must be true or false"), 0);
				print = v.to<bool>();
			}
			else if (key == "nsim")
			{
				if (!(x >= 2 && x <= 5000) || x != std::floor(x))
					iso.raise(String("[Value error] dharma() options: \"nsim\" must be an integer between 2 and 5000."), 0);
				opt.nsim = (int) x;
			}
			else if (key == "seed")
			{
				if (!(x >= 0 && x <= 4294967295.0) || x != std::floor(x))
					iso.raise(String("[Value error] dharma() options: \"seed\" must be an integer between 0 and "
					                 "4294967295."), 0);
				opt.seed = (unsigned int) x;
			}
			else if (key == "random_effects")
			{
				const String s = v.is<String>() ? v.to<String>() : String();
				if (s != "conditional" && s != "unconditional")
					iso.raise(String("[Value error] dharma() options: \"random_effects\" must be \"conditional\" or "
					                 "\"unconditional\"."), 0);
				opt.redraw_random_effects = (s == "unconditional");
			}
			else
			{
				iso.raise(String::format("[Value error] dharma() options: unknown key \"%s\". Supported keys: "
				                         "\"nsim\", \"seed\", \"random_effects\", \"print\".", key.data()), 0);
			}
		}
		return dharma(iso, model, opt, print);
	});

	// ── Array statistics ────────────────────────────────────────

	rt.add_function("mean", [](const NumArray &a) -> double {
		return stats::mean(to_array_double(a));
	});
	rt.add_function("mean", [](const NumArray &a, intptr_t dim) -> NumArray {
		return to_numarray(stats::mean(to_array_double(a), (int) dim));
	});
	rt.add_function("std", [](const NumArray &a) -> double {
		return stats::stdev(to_array_double(a));
	});
	rt.add_function("std", [](const NumArray &a, intptr_t dim) -> NumArray {
		return to_numarray(stats::stdev(to_array_double(a), (int) dim));
	});
	rt.add_function("sum", [](const NumArray &a) -> double {
		return stats::sum(to_array_double(a));
	});
	rt.add_function("sum", [](const NumArray &a, intptr_t dim) -> NumArray {
		return to_numarray(stats::sum(to_array_double(a), (int) dim));
	});
	rt.add_function("variance", [](const NumArray &a) -> double {
		return stats::sample_variance(to_array_double(a));
	});

	// ── Descriptive statistics and simple tests ────────────
	//
	// Missing values (NaN) are left out, as columns hold them for missing cells. The tests are checked against R in
	// test/sound/test_results.phon (t.test, chisq.test with correct = FALSE, cor.test).

	auto finite_values = [](const NumArray &a) {
		std::vector<double> v;
		for (double x : to_array_double(a)) if (std::isfinite(x)) v.push_back(x);
		return v;
	};
	// R's default quantile (type 7): linear interpolation between order statistics.
	auto quantile7 = [](const std::vector<double> &sorted, double p) {
		double h = (double(sorted.size()) - 1) * p;
		auto lo = size_t(std::floor(h));
		if (lo + 1 >= sorted.size()) return sorted.back();
		return sorted[lo] + (h - double(lo)) * (sorted[lo + 1] - sorted[lo]);
	};
	auto sorted_values = [finite_values](Isolate &iso, const NumArray &a, const char *fn) {
		auto v = finite_values(a);
		if (v.empty()) iso.raise(String::format("[Value error] %s: no value (every value is missing)", fn), 0);
		std::sort(v.begin(), v.end());
		return v;
	};
	rt.add_function("median", [sorted_values, quantile7](Isolate &iso, const NumArray &a) -> double {
		return quantile7(sorted_values(iso, a, "median"), 0.5);
	});
	rt.add_function("quantile", [sorted_values, quantile7](Isolate &iso, const NumArray &a, double p) -> double {
		if (!(p >= 0 && p <= 1)) iso.raise(String("[Value error] quantile: p must be between 0 and 1"), 0);
		return quantile7(sorted_values(iso, a, "quantile"), p);
	});
	rt.add_function("quantile", [sorted_values, quantile7](Isolate &iso, const NumArray &a, const NumArray &ps) -> NumArray {
		auto v = sorted_values(iso, a, "quantile");
		auto pv = to_array_double(ps);
		Array<double> out(pv.size(), 0.0);
		for (intptr_t i = 0; i < pv.size(); i++)
		{
			if (!(pv[i] >= 0 && pv[i] <= 1)) iso.raise(String("[Value error] quantile: p must be between 0 and 1"), 0);
			out[i] = quantile7(v, pv[i]);
		}
		return to_numarray(out);
	});

	// count_values(values): a Table from each distinct value to the number of times it occurs (missing numbers left out).
	rt.add_function("count_values", [](const List &items) -> Table {
		Table out;
		for (intptr_t i = 1; i <= items.size(); i++)
		{
			auto v = items.get(i);
			auto n = out.get(v);
			out.set(v, Variant::make(intptr_t(n.is_null() ? 1 : n.to<int64_t>() + 1)));
		}
		return out;
	});
	rt.add_function("count_values", [](const NumArray &a) -> Table {
		Table out;
		for (double x : to_array_double(a))
		{
			if (!std::isfinite(x)) continue;
			auto k = Variant::make(x);
			auto n = out.get(k);
			out.set(k, Variant::make(intptr_t(n.is_null() ? 1 : n.to<int64_t>() + 1)));
		}
		return out;
	});

	// t_test(x [, options]) and t_test(x, y [, options]): Student's one-sample, Welch's (by default) or Student's
	// two-sample, or paired t test. Options: "mu" (one sample, 0), "alternative" ("two_sided", "greater", "less"),
	// "equal_variance" (false), "paired" (false). Returns a Table: t, df, p, estimate (the mean, or the difference of
	// the means, or the mean of the differences).
	struct TOptions { double mu = 0; stats::Alternative alt = stats::Alternative::TwoTailed; bool equal = false; bool paired = false; };
	auto parse_t = [](Isolate &iso, const Table *options, bool two) {
		TOptions o;
		if (!options) return o;
		List keys = options->keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			String key = k.is<String>() ? k.to<String>() : String("?");
			auto v = options->get(k);
			if (key == "mu" && !two) {
				if (!v.is_number()) iso.raise(String("[Type error] t_test: \"mu\" must be a number"), 0);
				o.mu = v.to<double>();
			}
			else if (key == "alternative") {
				String a = v.is<String>() ? v.to<String>() : String();
				if (a == "two_sided") o.alt = stats::Alternative::TwoTailed;
				else if (a == "greater") o.alt = stats::Alternative::Greater;
				else if (a == "less") o.alt = stats::Alternative::Less;
				else iso.raise(String("[Value error] t_test: \"alternative\" must be \"two_sided\", \"greater\" or \"less\""), 0);
			}
			else if ((key == "equal_variance" || key == "paired") && two) {
				if (!v.is_bool()) iso.raise(String::format("[Type error] t_test: \"%s\" must be true or false", key.data()), 0);
				(key == "paired" ? o.paired : o.equal) = v.to<bool>();
			}
			else iso.raise(String::format("[Value error] t_test options: unknown key \"%s\". Supported keys: %s.", key.data(),
			                              two ? "\"alternative\", \"equal_variance\", \"paired\"" : "\"mu\", \"alternative\""), 0);
		}
		if (o.paired && o.equal) iso.raise(String("[Value error] t_test: \"equal_variance\" does not apply to a paired test"), 0);
		return o;
	};
	auto t_table = [key](std::tuple<double, double, double> r, double estimate) {
		Table out;
		out.set(key("t"), Variant::make(std::get<0>(r)));
		out.set(key("df"), Variant::make(std::get<1>(r)));
		out.set(key("p"), Variant::make(std::get<2>(r)));
		out.set(key("estimate"), Variant::make(estimate));
		return out;
	};
	auto to_array = [](const std::vector<double> &v) { Array<double> a(intptr_t(v.size()), 0.0); for (size_t i = 0; i < v.size(); i++) a[intptr_t(i)] = v[i]; return a; };
	auto one_sample = [finite_values, t_table, to_array](Isolate &iso, const NumArray &x, const TOptions &o) {
		auto v = finite_values(x);
		if (v.size() < 2) iso.raise(String("[Value error] t_test: at least two values are needed"), 0);
		auto a = to_array(v);
		return t_table(stats::student_ttest1(a, o.mu, o.alt), stats::mean(a));
	};
	auto two_sample = [finite_values, t_table, to_array](Isolate &iso, const NumArray &x, const NumArray &y, const TOptions &o) {
		if (o.paired)
		{
			auto xs = to_array_double(x), ys = to_array_double(y);
			if (xs.size() != ys.size()) iso.raise(String("[Value error] t_test: a paired test needs as many values in x as in y"), 0);
			std::vector<double> d;
			for (intptr_t i = 0; i < xs.size(); i++)
				if (std::isfinite(xs[i]) && std::isfinite(ys[i])) d.push_back(xs[i] - ys[i]);
			if (d.size() < 2) iso.raise(String("[Value error] t_test: at least two complete pairs are needed"), 0);
			auto a = to_array(d);
			return t_table(stats::student_ttest1(a, 0, o.alt), stats::mean(a));
		}
		auto xv = finite_values(x), yv = finite_values(y);
		if (xv.size() < 2 || yv.size() < 2) iso.raise(String("[Value error] t_test: at least two values are needed in each sample"), 0);
		auto a = to_array(xv), b = to_array(yv);
		auto r = o.equal ? stats::student_ttest2(a, b, o.alt) : stats::welch_ttest2(a, b, o.alt);
		return t_table(r, stats::mean(a) - stats::mean(b));
	};
	rt.add_function("t_test", [one_sample, parse_t](Isolate &iso, const NumArray &x) -> Table {
		return guarded(iso, [&] { return one_sample(iso, x, parse_t(iso, nullptr, false)); });
	});
	rt.add_function("t_test", [one_sample, parse_t](Isolate &iso, const NumArray &x, const Table &options) -> Table {
		auto o = parse_t(iso, &options, false);
		return guarded(iso, [&] { return one_sample(iso, x, o); });
	});
	rt.add_function("t_test", [two_sample, parse_t](Isolate &iso, const NumArray &x, const NumArray &y) -> Table {
		return guarded(iso, [&] { return two_sample(iso, x, y, parse_t(iso, nullptr, true)); });
	});
	rt.add_function("t_test", [two_sample, parse_t](Isolate &iso, const NumArray &x, const NumArray &y, const Table &options) -> Table {
		auto o = parse_t(iso, &options, true);
		return guarded(iso, [&] { return two_sample(iso, x, y, o); });
	});

	// chi_square(table): Pearson's chi-squared test of independence on a contingency table (a List of rows, or a 2-D
	// Array), without continuity correction (R's chisq.test(x, correct = FALSE)). Returns chi2, df, p.
	auto chi_square = [key](Array<double> counts) {
		auto r = stats::chi2_test(counts);
		Table out;
		out.set(key("chi2"), Variant::make(std::get<0>(r)));
		out.set(key("df"), Variant::make(std::get<1>(r)));
		out.set(key("p"), Variant::make(std::get<2>(r)));
		return out;
	};
	rt.add_function("chi_square", [chi_square](Isolate &iso, const List &rows) -> Table {
		return guarded(iso, [&] {
			intptr_t nrow = rows.size(), ncol = -1;
			if (nrow < 2) throw error("chi_square: the table needs at least two rows");
			for (intptr_t i = 1; i <= nrow; i++)
			{
				if (!rows.get(i).is<List>()) throw error("chi_square: give the table as a List of rows (Lists of counts)");
				auto len = rows.get(i).to<List>().size();
				if (ncol < 0) ncol = len;
				else if (len != ncol) throw error("chi_square: the rows have different lengths");
			}
			if (ncol < 2) throw error("chi_square: the table needs at least two columns");
			Array<double> counts(nrow, ncol, 0.0);
			for (intptr_t i = 1; i <= nrow; i++)
			{
				auto row = rows.get(i).to<List>();
				for (intptr_t j = 1; j <= ncol; j++)
				{
					auto v = row.get(j);
					if (!v.is_number() || v.to<double>() < 0) throw error("chi_square: counts must be numbers >= 0");
					counts(i - 1, j - 1) = v.to<double>();
				}
			}
			return chi_square(counts);
		});
	});
	rt.add_function("chi_square", [chi_square](Isolate &iso, const NumArray &table) -> Table {
		return guarded(iso, [&] {
			auto counts = to_array_double(table);
			if (counts.ndim() != 2 || counts.nrow() < 2 || counts.ncol() < 2)
				throw error("chi_square: the table must be a 2-D Array with at least two rows and two columns");
			return chi_square(counts);
		});
	});

	// correlation(x, y): Pearson's r and its t test (R's cor.test), on the pairs where both values are known.
	rt.add_function("correlation", [key](Isolate &iso, const NumArray &x, const NumArray &y) -> Table {
		return guarded(iso, [&] {
			auto xs = to_array_double(x), ys = to_array_double(y);
			if (xs.size() != ys.size()) throw error("correlation: x and y must have the same length");
			std::vector<double> a, b;
			for (intptr_t i = 0; i < xs.size(); i++)
				if (std::isfinite(xs[i]) && std::isfinite(ys[i])) { a.push_back(xs[i]); b.push_back(ys[i]); }
			if (a.size() < 3) throw error("correlation: at least three complete pairs are needed");
			Array<double> aa(intptr_t(a.size()), 0.0), bb(intptr_t(b.size()), 0.0);
			for (size_t i = 0; i < a.size(); i++) { aa[intptr_t(i)] = a[i]; bb[intptr_t(i)] = b[i]; }
			// A mean that is not exact gives a constant array a standard deviation of a few units in the last place.
			for (auto *v : {&a, &b})
			{
				auto [lo, hi] = std::minmax_element(v->begin(), v->end());
				if (*hi - *lo <= 1e-14 * std::max(std::abs(*lo), std::abs(*hi)))
					throw error("correlation: % is constant", String(v == &a ? "x" : "y"));
			}
			double r = std::clamp(stats::pearson_correlation(aa, bb), -1.0, 1.0);
			double df = double(a.size()) - 2;
			double t = r * std::sqrt(df / (1 - r * r));
			boost::math::students_t dist(df);
			double p = std::min(1.0, 2 * boost::math::cdf(boost::math::complement(dist, std::abs(t))));
			Table out;
			out.set(key("r"), Variant::make(r));
			out.set(key("t"), Variant::make(t));
			out.set(key("df"), Variant::make(df));
			out.set(key("p"), Variant::make(p));
			return out;
		});
	});

	// ── Prior construction and configuration ────────────────────
	//
	// The class is named "PriorSpec": a class of the host cannot be constructed by a script, so `Prior()` is a
	// generic function that creates an instance.

	rt.add_function("Prior", []() -> Handle<stats::PriorSpec> {
		return Handle<stats::PriorSpec>::make(stats::PriorSpec::default_spec());
	});

	// Every setter checks its values (audit A5a-F11); fit() checks them again.
	auto check = [](Isolate &iso, const std::string &e) {
		if (!e.empty()) iso.raise(String(e.c_str()), 0);
	};

	rt.add_function("set_fixed", [check](Isolate &iso, stats::PriorSpec &prior, double mean, double sd) {
		check(iso, stats::check_normal_prior("set_fixed", mean, sd));
		prior.fixed_effects.mean = mean;
		prior.fixed_effects.sd = sd;
		prior.fixed_auto = false;
	});
	rt.add_function("set_fixed",
	                [check](Isolate &iso, stats::PriorSpec &prior, const String &name, double mean, double sd) {
		check(iso, stats::check_normal_prior("set_fixed", mean, sd));
		stats::NormalPrior np;
		np.mean = mean;
		np.sd = sd;
		prior.coefficient_priors[name] = np;
	});

	auto parse_variance_type = [](Isolate &iso, const String &s) -> stats::VariancePriorType {
		if (s == "pc") return stats::VariancePriorType::PC;
		if (s == "half_cauchy") return stats::VariancePriorType::HalfCauchy;
		if (s == "half_normal") return stats::VariancePriorType::HalfNormal;
		iso.raise(String::format("Unknown variance prior type: \"%s\". Expected \"pc\", "
		                         "\"half_cauchy\", or \"half_normal\"", s.data()), 0);
	};

	rt.add_function("set_variance",
	                [parse_variance_type, check](Isolate &iso, stats::PriorSpec &prior, const String &type, double param1) {
		auto t = parse_variance_type(iso, type);
		check(iso, stats::check_variance_prior("set_variance", t, param1, prior.variance_components.param2));
		prior.variance_components.type = t;
		prior.variance_components.param1 = param1;
		prior.variance_auto = false;
	});
	rt.add_function("set_variance",
	                [parse_variance_type, check](Isolate &iso, stats::PriorSpec &prior, const String &type,
	                                      double param1, double param2) {
		check(iso, stats::check_variance_prior("set_variance", parse_variance_type(iso, type), param1, param2));
		prior.variance_components.type = parse_variance_type(iso, type);
		prior.variance_components.param1 = param1;
		prior.variance_components.param2 = param2;
		prior.variance_auto = false;
	});
	rt.add_function("set_residual",
	                [parse_variance_type, check](Isolate &iso, stats::PriorSpec &prior, const String &type, double param1) {
		auto t = parse_variance_type(iso, type);
		check(iso, stats::check_variance_prior("set_residual", t, param1, prior.residual.param2));
		prior.residual.type = t;
		prior.residual.param1 = param1;
		prior.residual_auto = false;
	});
	rt.add_function("set_residual",
	                [parse_variance_type, check](Isolate &iso, stats::PriorSpec &prior, const String &type,
	                                      double param1, double param2) {
		check(iso, stats::check_variance_prior("set_residual", parse_variance_type(iso, type), param1, param2));
		prior.residual.type = parse_variance_type(iso, type);
		prior.residual.param1 = param1;
		prior.residual.param2 = param2;
		prior.residual_auto = false;
	});
	rt.add_function("set_negbin_theta", [check](Isolate &iso, stats::PriorSpec &prior, double shape, double rate) {
		check(iso, stats::check_gamma_prior("set_negbin_theta", shape, rate));
		prior.negbin_theta.shape = shape;
		prior.negbin_theta.rate = rate;
	});
	rt.add_function("set_beta_phi", [check](Isolate &iso, stats::PriorSpec &prior, double shape, double rate) {
		check(iso, stats::check_gamma_prior("set_beta_phi", shape, rate));
		prior.beta_phi.shape = shape;
		prior.beta_phi.rate = rate;
	});
	// LKJ prior on the random-effect correlation matrix. Density:
	// p(R | η) ∝ |R|^(η − 1). η = 1 is uniform over correlation matrices;
	// η > 1 concentrates toward the identity; η < 1 pushes toward strongly
	// correlated random terms. η = 2 gives a mildly regularising prior.
	rt.add_function("set_lkj", [check](Isolate &iso, stats::PriorSpec &prior, double eta) {
		check(iso, stats::check_lkj_prior("set_lkj", eta));
		prior.lkj_eta = eta;
		prior.lkj_auto = false;
	});

	// Prior of the degrees of freedom ν of the Student t: set_student_nu(prior,
	// "gamma", shape, rate) (the default is Gamma(2, 0.1)) or
	// set_student_nu(prior, "uniform", lower, upper), within [2, 1000].
	rt.add_function("set_student_nu", [check](Isolate &iso, stats::PriorSpec &prior, const String &type, double a,
	                                          double b) {
		if (type == "gamma")
		{
			check(iso, stats::check_gamma_prior("set_student_nu", a, b));
			prior.student_nu = stats::GammaPrior{a, b};
		}
		else if (type == "uniform")
		{
			check(iso, stats::check_uniform_nu_prior("set_student_nu", a, b));
			prior.student_nu = stats::UniformPrior{a, b};
		}
		else
		{
			iso.raise(String::format("set_student_nu: unknown prior type \"%s\". Expected \"gamma\" or \"uniform\"",
			                         type.data()), 0);
		}
	});

	// ── Model fields (the old model_get_field dispatcher, ~60 keys) ─────

	auto string_list = [](const Array<String> &a) { return make_list(a); };

	rt.add_field<Model>("formula", [](const Model &m) { return m.formula; });
	rt.add_field<Model>("family", [](const Model &m) { return m.family; });
	rt.add_field<Model>("link", [](const Model &m) { return m.link; });
	rt.add_field<Model>("nobs", [](const Model &m) { return m.nobs; });
	rt.add_field<Model>("aic", [](const Model &m) { return m.aic; });
	rt.add_field<Model>("bic", [](const Model &m) { return m.bic; });
	rt.add_field<Model>("loglik", [](const Model &m) { return m.loglik; });
	rt.add_field<Model>("deviance", [](const Model &m) { return m.deviance; });
	rt.add_field<Model>("residual_deviance", [](const Model &m) { return m.residual_deviance; });
	rt.add_field<Model>("null_deviance", [](const Model &m) { return m.null_deviance; });
	rt.add_field<Model>("df_null", [](const Model &m) { return m.df_null; });
	rt.add_field<Model>("r2", [](const Model &m) { return m.r2; });
	rt.add_field<Model>("adj_r2", [](const Model &m) { return m.adj_r2; });
	rt.add_field<Model>("r2_marginal", [](const Model &m) { return m.r2_marginal; });
	rt.add_field<Model>("r2_conditional", [](const Model &m) { return m.r2_conditional; });
	rt.add_field<Model>("rse", [](const Model &m) { return m.rse; });
	rt.add_field<Model>("df", [](const Model &m) { return m.df_residual; });
	rt.add_field<Model>("theta", [](const Model &m) { return m.theta; });
	rt.add_field<Model>("phi", [](const Model &m) { return m.phi; });
	rt.add_field<Model>("sigma", [](const Model &m) { return m.sigma; });
	rt.add_field<Model>("nu", [](const Model &m) { return m.nu; });
	rt.add_field<Model>("converged", [](const Model &m) { return m.converged; });
	rt.add_field<Model>("niter", [](const Model &m) { return intptr_t(m.niter); });
	rt.add_field<Model>("optimizer", [](const Model &m) { return m.optimizer; });
	rt.add_field<Model>("well_identified", [](const Model &m) { return m.well_identified; });
	rt.add_field<Model>("warning", [](const Model &m) { return m.fit_warning; });
	rt.add_field<Model>("prior_warning", [](const Model &m) { return m.prior_warning; });
	rt.add_field<Model>("fitted", [](const Model &m) { return to_numarray(m.fitted); });
	rt.add_field<Model>("residuals", [](const Model &m) { return to_numarray(m.residuals); });
	rt.add_field<Model>("estimation",
	                    [](const Model &m) { return String(stats::estimation_name(m.estimation)); });
	// Surface the ML/REML choice for frequentist Gaussian LMMs. For Bayesian
	// fits this returns "ML" (the engine uses ML internally), and the user
	// should rely on `estimation` to distinguish Bayesian from frequentist.
	rt.add_field<Model>("fit_method", [](const Model &m) {
		// GAMs: the smoothing criterion, "REML", "ML", "GCV" or "UBRE" (audit A4-F8).
		return String(m.fit_method_name());
	});
	// AR(1) residuals (Gaussian GAMs): rho (0 without AR), the number of
	// series, the normalized residuals (mgcv's std.rsd), and the smoothing
	// criterion at the optimum (mgcv's gcv.ubre).
	rt.add_field<Model>("rho", [](const Model &m) { return m.has_ar() ? m.ar.rho : 0.0; });
	rt.add_field<Model>("ar_series", [](const Model &m) { return intptr_t(m.has_ar() ? m.ar_starts.size() : 0); });
	// Nodes of the quadrature of the likelihood (the "quadrature" option; 1: the Laplace approximation), and the
	// log-likelihood less its value by a finer rule at the estimates (nan without quadrature).
	rt.add_field<Model>("quadrature", [](const Model &m) { return intptr_t(m.quadrature > 1 ? m.quadrature : 1); });
	rt.add_field<Model>("quadrature_error", [](const Model &m) { return m.quadrature_error; });
	rt.add_field<Model>("quadrature_shift", [](const Model &m) { return m.quadrature_shift; });
	rt.add_field<Model>("normalized_residuals", [](const Model &m) {
		return to_numarray(m.has_ar() ? m.ar_residuals : m.residuals);
	});
	rt.add_field<Model>("smoothing_score", [](const Model &m) { return m.smoothing_score; });
	rt.add_field<Model>("log_marginal", [](const Model &m) { return m.log_marginal; });
	rt.add_field<Model>("log_marginal_se", [](const Model &m) { return m.log_marginal_se; });
	rt.add_field<Model>("waic", [](const Model &m) { return m.waic; });
	rt.add_field<Model>("p_waic", [](const Model &m) { return m.p_waic; });
	rt.add_field<Model>("lppd", [](const Model &m) { return m.lppd; });
	rt.add_field<Model>("se_waic", [](const Model &m) { return m.se_waic; });
	rt.add_field<Model>("loo_ic", [](const Model &m) { return m.loo_ic; });
	rt.add_field<Model>("p_loo", [](const Model &m) { return m.p_loo; });
	rt.add_field<Model>("se_loo", [](const Model &m) { return m.se_loo; });
	rt.add_field<Model>("mcse_loo", [](const Model &m) { return m.mcse_loo; });
	rt.add_field<Model>("pareto_k", [](const Model &m) { return to_numarray(m.pareto_k); });
	rt.add_field<Model>("pareto_k_threshold", [](const Model &m) { return m.pareto_k_threshold; });
	rt.add_field<Model>("loo_flagged", [](const Model &m) { return to_numarray(m.loo_flagged); });
	rt.add_field<Model>("p_waic_i", [](const Model &m) { return to_numarray(m.p_waic_i); });
	// The functions that read the coefficients, and the arrays that have one value per coefficient.
	register_model_functions(rt, [](const std::vector<ResultColumn> &columns, const String &label) -> Variant {
		const auto &first = columns.front();
		auto ds = Dataset::create_empty(intptr_t(first.numeric ? first.numbers.size() : first.texts.size()));
		for (auto &c : columns)
		{
			if (c.numeric) ds->add_numeric_column(c.name, c.numbers);
			else ds->add_text_column(c.name, c.texts);
		}
		ds->set_label(label, false);
		return Variant::make(ds);
	});
	// Fixed-effect inference (frequentist).
	rt.add_field<Model>("se", [](const Model &m) { return to_numarray(m.se); });
	// The df of the reference distribution of each coefficient's test (see
	// Model::coef_df): Satterthwaite's for Gaussian mixed models, n - p for
	// linear models, n - edf for Gaussian GAMs, inf for z tests; NaN where it
	// could not be computed. Empty for Bayesian fits.
	rt.add_field<Model>("coef_df", [](const Model &m) { return to_numarray(m.coef_df); });
	// Names: coefficients and (Bayesian) hyperparameters.
	rt.add_field<Model>("coef_names", [string_list](const Model &m) { return string_list(m.coef_names); });
	rt.add_field<Model>("hyper_names", [string_list](const Model &m) { return string_list(m.hyper_names); });
	// Hyperparameter posteriors (Bayesian mixed/Gaussian only).
	rt.add_field<Model>("hyper_posterior_mean", [](const Model &m) { return to_numarray(m.hyper_posterior_mean); });
	rt.add_field<Model>("hyper_posterior_sd", [](const Model &m) { return to_numarray(m.hyper_posterior_sd); });
	rt.add_field<Model>("hyper_ci_lower", [](const Model &m) { return to_numarray(m.hyper_ci_lower); });
	rt.add_field<Model>("hyper_ci_upper", [](const Model &m) { return to_numarray(m.hyper_ci_upper); });
	// Integration over the hyperparameters (Bayesian fits): number of points,
	// effective sample size of their weights (NaN for the deterministic rules).
	rt.add_field<Model>("integration_points", [](const Model &m) { return m.integration_points; });
	rt.add_field<Model>("integration_ess", [](const Model &m) { return m.integration_ess; });

	// Random-effects summary (frequentist mixed models): flat "sd(term|group)"
	// layout parallel to hyper_*, plus a final "sd(residual)" for Gaussian.
	rt.add_field<Model>("ranef_names", [](const Model &m) {
		List items;
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			auto &re = m.random_effects[g];
			for (intptr_t t = 0; t < re.term_names.size(); t++)
			{
				std::string name = "sd("
					+ std::string(re.term_names[t].data(), (size_t) re.term_names[t].size())
					+ "|"
					+ std::string(re.group_name.data(), (size_t) re.group_name.size())
					+ ")";
				items.append(Variant::make(String(name.data(), (intptr_t) name.size())));
			}
		}
		if (m.is_gaussian() && m.has_random_effects())
			items.append(Variant::make(String("sd(residual)")));
		return items;
	});
	rt.add_field<Model>("ranef_sd", [](const Model &m) {
		Array<double> sds;
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			auto &re = m.random_effects[g];
			for (intptr_t t = 0; t < re.term_names.size(); t++)
			{
				double var = (t < re.variance.size()) ? re.variance[t] : 0.0;
				sds.append(std::sqrt(std::max(var, 0.0)));
			}
		}
		if (m.is_gaussian() && m.has_random_effects())
			sds.append(m.rse);
		return to_numarray(sds);
	});

	// Smooth terms (GAM only): parallel arrays, one entry per s() term in
	// formula order (by-factor smooths in by-level order, matching the summary).
	rt.add_field<Model>("smooth_names", [](const Model &m) {
		// The labels of the summary (stats::smooth_term_label): s(x),
		// s(x):g[a] (by-factor), s(x):g[b-a] (difference), s(g, bs=re),
		// s(g):x (random slope), s(x, g, bs=fs), te(x,z).
		List items;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			items.append(Variant::make(stats::smooth_term_label(m.smooth_terms[i])));
		return items;
	});
	rt.add_field<Model>("smooth_edf", [](const Model &m) {
		Array<double> edfs;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			edfs.append(m.smooth_terms[i].edf);
		return to_numarray(edfs);
	});
	rt.add_field<Model>("smooth_F", [](const Model &m) {
		Array<double> Fs;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			Fs.append(m.smooth_terms[i].F_stat);
		return to_numarray(Fs);
	});
	// Ref.df of the test of each smooth term (the summary's column).
	rt.add_field<Model>("smooth_ref_df", [](const Model &m) {
		Array<double> Fs;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			Fs.append(m.smooth_terms[i].ref_df);
		return to_numarray(Fs);
	});
	rt.add_field<Model>("smooth_p", [](const Model &m) {
		Array<double> ps;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			ps.append(m.smooth_terms[i].p_value);
		return to_numarray(ps);
	});
	// The per-penalty-block log10(λ) selected by the GCV inner loop; empty for
	// non-GAM models.
	rt.add_field<Model>("smooth_log_lambda", [](const Model &m) {
		Array<double> lls;
		for (intptr_t i = 0; i < m.smooth_log_lambda.size(); i++)
			lls.append(m.smooth_log_lambda[i]);
		return to_numarray(lls);
	});
	rt.add_field<Model>("n_smooth", [](const Model &m) { return m.smooth_terms.size(); });

	// ── Dataset / Concordance fields ────────────────────────────

	// nrow(t) and ncol(t) as functions too, as for an Array: the fields t.nrow and t.ncol are the usual spelling, but
	// a script that treats a table like an Array should not fail on it.
	rt.add_function("nrow", [](DataTable &t) -> intptr_t { t.open(); return t.row_count(); });
	rt.add_function("ncol", [](DataTable &t) -> intptr_t { t.open(); return t.column_count(); });

	rt.add_field<Dataset>("path", [](const Dataset &ds) { return ds.path(); });
	rt.add_field<Dataset>("label", [](const Dataset &ds) { return ds.label(); });
	rt.add_field<Dataset>("nrow", [](Dataset &ds) { ds.open(); return ds.row_count(); });
	rt.add_field<Dataset>("length", [](Dataset &ds) { ds.open(); return ds.row_count(); });
	rt.add_field<Dataset>("ncol", [](Dataset &ds) { ds.open(); return ds.column_count(); });
	rt.add_field<Dataset>("empty", [](Dataset &ds) { ds.open(); return ds.empty(); });
	rt.add_field<Dataset>("headers", [](Dataset &ds) {
		ds.open();
		List out;
		for (intptr_t j = 0; j < ds.column_count(); j++)
			out.append(Variant::make(ds.get_header(j)));
		return out;
	});

	rt.add_field<Concordance>("path", [](const Concordance &conc) { return conc.path(); });
	rt.add_field<Concordance>("label", [](const Concordance &conc) { return conc.label(); });
	rt.add_field<Concordance>("nrow", [](Concordance &conc) { conc.open(); return conc.row_count(); });
	rt.add_field<Concordance>("length", [](Concordance &conc) { conc.open(); return conc.row_count(); });
	rt.add_field<Concordance>("ncol", [](Concordance &conc) { conc.open(); return conc.column_count(); });
	rt.add_field<Concordance>("empty", [](Concordance &conc) { conc.open(); return conc.empty(); });
	rt.add_field<Concordance>("headers", [](Concordance &conc) {
		conc.open();
		List out;
		for (intptr_t j = 0; j < conc.column_count(); j++)
			out.append(Variant::make(conc.get_header(j)));
		return out;
	});
	rt.add_field<Concordance>("target_count", [](Concordance &conc) {
		conc.open();
		return intptr_t(conc.target_count());
	});
}

} // namespace phonometrica
