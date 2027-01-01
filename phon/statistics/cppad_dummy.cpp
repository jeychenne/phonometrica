// Phonometrica — provide the missing CppAD::local::temp_file() symbol.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// CppAD is vendored header-only, but its debug-mode NaN checking (guarded by #ifndef NDEBUG in forward.hpp) calls this
// function whose implementation lives in a .cpp source file we don't compile. This stub satisfies the linker in debug
// builds.

#include <cstdio>
#include <cstdlib>
#include <string>
#ifndef _WIN32
#include <unistd.h>
#endif
#include <cppad/local/temp_file.hpp>

namespace CppAD { namespace local {

std::string temp_file(void)
{
#ifdef _WIN32
	char buf[L_tmpnam];
	if (std::tmpnam(buf)) return std::string(buf);
	return "cppad_tmp";
#else
	std::string tpl = "/tmp/cppad_XXXXXX";
	int fd = mkstemp(&tpl[0]);
	if (fd >= 0) {
		close(fd);
		return tpl;
	}
	return "/tmp/cppad_tmp";
#endif
}

} } // namespace CppAD::local
