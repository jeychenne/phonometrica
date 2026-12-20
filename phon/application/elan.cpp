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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <limits>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include <phon/application/elan.hpp>
#include <phon/application/sound.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/xml.hpp>
#include <phon/error.hpp>

namespace phonometrica {

namespace {

constexpr double NaN = std::numeric_limits<double>::quiet_NaN();

// Longest annotation written for an instant (see elan.hpp).
constexpr long long INSTANT_MS = 40;

struct EafAnnotation
{
	std::string id;
	bool alignable = true;
	std::string ts1, ts2;        // alignable annotations
	std::string ref, previous;   // reference annotations
	String value;
	double start = NaN, end = NaN;
	bool placed = false;         // times inferred rather than read
};

struct EafTier
{
	std::string id, parent, type;
	std::vector<EafAnnotation> annotations;
	bool resolved = false;
};

std::string attribute(xml_node node, const char *name)
{
	return node.attribute(name).as_string();
}

int hexValue(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

std::string percentDecode(const std::string &s)
{
	std::string out;
	for (size_t i = 0; i < s.size(); i++)
	{
		if (s[i] == '%' && i + 2 < s.size() && hexValue(s[i + 1]) >= 0 && hexValue(s[i + 2]) >= 0)
		{
			out += char(hexValue(s[i + 1]) * 16 + hexValue(s[i + 2]));
			i += 2;
		}
		else
		{
			out += s[i];
		}
	}
	return out;
}

// Percent-encode a path for a URL, keeping '/' and ':' (which separate its parts).
std::string percentEncode(const std::string &s)
{
	static const char *hex = "0123456789ABCDEF";
	std::string out;
	for (unsigned char c : s)
	{
		if (std::isalnum(c) || c == '/' || c == ':' || c == '-' || c == '_' || c == '.' || c == '~')
		{
			out += char(c);
		}
		else
		{
			out += '%';
			out += hex[c >> 4];
			out += hex[c & 15];
		}
	}
	return out;
}

// A file:// URL to a local path ("file:///home/x.wav", "file:/C:/x.wav", "file:///C:/x.wav").
std::string urlToPath(const std::string &url)
{
	std::string path = url;
	if (path.rfind("file:", 0) == 0)
	{
		path = path.substr(5);
		while (path.size() >= 2 && path[0] == '/' && path[1] == '/')
			path = path.substr(1);
	}
	path = percentDecode(path);
	// Windows: "/C:/..." to "C:/...".
	if (path.size() >= 3 && path[0] == '/' && std::isalpha((unsigned char) path[1]) && path[2] == ':')
		path = path.substr(1);
	return path;
}

bool isSoundFile(const std::filesystem::path &path)
{
	auto ext = path.extension().string();
	if (ext.empty())
		return false;
	ext = ext.substr(1);
	std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
	for (auto &format : Sound::supported_sound_formats())
	{
		std::string f(format.data(), size_t(format.size()));
		std::transform(f.begin(), f.end(), f.begin(), [](unsigned char c) { return std::tolower(c); });
		if (f == ext)
			return true;
	}
	return ext == "wav" || ext == "flac" || ext == "ogg" || ext == "aiff" || ext == "aif" || ext == "mp3";
}

// UTF-8 text to and from paths (std::u8string since C++20).
std::filesystem::path utf8Path(const std::string &s)
{
	return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(s.data()), s.size()));
}

std::string utf8(const std::u8string &s)
{
	return std::string(reinterpret_cast<const char *>(s.data()), s.size());
}

std::filesystem::path toPath(const String &s)
{
	return utf8Path(std::string(s.data(), size_t(s.size())));
}

String fromPath(const std::filesystem::path &p)
{
	auto s = p.u8string();
	return String(reinterpret_cast<const char *>(s.data()), intptr_t(s.size()));
}

struct EafMedia
{
	String path;        // empty if no audio file was found
	double offset = 0;  // seconds to add to the times of the document to obtain those of the file
};

// The audio file named by the media descriptors, if one exists, and its offset. When media files are synchronized in
// ELAN, TIME_ORIGIN is the position in the file (in ms) of the time 0 of the document. `sound` (optional) is the audio
// file that will be used instead: its offset is that of the descriptor with the same file name.
EafMedia findMedia(xml_node header, const std::filesystem::path &eaf, const std::filesystem::path &sound)
{
	std::error_code ec;
	auto dir = eaf.parent_path();
	std::vector<std::pair<std::filesystem::path, double>> names;
	// Without a file, the labels follow the first audio file of the document, or the first file (a video).
	double default_offset = 0;
	bool has_default = false, default_is_sound = false;

	for (auto media = header.child("MEDIA_DESCRIPTOR"); media; media = media.next_sibling("MEDIA_DESCRIPTOR"))
	{
		std::vector<std::filesystem::path> candidates;
		auto relative = attribute(media, "RELATIVE_MEDIA_URL");
		if (!relative.empty())
			candidates.push_back(dir / utf8Path(urlToPath(relative)));
		auto absolute = attribute(media, "MEDIA_URL");
		if (!absolute.empty())
			candidates.push_back(utf8Path(urlToPath(absolute)));

		double offset = double(media.attribute("TIME_ORIGIN").as_llong(0)) / 1000.0;

		for (auto &candidate : candidates)
		{
			bool is_sound = isSoundFile(candidate);
			names.emplace_back(candidate.filename(), offset);
			if (!has_default || (is_sound && !default_is_sound))
			{
				default_offset = offset;
				default_is_sound = is_sound;
				has_default = true;
			}
			if (sound.empty() && is_sound && std::filesystem::is_regular_file(candidate, ec))
				return { fromPath(std::filesystem::weakly_canonical(candidate, ec)), offset };
		}
	}

	if (!sound.empty())
	{
		for (auto &[name, offset] : names)
		{
			if (name == sound.filename())
				return { fromPath(sound), offset };
		}
		return { fromPath(sound), default_offset };
	}

	// The media were moved along with the .eaf file: look for them by name next to it.
	for (auto &[name, offset] : names)
	{
		auto candidate = dir / name;
		if (isSoundFile(candidate) && std::filesystem::is_regular_file(candidate, ec))
			return { fromPath(std::filesystem::weakly_canonical(candidate, ec)), offset };
	}

	return { String(), default_offset };
}

} // namespace


