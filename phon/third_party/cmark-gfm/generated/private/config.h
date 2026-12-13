/* Hand-written replacement for cmark-gfm's configured config.h (see ../../README.md). */
#ifndef CMARK_CONFIG_H
#define CMARK_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>

#if defined(__GNUC__) || defined(__clang__)
  #define HAVE___BUILTIN_EXPECT
  #define HAVE___ATTRIBUTE__
#endif

#ifdef HAVE___ATTRIBUTE__
  #define CMARK_ATTRIBUTE(list) __attribute__ (list)
#else
  #define CMARK_ATTRIBUTE(list)
#endif

#ifndef CMARK_INLINE
  #if defined(_MSC_VER) && !defined(__cplusplus)
    #define CMARK_INLINE __inline
  #else
    #define CMARK_INLINE inline
  #endif
#endif

#ifdef __cplusplus
}
#endif

#endif
