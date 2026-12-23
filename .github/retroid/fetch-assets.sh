#!/bin/sh
# fetch-assets.sh <pin> <dir>: unpack the pinned official nightly's assets/ into <dir>.
#
# The pin's date follows the merged upstream commit. The buildbot drops dated APKs after about
# two weeks, so at each merge keep the file on the fork, then update the pin:
#   curl -fLo official-nightly-DATE.zip https://buildbot.libretro.com/nightly/android/DATE-RetroArch_aarch64.apk
#   sha256sum official-nightly-DATE.zip
#   gh release create assets-DATE official-nightly-DATE.zip --prerelease --title assets-DATE \
#      --notes 'Official nightly APK of DATE, unmodified.'
# A .zip prerelease, so that APK updaters pass it over.
set -eu

pin=$1
dir=$2
date=$(sed -n 's/^date=//p' "$pin")
sum=$(sed -n 's/^sha256=//p' "$pin")
repo=${GITHUB_REPOSITORY:-d3adb5/RetroArch}
file=official-nightly-$date.zip
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

if ! curl -fsSL --retry 3 -o "$tmp/$file" \
      "https://github.com/$repo/releases/download/assets-$date/$file"; then
   echo "::warning::No release assets-$date on $repo yet; trying the buildbot, which expires it."
   curl -fsSL --retry 3 -o "$tmp/$file" \
      "https://buildbot.libretro.com/nightly/android/$date-RetroArch_aarch64.apk"
fi

echo "$sum  $tmp/$file" | sha256sum -c - >/dev/null ||
   { echo "::error::$file does not match the pinned sha256" >&2; exit 1; }
# 'assets*', as a slash before the star reads to CI's path filter as a walk of the samples.
unzip -q "$tmp/$file" 'assets*' -d "$dir"
