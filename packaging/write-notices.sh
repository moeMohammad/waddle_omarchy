#!/usr/bin/env bash
# Writes the AGPL and third-party license notices required alongside a built Waddle
# binary into DEST:
#   LICENSE                   Waddle's AGPL-3.0-or-later license
#   THIRD_PARTY_NOTICES.md    summary of components and licenses
#   SOURCE.txt                exact source locations for Waddle and MuPDF
#   mupdf/COPYING             MuPDF's license
#   mupdf/thirdparty/...      notices for libraries bundled inside static MuPDF
#
# Usage: packaging/write-notices.sh DEST VERSION
# Honors WADDLE_MUPDF_DIR (defaults to third_party/mupdf).
set -euo pipefail

if (($# != 2)); then
  echo "usage: $0 DEST VERSION" >&2
  exit 2
fi

ROOT=$(cd "$(dirname "$0")/.." && pwd)
DEST=$1
VERSION=$2
MUPDF_DIR=${WADDLE_MUPDF_DIR:-$ROOT/third_party/mupdf}
MUPDF_VERSION=$(<"$ROOT/mupdf-version.txt")
REPO=https://github.com/moeMohammad/waddle_omarchy

if [[ ! -f "$MUPDF_DIR/COPYING" ]]; then
  echo "MuPDF COPYING file not found in $MUPDF_DIR" >&2
  exit 1
fi

mkdir -p "$DEST"
install -m 644 "$ROOT/LICENSE" "$DEST/LICENSE"
install -m 644 "$ROOT/THIRD_PARTY_NOTICES.md" "$DEST/THIRD_PARTY_NOTICES.md"

cat > "$DEST/SOURCE.txt" <<EOF
Waddle for Omarchy $VERSION is free software under the GNU Affero General Public
License, version 3 or later (see LICENSE). Third-party notices: THIRD_PARTY_NOTICES.md.

Waddle source code for this build:
  $REPO/tree/v$VERSION

MuPDF $MUPDF_VERSION source (statically linked into waddle), attached to the release:
  $REPO/releases/download/v$VERSION/mupdf-$MUPDF_VERSION-source.tar.gz
  https://mupdf.com/downloads/archive/mupdf-$MUPDF_VERSION-source.tar.gz

Qt 6 is dynamically linked from Arch Linux (LGPL-3.0, unmodified).
EOF

rm -rf "$DEST/mupdf"
mkdir -p "$DEST/mupdf/thirdparty"
install -m 644 "$MUPDF_DIR/COPYING" "$DEST/mupdf/COPYING"
if [[ -f "$MUPDF_DIR/thirdparty/README" ]]; then
  install -m 644 "$MUPDF_DIR/thirdparty/README" "$DEST/mupdf/thirdparty/README"
fi

shopt -s nullglob
for lib in "$MUPDF_DIR"/thirdparty/*/; do
  name=$(basename "$lib")
  for f in "$lib"{LICENSE,LICENSE.TXT,LICENSE.txt,COPYING,COPYING.txt,COPYRIGHT,NOTICE,*-license.txt}; do
    [[ -f "$f" ]] || continue
    mkdir -p "$DEST/mupdf/thirdparty/$name"
    install -m 644 "$f" "$DEST/mupdf/thirdparty/$name/$(basename "$f")"
  done
done

# FreeType's LICENSE.TXT is an index pointing to docs/FTL.TXT and docs/GPLv2.TXT.
for f in FTL.TXT GPLv2.TXT; do
  if [[ -f "$MUPDF_DIR/thirdparty/freetype/docs/$f" ]]; then
    mkdir -p "$DEST/mupdf/thirdparty/freetype/docs"
    install -m 644 "$MUPDF_DIR/thirdparty/freetype/docs/$f" \
      "$DEST/mupdf/thirdparty/freetype/docs/$f"
  fi
done

# libjpeg keeps its license text in its README.
if [[ -f "$MUPDF_DIR/thirdparty/libjpeg/README" ]]; then
  mkdir -p "$DEST/mupdf/thirdparty/libjpeg"
  install -m 644 "$MUPDF_DIR/thirdparty/libjpeg/README" "$DEST/mupdf/thirdparty/libjpeg/README"
fi
