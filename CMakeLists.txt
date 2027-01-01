###################################
##  CMAKE FILE FOR PHONOMETRICA  ##
###################################

cmake_minimum_required(VERSION 3.20)

# Oldest version of macOS on which the application runs, on Apple silicon and on Intel: std::to_chars() for floating-point
# numbers needs 13.3. This must be set before project(). The cache of an existing build folder holds an empty value, hence
# FORCE.
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET AND NOT DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "Oldest supported version of macOS" FORCE)
endif()

if(APPLE)
    project(Phonometrica LANGUAGES C CXX)
else()
    project(phonometrica LANGUAGES C CXX)
endif(APPLE)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile_commands.json for clangd / tooling. This used to come from the engine's
# standalone project scaffolding, which A8 replaced; it belongs to the top-level project now.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)


###########################
##  COMPILATION OPTIONS  ##
###########################

option(EMBED_SCRIPTS      "Embed scripts as strings"            ON)
option(ENABLE_LOGGING     "Enable logging (always on in debug)" OFF)
option(WITH_APPLICATION   "Build the application layer"         ON)
option(WITH_GUI           "Build the user interface"            ON)
option(BUILD_CALIBRATION  "Build the headless formant-selector calibration tool" OFF)
option(PHON_BUILD_DOCS    "Build and embed documentation (requires sphinx-build)" ON)
# Off for release packages (debian/rules): the test programs and phon_stats are not installed.
option(PHON_BUILD_TESTS   "Build the test programs and phon_stats, and register the tests with CTest" ON)
option(WITH_WHISPER       "Enable audio transcription via whisper.cpp" ON)
# Grapheme-to-phoneme conversion for forced alignment, which needs the ggml acoustic model of WITH_WHISPER.
include(CMakeDependentOption)
cmake_dependent_option(WITH_ESPEAK "Enable text-to-phone conversion via espeak-ng (forced alignment)" ON
                       "WITH_WHISPER" OFF)

########################
##  OPERATING SYSTEM  ##
########################

# This block comes before the add_subdirectory() calls below on purpose: add_definitions()
# and include_directories() only reach subdirectories added after them, and test/stats_host
# compiles the same phon/analysis sources as the application (they need _USE_MATH_DEFINES
# and BOOST_ROOT on Windows).

if(WIN32)
    add_definitions(-DUNICODE -D_UNICODE -D_USE_MATH_DEFINES)
    add_definitions(-DPHON_WINDOWS=1 -DPHON_MACOS=0 -DPHON_LINUX=0 -DPHON_UNIX=0)
    # Set this variable before calling cmake on Windows
    include_directories(${BOOST_ROOT})
    # Undefine macros for std::min and std::max
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)

    add_compile_options(/bigobj)

    if(MINGW)
        add_definitions(-DPHON_POSIX=1 -DPHON_MINGW=1)
    else()
        add_definitions(-DPHON_POSIX=0 -DPHON_MINGW=0)
    endif()
    if(MSVC)
        add_definitions(-D_CRT_SECURE_NO_WARNINGS)
    endif()
else()
    add_definitions(-DPHON_POSIX=1 -DPHON_UNIX=1 -DPHON_WINDOWS=0 -DPHON_MINGW=0)
    if(APPLE)
        add_definitions(-DPHON_MACOS=1 -DPHON_LINUX=0)
        # Boost from Homebrew, whose folder is not on the default search path of the compiler. SYSTEM: after our own
        # folders, so that the libraries in phon/third_party come before those of Homebrew.
        find_path(PHON_BOOST_INCLUDE_DIR boost/math/distributions/normal.hpp PATHS /opt/homebrew/include /usr/local/include)
        if(PHON_BOOST_INCLUDE_DIR)
            include_directories(SYSTEM ${PHON_BOOST_INCLUDE_DIR})
        endif()
    else()
        add_definitions(-DPHON_MACOS=0 -DPHON_LINUX=1)
    endif()
endif()


