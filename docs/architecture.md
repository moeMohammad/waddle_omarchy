# How Waddle works

Read this before changing the code. Waddle is a Wayland-native PDF reader for [Omarchy](https://omarchy.org), written in **C++20 + Qt 6 Widgets + MuPDF 1.26 (C API)**, with tabs, HiDPI rendering, search, text selection, PDF annotations with undo/redo, and a presentation mode. It looks and works like the apps that come with Omarchy and follows its theme (see [Omarchy look](#omarchy-look)).

The owner uses the installed build every day as their PDF viewer. **Any change you make is only "done" once it's rebuilt, tested, visually verified when UI changes, and reinstalled on this machine** (see [Rebuild & install](#rebuild--install-do-this-after-every-change)).

What gets written into PDFs is in [file-format.md](file-format.md). Day-to-day agent rules and quick commands are in [AGENTS.md](../AGENTS.md).

---

## Environment & build facts (read first)

- **Target:** Omarchy (Arch Linux, Hyprland on **Wayland**). The UI must fit a ~590 px half-screen tiled window across fractional display scales (e.g. 1.25–1.6×) and Omarchy text sizes (`base-size` 12–18+).
- **No passwordless `sudo`.** Don't run `pacman -S`. If a system package is truly needed, ask the user to run `omarchy pkg add <pkg>`. Otherwise use rootless workarounds.
- **MuPDF:** 1.26.11 is built as **static** libraries in `third_party/mupdf/` (see `packaging/build-mupdf.sh`). The binary has no runtime MuPDF dependency, so an Arch update of MuPDF can't break it. Set `WADDLE_MUPDF_DIR` (env var for `bin/build`, or `-DWADDLE_MUPDF_DIR=...` for CMake) to reuse an already-built MuPDF tree in worktrees or packaging builds.
- **`third_party/` is gitignored.** Never delete it. Rebuilding it costs minutes and needs network access.
- **Compiler warnings:** `CMakeLists.txt` enables `-Wall -Wextra` on `waddle_core`, `waddle`, and `waddle_tests`. Keep every build warning-free.
- **Install location:** `~/.local/bin/waddle`, plus the `.desktop` file, icons, metainfo, and licenses (`LICENSE`, `THIRD_PARTY_NOTICES.md`) under `~/.local/share`. The `.desktop` `Exec=` uses an absolute path, generated from `data/*.desktop.in` at configure time.
- **App ID:** `io.github.moeMohammad.Waddle`. It must match across the `.desktop` file name, the icon names, `setDesktopFileName()` (via the `WADDLE_APP_ID` compile definition), and the metainfo.
- **Qt platform theme:** Omarchy sets `QT_QPA_PLATFORMTHEME=qtengine`, which gives `QFileDialog` the desktop's own file chooser (Folio, through the portal). Offscreen tests need Qt's dialogs, so `ctest` and `./bin/test` clear `QT_QPA_PLATFORMTHEME`. Do the same when invoking `./build/waddle_tests` by hand, or it crashes in `saveAsksBeforeReplacingNewerFile`.
- **Headless CLI & logging:** `src/main.cpp` forces `QT_QPA_PLATFORM=offscreen` and `QT_QPA_PLATFORMTHEME=generic` before constructing `QApplication` for `-h`/`--help`/`-v`/`--version`, so help and version flags work without a display. Qt sends `qDebug`/`qInfo` to the journal when stderr isn't a TTY; run with `QT_FORCE_STDERR_LOGGING=1` to see output. A healthy desktop start prints `Platform: "wayland"`.

---

## Rebuild & install (do this after every change)

```bash
# Run from the repository root

# 1. Build (build/, RelWithDebInfo, -Wall -Wextra) and run all offscreen tests
./bin/test

# 2. Release build + install to ~/.local + refresh the desktop and icon caches
./packaging/install-local.sh
```

`./bin/build` ensures static MuPDF is built (fast no-op when already present, and honors `WADDLE_MUPDF_DIR`) and builds `build/`. `./bin/test` runs `./bin/build`, then runs `ctest --test-dir build --output-on-failure --no-tests=error` offscreen with `QT_QPA_PLATFORMTHEME=` cleared and isolated test settings; extra arguments go straight to `ctest` (e.g. `./bin/test -V`, `./bin/test -R fractional_scale`).

`./packaging/install-local.sh` builds `build-release/` (Release, prefix `~/.local`, tests off), installs, and runs `update-desktop-database` and `gtk-update-icon-cache`. The first MuPDF build takes a few minutes and normal rebuilds take seconds, so allow at least 10 minutes for a cold build from scratch.

**Then make sure the user actually gets the new binary.** Waddle is single-instance: a new launch hands its files to the *running* process over a local socket and exits. If an old Waddle is still running, launching it again (including double-clicking a PDF) keeps using the **old code**.

- Check with `pgrep -a waddle`.
- **Don't kill it yourself.** It may hold unsaved annotations. Tell the user to quit Waddle (`Ctrl+Q`) and reopen it, or ask before closing it.
- Installing over the running binary is safe. The running process keeps the old file.

Other rules for installing and visual checking:
- **Don't change the default PDF app** (`xdg-mime default …`) unless the user asks.
- **Don't touch `~/.config/Waddle/Waddle.conf`.** It's the user's real settings: recent files, session, tool colors. Tests enable `QStandardPaths::setTestModeEnabled(true)` (writing under `~/.qttest/`) and clean up test config in `cleanupTestCase()`; `./bin/test` also isolates test runs.
- **Never launch `./build/waddle` directly on the user's live desktop** from an agent shell: without `--new-window` it forwards into the live session, and with `--new-window` it opens a visible window that never exits. Use Omarchy's offscreen capture tool to inspect the UI in any theme, size, and state:
  ```bash
  omarchy agent look app --theme catppuccin-latte --size 590x660 --keys "Ctrl+F" \
    --out /tmp/look.png -- ./build/waddle /tmp/sample.pdf
  ```
  `lookAndQuit` in `src/main.cpp` is the app's side of it. When `OMARCHY_LOOK_SCREENSHOT` runs under `QT_QPA_PLATFORM=offscreen`, `main.cpp` automatically clears `QT_QPA_PLATFORMTHEME`, aligns `XDG_CONFIG_HOME` to `$HOME/.config` (so `--theme` never reads the user's real `~/.config`), and enables test settings mode. Check a dark theme, a light theme (`catppuccin-latte`), half-screen tiled width (`590x660`), larger text size (`base-size = 18`), and affected dialogs via `--keys`. Keep screenshots in `/tmp/`.
