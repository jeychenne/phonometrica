/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <phon/file.hpp>
#include <phon/application/layer_fill.hpp>

namespace phonometrica::layer_fill {

Array<String> read_lines(const String &path, bool skip_empty)
{
	const String content = File::read_all(path);
	const char *data = content.data();
	const intptr_t size = content.size();

	Array<String> lines;
	intptr_t start = 0;

	auto add_line = [&](intptr_t from, intptr_t to) {
		String line(data + from, to - from);
		line.rtrim(); // also removes a trailing '\r' (CRLF files)
		line.ltrim();
		if (!line.empty() || !skip_empty)
			lines.append(std::move(line));
	};

	for (intptr_t i = 0; i < size; i++)
	{
		if (data[i] == '\n')
		{
			add_line(start, i);
			start = i + 1;
		}
	}
	// Last line, unless the file ends with a newline.
	if (start < size)
		add_line(start, size);

	return lines;
}

Array<intptr_t> find_targets(const Layer &layer, Target target, const String &label)
{
	Array<intptr_t> targets;
	if (layer.has_instants)
		return targets;

	for (intptr_t i = 0; i < layer.events.size(); i++)
	{
		const auto &text = layer.events[i].text;
		bool selected = false;

		switch (target)
		{
			case Target::Labelled:  selected = (text == label); break;
			case Target::AllExcept: selected = (text != label); break;
			case Target::Empty:     selected = text.empty(); break;
		}

		if (selected)
			targets.append(i);
	}

	return targets;
}

} // namespace phonometrica::layer_fill
