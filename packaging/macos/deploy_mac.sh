#!/usr/bin/env zsh

# Makes the disk image that is given to users, from a finished Release build:
#
#   1. copies the application in <OUTDIR>/package, with Qt and the other libraries, and signs these libraries;
#   2. stops if a library is missing, or needs a newer macOS than the application;
#   3. signs the application, and runs it on packaging/check_package.phon;
#   4. makes and signs the disk image, has it notarized by Apple, and checks the result.
#
#   packaging/macos/deploy_mac.sh                     the build of <OUTDIR>
#   packaging/macos/deploy_mac.sh <application>       the application built by GitHub (.github/workflows/macos.yml)
#   packaging/macos/deploy_mac.sh finish [<application>]
#
# <application> is the file Phonometrica-<version>-unsigned.zip (-intel-unsigned.zip for Intel) of the page of the run, or
# the Phonometrica.app that it contains, if the browser has unpacked it. OUTDIR is then a new folder next to it, whose
# name ends in "-signing". An Intel application can be signed on a Mac with an Apple processor.
#
# Apple usually answers in a few minutes, but it can take hours. If the script is interrupted while it waits, "finish"
# does the last steps when Apple has answered, without starting again.
#
# The disk image is <OUTDIR>/package/Phonometrica-<version>.dmg, or Phonometrica-<version>-intel.dmg on an Intel Mac. The
# application of the build folder is not changed.
#
# To be done once on a computer (see packaging/NOTES-windows-macos.md, section 10): install the "Developer ID
# Application" certificate, and save the profile for notarization with `xcrun notarytool store-credentials`.

# Adapt to your system, here or in the environment
# NB: use Qt 6.11.2 or later. Qt 6.11.0/6.11.1 have a macOS regression
# (QTBUG-147602) that crashes in QImage::toCGImage() whenever a busy cursor
# is set via setOverrideCursor(), e.g. when opening an annotation.
VERSION="${VERSION:-6.11.3}"
OUTDIR="${OUTDIR:-$HOME/Temp/build/phon-release}"

# Certificate: its name or its hash, as `security find-identity -v -p codesigning` shows them. By default, the
# "Developer ID Application" certificate of this computer. "none" makes a disk image without a signature, for tests only.
SIGN_IDENTITY="${SIGN_IDENTITY:-}"

# Profile saved by `xcrun notarytool store-credentials`. "none" skips the notarization, for tests only: macOS refuses to
# open the application on the computers of users.
NOTARY_PROFILE="${NOTARY_PROFILE:-phonometrica}"

# The application given on the command line, if there is one
GIVEN="$1"
[[ "$1" == finish ]] && GIVEN="$2"
GIVEN="${GIVEN%/}"
[[ -n "$GIVEN" ]] && OUTDIR="${GIVEN:A:r}-signing"
FINISH="packaging/macos/deploy_mac.sh finish${GIVEN:+ ${(q)GIVEN}}"

set -e
setopt PIPE_FAIL

# This assumes a standard install in the user's home directory
MACDEPLOYQT="${MACDEPLOYQT:-$HOME/Qt/$VERSION/macos/bin/macdeployqt}"
HERE="${0:A:h}"
SOURCE="${HERE:h:h}"
BUILT="$OUTDIR/Phonometrica.app"
PACKAGE="$OUTDIR/package"
APP="$PACKAGE/Phonometrica.app"

fail() {
    print -u2 -l -- "$@"
    exit 1
}

# The oldest macOS that a binary runs on, as an integer (13.3 gives 1303)
min_macos() {
    otool -l "$1" | awk '/minos/ { split($2, v, "."); n = v[1] * 100 + v[2]; if (n > max) max = n } END { print max + 0 }'
}

# The libraries that a binary loads
libraries() {
    otool -L "$1" | awk '/compatibility version/ { sub(/^[ \t]+/, ""); sub(/ \(compatibility.*/, ""); print }'
}

