# Waddle for Omarchy

[![CI](https://github.com/moeMohammad/waddle_omarchy/actions/workflows/ci.yml/badge.svg)](https://github.com/moeMohammad/waddle_omarchy/actions/workflows/ci.yml)

A fast PDF reader with tabs and annotations that feels at home on [Omarchy](https://omarchy.org). It follows your theme, font, text size and window corners, and changes with them while it's open.

![Waddle with the Tokyo Night theme](docs/screenshot.png)

## Features

- **At home on Omarchy.** One compact header, no menu bar, square or rounded corners like your windows, and the theme's colors everywhere, dark pages included. It fits a window tiled to half a laptop screen. Press `?` for every shortcut.
- **Tabs.** Opening a file from the file manager adds a tab to the running window.
- **Sharp on every monitor**, including fractional scaling. Pages re-render when the window moves to another screen.
- **Viewing.** Continuous, smooth scrolling, one or two pages side by side, fit width, fit page, zoom at the cursor (Ctrl+wheel, Super+wheel or pinch), rotation, dark pages, thumbnails, outline, printed page numbers and clickable links. Links that aren't web or mail addresses ask first.
- **Mouse wheel speed.** Each notch scrolls the same distance, even during a fast roll. **Preferences (`Ctrl+,`) → Mouse wheel speed** adjusts the distance per notch in all open tabs.
- **Navigation.** Back and forward after following a link or jumping to a page, and bookmarks per file.
- **Text.** Spatial and cross-page text selection (including scanned and sideways-scanned pages), copy, right-click markup, and search with highlighted results, optionally matching case or whole words.
- **Annotations.** Highlight, underline, strike-out (live preview while dragging, click a mark to recolour or remove), sticky notes, in-place rich text boxes (Helvetica, Times or Courier, resize handles and grip, bold, italic, underline, bulleted and numbered lists), smoothed freehand pen with stylus pressure and flicker-free handoff, and an eraser, with undo/redo. A sidebar lists them all and exports them to Markdown. They are saved as standard PDF annotations (including `/RC` and `/DS` rich text), so other readers show them too.
- **Presentation mode** on a monitor you choose, with clicker support and black/white screen.
- **Printing** with live print preview right in the print dialog (`Ctrl+P`), Save as PDF, custom page ranges, margins, scaling, grayscale, annotations, and background printer discovery so opening Print never stalls.
- Also opens EPUB, XPS, CBZ, FB2 and MOBI files, read-only.

## Install

Download the latest Omarchy (x86_64) release from [GitHub Releases](https://github.com/moeMohammad/waddle_omarchy/releases), or build from source.

### Prebuilt user install (`~/.local`, no `sudo`)

```bash
tar --zstd -xf waddle-<ver>-omarchy-x86_64.tar.zst
cd waddle-<ver>-omarchy-x86_64
./install.sh
```

Uninstall later with `./install.sh --uninstall`.

### Prebuilt Arch package (`/usr` via `pacman`)

```bash
sudo pacman -U waddle-<ver>-1-x86_64.pkg.tar.zst
```

If you previously installed Waddle into `~/.local`, uninstall that copy first so `~/.local/share/applications/` does not shadow `/usr`.

Prebuilt binaries are built against current Arch `qt6-base` with MuPDF statically linked. If your system has an older Qt 6, run `omarchy update` first or build from source below.

### Build from source

```bash
git clone https://github.com/moeMohammad/waddle_omarchy.git
cd waddle_omarchy
./packaging/install-local.sh
```

This builds MuPDF (a few minutes, the first time only) and Waddle, and installs it to `~/.local`. No root needed.

If something is missing for the build, install it with:

```bash
omarchy pkg add base-devel cmake qt6-base qt6-svg qt6-wayland
```

To update a source install, run `git pull` and `./packaging/install-local.sh` again. To uninstall a source install, run `xargs -d '\n' rm < build-release/install_manifest.txt`.

### After installing

Waddle shows up in the launcher (`Super+Space`) and in "Open With" for PDFs. Your settings stay in `~/.config/Waddle`.

To make Waddle the default PDF viewer:

```bash
xdg-mime default io.github.moeMohammad.Waddle.desktop application/pdf
```

## Shortcuts

| Action | Shortcut |
|---|---|
| Open / Save / Save as | `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` |
| Print | `Ctrl+P` |
| Close tab / Reopen closed tab | `Ctrl+W` / `Ctrl+Shift+T` |
| Next / previous tab, jump to tab | `Ctrl+Tab` / `Ctrl+Shift+Tab`, `Alt+1..9` |
| Every shortcut | `?` or `F1` |
| Menu / preferences | `F10` / `Ctrl+,` |
| Quit | `Q` or `Ctrl+Q` |
| Find / next / previous | `Ctrl+F` or `/`, then `F3` / `Shift+F3` |
| Undo / redo | `Ctrl+Z` / `Ctrl+Shift+Z` |
| Zoom in / out / 100% | `Ctrl+=` / `Ctrl+-` / `Ctrl+0` |
| Zoom at cursor | `Ctrl+wheel` / `Super+wheel` |
| Fit width / fit page | `Ctrl+1` / `Ctrl+2` |
| Rotate right / left | `Ctrl+R` / `Ctrl+Shift+R` |
| Go to page | `Ctrl+G` |
| Back / forward | `Alt+Left` / `Alt+Right` |
| Two pages | `Ctrl+3` |
| Toggle bookmark | `Ctrl+B` |
| Dark pages | `Ctrl+D` |
| Sidebar / full screen | `F4` / `F11` |
| Present from start / current page | `F5` / `Shift+F5` |
| Tools: select, highlight, underline, strike, note, text, pen, eraser | `S` `H` `U` `K` `N` `T` `P` `E` |
| In a text box: bold, italic, underline, finish | `Ctrl+B` / `Ctrl+I` / `Ctrl+U` / `Ctrl+Enter` |
| Delete selected annotation / close box, bar or selection | `Delete` or `Backspace` / `Escape` |

In Select mode, click an annotation to select it, double-click a text box to edit it, drag to move it, or press `Delete` to remove it. Click a highlight, underline or strike-out to recolour or remove it; click a sticky note to edit it.

## Saving

Saving writes a unique temporary file next to the original, flushes it to disk, and atomically renames it over the original. Saves are incremental unless you used undo or redo since the last save. In that case Waddle rewrites the whole file, working around a MuPDF 1.26 issue with incremental saves after redo. Undo history resets after each save, and undoing back to the saved state clears the unsaved indicator.

## Development

```bash
./bin/build
./build/waddle file.pdf
./bin/test
```

`./bin/build` downloads and builds static MuPDF the first time (or reuses `WADDLE_MUPDF_DIR` if set) and compiles `build/waddle`. `./bin/test` builds and runs the offscreen Qt Test suite (pass `-V` for verbose output).

[docs/architecture.md](docs/architecture.md) explains the threading model, render pipeline, HiDPI handling, saving and the Omarchy look. Coding agents start with [AGENTS.md](AGENTS.md).

## Other systems

For macOS, Windows and other Linux desktops, see [Waddle](https://github.com/moeMohammad/waddle). PDFs annotated in one open correctly in the others.

## License

Copyright © 2026 Mohammad Mohammad. Licensed under AGPL-3.0-or-later (see [LICENSE](LICENSE)), because MuPDF is AGPL. [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) lists what Waddle uses: MuPDF © Artifex Software, Qt (LGPL-3.0), and code and icons from Omarchy's Omacut and Folio (MIT). Waddle isn't part of Omarchy.
