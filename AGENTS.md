# AGENTS.md — working on Waddle for Omarchy

Waddle is a PDF reader for [Omarchy](https://omarchy.org): C++20, Qt 6 Widgets and MuPDF 1.26. It looks and works like the apps that come with Omarchy and follows its theme. The owner uses the installed build every day as their PDF viewer.

It started as the Linux app of [moeMohammad/waddle](https://github.com/moeMohammad/waddle), which has versions for macOS, Windows and other Linux desktops. The two repositories are separate: a change here isn't made there unless the user asks.

**[docs/architecture.md](docs/architecture.md) is required reading** before you change code. It has the machine facts, the build, test and install steps, the architecture rules, the Omarchy look and the definition of done. A change isn't done until it meets that. [docs/file-format.md](docs/file-format.md) defines what gets written into PDFs.

## Rules

- **Only Omarchy.** Don't add support for other desktops, distributions or package formats.
- **Don't kill a running Waddle.** It may hold unsaved annotations. Tell the user to quit and reopen it.
- **Never write to the user's documents or real settings,** or to Omarchy's files. Tests make their own PDFs and use test settings.
- **Check a dependency's license before adding it,** and update `THIRD_PARTY_NOTICES.md` in the same change. Waddle is AGPL-3.0-or-later.
- **Never delete `third_party/`.** It's gitignored, and rebuilding it costs minutes and needs network access.
- **Don't commit or push unless the user asks,** and add no co-author or "generated with" lines to commits and pull requests.

## Docs

- Update every Markdown file a change affects, in the same change, so the docs never describe an old state.
- Every user-visible change gets an entry under `## [Unreleased]` in `CHANGELOG.md`. The version is in `CMakeLists.txt` and the metainfo file: change it only when the user asks for a release.
- Unfinished work goes in [TODO.md](TODO.md). Remove an item only once it's done and verified.
