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
 * Purpose: the script function run_process(program, args [, options]), which runs another program (R, Praat...) and   *
 * returns its exit status and output. The program is started directly, without a shell: its arguments are passed as  *
 * they are, so that no quoting or expansion can change them.                                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <phon/application/process.hpp>
#include <phon/application/bindings.hpp>

#if PHON_WITH_QT
#include <QProcess>
#include <QStringList>
#endif

namespace phonometrica {

void initialize_process_natives(Runtime &rt)
{
	using namespace bindings;

	// run_process(program, args [, options]): run a program with a list of arguments and wait for it to end. Options:
	// "input" (text written to its standard input), "directory" (its working directory), "timeout" (seconds; the
	// program is stopped and an error raised past it; none by default). Returns a Table: "status" (the exit code),
	// "output" and "error" (what it wrote to its standard output and standard error, as text).
	auto run = [](Isolate &iso, const String &program, const List &args, const Table *options) -> Table {
		String input, directory;
		double timeout = 0;
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				String name = k.is<String>() ? k.to<String>() : String("?");
				auto v = options->get(k);
				if (name == "input" || name == "directory")
				{
					if (!v.is<String>()) iso.raise(String::format("[Type error] run_process: \"%s\" must be a string", name.data()), 0);
					(name == "input" ? input : directory) = v.to<String>();
				}
				else if (name == "timeout")
				{
					if (!v.is_number() || v.is_bool() || !(v.to<double>() > 0))
						iso.raise(String("[Type error] run_process: \"timeout\" must be a number of seconds > 0"), 0);
					timeout = v.to<double>();
				}
				else
				{
					iso.raise(String::format("[Value error] run_process options: unknown key \"%s\". Supported keys: "
					                         "\"input\", \"directory\", \"timeout\".", name.data()), 0);
				}
			}
		}
		if (program.empty()) iso.raise(String("[Value error] run_process: the program is empty"), 0);

		return guarded(iso, [&]() -> Table {
#if PHON_WITH_QT
			QStringList arguments;
			for (intptr_t i = 1; i <= args.size(); i++)
			{
				auto a = args.get(i);
				String text;
				if (a.is<String>()) text = a.to<String>();
				else if (a.is_number() && !a.is_bool()) text = a.is<double>() ? String::format("%.17g", a.to<double>()) : String::convert(intptr_t(a.to<int64_t>()));
				else throw error("run_process: argument % must be a string or a number", i);
				arguments << QString::fromUtf8(text.data(), int(text.size()));
			}
			QProcess process;
			if (!directory.empty()) process.setWorkingDirectory(QString::fromUtf8(directory.data(), int(directory.size())));
			process.start(QString::fromUtf8(program.data(), int(program.size())), arguments);
			if (!process.waitForStarted(-1))
				throw error("run_process: cannot start \"%\": %", program, process.errorString().toUtf8().constData());
			if (!input.empty()) process.write(input.data(), qint64(input.size()));
			process.closeWriteChannel();
			int ms = timeout > 0 ? int(std::min(timeout * 1000, 2.0e9)) : -1;
			if (!process.waitForFinished(ms))
			{
				process.kill();
				process.waitForFinished(1000);
				throw error("run_process: \"%\" did not end within % seconds and was stopped", program, timeout);
			}
			auto out = process.readAllStandardOutput();
			auto err = process.readAllStandardError();
			Table result;
			auto key = [](const char *k) { return Variant::make(String(k)); };
			// A program that crashed has no exit code of its own: -1, with the reason in "error".
			bool crashed = process.exitStatus() == QProcess::CrashExit;
			result.set(key("status"), Variant::make(intptr_t(crashed ? -1 : process.exitCode())));
			result.set(key("output"), Variant::make(String(out.constData(), out.size())));
			String err_text(err.constData(), err.size());
			if (crashed)
			{
				if (!err_text.empty() && !err_text.ends_with("\n")) err_text.append("\n");
				err_text.append("The program crashed.");
			}
			result.set(key("error"), Variant::make(err_text));
			return result;
#else
			(void) args; (void) timeout;
			throw error("run_process is not available in this build");
#endif
		});
	};
	rt.add_function("run_process", [run](Isolate &iso, const String &program, const List &args) -> Table {
		return run(iso, program, args, nullptr);
	});
	rt.add_function("run_process", [run](Isolate &iso, const String &program, const List &args, const Table &options) -> Table {
		return run(iso, program, args, &options);
	});
}

} // namespace phonometrica
