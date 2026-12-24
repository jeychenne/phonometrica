#!/usr/bin/env zsh

# Adapt to your system
# NB: use Qt 6.11.2 or later. Qt 6.11.0/6.11.1 have a macOS regression
# (QTBUG-147602) that crashes in QImage::toCGImage() whenever a busy cursor
# is set via setOverrideCursor(), e.g. when opening an annotation.
VERSION="6.11.3"
OUTDIR="$HOME/Temp/build/phon-release"

# To sign the application, give the name of the certificate, as `security find-identity -v -p codesigning` shows it
# ("Developer ID Application: Name (TEAMID)"). Left empty, the disk image is made without a signature, as before.
SIGN_IDENTITY="${SIGN_IDENTITY:-}"

# This assumes a standard install in the user's home directory
MACDEPLOYQT="$HOME/Qt/$VERSION/macos/bin/macdeployqt"
APP="$OUTDIR/Phonometrica.app"
HERE="${0:A:h}"

# The oldest macOS that a binary runs on, as an integer (13.3 gives 1303)
min_macos() {
    otool -l "$1" | awk '/minos/ { split($2, v, "."); n = v[1] * 100 + v[2]; if (n > max) max = n } END { print max + 0 }'
}

# The application does not start if one of its libraries needs a newer macOS than its own, which this computer does not
# show: this happens with the libraries of Homebrew (see build_audio_libs.sh).
TARGET=$(min_macos "$APP/Contents/MacOS/Phonometrica")
echo "Oldest supported version of macOS: $((TARGET / 100)).$((TARGET % 100))"
TOO_RECENT=()
while IFS= read -r -d '' file; do
    if (( $(min_macos "$file") > TARGET )); then
        TOO_RECENT+=("${file:t}")
    fi
done < <(find "$APP/Contents/Frameworks" "$APP/Contents/PlugIns" -type f \( -name '*.dylib' -o -perm +111 \) -print0)
if (( ${#TOO_RECENT} > 0 )); then
    echo "These libraries need a newer macOS than the application: ${(j:, :)TOO_RECENT}" >&2
    echo "Build them with packaging/macos/build_audio_libs.sh (see BUILD.md)" >&2
    exit 1
fi

if [[ -z "$SIGN_IDENTITY" ]]; then
    $MACDEPLOYQT $APP -dmg
    exit $?
fi

set -e

# Qt's libraries and plugins, signed with the hardened runtime and a timestamp, which notarization requires.
$MACDEPLOYQT $APP -sign-for-notarization="$SIGN_IDENTITY"

# The application itself is signed again, with its entitlements: macdeployqt has no option for them, and without the
# audio-input entitlement the hardened runtime refuses the microphone (Speech > Record sound records silence).
codesign --force --options runtime --timestamp --entitlements "$HERE/entitlements.plist" \
    --sign "$SIGN_IDENTITY" $APP
codesign --verify --deep --strict --verbose=2 $APP
codesign --display --entitlements - $APP

# The disk image is made after the signature, so that it contains the signed application.
DMG="$OUTDIR/Phonometrica.dmg"
hdiutil create -volname Phonometrica -srcfolder $APP -ov -format UDZO $DMG
codesign --timestamp --sign "$SIGN_IDENTITY" $DMG

# Left to do by hand, with a keychain profile made once by `xcrun notarytool store-credentials`:
#   xcrun notarytool submit $DMG --keychain-profile <profile> --wait
#   xcrun stapler staple $DMG
echo "Signed: $DMG (not notarized yet: see the end of this script)"
