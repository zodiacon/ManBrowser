# ManBrowser

A Windows browser for Linux man pages: a C++/WTL app that reads the pages as Markdown from a SQLite database built
on Linux.

## Quick start

1. Download `ManBrowser.zip` from the latest [release](https://github.com/zodiacon/ManBrowser/releases) and unzip it
   into a folder: `ManBrowser.exe` and `mandb.sqlite` go together.
2. Run `ManBrowser.exe`. Type a name in the filter box at the top of the index (Ctrl+L) and press Enter for the first
   match, or click a page in the tree.
3. Click a link such as **fork**(2) to follow it; Ctrl+click opens it in a new tab. Alt+Left and Alt+Right go back and
   forward.
4. Ctrl+F finds in the page, Ctrl+Shift+F searches the text of every page, and Ctrl+G jumps to one of the page's
   sections.

From a command prompt, `ManBrowser fork`, `ManBrowser 2 open` or `ManBrowser printf(3)` opens pages directly (see
[Command line](#command-line)).

## Features

- **Index** (left): a tree with a node per section (1 User Commands, 2 System Calls, ...) holding its pages and
  aliases, with a filter box (Ctrl+L; Enter opens the first match). The filter and the open sections come back the next
  time.
- **Pages** (right): tabs, each with WTLHelper's Markdown view, find as you type (Ctrl+F, F3, Shift+F3) with every
  match shaded, and its own history (Alt+Left, Alt+Right). `man:` cross references open the page they name; Ctrl+click
  or the link's menu opens it in a new tab, as do Ctrl+click, middle click, Ctrl+Enter and the menu in the index. Ctrl+T, Ctrl+W
  and Ctrl+Tab open, close and switch tabs; the open tabs come back the next time.
- Sections 1 to 8 have an icon (`ManBrowser/Res/number-N.ico`), shown by their nodes in the index and by the tabs of
  their pages. The names of sections 2 and 3 have the icon of what they are: a function, a macro that takes arguments,
  a struct (or another type), an enum, a constant or a system call Linux doesn't implement (`function.ico`,
  `Macro.ico`, `struct.ico`, `enum.ico`, `constant.ico`, `unknown.ico`), and pages of questions and answers (`gitfaq(7)`)
  have `help.ico`, in the index and on the tabs of their pages; `open(2)` is a function, `FD_SET(3)` a macro,
  `open_how(2type)` a struct. The commands of sections 1 and 8 have `command.ico`, the file formats of section 5
  `file.ico`, and the games of section 6 `Game.ico`. The pages of section 7 have the icon of what they are about: cryptography and keys (`key.ico`: OpenSSL's
  pages, the keyrings), networking (`network.ico`), character sets (`character.ico`), languages and syntaxes
  (`language.ico`: regex, roff), the kernel's facilities (`kernel.ico`), booting (`boot.ico`), licenses
  (`license.ico`), and `reference.ico` for the rest. A database built before ManBrowser knew the kinds (before 1.1 of
  `build_mandb.py`) has the commands', the file formats', the games' and `reference.ico` for section 7, and section icons for the
  rest.
- **Search** (Edit > Search All Pages, Ctrl+Shift+F): a dialog for words to find in the text of every page, as whole
  words or anywhere in words, in any case or as typed. The results open in a new tab, best first, each with the text
  around the matches; every word must be in a page, "a phrase" in quotes, and (whole words) word* for words that start
  with it. The page a result opens has the query's word found and shaded, matched the same way.
- **Sections** (Ctrl+G, the list at the right of the page): the page's headings; picking one scrolls to it, and the list
  follows as the page scrolls.
- **Favorites** (Ctrl+D adds the page or removes it) and **Go > Recent Pages** (the last 20, from every tab): kept by
  name and section, so they outlive a rebuilt database; Ctrl+click on one opens it in a new tab.
- A middle click on a tab closes it.
- Edit > Copy Page Name (Ctrl+Shift+C, and the menus of the page and of a tab) copies `fork(2)`; Copy Link on a link copies
  the page it names (`man:fork(2)` as `fork(2)`) or the web address.
- File > Export Page (Ctrl+S) saves the tab's page as Markdown (its source), HTML (a page of its own, in the fonts of
  Options > Font) or plain text; its links to other pages lead to `NAME.SECTION.md` or `.html` beside it, so pages
  exported to one folder link to each other. File > Print (Ctrl+P) opens the HTML in the web browser, which prints it
  (or saves a PDF).
- A toolbar (View > Toolbar) with Back and Forward (the active tab's history), opening a database, copying, and finding; the menus carry the same icons (`ManBrowser/Res`).
- Options > Font picks the font and size of the pages' text, Options > Code Font the monospace font of their code
  (synopses, examples; its size follows the text's), and Options > Reset Fonts goes back to the view's own. Options >
  Dark Mode switches to the dark mode through WTLHelper. Per-monitor DPI aware.

## Building

- Visual Studio 2026 (toolset v145), x64.
- Clone with the submodule: `git clone --recursive`, or `git submodule update --init` after cloning.
- vcpkg with MSBuild integration (`vcpkg integrate install`). `vcpkg.json` brings SQLite (with FTS5) and Detours for the app
  (static, `x64-windows-static`); WTLHelper's own projects use classic mode and need
  `vcpkg install detours:x64-windows-static wil:x64-windows-static`.
- Open `ManBrowser.sln`, or `msbuild ManBrowser.sln -p:Configuration=Release -p:Platform=x64`.

## Command line

```
ManBrowser [section] name...
ManBrowser name(section)...
```

Opens each page in a tab, after the tabs of last time: `ManBrowser fork`, `ManBrowser 2 fork wait` (a section applies to
the names after it, as in `man`), `ManBrowser printf(3) man:open(2)`. A name with no page opens a search for it. If
ManBrowser is running, its window opens the pages and comes to the front. `ManBrowser -h` shows this.

## The database

Every [release](https://github.com/zodiacon/ManBrowser/releases) has `ManBrowser.zip`: `ManBrowser.exe` and
`mandb.sqlite`, the pages of a fresh Ubuntu with the packages in `tools/release-packages.txt` (the man-pages project,
POSIX, the toolchain, debugging and system tools); unzip both into one folder. Or build a database from the pages of your own Linux (WSL works) with `tools/build_mandb.py` (see `tools/README.md`). Put
`mandb.sqlite` next to `ManBrowser.exe` or open it with File > Open Database (the path is remembered). Settings are
kept under `HKCU\SOFTWARE\ScorpioSoftware\ManBrowser`.

## Tests and CI

`python3 -m unittest discover -s tools/tests -v` tests the conversion of roff to Markdown (the tables need groff, so
on Windows those are skipped). GitHub Actions (`.github/workflows`):

- `ci.yml`, on every push and pull request: the tests on Ubuntu, and the app built, Debug and Release, on
  `windows-2025` (Visual Studio 2026).
- On a published release (or a run by hand) it also builds the database (`tools/build_release_db.sh` in an
  `ubuntu:26.04` container) and zips it with the Release `ManBrowser.exe` into `ManBrowser.zip`, attached to the
  release (by hand: an artifact of the run).

## Source

| File | |
|---|---|
| `ManBrowser/ManBrowser.cpp` | `wWinMain`: settings, dark mode, the command line (to the running ManBrowser), the message loop |
| `ManBrowser/MainFrm.*` | the frame: splitter, toolbar, menus, the tabs and navigation, opening the database |
| `ManBrowser/IndexPane.*` | the filter box and the section tree |
| `ManBrowser/PagePane.*` | a tab: the find box, the Markdown view and its menu, the tab's history |
| `ManBrowser/SearchDlg.*` | Edit > Search All Pages: the words and how they match |
| `ManBrowser/AboutDlg.*` | Help > About: version, copyright, the GitHub link and the open database |
| `ManBrowser/ManDatabase.*` | read-only SQLite access: entries, pages, resolving `name(section)` |
| `tools/build_mandb.py` | converts man pages (roff) to Markdown and writes the database |
| `tools/tests/` | the converter's tests |
| `tools/build_release_db.sh` | the database of the releases, built in a container (`tools/release-packages.txt`) |
