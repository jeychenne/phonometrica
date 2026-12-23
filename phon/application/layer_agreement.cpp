/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>
#include <phon/application/conc/concordance.hpp>
#include <phon/application/conc/match.hpp>
#include <phon/application/layer_agreement.hpp>
#include <phon/application/protocol.hpp>
#include <phon/application/protocol_apply.hpp>
#include <phon/regex.hpp>

namespace phonometrica {

namespace {

constexpr double NOT_A_NUMBER = std::numeric_limits<double>::quiet_NaN();

// Margin for the comparisons of times, in seconds: 0.120 - 0.100 is slightly more than 0.020 in binary.
constexpr double TIME_MARGIN = 1e-9;

// An event with a label.
struct Item
{
	intptr_t index; // in the layer
	double start, end;
	String label;
};

typedef std::vector<Item> Items;

// Positions in the two lists of items of a pair of layers.
typedef std::pair<size_t, size_t> ItemPair;

Items labelled_events(const Layer &layer)
{
	Items items;
	for (intptr_t i = 0; i < layer.events.size(); i++)
	{
		const auto &event = layer.events[i];
		String label = event.text;
		label.trim();
		if (!label.empty()) items.push_back({i, event.start, event.end, label});
	}
	std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.start < b.start; });
	return items;
}

// The pairs of events that satisfy the overlap rule, best pair first when several compete for an event. The result does
// not depend on the order of the layers. It is sorted by position in the first list.
std::vector<ItemPair> pair_by_overlap(const Items &a, const Items &b, bool instants, double tolerance)
{
	// The last end in b up to each position: it tells where to start looking, even if intervals of b overlap each other.
	std::vector<double> last_end(b.size());
	for (size_t j = 0; j < b.size(); j++) {
		last_end[j] = (j == 0) ? b[j].end : std::max(last_end[j - 1], b[j].end);
	}

	// Lower costs are better: distance between instants, or share of the longer interval that is not covered.
	std::vector<std::tuple<double, double, double, ItemPair>> candidates;
	const double margin = instants ? tolerance + TIME_MARGIN : 0;
	for (size_t i = 0; i < a.size(); i++)
	{
		auto first = std::lower_bound(last_end.begin(), last_end.end(), a[i].start - margin) - last_end.begin();
		for (size_t j = size_t(first); j < b.size() && b[j].start <= a[i].end + margin; j++)
		{
			double cost;
			if (instants)
			{
				cost = std::abs(a[i].start - b[j].start);
				if (cost > margin) continue;
			}
			else
			{
				double overlap = std::min(a[i].end, b[j].end) - std::max(a[i].start, b[j].start);
				double longer = std::max(a[i].end - a[i].start, b[j].end - b[j].start);
				if (overlap <= longer / 2 + TIME_MARGIN) continue;
				cost = 1 - overlap / longer;
			}
			// Ties: the earlier pair first, in a way that is the same if the layers are exchanged.
			candidates.emplace_back(cost, std::min(a[i].start, b[j].start), std::max(a[i].start, b[j].start), ItemPair{i, j});
		}
	}
	std::sort(candidates.begin(), candidates.end());

	std::vector<ItemPair> pairs;
	std::vector<bool> used_a(a.size()), used_b(b.size());
	for (auto &candidate : candidates)
	{
		auto [i, j] = std::get<3>(candidate);
		if (used_a[i] || used_b[j]) continue;
		used_a[i] = used_b[j] = true;
		pairs.emplace_back(i, j);
	}
	std::sort(pairs.begin(), pairs.end());

	return pairs;
}

std::vector<ItemPair> pair_by_order(const Items &a)
{
	std::vector<ItemPair> pairs;
	for (size_t i = 0; i < a.size(); i++) pairs.emplace_back(i, i);
	return pairs;
}

// Whether the order can replace the overlap rule, whose pairs are given (see compare_layers).
bool order_completes(const Items &a, const Items &b, const std::vector<ItemPair> &by_overlap)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); i++) {
		if (a[i].label != b[i].label) return false;
	}
	for (auto &[i, j] : by_overlap) {
		if (i != j) return false;
	}
	return !by_overlap.empty() || a.empty();
}

