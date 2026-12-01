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
 * Purpose: test the version parsing and comparison used by the update check (phon/utils/version.hpp).               *
 *                                                                                                                    *
 **********************************************************************************************************************/

#include <cstdio>
#include <string>
#include <phon/utils/version.hpp>

using namespace phonometrica::utils;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	if (!condition)
	{
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++g_failures;
	}
}

static VersionNumber v(int major, int minor, int micro, int devel = 0)
{
	return VersionNumber{major, minor, micro, devel};
}

int main()
{
	// Parsing.
	check(parse_version("0.9.11") == v(0, 9, 11), "parse 0.9.11");
	check(parse_version("v0.9.11") == v(0, 9, 11), "parse v0.9.11");
	check(parse_version(" V1.2.3\n") == v(1, 2, 3), "parse with whitespace and V prefix");
	check(parse_version("0.9.12.1") == v(0, 9, 12, 1), "parse 4 components");
	check(parse_version("1") == v(1, 0, 0), "missing components are 0 (1)");
	check(parse_version("1.2") == v(1, 2, 0), "missing components are 0 (1.2)");

	for (const char *bad : {"", "v", "latest", "0.9.x", "0.9.", ".9.11", "0..11", "0.9.11-beta", "0.9.11 (devel 1)",
	                        "1.2.3.4.5", "-1.0.0", "1234567890.0.0", "0.9.11.", "0,9,11"})
		check(!parse_version(bad), std::string("reject malformed \"") + bad + "\"");

	// Ordering.
	check(v(0, 9, 11) < v(0, 9, 12), "0.9.11 < 0.9.12");
	check(v(0, 9, 12) < v(0, 10, 0), "0.9.12 < 0.10.0");
	check(v(0, 10, 0) < v(1, 0, 0), "0.10.0 < 1.0.0");
	check(v(0, 9, 11) < v(0, 9, 12, 1), "release 0.9.11 < dev build 0.9.12.1");
	check(v(0, 9, 12, 1) < v(0, 9, 12, 2), "dev build 0.9.12.1 < dev build 0.9.12.2");
	check(v(0, 9, 12, 2) < v(0, 9, 12), "dev build 0.9.12.2 < release 0.9.12");
	check(v(0, 9, 12) < v(0, 9, 13, 1), "release 0.9.12 < dev build 0.9.13.1");
	check(!(v(0, 9, 12) < v(0, 9, 12)) && v(0, 9, 12) == v(0, 9, 12), "equal versions");

	// The update check: notify only when the published version is strictly newer.
	auto dev = v(0, 9, 12, 1);
	check(!is_newer_version("v0.9.11", dev), "dev 0.9.12.1 is not told to update to 0.9.11");
	check(!is_newer_version("v0.9.10", dev), "dev 0.9.12.1 is not told to update to 0.9.10");
	check(!is_newer_version("0.9.12.1", dev), "no update to the same dev build");
	check(is_newer_version("v0.9.12", dev), "dev 0.9.12.1 is told about the release 0.9.12");
	check(is_newer_version("v0.9.13", dev), "dev 0.9.12.1 is told about 0.9.13");

	auto rel = v(0, 9, 11);
	check(!is_newer_version("v0.9.11", rel), "no update when equal");
	check(!is_newer_version("0.9.11.0", rel), "no update when equal (trailing .0)");
	check(!is_newer_version("v0.9.10", rel), "no update to an older release");
	check(is_newer_version("v0.9.12.1", rel), "a dev build of 0.9.12 is newer than 0.9.11");
	check(is_newer_version("v0.9.12", rel), "0.9.12 is newer than 0.9.11");
	check(is_newer_version("v1.0", rel), "1.0 is newer than 0.9.11");

	for (const char *bad : {"", "latest", "garbage", "v9.9.9-rc1", "99.x"})
		check(!is_newer_version(bad, rel), std::string("no update for malformed \"") + bad + "\"");

	if (g_failures == 0)
		std::printf("All version tests passed.\n");

	return g_failures == 0 ? 0 : 1;
}
