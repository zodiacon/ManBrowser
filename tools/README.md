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

To include pages for tools that aren't installed, install their packages in the
distro first (and run `unminimize` on minimized images, which strip man pages).

## Database

| Object      | Contents |
|-------------|----------|
| `pages`     | `id, name, section, chapter, title, summary, package, source, format, markdown` |
| `aliases`   | `name, section, page_id`: `.so` stubs, symlinks, extra names from NAME sections |
| `names`     | view over pages + aliases (`is_alias` = 0 or 1) |
| `pages_fts` | FTS5 over `name, summary, markdown` (external content = `pages`) |
| `meta`      | build information |

Cross references in the Markdown are links of the form `man:NAME(SECTION)`,
for example `[**fork**(2)](man:fork(2))`. Resolve one with:

```sql
SELECT p.* FROM names n JOIN pages p ON p.id = n.page_id
WHERE n.name = ?1 AND n.section = ?2 ORDER BY n.is_alias LIMIT 1;
```

`query_test.py` shows this lookup plus name and full-text searches.