// Agreement between two lists of labels, one per event.
LabelAgreement compare_labels(const String &name, const std::vector<String> &first, const std::vector<String> &second)
{
	LabelAgreement result;
	result.name = name;

	std::map<String, intptr_t> frequency;
	for (auto &label : first) frequency[label]++;
	for (auto &label : second) frequency[label]++;
	std::vector<std::pair<String, intptr_t>> sorted(frequency.begin(), frequency.end());
	std::stable_sort(sorted.begin(), sorted.end(), [](auto &x, auto &y) { return x.second > y.second; });

	std::map<String, intptr_t> number;
	for (auto &[label, count] : sorted)
	{
		number[label] = result.categories.size();
		result.categories.append(label);
	}

	std::vector<intptr_t> x, y;
	for (size_t k = 0; k < first.size(); k++)
	{
		x.push_back(number[first[k]]);
		y.push_back(number[second[k]]);
		result.table[{x.back(), y.back()}]++;
	}
	result.kappa = stats::cohen_kappa(x, y, result.categories.size());

	return result;
}

double median(std::vector<double> x)
{
	std::sort(x.begin(), x.end());
	size_t n = x.size();
	return (n % 2 == 1) ? x[n / 2] : (x[n / 2 - 1] + x[n / 2]) / 2;
}

BoundaryAgreement compare_boundaries(const std::vector<double> &differences)
{
	BoundaryAgreement result;
	result.count = intptr_t(differences.size());
	if (differences.empty()) return result;

	std::vector<double> absolute;
	for (double d : differences) absolute.push_back(std::abs(d));
	result.median = median(differences);
	result.median_absolute = median(absolute);
	result.identical = std::all_of(absolute.begin(), absolute.end(), [](double d) { return d <= TIME_MARGIN; });
	for (int k = 0; k < 3; k++)
	{
		auto n = std::count_if(absolute.begin(), absolute.end(), [k](double d) {
			return d <= BoundaryAgreement::THRESHOLDS[k] + TIME_MARGIN;
		});
		result.within[k] = double(n) / double(absolute.size());
	}

	return result;
}

// Rounded to the microsecond: a difference of 0.030 s is 29.9999999999998 ms in binary.
double milliseconds(double seconds)
{
	return std::round(seconds * 1e6) / 1e3;
}

// Fills result.fields with the agreement on each field of the protocol, for the pairs whose labels both follow it.
void compare_fields(LayerAgreement &result, const Protocol &protocol)
{
	// The same check as validate_layer(): each field must have one of the values it lists.
	Regex valid(protocol_pattern(protocol), protocol.case_sensitive() ? Regex::None : Regex::Caseless);
	Array<String> codes1, codes2;
	for (auto &event : result.events)
	{
		if (!event.paired()) continue;
		if (valid.match(event.label1) && valid.match(event.label2))
		{
			codes1.append(event.label1);
			codes2.append(event.label2);
		}
		else
		{
			result.invalid_pairs++;
		}
	}

	auto split1 = apply_protocol(codes1, protocol);
	auto split2 = apply_protocol(codes2, protocol);
	// A field whose match_all is stricter than its values can still reject a valid label.
	std::vector<bool> rejected(size_t(codes1.size()));
	for (auto row : split1.failed_rows) rejected[size_t(row)] = true;
	for (auto row : split2.failed_rows) rejected[size_t(row)] = true;
	result.invalid_pairs += std::count(rejected.begin(), rejected.end(), true);

	for (intptr_t f = 0; f < split1.headers.size(); f++)
	{
		std::vector<String> x, y;
		for (size_t k = 0; k < rejected.size(); k++)
		{
			if (rejected[k]) continue;
			x.push_back(split1.columns[f][intptr_t(k)]);
			y.push_back(split2.columns[f][intptr_t(k)]);
		}
		result.fields.push_back(compare_labels(split1.headers[f], x, y));
	}
}

} // namespace

