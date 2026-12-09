# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

A Windows browser for Linux man pages, in two halves joined by a SQLite file (`mandb.sqlite`):

- `tools/build_mandb.py` (Python, runs on Linux or WSL) converts man pages (roff, and mdoc through `mandoc` if installed) to Markdown and writes the database.
- `ManBrowser/` (C++20, WTL, x64 only) reads that database read-only and shows the Markdown with WTLHelper's MarkdownView.

`README.md` describes every user-visible feature and has a table of the source files; keep it up to date when a feature changes. `tools/README.md` documents the converter and the database schema.

## Build

- Visual Studio 2026 (toolset v145), x64. `WTLHelper` is a git submodule (`git submodule update --init`); the solution builds two of its projects from source: `WTLHelper\WTLHelper` and `WTLHelper\MarkdownView`.
- vcpkg with MSBuild integration. `vcpkg.json` (manifest mode) gives the app SQLite with FTS5 and Detours, static triplet `x64-windows-static`. WTLHelper's projects use classic mode, so also: `vcpkg install --classic detours:x64-windows-static wil:x64-windows-static`.
- `msbuild ManBrowser.sln -m -p:Configuration=Release -p:Platform=x64` → `bin\x64\Release\ManBrowser.exe`.
- At run time the app needs `mandb.sqlite` beside the exe (or a path set by File > Open Database, stored in the registry). Build one with `wsl python3 tools/build_mandb.py -o mandb.sqlite`, or a small one for testing with `--only 'fork.2'` (and `--dump-md DIR` to inspect the Markdown).

## Tests

Only the converter has automated tests (the C++ app is checked by hand):

```bash
python3 -m unittest discover -s tools/tests -v                                   # all, from the repository's root
python3 -m unittest discover -s tools/tests -k test_br_macro                     # one test by name
python3 -m unittest discover -s tools/tests -k CrossReferences                   # one class
```

Table tests need groff and some tests need installed pages (fork(2), ascii(7)); they're skipped on Windows, so run them in WSL for full coverage. CI (`.github/workflows/ci.yml`) runs the tests on Ubuntu and builds Debug and Release on `windows-2025`; on a published release it also builds the database in an `ubuntu:26.04` container (`tools/build_release_db.sh`, packages in `tools/release-packages.txt`) and attaches `ManBrowser.zip` (exe + database).

## Architecture

**The contract between the halves is the database schema** (`tools/README.md`): `pages` (with `markdown`), `aliases`, the `names` view over both (`is_alias`), `pages_fts` (FTS5, external content), and `meta`. A change on one side (a column, the link format) usually needs the matching change in `ManDatabase.cpp`, and an existing database has to be rebuilt.

**Cross references are Markdown links `man:NAME(SECTION)`**, e.g. `[**fork**(2)](man:fork(2))`, emitted by the converter. In the app they're the one link scheme handled internally: `PagePane` (clicks, link menu, Copy Link) and `CMainFrame` (navigation, the command line's `man:` arguments, and Export, which rewrites them by regex to `NAME.SECTION.md`/`.html`). Resolving one goes through the `names` view, preferring a page over an alias.

**App structure:** `CMainFrame` (`MainFrm.cpp`, the bulk of the code) owns the splitter, the `IndexPane` (filter + section tree) and the tabs, each a `PagePane` (Markdown view, find box, its own back/forward history). Search results and the like are synthesized Markdown pages shown in a tab. `ManDatabase` is a thin wrapper over the SQLite C API (its own `Statement` RAII class).

**Single instance:** `wWinMain` (`ManBrowser.cpp`) finds a running main frame by window class and sends it the command line in `WM_COPYDATA`; the frame queues the work with posted messages (`WM_RESTORE_TABS`, then `WM_OPEN_ARGS`).

**Settings** live in `AppSettings.h` (WTLHelper's `Settings` macros, persisted under `HKCU\SOFTWARE\ScorpioSoftware\ManBrowser`). A new setting needs both a `SETTING`/`SETTING_STRING` entry and a `DEF_SETTING`. Favorites, recent pages and open tabs are stored by name and section (not page id) so they survive a rebuilt database.

**Resources:** icons for the menus, toolbar, sections 1–8 and the kinds of names are in `ManBrowser/Res`. `SectionIcons.h` maps sections and kinds (`EntryKind`, from the database's `kind` column, which the converter's `entry_kind` computes) to one image list shared by the index and the tabs. The app reads databases without `kind` too (`ManDatabase::m_HasKind`).

WTLHelper has its own `WTLHelper/CLAUDE.md`; it's shared with other apps, so changes there affect them too.

## Conventions

The README, comments and commit messages are written in a plain, terse descriptive style (what a thing is or does, e.g. "the pages of the tabs: a line each, name<tab>section"); follow it. Source uses tabs for indentation.
