// Phonometrica — entry point of phon_stats, the headless statistics host.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Registers the statistics natives on a Runtime and runs the given script: `phon_stats <script.phon>`.

#include <cstdio>
#include <exception>
#include <string>

#include <phon/runtime.hpp>
#include <phon/string.hpp>

namespace phonometrica::stats_host {
void register_bindings(Runtime &rt);
}

int main(int argc, char **argv)
{
	using namespace phonometrica;

	const char *script = nullptr;
	Runtime rt;
	stats_host::register_bindings(rt);

	for (int i = 1; i < argc; ++i)
	{
		std::string arg(argv[i]);
		if (arg == "-I" && i + 1 < argc)
		{
			rt.add_import_path(String(argv[++i]));
		}
		else if (!script)
		{
			script = argv[i];
		}
		else
		{
			std::fprintf(stderr, "usage: phon_stats [-I import_dir]... <script.phon>\n");
			return 2;
		}
	}
	if (!script)
	{
		std::fprintf(stderr, "usage: phon_stats [-I import_dir]... <script.phon>\n");
		return 2;
	}

	try
	{
		rt.do_file(String(script));
	}
	catch (RuntimeError &e)
	{
		// Not a std::exception: the engine's script-error carrier (message + line).
		std::fprintf(stderr, "%.*s (line %d)\n", (int) e.message.size(), e.message.data(),
		             e.line);
		return 1;
	}
	catch (std::exception &e)
	{
		std::fprintf(stderr, "%s\n", e.what());
		return 1;
	}

	return 0;
}