# --- PCRE2 (vendored, static, 8-bit code units) ----------------------------------------------------
# Backs the engine's Regex type. Added before the engine subdirectory so that the target exists
# when phon/engine/CMakeLists.txt links it (it falls back to find_library when built standalone).
set(PCRE2_BUILD_PCRE2GREP OFF CACHE BOOL "" FORCE)
set(PCRE2_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(phon/third_party/pcre2 EXCLUDE_FROM_ALL)

# --- cmark-gfm (vendored, static) ------------------------------------------------------------------
# The Markdown parser behind phon/utils/markdown.hpp (research notes). Only that header includes it.
add_subdirectory(phon/third_party/cmark-gfm EXCLUDE_FROM_ALL)

# --- Scripting engine (phon/engine) ----------------------------------------------------------------
# The engine lived in a sibling repository until roadmap A8; it is now part of this repository, with
# its history preserved (git subtree). Application targets link phon_engine and reach its headers as
# <phon/engine/...> through the phon/*.hpp forwarders. The engine subdirectory owns its own targets
# (phon_engine, phon_flags, phon_repl, phon_bench, phon_unit_tests) and its tests, golden corpora and
# Unicode data live beside it. EXCLUDE_FROM_ALL keeps the auxiliary targets out of a plain `make`;
# phon_engine is still built because the application links it.
enable_testing()
add_subdirectory(phon/engine EXCLUDE_FROM_ALL)
# Headless statistics host (MIGRATION_NOTES step 4b): phon/analysis + the engine,
# no GUI or application-layer dependency. Target: phon_stats.
if(PHON_BUILD_TESTS)
    add_subdirectory(test/stats_host)
endif()


###########################
##  VERSION INFORMATION  ##
###########################

set(PHON_VERSION_MAJOR 1)
set(PHON_VERSION_MINOR 2)
set(PHON_VERSION_MICRO 0)
set(PHON_VERSION_DEVEL 0)

set(PHON_RELEASE_DATE_YEAR  2026)
set(PHON_RELEASE_DATE_MONTH 12)
set(PHON_RELEASE_DATE_DAY   29)

add_definitions(
    -DPHON_VERSION_MAJOR=${PHON_VERSION_MAJOR}
    -DPHON_VERSION_MINOR=${PHON_VERSION_MINOR}
    -DPHON_VERSION_MICRO=${PHON_VERSION_MICRO}
    -DPHON_VERSION_DEVEL=${PHON_VERSION_DEVEL}
    -DPHON_RELEASE_DATE_YEAR=${PHON_RELEASE_DATE_YEAR}
    -DPHON_RELEASE_DATE_MONTH=${PHON_RELEASE_DATE_MONTH}
    -DPHON_RELEASE_DATE_DAY=${PHON_RELEASE_DATE_DAY}
)


###########
## DEBUG ##
###########

#add_definitions(-DPHON_INLA_DEBUG=1)
#add_definitions(-DPHON_INLA_BAYES_DIAG=1)



###########################
##  COMPILE DEFINITIONS  ##
###########################

if(EMBED_SCRIPTS)
    add_definitions(-DPHON_EMBED_SCRIPTS=1)
endif()

if(ENABLE_LOGGING)
    add_definitions(-DPHON_ENABLE_LOGGING=1)
endif()

set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -DPHON_DEBUG")

if(CMAKE_COMPILER_IS_GNUCXX)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall")
endif()


###########################
##  SCRIPTING ENGINE LIB ##
###########################

if(WITH_GUI)
    find_package(Qt6 REQUIRED COMPONENTS Core)
endif()

# One include root for the whole tree: the app's phon/*.hpp forwarders and the engine's
# <phon/engine/...> headers now live under the same root, so the A1-era two-root ordering
# (app before engine, to decide which phon/error.hpp won) is gone — A8 resolved those
# duplicates by deleting the engine's copies outright.
include_directories(${CMAKE_SOURCE_DIR})

# --- Utility sources shared by the app targets ---
# Compiled into phon-app since the A1 flip (they lived in the old phon-runtime before).
# alloc.cpp and file_system.cpp are gone with the old engine (A6): their functionality
# now comes from the new engine (base/alloc, base/file_system).
set(UTILS_SOURCES
        phon/utils/atomic_file.cpp
        phon/utils/helpers.cpp
        phon/utils/matrix.cpp
        phon/utils/os.cpp
        phon/utils/print.cpp
        phon/utils/text.cpp
        phon/utils/xlsx.cpp
        phon/utils/zip.cpp
        phon/third_party/zip/zip.cpp
)

#############################
##  APPLICATION LAYER LIB  ##
#############################

if(WITH_APPLICATION)

    # ---- System libraries ----

    # libsndfile
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(SNDFILE QUIET sndfile)
    endif()
    if(NOT SNDFILE_FOUND)
        find_library(SNDFILE_LIBRARIES NAMES sndfile libsndfile-1)
        find_path(SNDFILE_INCLUDE_DIRS sndfile.h)
    endif()
    if(SNDFILE_INCLUDE_DIRS)
        include_directories(${SNDFILE_INCLUDE_DIRS})
    endif()

    # ---- Vendored header-only libraries ----

    add_definitions(-DEIGEN_MPL2_ONLY)  # Eigen already present in third_party/

    include_directories(
        ${CMAKE_SOURCE_DIR}/phon/third_party            # Eigen, LBFGSpp
        ${CMAKE_SOURCE_DIR}/phon/third_party/sptk4/include
        ${CMAKE_SOURCE_DIR}/phon/third_party/world
        ${CMAKE_SOURCE_DIR}/phon/third_party/REAPER
        ${CMAKE_SOURCE_DIR}/phon/third_party/CppAD
    )

    # ---- Platform-specific audio backend ----

    if(WIN32)
        add_definitions(-D__WINDOWS_DS__=1)
        add_definitions(-DENABLE_SNDFILE_WINDOWS_PROTOTYPES=1)
    elseif(APPLE)
        add_definitions(-D__MACOSX_CORE__=1)
    else()
        add_definitions(-D__LINUX_ALSA__=1)
    endif()

    # ---- Application sources ----

    file(GLOB APP_SOURCES
        phon/application/*.cpp
        phon/application/conc/*.cpp
        phon/analysis/*.cpp
    )

    # ---- Vendored compiled sources ----

    file(GLOB VENDOR_APP_SOURCES
        phon/third_party/pugixml/pugixml.cpp
        phon/third_party/rtaudio/RtAudio.cpp
        phon/third_party/sqlite/sqlite3.c
        phon/third_party/sptk4/*.cc
        phon/third_party/REAPER/core/*.cc
        phon/third_party/REAPER/epoch_tracker/*.cc
        phon/third_party/REAPER/wave/*.cc
        phon/third_party/Snack/*.cc
        phon/third_party/swipe/*.c
        phon/third_party/swipe/*.cpp
        phon/third_party/world/*.cc
    )

    add_library(phon-app STATIC ${APP_SOURCES} ${VENDOR_APP_SOURCES} ${UTILS_SOURCES})
    # The samplers, the scaled residuals and the posterior predictive check are computed without fused multiply-adds, so
    # that a seed gives the same draws on every processor (phon/analysis/sampling.hpp; the same in test/stats_host).
    if(NOT MSVC)
        set_source_files_properties(phon/analysis/sampling.cpp phon/analysis/scaled_residuals.cpp
                                    phon/analysis/posterior_predictive.cpp
                                    PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
    endif()
    set_property(TARGET phon-app PROPERTY POSITION_INDEPENDENT_CODE ON)

    # CLDR rules that spell out numbers (phon/application/number_speller.cpp), embedded in the library. The data file
    # is written by tools/dump_number_rules.cpp.
    set(PHON_NUMBER_RULES "${CMAKE_SOURCE_DIR}/phon/application/data/number_rules.dat")
    set(PHON_NUMBER_RULES_CPP "${CMAKE_BINARY_DIR}/generated/number_rules_data.cpp")
    add_custom_command(OUTPUT "${PHON_NUMBER_RULES_CPP}"
        COMMAND ${CMAKE_COMMAND} "-DINPUT=${PHON_NUMBER_RULES}" "-DOUTPUT=${PHON_NUMBER_RULES_CPP}"
                -DNAME=phon_number_rules_data -P "${CMAKE_SOURCE_DIR}/cmake/EmbedFile.cmake"
        DEPENDS "${PHON_NUMBER_RULES}" "${CMAKE_SOURCE_DIR}/cmake/EmbedFile.cmake"
        COMMENT "Embedding the rules that spell out numbers"
        VERBATIM)
    target_sources(phon-app PRIVATE "${PHON_NUMBER_RULES_CPP}")
    target_link_libraries(phon-app PUBLIC phon_engine)

    if(WITH_GUI)
        # The engine String's QString interop is header-inline and opt-in per TU
        # (PHON_WITH_QT); phon-app owns the definition now that phon-runtime is gone.
        target_link_libraries(phon-app PUBLIC Qt6::Core)
        target_compile_definitions(phon-app PUBLIC PHON_WITH_QT=1)
    endif()

    # ---- whisper.cpp (optional, for transcription) ----

    if(WITH_WHISPER)
        # Vendored at phon/third_party/whisper (whisper.cpp v1.9.6, CPU backend only).
        # Builds four static libs: ggml-base, ggml-cpu, ggml, whisper.
        add_subdirectory(phon/third_party/whisper EXCLUDE_FROM_ALL)

        target_compile_definitions(phon-app PRIVATE PHON_WITH_WHISPER=1)
        target_link_libraries(phon-app PRIVATE whisper)
    else()
        target_compile_definitions(phon-app PRIVATE PHON_WITH_WHISPER=0)
    endif()

    # ---- espeak-ng (optional, text to phones for forced alignment) ----

    if(WITH_ESPEAK)
        # Vendored at phon/third_party/espeak-ng (espeak-ng 1.52.0, phonemization only; see its README.md). Builds a
        # static library and, at build time, the language data (target espeak-ng-data, in ${ESPEAK_NG_DATA_ROOT}).
        add_subdirectory(phon/third_party/espeak-ng EXCLUDE_FROM_ALL)
        target_compile_definitions(phon-app PRIVATE PHON_WITH_ESPEAK=1)
        target_link_libraries(phon-app PRIVATE espeak-ng)
        add_dependencies(phon-app espeak-ng-data)
    else()
        target_compile_definitions(phon-app PRIVATE PHON_WITH_ESPEAK=0)
    endif()

    # ---- Platform link libraries ----

    if(WIN32)
        target_link_libraries(phon-app PRIVATE
            ${SNDFILE_LIBRARIES}
            ole32 comctl32 winmm uuid Rpcrt4 User32 dsound
        )
    elseif(APPLE)
        find_library(LIB_ICONV iconv)
        if(NOT LIB_ICONV)
            message(FATAL_ERROR "iconv not found")
        endif()
        target_link_libraries(phon-app PRIVATE
            ${SNDFILE_LIBRARIES}
            pthread dl ${LIB_ICONV}
            "-framework Foundation" "-framework CoreAudio"
        )
    else()
        target_link_libraries(phon-app PRIVATE
            ${SNDFILE_LIBRARIES}
            pthread dl asound
        )
    endif()

endif(WITH_APPLICATION)


#############################
##  GUI (Qt)               ##
#############################



if(WITH_GUI)
    add_definitions(-DPHON_GUI=1)
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTORCC ON)

    find_package(Qt6 REQUIRED COMPONENTS Widgets Svg PrintSupport Network)

    # QScintilla (Qt wrapper for the Scintilla editor component).
    # Try pkg-config first, then fall back to a manual search.
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(QSCINTILLA QUIET qscintilla2-qt6)
    endif()
    if(NOT QSCINTILLA_FOUND)
        find_library(QSCINTILLA_LIBRARIES NAMES qscintilla2_qt6 qscintilla2-qt6 qscintilla2)
        find_path(QSCINTILLA_INCLUDE_DIRS Qsci/qsciscintilla.h
            PATH_SUFFIXES qt6)
        if(QSCINTILLA_LIBRARIES AND QSCINTILLA_INCLUDE_DIRS)
            set(QSCINTILLA_FOUND TRUE)
        endif()
    endif()
    if(NOT QSCINTILLA_FOUND)
        message(FATAL_ERROR "QScintilla not found. Install libqscintilla2-qt6-dev (Debian/Ubuntu), "
                            "qscintilla2 (Homebrew), or qscintilla (vcpkg).")
    endif()
    if(QSCINTILLA_INCLUDE_DIRS)
        include_directories(${QSCINTILLA_INCLUDE_DIRS})
    endif()

    file(GLOB_RECURSE GUI_SOURCES
        phon/gui/*.cpp
        phon/gui/conc/*.cpp
    )

    add_library(phon-gui STATIC ${GUI_SOURCES})

    set_property(TARGET phon-gui PROPERTY POSITION_INDEPENDENT_CODE ON)

    target_link_libraries(phon-gui PRIVATE phon-app Qt6::Widgets Qt6::Svg Qt6::PrintSupport Qt6::Network ${QSCINTILLA_LIBRARIES})
    target_link_libraries(phon-gui PRIVATE cmark_gfm)

    if(WIN32)
        target_compile_definitions(phon-gui PRIVATE QSCINTILLA_DLL)
    endif()

endif()


####################
##  EXECUTABLE    ##
####################

if (APPLE)
    # Mark the .icns as a resource so CMake copies it into the bundle
    set(MACOS_ICON "${CMAKE_SOURCE_DIR}/icons/phonometrica.icns")
    set_source_files_properties(${MACOS_ICON} PROPERTIES
            MACOSX_PACKAGE_LOCATION "Resources"
    )

    add_executable(${PROJECT_NAME} MACOSX_BUNDLE phon/phonometrica.cpp ${QRC_SOURCES} ${MACOS_ICON})
    set_target_properties(${PROJECT_NAME} PROPERTIES
            MACOSX_BUNDLE_GUI_IDENTIFIER    "org.phonometrica-ling.phonometrica"
            MACOSX_BUNDLE_BUNDLE_NAME       "Phonometrica"
            MACOSX_BUNDLE_BUNDLE_VERSION    "${PHON_VERSION_MAJOR}.${PHON_VERSION_MINOR}.${PHON_VERSION_MICRO}"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PHON_VERSION_MAJOR}.${PHON_VERSION_MINOR}.${PHON_VERSION_MICRO}"
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/Info.plist.in"
            MACOSX_BUNDLE_ICON_FILE "phonometrica.icns"
    )
    # Without the interface (presets "stats" and "asan"), Qt is not needed and may not be installed.
    if(WITH_GUI)
        find_program(MACDEPLOYQT_EXECUTABLE macdeployqt
                HINTS "${Qt6_DIR}/../../../bin"
                REQUIRED)
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND ${MACDEPLOYQT_EXECUTABLE}
                ${CMAKE_BINARY_DIR}/phonometrica.app
                COMMENT "Deploying Qt frameworks into bundle...")
    endif()
elseif (WIN32)
    add_executable(${PROJECT_NAME} WIN32 phon/phonometrica.cpp ${QRC_SOURCES} packaging/windows/windows.rc)
else ()
    add_executable(${PROJECT_NAME} phon/phonometrica.cpp ${QRC_SOURCES})
endif ()
target_link_libraries(${PROJECT_NAME} PRIVATE phon_engine)

if(WITH_APPLICATION)
    target_link_libraries(${PROJECT_NAME} PRIVATE phon-app)
endif()

if(WITH_GUI)
    target_link_libraries(${PROJECT_NAME} PRIVATE phon-gui Qt6::Widgets)

    qt6_add_resources(${PROJECT_NAME} "icons" FILES
        icons/database.svg
        icons/search.svg
        icons/file-text.svg
        icons/square-terminal.svg
        icons/arrow-down-to-dot.svg
        icons/arrow-up-from-dot.svg
        icons/braces.svg
        icons/bug.svg
        icons/redo-dot.svg
        icons/sheet.svg
        icons/book-marked.svg
        icons/file-search-corner.svg
        icons/file-spreadsheet.svg
        icons/file-terminal.svg
        icons/file-volume.svg
        icons/file-bookmarked.svg
        icons/layers.svg
        icons/waves.svg
        icons/eye-off.svg
        icons/play.svg
        icons/pause.svg
        icons/square.svg
        icons/arrow-down.svg
        icons/arrow-left.svg
        icons/arrow-right.svg
        icons/zoom-in.svg
        icons/zoom-out.svg
        icons/minimize.svg
        icons/maximize.svg
        icons/mouse.svg
        icons/crosshair.svg
        icons/play-selection.svg
        icons/pause-selection.svg
        icons/spectrum.svg
        icons/save.svg
        icons/image.svg
        icons/info.svg
        icons/binary.svg
        icons/arrow-left-to-line.svg
        icons/arrow-right-to-line.svg
        icons/arrow-up.svg
        icons/hash.svg
        icons/strikethrough.svg
        icons/code.svg
        icons/list-checks.svg
        icons/clipboard-list.svg
        icons/remove-formatting.svg
        icons/ear.svg
        icons/pitch.svg
        icons/waveform.svg
        icons/annotation.svg
        icons/select-window.svg
        icons/clipboard-copy.svg
        icons/eraser.svg
        icons/anchor.svg
        icons/link.svg
        icons/phonometrica.svg
        icons/phonometrica-16.png
        icons/phonometrica-24.png
        icons/phonometrica-32.png
        icons/circle-help.svg
        icons/circle-minus.svg
        icons/circle-plus.svg
        icons/display.svg
        icons/unlink.svg
        icons/tag.svg
        icons/trash-2.svg
        icons/pencil-line.svg
        icons/set-complement.svg
        icons/set-intersection.svg
        icons/set-union.svg
        icons/circle-x.svg
        icons/scan-eye.svg
        icons/ruler.svg
        icons/statistics.svg
        icons/tex.svg
        icons/check.svg
        icons/text-cursor.svg
        icons/zero-crossing.svg
        icons/merge-tables.svg
        icons/import-columns.svg
        icons/filter-x.svg
        icons/filter.svg
        icons/scissors.svg
        icons/sigma.svg
        icons/grid-2x2-x.svg
        icons/list-x.svg
        icons/concordance.svg
        icons/notebook-pen.svg
        icons/bold.svg
        icons/underline.svg
        icons/italic.svg
        icons/list-ordered.svg
        icons/list.svg
        icons/vowel-space.svg
        icons/settings.svg
        icons/refresh-cw.svg
        icons/voice.svg
        icons/chevrons-up-down.svg
        icons/chevrons-down-up.svg
        icons/grip-vertical.svg
        icons/ellipsis-vertical.svg
        icons/repeat.svg
        icons/mic.svg
        icons/brackets.svg
        icons/panel-left.svg
        icons/panel-bottom.svg
        icons/panel-right.svg
        icons/keyboard.svg
        icons/folder.svg
        icons/folder-open.svg
        icons/chevron-right.svg
        icons/chevron-down.svg
        icons/x.svg
        icons/plus.svg
        icons/mouse-pointer.svg
        icons/palette.svg
        icons/sliders-horizontal.svg
        icons/ellipsis.svg
        icons/play-filled.svg
        icons/stop-filled.svg
        icons/zoom-selection.svg
        icons/zoom-all.svg
        icons/external-link.svg
        icons/pause-filled.svg
    )

    # Fonts bundled with the interface theme (Inter, JetBrains Mono, Noto Sans; SIL Open Font License).
    # They are registered at startup by Theme::initialize(); the theme falls back to platform fonts when none are
    # bundled.
    file(GLOB PHON_FONT_FILES RELATIVE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/fonts/*.ttf ${CMAKE_SOURCE_DIR}/fonts/*.otf)
    if(PHON_FONT_FILES)
        qt6_add_resources(${PROJECT_NAME} "fonts" FILES ${PHON_FONT_FILES})
    endif()

    # Licence texts written next to models downloaded by ModelDownloadDialog (the forced-alignment model, Apache 2.0;
    # Whisper models, MIT; the part-of-speech tagger, CC BY-SA 4.0), as :/licenses/<file>.
    if(WITH_WHISPER)
        qt6_add_resources(${PROJECT_NAME} "licenses" PREFIX "/licenses" BASE "packaging/licenses"
            FILES packaging/licenses/Apache-2.0.txt packaging/licenses/MIT-Whisper.txt
                  packaging/licenses/CC-BY-SA-4.0.txt)
    endif()

    qt6_add_resources(${PROJECT_NAME} "std" FILES
        std/signal.phon
        std/initialize.phon
        std/speech_analysis.phon
        std/read_settings.phon
        std/transphon.phon
    )

    ###################################
    ##  BUNDLED DOCUMENTATION        ##
    ###################################

    # If PHON_BUILD_DOCS is ON and sphinx-build is available, the Sphinx html
    # builder is run at build time. The output is shipped on disk next to (or
    # inside, on macOS) the executable and opened in the user's default browser
    # by HelpBrowser::showPage(). No more rcc, no more QTextBrowser CSS-2.1
    # ceiling — the user gets the full Sphinx theme with working search and
    # sidebar navigation.

    if(PHON_BUILD_DOCS)
        # --- Locate Sphinx, robustly ---------------------------------------
        # IDEs such as CLion do not inherit the login shell PATH, and a
        # `pip install --user` sphinx-build lives in a per-user bin directory
        # that is rarely exported. Search those directories explicitly, then
        # fall back to running Sphinx as a Python module, so any importable
        # Sphinx is used regardless of PATH.
        find_program(SPHINX_BUILD sphinx-build
            PATHS
                "$ENV{HOME}/Library/Python/3.14/bin"
                "$ENV{HOME}/Library/Python/3.13/bin"
                "$ENV{HOME}/Library/Python/3.12/bin"
                "$ENV{HOME}/Library/Python/3.11/bin"
                "$ENV{HOME}/Library/Python/3.10/bin"
                "$ENV{HOME}/Library/Python/3.9/bin"
                "$ENV{HOME}/.local/bin"
        )

        set(SPHINX_COMMAND "")
        set(SPHINX_DESC "")
        if(SPHINX_BUILD)
            set(SPHINX_COMMAND "${SPHINX_BUILD}")
            set(SPHINX_DESC    "${SPHINX_BUILD}")
        else()
            find_package(Python3 COMPONENTS Interpreter QUIET)
            if(Python3_Interpreter_FOUND)
                execute_process(
                    COMMAND "${Python3_EXECUTABLE}" -c "import sphinx"
                    RESULT_VARIABLE PHON_SPHINX_IMPORT_RESULT
                    OUTPUT_QUIET ERROR_QUIET)
                if(PHON_SPHINX_IMPORT_RESULT EQUAL 0)
                    set(SPHINX_COMMAND "${Python3_EXECUTABLE}" -m sphinx)
                    set(SPHINX_DESC    "${Python3_EXECUTABLE} -m sphinx")
                endif()
            endif()
        endif()

        # Hard failure: never let a build (and therefore a release bundle) be
        # produced without documentation while PHON_BUILD_DOCS is ON. Building
        # without docs must be a deliberate, visible choice.
        if(NOT SPHINX_COMMAND)
            message(FATAL_ERROR
                "PHON_BUILD_DOCS is ON but Sphinx was not found, so the help "
                "would be missing from the application. Fix one of the following "
                "and reconfigure:\n"
                "  * install Sphinx and the Furo theme (pip install -r docs/requirements.txt), with sphinx-build on "
                "PATH or in ~/.local/bin or ~/Library/Python/<ver>/bin;\n"
                "  * point CMake at it with -DSPHINX_BUILD=/full/path/to/sphinx-build "
                "(in CLion: Settings > Build, Execution, Deployment > CMake, "
                "'CMake options');\n"
                "  * or set -DPHON_BUILD_DOCS=OFF to build without documentation "
                "on purpose.")
        endif()

        set(DOC_HTML_DIR "${CMAKE_BINARY_DIR}/docs_html")
        # Sphinx's own cache, kept out of the HTML so that it is not shipped.
        set(DOC_CACHE_DIR "${CMAKE_BINARY_DIR}/docs_doctrees")
        set(DOC_STAMP    "${DOC_HTML_DIR}/.stamp")

        file(GLOB_RECURSE DOC_SOURCES CONFIGURE_DEPENDS
            "${CMAKE_SOURCE_DIR}/docs/*.rst"
            "${CMAKE_SOURCE_DIR}/docs/plots/*.phon"
            "${CMAKE_SOURCE_DIR}/docs/conf.py"
            "${CMAKE_SOURCE_DIR}/docs/phon_lexer/phon/lexer.py"
            "${CMAKE_SOURCE_DIR}/docs/_ext/*.py"
            "${CMAKE_SOURCE_DIR}/docs/_static/*"
            "${CMAKE_SOURCE_DIR}/docs/_templates/*"
            "${CMAKE_SOURCE_DIR}/docs/img/*"
        )

        # Run Sphinx with the standard html builder so the default theme,
        # JS search index and sidebar TOC all work in a real browser.
        add_custom_command(
            OUTPUT  "${DOC_STAMP}"
            # Start from an empty folder: pages removed from the manual would be shipped.
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${DOC_HTML_DIR}"
            COMMAND ${SPHINX_COMMAND} -q -b html -d "${DOC_CACHE_DIR}"
                    "${CMAKE_SOURCE_DIR}/docs" "${DOC_HTML_DIR}"
            COMMAND ${CMAKE_COMMAND} -E touch "${DOC_STAMP}"
            DEPENDS ${DOC_SOURCES}
            COMMENT "Building documentation with Sphinx..."
            VERBATIM
        )

        add_custom_target(phon-docs ALL DEPENDS "${DOC_STAMP}")
        add_dependencies(${PROJECT_NAME} phon-docs)

        # Place the docs where HelpBrowser::resolveDocsRoot() will find them
        # when run from the build tree, and where the macOS bundle / Inno Setup
        # deploy workflow can pick them up.
        if(APPLE)
            # Inside the .app bundle: Contents/Resources/docs/
            set(DOC_DEPLOY_DIR "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/Resources/docs")
            set(DOC_DEPLOY_COMMENT "Copying documentation into .app bundle...")
        else()
            # Linux build dir / Windows build dir: <binary>/docs/
            set(DOC_DEPLOY_DIR "$<TARGET_FILE_DIR:${PROJECT_NAME}>/docs")
            set(DOC_DEPLOY_COMMENT "Copying documentation alongside the binary...")
        endif()

        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${DOC_HTML_DIR}" "${DOC_DEPLOY_DIR}"
            # Fail the build if the docs did not actually land where the app
            # looks for them, so a bundle can never be shipped without help.
            COMMAND ${CMAKE_COMMAND}
                    "-DDOCS_INDEX=${DOC_DEPLOY_DIR}/index.html"
                    -P "${CMAKE_SOURCE_DIR}/cmake/verify_docs.cmake"
            COMMENT "${DOC_DEPLOY_COMMENT}"
            VERBATIM
        )

        # Linux install: ship docs to <prefix>/share/phonometrica/docs/
        # so HelpBrowser finds them via ../share/phonometrica/docs.
        if(UNIX AND NOT APPLE)
            include(GNUInstallDirs)
            install(DIRECTORY "${DOC_HTML_DIR}/"
                    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/phonometrica/docs"
                    PATTERN ".stamp" EXCLUDE
                    PATTERN ".buildinfo" EXCLUDE)
        endif()

        message(STATUS "Documentation will be built and bundled (using ${SPHINX_DESC})")
    endif()

    # ---------------------------------------------------------------------------------
    # Silero VAD model for speech/pause detection (Transcribe dialog, pause detection,
    # find_silences() and transcribe() in scripts). Deployed like the docs: next to the
    # binary in the build tree, into Contents/Resources on macOS, and <prefix>/share on
    # Linux. The Windows installer does not use the build tree: packaging/windows/setup.iss
    # takes the model from the source directory. SpeechDetector::default_vad_model() (speech_tools.cpp)
    # searches the same places. Keep PHON_VAD_MODEL_FILE in sync with VAD_MODEL_FILE in
    # speech_tools.cpp and pause_detection_widget.cpp.
    # ---------------------------------------------------------------------------------
    if(WITH_WHISPER)
        set(PHON_VAD_MODEL_FILE "ggml-silero-v6.2.0.bin")
        set(PHON_VAD_MODEL_SRC "${CMAKE_SOURCE_DIR}/phon/third_party/whisper/models/${PHON_VAD_MODEL_FILE}")

        if(APPLE)
            set(VAD_DEPLOY_DIR "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/Resources/models")
        else()
            set(VAD_DEPLOY_DIR "$<TARGET_FILE_DIR:${PROJECT_NAME}>/models")
        endif()

        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${VAD_DEPLOY_DIR}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PHON_VAD_MODEL_SRC}" "${VAD_DEPLOY_DIR}/"
            COMMENT "Copying VAD model alongside the binary..."
            VERBATIM
        )

        if(UNIX AND NOT APPLE)
            include(GNUInstallDirs)
            install(FILES "${PHON_VAD_MODEL_SRC}"
                    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/phonometrica/models")
        endif()
    endif()

    # ---------------------------------------------------------------------------------
    # espeak-ng language data for forced alignment (text to phones), built by the
    # espeak-ng-data target. Deployed like the VAD model: <binary dir>/espeak-ng-data
    # (build tree, Windows), Contents/Resources/espeak-ng-data on macOS, and
    # <prefix>/share/phonometrica/espeak-ng-data on Linux. ForcedAligner searches the
    # same places (espeak_data_directory() in phon/application/forced_aligner.cpp).
    # ---------------------------------------------------------------------------------
    if(WITH_ESPEAK)
        if(APPLE)
            set(ESPEAK_DEPLOY_DIR "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/Resources/espeak-ng-data")
        else()
            set(ESPEAK_DEPLOY_DIR "$<TARGET_FILE_DIR:${PROJECT_NAME}>/espeak-ng-data")
        endif()

        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${ESPEAK_NG_DATA_ROOT}/espeak-ng-data" "${ESPEAK_DEPLOY_DIR}"
            COMMENT "Copying espeak-ng data alongside the binary..."
            VERBATIM
        )

        if(UNIX AND NOT APPLE)
            include(GNUInstallDirs)
            install(DIRECTORY "${ESPEAK_NG_DATA_ROOT}/espeak-ng-data"
                    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/phonometrica")
        endif()
    endif()

endif()

if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE shlwapi)
else()
    target_link_libraries(${PROJECT_NAME} PRIVATE m)
endif()



####################
##  INSTALL       ##
####################

if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)

    install(TARGETS ${PROJECT_NAME}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

    install(FILES ${CMAKE_SOURCE_DIR}/packaging/linux/phonometrica.desktop
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)

    install(FILES ${CMAKE_SOURCE_DIR}/packaging/linux/org.phonometrica.Phonometrica.metainfo.xml
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/metainfo)

    install(FILES ${CMAKE_SOURCE_DIR}/icons/phonometrica.svg
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps
            RENAME org.phonometrica.Phonometrica.svg)
endif()



####################
##  UNIT TESTS    ##
####################

# The C++ unit suite is the engine's, defined in phon/engine/CMakeLists.txt and built with
# `cmake --build <build-dir> --target phon_unit_tests` (sources in phon/engine/test/unit). The
# script-level suite is test/engine (`phonometrica -r test/engine/run_all.phon`). The old
# BUILD_UNIT_TEST option was dropped: it globbed a unit_test/ directory that never existed here.

####################
##  CALIBRATION   ##
####################

# Headless tool that runs the real Phase-1 formant selector against a manifest of gold-measured tokens
# (see tools/calibrate_formants.cpp). Requires the application layer; no GUI.
if(BUILD_CALIBRATION)
    if(NOT WITH_APPLICATION)
        message(FATAL_ERROR "BUILD_CALIBRATION requires WITH_APPLICATION=ON")
    endif()
    add_executable(calibrate_formants tools/calibrate_formants.cpp)
    target_link_libraries(calibrate_formants PRIVATE phon-app phon_engine)
endif()

# Everything from here to the end of the file is a test program or a test (PHON_BUILD_TESTS).
if(PHON_BUILD_TESTS)

####################
##  VERSION TEST  ##
####################

# Version parsing and comparison used by the update check (header-only phon/utils/version.hpp).
add_executable(test_version EXCLUDE_FROM_ALL tools/test_version.cpp)
set_target_properties(test_version PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME version COMMAND test_version)

# Some test programs are excluded from a plain build to keep it fast: this one, and the engine's (phon_unit_tests,
# phon_repl, in phon/engine EXCLUDE_FROM_ALL). ctest does not build anything, so it would run whatever copy of them
# is there, however old. This first test brings them up to date; the tests that run them require it (fixture
# phon_test_binaries; see also phon/engine/CMakeLists.txt).
add_test(NAME build_test_binaries
         COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --config $<CONFIG>
                 --target test_version phon_unit_tests phon_repl test_family_numerics test_sampling
                         test_prior_density test_psis test_component_covariances)
set_tests_properties(build_test_binaries PROPERTIES FIXTURES_SETUP phon_test_binaries)
set_tests_properties(version PROPERTIES FIXTURES_REQUIRED phon_test_binaries)

# Timing guard of the Gaussian linear model (audit A2-F14): a fit with n = 20000 and p = 401 took 113 s when the
# covariance was recomputed once per coefficient, and takes about a second now (see
# test/statistics/frequentist/test_lm_timing.phon, which also checks the estimates against R). Phon scripts have no
# clock, so the limit is ctest's.
if(TARGET phon_stats)
    add_test(NAME stats_lm_timing
             COMMAND phon_stats -I ${CMAKE_CURRENT_SOURCE_DIR}/test/statistics/lib
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/statistics/frequentist/timing_guard_lm.phon)
    set_tests_properties(stats_lm_timing PROPERTIES TIMEOUT 20)

    # Timing guard of Gaussian mixed models with many random effects (audit A3a-F8): a random intercept for 4,000
    # words (20,000 observations), fitted under ML and REML, took minutes when a dense matrix of the size of the
    # random effects was factorised at every evaluation of the objective, and takes about a second now (see
    # test/statistics/frequentist/test_mixed_timing.phon, which also checks the estimates against lme4).
    add_test(NAME stats_mixed_timing
             COMMAND phon_stats -I ${CMAKE_CURRENT_SOURCE_DIR}/test/statistics/lib
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/statistics/frequentist/timing_guard_mixed.phon)
    set_tests_properties(stats_mixed_timing PROPERTIES TIMEOUT 30)

    # Calibration of the tests of the scaled residuals under correct mixed models with large groups (audit A8-F1,
    # F13): the uniformity and outlier tests must reject fewer than 10 % of 300 Gaussian and 150 Poisson data sets
    # (the earlier p-values rejected 56 % and 33 %), with the random effects kept and redrawn; with the random effects
    # kept, the dispersion test must detect 90 % of 40 overdispersed ones. About 20 s in a Release build.
    add_test(NAME stats_scaled_residuals_calibration
             COMMAND phon_stats -I ${CMAKE_CURRENT_SOURCE_DIR}/test/statistics/lib
                     ${CMAKE_CURRENT_SOURCE_DIR}/test/statistics/frequentist/calibration_scaled_residuals.phon)
    set_tests_properties(stats_scaled_residuals_calibration PROPERTIES TIMEOUT 120)

    # Random streams and samplers of the scaled residuals (audit A8-F10; tools/test_sampling.cpp): fixed draws, so
    # that a change of algorithm or of platform behaviour is seen, and moments.
    add_test(NAME sampling_streams COMMAND test_sampling)
    set_tests_properties(sampling_streams PROPERTIES FIXTURES_REQUIRED phon_test_binaries)

    # Pointwise functions of the statistical families against high-precision references (audit A1-F3, A1-F7, A1-F8;
    # tools/test_family_numerics.cpp).
    add_test(NAME family_numerics
             COMMAND test_family_numerics ${CMAKE_CURRENT_SOURCE_DIR}/test/data/family_numerics)
    set_tests_properties(family_numerics PROPERTIES FIXTURES_REQUIRED phon_test_binaries)

    # The density of the fixed-effect prior of Bayesian fits (fix batch 16, audit A5a-F1; tools/test_prior_density.cpp):
    # det C = 1, the closed form against the multivariate normal, the integral of the prior.
    add_test(NAME prior_density COMMAND test_prior_density)
    set_tests_properties(prior_density PROPERTIES FIXTURES_REQUIRED phon_test_binaries)

    # PSIS-LOO, Pareto k and the pointwise p_WAIC against the R package loo on the same matrices (fix batch 22, audit
    # A6-F2; tools/test_psis.cpp).
    add_test(NAME psis COMMAND test_psis ${CMAKE_CURRENT_SOURCE_DIR}/test/data/psis)
    set_tests_properties(psis PROPERTIES FIXTURES_REQUIRED phon_test_binaries)

    # The covariances kept in the posterior of Bayesian GAMs: all but those between two levels of one grouping factor
    # (fix batch 23b; tools/test_component_covariances.cpp).
    add_test(NAME component_covariances COMMAND test_component_covariances)
    set_tests_properties(component_covariances PROPERTIES FIXTURES_REQUIRED phon_test_binaries)
endif()

####################
##  QUERY TEST    ##
####################

# Headless acceptance test for the query pipeline (see tools/test_query.cpp). It drives real
# Query/FormantQuery objects over throwaway TextGrids, so it needs the application layer but no GUI.
if(WITH_APPLICATION)
    add_executable(test_query tools/test_query.cpp)
    target_link_libraries(test_query PRIVATE phon-app phon_engine)
    add_test(NAME query COMMAND test_query ${CMAKE_CURRENT_SOURCE_DIR}/test/data)

    # Smoothing-parameter search of GAMs (see tools/test_smoothing_search.cpp): the analytic derivatives of every
    # criterion against finite differences, and the Newton search against the derivative-free search it replaced
    # (no higher criterion), on simulated data with spline, tensor product and random smooths, and on the stress data of
    # test/data/smoothing_search. About 40 s.
    add_executable(test_smoothing_search tools/test_smoothing_search.cpp)
    target_link_libraries(test_smoothing_search PRIVATE phon-app phon_engine)
    add_test(NAME smoothing_search COMMAND test_smoothing_search ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
    set_tests_properties(smoothing_search PROPERTIES TIMEOUT 300)

    # Export to R and Stan of a reloaded analysis (see tools/test_stan_export.cpp): the same files as before the save, and
    # a refit asked for when the penalties of a Bayesian GAM were not saved.
    add_executable(test_stan_export tools/test_stan_export.cpp)
    target_link_libraries(test_stan_export PRIVATE phon-app phon_engine)
    add_test(NAME stan_export COMMAND test_stan_export ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
    set_tests_properties(stan_export PROPERTIES TIMEOUT 300)

    # Headless test of the import of CSV columns into a concordance (see tools/test_column_import.cpp).
    add_executable(test_column_import tools/test_column_import.cpp)
    target_link_libraries(test_column_import PRIVATE phon-app phon_engine)
    add_test(NAME column_import COMMAND test_column_import)

    # Headless test of the rows of a long concordance: removal and undo, merge, files (see tools/test_concordance_rows.cpp).
    add_executable(test_concordance_rows tools/test_concordance_rows.cpp)
    target_link_libraries(test_concordance_rows PRIVATE phon-app phon_engine)
    add_test(NAME concordance_rows COMMAND test_concordance_rows)

    # Headless test of the ELAN reader and writer (see tools/test_elan.cpp).
    add_executable(test_elan tools/test_elan.cpp)
    target_link_libraries(test_elan PRIVATE phon-app phon_engine)
    add_test(NAME elan COMMAND test_elan)

    # Kaldi log mel filterbank of the speaker model against torchaudio (see tools/test_fbank.cpp). Pass the folder
    # of tools/speaker_reference.py as a second argument to check more sounds.
    add_executable(test_fbank tools/test_fbank.cpp)
    target_link_libraries(test_fbank PRIVATE phon-app phon_engine)
    add_test(NAME fbank COMMAND test_fbank ${CMAKE_CURRENT_SOURCE_DIR}/test/data)

    # Speaker separation without a model: windows, clustering of synthetic embeddings, speaker turns (see
    # tools/test_speaker_clustering.cpp).
    add_executable(test_speaker_clustering tools/test_speaker_clustering.cpp)
    target_link_libraries(test_speaker_clustering PRIVATE phon-app phon_engine)
    add_test(NAME speaker_clustering COMMAND test_speaker_clustering)
    # Speaker turns from the embeddings of tools/diarize_spike.py, to compare with the Python reference (see
    # tools/diarize_turns.cpp).
    add_executable(diarize_turns EXCLUDE_FROM_ALL tools/diarize_turns.cpp)
    target_link_libraries(diarize_turns PRIVATE phon-app phon_engine)

    # Interpreter of the CLDR rules that spell out numbers, against ICU's output (see tools/test_number_speller.cpp).
    add_executable(test_number_speller tools/test_number_speller.cpp)
    target_link_libraries(test_number_speller PRIVATE phon-app phon_engine)
    add_test(NAME number_speller COMMAND test_number_speller ${CMAKE_CURRENT_SOURCE_DIR}/test/data/number_spellout_reference.tsv)

    # Filter that stops whisper from writing symbols, on a small byte-level vocabulary (see
    # tools/test_symbol_filter.cpp).
    add_executable(test_symbol_filter tools/test_symbol_filter.cpp)
    target_link_libraries(test_symbol_filter PRIVATE phon-app phon_engine)
    add_test(NAME symbol_filter COMMAND test_symbol_filter)

    # Headless test of the grouping of whisper's tokens into words (see tools/test_transcriber_words.cpp).
    add_executable(test_transcriber_words tools/test_transcriber_words.cpp)
    target_link_libraries(test_transcriber_words PRIVATE phon-app phon_engine)
    add_test(NAME transcriber_words COMMAND test_transcriber_words)

    # Headless test of atomic saves: documents, exports and settings are written to a temporary file and renamed over
    # the original, and every failure is reported (see tools/test_atomic_save.cpp).
    add_executable(test_atomic_save tools/test_atomic_save.cpp)
    target_link_libraries(test_atomic_save PRIVATE phon-app phon_engine)
    add_test(NAME atomic_save COMMAND test_atomic_save)

    # Test of the reader and writer of XLSX files, with files saved by several programs in test/data/xlsx (see
    # tools/test_xlsx.cpp).
    add_executable(test_xlsx tools/test_xlsx.cpp)
    target_link_libraries(test_xlsx PRIVATE phon-app phon_engine)
    add_test(NAME xlsx COMMAND test_xlsx ${CMAKE_CURRENT_SOURCE_DIR}/test/data)

    # Test of the XLSX and CSV files of datasets, alone and in a project (see tools/test_dataset_files.cpp).
    add_executable(test_dataset_files tools/test_dataset_files.cpp)
    target_link_libraries(test_dataset_files PRIVATE phon-app phon_engine)
    add_test(NAME dataset_files COMMAND test_dataset_files ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
    set_tests_properties(dataset_files PROPERTIES ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config")

    # Headless test of Praat TextGrid reading (long and short text formats, encodings, errors) and writing (exact
    # round trip of times, Praat's long format), with files saved by Praat in test/data/textgrid
    # (see tools/test_textgrid.cpp).
    add_executable(test_textgrid tools/test_textgrid.cpp)
    target_link_libraries(test_textgrid PRIVATE phon-app phon_engine)
    add_test(NAME textgrid COMMAND test_textgrid ${CMAKE_CURRENT_SOURCE_DIR}/test/data)

    # Plugin authoring: creation, checks, the ZIP archive and its installation, source folders (see
    # tools/test_plugin_builder.cpp).
    add_executable(test_plugin_builder tools/test_plugin_builder.cpp)
    target_link_libraries(test_plugin_builder PRIVATE phon-app phon_engine)
    add_test(NAME plugin_builder COMMAND test_plugin_builder)

    # The Markdown layer: parsing, canonical writing, escaping (see tools/test_markdown.cpp).
    add_executable(test_markdown tools/test_markdown.cpp)
    target_link_libraries(test_markdown PRIVATE phon_engine cmark_gfm)
    add_test(NAME markdown COMMAND test_markdown)

    # Where metadata is stored: notes' front matter, native annotations' own files, the project file for the others
    # (see tools/test_file_metadata.cpp).
    add_executable(test_file_metadata tools/test_file_metadata.cpp)
    target_link_libraries(test_file_metadata PRIVATE phon-app phon_engine)
    add_test(NAME file_metadata COMMAND test_file_metadata)

    # Headless test of the relinking of missing files (see tools/test_relink.cpp).
    add_executable(test_relink tools/test_relink.cpp)
    target_link_libraries(test_relink PRIVATE phon-app phon_engine)
    add_test(NAME relink COMMAND test_relink)

    # The analysis functions in a script run from the command line (text mode), where the settings they take their
    # defaults from used to be missing (see test/sound/test_script_mode.phon). HOME is a folder without
    # options, so that the defaults are used and the user's profile is not touched.
    if(WITH_GUI)
        add_test(NAME script_mode COMMAND ${PROJECT_NAME} -r test/sound/test_script_mode.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/script_mode_home)
        # On macOS, the settings of versions before 1.0 are in the preferences of the user, which HOME does not move: say
        # that they were already imported, or the tests run with the user's own options.
        if(APPLE)
            file(WRITE "${CMAKE_BINARY_DIR}/script_mode_home/Library/Application Support/Phonometrica/settings.phon"
                 "{\"dialogs\": {\"old_settings_imported\": true}}\n")
        endif()
        set_tests_properties(script_mode PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "script mode: all tests passed")
    endif()

    # The arguments of a script run from the command line and exit() (see test/sound/test_script_arguments.phon): the
    # script ends with the code it gives to exit(), which a try block does not catch.
    if(WITH_GUI)
        add_test(NAME script_arguments COMMAND ${PROJECT_NAME} -r test/sound/test_script_arguments.phon alpha "two words" 0
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        add_test(NAME script_exit_code
                 COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:${PROJECT_NAME}> -DSCRIPT=test/sound/test_script_arguments.phon
                         -DEXPECTED=3 -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_exit_code.cmake
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(script_arguments script_exit_code PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config")
        set_tests_properties(script_arguments PROPERTIES FAIL_REGULAR_EXPRESSION "exit\\(\\) was caught;went on after exit")
    endif()

    # merge_layers() on interval and instant layers (see test/sound/test_merge_layers.phon).
    if(WITH_GUI)
        add_test(NAME merge_layers COMMAND ${PROJECT_NAME} -r test/sound/test_merge_layers.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(merge_layers PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "merge layers: all tests passed")
    endif()

    # compare_layers() on one and on several annotations (see test/sound/test_compare_layers.phon).
    if(WITH_GUI)
        add_test(NAME compare_layers COMMAND ${PROJECT_NAME} -r test/sound/test_compare_layers.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(compare_layers PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "compare layers: all tests passed")
    endif()

    # Queries in scripts: Query(), create_query(), run(), save() (see test/sound/test_queries.phon).
    if(WITH_GUI)
        add_test(NAME queries COMMAND ${PROJECT_NAME} -r test/sound/test_queries.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(queries PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "queries: all tests passed")
    endif()

    # Events and matches as objects, add_columns() with a function (see test/sound/test_events.phon).
    if(WITH_GUI)
        add_test(NAME events COMMAND ${PROJECT_NAME} -r test/sound/test_events.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(events PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "events: all tests passed")
    endif()

    # Rows kept and columns added in the long layout of a concordance (see test/sound/test_long_concordances.phon).
    if(WITH_GUI)
        add_test(NAME long_concordances COMMAND ${PROJECT_NAME} -r test/sound/test_long_concordances.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(long_concordances PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "long concordances: all tests passed")
    endif()

    # Table operations of the dataset view (see test/sound/test_tables.phon).
    if(WITH_GUI)
        add_test(NAME tables COMMAND ${PROJECT_NAME} -r test/sound/test_tables.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(tables PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "tables: all tests passed")
    endif()

    # Anchor and event editing in scripts (see test/sound/test_anchors.phon).
    if(WITH_GUI)
        add_test(NAME anchors COMMAND ${PROJECT_NAME} -r test/sound/test_anchors.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(anchors PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "anchors: all tests passed")
    endif()

    # fit() options: prior, max_iter, reference levels of Bayesian fits (see test/sound/test_fit_options.phon).
    if(WITH_GUI)
        add_test(NAME fit_options COMMAND ${PROJECT_NAME} -r test/sound/test_fit_options.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(fit_options PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "fit options: all tests passed")
    endif()

    # emmeans, emtrends, compare and dharma return their results (see test/sound/test_results.phon).
    if(WITH_GUI)
        add_test(NAME results COMMAND ${PROJECT_NAME} -r test/sound/test_results.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(results PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "results: all tests passed")
    endif()

    # find_silences() and transcribe() without models (see test/sound/test_speech.phon).
    if(WITH_GUI)
        add_test(NAME speech COMMAND ${PROJECT_NAME} -r test/sound/test_speech.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(speech PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "speech: all tests passed")
    endif()

    # transform(): columns computed from a formula over several columns (see test/sound/test_transform.phon).
    if(WITH_GUI)
        add_test(NAME transform COMMAND ${PROJECT_NAME} -r test/sound/test_transform.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(transform PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "transform: all tests passed")
    endif()

    # Signal processing functions of scripts: fft(), get_lpc_coefficients(), write_sound()... (see
    # test/sound/test_signal.phon).
    if(WITH_GUI)
        add_test(NAME signal COMMAND ${PROJECT_NAME} -r test/sound/test_signal.phon
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(signal PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "signal: all tests passed")
    endif()

    # The columns of the text tables of summarize(), emmeans(), joint_tests() and vif() with IPA and long labels (see
    # test/sound/test_text_tables.phon, which runs the program given to it and reads the text that it prints).
    if(WITH_GUI)
        add_test(NAME text_tables COMMAND ${PROJECT_NAME} -r test/sound/test_text_tables.phon $<TARGET_FILE:${PROJECT_NAME}>
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(text_tables PROPERTIES
                             ENVIRONMENT "HOME=${CMAKE_BINARY_DIR}/script_mode_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/script_mode_home/.config"
                             PASS_REGULAR_EXPRESSION "text tables: all tests passed")
    endif()

    # Headless test of projects saved by versions older than 0.9 (see tools/test_legacy_project.cpp).
    add_executable(test_legacy_project tools/test_legacy_project.cpp)
    target_link_libraries(test_legacy_project PRIVATE phon-app phon_engine)
    add_test(NAME legacy_project COMMAND test_legacy_project)

    # Headless test of formulas over several columns (see tools/test_formula_engine.cpp).
    add_executable(test_formula_engine tools/test_formula_engine.cpp)
    target_link_libraries(test_formula_engine PRIVATE phon-app phon_engine)
    add_test(NAME formula_engine COMMAND test_formula_engine)

    # Headless test of the time stretcher used for slower playback (see tools/test_time_stretch.cpp).
    add_executable(test_time_stretch tools/test_time_stretch.cpp)
    target_link_libraries(test_time_stretch PRIVATE phon-app phon_engine)
    add_test(NAME time_stretch COMMAND test_time_stretch)

    # Headless test of the spectral level and H1-H2 measurements, kernel, Sound methods and script functions (see
    # tools/test_harmonics.cpp and test/sound/test_spectral_measures.phon).
    add_executable(test_harmonics tools/test_harmonics.cpp)
    target_link_libraries(test_harmonics PRIVATE phon-app phon_engine)
    target_compile_definitions(test_harmonics PRIVATE PHON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME harmonics COMMAND test_harmonics)

    # Headless test of the glottal pulses that the waveform overlay, figures and the voice report share (see
    # tools/test_glottal_pulses.cpp).
    add_executable(test_glottal_pulses tools/test_glottal_pulses.cpp)
    target_link_libraries(test_glottal_pulses PRIVATE phon-app phon_engine)
    target_compile_definitions(test_glottal_pulses PRIVATE PHON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME glottal_pulses COMMAND test_glottal_pulses)

    # Headless test of sound processing: FIR filter design and streaming convolution, process_sound (mono, channel
    # extraction, resampling, filtering, clipping, cancellation) and the script functions (see
    # tools/test_sound_processing.cpp and test/sound/test_sound_processing.phon).
    add_executable(test_sound_processing tools/test_sound_processing.cpp)
    target_link_libraries(test_sound_processing PRIVATE phon-app phon_engine)
    target_compile_definitions(test_sound_processing PRIVATE PHON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME sound_processing COMMAND test_sound_processing)

    # Headless test of the core of forced alignment with synthetic posteriors (see tools/test_alignment.cpp).
    # The core has no Qt or ggml dependency, so its sources are compiled in directly.
    add_executable(test_alignment tools/test_alignment.cpp phon/application/alignment.cpp
                   phon/application/pronunciation.cpp)
    target_include_directories(test_alignment PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(test_alignment PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME alignment COMMAND test_alignment)

    # Model downloads (ModelDownloadDialog) against an HTTP server running in the test itself (see
    # tools/test_model_download.cpp).
    if(WITH_GUI)
        add_executable(test_model_download tools/test_model_download.cpp)
        target_link_libraries(test_model_download PRIVATE phon-gui Qt6::Widgets Qt6::Network)
        add_test(NAME model_download COMMAND test_model_download)
        set_tests_properties(model_download PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Annotation views: keyboard navigation between the events of a layer, undo of layer removal and clearing (see
    # tools/test_annotation_view.cpp).
    if(WITH_GUI)
        add_executable(test_annotation_view tools/test_annotation_view.cpp)
        target_link_libraries(test_annotation_view PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME annotation_view COMMAND test_annotation_view)
        set_tests_properties(annotation_view PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # The transform dialog over one and several columns (see tools/test_transform_dialog.cpp).
    if(WITH_GUI)
        add_executable(test_transform_dialog tools/test_transform_dialog.cpp)
        target_link_libraries(test_transform_dialog PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME transform_dialog COMMAND test_transform_dialog)
        set_tests_properties(transform_dialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # The command "Transform..." of the list of variables of an analysis, and the tests of the terms in the text summary
    # (see tools/test_analysis_transform.cpp).
    if(WITH_GUI)
        add_executable(test_analysis_transform tools/test_analysis_transform.cpp)
        target_link_libraries(test_analysis_transform PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME analysis_transform COMMAND test_analysis_transform ${CMAKE_CURRENT_SOURCE_DIR}/std ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(analysis_transform PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # Research notes in Markdown through the note editor (see tools/test_note_markdown.cpp).
    if(WITH_GUI)
        add_executable(test_note_markdown tools/test_note_markdown.cpp)
        target_link_libraries(test_note_markdown PRIVATE phon-gui phon-app phon_engine cmark_gfm Qt6::Widgets)
        add_test(NAME note_markdown COMMAND test_note_markdown)
        set_tests_properties(note_markdown PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # plot() in scripts draws the plots of the analysis view's tabs, and Copy as script gives a script that draws them
    # again (see tools/test_plot_script.cpp).
    if(WITH_GUI)
        add_executable(test_plot_script tools/test_plot_script.cpp)
        target_link_libraries(test_plot_script PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME plot_script COMMAND test_plot_script ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(plot_script PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # The data behind the predictions of the Effects tab (see tools/test_effects_points.cpp).
    if(WITH_GUI)
        add_executable(test_effects_points tools/test_effects_points.cpp)
        target_link_libraries(test_effects_points PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME effects_points COMMAND test_effects_points ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(effects_points PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # Texts and errors of the threads of a script in the console (see tools/test_console_threads.cpp).
    if(WITH_GUI)
        add_executable(test_console_threads tools/test_console_threads.cpp)
        target_link_libraries(test_console_threads PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME console_threads COMMAND test_console_threads)
        set_tests_properties(console_threads PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
    endif()

    # Palettes and colours of groups in plots, chosen in the interface or by a script (see tools/test_plot_colors.cpp).
    if(WITH_GUI)
        add_executable(test_plot_colors tools/test_plot_colors.cpp)
        target_link_libraries(test_plot_colors PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME plot_colors COMMAND test_plot_colors ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(plot_colors PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # The order of the levels of categorical variables in plots (see tools/test_level_order.cpp).
    if(WITH_GUI)
        add_executable(test_level_order tools/test_level_order.cpp)
        target_link_libraries(test_level_order PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME level_order COMMAND test_level_order)
        set_tests_properties(level_order PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # Every figure of the interface can be saved as PDF, SVG, PNG and TIFF (see tools/test_figure_export.cpp).
    if(WITH_GUI)
        add_executable(test_figure_export tools/test_figure_export.cpp)
        target_link_libraries(test_figure_export PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME figure_export COMMAND test_figure_export ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(figure_export PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300 SKIP_RETURN_CODE 77)
    endif()

    # Scaled residuals of the Diagnostics tab computed in the background: stale results discarded, no crash when the
    # model is refitted or removed or the view closed; the warning of a flagged fit (audit A8-F8, F9; see
    # tools/test_scaled_residuals_view.cpp).
    if(WITH_GUI)
        add_executable(test_scaled_residuals_view tools/test_scaled_residuals_view.cpp)
        target_link_libraries(test_scaled_residuals_view PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME scaled_residuals_view COMMAND test_scaled_residuals_view ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(scaled_residuals_view PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # Posterior predictive check and posterior densities of the Diagnostics tab: the plots, the same ones after a save
    # and a reload, files of earlier versions (fix batch 23, audit A6-F4; see tools/test_posterior_plots.cpp).
    if(WITH_GUI)
        add_executable(test_posterior_plots tools/test_posterior_plots.cpp)
        target_link_libraries(test_posterior_plots PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME posterior_plots COMMAND test_posterior_plots ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(posterior_plots PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # Post-hoc tab and post hoc results after a reload: "within" with "slopes of" shows slopes (audit A7-F4);
    # odd level labels and offsets survive a save (A7-F1, F3) (see tools/test_posthoc.cpp).
    if(WITH_GUI)
        add_executable(test_posthoc tools/test_posthoc.cpp)
        target_link_libraries(test_posthoc PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME posthoc COMMAND test_posthoc ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(posthoc PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # Comparison of models: fits that failed, the order of Bayesian pairs, the Comparison tab, models after a reload
    # (fix batch 22, audit A6-F1, F3, F8, F9; see tools/test_model_comparison.cpp).
    if(WITH_GUI)
        add_executable(test_model_comparison tools/test_model_comparison.cpp)
        target_link_libraries(test_model_comparison PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME model_comparison COMMAND test_model_comparison ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(model_comparison PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # Contrasts of the factors of an analysis: save and reload, files without them, summary, copied script
    # (see tools/test_sum_contrasts.cpp).
    if(WITH_GUI)
        add_executable(test_sum_contrasts tools/test_sum_contrasts.cpp)
        target_link_libraries(test_sum_contrasts PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME sum_contrasts COMMAND test_sum_contrasts ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(sum_contrasts PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # Effects tab: range of the curves, values of the other predictors, nested groups (see tools/test_effects_tab.cpp).
    if(WITH_GUI)
        add_executable(test_effects_tab tools/test_effects_tab.cpp)
        target_link_libraries(test_effects_tab PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME effects_tab COMMAND test_effects_tab ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(effects_tab PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # The notice before a Bayesian fit that is likely to take long (fix batch 30; see tools/test_long_fit_notice.cpp).
    if(WITH_GUI)
        add_executable(test_long_fit_notice tools/test_long_fit_notice.cpp)
        target_link_libraries(test_long_fit_notice PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME long_fit_notice COMMAND test_long_fit_notice)
        set_tests_properties(long_fit_notice PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # "Remove from formula" on the response of a model, and the commands of the list of columns of an analysis on a formula
    # without a response (see tools/test_formula_menu.cpp).
    if(WITH_GUI)
        add_executable(test_formula_menu tools/test_formula_menu.cpp)
        target_link_libraries(test_formula_menu PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME formula_menu COMMAND test_formula_menu)
        set_tests_properties(formula_menu PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    endif()

    # Sound views: the pitch is drawn in its own track or over the spectrogram, never both (see
    # tools/test_sound_view.cpp).
    if(WITH_GUI)
        add_executable(test_sound_view tools/test_sound_view.cpp)
        target_link_libraries(test_sound_view PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME sound_view COMMAND test_sound_view ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        set_tests_properties(sound_view PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Script editor: colours, indentation, folding, and the outline in the inspector (see tools/test_script_editor.cpp).
    if(WITH_GUI)
        add_executable(test_script_editor tools/test_script_editor.cpp)
        target_link_libraries(test_script_editor PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME script_editor COMMAND test_script_editor)
        set_tests_properties(script_editor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Names of scripts in several files: definition, uses, renaming, search, hints (see tools/test_script_names.cpp).
    if(WITH_GUI)
        add_executable(test_script_names tools/test_script_names.cpp)
        target_link_libraries(test_script_names PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME script_names COMMAND test_script_names)
        set_tests_properties(script_names PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Commands of the interface: identifiers, keys, and entries of the main menus (see tools/test_command_registry.cpp).
    if(WITH_GUI)
        add_executable(test_command_registry tools/test_command_registry.cpp)
        target_link_libraries(test_command_registry PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME command_registry COMMAND test_command_registry ${CMAKE_CURRENT_SOURCE_DIR}/std
                 ${CMAKE_CURRENT_SOURCE_DIR}/test/data/vowel_f500_1500_2500.wav)
        set_tests_properties(command_registry PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Index of the script API: the descriptions correspond to the registered functions (see tools/test_api_index.cpp) and to
    # the manual (tools/generate_api_manual.py).
    if(WITH_GUI)
        add_executable(test_api_index tools/test_api_index.cpp)
        target_link_libraries(test_api_index PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME api_index COMMAND test_api_index ${CMAKE_CURRENT_SOURCE_DIR}/std)
        set_tests_properties(api_index PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(Python3_FOUND)
            add_test(NAME api_manual COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/generate_api_manual.py --check)
        endif()
    endif()

    # Completion and help of the script editor, without the interface (see tools/test_script_completion.cpp).
    if(WITH_GUI)
        add_executable(test_script_completion tools/test_script_completion.cpp)
        target_link_libraries(test_script_completion PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME script_completion COMMAND test_script_completion)
        set_tests_properties(script_completion PROPERTIES TIMEOUT 120)
    endif()

    # Process sound dialog: the section of each command, mono sounds, refused filters, output names (see
    # tools/test_process_sound_dialog.cpp).
    if(WITH_GUI)
        add_executable(test_process_sound_dialog tools/test_process_sound_dialog.cpp)
        target_link_libraries(test_process_sound_dialog PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME process_sound_dialog COMMAND test_process_sound_dialog)
        set_tests_properties(process_sound_dialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Signal tab of the inspector: typed values are pending until Enter or Apply, Reset to defaults applies (see
    # tools/test_inspector_settings.cpp).
    if(WITH_GUI)
        add_executable(test_inspector_settings tools/test_inspector_settings.cpp)
        target_link_libraries(test_inspector_settings PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME inspector_settings COMMAND test_inspector_settings)
        set_tests_properties(inspector_settings PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Number of speakers in the Transcribe audio dialog (see tools/test_transcribe_dialog.cpp). The settings and the
    # models folder are redirected to a scratch folder.
    if(WITH_GUI)
        add_executable(test_transcribe_dialog tools/test_transcribe_dialog.cpp)
        target_link_libraries(test_transcribe_dialog PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME transcribe_dialog COMMAND test_transcribe_dialog)
        set_tests_properties(transcribe_dialog PROPERTIES
                             ENVIRONMENT "QT_QPA_PLATFORM=offscreen;HOME=${CMAKE_BINARY_DIR}/transcribe_dialog_home;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/transcribe_dialog_home/.config;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/transcribe_dialog_home/.local/share"
                             TIMEOUT 120)
    endif()

    # Transcription in the background: the worker thread and what the status bar shows (see
    # tools/test_transcription_background.cpp).
    if(WITH_GUI)
        add_executable(test_transcription_background tools/test_transcription_background.cpp)
        target_link_libraries(test_transcription_background PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME transcription_background
                 COMMAND test_transcription_background ${CMAKE_CURRENT_SOURCE_DIR}/test/data/voiced_stretch.wav)
        set_tests_properties(transcription_background PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Query editor of coding protocols: Edit last query opens the protocol's form again as the user left it (see
    # tools/test_protocol_query.cpp).
    if(WITH_GUI)
        add_executable(test_protocol_query tools/test_protocol_query.cpp)
        target_link_libraries(test_protocol_query PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME protocol_query COMMAND test_protocol_query)
        set_tests_properties(protocol_query PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # "Save as" in the query editors: the original query stays in the project beside the new one (see
    # tools/test_query_save_as.cpp).
    if(WITH_GUI)
        add_executable(test_query_save_as tools/test_query_save_as.cpp)
        target_link_libraries(test_query_save_as PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME query_save_as COMMAND test_query_save_as)
        set_tests_properties(query_save_as PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # IPA keyboard of the query editors (see tools/test_query_ipa.cpp). Its clicks are sent with Qt's test library.
    if(WITH_GUI)
        find_package(Qt6 QUIET OPTIONAL_COMPONENTS Test)
        if(TARGET Qt6::Test)
            add_executable(test_query_ipa tools/test_query_ipa.cpp)
            target_link_libraries(test_query_ipa PRIVATE phon-gui phon-app phon_engine Qt6::Widgets Qt6::Test)
            add_test(NAME query_ipa COMMAND test_query_ipa)
            set_tests_properties(query_ipa PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
        endif()
    endif()

    # Commands of the concordance view in long layout (see tools/test_concordance_view.cpp).
    if(WITH_GUI)
        add_executable(test_concordance_view tools/test_concordance_view.cpp)
        target_link_libraries(test_concordance_view PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        target_compile_definitions(test_concordance_view PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/data")
        add_test(NAME concordance_view COMMAND test_concordance_view)
        set_tests_properties(concordance_view PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Filter rules of the dataset view when its columns change (see tools/test_dataset_view.cpp).
    if(WITH_GUI)
        add_executable(test_dataset_view tools/test_dataset_view.cpp)
        target_link_libraries(test_dataset_view PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        target_compile_definitions(test_dataset_view PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/data")
        add_test(NAME dataset_view COMMAND test_dataset_view)
        set_tests_properties(dataset_view PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Size of the Find silences dialog (see tools/test_find_silences_dialog.cpp).
    if(WITH_GUI)
        add_executable(test_find_silences_dialog tools/test_find_silences_dialog.cpp)
        target_link_libraries(test_find_silences_dialog PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME find_silences_dialog COMMAND test_find_silences_dialog)
        set_tests_properties(find_silences_dialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Missing values (NaN, empty cells) in the filter and sort model of concordances and datasets (see
    # tools/test_data_filter.cpp).
    if(WITH_GUI)
        add_executable(test_data_filter tools/test_data_filter.cpp)
        target_link_libraries(test_data_filter PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME data_filter COMMAND test_data_filter)
        set_tests_properties(data_filter PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Settings: choices of the dialogs, import of those of versions before 1.0 (see tools/test_settings_import.cpp).
    if(WITH_GUI)
        add_executable(test_settings_import tools/test_settings_import.cpp)
        target_link_libraries(test_settings_import PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME settings_import COMMAND test_settings_import)
        set_tests_properties(settings_import PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
    endif()

    # Validation of a layer against a coding protocol: the check, the dialog and the concordance of the labels that do
    # not follow the protocol (see tools/test_validate_layer.cpp).
    if(WITH_GUI)
        add_executable(test_validate_layer tools/test_validate_layer.cpp)
        target_link_libraries(test_validate_layer PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME validate_layer COMMAND test_validate_layer)
        set_tests_properties(validate_layer PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Agreement between two layers: pairing of the events, Cohen's kappa, differences between boundaries, dialog and
    # concordance of the disagreements (see tools/test_layer_agreement.cpp).
    if(WITH_GUI)
        add_executable(test_layer_agreement tools/test_layer_agreement.cpp)
        target_link_libraries(test_layer_agreement PRIVATE phon-gui phon-app phon_engine Qt6::Widgets)
        add_test(NAME layer_agreement COMMAND test_layer_agreement)
        set_tests_properties(layer_agreement PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    endif()

    # Frame-by-frame check of the ggml port of wav2vec2 against PyTorch (see tools/test_wav2vec2.cpp). It needs a
    # model and reference files, so it is built on demand and not run by ctest.
    if(WITH_WHISPER)
        add_executable(test_wav2vec2 EXCLUDE_FROM_ALL tools/test_wav2vec2.cpp)
        target_link_libraries(test_wav2vec2 PRIVATE phon-app phon_engine)

        # Embeddings of the ggml port of the speaker model against onnxruntime (see tools/test_speaker_embedder.cpp).
        # It needs a model and the reference files of tools/speaker_reference.py, so it is built on demand.
        add_executable(test_speaker_embedder EXCLUDE_FROM_ALL tools/test_speaker_embedder.cpp)
        target_link_libraries(test_speaker_embedder PRIVATE phon-app phon_engine)

        # Headless speaker separation of one sound file, from given speech regions or through Transcriber (see
        # tools/diarize_file.cpp).
        add_executable(diarize_file EXCLUDE_FROM_ALL tools/diarize_file.cpp)
        target_link_libraries(diarize_file PRIVATE phon-app phon_engine)

        # Headless alignment of one annotation through ForcedAligner (see tools/align_file.cpp).
        add_executable(align_file EXCLUDE_FROM_ALL tools/align_file.cpp)
        target_link_libraries(align_file PRIVATE phon-app phon_engine)

        # Part-of-speech tagger against the treebanks and PyTorch (see tools/test_tagger_parity.cpp): tokenisation
        # round trip, WordPiece ids and labels. It needs a model and the test files of tools/train_tagger.py, so it is
        # built on demand and not run by ctest.
        add_executable(test_tagger_parity EXCLUDE_FROM_ALL tools/test_tagger_parity.cpp)
        target_link_libraries(test_tagger_parity PRIVATE phon-app phon_engine)

        # Headless tagging of one layer of an annotation (see tools/tag_file.cpp).
        add_executable(tag_file EXCLUDE_FROM_ALL tools/tag_file.cpp)
        target_link_libraries(tag_file PRIVATE phon-app phon_engine)
    endif()

    # Part-of-speech tagger without a model: tokenisation rules, labels, lemma rules, windows (see
    # tools/test_tagger.cpp).
    add_executable(test_tagger tools/test_tagger.cpp)
    target_link_libraries(test_tagger PRIVATE phon-app phon_engine)
    add_test(NAME tagger COMMAND test_tagger)

    # Orthographic layer -> phonemic layer (see tools/test_phonetizer.cpp), with espeak-ng if the build has it.
    add_executable(test_phonetizer tools/test_phonetizer.cpp)
    target_link_libraries(test_phonetizer PRIVATE phon-app phon_engine)
    if(WITH_ESPEAK)
        add_test(NAME phonetizer COMMAND test_phonetizer ${ESPEAK_NG_DATA_ROOT})
    else()
        add_test(NAME phonetizer COMMAND test_phonetizer)
    endif()

    # Text to phones with espeak-ng (see tools/test_g2p.cpp), against the language data of the build tree.
    if(WITH_ESPEAK)
        add_executable(test_g2p tools/test_g2p.cpp phon/application/g2p.cpp phon/application/pronunciation.cpp
                       phon/application/alignment.cpp)
        target_include_directories(test_g2p PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_compile_definitions(test_g2p PRIVATE PHON_WITH_ESPEAK=1)
        target_link_libraries(test_g2p PRIVATE espeak-ng)
        set_target_properties(test_g2p PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
        add_dependencies(test_g2p espeak-ng-data)
        add_test(NAME g2p COMMAND test_g2p ${ESPEAK_NG_DATA_ROOT})
    endif()

    # Headless test of the data behind the Explore tab's Trajectory plot (see tools/test_eda_trajectory.cpp).
    add_executable(test_eda_trajectory tools/test_eda_trajectory.cpp phon/gui/eda_trajectory.cpp)
    target_include_directories(test_eda_trajectory PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(test_eda_trajectory PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME eda_trajectory COMMAND test_eda_trajectory)

    # Headless test of the data behind the Explore tab's bar charts (see tools/test_eda_bars.cpp).
    add_executable(test_eda_bars tools/test_eda_bars.cpp phon/gui/eda_bars.cpp)
    target_include_directories(test_eda_bars PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(test_eda_bars PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME eda_bars COMMAND test_eda_bars)

    # Headless test of the data behind the Explore tab's proportion plots (see tools/test_eda_proportion.cpp).
    add_executable(test_eda_proportion tools/test_eda_proportion.cpp phon/gui/eda_proportion.cpp)
    target_include_directories(test_eda_proportion PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(test_eda_proportion PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME eda_proportion COMMAND test_eda_proportion)

    # Headless test of the data behind the proportions with a numeric X (see tools/test_eda_logistic.cpp).
    add_executable(test_eda_logistic tools/test_eda_logistic.cpp phon/gui/eda_logistic.cpp phon/gui/eda_proportion.cpp)
    target_include_directories(test_eda_logistic PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(test_eda_logistic PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME eda_logistic COMMAND test_eda_logistic)

    # Headless test of the data behind the paths of the formant chart (see tools/test_eda_path.cpp).
    add_executable(test_eda_path tools/test_eda_path.cpp phon/gui/eda_path.cpp phon/gui/eda_trajectory.cpp)
    target_include_directories(test_eda_path PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(test_eda_path PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME eda_path COMMAND test_eda_path)

    # Headless test of the data behind the Explore tab's heatmaps, against R (see tools/test_eda_table.cpp).
    add_executable(test_eda_table tools/test_eda_table.cpp phon/gui/eda_table.cpp)
    target_include_directories(test_eda_table PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(test_eda_table PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME eda_table COMMAND test_eda_table)

    # Headless test of the density contours of the Explore tab's scatter plots, against R (see tools/test_eda_density2d.cpp).
    add_executable(test_eda_density2d tools/test_eda_density2d.cpp phon/gui/eda_density2d.cpp)
    target_include_directories(test_eda_density2d PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(test_eda_density2d PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME eda_density2d COMMAND test_eda_density2d)

    # Headless test of the axes of the plots (see tools/test_plot_axis.cpp).
    add_executable(test_plot_axis tools/test_plot_axis.cpp phon/gui/plot_axis.cpp)
    target_include_directories(test_plot_axis PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(test_plot_axis PRIVATE Qt6::Core)
    set_target_properties(test_plot_axis PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME plot_axis COMMAND test_plot_axis)

    # Headless test of the LOESS smoother of the Explore tab's scatter plots, against R (see tools/test_eda_loess.cpp).
    add_executable(test_eda_loess tools/test_eda_loess.cpp phon/gui/eda_loess.cpp)
    target_include_directories(test_eda_loess PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(test_eda_loess PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    add_test(NAME eda_loess COMMAND test_eda_loess)

    # GUI code must take its colours from the theme (phon/gui/theme/README.md, section 9): no local stylesheets, no new colour
    # literals outside phon/gui/theme/.
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME ui_colours COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_ui_colours.py
                 ${CMAKE_CURRENT_SOURCE_DIR})
    endif()
endif()

endif(PHON_BUILD_TESTS)
