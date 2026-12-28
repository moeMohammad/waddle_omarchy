# How Waddle works

Read this before changing the code. Waddle is a Wayland-native PDF reader for [Omarchy](https://omarchy.org), written in **C++20 + Qt 6 Widgets + MuPDF 1.26 (C API)**, with tabs, HiDPI rendering, search, text selection, PDF annotations with undo/redo, and a presentation mode. It looks and works like the apps that come with Omarchy and follows its theme (see [Omarchy look](#omarchy-look)).

The owner uses the installed build every day as their PDF viewer. **Any change you make is only "done" once it's rebuilt, tested, and reinstalled on this machine** (see [Rebuild & install](#rebuild--install-do-this-after-every-change)).

What gets written into PDFs is in [file-format.md](file-format.md).

---

## Machine facts (read first)

- **OS:** Omarchy 4.6 (Arch Linux, Hyprland on **Wayland**). The laptop screen is 1920x1080 at scale 1.6, so a window tiled to half of it is about 590 px wide.
- **No passwordless `sudo`.** You can't `pacman -S` anything. If a system package is truly needed, ask the user to run the command. Otherwise use rootless workarounds.
- **MuPDF:** 1.26.11 is built as **static** libraries in `third_party/mupdf/` (see `packaging/build-mupdf.sh`). The binary has no runtime MuPDF dependency, so an Arch update of MuPDF can't break it.
- **`third_party/` is gitignored.** Never delete it. Rebuilding it costs minutes and needs network access.
- **Install location:** `~/.local/bin/waddle`, plus the `.desktop` file, icons and metainfo under `~/.local/share`. The `.desktop` `Exec=` uses an absolute path, generated from `data/*.desktop.in` at configure time.
- **App ID:** `io.github.moeMohammad.Waddle`. It must match across the `.desktop` file name, the icon names, `setDesktopFileName()` (via the `WADDLE_APP_ID` compile definition) and the metainfo.
- **Qt platform theme:** Omarchy sets `QT_QPA_PLATFORMTHEME=qtengine`, which gives `QFileDialog` the desktop's own file chooser (Folio, through the portal). The tests need Qt's dialogs, so ctest clears the variable. Do the same when you run `waddle_tests` by hand, or it crashes in `saveAsksBeforeReplacingNewerFile`.
- **Logging is hidden by default:** Qt sends `qDebug`/`qInfo` to the journal when stderr isn't a TTY. Run with `QT_FORCE_STDERR_LOGGING=1` to see output. A healthy start prints `Platform: "wayland"`.

---

## Rebuild & install (do this after every change)

```bash
# Run from the repository root

# 1. Build and run the tests (headless, offscreen)
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j"$(nproc)"
(cd build && ctest --output-on-failure)

# 2. Release build + install to ~/.local + refresh the desktop and icon caches
./packaging/install-local.sh
```

`install-local.sh` builds `build-release/` (Release, prefix `~/.local`, tests off). It installs, then runs `update-desktop-database` and `gtk-update-icon-cache`.

The first MuPDF build takes a few minutes and normal rebuilds take seconds, so allow at least 10 minutes for a full rebuild.

**Then make sure the user actually gets the new binary.** Waddle is single-instance: a new launch hands its files to the *running* process over a local socket and exits. If an old Waddle is still running, launching it again (including double-clicking a PDF) keeps using the **old code**.

- Check with `pgrep -a waddle`.
- **Don't kill it yourself.** It may hold unsaved annotations. Tell the user to quit Waddle (Ctrl+Q) and reopen it, or ask before closing it.
- Installing over the running binary is safe. The running process keeps the old file.

Other rules for installing:
- **Don't change the default PDF app** (`xdg-mime default …`) unless the user asks.
- **Don't touch `~/.config/Waddle/Waddle.conf`.** It's the user's real settings: recent files, session, tool colors. Tests use `QStandardPaths::setTestModeEnabled(true)`, which writes to `~/.qttest/`. Delete `~/.qttest/config/WaddleTests` afterwards if you ran tests.
- To try the GUI without touching the user's settings or their running instance:
  ```bash
  XDG_CONFIG_HOME=/tmp/waddle-cfg QT_FORCE_STDERR_LOGGING=1 timeout 8 ./build/waddle --new-window some.pdf
  ```
  This puts a window on the user's screen, so use it only for a brief, isolated smoke test. To see what the UI looks like, don't launch a window. Omarchy can have the app draw itself offscreen, in any theme and size, after pressing keys:
  ```bash
  QT_QPA_PLATFORMTHEME= omarchy agent look app --theme catppuccin-latte --size 590x660 --keys "Ctrl+F" \
    --out /tmp/look.png -- ./build/waddle some.pdf
  ```
  `lookAndQuit` in `main.cpp` is the app's side of it. It uses the test settings in `~/.qttest/config/Waddle`, not the user's. Look at a dark and a light theme, and at half the screen's width. The test suite also renders the main window offscreen, in Qt's own look:
  ```bash
  cd build && QT_QPA_PLATFORM=offscreen WADDLE_SCREENSHOT_DIR=/tmp/shots \
    QT_QPA_PLATFORMTHEME= WADDLE_SAMPLE_PDF=/path/to/some.pdf ./waddle_tests mainWindowScreenshot
  ```

---

## Repository layout

```
CMakeLists.txt            waddle_core (static lib) + waddle (main.cpp) + waddle_tests
data/
  io.github.moeMohammad.Waddle.desktop.in   configured: @CMAKE_INSTALL_FULL_BINDIR@, @WADDLE_APP_ID@
  io.github.moeMohammad.Waddle.metainfo.xml
  icons/hicolor/scalable/apps/<id>.svg      master icon (copy of the user's logo.svg)
  icons/hicolor/<N>x<N>/apps/<id>.png       generated by packaging/make-icons.sh; also embedded via qrc
packaging/
  install-local.sh        build + install to ~/.local (the normal path)
  build-mupdf.sh          download + build static MuPDF into third_party/mupdf
  make-icons.sh           SVG -> PNGs (rsvg-convert, else ImageMagick `magick`)
src/
  main.cpp                app id, CLI (--new-window, --version), single-instance, icon
  app/
    MainWindow.*          header, QTabWidget, all QActions/shortcuts, menu, messages, session, presentation launch,
                          drag&drop, XDG activation; static list of windows
    SingleInstance.*      QLocalServer at $XDG_RUNTIME_DIR/waddle-$USER.sock; protocol: token\nfile\nfile…
    Settings.*            QSettings wrapper: per-file state (sha1 of canonical path), recent, session, prefs, tool options
    StartPage.*           what an empty window shows: Open… and the recent files
    HelpOverlay.*         the keyboard shortcuts card (? or F1), filled from the actions
    AboutDialog.*, PreferencesDialog.*
  omarchy/
    Theme.*               reads and follows Omarchy's colors, corners, text size and font; look() is the current one
    Style.*               QProxyStyle over Fusion plus the style sheet, both drawn from look()
    Icons.*               omarchyIcon(name): the app's own outline icons, in the theme's colors
  mupdf/
    MuContext.*           base fz_context with lock callbacks; thread_local clones (UI thread uses the base)
    MuError.h             MuError exception + MU_TRY macro
    Document.*            THE MuPDF wrapper: open/auth, page bounds, display-list/stext/link caches,
                          selection, search, outline, links, annotations, undo/redo, save/saveAs/reload
    ReplacementFile.*     temp file next to the target, renamed over it once complete
  render/
    RenderQueue.*         QThreadPool render jobs, priorities, generation-based cancellation, render() helper
    PageCache.*           global LRU (300 MB) of QImages + per-page "fallback" (last image at any scale, own 128 MB LRU)
  view/
    DocumentTab.*         one tab = Document + Sidebar + SearchBar + DocumentView; password prompt, save prompts,
                          file watcher reload, per-file state
    DocumentView.*        QAbstractScrollArea: layout, zoom/rotation, painting, tiles, all mouse/tablet/key input
    SmoothScroller.h      cubic Bézier easing for wheel and key scrolling
    Sidebar.*             thumbnails (ThumbnailModel), outline tree, bookmarks
    AnnotationPane.*      sidebar list of all annotations, filled on a worker thread while visible; an edit re-reads only its page
    SearchBar.*
  tools/
    ToolMode.h            ToolMode enum + ToolOptions singleton (colors, pen width, font size)
    SelectionController.* single-page text selection
    SearchController.*    background search, streamed results, current match
    AnnotationController.* create/select/move/edit/delete annotations, pen stroke preview, text-box overlay editor, note dialog
    AnnotationExport.*    Markdown export, see docs/file-format.md
  present/
    PresentationWindow.*  full-screen one-page view, keys/clicker, black/white screen, screensaver inhibit (DBus)
  print/
    DocumentPrinter.*     Print layout math, page-range parsing, async CUPS discovery, QPrinter rendering (capped at 300 DPI)
    PrintDialog.*         Unified print dialog with async single-page live preview, Save as PDF, margins/scale/grayscale, and CUPS fallback
tests/waddle_tests.cpp    Qt Test suite (makes its own PDFs with QPdfWriter)
```

To add a source file, list it in `add_library(waddle_core …)` in `CMakeLists.txt`.

---

## Architecture essentials

### Threading (the most important rules)
- Each thread needs its **own `fz_context`**. Always call `MuContext::get()` and never pass a context between threads.
- `fz_document`, `fz_page`, `pdf_annot` and stext creation may only be touched **while holding `Document::m_mutex`**. Every public `Document` method locks internally, so outside code never touches MuPDF document objects directly.
- **Display lists can be rasterized in parallel without the lock.** `Document::displayList()` returns a *kept* reference (the caller drops it). `RenderQueue::render()` rasterizes outside the mutex.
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
- Dark pages take the theme's colors: the darker of its background and text is the paper, the other the ink (`RenderQueue::setDarkColors`). The `dark` part of the key is a number that changes with them, and `DocumentView::changeEvent` renders again on a new palette, so `Theme` sets the colors before the palette.
- `++generation` (zoom, including a fit mode following a resize, rotation, dark mode, DPR change, scrolling far) makes queued jobs exit early. Change `m_zoom` only through `applyZoom()`, which does this. DPR changes arrive through `QEvent::DevicePixelRatioChange`, with a paint-time fallback check.

### Coordinates
`DocumentView::pageTransform(page)` maps PDF page space (points; its origin is 0,0 except in malformed files, so never assume it) to viewport pixels. It accounts for zoom, rotation, centering, scrolling and DPR snapping. Use `pageToView`, `viewToPageOn`, `viewToPage` and `pageRectToView`. Never hand-roll this math, because the tests check the round trips.

### Saving (non-obvious, don't "simplify")
MuPDF reads pages when they're needed, so `Document` reads the whole file into memory and opens that copy (`m_file`, freed with the document). Another program can then rewrite the file in place without breaking the open document, and an incremental save starts from the bytes that were opened, not from whatever is on disk now. The cost is one file's size of memory per tab.

`Document::save()` always writes `<file>.waddle-tmp`, renames it over the original, and **reopens** the document. Two MuPDF 1.26 bugs, both reproduced, force this:
1. A second incremental save from the same open document corrupts the xref, even if the first one failed (`annotateSaveReopen`, `failedSaveForcesFullRewrite`).
2. Incremental saves after undo/redo drop the redone objects.

So `m_needsFullSave` forces a full rewrite after any undo, redo or failed save.

Side effect: undo history resets after every save. `saveAs` does a full save, then reopens from the new path. Passwords are remembered so reopening can re-authenticate.

`Document::openLocked` opens the new file completely before it drops the old one, for saves and reloads alike. If it throws, the open document stays as it was, so `m_doc` is never null.

`DocumentTab::save()` warns first when saving would invalidate signatures, which only a full rewrite does (`Document::saveBreaksSignatures`). Save As always rewrites, so it warns whenever the file has signatures.

Rename **before** closing the document: if the rename fails, the open document is the only copy of the user's edits. `ReplacementFile` does the temp file and the rename. It writes through symlinks, keeps the old file's permissions, and refuses read-only files, because a rename over them would succeed.

`DocumentTab::save()` asks first (Overwrite, Save As, Cancel) when `Document::changedOnDisk()` says the file isn't the one that was opened or last saved. That compares device, inode, size and modification time, and then the contents, because sync tools and network mounts change the first four on their own. A file that is gone is written again without asking.

Save as PDF and print-to-file use `ReplacementFile` too, so a cancelled or failed job leaves an existing file alone. Save as PDF paints on a `QPdfWriter`, because every `QPrinter` first asks CUPS for the default printer.

Ending the painter always submits the CUPS job, and `QPrinter::abort()` does nothing. `DocumentPrinter::printPages` drops a cancelled or failed job by setting an option that CUPS refuses. Neither that nor the "Pages" field of the system dialog (`collectPages`) can be tested without a CUPS server, so check them against a test printer after changing them.

### Reloading
When the watcher reports a change, `DocumentTab::onFileChanged` goes through these steps in order. Add to them rather than working around them elsewhere:
1. While a drag, text box, menu or dialog is open, try again later. A reload would pull the page or annotation out from under it.
2. If the file is gone, poll until it's back.
3. If `Document::changedOnDisk()` says it's the file that is open (our own save), stop.
4. With unsaved annotations, only say that the file changed.
5. `Document::reload()`. The rest follows its signals: `pageSizesChanged` (the view keeps its place, the sidebar lists again), then `reloaded` (images are rendered again, the search is repeated without moving the view, the outline is read again).

### UI conventions
- Every command is a `QAction` added to the main window itself, not only to the menu or the header. The shortcuts card lists them from there, so a new action needs a place in `MainWindow::showShortcuts`. Tool letter shortcuts (S H U K N T P E) are safe because text fields swallow printable keys through ShortcutOverride.
- Tab title prefix `• ` means unsaved changes. Closing a tab or window prompts Save/Discard/Cancel (`DocumentTab::maybeSave`), which commits a text box still being typed first.
- The session is one flat list of tabs. Quit saves the tabs of every window; otherwise the last window to close saves its own. All of them come back as tabs of one window. Independent `--new-window` instances never save it.
- Child controllers of `DocumentView` are disconnected in its destructor. Keep it that way: signals emitted during child destruction used to crash.
- Annotation tools are disabled for non-PDF formats (EPUB/XPS/CBZ open read-only).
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
- **Follow the desktop, don't copy it.** `Theme` reads `~/.local/state/omarchy/current/theme/colors.toml`, the text size (`[font] base-size` in `~/.config/omarchy/shell.toml`, then the theme's), Hyprland's `decoration:rounding` and the `monospace` font, and applies changes at once to the running app. It never writes to Omarchy's files. Without Omarchy it uses a dark palette of its own.
- **`qtengine` sets its own font and palette** once the event loop runs, after `Theme` has, so `Theme` watches for that and puts its own back. Offscreen checks clear the platform theme and can't show this. To check it, run the app on the real display with `OMARCHY_LOOK_SCREENSHOT=/tmp/look.png`: it draws its own window to that file and quits.
- **React to events, never poll.** A theme switch replaces files and folders, so `Theme::rearm` renews every watch after each change and watches the nearest folder that exists. The rounding is asked for with `hyprctl` when Hyprland's event socket says `configreloaded`.
- **No fixed colors, sizes or corners.** Take them from `look()`: colors, `px(n)` for a size that grows with the text, `radius` and `smallRadius()`. Text on the accent color is `accentForeground()`. In the style sheet they are `@name` and `{n}`. Anything that keeps a size or color has to set it again when the style or palette changes (see `MainWindow::scaleHeader`).
- **One header, no menu bar, toolbar or status bar.** `layoutHeader` fits it to the window: below 860 px (times the text scale) the tools fold into one button with a menu, and below 460 px the zoom box goes. The line width and color show only for tools that use them, Save only with unsaved changes, and the tab bar only with two or more tabs. Short messages appear over the page (`showMessage`).
- **Keyboard first.** `?` lists the shortcuts, `/` finds, `Q` quits (and asks about unsaved annotations), F10 opens the menu. Single-letter keys are safe in text fields for the reason above.
- Fusion with a style sheet draws no arrows in combo and spin boxes, so `Style` writes small arrow images in the theme's colors to a temporary folder.
- The interface is in English only, unlike Omarchy's own apps (see [TODO.md](../TODO.md)).

