# cmark-gfm 0.29.0.gfm.14, vendored for the Markdown layer (phon/utils/markdown.hpp); see README.md.
# Built as one static library: the CommonMark parser and renderers (src/) and the GFM extensions (extensions/:
# strikethrough, task lists, tables, autolinks, tag filter). The configured headers are hand-written in generated/.
cmake_minimum_required(VERSION 3.16)

file(GLOB CMARK_GFM_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/extensions/*.c
)

add_library(cmark_gfm STATIC ${CMARK_GFM_SOURCES})
set_property(TARGET cmark_gfm PROPERTY POSITION_INDEPENDENT_CODE ON)
set_property(TARGET cmark_gfm PROPERTY C_STANDARD 99)
# Users see the public headers (cmark-gfm.h, cmark-gfm-extension_api.h, cmark-gfm-core-extensions.h) and the
# generated version and export headers. The configured config.h stays private: other vendored libraries have a
# config.h of their own.
target_include_directories(cmark_gfm PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/extensions
    ${CMAKE_CURRENT_SOURCE_DIR}/generated/public
)
target_include_directories(cmark_gfm PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/generated/private)
if(MSVC)
    target_compile_definitions(cmark_gfm PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(cmark_gfm PRIVATE /wd4244 /wd4267 /wd4996)
else()
    target_compile_options(cmark_gfm PRIVATE -w)
endif()