bool LabelAgreement::has_kappa() const
{
	return !std::isnan(kappa.kappa);
}

bool LabelAgreement::has_interval() const
{
	return has_kappa() && kappa.se > 0;
}

double LabelAgreement::kappa_low() const
{
	return has_interval() ? std::max(-1.0, kappa.kappa - 1.959963984540054 * kappa.se) : NOT_A_NUMBER;
}

double LabelAgreement::kappa_high() const
{
	return has_interval() ? std::min(1.0, kappa.kappa + 1.959963984540054 * kappa.se) : NOT_A_NUMBER;
}

std::vector<std::pair<std::pair<intptr_t, intptr_t>, intptr_t>> LabelAgreement::confusions() const
{
	std::vector<std::pair<std::pair<intptr_t, intptr_t>, intptr_t>> result;
	for (auto &cell : table) {
		if (cell.first.first != cell.first.second) result.emplace_back(cell);
	}
	std::stable_sort(result.begin(), result.end(), [](auto &x, auto &y) { return x.second > y.second; });
	return result;
}

LayerAgreement compare_layers(std::span<const LayerPair> layers, const AgreementOptions &options)
{
	LayerAgreement result;
	if (!layers.empty()) result.instants = layers.front().first->has_instants;

	std::vector<std::pair<Items, Items>> items;
	std::vector<std::vector<ItemPair>> pairs;
	bool automatic = options.pairing == PairingRule::Automatic;
	bool by_order = options.pairing != PairingRule::Overlap;

	for (auto &pair : layers)
	{
		if (pair.first->has_instants != pair.second->has_instants) {
			throw error("%: a layer of intervals cannot be compared with a layer of instants", pair.name);
		}
		if (pair.first->has_instants != result.instants) {
			throw error("%: the layers must all contain intervals, or all contain instants", pair.name);
		}
		items.emplace_back(labelled_events(*pair.first), labelled_events(*pair.second));
		auto &[a, b] = items.back();
		if (options.pairing == PairingRule::Order && a.size() != b.size())
		{
			throw error("%: the events cannot be paired by order, because the layers do not have the same number of "
			            "labelled events (% and %)", pair.name, intptr_t(a.size()), intptr_t(b.size()));
		}
		if (options.pairing != PairingRule::Order)
		{
			pairs.push_back(pair_by_overlap(a, b, result.instants, options.instant_tolerance));
			if (automatic) by_order = by_order && order_completes(a, b, pairs.back());
		}
		result.count1 += intptr_t(a.size());
		result.count2 += intptr_t(b.size());
	}
	if (result.count1 + result.count2 == 0 && automatic) by_order = false;
	result.pairing = by_order ? PairingRule::Order : PairingRule::Overlap;
	if (by_order)
	{
		pairs.clear();
		for (auto &item : items) pairs.push_back(pair_by_order(item.first));
	}

	const bool ignore_case = options.protocol && !options.protocol->case_sensitive();
	std::vector<String> labels1, labels2;
	std::vector<double> starts, ends;

	for (size_t s = 0; s < items.size(); s++)
	{
		auto &[a, b] = items[s];
		std::vector<ComparedEvent> events;
		std::vector<bool> used_a(a.size()), used_b(b.size());
		for (auto &[i, j] : pairs[s])
		{
			used_a[i] = used_b[j] = true;
			auto x = ignore_case ? a[i].label.to_lower() : a[i].label;
			auto y = ignore_case ? b[j].label.to_lower() : b[j].label;
			ComparedEvent event { intptr_t(s), a[i].index, b[j].index, a[i].label, b[j].label,
			                      b[j].start - a[i].start, b[j].end - a[i].end, x == y };
			starts.push_back(event.start_difference);
			ends.push_back(event.end_difference);
			labels1.push_back(std::move(x));
			labels2.push_back(std::move(y));
			events.push_back(std::move(event));
			result.paired++;
		}
		for (size_t i = 0; i < a.size(); i++) {
			if (!used_a[i]) events.push_back({ intptr_t(s), a[i].index, -1, a[i].label, String(), NOT_A_NUMBER, NOT_A_NUMBER, false });
		}
		for (size_t j = 0; j < b.size(); j++) {
			if (!used_b[j]) events.push_back({ intptr_t(s), -1, b[j].index, String(), b[j].label, NOT_A_NUMBER, NOT_A_NUMBER, false });
		}
		auto &pair = layers[s];
		auto time = [&pair](const ComparedEvent &e) {
			return e.first >= 0 ? pair.first->events[e.first].start : pair.second->events[e.second].start;
		};
		std::stable_sort(events.begin(), events.end(), [&time](auto &x, auto &y) { return time(x) < time(y); });
		std::move(events.begin(), events.end(), std::back_inserter(result.events));
	}

	const auto total = result.count1 + result.count2;
	result.event_agreement = (total > 0) ? 2.0 * double(result.paired) / double(total) : NOT_A_NUMBER;
	result.labels = compare_labels(String(), labels1, labels2);
	result.start = compare_boundaries(starts);
	if (!result.instants) result.end = compare_boundaries(ends);
	if (options.protocol) compare_fields(result, *options.protocol);

	return result;
}

