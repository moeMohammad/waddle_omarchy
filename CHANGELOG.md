# Changelog

All notable changes to Waddle for Omarchy are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added

- Waddle follows your Omarchy theme, light or dark, along with its font, text size and window corners. Changes apply at once, without a restart.
- Press `?` for a list of every keyboard shortcut. `/` finds, `Q` quits, `F10` opens the menu and `Ctrl+,` opens Preferences.
- A window with no document lists your recent files.
- `bin/build` and `bin/test` wrappers matching the Omarchy app convention, `-Wall -Wextra` compiler warnings, license installation rules, and `application/x-mobipocket-ebook` in the desktop entry.

### Changed

- One compact header replaces the menu bar, toolbar and status bar, and the tab bar shows only with two or more tabs. The header folds to fit a window tiled to half the screen.
- Dark pages use the theme's background and text colors instead of black and white.
- Go to Page types straight into the page number in the header.
- Window corner rounding (`decoration:rounding`) now applies to menus, tabs, tooltips, combo popups and the presentation overlay, and live Omarchy text-size changes rescale the header, sidebar, start page, search bar, shortcuts overlay, print dialog and secondary dialogs without clipping.
- Undoing back to the last saved state clears the unsaved indicator (`• `), saves write to a unique temporary file flushed with `fsync` before atomic rename, and Markdown export refuses non-atomic direct-write fallback.
- Watching a deleted file for reappearance uses event-driven ancestor directory watches instead of polling on a timer.
- The shortcuts overlay (`?`) uses a theme-aware scrim, balanced columns, includes `Alt+1..9`, `Delete`/`Backspace`, `Escape` and `Ctrl/Super+Wheel`, and lets `Ctrl+Q` quit directly.

### Removed

- The update check. To update, pull and run `./packaging/install-local.sh` again.
- The Fedora, Debian and AppImage packages.

### Fixed

- Fit Width no longer leaves a horizontal scroll bar.
- Half-width tiling (~590 px) is no longer forced wider by the header's minimum width at default or enlarged Omarchy text sizes, and the sidebar's Annotations tab is no longer clipped at larger text sizes.
- Non-scalable bitmap monospace fonts (such as Terminus) fall back to a scalable monospace font instead of rendering blank UI text, and newly installed fonts and concurrent font switches apply live.
- Switching Omarchy themes no longer flashes a dark fallback palette mid-swap, and CRLF or legacy-alias `colors.toml` files parse reliably.
- Empty windows show "Waddle" in the header on startup, inline text-box placeholders stay readable in dark themes, and the presentation page overlay sizes its font cleanly.
- Running `waddle --help` or `waddle --version` without a display no longer aborts, and offscreen `omarchy agent look app` captures isolate platform theme and config automatically.

## 0.2.3

The Linux app of [Waddle 0.2.3](https://github.com/moeMohammad/waddle/blob/main/CHANGELOG.md), which this project started from.
