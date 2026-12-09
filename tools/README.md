# ManBrowser tools

## build_mandb.py

Builds `mandb.sqlite`, the database ManBrowser reads. Run it on Linux (WSL works):

```bash
sudo apt install mandoc          # optional, for BSD-style mdoc pages (ssh, sudo, ...)
python3 build_mandb.py -o mandb.sqlite                         # all of /usr/share/man
python3 build_mandb.py -o mandb.sqlite /usr/share/man ~/man-pages-6.x/man
python3 build_mandb.py -o t.sqlite --only 'fork.2' --dump-md out   # inspect a few pages
```

From Windows: `wsl python3 build_mandb.py -o mandb.sqlite` in this folder.

The releases' database is built by `build_release_db.sh` in a fresh Ubuntu container, with the packages in
`release-packages.txt` (GitHub's `ci.yml` runs it for each release, and zips the database with `ManBrowser.exe`):

```bash
docker run --rm -v "$PWD:/src" -w /src ubuntu:26.04 sh tools/build_release_db.sh out   # from the repository's root
```

## Tests

```bash
python3 -m unittest discover -s tools/tests -v      # from the repository's root
```

Small roff inputs and what they become, plus fork(2) and ascii(7) where they're installed. Table rendering needs
groff; without it (Windows) those tests are skipped.

To include pages for tools that aren't installed, install their packages in the
distro first (and run `unminimize` on minimized images, which strip man pages).

## Database

| Object      | Contents |
|-------------|----------|
| `pages`     | `id, name, section, chapter, title, summary, package, source, format, markdown, kind` |
| `aliases`   | `name, section, page_id, kind`: `.so` stubs, symlinks, extra names from NAME sections |
| `names`     | view over pages + aliases (`is_alias` = 0 or 1, `kind`) |
| `pages_fts` | FTS5 over `name, summary, markdown` (external content = `pages`) |
| `meta`      | build information |

`kind` (since 1.1) is what a name of sections 2 and 3 is: `function`, `macro` (one that takes arguments: `FD_SET`,
`assert`), `struct` (or union), `enum`, `type` (another typedef), `constant`, `variable` or `unimplemented` (the system
calls of unimplemented(2)); what a page of section 7 is about: `crypto`, `network`, `charset`, `language`, `kernel`,
`boot`, `license` or `reference` (`overview_topic`, from the start of its summary); `faq` for a page of questions and
answers in any section; NULL for the rest: other sections, the overview pages and modules of sections 2 and 3. `entry_kind` works it out from the name's declaration in its page's synopsis, then the
section (`2type`, `3const`, ...), then `**name**()` in the text; ManBrowser shows it as an icon.

Cross references in the Markdown are links of the form `man:NAME(SECTION)`,
for example `[**fork**(2)](man:fork(2))`. Resolve one with:

```sql
SELECT p.* FROM names n JOIN pages p ON p.id = n.page_id
WHERE n.name = ?1 AND n.section = ?2 ORDER BY n.is_alias LIMIT 1;
```

`query_test.py` shows this lookup plus name and full-text searches.
