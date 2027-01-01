// Phonometrica — implementation of layer_fill.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
