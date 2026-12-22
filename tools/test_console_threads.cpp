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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the console (phon/gui/console.cpp) with scripts that start threads. The texts and the errors of a  *
 * thread are written in the console, on the thread of the window, even if the script has ended. Runs offscreen.       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <string>
#include <QApplication>
#include <QElapsedTimer>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/console.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

// Process the events until the console contains `text` (10 seconds at most).
static bool wait_for(const Console &console, const QString &text)
{
	QElapsedTimer timer;
	timer.start();
	while (!console.toPlainText().contains(text) && timer.elapsed() < 10000)
		QApplication::processEvents(QEventLoop::AllEvents, 20);
	return console.toPlainText().contains(text);
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	Runtime rt;
	{
		// Preferences come from an empty phon.settings, not from the user's profile (see test_annotation_view.cpp).
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));
	rt.do_string("function fail(ch)\n    receive(ch)\n    print(\"from the thread\")\n    throw Error(\"broken\")\nend\n");
	{
		Console console(rt);
		console.runCode("var ch = Channel()\nspawn fail(ch)\nprint(\"end of the script\")");
		check(console.toPlainText().contains("end of the script"), "the script ends before its thread");
		check(!console.toPlainText().contains("from the thread"), "the thread still waits for a value");
		rt.do_string("send(ch, 1)");
		check(wait_for(console, "from the thread"), "a text printed by a thread after the script");
		check(wait_for(console, "Error in a thread (function 'fail', line 4): broken"), "the error that ended the thread");
		check(console.toPlainText().count("broken") == 1, "... displayed once");

		console.runCode("var t = spawn fail(ch)\nsend(ch, 1)\ntry\n    wait(t)\ncatch e\n    print(\"caught: \" & e.message)\nend");
		check(wait_for(console, "caught: broken"), "an error raised by wait");
		QApplication::processEvents();
		check(console.toPlainText().count("Error in a thread") == 1, "... is not displayed again");
		rt.do_string("spawn fail(ch)");
	}
	// The console is gone, and a thread is still running.
	rt.do_string("send(ch, 1)");
	QApplication::processEvents();
	check(true, "a thread that outlives the window");

	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
