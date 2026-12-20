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
 * Purpose: headless test of the ELAN reader and writer (phon/application/elan.cpp): a round trip through an EAF file, *
 * and the reading of an ELAN document with a tier hierarchy (time subdivision with unaligned slots, symbolic          *
 * association and subdivision) and a media file that was moved next to the .eaf file.                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <phon/application/elan.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static bool near(double a, double b)
{
	return std::fabs(a - b) < 1e-9;
}

static std::string str(const String &s)
{
	return std::string(s.data(), size_t(s.size()));
}

static String path(const std::filesystem::path &p)
{
	return String(p.string().c_str());
}

int main()
{
	auto dir = std::filesystem::temp_directory_path() / "phon_test_elan";
	std::filesystem::remove_all(dir);
	std::filesystem::create_directories(dir / "media");

	// ── Round trip ───────────────────────────────────────────────────────────────────────────────────────────────────
	{
		Array<Layer> layers;
		Layer words(String("words"), false);
		words.events.append(Event { 0.0, 0.5, String() });
		words.events.append(Event { 0.5, 1.25, String("bonjour") });
		words.events.append(Event { 1.25, 2.0, String("à \"tous\" & <autres>") });
		words.events.append(Event { 2.0, 3.0, String() });
		layers.append(words);
		Layer tones(String("tones"), true);
		tones.events.append(Event { 0.7, 0.7, String("H*") });
		tones.events.append(Event { 0.72, 0.72, String("L%") });
		layers.append(tones);
		Layer again(String("words"), false);  // same name: the tier IDs must be made unique
		again.events.append(Event { 0.0, 3.0, String("x") });
		layers.append(again);

		std::ofstream(dir / "media" / "s.wav") << "RIFF";
		auto eaf = dir / "round.eaf";
		write_eaf(path(eaf), layers, path(dir / "media" / "s.wav"));
		auto read = read_eaf(path(eaf));

		check(read.layers.size() == 3, "round trip: three tiers");
		check(str(read.layers[0].label) == "words" && str(read.layers[2].label) == "words 2", "round trip: tier names, made unique");
		auto &w = read.layers[0];
		check(!w.has_instants && w.count() == 4, "round trip: gaps become empty intervals again");
		check(w.count() == 4 && near(w.events[1].start, 0.5) && near(w.events[1].end, 1.25)
		      && str(w.events[1].text) == "bonjour", "round trip: interval times and label");
		check(w.count() == 4 && str(w.events[2].text) == "à \"tous\" & <autres>", "round trip: special characters");
		check(w.count() == 4 && near(w.events[3].end, 3.0), "round trip: layers extend to the end of the document");
		auto &t = read.layers[1];
		check(t.has_instants && t.count() == 2 && near(t.events[0].start, 0.7) && near(t.events[1].start, 0.72)
		      && str(t.events[1].text) == "L%", "round trip: instants come back as instants");
		check(str(read.media) == std::filesystem::weakly_canonical(dir / "media" / "s.wav").string(),
		      "round trip: media file found from its relative path");
	}

	// ── An ELAN document with a hierarchy ────────────────────────────────────────────────────────────────────────────
	{
		std::ofstream(dir / "rec.wav") << "RIFF";
		auto eaf = dir / "hierarchy.eaf";
		std::ofstream(eaf) << R"(<?xml version="1.0" encoding="UTF-8"?>
<ANNOTATION_DOCUMENT AUTHOR="" DATE="2026-01-01T00:00:00+00:00" FORMAT="3.0" VERSION="3.0">
  <HEADER MEDIA_FILE="" TIME_UNITS="milliseconds">
    <MEDIA_DESCRIPTOR MEDIA_URL="file:///nowhere/old%20place/rec.wav" MIME_TYPE="audio/x-wav" RELATIVE_MEDIA_URL="../old place/rec.wav"/>
  </HEADER>
  <TIME_ORDER>
    <TIME_SLOT TIME_SLOT_ID="ts1" TIME_VALUE="1000"/>
    <TIME_SLOT TIME_SLOT_ID="ts2"/>
    <TIME_SLOT TIME_SLOT_ID="ts3"/>
    <TIME_SLOT TIME_SLOT_ID="ts4" TIME_VALUE="1600"/>
    <TIME_SLOT TIME_SLOT_ID="ts5" TIME_VALUE="2000"/>
    <TIME_SLOT TIME_SLOT_ID="ts6" TIME_VALUE="2500"/>
  </TIME_ORDER>
  <TIER LINGUISTIC_TYPE_REF="utterance" PARTICIPANT="A" TIER_ID="utt@A">
    <ANNOTATION><ALIGNABLE_ANNOTATION ANNOTATION_ID="a1" TIME_SLOT_REF1="ts1" TIME_SLOT_REF2="ts4"><ANNOTATION_VALUE>il fait beau</ANNOTATION_VALUE></ALIGNABLE_ANNOTATION></ANNOTATION>
    <ANNOTATION><ALIGNABLE_ANNOTATION ANNOTATION_ID="a2" TIME_SLOT_REF1="ts5" TIME_SLOT_REF2="ts6"><ANNOTATION_VALUE>oui</ANNOTATION_VALUE></ALIGNABLE_ANNOTATION></ANNOTATION>
  </TIER>
  <TIER LINGUISTIC_TYPE_REF="words" PARENT_REF="utt@A" TIER_ID="words@A">
    <ANNOTATION><ALIGNABLE_ANNOTATION ANNOTATION_ID="a3" TIME_SLOT_REF1="ts1" TIME_SLOT_REF2="ts2"><ANNOTATION_VALUE>il</ANNOTATION_VALUE></ALIGNABLE_ANNOTATION></ANNOTATION>
    <ANNOTATION><ALIGNABLE_ANNOTATION ANNOTATION_ID="a4" TIME_SLOT_REF1="ts2" TIME_SLOT_REF2="ts3"><ANNOTATION_VALUE>fait</ANNOTATION_VALUE></ALIGNABLE_ANNOTATION></ANNOTATION>
    <ANNOTATION><ALIGNABLE_ANNOTATION ANNOTATION_ID="a5" TIME_SLOT_REF1="ts3" TIME_SLOT_REF2="ts4"><ANNOTATION_VALUE>beau</ANNOTATION_VALUE></ALIGNABLE_ANNOTATION></ANNOTATION>
  </TIER>
  <TIER LINGUISTIC_TYPE_REF="translation" PARENT_REF="utt@A" TIER_ID="translation@A">
    <ANNOTATION><REF_ANNOTATION ANNOTATION_ID="a6" ANNOTATION_REF="a1"><ANNOTATION_VALUE>the weather is nice</ANNOTATION_VALUE></REF_ANNOTATION></ANNOTATION>
  </TIER>
  <TIER LINGUISTIC_TYPE_REF="morphs" PARENT_REF="utt@A" TIER_ID="morphs@A">
    <ANNOTATION><REF_ANNOTATION ANNOTATION_ID="a8" ANNOTATION_REF="a2" PREVIOUS_ANNOTATION="a7"><ANNOTATION_VALUE>i</ANNOTATION_VALUE></REF_ANNOTATION></ANNOTATION>
    <ANNOTATION><REF_ANNOTATION ANNOTATION_ID="a7" ANNOTATION_REF="a2"><ANNOTATION_VALUE>ou</ANNOTATION_VALUE></REF_ANNOTATION></ANNOTATION>
  </TIER>
  <LINGUISTIC_TYPE GRAPHIC_REFERENCES="false" LINGUISTIC_TYPE_ID="utterance" TIME_ALIGNABLE="true"/>
  <LINGUISTIC_TYPE CONSTRAINTS="Time_Subdivision" GRAPHIC_REFERENCES="false" LINGUISTIC_TYPE_ID="words" TIME_ALIGNABLE="true"/>
  <LINGUISTIC_TYPE CONSTRAINTS="Symbolic_Association" GRAPHIC_REFERENCES="false" LINGUISTIC_TYPE_ID="translation" TIME_ALIGNABLE="false"/>
  <LINGUISTIC_TYPE CONSTRAINTS="Symbolic_Subdivision" GRAPHIC_REFERENCES="false" LINGUISTIC_TYPE_ID="morphs" TIME_ALIGNABLE="false"/>
</ANNOTATION_DOCUMENT>
)";
		auto doc = read_eaf(path(eaf));
		check(doc.layers.size() == 4, "hierarchy: four tiers");

		auto &utt = doc.layers[0];
		check(utt.count() == 4 && near(utt.events[0].end, 1.0) && str(utt.events[1].text) == "il fait beau"
		      && near(utt.events[2].start, 1.6) && near(utt.events[2].end, 2.0) && near(utt.events[3].end, 2.5),
		      "hierarchy: top tier with its gaps");

		auto &words = doc.layers[1];
		check(words.count() == 5 && near(words.events[1].start, 1.0) && near(words.events[1].end, 1.2)
		      && near(words.events[2].end, 1.4) && near(words.events[3].end, 1.6) && str(words.events[2].text) == "fait",
		      "hierarchy: unaligned slots spread evenly over the parent");

		auto &tr = doc.layers[2];
		check(tr.count() == 3 && near(tr.events[1].start, 1.0) && near(tr.events[1].end, 1.6)
		      && str(tr.events[1].text) == "the weather is nice", "hierarchy: symbolic association takes the parent's times");

		auto &morphs = doc.layers[3];
		check(morphs.count() == 3 && str(morphs.events[1].text) == "ou" && near(morphs.events[1].start, 2.0)
		      && near(morphs.events[1].end, 2.25) && str(morphs.events[2].text) == "i" && near(morphs.events[2].end, 2.5),
		      "hierarchy: symbolic subdivision in order, sharing the parent's time");

		check(doc.placed == 6 && doc.skipped == 0, "hierarchy: placed and skipped annotations are counted");
		check(str(doc.media) == std::filesystem::weakly_canonical(dir / "rec.wav").string(),
		      "hierarchy: moved media file found next to the .eaf file");
	}

	// ── Media files synchronized with an offset ──────────────────────────────────────────────────────────────────────
	{
		auto write = [&](const char *name, const std::string &media, const char *type) {
			std::ofstream(dir / name) << R"(<?xml version="1.0" encoding="UTF-8"?>
<ANNOTATION_DOCUMENT AUTHOR="" DATE="2026-01-01T00:00:00+00:00" FORMAT="3.0" VERSION="3.0">
  <HEADER MEDIA_FILE="" TIME_UNITS="milliseconds">)" << media << R"(</HEADER>
  <TIME_ORDER>
    <TIME_SLOT TIME_SLOT_ID="ts1" TIME_VALUE="500"/>
    <TIME_SLOT TIME_SLOT_ID="ts2"/>
    <TIME_SLOT TIME_SLOT_ID="ts3" TIME_VALUE="1500"/>
  </TIME_ORDER>
  <TIER LINGUISTIC_TYPE_REF=")" << type << R"(" TIER_ID="words">
    <ANNOTATION><ALIGNABLE_ANNOTATION ANNOTATION_ID="a1" TIME_SLOT_REF1="ts1" TIME_SLOT_REF2="ts2"><ANNOTATION_VALUE>le</ANNOTATION_VALUE></ALIGNABLE_ANNOTATION></ANNOTATION>
    <ANNOTATION><ALIGNABLE_ANNOTATION ANNOTATION_ID="a2" TIME_SLOT_REF1="ts2" TIME_SLOT_REF2="ts3"><ANNOTATION_VALUE>chat</ANNOTATION_VALUE></ALIGNABLE_ANNOTATION></ANNOTATION>
  </TIER>
  <LINGUISTIC_TYPE GRAPHIC_REFERENCES="false" LINGUISTIC_TYPE_ID=")" << type << R"(" TIME_ALIGNABLE="true"/>
</ANNOTATION_DOCUMENT>
)";
			return path(dir / name);
		};
		auto descriptor = [](const std::string &file, const std::string &origin) {
			return "<MEDIA_DESCRIPTOR MEDIA_URL=\"file:///nowhere/" + file + "\" MIME_TYPE=\"x\" RELATIVE_MEDIA_URL=\"./" + file + "\""
			     + (origin.empty() ? "" : " TIME_ORIGIN=\"" + origin + "\"") + "/>";
		};

		// The video is the master (offset 250 ms); the offset of the audio file is the one that counts.
		auto both = write("offset.eaf", descriptor("v.mp4", "250") + descriptor("rec.wav", "1000"), "default-lt");
		auto doc = read_eaf(both);
		auto &w = doc.layers[0];
		check(near(doc.offset, 1.0), "offset: that of the audio file, not of the video");
		check(w.count() == 3 && near(w.events[0].end, 1.5) && near(w.events[1].end, 2.0) && near(w.events[2].end, 2.5),
		      "offset: added to the times, unaligned slots included");

		check(near(read_eaf(both, path(dir / "media" / "v.mp4")).offset, 0.25), "offset: that of the file given instead, found by its name");
		check(near(read_eaf(both, path(dir / "media" / "s.wav")).offset, 1.0), "offset: that of the first audio file for an unknown file");
		check(near(read_eaf(write("missing.eaf", descriptor("gone.wav", "300"), "default-lt")).offset, 0.3),
		      "offset: applied even if the audio file is missing");

		auto none = read_eaf(write("none.eaf", descriptor("rec.wav", ""), "default-lt"));
		check(none.offset == 0 && near(none.layers[0].events[0].end, 0.5), "offset: none by default");

		auto before = read_eaf(write("before.eaf", descriptor("rec.wav", "-1000"), "default-lt"));
		auto &b = before.layers[0];
		check(before.skipped == 1 && b.count() == 1 && near(b.events[0].start, 0) && near(b.events[0].end, 0.5)
		      && str(b.events[0].text) == "chat", "offset: labels before the beginning of the sound are left out");
		auto points = read_eaf(write("points.eaf", descriptor("rec.wav", "-700"), ELAN_INSTANT_TYPE));
		check(points.skipped == 1 && points.layers[0].count() == 1 && near(points.layers[0].events[0].start, 0.3),
		      "offset: instants before the beginning of the sound too");
	}

	std::filesystem::remove_all(dir);
	std::printf("%s\n", g_failures ? "SOME TESTS FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