# Waits for Apple's answer about the disk image $1, then attaches the approval and checks the result.
finish() {
    local dmg="$1" id=$(<"$PACKAGE/notarization-id") result
    echo "Notarization by Apple (submission $id): usually a few minutes, sometimes hours."
    echo "The script can be interrupted: $FINISH"
    xcrun notarytool wait "$id" --keychain-profile "$NOTARY_PROFILE" || true
    # The status must be read: notarytool also succeeds when Apple refuses the disk image.
    result=$(xcrun notarytool info "$id" --keychain-profile "$NOTARY_PROFILE" --output-format plist \
        | plutil -extract status raw -)
    if [[ "$result" == "In Progress" ]]; then
        fail "Apple has not answered yet. Later: $FINISH"
    elif [[ "$result" != Accepted ]]; then
        xcrun notarytool log "$id" --keychain-profile "$NOTARY_PROFILE" >&2 || true
        fail "Apple refused the disk image ($result): the reasons are above"
    fi

    # The approval is attached to the disk image, which then opens without a connection.
    xcrun stapler staple -q "$dmg"
    xcrun stapler validate -q "$dmg"
    # What macOS checks when a user opens the disk image, then the application
    spctl --assess --type open --context context:primary-signature --verbose "$dmg" \
        || fail "macOS refuses the disk image: do not publish it"
    spctl --assess --type execute --verbose "$APP" || fail "macOS refuses the application: do not publish it"

    echo "Ready to be published: $dmg"
}