- The test suite can also render the main window offscreen in Qt's own look:
  ```bash
  QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= WADDLE_SCREENSHOT_DIR=/tmp/shots \
    WADDLE_SAMPLE_PDF=/path/to/some.pdf ./build/waddle_tests mainWindowScreenshot
  ```
- **Last resort only** — if you specifically need to verify real `qtengine` font/palette recovery or portal dialog behavior on the live display (which offscreen mode clears), isolate settings and cap runtime:
  ```bash
  XDG_CONFIG_HOME=/tmp/waddle-cfg OMARCHY_LOOK_SCREENSHOT=/tmp/look-live.png timeout 10 ./build/waddle /tmp/sample.pdf
  ```

---

## Repository layout

```
CMakeLists.txt            waddle_core (static lib) + waddle (main.cpp) + waddle_tests, -Wall -Wextra, install rules
bin/
  build                   ensure static MuPDF (honors WADDLE_MUPDF_DIR) and build build/
  test                    run bin/build, then ctest offscreen with --no-tests=error and isolated settings
data/
  io.github.moeMohammad.Waddle.desktop.in   configured: @CMAKE_INSTALL_FULL_BINDIR@, @WADDLE_APP_ID@
  io.github.moeMohammad.Waddle.metainfo.xml
  icons/hicolor/scalable/apps/<id>.svg      master icon (copy of the user's logo.svg)
  icons/hicolor/<N>x<N>/apps/<id>.png       generated by packaging/make-icons.sh; also embedded via qrc
packaging/
  install-local.sh        Release build + install to ~/.local (the normal install path)
  build-mupdf.sh          download + build static MuPDF into third_party/mupdf
  make-icons.sh           SVG -> PNGs (rsvg-convert, else ImageMagick `magick`)
  package-release.sh      builds Omarchy release archive (Arch `x86_64`/`aarch64` tarballs + `SHA256SUMS`)
  set-version.sh          updates version across `CMakeLists.txt` and metainfo
  check-version.sh        verifies version/changelog consistency before tagging a release
  write-notices.sh        generates `THIRD_PARTY_NOTICES.md` from bundled dependency licenses
.github/workflows/
  ci.yml                  Arch Linux container build + offscreen test suite on every push/PR
  release.yml             GitHub Release workflow building and uploading Omarchy tarballs + checksums
src/
  main.cpp                app id, CLI (--new-window, headless --help/--version), single-instance, OMARCHY_LOOK_* offscreen hook, icon
  app/
    MainWindow.*          adaptive header (minimumSizeHint fits 590 px) with contextual `#textBar` sub-row, QTabWidget,
                          QActions/shortcuts, menu, toasts, session, presentation launch, drag&drop, XDG activation; static list of windows
    SingleInstance.*      QLocalServer at $XDG_RUNTIME_DIR/waddle-$USER.sock; protocol: token\nfile\nfile…
    Settings.*            QSettings wrapper: per-file state (sha1 of canonical path), recent, session, prefs, tool options (incl. textFont)
    StartPage.*           what an empty window shows: Open… and recent files (live-rescaled on StyleChange)
    HelpOverlay.*         keyboard shortcuts card (? or F1), theme-aware scrim, balanced columns, filled from actions
    AboutDialog.*, PreferencesDialog.*
  omarchy/
    Theme.*               reads and follows Omarchy's colors, corners, text size and machine font live; look() is the current one
    Style.*               QProxyStyle over Fusion plus the style sheet (`#header`, `#textBar`, `#markupBar`, `#toast`, `#card`), drawn from look()
    Icons.*               omarchyIcon(name): the app's own 24×24 outline icons (incl. bold, italic, list-bullet, list-number, trash), in the theme's colors
  mupdf/
    MuContext.*           base fz_context with lock callbacks; thread_local clones (UI thread uses the base)
    MuError.h             MuError exception + MU_TRY macro
    Document.*            THE MuPDF wrapper: open/auth, page bounds, split page/annot display-list & stext/link caches,
                          ActualTextGuard, spatial/scan selection, search, outline, links, rich-text/multi-page annotations,
                          hideAnnot, forgetEmbeddedFonts, undo/redo, save/saveAs/reload
    PageText.*            spatial line/column reconstruction, cross-page selection, textUnder(quads), scanned-page & 90° rotated scan line detection
    RichText.*            PDF FreeText rich text (`/RC` XHTML + `/DS`), MuPDF Base14 font data, exact line-breaking & sizing
    ReplacementFile.*     unique PID+random temp file beside target, fsync + atomic rename
  render/
    RenderQueue.*         QThreadPool render jobs, priorities, generation-based cancellation, newest()/store() flicker-free version handoff, render() helper
    PageCache.*           global LRU (300 MB) of QImages + per-page "fallback" (last image at any scale, own 128 MB LRU)
  view/
    DocumentTab.*         one tab = Document + Sidebar + SearchBar + DocumentView; password prompt, save prompts,
                          event-driven file/ancestor watcher reload, per-file state, atomic Markdown export
    DocumentView.*        QAbstractScrollArea: layout, zoom/rotation, painting, tiles, recent-mark handoff, all mouse/tablet/key input
    SmoothScroller.h      cubic Bézier easing for wheel and key scrolling
    Sidebar.*             thumbnails (RenderQueue::newest()), outline tree (preserves expansion/selection/scroll on reload), bookmarks; rescales on StyleChange
    AnnotationPane.*      sidebar list of all annotations, filled on a worker thread while visible; an edit re-reads only its page
    SearchBar.*           scaled search bar with live StyleChange sizing so match counts stay visible at 590 px
  tools/
    ToolMode.h            ToolMode enum + TextStyle/TextFormat + ToolOptions singleton (colors, pen width, text font & size)
    SelectionController.* spatial and cross-page text selection (PageQuads)
    SearchController.*    background search, streamed results, current match
    StrokeSmoother.*      real-time centripetal Catmull-Rom + equal-step + unshrinking Gaussian smoothing and Douglas-Peucker simplification
    MarkupBar.*           Omarchy-native floating `#markupBar` next to a clicked mark (6 colour swatches + `omarchyIcon("trash")` Remove), live StyleChange/DPR rescaling
    TextBoxEditor.*       see-through `QTextEdit` using MuPDF Base14 fonts and custom `BoxLayout` matching MuPDF line breaks, inline B/I/U & lists
    AnnotationController.* create/select/move/edit/delete annotations, dirty-rect smoothed pen preview + recent-mark handoff, MarkupBar, in-place rich text boxes with scaled handles & grip, note dialog
    AnnotationExport.*    Markdown export, see docs/file-format.md
  present/
    PresentationWindow.*  full-screen one-page view, keys/clicker, black/white screen, themed page overlay, screensaver inhibit (DBus)
  print/
    DocumentPrinter.*     Print layout math, page-range parsing, async CUPS discovery, QPrinter rendering (capped at 300 DPI)
    PrintDialog.*         Unified print dialog with async single-page live preview, Save as PDF, margins/scale/grayscale,
                          screen-capped sizing, live StyleChange rescaling, and CUPS fallback
