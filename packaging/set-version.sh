#!/usr/bin/env bash
# Sets the release version in CMakeLists.txt and data/io.github.moeMohammad.Waddle.metainfo.xml:
#   ./packaging/set-version.sh 0.3.0 [YYYY-MM-DD]
# Verifies agreement with packaging/check-version.sh afterwards.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

V=${1:-}
D=${2:-$(date -u +%F)}

if [[ ! "$V" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || (($# > 2)); then
  echo "usage: $0 MAJOR.MINOR.PATCH [YYYY-MM-DD]" >&2
  exit 2
fi
if [[ ! "$D" =~ ^[0-9]{4}-[0-9]{2}-[0-9]{2}$ ]]; then
  echo "Invalid date '$D': expected YYYY-MM-DD" >&2
  exit 2
fi

METAINFO=data/io.github.moeMohammad.Waddle.metainfo.xml
V_RE=${V//./\\.}

sed -i -E "s/^project\(waddle VERSION [0-9]+\.[0-9]+\.[0-9]+/project(waddle VERSION $V/" CMakeLists.txt

if grep -qF "<release version=\"$V\"" "$METAINFO"; then
  sed -i -E "s|(<release version=\"$V_RE\" date=\")[0-9-]+\"|\1$D\"|" "$METAINFO"
else
  sed -i -E "s|^([[:space:]]*)<releases>|&\n\1  <release version=\"$V\" date=\"$D\"/>|" "$METAINFO"
fi

"$ROOT/packaging/check-version.sh" "$V"
