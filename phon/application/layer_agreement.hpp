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
 * Purpose: agreement between two layers that describe the same recording: two codings by different people, or the     *
 * output of an automatic tool and its correction. The events of the two layers are paired, and the measures are       *
 * calculated on the pairs: proportion of events found in both layers, Cohen's kappa on the labels (for the whole      *
 * label and, with a coding protocol, for each of its fields), and differences between the boundaries.                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_LAYER_AGREEMENT_HPP
#define PHONOMETRICA_LAYER_AGREEMENT_HPP

#include <map>
#include <span>
#include <utility>
#include <vector>
#include <phon/string.hpp>
#include <phon/statistics/statistics.hpp>
#include <phon/application/annotation.hpp>

namespace phonometrica {

class Concordance;
class Protocol;

// The rule that pairs the events of two layers. Events without a label (empty, or white space only) are left out.
enum class PairingRule
{
	// By order if this only completes the pairs found by overlap (see compare_layers), by overlap otherwise.
	Automatic,

	// Intervals: those that overlap for more than half of the longer one. In layers whose intervals do not overlap each
	// other, an interval has at most one such partner. Instants: those that are at most `instant_tolerance` apart, the
	// closest first.
	Overlap,

	// The first event with the first, the second with the second, and so on: both layers must have the same number of
	// events. For the boundaries of an alignment that was corrected by hand: the overlap rule would leave out the short
	// segments that moved most, i.e. the largest errors.
	Order
};

struct AgreementOptions final
{
	PairingRule pairing = PairingRule::Automatic;
	double instant_tolerance = 0.050; // in seconds
	const Protocol *protocol = nullptr;
};

// Two layers of the same type (intervals or instants) that cover the same recording. `name` is used in messages.
struct LayerPair final
{
	const Layer *first;
	const Layer *second;
	String name;
};

// An event of either layer, with its partner in the other one if it has one.
struct ComparedEvent final
{
	intptr_t source;         // 0-based index of the pair of layers
	intptr_t first, second;  // 0-based indices of the events in their layers; -1 if the event is not in this layer
	String label1, label2;   // without the white space at both ends; empty if there is no event
	double start_difference; // second layer minus first layer, in seconds; NaN if the event has no partner
	double end_difference;
	bool same_label;         // false if the event has no partner

	bool paired() const { return first >= 0 && second >= 0; }
};

// Agreement on the labels of the paired events, or on one field of these labels.
struct LabelAgreement final
{
	String name;               // name of the field; empty for the whole label
	Array<String> categories;  // the labels in use, by decreasing frequency
	std::map<std::pair<intptr_t, intptr_t>, intptr_t> table; // (first, second) -> number of events, if not 0
	stats::CohenKappa kappa;

	// Whether kappa has a value, and whether it has a confidence interval (perfect agreement has none).
	bool has_kappa() const;
	bool has_interval() const;
	double kappa_low() const;  // 95 % confidence interval
	double kappa_high() const;

	// The cells of the table where the labels differ, by decreasing frequency.
	std::vector<std::pair<std::pair<intptr_t, intptr_t>, intptr_t>> confusions() const;
};

// Differences between the boundaries of the paired events, second layer minus first layer, in seconds.
struct BoundaryAgreement final
{
	static constexpr double THRESHOLDS[3] = { 0.010, 0.020, 0.050 };

	intptr_t count = 0;
	double median = 0;          // systematic shift
	double median_absolute = 0;
	double within[3] = {};      // proportion of the differences up to each threshold
	bool identical = false;     // there is no difference at all
};

struct LayerAgreement final
{
	bool instants = false;
	PairingRule pairing = PairingRule::Overlap; // the rule that was applied: never Automatic

	// Every event with a label, in chronological order within each pair of layers.
	std::vector<ComparedEvent> events;

	intptr_t count1 = 0, count2 = 0; // events with a label in each layer
	intptr_t paired = 0;

	// 2 * paired / (count1 + count2); NaN if there is no event.
	double event_agreement = 0;

	LabelAgreement labels;

	// One item per field of the protocol, on the pairs whose labels both follow it.
	std::vector<LabelAgreement> fields;
	intptr_t invalid_pairs = 0; // pairs left out of the fields

	BoundaryAgreement start, end;    // instants: `start` is the time, `end` is not used
};

// Compares pairs of layers and pools their events: one pair of layers for the two codings of a recording, one per
// recording for a corpus. Events are only paired within a pair of layers, and the measures are calculated once, on all
// the pairs of events.
//
// The automatic rule pairs the events by order if, in every pair of layers, the sequences of labels are identical and
// this keeps all the pairs that the overlap rule finds (at least one). Identical sequences are not enough: if each of
// two coders missed a different token of the same category, the order would pair each token with its neighbor.
//
// Labels are compared exactly, except that case is ignored if the protocol ignores it.
//
// Throws if the two layers of a pair are of different types, if the pairs are not all of the same type, if the events
// cannot be paired by order when this is asked for, or if a pattern of the protocol does not compile.
LayerAgreement compare_layers(std::span<const LayerPair> layers, const AgreementOptions &options = {});

// The rows of a concordance of disagreements.
struct DisagreementOptions final
{
	bool labels = true;       // paired events whose labels differ
	bool unpaired = true;     // events of one layer only
	bool boundaries = false;  // paired events with a boundary that differs by more than `boundary_threshold`
	double boundary_threshold = 0.020;
};

bool is_disagreement(const ComparedEvent &event, const LayerAgreement &agreement, const DisagreementOptions &options);

// A concordance with one row per disagreement between two layers of `annot` (0-based indices), of which `agreement` is
// the comparison. The target is the event of the first layer or, if it is only there, that of the second layer. The kind of
// disagreement, both labels and the differences between the boundaries (in ms) are in added columns. The annotation
// must have a file. The concordance is not added to the project.
Handle<Concordance>
create_disagreement_concordance(const Handle<Annotation> &annot, intptr_t layer1, intptr_t layer2,
                                const LayerAgreement &agreement, const DisagreementOptions &options);

} // namespace phonometrica

#endif // PHONOMETRICA_LAYER_AGREEMENT_HPP
