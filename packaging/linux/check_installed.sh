#!/bin/bash

# Checks an installed Phonometrica: files, libraries and data. Usage, from any folder:
#
#   packaging/linux/check_installed.sh files     the files that must be there
#   packaging/linux/check_installed.sh script    runs packaging/check_package.phon
#   packaging/linux/check_installed.sh window    opens the main window for a few seconds
#
# PHON_PREFIX is the folder of the installation (/usr by default). The application uses a settings folder of its own,
# which is deleted at the end. The workflow .github/workflows/linux.yml runs this script.

set -eu
cd "$(dirname "$0")/../.."
prefix="${PHON_PREFIX:-/usr}"
data="$prefix/share/phonometrica"

if [ "${1:-}" = files ]; then
    # The plugins of Qt are not libraries of the program: only the dependencies of the package bring them. SVG icons,
    # TIFF export, HTTPS (models, plugins, updates).
    qt="/usr/lib/$(uname -m)-linux-gnu/qt6/plugins"
    status=0
    for file in "$prefix/bin/phonometrica" "$data/docs/index.html" "$data"/models/ggml-silero-*.bin \
        "$data"/espeak-ng-data/{phontab,phonindex,phondata,en_dict,fr_dict} \
        "$prefix/share/applications/phonometrica.desktop" \
        "$prefix/share/metainfo/org.phonometrica.Phonometrica.metainfo.xml" \
        "$prefix/share/icons/hicolor/scalable/apps/org.phonometrica.Phonometrica.svg" \
        "$qt/iconengines/libqsvgicon.so" "$qt/imageformats/libqsvg.so" "$qt/imageformats/libqtiff.so" \
        "$qt/tls/libqopensslbackend.so"; do
        [ -s "$file" ] || { echo "::error title=Missing file::$file"; status=1; }
    done
    if ldd "$prefix/bin/phonometrica" | grep 'not found'; then status=1; fi
    [ "$status" -eq 0 ] && echo "Files: passed"
    exit "$status"
fi

home="$(mktemp -d)"
trap 'rm -rf "$home"' EXIT
export HOME="$home" XDG_CONFIG_HOME="$home/.config" XDG_DATA_HOME="$home/.local/share" XDG_CACHE_HOME="$home/.cache"
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}"

status=0
case "${1:-}" in
script) timeout 120 "$prefix/bin/phonometrica" -r packaging/check_package.phon || status=$? ;;
window) PHON_GUI_SMOKE=5 timeout 120 "$prefix/bin/phonometrica" || status=$? ;;
*) echo "usage: $0 files|script|window" >&2; exit 2 ;;
esac
[ "$status" -eq 0 ] || { echo "::error title=The installed application does not work::$1: exit status $status"; exit 1; }
echo "$1: passed"
