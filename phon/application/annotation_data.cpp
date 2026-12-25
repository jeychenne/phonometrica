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
 * Created: 21/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <phon/error.hpp>
#include <phon/application/annotation_data.hpp>
#include <phon/application/praat.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/utils/front_matter.hpp>

namespace phonometrica {

// Find the first event whose end > time. For interval layers with no gaps, this is the
// event containing the time point (if start <= time). For instant layers, this finds the
// first instant at or after the time.
Array<Event>::const_iterator Layer::lower(double time) const
{
	return std::lower_bound(events.begin(), events.end(), time,
        [](const Event &e, double t) { return e.end < t; });
}

intptr_t Layer::find_index(double time) const
{
	auto it = lower(time);

	if (it == events.end()) {
		return -1;
	}

	if (has_instants)
	{
		if (it->start == time) {
			return intptr_t(it - events.begin());
		}
		return -1;
	}

	// Interval: check that the event actually contains the time.
	if (it->start <= time && time <= it->end) {
		return intptr_t(it - events.begin());
	}

	return -1;
}

const Event *Layer::find_event(double time) const
{
	auto index = find_index(time);
	return (index >= 0) ? &events[index] : nullptr;
}

const Event *Layer::find_event_starting_at(double time) const
{
	// Find the first event whose start >= time.
	auto it = std::lower_bound(events.begin(), events.end(), time,
		[](const Event &e, double t) { return e.start < t; });

	if (it != events.end() && it->start == time) {
		return &(*it);
	}

	return nullptr;
}

const Event *Layer::find_event_ending_at(double time) const
{
	auto it = lower(time);

	if (it != events.end())
	{
		// For instants, start == end.
		if (it->end == time) {
			return &(*it);
		}
	}

	// For intervals, the event ending at this time is the one before the event
	// starting at this time.
	if (!has_instants && it != events.begin())
	{
		--it;
		if (it->end == time) {
			return &(*it);
		}
	}

	return nullptr;
}

const Event *Layer::find_previous_event(double time) const
{
	// Events are sorted and do not overlap, so the last event that starts before `time` either lies wholly before
	// it (this is the one we want) or contains it, in which case the answer is the event before that one.
	// Comparing on the start rather than the end matters for adjacent intervals: the interval that ends at `time`
	// is the previous one, not the one before it.
	auto it = std::lower_bound(events.begin(), events.end(), time,
		[](const Event &e, double t) { return e.start < t; });

	while (it != events.begin())
	{
		--it;
		if (it->end <= time) {
			return &(*it);
		}
	}

	return nullptr;
}

const Event *Layer::find_next_event(double time) const
{
	// The first event that starts at or after `time`: an interval that starts exactly at `time` is the next one.
	// An instant lying exactly on `time` is skipped (it ends there too), so that asking for the event after an
	// instant does not return the instant itself.
	auto it = std::lower_bound(events.begin(), events.end(), time,
		[](const Event &e, double t) { return e.start < t; });

	while (it != events.end() && it->end <= time) {
		++it;
	}

	if (it == events.end()) {
		return nullptr;
	}

	return &(*it);
}

intptr_t Layer::get_event_index(double time) const
{
	auto it = std::lower_bound(events.begin(), events.end(), time,
		[](const Event &e, double t) { return e.start < t; });

	if (it != events.end() && it->start == time) {
		return intptr_t(it - events.begin());
	}

	return -1;
}

std::span<const Event> Layer::get_slice(double start_time, double end_time) const
{
	// Find the first event that overlaps with the range.
	auto first = lower(start_time);

	// Find the first event that starts at or after the range end.
	// This ensures partially visible events at the right edge are included:
	// an event whose start is within the window but whose end extends past it.
	auto last = first;
	while (last != events.end() && last->start < end_time) {
		++last;
	}

	return { first, last };
}

const Event *Layer::find_enclosing_event(double start_time, double end_time) const
{
	double mid = start_time + (end_time - start_time) / 2;
	auto it = lower(mid);

	if (it != events.end())
	{
		if (it->start <= start_time && it->end >= end_time) {
			return &(*it);
		}
	}

	return nullptr;
}

void Layer::add_interval(double start, double end, const String &text)
{
	Event e { start, end, text };

	auto it = std::lower_bound(events.begin(), events.end(), start,
		[](const Event &ev, double t) { return ev.start < t; });

	events.insert(it, std::move(e));
}

void Layer::add_instant(double time, const String &text)
{
	Event e { time, time, text };

	auto it = std::lower_bound(events.begin(), events.end(), time,
		[](const Event &ev, double t) { return ev.start < t; });

	events.insert(it, std::move(e));
}

void Layer::add_anchor(double time)
{
	if (has_instants)
	{
		add_instant(time, String());
	}
	else
	{
		// Split the interval containing the time.
		auto index = find_index(time);

		if (index < 0) {
			throw error("No interval to split at time %", time);
		}

		auto &old_event = events[index];

		if (old_event.start == time || old_event.end == time) {
			throw error("Anchor already exists at time %", time);
		}

		double old_end = old_event.end;
		old_event.end = time;

		Event new_event { time, old_end, String() };

		// Insert after the current event.
		auto it = events.begin() + index + 1;
		events.insert(it, std::move(new_event));
	}
}

bool Layer::remove_anchor(double time)
{
	if (has_instants)
	{
		auto it = std::lower_bound(events.begin(), events.end(), time,
			[](const Event &e, double t) { return e.start < t; });

		if (it == events.end() || it->start != time) {
			return false;
		}

		events.remove_at(it);
		return true;
	}
	else
	{
		// Merge two adjacent intervals at the boundary.
		// Find the event ending at this time and the event starting at this time.
		auto it = std::lower_bound(events.begin(), events.end(), time,
			[](const Event &e, double t) { return e.start < t; });

		if (it == events.end() || it == events.begin() || it->start != time) {
			return false;
		}

		auto prev = it - 1;

		if (prev->end != time) {
			return false;
		}

		// Merge: extend the previous event to cover both, concatenate texts.
		auto text = prev->text;
		auto text2 = it->text;
		if (!text.empty() && !text2.empty()) text.append(' ');
		text.append(text2);

		prev->end = it->end;
		prev->text = std::move(text);

		events.remove_at(it);
		return true;
	}
}

void Layer::remove_event(intptr_t index)
{
	events.remove_at(index);
}

void Layer::set_event_text(intptr_t index, const String &text)
{
	events[index].text = text;
}

void Layer::clear_texts()
{
	for (auto &e : events) {
		e.text = String();
	}
}

void Layer::clear()
{
	events.clear();
}

Layer Layer::duplicate(const String &new_label) const
{
	Layer copy(new_label, has_instants);
	copy.events.reserve(events.size());

	for (auto &e : events) {
		copy.events.append(Event { e.start, e.end, e.text });
	}

	return copy;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

static const char *METADATA_TIER = "metadata";

// The text of a metadata tier, or an empty string if the tier is an ordinary one. Empty intervals are ignored: Praat
// adds some when a TextGrid is extended.
static String metadata_text(const praat::Tier &tier)
{
    if (tier.is_point_tier || tier.name != METADATA_TIER) return String();
    const String *text = nullptr;

    for (auto &iv : tier.intervals)
    {
        if (iv.text.empty()) continue;
        if (text) return String();
        text = &iv.text;
    }
    if (!text) return String();

    std::string_view body;
    if (!markdown::split_front_matter(text->view(), &body).present) return String();
    return body.find_first_not_of(" \t\n") == std::string_view::npos ? *text : String();
}

bool may_contain_metadata_tier(const String &path)
{
    std::ifstream in(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
    if (!in) return false;
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    std::string name = "\"" + std::string(METADATA_TIER) + "\"";
    if (bytes.find(name) != std::string::npos) return true;

    // UTF-16, in either byte order (Praat writes it when a label is not in ASCII): the zero bytes in between.
    std::string wide;
    for (char c : name)
    {
        if (!wide.empty()) wide.push_back('\0');
        wide.push_back(c);
    }
    return bytes.find(wide) != std::string::npos;
}

void read_textgrid(const String &path, Array<Layer> &layers, double *xmin, double *xmax, String *metadata,
                   intptr_t *metadata_tier)
{
    auto grid = praat::read_textgrid(path);
    layers.clear();

    if (metadata) *metadata = String();
    if (metadata_tier) *metadata_tier = -1;
    if (metadata)
    {
        // The last one, in case a user has a layer that looks the same.
        for (size_t i = grid.tiers.size(); i-- > 0; )
        {
            String text = metadata_text(grid.tiers[i]);
            if (text.empty()) continue;
            *metadata = std::move(text);
            if (metadata_tier) *metadata_tier = intptr_t(i);
            grid.tiers.erase(grid.tiers.begin() + ptrdiff_t(i));
            break;
        }
    }

    for (auto &tier : grid.tiers)
    {
        Layer layer(tier.name, tier.is_point_tier);

        if (tier.is_point_tier)
        {
            layer.events.reserve(intptr_t(tier.points.size()));
            for (auto &p : tier.points) {
                layer.events.append(Event { p.time, p.time, std::move(p.text) });
            }
        }
        else
        {
            layer.events.reserve(intptr_t(tier.intervals.size()));
            for (auto &iv : tier.intervals) {
                layer.events.append(Event { iv.xmin, iv.xmax, std::move(iv.text) });
            }
        }

        layers.append(std::move(layer));
    }

    if (xmin) *xmin = grid.xmin;
    if (xmax) *xmax = grid.xmax;
}

void write_textgrid(const String &path, const Array<Layer> &layers, double xmin, double xmax, const String &metadata)
{
    // The time range of the TextGrid: the one given (that of the file it was read from), extended to cover every event.
    // Like Praat, every tier has this time range.
    double start_time = std::isnan(xmin) ? HUGE_VAL : xmin;
    double end_time = std::isnan(xmax) ? -HUGE_VAL : xmax;

    for (auto &layer : layers)
    {
        if (!layer.empty())
        {
            start_time = (std::min)(start_time, layer.events.first().start);
            end_time = (std::max)(end_time, layer.events.last().end);
        }
    }
    if (start_time > end_time) {
        start_time = end_time = 0;
    }
    // The metadata tier needs an interval to hold its label, even if the annotation is empty.
    if (!metadata.empty() && end_time <= start_time) {
        end_time = start_time + 1;
    }
    const intptr_t tier_count = layers.size() + (metadata.empty() ? 0 : 1);

    auto num = [](double value) { return praat::format_number(value); };
    auto quote = [](const String &text) {
        std::string s(text.data(), size_t(text.size()));
        std::string result;
        result.reserve(s.size());
        for (char c : s)
        {
            if (c == '"') result.push_back('"');
            result.push_back(c);
        }
        return result;
    };

    // Long text format, as written by Praat. The text is accumulated and written in one go.
    std::string out;
    out.append("File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\n");
    out.append("xmin = ").append(num(start_time)).append(" \n");
    out.append("xmax = ").append(num(end_time)).append(" \n");
    out.append("tiers? <exists> \n");
    out.append("size = ").append(std::to_string(tier_count)).append(" \n");
    out.append("item []: \n");

    for (intptr_t i = 0; i < layers.size(); ++i)
    {
        auto &layer = layers[i];
        out.append("    item [").append(std::to_string(i + 1)).append("]:\n");
        out.append("        class = \"").append(layer.has_instants ? "TextTier" : "IntervalTier").append("\" \n");
        out.append("        name = \"").append(quote(layer.label)).append("\" \n");
        out.append("        xmin = ").append(num(start_time)).append(" \n");
        out.append("        xmax = ").append(num(end_time)).append(" \n");

        if (layer.has_instants)
        {
            out.append("        points: size = ").append(std::to_string(layer.count())).append(" \n");

            for (intptr_t j = 0; j < layer.count(); j++)
            {
                auto &e = layer.events[j];
                out.append("        points [").append(std::to_string(j + 1)).append("]:\n");
                out.append("            number = ").append(num(e.start)).append(" \n");
                out.append("            mark = \"").append(quote(e.text)).append("\" \n");
            }
        }
        else
        {
            // Praat's interval tiers cover their whole time range without gaps: fill any gap (and the edges of the
            // TextGrid) with an empty interval. A layer read from a TextGrid has none.
            struct Item { double start, end; const String *text; };
            std::vector<Item> items;
            static const String empty_text;
            double t = start_time;

            for (auto &e : layer.events)
            {
                if (e.start > t) items.push_back({ t, e.start, &empty_text });
                items.push_back({ e.start, e.end, &e.text });
                t = (std::max)(t, e.end);
            }
            if (t < end_time) {
                items.push_back({ t, end_time, &empty_text });
            }

            out.append("        intervals: size = ").append(std::to_string(items.size())).append(" \n");

            for (size_t j = 0; j < items.size(); ++j)
            {
                auto &item = items[j];
                out.append("        intervals [").append(std::to_string(j + 1)).append("]:\n");
                out.append("            xmin = ").append(num(item.start)).append(" \n");
                out.append("            xmax = ").append(num(item.end)).append(" \n");
                out.append("            text = \"").append(quote(*item.text)).append("\" \n");
            }
        }
    }

    if (!metadata.empty())
    {
        out.append("    item [").append(std::to_string(tier_count)).append("]:\n");
        out.append("        class = \"IntervalTier\" \n");
        out.append("        name = \"").append(METADATA_TIER).append("\" \n");
        out.append("        xmin = ").append(num(start_time)).append(" \n");
        out.append("        xmax = ").append(num(end_time)).append(" \n");
        out.append("        intervals: size = 1 \n");
        out.append("        intervals [1]:\n");
        out.append("            xmin = ").append(num(start_time)).append(" \n");
        out.append("            xmax = ").append(num(end_time)).append(" \n");
        out.append("            text = \"").append(quote(metadata)).append("\" \n");
    }

    // Written to a temporary file and renamed over `path` once complete (see atomic_file.hpp).
    AtomicFile atomic(path);
    atomic.write(out);
    atomic.commit();
}

void layers_to_xml(xml_node graph_node, const Array<Layer> &layers)
{
    auto attr = graph_node.append_attribute("format");
    attr.set_value(ANNOTATION_FORMAT_VERSION);

    auto layers_node = graph_node.append_child("Layers");

    for (intptr_t i = 0; i < layers.size(); ++i)
    {
        auto &layer = layers[i];
        auto layer_node = layers_node.append_child("Layer");
        auto a = layer_node.append_attribute("index");
        a.set_value(i + 1);
        a = layer_node.append_attribute("label");
        a.set_value(layer.label.data());
        a = layer_node.append_attribute("instants");
        a.set_value(layer.has_instants);

        for (intptr_t j = 0; j < layer.count(); ++j)
        {
            auto &e = layer.events[j];
            auto event_node = layer_node.append_child("Event");
            auto ea = event_node.append_attribute("start");
            ea.set_value(e.start);
            ea = event_node.append_attribute("end");
            ea.set_value(e.end);
            add_data_node(event_node, "Text", e.text.data());
        }
    }
}

void layers_from_xml(xml_node graph_node, Array<Layer> &layers)
{
    // Check format version.
    auto fmt = graph_node.attribute("format");
    if (!fmt || fmt.as_int() < ANNOTATION_FORMAT_VERSION)
    {
        throw error("This annotation uses an older format (version %) that is no longer supported. "
                    "Please contact the developer for help converting your files.",
                    fmt ? fmt.as_string() : "1");
    }
    // Reading a newer format would drop the content this version doesn't know, and saving the file would then lose it.
    if (fmt.as_int() > ANNOTATION_FORMAT_VERSION)
    {
        throw error("This annotation was saved by a more recent version of Phonometrica (annotation format %). "
                    "Please update Phonometrica to open it.", fmt.as_string());
    }

    layers.clear();

    for (auto layer_node = graph_node.child("Layers").first_child();
         layer_node; layer_node = layer_node.next_sibling())
    {
        String label = layer_node.attribute("label").as_string();
        bool instants = layer_node.attribute("instants").as_bool();

        layers.append(Layer(std::move(label), instants));
        auto &layer = layers.last();

        for (auto event_node = layer_node.first_child();
             event_node; event_node = event_node.next_sibling())
        {
            double start = event_node.attribute("start").as_double();
            double end = event_node.attribute("end").as_double();
            String text = event_node.child_value("Text");

            layer.events.append(Event { start, end, std::move(text) });
        }
    }
}

} // namespace phonometrica