tests/waddle_tests.cpp    Qt Test suite (makes its own PDFs with QPdfWriter)
```

To add a source file, list it in `add_library(waddle_core …)` in `CMakeLists.txt`.

---

## Architecture essentials

### Threading (the most important rules)
- Each thread needs its **own `fz_context`**. Always call `MuContext::get()` and never pass a context between threads.
- `fz_document`, `fz_page`, `pdf_annot` and stext creation may only be touched **while holding `Document::m_mutex`**. Every public `Document` method locks internally, so outside code never touches MuPDF document objects directly.
- **Display lists can be rasterized in parallel without the lock.** `Document::displayList()` caches page contents and `Document::annotationList()` caches annotations/widgets separately (each returns a *kept* reference that the caller drops). Editing an annotation invalidates only `m_annotLists`, so `m_lists`, `m_texts`, and `m_links` stay warm. `RenderQueue::render()` rasterizes both lists outside the mutex.
- `Document::hideAnnot()` temporarily omits one annotation from `m_annotLists` while an in-place `TextBoxEditor` draws it instead, and `forgetEmbeddedFonts()` clears MuPDF's resource font cache on undo/redo/abandon so reused object numbers never corrupt subsequent rich-text boxes.
- `Document::textPageLocked()` wraps MuPDF's stext device in `ActualTextGuard` to avoid MuPDF 1.26's null-font crash when `/ActualText` appears before the first character on a page.
- Page geometry (`m_bounds`), versions and the modified flag are **UI-thread only**. Render requests carry everything a worker needs: bounds, scale, rotation, version.
- Results go back to the UI thread through a **long-lived context object** (`RenderQueue::instance()` or `qApp`), and the `QPointer` receiver is checked there. Don't call `invokeMethod(receiver, …)` from a worker on an object that might be deleted.
- During application shutdown a Qt post routine cancels queued page renders and waits for active workers before static destruction of `PageCache`.
- `std::shared_ptr<Document>` uses a `deleteLater` deleter, because the last reference may drop on a worker thread.

### MuPDF error handling (`fz_try`)
- Never `return`/`break` out of `fz_try` (returning from `fz_catch` is fine).
- `fz_try` can't catch a stack overflow. MuPDF follows the page label tree without a limit, so `canReadLabels` checks it first.
- Don't construct objects with destructors inside `fz_try`. Declare them before it.
- Locals assigned in `fz_try` and read in `fz_always`/`fz_catch` must be `volatile` (e.g. `fz_page* volatile p`).
- Convert errors to `MuError` and catch them at the Qt boundary (`DocumentTab`). Edits go through `Document::edit()`, which wraps `pdf_begin_operation`/`pdf_end_operation`/`pdf_abandon_operation` (one undo step), invalidates that page's caches, and bumps `pageVersion`.

### Rendering & HiDPI
- `logicalScale = zoom * 96/72`. Render at `physicalScale = logicalScale * devicePixelRatioF()`. For sharp pages and tiles, draw into a destination rectangle of size `QSizeF(img.size()) / dpr`. Changing the cached image's DPR detaches the shared image and copies its pixels on each frame. `pageViewRect()` snaps page origins to physical pixels so text stays sharp at 125%/150%.
- Cache key = `uid:page:scale:rotation:dark:version:tile`. Use `Document::uid()`, **never pointer addresses**, because addresses get reused after a tab closes. Page versions must never repeat for different content in a document, including across `reload()`, or old images get drawn. Saving doesn't change how a page looks, so it keeps the versions and the images (`saveKeepsRenderedPages` checks both). `PageCache::fallback()` is drawn scaled while the sharp image renders. A thumbnail becomes the fallback only if the page has none.
- A failed render is cached as a null image, or the page would be requested again on every repaint. So `PageCache::contains()` means "don't render", not "there is an image".
- `RenderQueue` skips a request that is already in flight, but only for the same owner (`Request::generation`), because each owner cancels its own requests.
- Images are `Format_RGB32`: MuPDF draws its BGRA pixels straight into the `QImage`'s memory, so a page is never copied or converted. The pixmap wrapping that memory must be dropped before the image is handed on.
- Pages larger than 4096 physical px render as 1024 px tiles over a low-resolution base image.
- Dark pages take the theme's colors: the darker of its background and text is the paper, the other the ink (`RenderQueue::setDarkColors`). The `dark` part of the key is a number that changes with them, and `DocumentView::changeEvent` renders again on a new palette, so `Theme` sets the colors before the palette. `AnnotationController` applies the same luminance-inversion + `fz_tint_pixmap` color mapping (`RenderQueue::darkPaper()` / `RenderQueue::darkInk()`) to live pen strokes, recent-mark handoff overlays, and open `TextBoxEditor` text so there is zero color jump on dark themes.
- **Flicker-free annotation handoff:** `RenderQueue::newest()` serves the latest cached version of a page/tile while the new version renders, and `AnnotationController::paintRecent()` overlays newly committed strokes/marks until `forgetRecent()` drops them once the rendered image catches up (and `clearRecent()` clears them on reload/undo/edit). `RenderQueue::store()` drops older cached versions of the same page so rapid pen strokes don't evict other pages. `ThumbnailModel` uses `RenderQueue::newest()` too.
- `++generation` (zoom, including a fit mode following a resize, rotation, dark mode, DPR change, scrolling far) makes queued jobs exit early. Change `m_zoom` only through `applyZoom()`, which does this. DPR changes arrive through `QEvent::DevicePixelRatioChange`, with a paint-time fallback check.

### Coordinates
`DocumentView::pageTransform(page)` maps PDF page space (points; its origin is 0,0 except in malformed files, so never assume it) to viewport pixels. It accounts for zoom, rotation, centering, scrolling and DPR snapping. Use `pageToView`, `viewToPageOn`, `viewToPage` and `pageRectToView`. Never hand-roll this math, because the tests check the round trips.

### Saving (non-obvious, don't "simplify")
MuPDF reads pages when they're needed, so `Document` reads the whole file into memory and opens that copy (`m_file`, freed with the document). Another program can then rewrite the file in place without breaking the open document, and an incremental save starts from the bytes that were opened, not from whatever is on disk now. The cost is one file's size of memory per tab.

`Document::save()` always writes a unique temporary file beside the original, flushes it with `fsync`, renames it over the original, and **reopens** the document. Two MuPDF 1.26 bugs, both reproduced, force this:
1. A second incremental save from the same open document corrupts the xref, even if the first one failed (`annotateSaveReopen`, `failedSaveForcesFullRewrite`).
2. Incremental saves after undo/redo drop the redone objects.

So `m_needsFullSave` forces a full rewrite after any undo, redo or failed save.

Side effect: undo history resets after every save. Because save resets the undo stack, undoing back to the saved state (`!canUndo()` in `Document::step()`) clears `m_modified` so the unsaved `• ` indicator disappears. `saveAs` does a full save, then reopens from the new path. Passwords are remembered so reopening can re-authenticate.

`Document::openLocked` opens the new file completely before it drops the old one, for saves and reloads alike. If it throws, the open document stays as it was, so `m_doc` is never null.

`DocumentTab::save()` warns first when saving would invalidate signatures, which only a full rewrite does (`Document::saveBreaksSignatures`). Save As always rewrites, so it warns whenever the file has signatures.

Rename **before** closing the document: if the rename fails, the open document is the only copy of the user's edits. `ReplacementFile` creates the unique PID+random temp file beside the target (preventing collisions across windows or processes), calls `fsync` before closing/renaming, writes through symlinks, keeps the old file's permissions, and refuses read-only files, because a rename over them would succeed.

`DocumentTab::save()` asks first (Overwrite, Save As, Cancel) when `Document::changedOnDisk()` says the file isn't the one that was opened or last saved. That compares device, inode, size and modification time, and then the contents, because sync tools and network mounts change the first four on their own. A file that is gone is written again without asking.

Markdown annotation export uses `QSaveFile` with `setDirectWriteFallback(false)` so a non-writable directory fails safely instead of truncating an existing file in place.

Save as PDF and print-to-file use `ReplacementFile` too, so a cancelled or failed job leaves an existing file alone. Save as PDF paints on a `QPdfWriter`, because every `QPrinter` first asks CUPS for the default printer.

Ending the painter always submits the CUPS job, and `QPrinter::abort()` does nothing. `DocumentPrinter::printPages` drops a cancelled or failed job by setting an option that CUPS refuses. Neither that nor the "Pages" field of the system dialog (`collectPages`) can be tested without a CUPS server, so check them against a test printer after changing them.

### Reloading
When the watcher reports a change, `DocumentTab::onFileChanged` goes through these steps in order. Add to them rather than working around them elsewhere:
1. While a drag, text box, menu or dialog is open, try again later. A reload would pull the page or annotation out from under it.
2. If the file is gone, watch the nearest existing ancestor directory on `QFileSystemWatcher` (`directoryChanged`), re-arming as directories appear or disappear until the file returns — never poll on a timer.
3. If `Document::changedOnDisk()` says it's the file that is open (our own save), stop.
4. With unsaved annotations, only say that the file changed.
5. `Document::reload()`. The rest follows its signals: `pageSizesChanged` (the view keeps its place, the sidebar lists again), then `reloaded` (images are rendered again, the search is repeated without moving the view, the outline is read again).

### UI conventions
- Every command is a `QAction` added to the main window itself, not only to the menu or the header. The shortcuts card lists them from there, so a new action needs a place in `MainWindow::showShortcuts`. Tool letter shortcuts (S H U K N T P E) are safe because text fields swallow printable keys through ShortcutOverride.
- Tab title prefix `• ` means unsaved changes (cleared when undoing back to the saved state). Closing a tab or window prompts Save/Discard/Cancel (`DocumentTab::maybeSave`), which commits a text box still being typed first. Empty windows initialize the header title to `"Waddle"`.
- The session is one flat list of tabs. Quit saves the tabs of every window; otherwise the last window to close saves its own. All of them come back as tabs of one window. Independent `--new-window` instances never save it.
- Child controllers of `DocumentView` are disconnected in its destructor. Keep it that way: signals emitted during child destruction used to crash.
- Annotation tools are disabled for non-PDF formats (EPUB/XPS/CBZ/FB2/MOBI open read-only).
- `DocumentView::jumpToPage`/`jumpToLocation` are for jumps the user may want to come back from (Alt+Left). `goToPage`/`goToLocation` don't touch the history.
- Annotation indexes shift when an earlier annotation on the page is deleted. `AnnotationPane` keeps the page version with each row and ignores clicks on outdated ones.
- Thumbnail cells all have one size (`setUniformItemSizes`), so `ThumbnailDelegate` makes it fit the tallest page.
- Mouse moves use `Document::tryLinks`: the UI thread must not wait for the document mutex on every move.
- **Scrolling.** Wheel notches and the arrow, Page Up/Down and Space keys use `DocumentView::glideBy`. On Wayland the view listens for `QWindow::requestUpdate()` callbacks during the glide. A precise timer drives the first frame and other platforms, and takes over if callbacks stall or rounding leaves no pixels to repaint.
- `SmoothScroller` starts with a cubic Bézier ease-in-out curve. Each new notch moves the target and adjusts the curve’s starting slope to preserve velocity. A wheel glide lasts 150–200 ms depending on the remaining distance, with shorter durations for larger moves. Keys take 125 ms. Reversing direction discards pending travel on that axis. Jumps, relayouts, mouse presses and external scroll bar changes interrupt the glide.
- A notch moves 160 logical px with Qt’s default of 3 lines, scaled by `wheelScrollLines() / 3.0`. The distance per notch stays constant at every wheel speed. Preferences (`Ctrl+,`) → Mouse wheel speed scales that distance from 25% to 300% (default 100%, stored as `wheelSpeedPercent`). The setting applies to open tabs when accepted and leaves touchpad pixels, keys and zoom alone.
- Qt Wayland can label its default pointer as a touchpad. An unphased whole notch still glides. Phased touchpad gestures and fine touchpad pixel deltas move the view directly. Empty phase markers leave the last notch intact.
- Painting runs every frame while scrolling, so keep `paintPage` cheap: it skips the white page fill under a sharp image and draws the hairline around the page as four thin strips, not a translucent full-page rectangle. Rendering prefetches 3 pages ahead in the scroll direction and 1 behind, but only once the zoom has rested for 120 ms (`m_zoomSettle`). Completed offscreen renders skip the viewport repaint. During a glide, `contentOffset()` preserves fractional positions until `pageViewRect()` snaps them to physical pixels.
- `m_rowBottoms` is what the layout's binary searches use, because page bottoms aren't sorted in two-page view.

### Omarchy look
- **Follow the desktop, don't copy it.** `Theme` reads `~/.local/state/omarchy/current/theme/colors.toml`, the text size (`[font] base-size` in `~/.config/omarchy/shell.toml`, then the theme's), Hyprland's `decoration:rounding`, and the machine's `monospace` font (via `fc-match` with `XDG_CONFIG_HOME` set from `m_sources.config`), applying changes at once to the running app. It never writes to Omarchy's files. Without Omarchy it uses a dark palette of its own.
- **Live font & swap resilience.** `Theme` queues concurrent font queries, enforces 500 ms kill timeouts and `errorOccurred` cleanup on both `hyprctl` and `fc-match`, refreshes Fontconfig (`FcInitReinitialize()`) so newly installed fonts load without restarting, and falls back to a scalable monospace font when a non-scalable bitmap font (such as Terminus `.otb`) is configured so UI text never renders blank. During an atomic theme switch (`<state>/next-theme` present while `colors.toml` is momentarily absent), `Theme::reload()` retains the current palette and retries briefly instead of flashing the dark fallback. `readColors()` trims CRLF lines, supports legacy short aliases (`dark_bg`, `lighter_bg`, `bright_fg`), and derives `darkBackground` when omitted.
- **`qtengine` sets its own font and palette** once the event loop runs, after `Theme` has, so `Theme` watches for that and puts its own back. Offscreen `omarchy agent look app` runs clear `QT_QPA_PLATFORMTHEME` automatically and can't show this; to check `qtengine` recovery specifically, run on the real display with `OMARCHY_LOOK_SCREENSHOT=/tmp/look.png` (without `QT_QPA_PLATFORM=offscreen`).
- **React to events, never poll.** A theme switch replaces files and folders, so `Theme::rearm` renews every watch after each change, watches the nearest existing folder, and also watches the parent of `current`. Rounding is asked for with `hyprctl` when Hyprland's event socket says `configreloaded`.
- **No fixed colors, sizes or corners.** Take them from `look()`: colors, `px(n)` for sizes that scale with text, `radius` and `smallRadius()`. Text on the accent color is `accentForeground()`. In the style sheet they are `@name` and `{n}`. Corner rounding applies across panels, controls, tabs (`QTabBar::tab`), menus (`QMenu`), combo popups/items, tooltips (`QToolTip`), and `PresentationWindow`'s overlay. Every widget that caches a size, icon size, or pixmap (`MainWindow`, `Sidebar`, `StartPage`, `SearchBar`, `HelpOverlay`, `PrintDialog`, `AboutDialog`, `PresentationWindow`) updates on `StyleChange` (and `DevicePixelRatioChange` where pixmaps are cached). `PrintDialog` caps its width to available screen geometry so large text sizes never overflow the screen, and `AnnotationController` sizes its on-demand note dialog via `look().px(...)` while setting a dark placeholder color over FreeText inline editors' white paper background.
- **One adaptive header, no menu bar, toolbar or status bar.** `HeaderFrame::minimumSizeHint()` stays compact (`look().px(320)`) so Wayland/Qt never clamps a ~590 px tiled window wider at any text size (`base-size` 12–18+). `layoutHeader` folds tools (and active tool options when tight) into a button/menu and hides the zoom box as width shrinks; Save shows only with unsaved changes, and the tab bar only with two or more tabs. When the Text Box tool is active or a text box is open/selected, a contextual `#textBar` sub-row appears beneath the primary header row (hidden during normal reading) with font (`Helvetica`/`Times`/`Courier`), an 8-swatch color menu + full picker, font size (`4–96 pt`), and checkable bold/italic/underline/bulleted-list/numbered-list buttons (shown only while a box is open or selected) — all fitting inside 590 px at `base-size` 12–18+ and 400 px at `base-size = 12`. Clicking a highlight/underline/strike-out opens the themed floating `#markupBar` next to it. Short messages appear over the page (`showMessage`).
- **Keyboard first.** `?` shows the shortcuts overlay (theme-aware scrim, balanced columns, includes text-box `Ctrl+B`/`I`/`U`/`Ctrl+Enter`, `Alt+1..9`, `Delete`/`Backspace`, `Escape`, `Ctrl/Super+Wheel`; `Ctrl+Q` quits directly), `/` finds, `Q` quits (asking about unsaved annotations), and `F10` opens the menu. Single-letter keys are safe in text fields via `ShortcutOverride`, and `TextBoxEditor` intercepts `Ctrl+B`/`I`/`U` while open so `Ctrl+B` stays Toggle Bookmark outside text boxes.
- Fusion with a style sheet draws no arrows in combo and spin boxes, so `Style` renders small arrow images in the theme's colors (disabled arrows in `@faint`, disabled checkmarks contrast-safe) into a temporary folder, pruning stale PNGs on reload.
- The interface is in English only, unlike Omarchy's own apps (see [TODO.md](../TODO.md)).

