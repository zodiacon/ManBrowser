import sqlite3
import sys

db = sqlite3.connect(sys.argv[1])
print(dict(db.execute('SELECT key, value FROM meta')))
print(db.execute('SELECT format, count(*) FROM pages GROUP BY format').fetchall())

# Resolve a man: link (name + section), pages first, then aliases
for name, sec in [('waitpid', '2'), ('printf', '3'), ('egrep', '1'), ('ls', '1')]:
    row = db.execute('''SELECT p.name, p.section, n.is_alias, p.summary
                        FROM names n JOIN pages p ON p.id = n.page_id
                        WHERE n.name = ? AND n.section = ?
                        ORDER BY n.is_alias LIMIT 1''', (name, sec)).fetchone()
    print(name, sec, '->', row)

# Name lookup across sections, as for typing "kill" in a search box
print(db.execute('''SELECT name, section, is_alias FROM names
                    WHERE name = 'kill' COLLATE NOCASE ORDER BY section''').fetchall())

# Full-text search with ranking and a snippet
for q in ['copy-on-write', 'O_CLOEXEC', 'epoll']:
    print('FTS', q)
    for r in db.execute('''SELECT p.name, p.section, snippet(pages_fts, 2, '[', ']', '...', 8)
                           FROM pages_fts JOIN pages p ON p.id = pages_fts.rowid
                           WHERE pages_fts MATCH ? ORDER BY bm25(pages_fts, 10.0, 5.0, 1.0)
                           LIMIT 4''', ('"%s"' % q,)):
        print('   ', r)
