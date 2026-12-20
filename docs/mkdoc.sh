#!/bin/bash

# Builds the documentation, to look at it. Needs the packages of requirements.txt.
#
#   ./mkdoc.sh            the help installed with the application, in _build/html (CMake also builds it)
#   ./mkdoc.sh website    the website and its documentation, in ../website/_site

set -e
cd "$(dirname "$0")"

if [ "$1" = "website" ] ; then
    python3 ../website/build.py
else
    sphinx-build -q -b html -d _build/doctrees . _build/html
    echo "docs/_build/html/index.html"
fi