ElanDocument read_eaf(const String &path, const String &sound)
{
	xml_document doc;
	auto root = read_xml(doc, path);
	if (std::string_view(root.name()) != "ANNOTATION_DOCUMENT")
		throw error("% is not an ELAN annotation file", path);

	ElanDocument result;
	auto media = findMedia(root.child("HEADER"), toPath(path), toPath(sound));
	result.media = media.path;
	result.offset = media.offset;

	// Time slots, in document order; the time is missing for unaligned slots. EAF times are in milliseconds.
	std::unordered_map<std::string, double> slot_times;
	std::unordered_map<std::string, size_t> slot_order;
	double document_end = 0;
	for (auto slot = root.child("TIME_ORDER").child("TIME_SLOT"); slot; slot = slot.next_sibling("TIME_SLOT"))
	{
		auto id = attribute(slot, "TIME_SLOT_ID");
		auto value = slot.attribute("TIME_VALUE");
		double time = value ? value.as_double() / 1000.0 + media.offset : NaN;
		slot_times[id] = time;
		slot_order[id] = slot_order.size();
		if (!std::isnan(time))
			document_end = std::max(document_end, time);
	}

	// Linguistic types: whether their tiers are made of instants written by write_eaf().
	std::set<std::string> instant_types;
	for (auto type = root.child("LINGUISTIC_TYPE"); type; type = type.next_sibling("LINGUISTIC_TYPE"))
	{
		if (attribute(type, "LINGUISTIC_TYPE_ID") == ELAN_INSTANT_TYPE)
			instant_types.insert(ELAN_INSTANT_TYPE);
	}

	// Tiers and their annotations.
	std::vector<EafTier> tiers;
	for (auto node = root.child("TIER"); node; node = node.next_sibling("TIER"))
	{
		EafTier tier;
		tier.id = attribute(node, "TIER_ID");
		tier.parent = attribute(node, "PARENT_REF");
		tier.type = attribute(node, "LINGUISTIC_TYPE_REF");

		for (auto wrapper = node.child("ANNOTATION"); wrapper; wrapper = wrapper.next_sibling("ANNOTATION"))
		{
			EafAnnotation a;
			if (auto aligned = wrapper.child("ALIGNABLE_ANNOTATION"))
			{
				a.id = attribute(aligned, "ANNOTATION_ID");
				a.ts1 = attribute(aligned, "TIME_SLOT_REF1");
				a.ts2 = attribute(aligned, "TIME_SLOT_REF2");
				a.value = aligned.child("ANNOTATION_VALUE").text().get();
			}
			else if (auto ref = wrapper.child("REF_ANNOTATION"))
			{
				a.alignable = false;
				a.id = attribute(ref, "ANNOTATION_ID");
				a.ref = attribute(ref, "ANNOTATION_REF");
				a.previous = attribute(ref, "PREVIOUS_ANNOTATION");
				a.value = ref.child("ANNOTATION_VALUE").text().get();
			}
			else
			{
				continue;
			}
			tier.annotations.push_back(std::move(a));
		}
		tiers.push_back(std::move(tier));
	}

	std::unordered_map<std::string, EafAnnotation *> by_id;
	for (auto &tier : tiers)
		for (auto &a : tier.annotations)
			by_id[a.id] = &a;

	std::unordered_map<std::string, EafTier *> tier_by_id;
	for (auto &tier : tiers)
		tier_by_id[tier.id] = &tier;

	auto order = [&](const std::string &slot) -> size_t {
		auto it = slot_order.find(slot);
		return it == slot_order.end() ? 0 : it->second;
	};
	auto slotTime = [&](const std::string &slot) -> double {
		auto it = slot_times.find(slot);
		return it == slot_times.end() ? NaN : it->second;
	};

	// Times of the alignable annotations of a tier. Consecutive annotations that share a time slot form a chain (a
	// time subdivision of a parent annotation); within a chain, unaligned slot_times are spread evenly between the aligned
	// ones around them. Slots shared with the parent tier have been resolved with it.
	auto resolveAlignable = [&](EafTier &tier) {
		std::vector<EafAnnotation *> list;
		for (auto &a : tier.annotations)
			if (a.alignable)
				list.push_back(&a);
		std::stable_sort(list.begin(), list.end(), [&](EafAnnotation *x, EafAnnotation *y) {
			return order(x->ts1) < order(y->ts1);
		});

		size_t i = 0;
		while (i < list.size())
		{
			size_t j = i + 1;
			while (j < list.size() && list[j]->ts1 == list[j - 1]->ts2)
				j++;

			std::vector<std::string> chain { list[i]->ts1 };
			for (size_t k = i; k < j; k++)
				chain.push_back(list[k]->ts2);
			std::vector<double> times;
			std::vector<bool> known;
			for (auto &slot : chain)
			{
				times.push_back(slotTime(slot));
				known.push_back(!std::isnan(times.back()));
			}
			for (size_t k = 0; k < times.size(); k++)
			{
				if (!std::isnan(times[k]))
					continue;
				size_t left = k, right = k;
				while (left > 0 && std::isnan(times[left]))
					left--;
				while (right + 1 < times.size() && std::isnan(times[right]))
					right++;
				if (std::isnan(times[left]) || std::isnan(times[right]))
					continue;
				for (size_t m = left + 1; m < right; m++)
					times[m] = times[left] + (times[right] - times[left]) * double(m - left) / double(right - left);
			}
			for (size_t k = 0; k < chain.size(); k++)
				slot_times[chain[k]] = times[k];
			for (size_t k = i; k < j; k++)
			{
				list[k]->start = times[k - i];
				list[k]->end = times[k - i + 1];
				list[k]->placed = !known[k - i] || !known[k - i + 1];
			}
			i = j;
		}
	};

	// Times of the reference annotations of a tier: an annotation alone under its parent takes the parent's times
	// (symbolic association); several share the parent's time equally, in their order (symbolic subdivision).
	auto resolveReferences = [&](EafTier &tier) {
		std::vector<std::string> parents;
		std::unordered_map<std::string, std::vector<EafAnnotation *>> children;
		for (auto &a : tier.annotations)
		{
			if (a.alignable)
				continue;
			if (!children.count(a.ref))
				parents.push_back(a.ref);
			children[a.ref].push_back(&a);
		}

		for (auto &parent_id : parents)
		{
			auto &group = children[parent_id];

			// Order: follow PREVIOUS_ANNOTATION from the annotation that has none (document order otherwise).
			std::unordered_map<std::string, EafAnnotation *> after;
			EafAnnotation *first = nullptr;
			for (auto *a : group)
			{
				if (a->previous.empty())
				{
					if (!first) first = a;
				}
				else
				{
					after[a->previous] = a;
				}
			}
			std::vector<EafAnnotation *> ordered;
			for (auto *a = first; a && ordered.size() < group.size(); )
			{
				ordered.push_back(a);
				auto it = after.find(a->id);
				a = it == after.end() ? nullptr : it->second;
			}
			if (ordered.size() != group.size())
				ordered = group;

			auto it = by_id.find(parent_id);
			auto *parent = it == by_id.end() ? nullptr : it->second;
			if (!parent || std::isnan(parent->start) || std::isnan(parent->end))
				continue;
			double n = double(ordered.size());
			for (size_t k = 0; k < ordered.size(); k++)
			{
				ordered[k]->start = parent->start + (parent->end - parent->start) * double(k) / n;
				ordered[k]->end = parent->start + (parent->end - parent->start) * double(k + 1) / n;
				ordered[k]->placed = true;
			}
		}
	};

	// Parents before their children (a child's times may come from its parent tier).
	for (size_t pass = 0; pass <= tiers.size(); pass++)
	{
		bool progress = false;
		for (auto &tier : tiers)
		{
			if (tier.resolved)
				continue;
			auto parent = tier_by_id.find(tier.parent);
			bool ready = tier.parent.empty() || parent == tier_by_id.end() || parent->second->resolved;
			// Last pass: resolve whatever remains (a cycle in the hierarchy).
			if (!ready && pass < tiers.size())
				continue;
			resolveAlignable(tier);
			resolveReferences(tier);
			tier.resolved = true;
			progress = true;
		}
		if (!progress)
			break;
	}

	for (auto &tier : tiers)
		for (auto &a : tier.annotations)
			if (!std::isnan(a.end))
				document_end = std::max(document_end, a.end);

	// Layers.
	for (auto &tier : tiers)
	{
		bool instants = instant_types.count(tier.type) > 0;
		Layer layer(String(tier.id.c_str()), instants);

		std::vector<EafAnnotation *> list;
		for (auto &a : tier.annotations)
		{
			// Labels that precede the beginning of the sound (negative offset) cannot be placed either.
			if (std::isnan(a.start) || std::isnan(a.end) || (instants && a.start < 0))
			{
				result.skipped++;
				continue;
			}
			if (a.placed)
				result.placed++;
			list.push_back(&a);
		}
		std::stable_sort(list.begin(), list.end(), [](EafAnnotation *x, EafAnnotation *y) {
			return x->start < y->start;
		});

		if (instants)
		{
			for (auto *a : list)
				layer.events.append(Event { a->start, a->start, a->value });
		}
		else
		{
			double time = 0;
			for (auto *a : list)
			{
				double start = std::max(a->start, time);
				if (a->end <= start)
				{
					result.skipped++;
					continue;
				}
				if (start > time)
					layer.events.append(Event { time, start, String() });
				layer.events.append(Event { start, a->end, a->value });
				time = a->end;
			}
			if (document_end > time)
				layer.events.append(Event { time, document_end, String() });
		}
		result.layers.append(std::move(layer));
	}

	return result;
}


