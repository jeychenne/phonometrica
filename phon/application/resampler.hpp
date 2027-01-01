// Phonometrica — audio resampler based on SPEEX.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_RESAMPLER_HPP
#define PHONOMETRICA_RESAMPLER_HPP

#include <cstdint>
#include <phon/array.hpp>


#include <phon/third_party/r8brain/CDSPResampler.h>

namespace phonometrica {

using Resampler = r8b::CDSPResampler24;

Array<double> resample(std::span<double> input, double input_rate, double output_rate);

} // namespace phonometrica



#endif // PHONOMETRICA_RESAMPLER_HPP
