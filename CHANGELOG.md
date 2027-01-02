# Changelog

All notable changes to Waddle for Omarchy are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

## [0.3.0] - 2027-01-02

### Added

- Waddle follows your Omarchy theme, light or dark, along with its font, text size and window corners. Changes apply at once, without a restart.
- Press `?` for a list of every keyboard shortcut. `/` finds, `Q` quits, `F10` opens the menu and `Ctrl+,` opens Preferences.
- A window with no document lists your recent files.
- In-place rich text boxes: click an existing text box with the Text Box tool (or double-click in Select mode) to edit it directly on the page, move and resize it with eight handles and a grip tab, pick Helvetica, Times or Courier (rendered with MuPDF's built-in Base14 fonts and matching line breaks), choose basic colours in one click, and apply bold (`Ctrl+B`), italic (`Ctrl+I`), underline (`Ctrl+U`), bulleted lists and numbered lists saved as standard PDF rich text (`/RC` and `/DS`).
- Contextual `#textBar` header controls that appear only while the Text Box tool or a text box is active, fit half-screen tiled windows even at large Omarchy text sizes, and keep normal reading uncluttered.
- Spatial and cross-page text selection and markup (including text lines in scanned and 90°-turned scanned pages), live WYSIWYG markup preview while dragging, right-click **Highlight**, **Underline** and **Strike Out** on selected text, and a themed floating bar when clicking a mark to recolour or remove it.
- Real-time smoothed pen drawing with dirty-rect repaints and flicker-free annotation handoff using split page and annotation display lists (including themed dark-page tinting).
- `bin/build` and `bin/test` wrappers matching the Omarchy app convention, Omarchy GitHub release workflow and packaging scripts (`packaging/package-release.sh`, `set-version.sh`, `check-version.sh`, `write-notices.sh`), `-Wall -Wextra` compiler warnings, license installation rules, and `application/x-mobipocket-ebook` in the desktop entry.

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
- PDFs with `/ActualText` replacement text at the start of a page no longer crash MuPDF 1.26.
- Reloading a document preserves expanded outline entries, selection and scroll position.
- Pending recent-mark overlays clear on document reload and undo, and embedded rich-text fonts stay valid across undo/redo.

## [0.2.3] - 2026-12-26

The Linux app of [Waddle 0.2.3](https://github.com/moeMohammad/waddle/blob/main/CHANGELOG.md), which this project started from.
