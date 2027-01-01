/***********************************************************************************************************************
 *                                                                                                                       *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                               *
 *                                                                                                                       *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public     *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any        *
 * later version.                                                                                                        *
 *                                                                                                                       *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied    *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more         *
 * details.                                                                                                              *
 *                                                                                                                       *
 * You should have received a copy of the GNU General Public License along with this program. If not, see                *
 * <http://www.gnu.org/licenses/>.                                                                                       *
 *                                                                                                                       *
 * Created: 21/12/2026                                                                                                   *
 *                                                                                                                       *
 * Purpose: log Gamma for code that several threads may run at once. lgamma() of the C library writes the sign of        *
 * Gamma(x) to a global variable (signgam) on glibc and macOS: a data race when it is called from two threads, though    *
 * the value returned does not depend on it. lgamma_r() computes the same value and gives the sign to the caller.        *
 *                                                                                                                       *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_LOG_GAMMA_HPP
#define PHONOMETRICA_LOG_GAMMA_HPP

#include <cmath>

#if defined(__APPLE__)
extern "C" double lgamma_r(double, int *);
#endif

namespace phonometrica::stats {

// log |Gamma(x)|: the value of std::lgamma(x), without its write to signgam.
inline double log_gamma(double x) noexcept
{
#if defined(__GLIBC__) || defined(__APPLE__)
	int sign = 0;
	return ::lgamma_r(x, &sign);
#else
	return std::lgamma(x);
#endif
}

} // namespace phonometrica::stats

#endif // PHONOMETRICA_LOG_GAMMA_HPP
