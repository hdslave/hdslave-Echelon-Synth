#!/bin/sh
# Makes the SP-16 release ZIP (sp16plugins SPEC 2.5): the plug-in, its SP-16 guide and the licences of what is in it,
# with nothing for the MPC Sample. Its contents are dragged into the stick's Plugins folder. The ZIP is named after the
# version the plug-in was built with:
#   tools/package-sp16.sh <sp16plugins checkout> [BUILT .clap [OUTPUT FOLDER]]
# writes build/Echelon-<version>-SP-16.zip from build/Echelon-sp16.clap (make sp16).
set -eu

if [ "$#" -lt 1 ] || [ "$#" -gt 3 ]; then
    echo "Usage: $0 <sp16plugins checkout> [built SP-16 .clap [output folder]]" >&2
    exit 2
fi

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
clap=${2:-$repo/build/Echelon-sp16.clap}
out=${3:-$repo/build}
version=$(sed -n 's/^#define ECHELON_SP16_VERSION "\(.*\)"$/\1/p' "$repo/src/params.h")
if [ -z "$version" ] || [ ! -f "$clap" ] || ! LC_ALL=C grep -aqF "$version" "$clap"; then
    echo "$clap is not a build of Echelon $version (make sp16)" >&2
    exit 1
fi
if LC_ALL=C grep -aqE 'melodee|sample\.screen|pad_layout' "$clap"; then
    echo "$clap carries what only the MPC edition uses: build it with -DECHELON_SP16 (make sp16)" >&2
    exit 1
fi

guide=$repo/docs/control-guides/sp16/README.md
if ! grep -qF "**$version**" "$guide"; then
    echo "docs/control-guides/sp16/README.md is not the guide for $version" >&2
    exit 1
fi

stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
trap 'exit 1' HUP INT TERM
mkdir -p "$stage/docs/licenses"

cp "$clap" "$stage/Echelon.clap"
cp "$guide" "$stage/docs/"
# The notices of what this build holds: the MPC page's SDK is not in it.
sed -e '/^| Melodee /d' -e 's|(third_party/clap/LICENSE)|(licenses/MIT-CLAP.txt)|' "$repo/THIRD_PARTY.md" > "$stage/docs/THIRD_PARTY.md"
cp "$repo"/licenses/*.txt "$stage/docs/licenses/"
cp "$repo/LICENSE.txt" "$stage/docs/licenses/LICENSE-hdslave-plugin.txt"
cp "$repo/third_party/clap/LICENSE" "$stage/docs/licenses/MIT-CLAP.txt"

sh "$1/template/package.sh" "$stage/Echelon.clap" "$stage/docs" "$out/Echelon-$version-SP-16.zip"
