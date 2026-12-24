#!/usr/bin/env zsh

# Builds libsndfile and the libraries it uses (Ogg, Vorbis, FLAC, Opus, mpg123, LAME) for an older version of macOS than
# the one of this computer. Homebrew's libraries only run on the version of macOS they were installed on, or later, and
# they are copied into the application.
#
#   packaging/macos/build_audio_libs.sh [folder]
#
# The libraries are installed in the folder (by default $HOME/Temp/build/audio-libs), to be put before Qt in
# CMAKE_PREFIX_PATH. Nothing outside this folder is changed. The versions are those of Homebrew in December 2026; to
# update one, change its line in SOURCES (`brew cat <name>` gives the address and the SHA-256).

set -e
setopt PIPE_FAIL

PREFIX="${${1:-$HOME/Temp/build/audio-libs}:A}"

# Oldest supported version of macOS: keep in sync with CMakeLists.txt
export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-13.3}"

# The CMake of the PATH, or else CLion's
CMAKE="${CMAKE:-$(command -v cmake || true)}"
if [[ -z "$CMAKE" ]]; then
    CLION=(/Applications/CLion.app/Contents/bin/cmake/mac/*/bin/cmake(N))
    CMAKE="${CLION[1]}"
fi
if [[ -z "$CMAKE" ]]; then
    echo "CMake not found: set CMAKE to its path" >&2
    exit 1
fi

typeset -A SOURCES
SOURCES=(
    ogg     "https://ftp.osuosl.org/pub/xiph/releases/ogg/libogg-1.3.6.tar.gz 83e6704730683d004d20e21b8f7f55dcb3383cdf84c0daedf30bde175f774638"
    vorbis  "https://ftp.osuosl.org/pub/xiph/releases/vorbis/libvorbis-1.3.7.tar.xz b33cc4934322bcbf6efcbacf49e3ca01aadbea4114ec9589d1b1e9d20f72954b"
    flac    "https://ftp.osuosl.org/pub/xiph/releases/flac/flac-1.5.0.tar.xz f2c1c76592a82ffff8413ba3c4a1299b6c7ab06c734dee03fd88630485c2b920"
    opus    "https://ftp.osuosl.org/pub/xiph/releases/opus/opus-1.6.1.tar.gz 6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1"
    mpg123  "https://www.mpg123.de/download/mpg123-1.33.7.tar.bz2 31d0e35a4ca567ec9b5ebda6c3062bb4435d6d3eacd6ef0d95cadd7854dc03ee"
    lame    "https://downloads.sourceforge.net/project/lame/lame/4.0/lame-4.0.tar.gz 3df5124d5ad3a98312ffd7ba6a9b36230e4f8a3e66d3ce0f425e336c32d216eb"
    sndfile "https://github.com/libsndfile/libsndfile/releases/download/1.2.2/libsndfile-1.2.2.tar.xz 3799ca9924d3125038880367bf1468e53a1b7e3686a934f098b7e1d286cdb80e"
)

WORK="$PREFIX/src"
LOGS="$PREFIX/logs"
mkdir -p "$WORK" "$LOGS"

# Only the libraries of this folder must be found, not Homebrew's
export PKG_CONFIG_LIBDIR="$PREFIX/lib/pkgconfig"
unset PKG_CONFIG_PATH CPATH LIBRARY_PATH

# A function that is newer than the oldest supported version is an error, not a crash on that version
export CFLAGS="-O2 -Werror=unguarded-availability-new"

fetch() {
    local url="${SOURCES[$1]% *}" sum="${SOURCES[$1]#* }"
    local archive="$WORK/${url:t}"
    if [[ ! -f "$archive" ]]; then
        curl --fail --location --silent --show-error --retry 3 -o "$archive.part" "$url"
        mv "$archive.part" "$archive"
    fi
    echo "$sum  $archive" | shasum -a 256 --check
    rm -rf "$WORK/$1"
    mkdir "$WORK/$1"
    tar -xf "$archive" -C "$WORK/$1" --strip-components 1
}

# usage: autotools <name> [options of configure]
autotools() {
    cd "$WORK/$1"
    shift
    ./configure --prefix="$PREFIX" --enable-shared --disable-static --disable-dependency-tracking "$@"
    make -j4
    make install
}

build_ogg()    { autotools ogg }
build_opus()   { autotools opus --disable-doc --disable-extra-programs }
build_mpg123() { autotools mpg123 --disable-components --enable-libmpg123 }
build_flac()   { autotools flac --with-ogg="$PREFIX" --disable-programs --disable-examples --disable-cpplibs }

build_vorbis() {
    # An option for PowerPC that the linker no longer accepts
    sed -i '' 's/ -force_cpusubtype_ALL//g' "$WORK/vorbis/configure"
    autotools vorbis --with-ogg="$PREFIX" --disable-examples --disable-docs
}

build_lame() {
    # LAME calls functions it does not declare, which C23 refuses (https://sourceforge.net/p/lame/bugs/517/)
    export ac_cv_prog_cc_c23=no
    export CFLAGS="$CFLAGS -Wno-implicit-function-declaration"
    # configure stops without pkg-config, but only uses it for the decoder and the program, which are not built:
    # libsndfile decodes with mpg123
    PKG_CONFIG=/usr/bin/true autotools lame --disable-frontend --disable-decoder
}

build_sndfile() {
    "$CMAKE" -S "$WORK/sndfile" -B "$WORK/sndfile/build" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_INSTALL_NAME_DIR="$PREFIX/lib" \
        -DCMAKE_PREFIX_PATH="$PREFIX" -DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local" \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DBUILD_SHARED_LIBS=ON -DBUILD_PROGRAMS=OFF -DBUILD_EXAMPLES=OFF \
        -DBUILD_TESTING=OFF -DENABLE_EXTERNAL_LIBS=ON -DENABLE_MPEG=ON
    "$CMAKE" --build "$WORK/sndfile/build" --parallel 8
    "$CMAKE" --install "$WORK/sndfile/build"
}

# Runs a function on several libraries at the same time, each with its own log. usage: together <function prefix> <names>
together() {
    local step="$1" name failed=0 i=1
    shift
    local -a pids
    for name in "$@"; do
        if [[ "$step" == fetch ]]; then
            ( set -e; fetch $name ) > "$LOGS/fetch_$name.log" 2>&1 &
        else
            ( set -e; build_$name ) > "$LOGS/build_$name.log" 2>&1 &
        fi
        pids+=("$!")
    done
    for name in "$@"; do
        if wait "${pids[$i]}"; then
            echo "$step $name: done"
        else
            echo "$step $name: FAILED, see $LOGS/${step}_$name.log" >&2
            failed=1
        fi
        i=$((i + 1))
    done
    return $failed
}

together fetch ${(k)SOURCES}
together build ogg opus mpg123 lame
together build vorbis flac
together build sndfile

# libsndfile is built without a codec it does not find, and says nothing: check that they are all there.
for lib in ogg vorbis vorbisenc FLAC opus mpg123 mp3lame; do
    if ! otool -L "$PREFIX/lib/libsndfile.dylib" | grep -q "$PREFIX/lib/lib$lib\."; then
        echo "libsndfile was built without $lib: see $LOGS/build_sndfile.log" >&2
        exit 1
    fi
done
for lib in "$PREFIX"/lib/*.dylib(.); do
    echo "${lib:t}: macOS $(otool -l "$lib" | awk '/minos/ { print $2 }')"
done
echo "Installed in $PREFIX"
