// Phonometrica — log Gamma for code that several threads may run at once.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// lgamma() of the C library writes the sign of Gamma(x) to a global variable (signgam) on glibc and macOS: a data race
// when it is called from two threads, though the value returned does not depend on it. lgamma_r() computes the same
// value and gives the sign to the caller.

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
