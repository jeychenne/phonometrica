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
 * Created: 19/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: transcription in the background (phon/gui/transcription_worker.cpp, transcription_status.cpp): the worker  *
 * shares no string with the GUI thread, reports its end once and on the GUI thread, can be cancelled and destroyed at *
 * any time; the status bar shows the right buttons in each state. No Whisper model is needed: the transcription fails.*
 *                                                                                                                     *
 *     test_transcription_background SOUND.wav                                                                         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <string>
#include <QApplication>
#include <QElapsedTimer>
#include <QProgressBar>
#include <QThread>
#include <QToolButton>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/gui/transcription_status.hpp>
#include <phon/gui/transcription_worker.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static void test_options()
{
	Transcriber::Options opts;
	opts.model_path = "/models/ggml-base.bin";
	opts.pauses.vad_model_path = "/models/silero.bin";
	auto copy = opts.detached();

	const std::pair<const String *, const String *> strings[] = {
		{ &opts.model_path, &copy.model_path }, { &opts.language, &copy.language },
		{ &opts.layer_label, &copy.layer_label }, { &opts.pause_layer_label, &copy.pause_layer_label },
		{ &opts.speaker_model_path, &copy.speaker_model_path }, { &opts.speaker_prefix, &copy.speaker_prefix },
		{ &opts.pauses.vad_model_path, &copy.pauses.vad_model_path },
		{ &opts.pauses.speech_label, &copy.pauses.speech_label },
		{ &opts.pauses.silence_label, &copy.pauses.silence_label },
	};
	bool equal = true, separate = true;
	for (auto [a, b] : strings)
	{
		equal = equal && *a == *b;
		separate = separate && a->data() != b->data();
	}
	check(equal, "detached options: same values");
	check(separate, "detached options: no string shared with the original");
}

static void test_worker(const Handle<Sound> &sound)
{
	Transcriber::Options opts;
	opts.model_path = "/nonexistent/ggml-none.bin";

	{
		TranscriptionWorker worker(sound, opts);
		check(sound->loaded(), "worker: the sound is loaded before the thread starts");

		int finished = 0;
		bool gui_thread = false;
		QObject::connect(&worker, &TranscriptionWorker::finished, &worker, [&]() {
			finished++;
			gui_thread = QThread::currentThread() == qApp->thread();
		}, Qt::DirectConnection);
		worker.start();

		QElapsedTimer timer;
		timer.start();
		while (finished == 0 && timer.elapsed() < 20000)
			QApplication::processEvents(QEventLoop::AllEvents, 20);
		for (int i = 0; i < 5; i++)
			QApplication::processEvents(QEventLoop::AllEvents, 10);

		check(finished == 1, "worker: finished() emitted once");
		check(gui_thread, "worker: finished() emitted on the GUI thread");
		check(!worker.succeeded() && !worker.cancelled(), "worker: without a model, the transcription fails");
		check(!worker.errorMessage().isEmpty(), "worker: the error is reported");
	}

	{
		TranscriptionWorker worker(sound, opts);
		worker.start();
		worker.cancel();
		check(worker.cancelled(), "worker: cancelled");
	}
	check(true, "worker: destroyed while running");

	{
		TranscriptionWorker worker(sound, opts);
	}
	check(true, "worker: destroyed without having been started");

	bool thrown = false;
	try
	{
		TranscriptionWorker worker(Handle<Sound>::make(nullptr, String("/nonexistent/sound.wav")), opts);
	}
	catch (std::exception &)
	{
		thrown = true;
	}
	check(thrown, "worker: a sound that cannot be read is refused at once");
}

static void test_status()
{
	using State = TranscriptionStatus::State;
	TranscriptionStatus status;
	auto *bar = status.findChild<QProgressBar *>();
	auto *button = status.findChild<QToolButton *>(QStringLiteral("transcriptionButton"));
	int cancelled = 0, details = 0;
	QObject::connect(&status, &TranscriptionStatus::cancelRequested, [&]() { cancelled++; });
	QObject::connect(&status, &TranscriptionStatus::detailsRequested, [&]() { details++; });

	check(status.state() == State::Idle && status.isHidden(), "status: hidden at first");

	status.showRunning(QStringLiteral("interview.wav"));
	status.setProgress(40);
	check(!status.isHidden() && !bar->isHidden() && bar->value() == 40, "status: progress shown");
	button->click();
	check(cancelled == 1 && details == 0, "status: the button cancels");

	status.showCancelling();
	button->click();
	check(cancelled == 1 && !button->isEnabled(), "status: cancelled only once");

	status.showDone(QStringLiteral("interview.wav"), QStringLiteral("12 intervals"), false);
	check(bar->isHidden() && button->isEnabled(), "status: no progress bar once done");
	button->click();
	check(cancelled == 1 && details == 1, "status: the button shows the result");

	status.showFailed(QStringLiteral("interview.wav"));
	button->click();
	check(details == 2, "status: the button shows the error");

	status.showRunning(QStringLiteral("second.wav"));
	check(bar->value() == 0 && !bar->isHidden(), "status: progress starts again from 0");

	status.dismiss();
	check(status.isHidden() && status.state() == State::Idle, "status: dismissed");
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: test_transcription_background SOUND.wav\n");
		return 2;
	}

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);

	test_options();
	test_worker(Handle<Sound>::make(nullptr, String(argv[1])));
	test_status();

	std::printf("%s\n", g_failures ? "FAILED" : "all tests passed");
	return g_failures ? 1 : 0;
}
