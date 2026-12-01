/**********************************************************************************************************************
 *                                                                                                                    *
 * Copyright (C) 2019-2026 Julien Eychenne <jeychenne@gmail.com>                                                      *
 *                                                                                                                    *
 * The contents of this file are subject to the Mozilla Public License Version 2.0 (the "License"); you may not use   *
 * this file except in compliance with the License. You may obtain a copy of the License at                           *
 * http://www.mozilla.org/MPL/.                                                                                       *
 *                                                                                                                    *
 * Created: 01/12/2026                                                                                                *
 *                                                                                                                    *
 * Purpose: parse and compare version numbers (used by the update check). Header-only and free of dependencies so    *
 * that it can be tested on its own (tools/test_version.cpp).                                                         *
 *                                                                                                                    *
 * A version is major.minor.micro.devel, as in CMakeLists.txt (PHON_VERSION_*). A devel number of 0 is a release;     *
 * devel d > 0 is the d-th development build leading up to major.minor.micro, so it is newer than every earlier       *
 * release and older than the release major.minor.micro itself:                                                       *
 *                                                                                                                    *
 *     0.9.11  <  0.9.12.1  <  0.9.12.2  <  0.9.12  <  0.9.13.1                                                       *
 *                                                                                                                    *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_VERSION_HPP
#define PHONOMETRICA_VERSION_HPP

#include <optional>
#include <string_view>
#include <tuple>

namespace phonometrica { namespace utils {

struct VersionNumber
{
	int major = 0;
	int minor = 0;
	int micro = 0;
	int devel = 0; // 0 for a release, d > 0 for the d-th development build of major.minor.micro.

	// Development builds sort before the release they lead up to.
	auto key() const { return std::make_tuple(major, minor, micro, devel == 0 ? 1 : 0, devel); }

	friend bool operator<(const VersionNumber &a, const VersionNumber &b) { return a.key() < b.key(); }
	friend bool operator>(const VersionNumber &a, const VersionNumber &b) { return b < a; }
	friend bool operator==(const VersionNumber &a, const VersionNumber &b) { return a.key() == b.key(); }
	friend bool operator!=(const VersionNumber &a, const VersionNumber &b) { return !(a == b); }
};

// Parse a version such as "0.9.11", "v0.9.11" or "0.9.12.1" (1 to 4 numeric components; missing ones are 0).
// Surrounding whitespace is ignored. Anything else (empty string, letters, pre-release suffixes such as "-beta",
// empty or overlong components, more than 4 components) gives nullopt.
inline std::optional<VersionNumber> parse_version(std::string_view s)
{
	auto is_space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
	while (!s.empty() && is_space(s.front())) s.remove_prefix(1);
	while (!s.empty() && is_space(s.back())) s.remove_suffix(1);
	if (!s.empty() && (s.front() == 'v' || s.front() == 'V')) s.remove_prefix(1);
	if (s.empty()) return std::nullopt;

	int parts[4] = {0, 0, 0, 0};
	int count = 0;
	size_t i = 0;

	while (true)
	{
		if (count == 4) return std::nullopt;
		size_t start = i;
		int value = 0;
		while (i < s.size() && s[i] >= '0' && s[i] <= '9')
		{
			if (i - start == 9) return std::nullopt; // guard against overflow
			value = value * 10 + (s[i] - '0');
			++i;
		}
		if (i == start) return std::nullopt; // empty or non-numeric component
		parts[count++] = value;

		if (i == s.size()) break;
		if (s[i] != '.') return std::nullopt;
		++i;
	}

	return VersionNumber{parts[0], parts[1], parts[2], parts[3]};
}

// True only if `published` is a well-formed version strictly newer than `running`.
inline bool is_newer_version(std::string_view published, const VersionNumber &running)
{
	auto v = parse_version(published);
	return v && *v > running;
}

#if defined(PHON_VERSION_MAJOR) && defined(PHON_VERSION_MINOR) && defined(PHON_VERSION_MICRO) && defined(PHON_VERSION_DEVEL)
// The version of the running program, from the PHON_VERSION_* definitions in CMakeLists.txt.
inline VersionNumber current_version()
{
	return VersionNumber{PHON_VERSION_MAJOR, PHON_VERSION_MINOR, PHON_VERSION_MICRO, PHON_VERSION_DEVEL};
}
#endif

}} // namespace phonometrica::utils

#endif // PHONOMETRICA_VERSION_HPP
