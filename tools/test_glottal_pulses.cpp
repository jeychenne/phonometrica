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
 * Created: 17/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of Sound::get_glottal_pulses, which the waveform overlay, exported figures and the voice     *
 * report share. On test/data/voiced_stretch.wav (synthetic, one voiced stretch from 0.3 to 1.7 s whose largest peak is*
 * not the same all along), the pulses are those of Praat on the whole sound, whatever the window they are asked for.  *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>
#include <vector>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/sound.hpp>

using namespace phonometrica;

#ifndef PHON_SOURCE_DIR
#define PHON_SOURCE_DIR "."
#endif

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static bool same_times(const std::vector<double> &a, const std::vector<double> &b, double tolerance)
{
	if (a.size() != b.size())
		return false;
	for (size_t i = 0; i < a.size(); i++)
	{
		if (std::abs(a[i] - b[i]) > tolerance)
			return false;
	}
	return true;
}

// Are the pulses of any window those of the whole sound, as when the view is scrolled and zoomed?
static bool window_independent(const Sound &sound, const speech::VoicePitchOptions &opts = {})
{
	const auto all = sound.get_glottal_pulses(1, 0, sound.duration(), opts);
	for (double width : { 0.05, 0.2, 0.7, 1.5 })
	{
		for (double t = 0; t + width <= sound.duration(); t += 0.0371)
		{
			std::vector<double> expected;
			for (double p : all)
			{
				if (p >= t && p <= t + width)
					expected.push_back(p);
			}
			if (!same_times(sound.get_glottal_pulses(1, t, t + width, opts), expected, 1e-9))
				return false;
		}
	}
	return !all.empty();
}

int main(int argc, char **argv)
{
	try
	{
		// Documents are classes of the scripting engine: they need it to be created. Settings are seeded with the
		// defaults, so that the user's own preferences play no part.
		Runtime rt;
		{
			Table phon_namespace;
			phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
			rt.add_global("phon", Variant::make(phon_namespace));
		}
		Project::preinitialize(rt);
		Project::create(rt);
		Project::initialize(rt);
		Sound::set_sound_formats();
		Settings::initialize(&rt, String(argc > 0 ? argv[0] : ""));

		auto sound = Handle<Sound>::make(nullptr, String(PHON_SOURCE_DIR "/test/data/voiced_stretch.wav"));
		sound->open();

		// Praat: To Pitch (raw autocorrelation) 0.01 s, 75-600 Hz, then To PointProcess (cc), on the whole sound: 168
		// pulses. These are the ones between 0.45 and 0.55 s, minus half a sample (Praat puts the first sample there).
		const std::vector<double> praat = { 0.455658, 0.463593, 0.471606, 0.479674, 0.487664, 0.495688, 0.503790,
		                                    0.511996, 0.520299, 0.528631, 0.536986, 0.545445 };
		const auto all = sound->get_glottal_pulses(1, 0, sound->duration());
		check(all.size() == 168, "whole sound: as many pulses as in Praat");
		check(same_times(sound->get_glottal_pulses(1, 0.45, 0.55), praat, 5e-6), "0.1 s in a long stretch: Praat's pulses");

		check(window_independent(*sound), "the pulses do not depend on the window");
		{
			// 10 ms is 220.5 samples at this rate, so that the tracker's frames start at the same samples only if the
			// analysed signal starts on an even one (see Sound::analyse_voiced_stretches). Without that, about 1 % of
			// the pulses of real recordings moved with the window; this sound is too regular to show it.
			auto path = std::filesystem::temp_directory_path() / "phon_test_glottal_pulses_22050.wav";
			sound->convert(String(path.string().c_str()), 22050, Sound::Format::WAV);
			auto resampled = Handle<Sound>::make(nullptr, String(path.string().c_str()));
			resampled->open();
			check(resampled->sample_rate() == 22050 && window_independent(*resampled),
			      "the pulses do not depend on the window at 22050 Hz");
			std::filesystem::remove(path);
		}
		check(same_times(sound->get_glottal_pulses(0, 0.45, 0.55), praat, 5e-6), "average of the channels");
		{
			// The options of the pitch settings (Sound::default_voice_pitch_options). Praat, with a Gaussian window
			// ("very accurate"): 168 pulses, these between 0.45 and 0.55 s (Praat's times); with a voicing threshold
			// of 0.9: 165 pulses.
			speech::VoicePitchOptions gaussian;
			gaussian.use_gaussian = true;
			std::vector<double> praat_gaussian = { 0.455688, 0.463622, 0.471636, 0.479704, 0.487694, 0.495717,
			                                       0.503819, 0.512026, 0.520329, 0.528661, 0.537016, 0.545475 };
			for (double &t : praat_gaussian) t -= 0.5 / sound->sample_rate();
			check(sound->get_glottal_pulses(1, 0, sound->duration(), gaussian).size() == 168,
			      "Gaussian window: as many pulses as in Praat");
			check(same_times(sound->get_glottal_pulses(1, 0.45, 0.55, gaussian), praat_gaussian, 5e-6),
			      "Gaussian window: Praat's pulses");
			check(window_independent(*sound, gaussian), "Gaussian window: the pulses do not depend on the window");
			speech::VoicePitchOptions strict;
			strict.voicing_threshold = 0.9;
			check(sound->get_glottal_pulses(1, 0, sound->duration(), strict).size() == 165,
			      "voicing threshold 0.9: as many pulses as in Praat");
			check(sound->compute_voice_report(1, 0, sound->duration(), strict).num_pulses == 165,
			      "and in the voice report");
		}

		bool ok = true;
		for (double t = 0.1; t < 1.8; t += 0.1)
		{
			auto report = sound->compute_voice_report(1, t, t + 0.1);
			ok = ok && report.num_pulses == intptr_t(sound->get_glottal_pulses(1, t, t + 0.1).size());
		}
		check(ok, "as many pulses as in the voice report");

		check(sound->get_glottal_pulses(1, 0.0, 0.1).empty(), "no pulses in noise");
		check(sound->get_glottal_pulses(1, 5.0, 6.0).empty(), "no pulses after the end of the sound");
		check(same_times(sound->get_glottal_pulses(1, -1.0, 10.0), all, 1e-9), "the window is clipped to the sound");
	}
	catch (const std::exception &e)
	{
		std::printf("EXCEPTION: %s\n", e.what());
		return 1;
	}

	std::printf("%s\n", g_failures == 0 ? "glottal pulses: all tests passed" : "glottal pulses: FAILURES");
	return g_failures == 0 ? 0 : 1;
}
