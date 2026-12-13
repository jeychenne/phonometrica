/* Hand-written replacement for the export header that CMake's GenerateExportHeader writes for cmark-gfm. Phonometrica
 * links cmark-gfm statically, so no symbol is exported or imported (see ../../README.md). */
#ifndef CMARK_GFM_EXPORT_H
#define CMARK_GFM_EXPORT_H

#define CMARK_GFM_EXPORT
#define CMARK_GFM_NO_EXPORT
#define CMARK_GFM_DEPRECATED
#define CMARK_GFM_DEPRECATED_EXPORT
#define CMARK_GFM_DEPRECATED_NO_EXPORT

#endif
