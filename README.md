# ManBrowser

A Windows browser for Linux man pages: a C++/WTL app that reads the pages as Markdown from a SQLite database built
on Linux.

- **Index** (left): a tree with a node per section (1 User Commands, 2 System Calls, ...) holding its pages and
  aliases, with a filter box (Ctrl+L; Enter opens the first match).
- **Pages** (right): tabs, each with WTLHelper's Markdown view, find as you type (Ctrl+F, F3, Shift+F3) with every
  match shaded, and its own history (Alt+Left, Alt+Right). `man:` cross references open the page they name; Ctrl+click
  or the link's menu opens it in a new tab, as do Ctrl+click, middle click, Ctrl+Enter and the menu in the index. Ctrl+T, Ctrl+W
  and Ctrl+Tab open, close and switch tabs; the open tabs come back the next time.
- **Search** (Edit > Search All Pages, Ctrl+Shift+F): a dialog for words to find in the text of every page, as whole
  words or anywhere in words, in any case or as typed. The results open in a new tab, best first, each with the text
  around the matches; every word must be in a page, "a phrase" in quotes, and (whole words) word* for words that start
  with it. The page a result opens has the query's word found and shaded, matched the same way.
- **Sections** (Ctrl+G, the list at the right of the page): the page's headings; picking one scrolls to it, and the list
  follows as the page scrolls.
- **Favorites** (Ctrl+D adds the page or removes it) and **Go > Recent Pages** (the last 20, from every tab): kept by
  name and section, so they outlive a rebuilt database; Ctrl+click on one opens it in a new tab.
- A middle click on a tab closes it.
- A toolbar (View > Toolbar) with Back and Forward (the active tab's history), opening a database, copying, and finding; the menus carry the same icons (`ManBrowser/Res`).
- Options > Font picks the font and size of the pages' text (code stays monospace); Options > Dark Mode switches to the dark mode through WTLHelper. Per-monitor DPI aware.

## Building

- Visual Studio 2026 (toolset v145), x64.
- Clone with the submodule: `git clone --recursive`, or `git submodule update --init` after cloning.
- vcpkg with MSBuild integration (`vcpkg integrate install`). `vcpkg.json` brings SQLite (with FTS5) and Detours for the app
  (static, `x64-windows-static`); WTLHelper's own projects use classic mode and need
  `vcpkg install detours:x64-windows-static wil:x64-windows-static`.
- Open `ManBrowser.sln`, or `msbuild ManBrowser.sln -p:Configuration=Release -p:Platform=x64`.

## The database

Build it on Linux (WSL works) with `tools/build_mandb.py` (see `tools/README.md`), then put `mandb.sqlite` next to
`ManBrowser.exe` or open it with File > Open Database (the path is remembered). Settings are kept under
`HKCU\SOFTWARE\ScorpioSoftware\ManBrowser`.

## Source

| File | |
|---|---|
| `ManBrowser/ManBrowser.cpp` | `wWinMain`: settings, dark mode, the message loop |
| `ManBrowser/MainFrm.*` | the frame: splitter, toolbar, menus, the tabs and navigation, opening the database |
| `ManBrowser/IndexPane.*` | the filter box and the section tree |
| `ManBrowser/PagePane.*` | a tab: the find box, the Markdown view and its menu, the tab's history |
| `ManBrowser/SearchDlg.*` | Edit > Search All Pages: the words and how they match |
| `ManBrowser/AboutDlg.*` | Help > About: version, copyright, the GitHub link and the open database |
| `ManBrowser/ManDatabase.*` | read-only SQLite access: entries, pages, resolving `name(section)` |
| `tools/build_mandb.py` | converts man pages (roff) to Markdown and writes the database |
