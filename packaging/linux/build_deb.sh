#!/bin/bash

# Builds the Debian package, written next to the source tree (debian/README.md). Usage, from any folder:
#
#   packaging/linux/build_deb.sh

# dpkg-buildpackage needs the root of the source tree, which holds debian/.
cd "$(dirname "$0")/../.." || exit 1
dpkg-buildpackage -us -uc -b