if [[ "$1" == finish ]]; then
    IMAGES=("$PACKAGE"/Phonometrica-*.dmg(N))
    [[ -f "$PACKAGE/notarization-id" && ${#IMAGES} == 1 ]] || fail "No disk image waits for Apple's answer in $PACKAGE"
    finish "${IMAGES[1]}"
    exit 0
fi

# ---- Before starting ----

if [[ -n "$GIVEN" ]]; then
    [[ "$GIVEN" == *.(zip|app) && -e "$GIVEN" ]] || fail "$GIVEN is not an application (.zip or .app), or was not found"
    mkdir -p "$OUTDIR"
    rm -rf "$BUILT"
    if [[ "$GIVEN" == *.zip ]]; then
        ditto -x -k "$GIVEN" "$OUTDIR"
    else
        ditto "$GIVEN" "$BUILT"
    fi
    [[ -d "$BUILT" ]] || fail "$GIVEN does not contain Phonometrica.app"
    # The mark of downloaded files: macOS would refuse to run the application below, before it is notarized.
    xattr -cr "$BUILT"
fi
[[ -d "$BUILT" ]] || fail "$BUILT not found: build Phonometrica first, or set OUTDIR"
[[ -x "$MACDEPLOYQT" ]] || fail "$MACDEPLOYQT not found: set VERSION"

if [[ -z "$SIGN_IDENTITY" ]]; then
    SIGN_IDENTITY=$(security find-identity -v -p codesigning | awk '/"Developer ID Application: / { print $2; exit }')
    [[ -n "$SIGN_IDENTITY" ]] || fail "No valid \"Developer ID Application\" certificate on this computer" \
        "(SIGN_IDENTITY=none makes a disk image without a signature)"
fi
if [[ "$SIGN_IDENTITY" == none ]]; then
    NOTARY_PROFILE=none
elif [[ "$NOTARY_PROFILE" != none ]]; then
    xcrun notarytool history --keychain-profile "$NOTARY_PROFILE" > /dev/null \
        || fail "Apple refused the notarization profile \"$NOTARY_PROFILE\" (see xcrun notarytool store-credentials)"
fi

# ---- 1. Copy ----

rm -rf "$PACKAGE"
mkdir "$PACKAGE"
ditto "$BUILT" "$APP"
RELEASE=$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$APP/Contents/Info.plist")
# These names are those of website/release.toml.
DMG="$PACKAGE/Phonometrica-$RELEASE.dmg"
ARCH=$(lipo -archs "$APP/Contents/MacOS/Phonometrica")
if [[ "$ARCH" == x86_64 ]]; then
    DMG="$PACKAGE/Phonometrica-$RELEASE-intel.dmg"
fi

if [[ "$SIGN_IDENTITY" == none ]]; then
    "$MACDEPLOYQT" "$APP" 2>&1 | sed '/^File exists, skip copy/d'
else
    # The build has already copied the libraries. Here they are signed, with the hardened runtime and a timestamp, which
    # notarization requires.
    "$MACDEPLOYQT" "$APP" -sign-for-notarization="$SIGN_IDENTITY" 2>&1 | sed '/^File exists, skip copy/d'
fi

# ---- 2. Libraries ----

# macdeployqt does not stop when it does not find a library. And the application does not start if one of its libraries
# needs a newer macOS than its own, which this computer does not show: this happens with the libraries of Homebrew.
TARGET=$(min_macos "$APP/Contents/MacOS/Phonometrica")
TOO_RECENT=()
OUTSIDE=()
while IFS= read -r -d '' file; do
    file -b "$file" | grep -q Mach-O || continue
    if (( $(min_macos "$file") > TARGET )); then
        TOO_RECENT+=("${file:t}")
    fi
    # The first library that a library lists is itself.
    for lib in $(libraries "$file"); do
        if [[ "$lib" != (/usr/lib/|/System/|@)* && "${lib:t}" != "${file:t}" ]]; then
            OUTSIDE+=("$lib")
        fi
    done
done < <(find "$APP/Contents/MacOS" "$APP/Contents/Frameworks" "$APP/Contents/PlugIns" -type f -print0)
if (( ${#TOO_RECENT} > 0 )); then
    fail "These libraries need a newer macOS than the application ($((TARGET / 100)).$((TARGET % 100))): ${(j:, :)TOO_RECENT}" \
        "Build them with packaging/macos/build_audio_libs.sh and configure Phonometrica to use them (see BUILD.md), then" \
        "delete $BUILT/Contents/Frameworks, whose libraries would be kept, and build again"
fi
if (( ${#OUTSIDE} > 0 )); then
    fail "These libraries were not copied into the application: ${(j:, :)${(u)OUTSIDE}}"
fi
echo "Oldest supported version of macOS: $((TARGET / 100)).$((TARGET % 100))"

# ---- 3. Signature ----

if [[ "$SIGN_IDENTITY" != none ]]; then
    # The application itself is signed again, with its entitlements: macdeployqt has no option for them, and without the
    # audio-input entitlement the hardened runtime refuses the microphone (Speech > Record sound records silence).
    codesign --force --options runtime --timestamp --entitlements "$HERE/entitlements.plist" \
        --sign "$SIGN_IDENTITY" "$APP"
    codesign --verify --deep --strict "$APP"
    codesign --display --entitlements - --xml "$APP" 2> /dev/null | grep -q com.apple.security.device.audio-input \
        || fail "The application was signed without the audio-input entitlement"
fi

# The packaged application must start, and find its libraries and its data.
if [[ "$ARCH" == "$(uname -m)" ]]; then
    (cd "$SOURCE" && "$APP/Contents/MacOS/Phonometrica" -r packaging/check_package.phon)
else
    echo "The application ($ARCH) is not run on this computer ($(uname -m)): GitHub ran it before it was signed."
fi

# ---- 4. Disk image ----

# Made after the signature, so that it contains the signed application. Next to it, a shortcut to the Applications folder,
# on which users drop the application.
CONTENT="$PACKAGE/content"
mkdir "$CONTENT"
ditto "$APP" "$CONTENT/Phonometrica.app"
ln -s /Applications "$CONTENT/Applications"
hdiutil create -quiet -volname Phonometrica -srcfolder "$CONTENT" -ov -format UDZO "$DMG"
rm -r "$CONTENT"
if [[ "$SIGN_IDENTITY" == none ]]; then
    echo "NOT SIGNED, for tests only: $DMG"
    exit 0
fi
codesign --timestamp --sign "$SIGN_IDENTITY" "$DMG"
if [[ "$NOTARY_PROFILE" == none ]]; then
    echo "Signed but NOT NOTARIZED, for tests only: $DMG"
    exit 0
fi

xcrun notarytool submit "$DMG" --keychain-profile "$NOTARY_PROFILE" --no-progress --output-format plist \
    | plutil -extract id raw - > "$PACKAGE/notarization-id"
finish "$DMG"