---

## Testing

- CI (`.github/workflows/ci.yml`) runs `./bin/build` and `./bin/test` in an Arch Linux container on every push, with the same rolling Qt as Omarchy. It's a second check, not a replacement for the local definition of done.
- `./bin/test` runs `build/waddle_tests` (via `ctest --no-tests=error`, offscreen) covering: document opening and non-PDF formats; rendering (rotations, tiles, dark pages, HiDPI/fractional scale alignment); text selection, search options, and background search; all PDF annotation types, editing, pane updates, and Markdown export; atomic save/reopen, repeated saves, undo-to-clean, unique temp files, external edits, and event-driven missing-file reloads; encrypted/broken PDFs and page labels; coordinate round-trips and smooth scrolling/wheel speed; printing and preview; live Omarchy theme, font, bitmap fallback, corner, and text-size switching; narrow 590 px header/sidebar/dialog layouts; and headless `--help`/`--version`.
- **Add a test** when you change `Document`, rendering, coordinates, saving, theming, or responsive layouts. Generate PDFs with `QPdfWriter` (see `makePdf`). Never write to the user's documents. System PDFs under `/usr/share/doc` are fine to *read*.
- `Theme` changes the whole application's palette, font, and style. `themeFollowedLive` gives it a temporary folder, a fake `hyprctl`, and its own event socket, and puts Qt's look back afterwards. Any new test that constructs a `Theme` must do the same.
- The whole suite takes about 35 s. During iteration, run focused slots directly (`QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= ./build/waddle_tests <slot> >/tmp/waddle-test.log 2>&1`), giving parallel runs distinct `HOME` and `XDG_RUNTIME_DIR`. Run `./bin/test` once in full before finishing.
- Things the tests can't cover (tell the user to check by hand when relevant): moving the window between monitors with different scales, stylus pressure, presentation on the second monitor, XDG activation focus when opening from Folio, live `qtengine` portal dialogs, and real CUPS printers.

## Definition of done for a change
1. `./bin/build` succeeds with zero new `-Wall -Wextra` warnings, and `./bin/test` is all green.
2. UI, theme, or layout changes are visually inspected via `omarchy agent look app` (dark, light, 590 px narrow, larger text size, and affected overlays/dialogs).
3. `./packaging/install-local.sh` succeeded.
4. If you changed `data/`, run `desktop-file-validate build-release/io.github.moeMohammad.Waddle.desktop` and `appstreamcli validate --no-net data/io.github.moeMohammad.Waddle.metainfo.xml`.
5. If you changed the icon, rerun `./packaging/make-icons.sh` before building (the PNGs are embedded in the binary).
6. Update every affected Markdown file, add a user-visible entry under `## [Unreleased]` in `CHANGELOG.md`, and remove items from `TODO.md` only once verified.
7. Tell the user to restart Waddle if `pgrep -a waddle` shows an instance from before the install.
8. Don't commit or push unless the user asks.
