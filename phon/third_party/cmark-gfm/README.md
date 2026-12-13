# cmark-gfm

GitHub's fork of cmark, the reference CommonMark parser, with the GitHub Flavored Markdown (GFM) extensions.

- Upstream: https://github.com/github/cmark-gfm
- Version: 0.29.0.gfm.14 (tag `0.29.0.gfm.14`, released 2026-11-18).
  Tarball SHA-256: `1c1acf50c5e9939e170b6e017ec06fcf94abeb383670b819d091a285b7ba11fe`.
- Licence: BSD 2-clause, with MIT and other permissive licences for some files (see `COPYING`).

Phonometrica never calls cmark-gfm directly: everything goes through the thin C++ layer in
`phon/utils/markdown.hpp`, so that the parser can be replaced without touching its users.

## What is vendored

- `src/`: the library sources of upstream's `src/` (everything in `LIBRARY_SOURCES`, plus the headers and `.inc`
  tables). Left out: `main.c` (the command-line program), the re2c source `scanners.re` (the generated `scanners.c`
  is kept) and the configure templates.
- `extensions/`: the core extensions (strikethrough, task lists, tables, autolinks, tag filter), without
  `ext_scanners.re` (the generated `ext_scanners.c` is kept).
- `generated/`: hand-written replacements for the headers that upstream's CMake build configures:
  `private/config.h` (only seen by cmark-gfm's own sources), and `public/cmark-gfm_version.h` and
  `public/cmark-gfm_export.h` (static linking, so the export macros are empty).

One source file is patched: `open_tasklist_item` in `extensions/tasklist.c`, which checked a task item whenever
`[x]` appeared later on its line and did not recognise task items in block quotes. See `../PATCHES.md`. To upgrade,
copy the same files from the new release, reapply the patch if it is still needed, and update the version numbers in
`generated/public/cmark-gfm_version.h` and in this file.
