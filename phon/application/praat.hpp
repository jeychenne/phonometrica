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
 * Created: 28/02/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: parse Praat's TextGrid format and send commands to Praat.                                                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PRAAT_HPP
#define PHONOMETRICA_PRAAT_HPP

#include <string>
#include <string_view>
#include <utility>
#include <functional>
#include <vector>
#include <phon/string.hpp>
#include <phon/file.hpp>

namespace phonometrica { namespace praat {

struct Point
{
	double time;
	String text;
};

struct Interval
{
	double xmin;
	double xmax;
	String text;
};

// An IntervalTier (intervals) or a TextTier (points).
struct Tier
{
	String name;
	bool is_point_tier = false;
	double xmin = 0;
	double xmax = 0;
	std::vector<Interval> intervals;
	std::vector<Point> points;
};

struct TextGrid
{
	double xmin = 0;
	double xmax = 0;
	std::vector<Tier> tiers;
};

// Read a TextGrid saved in Praat's long ("text file") or short ("short text file") format. The file can be in UTF-8,
// UTF-16 or UTF-32 (with a byte order mark), UTF-16 without a byte order mark, or ISO Latin-1. Throws an error that
// names the file and the line if the file cannot be parsed, is truncated or is inconsistent (wrong counts, events out
// of order).
TextGrid read_textgrid(const String &path);

// Parse the UTF-8 text of a TextGrid. `path` is only used in error messages.
TextGrid parse_textgrid(std::string_view text, const String &path);

// Format a time as Praat does: with 15, 16 or 17 significant digits, whichever is the shortest that reads back as the
// same double, so that a time survives a write/read round trip exactly. Independent of the locale.
std::string format_number(double value);

// ── Callbacks (set by the GUI layer) ──────────────────────────────────────────
//
// run_script: write a Praat script to a temp file, then invoke `praat --send <path>`.
//   The argument is the path to the temp script file.
// open_files: invoke `praat --open <file1> [file2 ...]`.
//   The argument is a list of file paths to open.
//
// Both are set by the GUI layer at startup. If they are null, Praat integration
// is not available.

extern std::function<void(const String &temp_script_path)> send_script;
extern std::function<void(const std::vector<String> &paths)> open_files;

// Returns true if the Praat callbacks are wired (i.e. a valid path was configured).
bool available();

// ── High-level commands ───────────────────────────────────────────────────────

void open_textgrid(const String &tgd, const String &snd = String());

void open_sound(const String &path);

void open_interval(intptr_t tier, intptr_t interval, const String &textgrid, const String &sound);

// Open a TextGrid (optionally with its sound) in Praat and zoom to [start, end] on the given tier.
void open_at_time(intptr_t tier, double start, double end, const String &textgrid, const String &sound);

}} // namespace phonometrica::praat

#endif // PHONOMETRICA_PRAAT_HPP
