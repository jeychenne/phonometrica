#!/usr/bin/env bash
# Adds a package to the draft release of a version tag, and creates the draft if there is none. A release that is already
# published is never changed: this is a failure only if the package is missing from it. The applications of macOS and
# Windows are signed first, and added by hand.
#
#     add-to-release.sh <tag> <file>
#
# Needs GH_TOKEN and GH_REPO.
set -euo pipefail

tag="${1:?tag}"
file="${2:?file}"
name="$(basename "$file")"
[ -f "$file" ] || { echo "::error title=No package::$file was not found"; exit 1; }

draft="$(gh release view "$tag" --json isDraft --jq .isDraft 2>/dev/null || echo none)"
case "$draft" in
none)
    gh release create "$tag" --draft --verify-tag --title "Phonometrica ${tag#v}" --notes ""
    ;;
true) ;;
*)
    if gh release view "$tag" --json assets --jq '.assets[].name' | grep -qxF "$name"; then
        echo "::notice title=Release already published::$tag already has $name, which was not replaced"
        exit 0
    fi
    echo "::error title=Release already published::$name was not added to the release $tag, which does not have it"
    exit 1
    ;;
esac
gh release upload "$tag" "$file" --clobber
echo "- $name is in the draft release $tag" >> "$GITHUB_STEP_SUMMARY"