bool is_disagreement(const ComparedEvent &event, const LayerAgreement &agreement, const DisagreementOptions &options)
{
	if (!event.paired()) return options.unpaired;
	if (!event.same_label && options.labels) return true;
	if (!options.boundaries) return false;
	const double threshold = options.boundary_threshold + TIME_MARGIN;

	return std::abs(event.start_difference) > threshold
	       || (!agreement.instants && std::abs(event.end_difference) > threshold);
}

Handle<Concordance>
create_disagreement_concordance(const Handle<Annotation> &annot, intptr_t layer1, intptr_t layer2,
                                const LayerAgreement &agreement, const DisagreementOptions &options)
{
	if (annot->path().empty()) {
		throw error("The annotation has no file yet: save it first");
	}

	auto layer_name = [&annot](intptr_t i) {
		auto name = annot->layers()[i].label;
		return name.empty() ? String::format("layer %ld", long(i + 1)) : name;
	};
	const String only1 = String("only in ") + layer_name(layer1);
	const String only2 = String("only in ") + layer_name(layer2);

	Array<AutoMatch> matches;
	Concordance::AuxColumn kind, label1, label2, start, end;
	kind.header = "Disagreement";
	label1.header = "Label 1";
	label2.header = "Label 2";
	start.header = agreement.instants ? "Time difference" : "Start difference";
	end.header = "End difference";
	start.type = end.type = Concordance::AuxColumnType::Numeric;
	start.unit = end.unit = "ms";

	for (auto &e : agreement.events)
	{
		if (!is_disagreement(e, agreement, options)) continue;
		const auto layer = e.first >= 0 ? layer1 : layer2;
		const auto &event = annot->layers()[layer].events[e.first >= 0 ? e.first : e.second];
		matches.append(std::make_unique<QueryMatch>(annot,
			std::make_unique<QueryMatch::Target>(event.start, event.end, event.text, layer, 0, true)));

		kind.text_data.append(!e.paired() ? (e.first >= 0 ? only1 : only2) : String(e.same_label ? "boundary" : "label"));
		label1.text_data.append(e.label1);
		label2.text_data.append(e.label2);
		start.num_data.append(milliseconds(e.start_difference));
		end.num_data.append(milliseconds(e.end_difference));
	}

	int context_length = 0; // unused with labels
	auto conc = Handle<Concordance>::make(1, Concordance::Context::Labels, context_length, std::move(matches), nullptr);
	Array<Concordance::AuxColumn> columns;
	columns.append(std::move(kind));
	columns.append(std::move(label1));
	columns.append(std::move(label2));
	columns.append(std::move(start));
	if (!agreement.instants) columns.append(std::move(end));
	conc->append_aux_columns(std::move(columns));
	conc->set_label(String("Disagreements between ") + layer_name(layer1) + " and " + layer_name(layer2), false);

	return conc;
}

} // namespace phonometrica