void write_eaf(const String &path, const Array<Layer> &layers, const String &media)
{
	xml_document doc;
	auto declaration = doc.append_child(node_declaration);
	declaration.append_attribute("version") = "1.0";
	declaration.append_attribute("encoding") = "UTF-8";

	// The date as xsd:dateTime, with the time zone written +hh:mm.
	char date[64];
	std::time_t now = std::time(nullptr);
	std::tm local = *std::localtime(&now);
	std::strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%S%z", &local);
	std::string date_text(date);
	if (date_text.size() > 5)
		date_text.insert(date_text.size() - 2, ":");

	auto root = doc.append_child("ANNOTATION_DOCUMENT");
	root.append_attribute("AUTHOR") = "";
	root.append_attribute("DATE") = date_text.c_str();
	root.append_attribute("FORMAT") = "3.0";
	root.append_attribute("VERSION") = "3.0";
	root.append_attribute("xmlns:xsi") = "http://www.w3.org/2001/XMLSchema-instance";
	root.append_attribute("xsi:noNamespaceSchemaLocation") = "http://www.mpi.nl/tools/elan/EAFv3.0.xsd";

	auto header = root.append_child("HEADER");
	header.append_attribute("MEDIA_FILE") = "";
	header.append_attribute("TIME_UNITS") = "milliseconds";
	if (!media.empty())
	{
		auto media_path = toPath(media);
		std::string generic = utf8(media_path.generic_u8string());
		std::string url = "file://" + std::string(generic.size() > 1 && generic[1] == ':' ? "/" : "") + percentEncode(generic);
		auto ext = media_path.extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
		const char *mime = ext == ".wav" ? "audio/x-wav" : ext == ".mp3" ? "audio/mpeg" : ext == ".ogg" ? "audio/ogg"
		                 : ext == ".flac" ? "audio/flac" : (ext == ".aif" || ext == ".aiff") ? "audio/x-aiff" : "unknown";

		auto descriptor = header.append_child("MEDIA_DESCRIPTOR");
		descriptor.append_attribute("MEDIA_URL") = url.c_str();
		descriptor.append_attribute("MIME_TYPE") = mime;
		auto relative = media_path.lexically_relative(toPath(path).parent_path());
		if (!relative.empty())
		{
			std::string rel = utf8(relative.generic_u8string());
			if (rel.rfind("../", 0) != 0)
				rel = "./" + rel;
			descriptor.append_attribute("RELATIVE_MEDIA_URL") = percentEncode(rel).c_str();
		}
	}

	// Time slot_times (one per boundary, shared by consecutive annotations of a tier) and annotations.
	struct Slot { long long ms; };
	struct Written { std::string tier; bool instants; std::vector<std::pair<size_t, size_t>> spans; std::vector<String> values; };
	std::vector<Slot> slot_times;
	std::vector<Written> tiers;
	std::set<std::string> ids;
	bool any_instants = false;

	auto ms = [](double seconds) { return (long long) std::llround(seconds * 1000.0); };

	for (auto &layer : layers)
	{
		// Tier IDs are unique and not empty in ELAN.
		std::string base(layer.label.data(), size_t(layer.label.size()));
		if (base.empty())
			base = "tier";
		std::string id = base;
		for (int n = 2; ids.count(id); n++)
			id = base + " " + std::to_string(n);
		ids.insert(id);

		Written tier { id, layer.has_instants, {}, {} };
		any_instants |= layer.has_instants;
		long long last_end = -1;
		size_t last_slot = 0;

		for (intptr_t i = 0; i < layer.events.size(); i++)
		{
			auto &e = layer.events[i];
			long long start = ms(e.start), end;
			if (layer.has_instants)
			{
				long long next = (i + 1 < layer.events.size()) ? ms(layer.events[i + 1].start) : start + INSTANT_MS;
				end = std::min(start + INSTANT_MS, next);
			}
			else
			{
				// Gaps (empty intervals) are not written.
				if (e.text.empty())
					continue;
				end = ms(e.end);
			}
			if (end <= start)
				end = start + 1;

			size_t s1;
			if (!layer.has_instants && start == last_end)
			{
				s1 = last_slot;
			}
			else
			{
				s1 = slot_times.size();
				slot_times.push_back({ start });
			}
			size_t s2 = slot_times.size();
			slot_times.push_back({ end });
			last_end = end;
			last_slot = s2;
			tier.spans.emplace_back(s1, s2);
			tier.values.push_back(e.text);
		}
		tiers.push_back(std::move(tier));
	}

	// Slots numbered in time order.
	std::vector<size_t> sorted(slot_times.size());
	for (size_t i = 0; i < sorted.size(); i++)
		sorted[i] = i;
	std::stable_sort(sorted.begin(), sorted.end(), [&](size_t a, size_t b) { return slot_times[a].ms < slot_times[b].ms; });
	std::vector<std::string> slot_name(slot_times.size());
	auto time_order = root.append_child("TIME_ORDER");
	for (size_t k = 0; k < sorted.size(); k++)
	{
		slot_name[sorted[k]] = "ts" + std::to_string(k + 1);
		auto node = time_order.append_child("TIME_SLOT");
		node.append_attribute("TIME_SLOT_ID") = slot_name[sorted[k]].c_str();
		node.append_attribute("TIME_VALUE") = std::to_string(slot_times[sorted[k]].ms).c_str();
	}

	size_t annotation_id = 0;
	for (auto &tier : tiers)
	{
		auto node = root.append_child("TIER");
		node.append_attribute("LINGUISTIC_TYPE_REF") = tier.instants ? ELAN_INSTANT_TYPE : "default-lt";
		node.append_attribute("TIER_ID") = tier.tier.c_str();
		for (size_t k = 0; k < tier.spans.size(); k++)
		{
			auto annotation = node.append_child("ANNOTATION").append_child("ALIGNABLE_ANNOTATION");
			annotation.append_attribute("ANNOTATION_ID") = ("a" + std::to_string(++annotation_id)).c_str();
			annotation.append_attribute("TIME_SLOT_REF1") = slot_name[tier.spans[k].first].c_str();
			annotation.append_attribute("TIME_SLOT_REF2") = slot_name[tier.spans[k].second].c_str();
			annotation.append_child("ANNOTATION_VALUE").text() = tier.values[k].data();
		}
	}

	auto property = header.append_child("PROPERTY");
	property.append_attribute("NAME") = "lastUsedAnnotationId";
	property.text() = std::to_string(annotation_id).c_str();

	auto addType = [&](const char *id) {
		auto type = root.append_child("LINGUISTIC_TYPE");
		type.append_attribute("GRAPHIC_REFERENCES") = "false";
		type.append_attribute("LINGUISTIC_TYPE_ID") = id;
		type.append_attribute("TIME_ALIGNABLE") = "true";
	};
	addType("default-lt");
	if (any_instants)
		addType(ELAN_INSTANT_TYPE);

	// The constraints ELAN declares in every document.
	const std::pair<const char *, const char *> constraints[] = {
		{ "Time subdivision of parent annotation's time interval, no time gaps allowed within this interval", "Time_Subdivision" },
		{ "Symbolic subdivision of a parent annotation. Annotations refering to the same parent are ordered", "Symbolic_Subdivision" },
		{ "1-1 association with a parent annotation", "Symbolic_Association" },
		{ "Time alignable annotations within the parent annotation's time interval, gaps are allowed", "Included_In" },
	};
	for (auto &c : constraints)
	{
		auto node = root.append_child("CONSTRAINT");
		node.append_attribute("DESCRIPTION") = c.first;
		node.append_attribute("STEREOTYPE") = c.second;
	}

	write_xml(doc, path, "\t", format_default, encoding_utf8);
}

} // namespace phonometrica
