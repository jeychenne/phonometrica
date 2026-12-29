#!/bin/bash

# Checks that the Debian package runs on every x86-64 processor, and not only on those with AVX2 (x86-64-v3), which the
# "amd64v3" packages of Ubuntu need. Usage, from any folder:
#
#   packaging/linux/check_baseline.sh compiler         the default target of the compiler
#   packaging/linux/check_baseline.sh package <.deb>   the level that the program of a package asks for
#
# The kernels of ggml (transcription, alignment) are compiled for AVX2 on purpose, and the application checks the
# processor before it uses them: the instructions of the program are therefore not looked at.

set -euo pipefail

wrong() { echo "::error title=Not for every x86-64 processor::$1"; exit 1; }

case "${1:-}" in
compiler)
    # Macros of the compiler for the instructions that x86-64 itself does not have.
    macros="$("${CXX:-c++}" -dM -E -x c++ /dev/null)"
    found="$(grep -oE '__(SSE3|SSSE3|SSE4_1|SSE4_2|AVX|AVX2|FMA)__' <<< "$macros" | sort -u | tr '\n' ' ' || true)"
    [ -z "$found" ] || wrong "The compiler uses these instructions by default: $found"
    echo "Compiler: passed"
    ;;
package)
    [ -f "${2:-}" ] || { echo "usage: $0 package <.deb>" >&2; exit 2; }
    folder="$(mktemp -d)"
    trap 'rm -rf "$folder"' EXIT
    dpkg-deb --extract "$2" "$folder"
    # Written by the linker from the notes of the start files of the C library and of the static libraries.
    level="$(LC_ALL=C readelf -nW "$folder/usr/bin/phonometrica" | sed -nE 's/.*x86 ISA needed: *//p')"
    [ -n "$level" ] || wrong "The program does not say which processor it needs"
    [ "$level" = x86-64-baseline ] || wrong "The program needs $level"
    echo "Package: passed ($level)"
    ;;
*)
    echo "usage: $0 compiler | package <.deb>" >&2
    exit 2
    ;;
esac
