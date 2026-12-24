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
