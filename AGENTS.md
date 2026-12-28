# AGENTS.md — Waddle for Omarchy

Waddle is a Wayland-native PDF reader for [Omarchy](https://omarchy.org): C++20, Qt 6 Widgets, and static MuPDF 1.26. It follows Omarchy's theme, font, text size, and window corners live. The owner uses the installed build (`~/.local/bin/waddle`) daily; a change is only done once it is built, tested, visually checked when UI changes, and reinstalled.

It started as the Linux app of [moeMohammad/waddle](https://github.com/moeMohammad/waddle). The two repositories are separate: don't mirror changes there unless asked, but keep PDF annotations and Markdown export compatible with [docs/file-format.md](docs/file-format.md).

## Hard Safety Rules

- **Only Omarchy.** Don't add support for other desktops, distributions, or package formats.
- **Never kill a running Waddle** (`pgrep -a waddle`). It may hold unsaved annotations. Installing over the binary is safe; tell the user to quit (`Ctrl+Q`) and reopen it.
- **Never touch user data, real settings, or Omarchy's files.** Never write to user PDFs, `~/.config/Waddle/Waddle.conf`, `~/.config/omarchy/`, or `/usr/share/omarchy/`. Don't run `xdg-mime default` unless asked.
- **Never launch `./build/waddle` directly on the live desktop.** Its single-instance socket (`$XDG_RUNTIME_DIR/waddle-$USER.sock`) forwards files into the user's running window (polluting real recent files/session), or it opens a blocking GUI window that never exits. Use `omarchy agent look app` offscreen instead.
- **Never delete `third_party/`.** It's gitignored; rebuilding static MuPDF takes minutes and requires network access.
- **No passwordless `sudo` or raw `pacman -S`.** If a system package is needed, ask the user to run `omarchy pkg add <pkg>`.
- **Check dependency licenses before adding anything.** Waddle is `AGPL-3.0-or-later`; verify compatibility and update `THIRD_PARTY_NOTICES.md` in the same change.
- **Git discipline.** Never commit or push unless the user asks. Keep commits atomic with short, imperative messages, and add no co-author or "generated with" lines to commits or pull requests.

## Commands

| Task | Command |
|---|---|
| Build (`build/`, `-Wall -Wextra`) | `./bin/build` (set `WADDLE_MUPDF_DIR` in worktrees to reuse an existing MuPDF tree) |
| Full test suite (offscreen) | `./bin/test` (passes args to `ctest --no-tests=error`, e.g. `./bin/test -V` or `./bin/test -R fractional_scale`) |
| Focused test slot(s) | `QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= ./build/waddle_tests <slot> >/tmp/waddle-test.log 2>&1` |
| Visual check (offscreen) | `omarchy agent look app --theme catppuccin-latte --size 590x660 --keys "Ctrl+F" --out /tmp/look.png -- ./build/waddle /tmp/sample.pdf` |
| Release build & install (`~/.local`) | `./packaging/install-local.sh` |
| Validate `.desktop` & metainfo | `desktop-file-validate build-release/io.github.moeMohammad.Waddle.desktop && appstreamcli validate --no-net data/io.github.moeMohammad.Waddle.metainfo.xml` |
| Regenerate PNG icons (after SVG edit) | `./packaging/make-icons.sh` |
| Check for running instance | `pgrep -a waddle` |
| Show `qDebug`/`qInfo` off-TTY | Prefix commands with `QT_FORCE_STDERR_LOGGING=1` |

Test and capture notes:
- `./bin/test` isolates and cleans test settings automatically. When invoking `./build/waddle_tests` directly, always clear `QT_QPA_PLATFORMTHEME=` (Omarchy's `qtengine` crashes `saveAsksBeforeReplacingNewerFile` offscreen), redirect output to `/tmp/` instead of piping through `head`/`tail`/`grep`, and give parallel test runs distinct `HOME` and `XDG_RUNTIME_DIR`.
- `src/main.cpp` auto-clears `QT_QPA_PLATFORMTHEME` and aligns `XDG_CONFIG_HOME` to `$HOME/.config` when `OMARCHY_LOOK_SCREENSHOT` runs offscreen, so `omarchy agent look app` works without env prefixes and never leaks `~/.config`. Always save screenshots and logs under `/tmp/`, never in the repo root.

## Read Before Editing

| Changing | Read first |
|---|---|
| Any C++, UI, render, save, reload, or theme code | [docs/architecture.md](docs/architecture.md) (required before code changes) |
| PDF annotations or Markdown export | [docs/file-format.md](docs/file-format.md) |
| Adding or removing `.cpp` files | Register in `add_library(waddle_core …)` in [CMakeLists.txt](CMakeLists.txt) |
| Open work or manual verification items | [TODO.md](TODO.md) |

## Repository Map

| Path | Role |
|---|---|
| `bin/build`, `bin/test` | Standard Omarchy build and offscreen test entry points |
| `src/main.cpp` | App ID, CLI (`--new-window`, headless `--help`/`--version`), single-instance, `OMARCHY_LOOK_*` offscreen hook |
| `src/app/` | `MainWindow`, `SingleInstance`, `Settings`, `StartPage`, `HelpOverlay`, `AboutDialog`, `PreferencesDialog` |
| `src/omarchy/` | `Theme` (live `colors.toml`, `shell.toml`, `fonts.conf`, Hyprland rounding), `OmarchyStyle`, `Icons` |
| `src/mupdf/` | `MuContext`, `MuError`, `Document` (mutex-guarded MuPDF wrapper), `ReplacementFile` (atomic temp+`fsync`+rename) |
| `src/render/` | `RenderQueue` (async rasterization), `PageCache` (HiDPI/tile LRU + fallback) |
| `src/view/` | `DocumentTab`, `DocumentView`, `SmoothScroller`, `Sidebar`, `AnnotationPane`, `SearchBar` |
| `src/tools/` | `ToolMode`, `SelectionController`, `SearchController`, `AnnotationController`, `AnnotationExport` |
| `src/present/`, `src/print/` | `PresentationWindow` (full-screen + DBus inhibit), `DocumentPrinter`, `PrintDialog` |
| `tests/waddle_tests.cpp` | Offscreen Qt Test suite (generates its own PDFs with `QPdfWriter`) |
| `data/`, `packaging/` | `.desktop.in`, metainfo, SVG/PNG icons, `build-mupdf.sh`, `install-local.sh`, `make-icons.sh` |
| `CMakeLists.txt`, `.github/workflows/ci.yml` | `waddle_core` + `waddle` + `waddle_tests`, Arch Linux CI |

## Engineering Guardrails

- **MuPDF threading & `fz_try`:** Always use per-thread `MuContext::get()`, hold `Document::m_mutex` for document/page/annot/stext access, never `return`/`break` inside `fz_try`, declare objects with destructors before `fz_try`, and mark locals reassigned in `fz_try` as `volatile`.
- **Save & reload safety:** Never simplify away unique temp-file + `fsync` + rename-before-close + reopen + full rewrite after undo/redo/failed save (works around reproduced MuPDF 1.26 bugs). Undoing back to the saved state clears modified status. Missing-file reload watches ancestor directories via events; never poll.
- **Omarchy native look:** React to events, never poll. Take colors, sizes, and corners from `look()` (`px()`, `radius`, `smallRadius()`, `accentForeground()`). Keep layouts fitting a ~590 px half-screen tiled window at every Omarchy text scale (`base-size` 12–18+), and rescale widgets on `StyleChange`.
- **Tests & visual verification:** Add a focused regression test (using `QPdfWriter`, never user PDFs) for logic, rendering, coordinate, save, or theme changes; any test constructing `Theme` must isolate a temp directory, fake `hyprctl`, and local socket, then restore Qt's look. For UI/style/layout changes, capture **and inspect** PNGs with `omarchy agent look app` across a dark theme, a light theme (`--theme catppuccin-latte`), narrow tiled width (`--size 590x660`), larger text size (`base-size = 18`), and affected dialogs (`--keys`).

## Docs & Definition of Done

1. `./bin/build` compiles with zero new `-Wall -Wextra` warnings, and `./bin/test` is all green.
2. UI, theme, or layout changes are visually inspected via `omarchy agent look app` (dark, light, 590 px narrow, larger text size, and touched overlays/dialogs).
3. `./packaging/install-local.sh` succeeded.
4. If `data/` changed, `desktop-file-validate build-release/io.github.moeMohammad.Waddle.desktop` and `appstreamcli validate --no-net data/io.github.moeMohammad.Waddle.metainfo.xml` pass. If the SVG icon changed, `./packaging/make-icons.sh` ran before building.
5. Every affected Markdown file is updated in the same change: user-visible changes go under `## [Unreleased]` in [CHANGELOG.md](CHANGELOG.md), and [TODO.md](TODO.md) drops an item only once done and verified. Change the version in `CMakeLists.txt` and metainfo only when the user asks for a release.
6. Check `pgrep -a waddle`; if an instance predates the install, tell the user to quit and reopen it.
7. Leave no temp files or screenshots in the repo, and don't commit or push unless the user asks.
