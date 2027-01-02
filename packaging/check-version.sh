#!/usr/bin/env bash
# Checks that CMakeLists.txt and the newest <release> in the metainfo agree on
# the version, and when given a tag (--tag vX.Y.Z or vX.Y.Z), checks that the
# tag matches and CHANGELOG.md has a non-empty "## [X.Y.Z]" section.
# Prints the verified version (without "v").
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

usage() {
  echo "usage: $0 [--tag vX.Y.Z | vX.Y.Z | X.Y.Z]" >&2
  exit 2
}

want=""
check_changelog=0

while (($# > 0)); do
  case "$1" in
    --tag)
      [[ -z "$want" ]] || usage
      (($# >= 2)) || usage
      tag="$2"
      shift 2
      if [[ ! "$tag" =~ ^v([0-9]+\.[0-9]+\.[0-9]+)$ ]]; then
        echo "Invalid release tag '$tag': expected vMAJOR.MINOR.PATCH" >&2
        exit 1
      fi
      want="${BASH_REMATCH[1]}"
      check_changelog=1
      ;;
    -h|--help)
      usage
      ;;
    -*)
      usage
      ;;
    *)
      [[ -z "$want" ]] || usage
      arg="$1"
      shift
      if [[ "$arg" =~ ^v([0-9]+\.[0-9]+\.[0-9]+)$ ]]; then
        want="${BASH_REMATCH[1]}"
        check_changelog=1
      elif [[ "$arg" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
        want="$arg"
      else
        echo "Invalid version or tag '$arg': expected MAJOR.MINOR.PATCH or vMAJOR.MINOR.PATCH" >&2
        exit 1
      fi
      ;;
  esac
done

cmake_ver=$(grep -oP '^project\(waddle VERSION \K[0-9]+\.[0-9]+\.[0-9]+' CMakeLists.txt | head -n 1 || true)
metainfo_ver=$(grep -oP '<release version="\K[0-9]+\.[0-9]+\.[0-9]+' data/io.github.moeMohammad.Waddle.metainfo.xml | head -n 1 || true)

if [[ -z "$cmake_ver" ]]; then
  echo "Could not read project(waddle VERSION ...) from CMakeLists.txt" >&2
  exit 1
fi
if [[ -z "$metainfo_ver" ]]; then
  echo "Could not read newest <release version=\"...\"> from data/io.github.moeMohammad.Waddle.metainfo.xml" >&2
  exit 1
fi

expected=${want:-$cmake_ver}
ok=1

if [[ "$cmake_ver" != "$expected" ]]; then
  echo "Version mismatch: CMakeLists.txt has $cmake_ver, expected $expected" >&2
  ok=0
fi
if [[ "$metainfo_ver" != "$expected" ]]; then
  echo "Version mismatch: metainfo (newest <release>) has $metainfo_ver, expected $expected" >&2
  ok=0
fi

if (( ! ok )); then
  echo "Fix with: ./packaging/set-version.sh $expected" >&2
  exit 1
fi

if (( check_changelog )); then
  notes=$(awk -v v="$expected" '
    index($0, "## [" v "]") == 1 { on = 1; next }
    on && /^## / { exit }
    on
  ' CHANGELOG.md)
  if [[ -z "${notes//[[:space:]]/}" ]]; then
    echo "CHANGELOG.md has no non-empty '## [$expected]' section" >&2
    exit 1
  fi
fi

echo "$expected"
