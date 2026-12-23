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
 * Created: 23/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: evaluations of a fit that do not depend on one another, on several threads (the points of the integration  *
 * rules of Bayesian mixed models and of Bayesian GAMs, the points of a finite-difference gradient), with a result     *
 * that does not depend on the number of threads. Moved here from mixed_model.cpp.                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PARALLEL_HPP
#define PHONOMETRICA_PARALLEL_HPP

#include <algorithm>
#include <atomic>
#include <cfenv>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <system_error>
#include <thread>
#include <vector>
#ifdef PHON_CELL_THREAD_GUARD
#include <phon/engine/core/cell.hpp>
#endif

namespace phonometrica::stats {


// The number of threads for the evaluations of a fit that do not depend on
// one another (the points of the integration rule, the points of a finite
// difference gradient), the calling thread included: the cores of the
// machine, 8 at most; PHON_STATS_THREADS (undocumented) sets it, 1 for an
// evaluation in sequence. The result of a fit does not depend on it (see
// for_each_index).
inline int stats_threads()
{
	static const int threads = []() -> int {
		const char *e = std::getenv("PHON_STATS_THREADS");
		if (e && e[0])
		{
			const long v = std::strtol(e, nullptr, 10);
			if (v >= 1) return (int) std::min<long>(v, 64);
		}
		return (int) std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
	}();
	return threads;
}

// Calls f(i) once for every i in [0, count), on up to `threads` threads, the
// calling one included. The indices are taken in any order: f(i) must write
// only what belongs to i, and the caller reduces the results in the order of
// the indices once this function has returned, so that the outcome does not
// depend on the number of threads or on their timing. If calls throw, the
// exception of the smallest index is thrown again when every call has
// returned: the one a loop over i would have stopped on. The threads run in
// the floating-point environment of the caller. A call made from inside
// another one runs on the thread that makes it.
//
// for_each_index_on calls f(lane, i), `lane` the number of the thread that
// makes the call, from 0 (the calling thread) to for_each_index_lanes() − 1:
// for what a thread must have of its own (a linear system that an evaluation
// overwrites).
inline thread_local bool for_each_index_inside = false;

inline int for_each_index_lanes(int threads, intptr_t count)
{
	if (count <= 0) return 0;
	if (for_each_index_inside) return 1;
	return (int) std::max<intptr_t>(1, std::min<intptr_t>(threads, count));
}

template <class F>
void for_each_index_on(int threads, intptr_t count, F &&f)
{
	if (count <= 0) return;
	threads = for_each_index_lanes(threads, count);
	if (threads <= 1)
	{
		for (intptr_t i = 0; i < count; i++) f(0, i);
		return;
	}
	std::vector<std::exception_ptr> failed((size_t) count);
	std::atomic<intptr_t> next{0};
	std::fenv_t env;
	std::fegetenv(&env);
	auto work = [&](int lane) {
		struct Inside
		{
			Inside() { for_each_index_inside = true; }
			~Inside() { for_each_index_inside = false; }
		} inside;
		if (lane != 0) std::fesetenv(&env);
#ifdef PHON_CELL_THREAD_GUARD
		// Test builds: f must not add or drop a reference to a string or an
		// array of the caller (see cell.hpp).
		CellGuestScope guest;
#endif
		for (;;)
		{
			const intptr_t i = next.fetch_add(1, std::memory_order_relaxed);
			if (i >= count) break;
			try
			{
				f(lane, i);
			}
			catch (...)
			{
				failed[(size_t) i] = std::current_exception();
			}
		}
	};
	std::vector<std::thread> pool;
	pool.reserve((size_t) threads - 1);
	try
	{
		for (int t = 1; t < threads; t++) pool.emplace_back(work, t);
	}
	catch (const std::system_error &)
	{
		// No more threads to be had: those that started and the caller do the work.
	}
	work(0);
	for (auto &th : pool) th.join();
	for (auto &e : failed)
		if (e) std::rethrow_exception(e);
}

template <class F>
void for_each_index(int threads, intptr_t count, F &&f)
{
	for_each_index_on(threads, count, [&](int, intptr_t i) { f(i); });
}

} // namespace phonometrica::stats

#endif // PHONOMETRICA_PARALLEL_HPP
