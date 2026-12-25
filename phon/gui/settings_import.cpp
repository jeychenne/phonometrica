/***********************************************************************************************************************
 *                                                                                                                    *
 * Copyright (C) 2026 Julien Eychenne                                                                                 *
 *                                                                                                                    *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public  *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any     *
 * later version.                                                                                                     *
 *                                                                                                                    *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more       *
 * details.                                                                                                           *
 *                                                                                                                    *
 * You should have received a copy of the GNU General Public License along with this program. If not, see             *
 * <http://www.gnu.org/licenses/>.                                                                                    *
 *                                                                                                                    *
 * Created: 25/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <QSettings>
#include <QStringList>
#include <phon/application/settings.hpp>
#include <phon/gui/settings_import.hpp>

namespace phonometrica {

namespace {

const char *IMPORTED_KEY = "old_settings_imported";

enum class Type { Boolean, Integer, Number, Text, TextList, Bytes };

struct Entry
{
	const char *category;
	const char *name;
	Type type;                      // the old file only contains text, so types must be given
	const char *older_key = nullptr; // key used by even earlier versions
};

const Entry ENTRIES[] = {
	{ "align", "dictionary", Type::Text },
	{ "align", "input", Type::Text },
	{ "align", "language", Type::Text },
	{ "align", "missing_words", Type::Text },
	{ "align", "model_path", Type::Text },
	{ "align", "pauses", Type::Boolean },
	{ "align", "phone_layer", Type::Text },
	{ "align", "phone_map", Type::Text },
	{ "align", "recent_dictionaries", Type::TextList },
	{ "align", "refine", Type::Boolean },
	{ "align", "review", Type::Boolean },
	{ "align", "review_layer", Type::Text },
	{ "align", "save", Type::Boolean },
	{ "align", "source_layer", Type::Text },
	{ "align", "tag_layers", Type::Text },
	{ "align", "tags", Type::Boolean },
	{ "align", "threshold", Type::Number },
	{ "align", "user_dictionary", Type::Text },
	{ "align", "word_labels", Type::Text },
	{ "align", "word_layer", Type::Text },
	{ "build_plugin", "folder", Type::Text },
	{ "compare_layers", "protocol", Type::Text },
	{ "fill_layer", "skip_empty", Type::Boolean },
	{ "fill_layer", "text_file", Type::Text },
	{ "find_silences", "layer_name", Type::Text },
	{ "mainwindow", "geometry", Type::Bytes },
	{ "mainwindow", "state", Type::Bytes },
	{ "merge_layers", "fuse", Type::Boolean },
	{ "merge_layers", "separator", Type::Text },
	{ "pause_detection", "method", Type::Integer },
	{ "pause_detection", "min_silence_duration", Type::Number, "find_silences/min_silence_duration" },
	{ "pause_detection", "min_speech_duration", Type::Number, "find_silences/min_speech_duration" },
	{ "pause_detection", "silence_label", Type::Text, "find_silences/silence_label" },
	{ "pause_detection", "silence_threshold_db", Type::Number, "find_silences/silence_threshold_db" },
	{ "pause_detection", "speech_label", Type::Text, "find_silences/speech_label" },
	{ "pause_detection", "speech_padding", Type::Number, "find_silences/speech_padding" },
	{ "pause_detection", "vad_min_silence_ms", Type::Integer, "transcribe/vad_min_silence_ms" },
	{ "pause_detection", "vad_min_speech_ms", Type::Integer, "transcribe/vad_min_speech_ms" },
	{ "pause_detection", "vad_padding_ms", Type::Integer },
	{ "pause_detection", "vad_threshold", Type::Number, "transcribe/vad_threshold" },
	{ "phonetize", "espeak_missing", Type::Boolean },
	{ "phonetize", "input", Type::Text },
	{ "phonetize", "layer", Type::Text },
	{ "phonetize", "save", Type::Boolean },
	{ "phonetize", "source_layer", Type::Text },
	{ "tag", "features", Type::Boolean },
	{ "tag", "features_layer", Type::Text },
	{ "tag", "lemma", Type::Boolean },
	{ "tag", "lemma_layer", Type::Text },
	{ "tag", "model_id", Type::Text },
	{ "tag", "model_path", Type::Text },
	{ "tag", "pos", Type::Boolean },
	{ "tag", "pos_layer", Type::Text },
	{ "tag", "recent_models", Type::TextList },
	{ "tag", "save", Type::Boolean },
	{ "tag", "source_layer", Type::Text },
	{ "transcribe", "detect_pauses", Type::Boolean, "transcribe/vad" },
	{ "transcribe", "keep_hesitations", Type::Boolean },
	{ "transcribe", "language", Type::Text },
	{ "transcribe", "model_path", Type::Text },
	{ "transcribe", "pause_layer", Type::Boolean, "transcribe/vad_speech_layer" },
	{ "transcribe", "pause_layer_name", Type::Text },
	{ "transcribe", "split_at_pauses", Type::Boolean },
	{ "validate_layer", "protocol", Type::Text },
};

Variant text(const QString &s)
{
	auto bytes = s.toUtf8();
	return Variant::make(String(bytes.constData(), bytes.size()));
}

// Null if the value cannot be converted.
Variant convert(const QVariant &value, Type type)
{
	bool ok = true;
	switch (type)
	{
		case Type::Boolean:
			return Variant::make(value.toBool());
		case Type::Integer:
		{
			auto n = value.toLongLong(&ok);
			return ok ? Variant::make<int64_t>(n) : Variant();
		}
		case Type::Number:
		{
			auto x = value.toDouble(&ok);
			return ok ? Variant::make(x) : Variant();
		}
		case Type::Text:
			// An unquoted text with a comma is read as a list (a file edited by hand).
			return text(value.typeId() == QMetaType::QStringList ? value.toStringList().join(QStringLiteral(", ")) : value.toString());
		case Type::TextList:
		{
			List list;
			for (auto &s : value.toStringList()) list.append(text(s));
			return Variant::make(list);
		}
		case Type::Bytes:
			return text(QString::fromLatin1(value.toByteArray().toBase64()));
	}
	return Variant();
}

} // namespace

void import_old_settings(QSettings &source)
{
	if (Settings::value_or(String("dialogs"), String(IMPORTED_KEY), false)) return;

	for (auto &entry : ENTRIES)
	{
		String category(entry.category), name(entry.name);
		if (Settings::contains(category, name)) continue;
		auto key = QStringLiteral("%1/%2").arg(QLatin1String(entry.category), QLatin1String(entry.name));
		if (!source.contains(key))
		{
			if (!entry.older_key || !source.contains(QLatin1String(entry.older_key))) continue;
			key = QLatin1String(entry.older_key);
		}
		auto value = convert(source.value(key), entry.type);
		if (!value.is_null()) Settings::set_value(category, name, std::move(value));
	}
	Settings::set_value(String("dialogs"), String(IMPORTED_KEY), true);
}

void import_old_settings()
{
	// The names are given, since a script run from the command line has no application object to take them from.
	QSettings source(QStringLiteral("Phonometrica"), QStringLiteral("Phonometrica"));
	source.setFallbacksEnabled(false);
	import_old_settings(source);
}

} // namespace phonometrica
