# Vendored espeak-ng 1.52.0, used only to convert text to phones (grapheme-to-phoneme conversion) for forced
# alignment. See README.md for what was kept and why.
#
# Targets:
#   espeak-ng           static library (no audio output, no Klatt, speechPlayer, MBROLA, sonic or async synthesis)
#   espeak-ng-compiler  upstream's command-line program, run at build time to compile the language data
#   espeak-ng-data      custom target that builds ${ESPEAK_NG_DATA_ROOT}/espeak-ng-data
#
# Sets ESPEAK_NG_DATA_ROOT (cache, internal): the directory that contains the compiled espeak-ng-data folder, i.e. the
# path to give espeak_ng_InitializePath().

cmake_minimum_required(VERSION 3.16)

set(ESPEAK_SRC ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(ESPEAK_LIB_SRC ${ESPEAK_SRC}/libespeak-ng)

include(CheckSymbolExists)
check_symbol_exists(mkstemp "stdlib.h" ESPEAK_HAVE_MKSTEMP)

# config.h normally generated from config.h.in by upstream's CMake: every optional synthesis feature is off.
set(ESPEAK_CONFIG_DIR ${CMAKE_CURRENT_BINARY_DIR}/include)
if(ESPEAK_HAVE_MKSTEMP)
    set(_espeak_mkstemp 1)
else()
    set(_espeak_mkstemp 0)
endif()
file(WRITE ${ESPEAK_CONFIG_DIR}/config.h.tmp
"#define HAVE_MKSTEMP ${_espeak_mkstemp}
#define USE_ASYNC 0
#define USE_KLATT 0
#define USE_LIBPCAUDIO 0
#define USE_LIBSONIC 0
#define USE_MBROLA 0
#define USE_SPEECHPLAYER 0
#define PACKAGE_VERSION \"1.52.0\"
")
configure_file(${ESPEAK_CONFIG_DIR}/config.h.tmp ${ESPEAK_CONFIG_DIR}/config.h COPYONLY)

# ---- Unicode character database (ucd-tools) ----

add_library(espeak-ucd STATIC
    ${ESPEAK_SRC}/ucd-tools/src/case.c
    ${ESPEAK_SRC}/ucd-tools/src/categories.c
    ${ESPEAK_SRC}/ucd-tools/src/ctype.c
    ${ESPEAK_SRC}/ucd-tools/src/proplist.c
    ${ESPEAK_SRC}/ucd-tools/src/scripts.c
    ${ESPEAK_SRC}/ucd-tools/src/tostring.c
)
set_property(TARGET espeak-ucd PROPERTY POSITION_INDEPENDENT_CODE ON)
target_include_directories(espeak-ucd PUBLIC ${ESPEAK_SRC}/ucd-tools/src/include)

# ---- Library ----

add_library(espeak-ng STATIC
    ${ESPEAK_LIB_SRC}/common.c
    ${ESPEAK_LIB_SRC}/mnemonics.c
    ${ESPEAK_LIB_SRC}/error.c
    ${ESPEAK_LIB_SRC}/ieee80.c
    ${ESPEAK_LIB_SRC}/compiledata.c
    ${ESPEAK_LIB_SRC}/compiledict.c
    ${ESPEAK_LIB_SRC}/dictionary.c
    ${ESPEAK_LIB_SRC}/encoding.c
    ${ESPEAK_LIB_SRC}/intonation.c
    ${ESPEAK_LIB_SRC}/langopts.c
    ${ESPEAK_LIB_SRC}/numbers.c
    ${ESPEAK_LIB_SRC}/phoneme.c
    ${ESPEAK_LIB_SRC}/phonemelist.c
    ${ESPEAK_LIB_SRC}/readclause.c
    ${ESPEAK_LIB_SRC}/setlengths.c
    ${ESPEAK_LIB_SRC}/soundicon.c
    ${ESPEAK_LIB_SRC}/spect.c
    ${ESPEAK_LIB_SRC}/ssml.c
    ${ESPEAK_LIB_SRC}/synthdata.c
    ${ESPEAK_LIB_SRC}/synthesize.c
    ${ESPEAK_LIB_SRC}/tr_languages.c
    ${ESPEAK_LIB_SRC}/translate.c
    ${ESPEAK_LIB_SRC}/translateword.c
    ${ESPEAK_LIB_SRC}/voices.c
    ${ESPEAK_LIB_SRC}/wavegen.c
    ${ESPEAK_LIB_SRC}/speech.c
    ${ESPEAK_LIB_SRC}/espeak_api.c
)
set_property(TARGET espeak-ng PROPERTY POSITION_INDEPENDENT_CODE ON)
set_property(TARGET espeak-ng PROPERTY C_STANDARD 99)
# Upstream adds include/compat for every platform (it holds wrappers for headers MSVC lacks).
target_include_directories(espeak-ng BEFORE
    PUBLIC ${ESPEAK_SRC}/include
    PRIVATE ${ESPEAK_SRC}/include/compat ${ESPEAK_CONFIG_DIR})
# LIBESPEAK_NG_EXPORT: static library, so no dllimport on Windows. N_PATH_HOME: the data path is held in a fixed
# buffer of 160 bytes on POSIX systems, too short for deep build or installation directories.
target_compile_definitions(espeak-ng
    PUBLIC LIBESPEAK_NG_EXPORT=1
    PRIVATE N_PATH_HOME=1024 "PATH_ESPEAK_DATA=\"/usr/share/espeak-ng-data\"")
if(MSVC)
    target_compile_definitions(espeak-ng PRIVATE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
    target_compile_options(espeak-ng PRIVATE /w)
    target_compile_options(espeak-ucd PRIVATE /w)
else()
    target_compile_options(espeak-ng PRIVATE -fvisibility=hidden -fwrapv -w)
    target_compile_options(espeak-ucd PRIVATE -w)
endif()
target_link_libraries(espeak-ng PRIVATE espeak-ucd)
if(NOT MSVC)
    target_link_libraries(espeak-ng PRIVATE m)
endif()

# ---- Data compiler (host tool) ----

add_executable(espeak-ng-compiler EXCLUDE_FROM_ALL ${ESPEAK_SRC}/espeak-ng.c)
target_include_directories(espeak-ng-compiler PRIVATE ${ESPEAK_SRC}/include/compat ${ESPEAK_CONFIG_DIR})
target_link_libraries(espeak-ng-compiler PRIVATE espeak-ng)
if(MSVC)
    target_sources(espeak-ng-compiler PRIVATE ${ESPEAK_SRC}/compat/getopt.c)
    target_compile_definitions(espeak-ng-compiler PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(espeak-ng-compiler PRIVATE /w)
else()
    target_compile_options(espeak-ng-compiler PRIVATE -w)
endif()
set_target_properties(espeak-ng-compiler PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# ---- Language data ----
#
# Same steps as upstream's cmake/data.cmake: compile intonations, then phonemes, then one dictionary per language.
# The phoneme compiler writes a log next to its sources, so phsource is copied into the build tree first. Voice
# variants (voices/!v) and MBROLA voices are left out: they only matter for speech synthesis.

set(ESPEAK_NG_DATA_ROOT ${CMAKE_BINARY_DIR}/espeak CACHE INTERNAL "Directory that contains the compiled espeak-ng-data")
set(_data_dir ${ESPEAK_NG_DATA_ROOT}/espeak-ng-data)
set(_phon_tmp ${ESPEAK_NG_DATA_ROOT}/phsource)
set(_dict_tmp ${ESPEAK_NG_DATA_ROOT}/dictsource)
set(_phon_src ${CMAKE_CURRENT_SOURCE_DIR}/phsource)
set(_dict_src ${CMAKE_CURRENT_SOURCE_DIR}/dictsource)

file(MAKE_DIRECTORY ${_data_dir} ${_dict_tmp})
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/espeak-ng-data/lang DESTINATION ${_data_dir})
file(COPY ${_phon_src} DESTINATION ${ESPEAK_NG_DATA_ROOT})

set(_run ${CMAKE_COMMAND} -E env "ESPEAK_DATA_PATH=${ESPEAK_NG_DATA_ROOT}" $<TARGET_FILE:espeak-ng-compiler>)

add_custom_command(
    OUTPUT ${_data_dir}/intonations
    COMMAND ${_run} --compile-intonations > ${ESPEAK_NG_DATA_ROOT}/compile-intonations.log
    WORKING_DIRECTORY ${_phon_tmp}
    DEPENDS espeak-ng-compiler ${_phon_src}/intonation
    COMMENT "espeak-ng: compiling intonations"
)

file(GLOB_RECURSE _phon_deps ${_phon_src}/ph_* ${_phon_src}/phonemes)
add_custom_command(
    OUTPUT ${_data_dir}/phondata ${_data_dir}/phonindex ${_data_dir}/phontab ${_data_dir}/phondata-manifest
    COMMAND ${_run} --compile-phonemes > ${ESPEAK_NG_DATA_ROOT}/compile-phonemes.log
    WORKING_DIRECTORY ${_phon_tmp}
    DEPENDS espeak-ng-compiler ${_data_dir}/intonations ${_phon_deps}
    COMMENT "espeak-ng: compiling phonemes"
)

# Languages with a dictionary, as in upstream's cmake/data.cmake.
set(ESPEAK_NG_DICTIONARIES
    af am an ar as az ba be bg bn bpy bs ca chr cmn cs cv cy da de el en eo es et eu fa fi fr ga gd gn grc gu
    hak haw he hi hr ht hu hy ia id io is it ja jbo ka kk kl kn kok ko ku ky la lb lfn lt lv mi mk ml mr ms mto
    mt my nci ne nl nog no om or pap pa piqd pl pt py qdb quc qu qya ro ru sd shn si sjn sk sl smj sq sr sv sw
    ta te ti th tk tn tr tt ug uk ur uz vi yue)

set(_dict_outputs)
foreach(_lang ${ESPEAK_NG_DICTIONARIES})
    set(_deps ${_dict_src}/${_lang}_rules ${_dict_src}/${_lang}_list)
    # The large optional word lists of upstream's dictsource/extra (ru, cmn, yue) are not vendored; copying one into
    # dictsource/extra is enough for it to be used.
    if(EXISTS ${_dict_src}/extra/${_lang}_listx)
        list(APPEND _deps ${_dict_src}/extra/${_lang}_listx)
    elseif(EXISTS ${_dict_src}/${_lang}_listx)
        list(APPEND _deps ${_dict_src}/${_lang}_listx)
    endif()
    if(EXISTS ${_dict_src}/${_lang}_emoji)
        list(APPEND _deps ${_dict_src}/${_lang}_emoji)
    endif()
    add_custom_command(
        OUTPUT ${_data_dir}/${_lang}_dict
        COMMAND ${CMAKE_COMMAND} -E copy ${_deps} ${_dict_tmp}/
        COMMAND ${_run} --compile=${_lang} > ${_dict_tmp}/${_lang}.log 2>&1
        WORKING_DIRECTORY ${_dict_tmp}
        DEPENDS espeak-ng-compiler ${_data_dir}/phondata ${_deps}
        COMMENT "espeak-ng: compiling dictionary ${_lang}"
    )
    list(APPEND _dict_outputs ${_data_dir}/${_lang}_dict)
endforeach()

add_custom_target(espeak-ng-data DEPENDS ${_data_dir}/intonations ${_data_dir}/phondata ${_dict_outputs})
