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
 * Created: 19/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: what Speech > Transcribe and Speech > Find silences share with the script functions transcribe() and      *
 * find_silences() (H9 of PLAN-script-api-gaps.md): the models of the installation, the settings the dialogs saved,    *
 * and the annotation made from the results. Compiled in every build: without whisper, transcription and the Silero    *
 * method raise an error that says so, and the intensity method of find_silences() works.                             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <chrono>
#include <cmath>
#include <phon/application/bindings.hpp>
#include <phon/application/speech_detector.hpp>
#include <phon/application/transcriber.hpp>
#include <phon/application/settings.hpp>
#include <phon/utils/file_system.hpp>

#if PHON_WITH_QT
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#endif

namespace phonometrica {

namespace {

const char *VAD_MODEL_FILE = "ggml-silero-v6.2.0.bin";

#if PHON_WITH_QT
String from_qstring(const QString &s)
{
	return String(s.toUtf8().constData());
}

// Settings live under "pause_detection/"; "Find silences" and "Transcribe" stored their own before the pause detection
// widget existed: those are read as defaults, as the widget does.
QVariant load_setting(const QSettings &settings, const char *key, const char *legacy_key, const QVariant &def)
{
	auto full_key = QStringLiteral("pause_detection/") + QLatin1String(key);
	if (settings.contains(full_key))
		return settings.value(full_key);
	if (legacy_key && settings.contains(QLatin1String(legacy_key)))
		return settings.value(QLatin1String(legacy_key));
	return def;
}
#endif

} // namespace

// ── Speech detection ─────────────────────────────────────────────────────────────────────────────────────────────────

String SpeechDetector::default_vad_model()
{
#if PHON_WITH_QT
	// In text mode there is no QCoreApplication to ask for the executable's folder: Settings keeps it.
	const QString app_dir = QCoreApplication::instance() ? QCoreApplication::applicationDirPath()
	                                                     : QString(Settings::program_directory());
	const QString file = QString::fromUtf8(VAD_MODEL_FILE);
	QStringList candidates;
#if defined(Q_OS_MAC)
	// Phonometrica.app/Contents/MacOS -> Contents/Resources/models
	candidates << app_dir + QStringLiteral("/../Resources/models/") + file;
#elif !defined(Q_OS_WIN)
	// Linux install: <prefix>/bin/phonometrica -> <prefix>/share/phonometrica/models
	candidates << app_dir + QStringLiteral("/../share/phonometrica/models/") + file;
#endif
	// Windows install and build tree on every platform: <binary dir>/models
	candidates << app_dir + QStringLiteral("/models/") + file;
	for (const QString &path : std::as_const(candidates))
	{
		QFileInfo fi(path);
		if (fi.isFile())
			return from_qstring(fi.canonicalFilePath());
	}
#endif
	return String();
}

SpeechDetector::Options SpeechDetector::saved_options()
{
	Options opts;
	opts.method = silero_available() ? Method::Silero : Method::Intensity;
#if PHON_WITH_QT
	QSettings s;
	opts.method = Method(load_setting(s, "method", nullptr, int(opts.method)).toInt());
	opts.vad_threshold      = float(load_setting(s, "vad_threshold",      "transcribe/vad_threshold",      0.5).toDouble());
	opts.vad_min_silence_ms = load_setting(s, "vad_min_silence_ms", "transcribe/vad_min_silence_ms", 100).toInt();
	opts.vad_min_speech_ms  = load_setting(s, "vad_min_speech_ms",  "transcribe/vad_min_speech_ms",  250).toInt();
	opts.vad_padding_ms     = load_setting(s, "vad_padding_ms",     nullptr,                         30).toInt();
	opts.intensity.silence_threshold_db = load_setting(s, "silence_threshold_db", "find_silences/silence_threshold_db", -25.0).toDouble();
	opts.intensity.min_silence_duration = load_setting(s, "min_silence_duration", "find_silences/min_silence_duration", 0.20).toDouble();
	opts.intensity.min_speech_duration  = load_setting(s, "min_speech_duration",  "find_silences/min_speech_duration",  0.10).toDouble();
	opts.intensity.speech_padding       = load_setting(s, "speech_padding",       "find_silences/speech_padding",       0.10).toDouble();
	opts.speech_label  = from_qstring(load_setting(s, "speech_label",  "find_silences/speech_label",  QStringLiteral("speech")).toString());
	opts.silence_label = from_qstring(load_setting(s, "silence_label", "find_silences/silence_label", QString()).toString());
#endif
	opts.vad_model_path = default_vad_model();
	return opts;
}

String SpeechDetector::saved_layer_name()
{
#if PHON_WITH_QT
	auto name = QSettings().value("find_silences/layer_name").toString().trimmed();
	if (!name.isEmpty()) return from_qstring(name);
#endif
	return String("silences");
}

Handle<Annotation> SpeechDetector::make_annotation(const Handle<Sound> &sound, const std::vector<Region> &regions,
                                                   const Options &opts, const String &layer_name)
{
	// One interval layer covering the whole sound, with alternating silence/speech intervals (Praat's "To TextGrid
	// (silences)" model). When no speech is detected, the whole timeline becomes a single silence interval.
	auto layer = make_layer(regions, sound->duration(), layer_name, opts.speech_label, opts.silence_label);
	auto annot = Handle<Annotation>::make();
	annot->set_sound(sound);
	annot->create_empty_layer(0, layer.label, false);
	for (const auto &ev : layer.events)
		annot->add_interval(0, ev.start, ev.end, ev.text);
	return annot;
}

// ── Transcription ────────────────────────────────────────────────────────────────────────────────────────────────────

String Transcriber::model_directory()
{
#if PHON_WITH_QT
	// Models are large: they are kept out of the settings folder (as ModelDownloadDialog::modelDirectory).
	auto base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
#ifdef Q_OS_LINUX
	auto name = QStringLiteral("phonometrica");
#else
	auto name = QStringLiteral("Phonometrica");
#endif
	return from_qstring(QDir(base).filePath(name + QStringLiteral("/Models")));
#else
	return String();
#endif
}

String Transcriber::installed_model(const String &file_name)
{
	auto dir = model_directory();
	if (dir.empty()) return String();
	auto path = filesystem::join(dir, file_name);
	return filesystem::exists(path) ? path : String();
}

Transcriber::Options Transcriber::saved_options()
{
	Options opts;
#if PHON_WITH_QT
	// Keys written by TranscribeDialog (phon/gui/transcribe_dialog.cpp).
	QSettings s;
	opts.model_path = from_qstring(s.value("transcribe/model_path").toString().trimmed());
	auto language = s.value("transcribe/language", "auto").toString();
	opts.language = from_qstring(language);
	opts.keep_hesitations = s.value("transcribe/keep_hesitations", true).toBool();
	opts.detect_pauses = s.value("transcribe/detect_pauses", s.value("transcribe/vad", false)).toBool();
	opts.split_at_pauses = s.value("transcribe/split_at_pauses", true).toBool();
	opts.pause_layer = s.value("transcribe/pause_layer", s.value("transcribe/vad_speech_layer", true)).toBool();
	auto pause_label = s.value("transcribe/pause_layer_name", "pauses").toString().trimmed();
	opts.pause_layer_label = from_qstring(pause_label.isEmpty() ? QStringLiteral("pauses") : pause_label);
#endif
	opts.pauses = SpeechDetector::saved_options();
	opts.n_speakers = 1;
	opts.speaker_model_path = installed_model(speaker_model_file());
	return opts;
}

Handle<Annotation> Transcriber::make_annotation(const Handle<Sound> &sound, const Layer &result,
                                                const std::vector<Layer> &speaker_layers, const Layer *pause_layer,
                                                const Options &opts, int *segments)
{
	// One transcription layer, or one per speaker (speaker 1 first), then the speech/silence layer.
	std::vector<Layer> layers = speaker_layers;
	if (layers.empty())
		layers.push_back(result);
	if (pause_layer)
		layers.push_back(*pause_layer);
	const size_t n_transcription = speaker_layers.empty() ? 1 : speaker_layers.size();

	auto annot = Handle<Annotation>::make();
	annot->set_sound(sound);

	// When splitting at pauses, silent intervals carry the silence label.
	const String silence_label = (opts.detect_pauses && opts.split_at_pauses) ? opts.pauses.silence_label : String();
	int n_segments = 0;
	for (size_t li = 0; li < layers.size(); li++)
	{
		const auto index = intptr_t(li);
		annot->create_empty_layer(index, layers[li].label, false);
		for (const auto &ev : layers[li].events)
		{
			annot->add_interval(index, ev.start, ev.end, ev.text);
			if (li < n_transcription && !ev.text.empty() && ev.text != silence_label) n_segments++;
		}
	}
	if (segments) *segments = n_segments;
	return annot;
}

// ── Script functions ─────────────────────────────────────────────────────────────────────────────────────────────────

void Transcriber::initialize(Runtime &rt)
{
	using namespace bindings;

	// Options of pause detection, shared by transcribe() and find_silences(). Durations are in seconds whatever the
	// method (Silero's are kept in milliseconds); a key applies to the method in use.
	auto pause_option = [](Isolate &iso, const char *fn, const String &key, const Variant &v,
	                       SpeechDetector::Options &o) -> bool {
		auto number = [&]() {
			if (!v.is_number() || v.is_bool()) iso.raise(String::format("[Type error] %s: \"%s\" must be a number", fn, key.data()), 0);
			return v.to<double>();
		};
		auto text = [&]() {
			if (!v.is<String>()) iso.raise(String::format("[Type error] %s: \"%s\" must be a string", fn, key.data()), 0);
			return v.to<String>();
		};
		auto ms = [](double s) { return int(std::lround(s * 1000)); };
		// "detector" rather than "method", which is a keyword of the language (it could not be a named argument).
		if (key == "detector")
		{
			auto m = text();
			if (m == "silero") o.method = SpeechDetector::Method::Silero;
			else if (m == "intensity") o.method = SpeechDetector::Method::Intensity;
			else iso.raise(String::format("[Value error] %s: \"detector\" must be \"silero\" or \"intensity\"", fn), 0);
		}
		else if (key == "vad_model") o.vad_model_path = text();
		else if (key == "vad_threshold")
		{
			double x = number();
			if (!(x > 0 && x < 1)) iso.raise(String::format("[Value error] %s: \"vad_threshold\" must be between 0 and 1", fn), 0);
			o.vad_threshold = float(x);
		}
		else if (key == "silence_threshold") o.intensity.silence_threshold_db = number();
		else if (key == "min_speech") { double x = number(); o.vad_min_speech_ms = ms(x); o.intensity.min_speech_duration = x; }
		else if (key == "min_silence") { double x = number(); o.vad_min_silence_ms = ms(x); o.intensity.min_silence_duration = x; }
		else if (key == "padding") { double x = number(); o.vad_padding_ms = ms(x); o.intensity.speech_padding = x; }
		else if (key == "speech_label") o.speech_label = text();
		else if (key == "silence_label") o.silence_label = text();
		else return false;
		return true;
	};
	static const char *pause_keys = "\"detector\", \"vad_model\", \"vad_threshold\", \"silence_threshold\", \"min_speech\", "
	                                "\"min_silence\", \"padding\", \"speech_label\", \"silence_label\"";

	auto check_vad = [](const SpeechDetector::Options &o, const char *fn) {
		if (o.method == SpeechDetector::Method::Silero)
		{
			if (!SpeechDetector::silero_available())
				throw error("%: this build of Phonometrica has no Silero speech detector: use detector = \"intensity\"", fn);
			if (o.vad_model_path.empty() || !filesystem::exists(o.vad_model_path))
				throw error("%: the speech detection model (%) could not be found: give its path with \"vad_model\", or "
				            "use detector = \"intensity\"", fn, VAD_MODEL_FILE);
		}
	};

	// find_silences(sound [, options]): a new annotation bound to the sound, with one layer of speech and silence
	// intervals, as Speech > Find silences makes it. Without options, the dialog's last settings.
	auto find_silences = [pause_option, check_vad](Isolate &iso, const Handle<Sound> &sound, const Table *options) {
		auto opts = SpeechDetector::saved_options();
		String layer = SpeechDetector::saved_layer_name();
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				String key = k.is<String>() ? k.to<String>() : String("?");
				auto v = options->get(k);
				if (key == "layer")
				{
					if (!v.is<String>() || v.to<String>().empty())
						iso.raise(String("[Type error] find_silences: \"layer\" must be a non-empty string"), 0);
					layer = v.to<String>();
				}
				else if (!pause_option(iso, "find_silences", key, v, opts))
				{
					iso.raise(String::format("[Value error] find_silences options: unknown key \"%s\". Supported keys: "
					                         "\"layer\", %s.", key.data(), pause_keys), 0);
				}
			}
		}
		return guarded(iso, [&] {
			check_vad(opts, "find_silences");
			sound->open();
			auto regions = SpeechDetector::find_speech_regions(*sound, opts);
			return SpeechDetector::make_annotation(sound, regions, opts, layer);
		});
	};
	rt.add_function("find_silences", [find_silences](Isolate &iso, Handle<Sound> sound) -> Handle<Annotation> {
		return find_silences(iso, sound, nullptr);
	});
	rt.add_function("find_silences", [find_silences](Isolate &iso, Handle<Sound> sound, const Table &options) -> Handle<Annotation> {
		return find_silences(iso, sound, &options);
	});

	// transcribe(sound [, options]): a new annotation bound to the sound, with the layers Speech > Transcribe makes.
	// Without options, the dialog's last settings (one speaker). A run that lasts more than two seconds prints its
	// progress, one line per 10 %.
	auto transcribe = [pause_option, check_vad](Isolate &iso, const Handle<Sound> &sound, const Table *options) {
		auto opts = Transcriber::saved_options();
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				String key = k.is<String>() ? k.to<String>() : String("?");
				auto v = options->get(k);
				auto text = [&]() {
					if (!v.is<String>()) iso.raise(String::format("[Type error] transcribe: \"%s\" must be a string", key.data()), 0);
					return v.to<String>();
				};
				auto flag = [&]() {
					if (!v.is_bool()) iso.raise(String::format("[Type error] transcribe: \"%s\" must be true or false", key.data()), 0);
					return v.to<bool>();
				};
				if (key == "model") opts.model_path = text();
				else if (key == "language") opts.language = text();
				else if (key == "keep_hesitations") opts.keep_hesitations = flag();
				else if (key == "layer") opts.layer_label = text();
				else if (key == "pauses") opts.detect_pauses = flag();
				else if (key == "split_at_pauses") opts.split_at_pauses = flag();
				else if (key == "pause_layer")
				{
					// true or false, or the label of the layer (which asks for it).
					if (v.is<String>()) { opts.pause_layer = true; opts.pause_layer_label = v.to<String>(); }
					else opts.pause_layer = flag();
				}
				else if (key == "speakers")
				{
					double x = v.is_number() ? v.to<double>() : 0;
					if (x != std::floor(x) || x < 1 || x > 20)
						iso.raise(String("[Value error] transcribe: \"speakers\" must be an integer between 1 and 20"), 0);
					opts.n_speakers = int(x);
				}
				else if (key == "speaker_model") opts.speaker_model_path = text();
				else if (key == "threads")
				{
					double x = v.is_number() ? v.to<double>() : -1;
					if (x != std::floor(x) || x < 0) iso.raise(String("[Value error] transcribe: \"threads\" must be an integer >= 0"), 0);
					opts.n_threads = int(x);
				}
				else if (!pause_option(iso, "transcribe", key, v, opts.pauses))
				{
					iso.raise(String::format("[Value error] transcribe options: unknown key \"%s\". Supported keys: "
					                         "\"model\", \"language\", \"keep_hesitations\", \"layer\", \"pauses\", "
					                         "\"split_at_pauses\", \"pause_layer\", \"speakers\", \"speaker_model\", "
					                         "\"threads\", %s.", key.data(), pause_keys), 0);
				}
			}
		}
		// Several speakers need pause detection and one interval per speech region, as in the dialog.
		if (opts.n_speakers > 1) { opts.detect_pauses = true; opts.split_at_pauses = true; }

		return guarded(iso, [&] {
			if (!Transcriber::available())
				throw error("transcribe: this build of Phonometrica does not include whisper support");
			if (opts.model_path.empty() || !filesystem::exists(opts.model_path))
				throw error("transcribe: no whisper model: give its path with \"model\", or choose one once in "
				            "Speech > Transcribe (got \"%\")", opts.model_path);
			if (opts.detect_pauses) check_vad(opts.pauses, "transcribe");
			if (opts.n_speakers > 1 && (opts.speaker_model_path.empty() || !filesystem::exists(opts.speaker_model_path)))
				throw error("transcribe: several speakers need the speaker model (%): download it once in Speech > "
				            "Transcribe, or give its path with \"speaker_model\"", speaker_model_file());

			using clock = std::chrono::steady_clock;
			auto start = clock::now();
			int last_decile = -1;
			auto progress = [&](int percent, const String &) {
				if (clock::now() - start < std::chrono::seconds(2)) return true;
				int decile = percent / 10;
				if (decile != last_decile)
				{
					last_decile = decile;
					auto line = String::format("Transcribing: %d %%\n", decile * 10);
					iso.write_output(std::string_view(line.data(), line.size()));
				}
				return true;
			};

			sound->open();
			Transcriber transcriber;
			auto result = transcriber.transcribe(*sound, opts, progress);
			const Layer *pauses = transcriber.has_pause_layer() ? &transcriber.pause_layer() : nullptr;
			return Transcriber::make_annotation(sound, result, transcriber.speaker_layers(), pauses, opts);
		});
	};
	rt.add_function("transcribe", [transcribe](Isolate &iso, Handle<Sound> sound) -> Handle<Annotation> {
		return transcribe(iso, sound, nullptr);
	});
	rt.add_function("transcribe", [transcribe](Isolate &iso, Handle<Sound> sound, const Table &options) -> Handle<Annotation> {
		return transcribe(iso, sound, &options);
	});
}

} // namespace phonometrica
