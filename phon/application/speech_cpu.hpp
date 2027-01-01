// Phonometrica — check that this computer can run the speech models (transcription, alignment, speaker separation, part
// of speech tagging, pause detection).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// On x86, ggml's kernels are compiled for AVX2 (phon/third_party/whisper/ CMakeLists.txt): without this check, the
// application would crash on a CPU that does not have it.

#ifndef PHONOMETRICA_SPEECH_CPU_HPP
#define PHONOMETRICA_SPEECH_CPU_HPP

#include <stdexcept>

#if defined(PHON_GGML_NEEDS_AVX2) && defined(_MSC_VER)
#include <intrin.h>
#endif

namespace phonometrica {

inline bool cpu_runs_speech_models()
{
#if !defined(PHON_GGML_NEEDS_AVX2)
	return true;
#elif defined(_MSC_VER)
	int regs[4]; // eax, ebx, ecx, edx
	__cpuid(regs, 0);
	if (regs[0] < 7)
		return false;
	__cpuid(regs, 1);
	const bool fma = regs[2] & (1 << 12);
	const bool osxsave = regs[2] & (1 << 27);
	// The operating system must also save the AVX registers (bits 1 and 2 of XCR0).
	if (!fma || !osxsave || (_xgetbv(0) & 6) != 6)
		return false;
	__cpuidex(regs, 7, 0);
	return regs[1] & (1 << 5);
#else
	__builtin_cpu_init();
	return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma");
#endif
}

// To be called before a model is loaded: loading one already runs ggml's kernels.
inline void require_speech_cpu()
{
	if (!cpu_runs_speech_models())
		throw std::runtime_error("The processor of this computer is too old to run speech models: they need the AVX2 instructions");
}

} // namespace phonometrica

#endif // PHONOMETRICA_SPEECH_CPU_HPP
