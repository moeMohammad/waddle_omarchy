#!/usr/bin/env bash
# Builds a Release Waddle binary for Omarchy (Arch Linux x86_64), validates the
# desktop entry and metainfo, smoke-tests headless CLI flags, and packages:
#   <out-dir>/waddle-<ver>-omarchy-x86_64.tar.zst   (relocatable ~/.local bundle + install.sh)
#   <out-dir>/waddle-<ver>-1-x86_64.pkg.tar.zst     (native Arch pacman package, unless --no-pkg)
#
# Honors WADDLE_MUPDF_DIR to reuse an already-built static MuPDF tree.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT_DIR="$ROOT/dist"
BUILD_DIR="$ROOT/build-release"
BUILD_PKG=1
APP_ID="io.github.moeMohammad.Waddle"

usage() {
  cat >&2 <<EOF
usage: $0 [--out-dir DIR] [--build-dir DIR] [--no-pkg]
EOF
  exit 2
}

while (($# > 0)); do
  case "$1" in
    --out-dir)
      (($# >= 2)) || usage
      OUT_DIR=$2
      shift 2
      ;;
    --build-dir)
      (($# >= 2)) || usage
      BUILD_DIR=$2
      shift 2
      ;;
    --no-pkg)
      BUILD_PKG=0
      shift
      ;;
    -h|--help)
      usage
      ;;
    *)
      usage
      ;;
  esac
done

abs_path() {
  local p=$1
  if [[ "$p" = /* ]]; then
    printf '%s\n' "$p"
  else
    printf '%s/%s\n' "$PWD" "$p"
  fi
}

OUT_DIR=$(abs_path "$OUT_DIR")
BUILD_DIR=$(abs_path "$BUILD_DIR")
MUPDF_DIR=$(abs_path "${WADDLE_MUPDF_DIR:-$ROOT/third_party/mupdf}")

if [[ ! -f "$MUPDF_DIR/build/release/libmupdf.a" ]]; then
  if [[ -n ${WADDLE_MUPDF_DIR:-} ]]; then
    echo "MuPDF library not found in WADDLE_MUPDF_DIR=$MUPDF_DIR" >&2
    exit 1
  fi
  "$ROOT/packaging/build-mupdf.sh"
fi

if (( BUILD_PKG )) && [[ "$(id -u)" -eq 0 ]]; then
  echo "Refusing to run makepkg as root; run as a normal user or pass --no-pkg" >&2
  exit 1
fi

VERSION=$("$ROOT/packaging/check-version.sh")
echo "Packaging Waddle for Omarchy $VERSION (Arch Linux x86_64)"

WORK_DIR=$(mktemp -d "${TMPDIR:-/tmp}/waddle-release.XXXXXX")
trap 'rm -rf "$WORK_DIR"' EXIT

# --- Build Release -------------------------------------------------------
cmake -S "$ROOT" -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  -DWADDLE_BUILD_TESTS=OFF \
  -DWADDLE_MUPDF_DIR="$MUPDF_DIR"
cmake --build "$BUILD_DIR" -j"$(nproc)"

# --- Headless CLI smoke test --------------------------------------------
SMOKE_HOME="$WORK_DIR/smoke-home"
mkdir -p "$SMOKE_HOME/.config" "$SMOKE_HOME/run"
chmod 700 "$SMOKE_HOME/run"

ver_out=$(HOME="$SMOKE_HOME" XDG_CONFIG_HOME="$SMOKE_HOME/.config" XDG_RUNTIME_DIR="$SMOKE_HOME/run" \
  "$BUILD_DIR/waddle" --version)
echo "Smoke test (--version): $ver_out"
if [[ "$ver_out" != *"$VERSION"* ]]; then
  echo "Expected --version output to contain $VERSION, got: $ver_out" >&2
  exit 1
fi

help_out=$(HOME="$SMOKE_HOME" XDG_CONFIG_HOME="$SMOKE_HOME/.config" XDG_RUNTIME_DIR="$SMOKE_HOME/run" \
  "$BUILD_DIR/waddle" --help)
if [[ "$help_out" != *"--new-window"* ]]; then
  echo "Expected --help output to mention --new-window" >&2
  exit 1
fi

# --- Validate desktop entry & AppStream metainfo ------------------------
desktop-file-validate "$BUILD_DIR/${APP_ID}.desktop"
appstreamcli validate --no-net "$ROOT/data/${APP_ID}.metainfo.xml"

# --- Stage /usr tree (stripped binary + full AGPL notices) --------------
STAGE_ROOT="$WORK_DIR/stage"
DESTDIR="$STAGE_ROOT" cmake --install "$BUILD_DIR"
strip "$STAGE_ROOT/usr/bin/waddle"
chmod 755 "$STAGE_ROOT/usr/bin/waddle"
WADDLE_MUPDF_DIR="$MUPDF_DIR" "$ROOT/packaging/write-notices.sh" \
  "$STAGE_ROOT/usr/share/licenses/waddle" "$VERSION"

mkdir -p "$OUT_DIR"

# --- 1. Relocatable Omarchy tarball (.tar.zst) --------------------------
BUNDLE_NAME="waddle-${VERSION}-omarchy-x86_64"
TAR_STAGE="$WORK_DIR/tar"
BUNDLE_DIR="$TAR_STAGE/$BUNDLE_NAME"
mkdir -p "$BUNDLE_DIR/bin" "$BUNDLE_DIR/share/applications" "$BUNDLE_DIR/share/metainfo"

install -m 755 "$STAGE_ROOT/usr/bin/waddle" "$BUNDLE_DIR/bin/waddle"
install -m 644 "$ROOT/data/${APP_ID}.desktop.in" \
  "$BUNDLE_DIR/share/applications/${APP_ID}.desktop.in"
install -m 644 "$STAGE_ROOT/usr/share/metainfo/${APP_ID}.metainfo.xml" \
  "$BUNDLE_DIR/share/metainfo/${APP_ID}.metainfo.xml"
cp -a "$STAGE_ROOT/usr/share/icons" "$BUNDLE_DIR/share/icons"
cp -a "$STAGE_ROOT/usr/share/licenses" "$BUNDLE_DIR/share/licenses"

cat > "$BUNDLE_DIR/install.sh" <<'INSTALL_EOF'
#!/usr/bin/env bash
# Installs (or uninstalls) this prebuilt Waddle bundle for Omarchy.
# Defaults to PREFIX="$HOME/.local" (no root required).
set -euo pipefail
shopt -u patsub_replacement 2>/dev/null || true

SRC_DIR=$(cd "$(dirname "$0")" && pwd)
APP_ID="io.github.moeMohammad.Waddle"
PREFIX=${PREFIX-$HOME/.local}
UNINSTALL=0

usage() {
  cat >&2 <<EOF
usage: $0 [--prefix DIR] [--uninstall]

Options:
  --prefix DIR   Install prefix (default: \$PREFIX or \$HOME/.local)
  --uninstall    Remove files previously installed to the prefix
EOF
  exit 2
}

while (($# > 0)); do
  case "$1" in
    --prefix)
      (($# >= 2)) || usage
      PREFIX=$2
      shift 2
      ;;
    --uninstall)
      UNINSTALL=1
      shift
      ;;
    -h|--help)
      usage
      ;;
    *)
      usage
      ;;
  esac
done

# Validate and canonicalize PREFIX so desktop Exec=/TryExec= are clean absolute paths.
if [[ -z "$PREFIX" ]]; then
  echo "Error: install prefix cannot be empty" >&2
  exit 2
fi
if [[ "$PREFIX" == *$'\n'* || "$PREFIX" == *$'\r'* ]]; then
  echo "Error: install prefix cannot contain newlines" >&2
  exit 2
fi
if command -v realpath >/dev/null 2>&1; then
  PREFIX=$(realpath -m -- "$PREFIX")
else
  [[ "$PREFIX" == /* ]] || PREFIX="$PWD/$PREFIX"
  while [[ "$PREFIX" == */ && "$PREFIX" != "/" ]]; do
    PREFIX=${PREFIX%/}
  done
fi
if [[ -z "$PREFIX" || "$PREFIX" == "/" ]]; then
  echo "Error: refusing to use '/' as install prefix" >&2
  exit 2
fi

MANIFEST="$PREFIX/share/waddle/install_manifest.txt"

escape_desktop_string() {
  local s=$1
  local bs='\' bs2='\\' tab_esc='\t'
  s=${s//"$bs"/"$bs2"}
  s=${s//$'\t'/"$tab_esc"}
  printf '%s' "$s"
}

escape_desktop_exec_arg() {
  local s=$1
  local bs='\' bs4='\\\\' dq='"' dq_esc='\\"' bt='`' bt_esc='\\`' dol='$' dol_esc='\\$' tab_esc='\t'
  local reserved='[[:space:]"'\''<>~|&;$*?#()`\]'
  s=${s//%/%%}
  if [[ "$s" =~ $reserved ]]; then
    s=${s//"$bs"/"$bs4"}
    s=${s//"$dq"/"$dq_esc"}
    s=${s//"$bt"/"$bt_esc"}
    s=${s//"$dol"/"$dol_esc"}
    s=${s//$'\t'/"$tab_esc"}
    printf '"%s"' "$s"
  else
    printf '%s' "$s"
  fi
}

refresh_caches() {
  if [[ -d "$PREFIX/share/applications" ]] && command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$PREFIX/share/applications" 2>/dev/null || true
  fi
  if [[ -d "$PREFIX/share/icons/hicolor" ]] && command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "$PREFIX/share/icons/hicolor" 2>/dev/null || true
  fi
}

if (( UNINSTALL )); then
  if [[ -f "$MANIFEST" ]]; then
    to_remove=()
    while IFS= read -r rel; do
      [[ -n "$rel" ]] || continue
      if [[ "$rel" == /* || "$rel" == ".." || "$rel" == ../* || "$rel" == */.. || "$rel" == */../* ]]; then
        echo "Error: refusing to remove unsafe manifest entry: $rel" >&2
        exit 1
      fi
      target="$PREFIX/$rel"
      if command -v realpath >/dev/null 2>&1; then
        resolved=$(realpath -m -- "$target")
        if [[ "$resolved" != "$PREFIX"/* ]]; then
          echo "Error: refusing to remove path outside prefix: $rel" >&2
          exit 1
        fi
      fi
      to_remove+=("$target")
    done < "$MANIFEST"
    for target in "${to_remove[@]}"; do
      rm -f -- "$target"
    done
    rm -f -- "$MANIFEST"
  else
    rm -f -- \
      "$PREFIX/bin/waddle" \
      "$PREFIX/share/applications/${APP_ID}.desktop" \
      "$PREFIX/share/metainfo/${APP_ID}.metainfo.xml"
    find "$PREFIX/share/icons/hicolor" -type f \
      \( -name "${APP_ID}.png" -o -name "${APP_ID}.svg" \) -delete 2>/dev/null || true
    rm -rf -- "$PREFIX/share/licenses/waddle"
  fi

  # Prune only Waddle-owned directories; never remove shared XDG/system directories.
  if [[ -d "$PREFIX/share/licenses/waddle" ]]; then
    find "$PREFIX/share/licenses/waddle" -depth -type d -empty -delete 2>/dev/null || true
  fi
  rmdir "$PREFIX/share/waddle" 2>/dev/null || true

  refresh_caches
  echo "Uninstalled Waddle from $PREFIX (settings in ~/.config/Waddle were kept)."
  exit 0
fi

# --- Install ------------------------------------------------------------
installed=()

install -Dm755 "$SRC_DIR/bin/waddle" "$PREFIX/bin/waddle"
installed+=("bin/waddle")

# Configure .desktop with properly escaped absolute Exec=/TryExec= for this prefix.
DESKTOP_REL="share/applications/${APP_ID}.desktop"
DESKTOP_DEST="$PREFIX/$DESKTOP_REL"
mkdir -p "$(dirname "$DESKTOP_DEST")"
bin_path="$PREFIX/bin/waddle"
exec_bin=$(escape_desktop_exec_arg "$bin_path")
try_exec_bin=$(escape_desktop_string "$bin_path")
: > "$DESKTOP_DEST"
while IFS= read -r line || [[ -n "$line" ]]; do
  if [[ "$line" == Exec=* ]]; then
    line=${line//@CMAKE_INSTALL_FULL_BINDIR@\/waddle/$exec_bin}
  elif [[ "$line" == TryExec=* ]]; then
    line=${line//@CMAKE_INSTALL_FULL_BINDIR@\/waddle/$try_exec_bin}
  fi
  line=${line//@WADDLE_APP_ID@/$APP_ID}
  printf '%s\n' "$line" >> "$DESKTOP_DEST"
done < "$SRC_DIR/share/applications/${APP_ID}.desktop.in"
chmod 644 "$DESKTOP_DEST"
if command -v desktop-file-validate >/dev/null 2>&1; then
  desktop-file-validate "$DESKTOP_DEST"
fi
installed+=("$DESKTOP_REL")

METAINFO_REL="share/metainfo/${APP_ID}.metainfo.xml"
install -Dm644 "$SRC_DIR/$METAINFO_REL" "$PREFIX/$METAINFO_REL"
installed+=("$METAINFO_REL")

while IFS= read -r -d '' src_file; do
  rel=${src_file#"$SRC_DIR/"}
  dest_file="$PREFIX/$rel"
  install -Dm644 "$src_file" "$dest_file"
  installed+=("$rel")
done < <(find "$SRC_DIR/share/icons" "$SRC_DIR/share/licenses" -type f -print0 | LC_ALL=C sort -z)

mkdir -p "$(dirname "$MANIFEST")"
printf '%s\n' "${installed[@]}" > "$MANIFEST"
chmod 644 "$MANIFEST"

refresh_caches

echo
echo "Installed Waddle to $PREFIX."
echo "If Waddle is running, quit (Ctrl+Q) and reopen it to use the new version."
echo "To make Waddle the default PDF viewer:"
echo "  xdg-mime default ${APP_ID}.desktop application/pdf"
echo "To uninstall later:"
echo "  PREFIX=\"$PREFIX\" ./install.sh --uninstall"
INSTALL_EOF
chmod 755 "$BUNDLE_DIR/install.sh"
bash -n "$BUNDLE_DIR/install.sh"

TAR_OUT="$OUT_DIR/${BUNDLE_NAME}.tar.zst"
tar --sort=name --owner=0 --group=0 --numeric-owner -C "$TAR_STAGE" -cf - "$BUNDLE_NAME" \
  | zstd -T0 -19 -q -f -o "$TAR_OUT"

# --- 2. Native Arch Linux package (.pkg.tar.zst) ------------------------
if (( BUILD_PKG )); then
  PKGBUILD_DIR="$WORK_DIR/pkgbuild"
  mkdir -p "$PKGBUILD_DIR"
  cat > "$PKGBUILD_DIR/PKGBUILD" <<EOF
pkgname=waddle
pkgver=${VERSION}
pkgrel=1
pkgdesc='Fast Wayland-native PDF reader with tabs and annotations for Omarchy'
arch=('x86_64')
url='https://github.com/moeMohammad/waddle_omarchy'
license=('AGPL-3.0-or-later')
depends=('hicolor-icon-theme' 'qt6-base' 'qt6-svg' 'qt6-wayland')
optdepends=('libcups: printing support')
options=('!debug' '!strip')

package() {
  cp -a "\$WADDLE_STAGE_DIR/usr" "\$pkgdir/"
}
EOF
  (
    cd "$PKGBUILD_DIR"
    WADDLE_STAGE_DIR="$STAGE_ROOT" PKGDEST="$OUT_DIR" PKGEXT='.pkg.tar.zst' \
      makepkg -f --nodeps --skipinteg
  )
fi

echo
echo "Release artifacts in $OUT_DIR:"
ls -lh "$OUT_DIR"/waddle-"$VERSION"-*.tar.zst
if command -v pacman >/dev/null 2>&1; then
  qt6_ver=$(pacman -Q qt6-base 2>/dev/null | awk '{print $2}' || true)
  [[ -n "$qt6_ver" ]] && echo "Built against Arch qt6-base $qt6_ver"
fi