---

## Testing

- CI (`.github/workflows/ci.yml`) builds and runs `ctest` in an Arch Linux container on every push, with the same rolling Qt as Omarchy. It's a second check, not a replacement for the local definition of done.
- `build/waddle_tests` (via `ctest`, offscreen) covers: open/measure, the other formats, render (all rotations, tiles, dark), selection/snap/copy, search plus the controller, every annotation type, save→reopen, repeated saves with undo/redo, save-as, failed saves, files changed by another program, reloads, encrypted PDFs, broken files, coordinate round-trips, wheel phases and reversals, pixel alignment after scrolling (once more at 125% scale, as the ctest `fractional_scale`), printing to PDF, print preview, following a theme switch, the header, start page and shortcuts card, and a MainWindow smoke test.
- **Add a test** when you change `Document`, rendering, coordinates or saving. Generate PDFs with `QPdfWriter` (see `makePdf`). Never write to the user's documents. System PDFs under `/usr/share/doc` are fine to *read*.
- `Theme` changes the whole application's palette, font and style. `themeFollowedLive` gives it a temporary folder, a fake `hyprctl` and its own event socket, and puts Qt's look back afterwards. A new test that makes a `Theme` must do the same.
- The whole suite takes about 35 s. To save time, run several `waddle_tests <function>…` at once, each with its own `HOME` and `XDG_RUNTIME_DIR`.
- Things the tests can't cover (tell the user to check by hand when relevant): moving the window between monitors with different scales, stylus pressure, presentation on the second monitor, XDG activation focus when opening from Folio, the file chooser that Open and Save As show.

## Definition of done for a change
1. `cmake --build build` with no new warnings, and `ctest` all green.
2. `./packaging/install-local.sh` succeeded.
3. If you added files to `data/` or changed the `.desktop`/metainfo, run `desktop-file-validate build-release/io.github.moeMohammad.Waddle.desktop` and `appstreamcli validate --no-net data/io.github.moeMohammad.Waddle.metainfo.xml`.
4. If you changed the icon, rerun `./packaging/make-icons.sh` before building (the PNGs are embedded in the binary).
5. If users will notice the change, add an entry under [Unreleased] in `CHANGELOG.md`.
6. Tell the user to restart Waddle if `pgrep -a waddle` shows an instance from before the install.
7. Don't commit or push unless the user asks.
