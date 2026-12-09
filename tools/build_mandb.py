#!/usr/bin/env python3
"""
build_mandb.py - convert Linux man pages to Markdown and store them in SQLite.

Run it on Linux (for example in WSL):

    python3 build_mandb.py -o mandb.sqlite                 # /usr/share/man
    python3 build_mandb.py -o mandb.sqlite /usr/share/man ~/man-pages-6.9/man
    python3 build_mandb.py -o test.sqlite --only 'fork.2' --only 'ls.1' --dump-md out

Each ROOT is a directory that holds man1, man2, ... subdirectories. When the
same name(section) appears under several roots, the first root wins.

Conversion
  * man(7) pages (almost all Linux pages) are converted by the roff-to-Markdown
    translator in this file. tbl(1) tables are rendered with groff into a
    fenced text block, because Markdown tables cannot hold most of them.
  * mdoc(7) pages (BSD-style: ssh, sudo, ...) are converted with
    `mandoc -Tman` into man(7) and then converted by the same translator, so
    all pages share one style. That needs mandoc (apt install mandoc);
    otherwise rendered to text with groff.
  * Any page the translator fails on falls back to groff text rendering.

Cross references such as **fork**(2) become links of the form
[**fork**(2)](man:fork(2)); the viewer resolves them through the `names` view.

Database (SQLite, FTS5):
  pages(id, name, section, chapter, title, summary, package, source, format, markdown, kind)
  aliases(name, section, page_id, kind)   -- .so stubs, symlinks, extra NAME entries
  names                             -- view: pages + aliases, for lookups

kind: what a name of sections 2 and 3 is (function, macro, struct, enum, type, constant, variable, unimplemented), from
its page's synopsis; what a page of section 7 is about (license, charset, boot, crypto, network, language, kernel,
reference); faq for a page of questions in any section (entry_kind); NULL for the others.
  pages_fts                         -- FTS5 over name, summary, markdown
  meta(key, value)
"""

import argparse
import bz2
import fnmatch
import gzip
import lzma
import os
import re
import shutil
import sqlite3
import subprocess
import sys
import textwrap
import time
import unicodedata
from concurrent.futures import ProcessPoolExecutor

VERSION = "1.1"
COMPRESSION = ('.gz', '.bz2', '.xz', '.lzma', '.zst', '.Z')

# --------------------------------------------------------------------------
# Reading pages
# --------------------------------------------------------------------------

def read_page(path):
    with open(path, 'rb') as f:
        data = f.read()
    if path.endswith('.gz') or path.endswith('.Z'):
        data = gzip.decompress(data)
    elif path.endswith('.bz2'):
        data = bz2.decompress(data)
    elif path.endswith('.xz') or path.endswith('.lzma'):
        data = lzma.decompress(data)
    elif path.endswith('.zst'):
        data = subprocess.run(['zstd', '-dc'], input=data, capture_output=True,
                              check=True).stdout
    try:
        return data.decode('utf-8')
    except UnicodeDecodeError:
        return data.decode('latin-1')


def strip_comment(line):
    """Remove a \\" or \\# comment. Returns (line, joined_with_next)."""
    i, n = 0, len(line)
    while i < n:
        if line[i] == '\\' and i + 1 < n:
            if line[i + 1] == '"':
                return line[:i].rstrip(), False
            if line[i + 1] == '#':
                return line[:i], True
            i += 2
        else:
            i += 1
    return line, False


def preprocess(text):
    """Split into logical input lines: comments removed, continuations joined."""
    out, acc = [], None
    for raw in text.replace('\r\n', '\n').split('\n'):
        if raw.startswith('\\"') or raw.startswith('\\#'):
            continue                       # a comment on a line of its own
        line, joined = strip_comment(raw)
        if not joined:
            k = len(line) - len(line.rstrip('\\'))
            if k % 2 == 1:
                line, joined = line[:-1], True
        acc = line if acc is None else acc + line
        if joined:
            continue
        out.append(acc)
        acc = None
    if acc is not None:
        out.append(acc)
    return out


def meaningful_lines(text, limit=60):
    res = []
    for l in text.replace('\r\n', '\n').split('\n'):
        s = l.strip()
        if not s or s.startswith('.\\"') or s.startswith("'\\\"") or s.startswith('\\"') or s == '.':
            continue
        res.append(s)
        if len(res) >= limit:
            break
    return res


def so_stub_target(text):
    lines = meaningful_lines(text, 3)
    if len(lines) == 1 and re.match(r"^[.']\s*so\s+\S", lines[0]):
        return lines[0].split(None, 1)[1].strip()
    return None


def detect_format(text):
    for l in meaningful_lines(text, 60):
        if re.match(r"^[.']\s*(Dd|Dt|Os)\b", l):
            return 'mdoc'
        if re.match(r"^[.']\s*TH\b", l):
            return 'man'
    return 'man'


def resolve_include(root, page_path, target):
    bases = [target] if os.path.isabs(target) else \
        [os.path.join(root, target), os.path.join(os.path.dirname(os.path.dirname(page_path)), target)]
    for b in bases:
        for ext in ('',) + COMPRESSION:
            p = b + ext
            if os.path.isfile(p):
                return os.path.realpath(p)
    return None

# --------------------------------------------------------------------------
# Markdown helpers
# --------------------------------------------------------------------------

# Underscores inside a word (O_RDONLY, epoll_ctl) never form emphasis in
# CommonMark, so only those at a word boundary are escaped. That keeps
# identifiers whole for the full-text index.
_MD_ESC = re.compile(r'([\\`*\[\]<>~]|(?<![A-Za-z0-9])_|_(?![A-Za-z0-9]))')
_LINE_START = re.compile(r'^([#>+=-]|\d{1,9}(?=[.)]))')
_XREF = re.compile(r'(?<![\[\\\w])(\*\*|\*)((?:[\w.:+@-]|\\_)+?)\1\((\d\w{0,8})\)')
MARK = {'B': '**', 'I': '*', 'BI': '***'}


def md_escape(t):
    return _MD_ESC.sub(r'\\\1', t)


def escape_line_start(line):
    m = _LINE_START.match(line)
    if not m:
        return line
    k = m.end() if m.group(1)[0].isdigit() else 0
    return line[:k] + '\\' + line[k:]


def _xref_sub(m):
    mark, name, sec = m.group(1), m.group(2), m.group(3)
    return '[%s%s%s(%s)](man:%s(%s))' % (mark, name, mark, sec, name.replace('\\', ''), sec)


# Unformatted references, e.g. ssh-agent(1) from mdoc .Xr or GNU pages.
_XREF_PLAIN = re.compile(
    r'(?<![\w\[\]*`/:.\\(@-])((?:\\_|[A-Za-z_])(?:[\w.+:-]|\\_)*?[\w+])'
    r'\(([1-9][a-z]{0,6})\)(?![\w(])')


def _xref_plain_sub(m):
    name, sec = m.group(1), m.group(2)
    return '[%s(%s)](man:%s(%s))' % (name, sec, name.replace('\\', ''), sec)


def linkify(md):
    md = _XREF.sub(_xref_sub, md)
    # Skip the text of links made above: the lookbehind rejects '[' and '*'.
    return _XREF_PLAIN.sub(_xref_plain_sub, md)


def _is_punct(c):
    return unicodedata.category(c)[0] in 'PS'


def _is_word(c):
    return bool(c) and not c.isspace() and not _is_punct(c)


def plain(runs):
    return ''.join(r[2] if r[0] == 'RAW' else ('' if r[0] == 'BR' else r[1]) for r in runs)


def render_runs(runs):
    """Runs are (font, text), ('RAW', markdown, plain) or ('BR', '')."""
    merged = []
    for r in runs:
        if r[0] in ('RAW', 'BR'):
            merged.append(r)
            continue
        f, t = r[0], r[1].replace('\t', ' ')
        if not t:
            continue
        if merged and merged[-1][0] == f:
            merged[-1] = (f, merged[-1][1] + t)
        else:
            merged.append((f, t))
    vis = [plain([r]) for r in merged]
    out = []
    for idx, r in enumerate(merged):
        f = r[0]
        if f == 'RAW':
            out.append(r[1])
            continue
        if f == 'BR':
            out.append('\\\n')
            continue
        t = r[1]
        core = t.strip()
        if not core or (f not in MARK and f != 'C'):
            out.append(md_escape(t))
            continue
        lead = t[:len(t) - len(t.lstrip())]
        trail = t[len(t.rstrip()):]
        if f == 'C':
            tick = '``' if '`' in core else '`'
            pad = ' ' if tick == '``' else ''
            out.append(lead + tick + pad + core + pad + tick + trail)
            continue
        # CommonMark emphasis does not open/close between punctuation and a
        # letter, so move edge punctuation outside the markers when needed.
        prev = ''.join(vis[:idx])[-1:]
        nxt = ''.join(vis[idx + 1:])[:1]
        if not lead and _is_word(prev):
            while core and _is_punct(core[0]):
                lead += core[0]
                core = core[1:]
        if not trail and _is_word(nxt):
            while core and _is_punct(core[-1]):
                trail = core[-1] + trail
                core = core[:-1]
        if not core:
            out.append(md_escape(lead + trail))
            continue
        m = MARK[f]
        out.append(md_escape(lead) + m + md_escape(core) + m + md_escape(trail))
    return ''.join(out)


def render(runs):
    lines = []
    for l in render_runs(runs).split('\n'):
        l = l.strip()
        if l:
            lines.append(escape_line_start(l))
    return linkify('\n'.join(lines))


def code_fence(lines):
    fence = '```'
    while any(l.lstrip().startswith(fence) for l in lines):
        fence += '`'
    return [fence] + lines + [fence]

# --------------------------------------------------------------------------
# roff escapes
# --------------------------------------------------------------------------

SPECIAL = {
    'em': '—', 'en': '–', 'hy': '-', 'mi': '−', 'pl': '+', 'eq': '=',
    'bu': '•', 'aq': "'", 'dq': '"', 'lq': '“', 'rq': '”', 'oq': '‘',
    'cq': '’', 'Bq': '„', 'bq': '‚', 'ga': '`', 'ha': '^', 'ti': '~',
    'rs': '\\', 'sl': '/', 'ba': '|', 'or': '|', 'br': '│', 'ul': '_', 'ru': '_',
    'at': '@', 'sh': '#', 'Do': '$', 'Eu': '€', 'eu': '€', 'ct': '¢',
    'Po': '£', 'Ye': '¥', 'co': '©', 'rg': '®', 'tm': '™',
    'de': '°', 'mu': '×', 'di': '÷', '+-': '±', '<=': '≤',
    '>=': '≥', '!=': '≠', '==': '≡', '~~': '≈', '~=': '≅',
    'ap': '∼', '->': '→', '<-': '←', '<>': '↔', 'ua': '↑',
    'da': '↓', 'rA': '⇒', 'lA': '⇐', 'hA': '⇔', 'uA': '⇑',
    'dA': '⇓', 'sc': '§', 'ps': '¶', 'dg': '†', 'dd': '‡',
    'Fo': '«', 'Fc': '»', 'fo': '‹', 'fc': '›', 'r!': '¡',
    'r?': '¿', 'aa': '´', 'a-': '¯', 'a.': '˙', 'a^': '^',
    'ab': '˘', 'ac': '¸', 'ad': '¨', 'ah': 'ˇ', 'ao': '˚',
    'a~': '~', 'ho': '˛', 'a"': '˝', 'ss': 'ß', 'AE': 'Æ',
    'ae': 'æ', 'OE': 'Œ', 'oe': 'œ', '/o': 'ø', '/O': 'Ø',
    '.i': 'ı', 'TP': 'Þ', 'Tp': 'þ', '-D': 'Ð', 'Sd': 'ð',
    'fi': 'fi', 'fl': 'fl', 'ff': 'ff', 'Fi': 'ffi', 'Fl': 'ffl', 'sq': '□',
    'ci': '○', 'lz': '◊', '12': '½', '14': '¼', '34': '¾',
    'S1': '¹', 'S2': '²', 'S3': '³', 'mc': 'µ', 'no': '¬',
    'tno': '¬', 'if': '∞', 'sr': '√', 'pd': '∂', 'gr': '∇',
    'is': '∫', 'es': '∅', 'mo': '∈', 'nm': '∉', 'sb': '⊂',
    'sp': '⊃', 'ib': '⊆', 'ip': '⊇', 'cu': '∪', 'ca': '∩',
    'fa': '∀', 'te': '∃', 'tf': '∴', 'pt': '∝', 'AN': '∧',
    'OR': '∨', 'md': '⋅', 'pc': '·', 'lh': '☜', 'rh': '☞',
    'OK': '✓', 'Of': 'ª', 'Om': 'º', '<<': '≪', '>>': '≫',
    'fm': '′', 'sd': '″', 'lB': '[', 'rB': ']', 'lC': '{', 'rC': '}',
    'la': '⟨', 'ra': '⟩', 'bv': '|', 'ts': 'ς', 'hbar': 'ℏ',
    'radicalex': '', 'sqrtex': '', 'ul': '_', 'char92': '\\',
}
_GREEK = 'abgdezyhiklmncoprstufxqw'
_GREEK_U = 'αβγδεζηθικλμνξοπρστυφχψω'
for _a, _u in zip(_GREEK, _GREEK_U):
    SPECIAL['*' + _a] = _u
    SPECIAL['*' + _a.upper()] = _u.upper()
_ACCENTS = {"'": '́', '`': '̀', '^': '̂', ':': '̈', '"': '̈',
            '~': '̃', ',': '̧', 'v': '̌', 'o': '̊'}


def special(name):
    if name in SPECIAL:
        return SPECIAL[name]
    m = re.fullmatch(r'u([0-9A-Fa-f]{4,6}(?:_[0-9A-Fa-f]{4,6})*)', name)
    if m:
        try:
            return unicodedata.normalize('NFC', ''.join(chr(int(h, 16)) for h in m.group(1).split('_')))
        except ValueError:
            return ''
    m = re.fullmatch(r'char(\d+)', name)
    if m:
        return chr(int(m.group(1)))
    if len(name) == 2 and name[0] in _ACCENTS and name[1].isalpha():
        return unicodedata.normalize('NFC', name[1] + _ACCENTS[name[0]])
    if len(name) == 2 and name[1] in _ACCENTS and name[0].isalpha():
        return unicodedata.normalize('NFC', name[0] + _ACCENTS[name[1]])
    return ''


def read_ident(s, i):
    """Escape argument of the form x, (xx or [name]."""
    if i >= len(s):
        return '', i
    c = s[i]
    if c == '(':
        return s[i + 1:i + 3], i + 3
    if c == '[':
        j = s.find(']', i)
        if j < 0:
            return s[i + 1:], len(s)
        return s[i + 1:j], j + 1
    return c, i + 1


def read_delim(s, i):
    """Escape argument of the form 'text' (any delimiter)."""
    if i >= len(s):
        return '', i
    d = s[i]
    j = i + 1
    while j < len(s):
        if s[j] == '\\':
            j += 2
            continue
        if s[j] == d:
            return s[i + 1:j], j + 1
        j += 1
    return s[i + 1:], len(s)


def skip_size(s, i):
    n = len(s)
    if i < n and s[i] in '+-':
        i += 1
    if i < n and s[i] == '(':
        return i + 3
    if i < n and s[i] == '[':
        j = s.find(']', i)
        return n if j < 0 else j + 1
    if i < n and s[i] in '\'"':
        return read_delim(s, i)[1]
    if i < n and s[i] in '+-':
        i += 1
    if i < n and s[i].isdigit():
        if s[i] in '123' and i + 1 < n and s[i + 1].isdigit():
            return i + 2
        return i + 1
    return i


def norm_font(name):
    if name in ('P', ''):
        return 'P'
    if name in ('1', 'R'):
        return 'R'
    if name == '2':
        return 'I'
    if name == '3':
        return 'B'
    if name == '4':
        return 'BI'
    if name.startswith('C') or name in ('TT', 'V'):
        return 'C'
    b, it = 'B' in name, 'I' in name
    return 'BI' if b and it else 'B' if b else 'I' if it else 'R'


def parse_args(s):
    args, i, n = [], 0, len(s)
    while i < n:
        while i < n and s[i] in ' \t':
            i += 1
        if i >= n:
            break
        buf = []
        if s[i] == '"':
            i += 1
            while i < n:
                c = s[i]
                if c == '"':
                    if i + 1 < n and s[i + 1] == '"':
                        buf.append('"')
                        i += 2
                        continue
                    i += 1
                    break
                if c == '\\' and i + 1 < n:
                    buf.append(s[i:i + 2])
                    i += 2
                    continue
                buf.append(c)
                i += 1
        else:
            while i < n and s[i] not in ' \t':
                if s[i] == '\\' and i + 1 < n:
                    buf.append(s[i:i + 2])
                    i += 2
                    continue
                buf.append(s[i])
                i += 1
        args.append(''.join(buf))
    return args


def eval_num(expr):
    toks = re.findall(r'\d*\.?\d+[uicpPmMnvsf]?|<=|>=|==|<\?|>\?|[-+*/%<>=&:()!]', expr)
    pos = 0

    def atom():
        nonlocal pos
        if pos >= len(toks):
            return 0
        t = toks[pos]
        pos += 1
        if t == '(':
            v = expr_()
            if pos < len(toks) and toks[pos] == ')':
                pos += 1
            return v
        if t == '-':
            return -atom()
        if t == '+':
            return atom()
        if t == '!':
            return 0 if atom() > 0 else 1
        m = re.match(r'\d*\.?\d+', t)
        return float(m.group()) if m else 0

    def expr_():
        nonlocal pos
        v = atom()
        while pos < len(toks) and toks[pos] != ')':
            op = toks[pos]
            pos += 1
            r = atom()
            if op == '+': v += r
            elif op == '-': v -= r
            elif op == '*': v *= r
            elif op == '/': v = v / r if r else 0
            elif op == '%': v = v % r if r else 0
            elif op == '<': v = int(v < r)
            elif op == '>': v = int(v > r)
            elif op == '<=': v = int(v <= r)
            elif op == '>=': v = int(v >= r)
            elif op in ('=', '=='): v = int(v == r)
            elif op == '&': v = int(v > 0 and r > 0)
            elif op == ':': v = int(v > 0 or r > 0)
            elif op == '<?': v = min(v, r)
            elif op == '>?': v = max(v, r)
        return v

    try:
        return expr_()
    except Exception:
        return 0

# --------------------------------------------------------------------------
# groff rendering (tables and fallback)
# --------------------------------------------------------------------------

def groff_text(src, width=100):
    r = subprocess.run(['groff', '-k', '-t', '-mandoc', '-Tutf8', '-P-cbou',
                        '-rLL=%dn' % width, '-rcR=1'],
                       input=src.encode('utf-8'), capture_output=True, timeout=60)
    return r.stdout.decode('utf-8', 'replace')


def render_table(lines):
    try:
        out = groff_text('.TH TBLXQZ 7\n' + '\n'.join(lines) + '\n', 110)
    except Exception:
        return [l for l in lines]
    res = [l.rstrip() for l in out.split('\n') if 'TBLXQZ' not in l]
    while res and not res[0].strip():
        res.pop(0)
    while res and not res[-1].strip():
        res.pop()
    return textwrap.dedent('\n'.join(res)).split('\n') if res else []


def parse_name_text(text):
    t = ' '.join(text.split())
    t = t.replace('\\', '')
    parts = re.split(r'\s+[-‐–—−]{1,2}\s+', t, maxsplit=1)
    if len(parts) == 2:
        names = [n.strip().strip('*`') for n in parts[0].split(',')]
        return [n for n in names if n], parts[1].strip()
    return [], t


def synopsis_text(markdown):
    """A page's SYNOPSIS (or SYNOPSIS AND DESCRIPTION) as plain text, up to its feature test macros: code blocks as
    they are, the rest without links, emphasis and escapes."""
    m = re.search(r'^#* *SYNOPSIS[A-Z ]*\n(.*?)(?=^#{1,3} |^[A-Z][A-Z ]+$|\Z)', markdown, re.S | re.M)
    if not m:
        return ''
    parts = m.group(1).split('Feature Test Macro')[0].split('```')
    for i in range(0, len(parts), 2):       # outside the fences
        t = re.sub(r'\[([^]]*)\]\([^)]*\)', r'\1', parts[i])
        t = re.sub(r'\*', '', t)
        parts[i] = re.sub(r'\\(.)', r'\1', t)
    return '\n'.join(parts)


NO_KIND = re.compile(r'\d(perl|pm|am|attr|readline|head)')   # modules, attributes, headers


CAPITALS = re.compile(r'[A-Z][A-Z0-9]*(_[A-Z0-9]+)+|[A-Z]{2,}')    # FD_SET, SD_EVENT_ON, MAX


# What the pages of section 7 are about, from the start of their summary (a few by their names): the first that
# matches. The rest are reference.
OVERVIEW_TOPICS = [
    ('license', lambda n, s, su: re.search(r'\blicen[cs]e\b|\bfunding\b', su, re.I)),
    ('charset', lambda n, s, su: re.search(r'character set|\bunicode\b|special characters', su, re.I)),
    ('boot', lambda n, s, su: n.startswith('dracut.') or re.search(r'\bboot|kernel command line', su, re.I)),
    # OpenSSL's pages, keys and authentication
    ('crypto', lambda n, s, su: s == '7ssl' or re.search(r'keyrings?$', n) or n in ('gnupg', 'PAM')),
    ('network', lambda n, s, su: not n.startswith('qemu-') and re.search(
        r'protocol|\bsockets?\b|address famil|network device|routing|\bARP\b|\bICMP\b|AF_NETLINK|VSOCK|X\.25|'
        r'service curve|packet interface|hostname resolution', su, re.I)),
    # languages and syntaxes (not the references that mention a language: cmake-commands' "CMake Language Command
    # Reference")
    ('language', lambda n, s, su: re.search(
        r'syntax|^[\w ]*\blanguage( reference)?$|language reference for|formatting language|markup language|'
        r'regular expressions|globbing|operator precedence|generator expressions|search patterns|'
        r'revisions and ranges|time and date specifications|uniform resource identifier|mail addressing|'
        r'version number format', su, re.I)),
    # the kernel's and the C library's facilities (gitnamespaces is Git's; the QEMU references' summaries list their
    # chapters, sockets and devices among them)
    ('kernel', lambda n, s, su: not re.match(r'git|qemu-', n) and re.search(
        r'\bkernel\b|I/O event notification|namespaces?\b|capabilities|control groups|filesystem events|futex|'
        r'user-space locking|signals|scheduling|virtual ELF|io_uring|asynchronous I/O|access-control|confine|'
        r'processor and memory|Non-Uniform Memory|Memory Protection|SPU filesystem|extended attributes|inode|'
        r'pathname is resolved|symbolic link|pipes|named pipe|pseudoterminal|message queues|semaphores|'
        r'shared memory|interprocess|timers|process identifiers|eBPF|device management|Hardware Database|'
        r'randomness|POSIX threads|Threads Library|dynamic linker|terminal driver', su, re.I)),
]


def overview_topic(name, section, summary):
    su = summary[:80]       # (some summaries go on with the page's contents: qemu-qmp-ref's, cmake-variables')
    for topic, matches in OVERVIEW_TOPICS:
        if matches(name, section, su):
            return topic
    return 'reference'


def entry_kind(name, section, page_name, page_section, markdown, summary=''):
    """What a name is, for the viewer's icons: faq (a page of questions and answers, in any section); in sections 2 and
    3, function, macro (one that takes arguments), struct (or union), enum, type (another typedef), constant, variable
    or unimplemented (a system call Linux doesn't have); in section 7, what its page is about (overview_topic):
    license, charset, boot, crypto, network, language, kernel or reference; None for the rest: other sections,
    overviews and modules of sections 2 and 3. The name is its page's own or an alias of it; summary is the page's.

    In sections 2 and 3, in order:
      * its declaration in its page's synopsis: WEOF, a #define on a 3type page, is a constant;
      * its section (or its page's, if its own is a bare number): 2type and 3type are types, 2const and 3const
        constants;
      * **name**() in the page's text (man-pages writes functions so): a function;
      * a name in capitals (SD_EVENT_ON, F_SETLK): a constant;
      * else the kind of its page's own name.
    A function is a macro if #define declares it, if its name is in capitals (FD_SET) or if the text calls it one
    ("The **assert**() macro")."""
    if re.search(r'faq', page_name, re.I) or re.search(r'frequently asked questions', summary, re.I):
        return 'faq'
    if section[:1] == '7':
        if page_section[:1] != '7':     # sigevent(7), an alias of sigevent(3type): the page's kind
            return entry_kind(page_name, page_section, page_name, page_section, markdown, summary)
        return overview_topic(page_name, section, summary)
    if section[:1] not in ('2', '3'):
        return None
    sec = section if len(section) > 1 else page_section
    if NO_KIND.fullmatch(sec):
        return None
    if re.search(r'\bunimplemented system calls\b', summary, re.I):
        return 'unimplemented'
    kind = declared_kind(name, synopsis_text(markdown))
    if not kind:
        if 'type' in sec[1:]:
            return 'type'
        if 'const' in sec[1:]:
            return 'constant'
        if re.search(r'\*\*' + re.escape(md_escape(name)) + r'\*\*\(\)', markdown):
            kind = 'function'
    if kind == 'function':
        m = re.escape(md_escape(name))
        if CAPITALS.fullmatch(name) or re.search(
                r'\*\*' + m + r'\*\*(\(\))?\s+macros?\b|\bmacros?\s+\*\*' + m + r'\*\*', markdown):
            return 'macro'
    if kind:
        return kind
    if CAPITALS.fullmatch(name):
        return 'constant'
    if name != page_name:
        return entry_kind(page_name, page_section, page_name, page_section, markdown, summary)
    return None


def declared_kind(name, synopsis):
    """How a synopsis declares a name: see entry_kind. None if it doesn't."""
    n = re.escape(name)
    s = synopsis
    if re.search(r'#\s*define\s+' + n + r'\(', s):
        return 'macro'
    if re.search(r'#\s*define\s+' + n + r'\b', s):
        return 'constant'
    m = re.search(r'\b(struct|union|enum)\s+' + n + r'\s*\{', s)
    if m:
        return 'enum' if m.group(1) == 'enum' else 'struct'
    m = re.search(r'\}\s*' + n + r'\s*;', s)        # typedef struct { ... } div_t;
    if m:
        opened = re.findall(r'\btypedef\s+(struct|union|enum)\b', s[:m.start()])
        if opened:
            return 'enum' if opened[-1] == 'enum' else 'struct'
    m = re.search(r'\btypedef\b([^;{}]*)\b' + n + r'\s*;', s)
    if m:
        return 'enum' if re.search(r'\benum\b', m.group(1)) else 'type'
    # a call, but not a reference such as open(2)
    if re.search(r'(^|[\s*])' + n + r'\s*\((?!\d\w*\))', s, re.M) or re.search(r'syscall\(\s*SYS_' + n + r'\b', s):
        return 'function'
    if re.search(r'\bextern\b[^;(]*\b' + n + r'\b[^;(]*;', s):
        return 'variable'
    if re.search(r'^\s*' + n + r'\s*$', s, re.M):     # alone on its line: INFINITY
        return 'constant'
    return None


def title_lines(name, section, th):
    lines = ['# %s(%s)' % (md_escape(name), section)]
    info = [md_escape(' '.join(x.split())) for x in th[2:5] if x and x.strip()]
    if info:
        lines += ['', '*' + ' · '.join(info) + '*']
    return lines


def groff_fallback(text, name, section):
    """Render with groff and wrap each section in a code block."""
    out = groff_text(text).split('\n')
    nonblank = [i for i, l in enumerate(out) if l.strip()]
    if len(nonblank) >= 2:
        out = out[nonblank[0] + 1:nonblank[-1]]
    md, body, heading = [], [], None
    name_text = []

    def flush():
        if heading == 'NAME':
            name_text.append(' '.join(body))
        b = textwrap.dedent('\n'.join(body)).strip('\n')
        if b:
            md.extend([''] + code_fence(b.split('\n')))

    for l in out:
        if l.strip() and not l[0].isspace():
            flush()
            body = []
            heading = l.strip()
            md.extend(['', '## ' + md_escape(heading)])
        else:
            body.append(l.rstrip())
    flush()
    names, summary = parse_name_text(' '.join(name_text))
    doc = '\n'.join(title_lines(name, section, []) + md).strip() + '\n'
    return {'markdown': doc, 'summary': summary, 'names': names, 'title': name}


def mdoc_to_man(text):
    """Translate an mdoc(7) page to man(7) with mandoc, for ManConverter.

    mandoc's own -Tmarkdown output is not used: it accepts only mdoc input, and
    it mixes blockquotes with tab-indented text that CommonMark reads as code.
    """
    r = subprocess.run(['mandoc', '-Tman'], input=text.encode('utf-8'),
                       capture_output=True, timeout=60)
    out = r.stdout.decode('utf-8', 'replace')
    if r.returncode > 1 or '.TH' not in out:
        raise RuntimeError('mandoc failed: ' + r.stderr.decode('utf-8', 'replace')[:200])
    return out


# --------------------------------------------------------------------------
# man(7) to Markdown
# --------------------------------------------------------------------------

FONT_MACROS = {'B': ('B',), 'I': ('I',), 'SB': ('B',), 'SM': ('R',),
               'BI': ('B', 'I'), 'BR': ('B', 'R'), 'IB': ('I', 'B'),
               'IR': ('I', 'R'), 'RB': ('R', 'B'), 'RI': ('R', 'I')}
BULLETS = {'•', '*', '-', 'o', '+', '—', '–', '·', '−'}
IGNORED = set('''PD DT ad na hy nh ll ps vs ta UC AT IX ns rs lf mso tm tm1 tmc ev ss cs bd
tr fam hw pc lg kern cflags char fchar fschar schar rr ec eo cc c2 ab ne fl hc
ft0 lt po pl pn nm nn mk rt ch wh dt it itc em ul cu uf vpt warn warnscale
nroff troff opt pso sy fp ftr fzoom feature color defcolor gcolor fcolor
sizes special fspecial chop substring length index shc soquiet blm lsm
nx rd return shift while break continue spreadwarn tkf trf trin trnt
psbb pev pm pnr ptr pline backtrace aln sty linetabs ecs ecr device
devicem output asciify unformat writec writem write close open opena
hpf hpfa hpfcode hla hlm hym hys ig1 LINKSTYLE PT BT HY UN'''.split())


class Item:
    __slots__ = ('depth', 'mindent', 'tags', 'inline', 'emitted')

    def __init__(self, depth, mindent, inline):
        self.depth, self.mindent, self.inline = depth, mindent, inline
        self.tags, self.emitted = [], False


class ManConverter:
    def __init__(self, text, root, path, name, section):
        self.lines = preprocess(text)
        self.pos = 0
        self.root, self.path, self.name, self.section = root, path, name, section
        self.strings = {'R': '®', 'Tm': '™', 'lq': '“', 'rq': '”',
                        '.T': 'utf8', 'S': '', 'HF': 'B'}
        self.regs = {'.g': 1, '.x': 1, '.y': 23, '.H': 24, '.V': 40, '.l': 1560,
                     '.u': 1, 'cR': 1, 'LL': 1560}
        self.macros = {}
        self.font, self.prev_font = 'R', 'R'
        self.out, self.par, self.cont = [], [], False
        self.items, self.depth = [], 0
        self.nofill, self.code, self.code_auto = False, None, False
        self.expect_tag, self.expect_heading, self.next_font = False, 0, None
        self.ie_stack, self.th, self.sect, self.name_text = [], [], '', []
        self.link = None
        self.expansions = 0
        self.includes = 0

    # ---- output plumbing ------------------------------------------------
    def block(self, lines):
        if self.out and self.out[-1] != '':
            self.out.append('')
        self.out.extend(lines)

    def item_header(self, it):
        pad = ' ' * it.mindent
        tags = it.tags or ['']
        res = []
        for k, t in enumerate(tags):
            prefix = pad + ('- ' if k == 0 else '  ')
            suffix = ' \\' if k < len(tags) - 1 else ''
            res.append((prefix + t + suffix).rstrip())
        return res

    def emit_content(self, lines, inline_ok):
        for k, it in enumerate(self.items):
            if it.emitted:
                continue
            if k == len(self.items) - 1 and inline_ok and it.inline:
                head = ' ' * it.mindent + '- ' + (it.tags[0] + ' ' if it.tags else '')
                pad = ' ' * (it.mindent + 2)
                self.block([head + lines[0]] + [pad + l for l in lines[1:]])
                it.emitted = True
                return
            self.block(self.item_header(it))
            it.emitted = True
        pad = ' ' * (2 * len(self.items))
        self.block([pad + l if l else '' for l in lines])

    def emit_pending(self):
        for it in self.items:
            if not it.emitted:
                self.block(self.item_header(it))
                it.emitted = True

    def close_items(self, depth):
        while self.items and self.items[-1].depth >= depth:
            self.emit_pending()
            self.items.pop()

    def flush_par(self):
        runs, self.par, self.cont = self.par, [], False
        self.link = None
        while runs and runs[-1][0] == 'BR':
            runs.pop()
        while runs and runs[0][0] == 'BR':
            runs.pop(0)
        if not runs:
            return
        if self.sect == 'NAME':
            self.name_text.append(plain(runs))
        md = render(runs)
        lines = [l for l in md.split('\n') if l.strip()]
        if lines:
            self.emit_content(lines, True)

    def add_code(self, text):
        if self.code is None:
            self.code = []
        self.code.append(text.expandtabs(8).rstrip())

    def end_code(self):
        code, self.code = self.code, None
        if not code:
            return
        while code and not code[-1].strip():
            code.pop()
        while code and not code[0].strip():
            code.pop(0)
        if code:
            self.emit_code(textwrap.dedent('\n'.join(code)).split('\n'))

    def emit_code(self, lines):
        self.emit_content(code_fence(lines), False)

    def flush_code(self):
        self.end_code()
        self.code_auto = False

    def break_all(self):
        self.flush_par()
        self.flush_code()
        self.close_items(0)
        self.depth = 0
        self.nofill = False
        self.expect_tag = False

    def set_font(self, f):
        if f == 'P':
            self.font, self.prev_font = self.prev_font, self.font
        else:
            self.prev_font, self.font = self.font, f

    # ---- escapes ----------------------------------------------------------
    def interpolate(self, s, depth=0):
        if '\\' not in s:
            return s
        out, i, n, again = [], 0, len(s), False
        while i < n:
            c = s[i]
            if c != '\\' or i + 1 >= n:
                out.append(c)
                i += 1
                continue
            e = s[i + 1]
            if e == '*':
                bracket = s[i + 2:i + 3] == '['
                name, i = read_ident(s, i + 2)
                if bracket:
                    name = (name.split() or [''])[0]
                val = self.strings.get(name, '')
                out.append(val)
                again = again or '\\' in val
            elif e == 'n':
                k = i + 2
                if k < n and s[k] in '+-':
                    k += 1
                name, i = read_ident(s, k)
                v = self.regs.get(name, 0)
                out.append(str(int(v)) if isinstance(v, (int, float)) else str(v))
            else:
                out.append(s[i:i + 2])
                i += 2
        r = ''.join(out)
        if again and depth < 8:
            return self.interpolate(r, depth + 1)
        return r

    def inline_runs(self, s):
        runs, buf, cont = [], [], False

        def flush():
            if buf:
                runs.append((self.font, ''.join(buf)))
                buf.clear()

        i, n = 0, len(s)
        while i < n:
            c = s[i]
            if c != '\\':
                buf.append(c)
                i += 1
                continue
            if i + 1 >= n:
                break
            e = s[i + 1]
            i += 2
            if e == 'f':
                name, i = read_ident(s, i)
                flush()
                self.set_font(norm_font(name))
            elif e == '-':
                buf.append('-')
            elif e in 'e\\E':
                buf.append('\\')
            elif e == '(':
                buf.append(special(s[i:i + 2]))
                i += 2
            elif e == '[':
                j = s.find(']', i)
                j = n if j < 0 else j
                buf.append(special(s[i:j]))
                i = j + 1
            elif e == 'C':
                a, i = read_delim(s, i)
                buf.append(special(a))
            elif e == 'N':
                a, i = read_delim(s, i)
                try:
                    buf.append(chr(int(a)))
                except ValueError:
                    pass
            elif e in ' ~0':
                buf.append(' ')
            elif e == 't':
                buf.append('\t')
            elif e == 'c':
                cont = True
            elif e in "'":
                buf.append("'")
            elif e == '`':
                buf.append('`')
            elif e == '.':
                buf.append('.')
            elif e == 's':
                i = skip_size(s, i)
            elif e in '!?':
                i = n
            elif e in 'hvwxolLDXbRZABHSTU':
                a, i = read_delim(s, i)
                if e in 'oZ':
                    sub = re.sub(r'\\.', '', a)
                    buf.append(sub[:1] if e == 'o' else sub)
            elif e in 'gkmMnFVY*$':
                _, i = read_ident(s, i)
            elif e in '"#':
                break
            elif e in '&|^:%,/){}druazp\n':
                pass
            else:
                buf.append(e)
        flush()
        return runs, cont

    # ---- input --------------------------------------------------------------
    def add_runs(self, runs, cont=False):
        if self.expect_heading:
            self.heading(self.expect_heading, plain(runs))
            self.expect_heading = 0
            return
        if self.expect_tag:
            self.expect_tag = False
            if self.items:
                self.items[-1].tags.append(' '.join(render(runs).split('\n')))
                return
        if self.nofill:
            self.add_code(plain(runs))
            return
        if self.code_auto:
            self.flush_code()
        if self.par and not self.cont and self.par[-1][0] != 'BR':
            self.par.append((self.font, '\n'))
        self.par.extend(runs)
        self.cont = cont

    def heading(self, level, text):
        text = ' '.join(text.split())
        if not text:
            return
        if level == 2:
            self.sect = text.upper()
        self.block(['#' * level + ' ' + md_escape(text)])

    def text_line(self, line):
        if self.expect_heading or self.expect_tag:
            if not line.strip():
                return
            runs, cont = self.inline_runs(line.strip())
            self.add_runs(runs, cont)
            return
        if self.nofill:
            runs, _ = self.inline_runs(line)
            self.add_code(plain(runs))
            return
        if not line.strip():
            if self.code_auto:
                self.add_code('')
            else:
                self.flush_par()
            return
        if line[0] in ' \t':
            if not self.code_auto:
                self.flush_par()
                self.code_auto = True
            runs, _ = self.inline_runs(line)
            self.add_code(plain(runs))
            return
        if self.code_auto:
            self.flush_code()
        if self.next_font:
            self.set_font(self.next_font)
            runs, cont = self.inline_runs(line)
            self.set_font('R')
            self.next_font = None
        else:
            runs, cont = self.inline_runs(line)
        self.add_runs(runs, cont)

    def take_block(self, body):
        body = body.lstrip()
        if not body.startswith('\\{'):
            return [body] if body else []
        depth, out, text = 0, [], body
        while True:
            depth += text.count('\\{') - text.count('\\}')
            out.append(text)
            if depth <= 0 or self.pos >= len(self.lines):
                break
            text = self.lines[self.pos]
            self.pos += 1
        res = []
        for l in out:
            l = l.replace('\\{', '').replace('\\}', '')
            if l.strip() and l.strip() not in ('.', "'"):
                res.append(l.lstrip() if not res else l)
        return res

    def parse_cond(self, s):
        s = s.lstrip()
        neg = False
        while s.startswith('!'):
            neg = not neg
            s = s[1:]
        c = s[:1]
        if c and c in 'ntoevh' and (len(s) == 1 or not s[1].isalnum()):
            val = c in 'no'
            rest = s[1:]
        elif c and c in 'drcFSm' and len(s) > 1 and s[1] in ' \t':
            parts = s[2:].lstrip().split(None, 1)
            nm = parts[0] if parts else ''
            rest = parts[1] if len(parts) > 1 else ''
            if c == 'd':
                val = nm in self.strings or nm in self.macros
            elif c == 'r':
                val = nm in self.regs
            else:
                val = True
        elif c and c in '\'"/|#:;,^@':
            parts = s.split(c, 3)
            if len(parts) >= 4:
                val = parts[1] == parts[2]
                rest = parts[3]
            else:
                val, rest = False, ''
        else:
            m = re.match(r'\S+', s)
            expr = m.group(0) if m else ''
            val = eval_num(expr) > 0
            rest = s[len(expr):]
        return (val != neg), rest

    def include(self, target):
        if self.includes > 20:
            return
        p = resolve_include(self.root, self.path, target)
        if not p:
            return
        self.includes += 1
        self.lines[self.pos:self.pos] = preprocess(read_page(p))

    @staticmethod
    def is_end(line, end):
        """True for the line that ends .de/.ig: '..' (spaces allowed) or '.END'."""
        m = re.match(r"^[.']\s*(\S*)", line)
        return bool(m) and (m.group(1) == end or (end == '.' and m.group(1).startswith('.')))

    def skip_until(self, end):
        while self.pos < len(self.lines):
            l = self.lines[self.pos]
            self.pos += 1
            if self.is_end(l, end):
                return

    def expand_macro(self, name, rest):
        self.expansions += 1
        if self.expansions > 20000:
            return
        args = parse_args(rest)

        def arg(m):
            k = m.group(1)
            if k == '*':
                return ' '.join(args)
            if k == '@':
                return ' '.join('"%s"' % a for a in args)
            if k == '#':
                return str(len(args))
            k = k.strip('([]')
            idx = int(k) if k.isdigit() else 0
            if idx == 0:
                return name
            return args[idx - 1] if idx <= len(args) else ''

        body = []
        for l in self.macros[name]:
            l = re.sub(r'\\\\?\$(\d|\*|@|#|\(\d\d|\[\d+\])', arg, l)
            body.append(l.replace('\\\\', '\\'))
        self.lines[self.pos:self.pos] = body

    def request(self, line):
        body = line[1:].lstrip(' \t')
        m = re.match(r'[^\s\\]+', body)
        if not m:
            return
        name, rest = m.group(0), body[m.end():]
        if name == 'do':
            self.request('.' + rest.lstrip())
            return
        if self.code_auto and name not in ('br', 'sp', 'ft', 'if', 'ie', 'el', 'ds', 'nr'):
            self.flush_code()

        # requests whose arguments are not interpolated
        if name in ('de', 'de1', 'dei', 'am', 'am1'):
            args = rest.split()
            nm = args[0] if args else ''
            end = args[1] if len(args) > 1 else '.'
            body_lines = []
            while self.pos < len(self.lines):
                l = self.lines[self.pos]
                self.pos += 1
                if self.is_end(l, end):
                    break
                body_lines.append(l)
            if nm:
                old = self.macros.get(nm, []) if name.startswith('am') else []
                self.macros[nm] = old + body_lines
            return
        if name == 'ig':
            args = rest.split()
            self.skip_until(args[0] if args else '.')
            return
        if name in ('if', 'ie'):
            val, body_text = self.parse_cond(self.interpolate(rest))
            if name == 'ie':
                self.ie_stack.append(val)
            lines = self.take_block(body_text)
            if val:
                self.lines[self.pos:self.pos] = lines
            return
        if name == 'el':
            val = not self.ie_stack.pop() if self.ie_stack else False
            lines = self.take_block(rest)
            if val:
                self.lines[self.pos:self.pos] = lines
            return

        rest = self.interpolate(rest)
        if name in ('ds', 'ds1', 'as', 'as1'):
            m = re.match(r'\s*(\S+)\s?(.*)$', rest)
            if m:
                val = m.group(2).lstrip()
                if val.startswith('"'):
                    val = val[1:]
                val = val.replace('\\\\', '\\')
                if name.startswith('as'):
                    val = self.strings.get(m.group(1), '') + val
                self.strings[m.group(1)] = val
            return
        if name == 'nr':
            a = rest.split()
            if a:
                expr = a[1] if len(a) > 1 else '0'
                v = eval_num(expr)
                if expr[:1] in '+-' and a[0] in self.regs:
                    v = self.regs.get(a[0], 0) + v
                self.regs[a[0]] = v
            return
        if name in ('rm', 'rr'):
            for nm in rest.split():
                self.macros.pop(nm, None)
                self.strings.pop(nm, None)
                self.regs.pop(nm, None)
            return
        if name in ('als', 'rn'):
            a = rest.split()
            if len(a) == 2:
                src, dst = (a[1], a[0]) if name == 'als' else (a[0], a[1])
                for d in (self.macros, self.strings):
                    if src in d:
                        d[dst] = d[src]
                        if name == 'rn':
                            del d[src]
            return

        handler = getattr(self, 'r_' + name, None) if re.fullmatch(r'\w+', name) else None
        if handler:
            handler(rest)
        elif name in FONT_MACROS:
            self.font_macro(name, rest)
        elif name in self.macros:
            self.expand_macro(name, rest)
        # anything else is formatting we cannot express in Markdown

    # ---- man(7) macros ------------------------------------------------------
    def r_TH(self, rest):
        self.th = []
        for a in parse_args(rest):
            runs, _ = self.inline_runs(a)
            self.th.append(plain(runs))
        self.set_font('R')

    def r_SH(self, rest, level=2):
        self.break_all()
        args = parse_args(rest)
        if args:
            runs, _ = self.inline_runs(' '.join(args))
            self.set_font('R')
            self.heading(level, plain(runs))
        else:
            self.expect_heading = level

    def r_SS(self, rest):
        self.r_SH(rest, 3)

    def r_PP(self, rest):
        self.flush_par()
        if self.nofill and self.code:
            self.add_code('')      # paragraph break inside .nf: keep one block
            return
        self.end_code()
        self.close_items(self.depth)
    r_LP = r_P = r_HP = r_PP

    def r_TP(self, rest):
        self.flush_par()
        self.end_code()
        self.close_items(self.depth)
        self.items.append(Item(self.depth, 2 * len(self.items), False))
        self.expect_tag = True

    def r_TQ(self, rest):
        if self.items and not self.items[-1].emitted and not self.par:
            self.expect_tag = True
        else:
            self.r_TP(rest)

    def r_IP(self, rest):
        args = parse_args(rest)
        self.flush_par()
        self.end_code()
        tag = args[0] if args else ''
        if not tag.strip():
            return
        self.close_items(self.depth)
        it = Item(self.depth, 2 * len(self.items), True)
        self.items.append(it)
        runs, _ = self.inline_runs(tag)
        if plain(runs).strip() not in BULLETS:
            it.tags.append(' '.join(render(runs).split('\n')))

    def r_RS(self, rest):
        self.flush_par()
        self.end_code()
        self.depth += 1

    def r_RE(self, rest):
        self.flush_par()
        self.end_code()
        self.close_items(self.depth)
        self.depth = max(0, self.depth - 1)

    def r_nf(self, rest):
        self.flush_par()
        self.nofill = True
    r_EX = r_Vb = r_nf

    def r_fi(self, rest):
        self.end_code()
        self.nofill = False
    r_EE = r_Ve = r_fi

    def r_br(self, rest):
        if not self.nofill and not self.code_auto and self.par:
            self.par.append(('BR', ''))

    def r_sp(self, rest):
        if self.nofill or self.code_auto:
            self.add_code('')
        else:
            self.flush_par()
    r_Sp = r_sp

    def r_in(self, rest):
        if not self.nofill:
            self.flush_par()
    r_ti = r_bp = r_ce = r_in

    def r_ft(self, rest):
        a = rest.split()
        self.set_font(norm_font(a[0]) if a else 'P')

    def r_nop(self, rest):
        self.text_line(rest.lstrip())

    def r_so(self, rest):
        a = parse_args(rest)
        if a:
            self.include(a[0])

    def font_macro(self, name, rest):
        fonts = FONT_MACROS[name]
        args = parse_args(rest)
        if not args:
            if len(fonts) == 1:
                self.next_font = fonts[0]
            return
        runs, cont = [], False
        if len(fonts) == 1:
            self.set_font(fonts[0])
            runs, cont = self.inline_runs(' '.join(args))
        else:
            for k, a in enumerate(args):
                self.set_font(fonts[k % 2])
                r, cont = self.inline_runs(a)
                runs += r
        self.set_font('R')
        self.add_runs(runs, cont)

    def r_UR(self, rest, mail=False):
        a = parse_args(rest)
        self.link = (a[0] if a else '', len(self.par), mail)

    def r_MT(self, rest):
        self.r_UR(rest, True)

    def r_UE(self, rest):
        if not self.link:
            return
        url, start, mail = self.link
        self.link = None
        runs = self.par[start:]
        del self.par[start:]
        txt = ' '.join(plain(runs).split())
        href = ('mailto:' + url) if mail else url
        href = href.replace(' ', '%20').replace('<', '%3C').replace('>', '%3E')
        md = '[%s](<%s>)' % (md_escape(txt), href) if txt else '<%s>' % href
        # the space before the link: it came with the link's text, or (no text) is owed to the text before it
        if (runs and plain(runs[:1]).isspace()) or (not runs and start > 0):
            self.par.append(('R', '\n'))
        self.par.append(('RAW', md, txt or url))
        a = parse_args(rest)
        if a:
            r, _ = self.inline_runs(a[0])
            self.par.extend(r)
        self.cont = False
    r_ME = r_UE

    def r_MR(self, rest):
        a = parse_args(rest)
        if len(a) < 2:
            return
        nm, sec = re.sub(r'\\.', '', a[0]), re.sub(r'\\.', '', a[1])
        runs = [('RAW', '[**%s**(%s)](man:%s(%s))' % (md_escape(nm), sec, nm, sec),
                 '%s(%s)' % (nm, sec))]
        if len(a) > 2:
            r, _ = self.inline_runs(a[2])
            runs += r
        self.add_runs(runs)

    def r_SY(self, rest):
        self.flush_par()
        self.end_code()
        a = parse_args(rest)
        if a:
            self.add_runs(self.styled(a[0], 'B'))

    def styled(self, text, font):
        """Runs for text in font, honouring escapes inside it; font is reset after."""
        self.set_font(font)
        runs, _ = self.inline_runs(text)
        self.set_font('R')
        return runs

    def r_OP(self, rest):
        a = parse_args(rest)
        if not a:
            return
        runs = [('R', '[')] + self.styled(a[0], 'B')
        if len(a) > 1:
            runs += [('R', ' ')] + self.styled(a[1], 'I')
        runs.append(('R', ']'))
        self.add_runs(runs)

    def r_YS(self, rest):
        self.flush_par()

    def r_TS(self, rest):
        self.flush_par()
        self.end_code()
        tbl = ['.TS']
        while self.pos < len(self.lines):
            l = self.lines[self.pos]
            self.pos += 1
            tbl.append(self.interpolate(l))
            if re.match(r"^[.']\s*TE\b", l):
                break
        lines = render_table(tbl)
        if lines:
            self.emit_code(lines)

    def r_EQ(self, rest):
        self.skip_until('EN')

    def r_PS(self, rest):
        self.skip_until('PE')

    # ---- driver -------------------------------------------------------------
    def convert(self):
        while self.pos < len(self.lines):
            line = self.lines[self.pos]
            self.pos += 1
            if line[:1] in ('.', "'"):
                self.request(line)
            else:
                self.text_line(line)
        self.break_all()
        body = []
        for l in self.out:          # collapse runs of blank lines
            if l or (body and body[-1]):
                body.append(l)
        doc = '\n'.join(title_lines(self.name, self.section, self.th) + [''] + body)
        names, summary = parse_name_text(' '.join(self.name_text))
        title = self.th[0] if self.th else self.name
        return {'markdown': doc.strip() + '\n', 'summary': summary,
                'names': names, 'title': title}

# --------------------------------------------------------------------------
# Worker
# --------------------------------------------------------------------------

def process_file(job):
    path, root, name, section, use_mandoc = job
    try:
        text = read_page(path)
    except Exception as e:
        return {'kind': 'error', 'path': path, 'error': 'read: %s' % e}
    target = so_stub_target(text)
    if target:
        return {'kind': 'alias', 'path': path, 'target': resolve_include(root, path, target),
                'so': target}
    fmt = detect_format(text)
    warning = None
    try:
        if fmt == 'mdoc':
            if use_mandoc:
                res = ManConverter(mdoc_to_man(text), root, path, name, section).convert()
            else:
                res = groff_fallback(text, name, section)
                fmt = 'text'
        else:
            res = ManConverter(text, root, path, name, section).convert()
    except Exception as e:
        warning = '%s: %s' % (type(e).__name__, e)
        try:
            res = groff_fallback(text, name, section)
            fmt = 'text'
        except Exception as e2:
            return {'kind': 'error', 'path': path, 'error': '%s; fallback: %s' % (warning, e2)}
    res.update(kind='page', path=path, format=fmt, warning=warning)
    return res

# --------------------------------------------------------------------------
# Scanning and database
# --------------------------------------------------------------------------

def scan(roots, only):
    entries = []
    for root in roots:
        root = os.path.abspath(os.path.expanduser(root))
        if not os.path.isdir(root):
            print('warning: %s is not a directory' % root, file=sys.stderr)
            continue
        for d in sorted(os.listdir(root)):
            if not re.fullmatch(r'man[0-9nl]\w*', d):
                continue
            full = os.path.join(root, d)
            if not os.path.isdir(full):
                continue
            for f in sorted(os.listdir(full)):
                p = os.path.join(full, f)
                base = f
                for c in COMPRESSION:
                    if base.endswith(c):
                        base = base[:-len(c)]
                        break
                if '.' not in base:
                    continue
                nm, sec = base.rsplit('.', 1)
                if not nm or not sec or sec[0] not in '0123456789nl':
                    continue
                if only and not any(fnmatch.fnmatch('%s.%s' % (nm, sec), o) for o in only):
                    continue
                if os.path.isdir(p):
                    continue
                entries.append((p, root, nm, sec))
    return entries


def load_dpkg_owners():
    owners = {}
    d = '/var/lib/dpkg/info'
    if not os.path.isdir(d):
        return owners
    for f in os.listdir(d):
        if not f.endswith('.list'):
            continue
        pkg = f[:-5].split(':')[0]
        try:
            with open(os.path.join(d, f), encoding='utf-8', errors='replace') as fh:
                for line in fh:
                    if '/man/' in line:
                        owners[line.rstrip('\n')] = pkg
        except OSError:
            pass
    return owners


SCHEMA = """
CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT);
CREATE TABLE pages(
    id       INTEGER PRIMARY KEY,
    name     TEXT NOT NULL,
    section  TEXT NOT NULL,      -- full section suffix: 2, 3, 3p, 1ssl, ...
    chapter  TEXT NOT NULL,      -- first character of section: 1..9, n, l
    title    TEXT,               -- first argument of .TH
    summary  TEXT,               -- description from the NAME section
    package  TEXT,               -- owning Debian package, when known
    source   TEXT,               -- path of the source file
    format   TEXT,               -- man, mdoc, or text (groff fallback)
    markdown TEXT NOT NULL,
    kind     TEXT,               -- function, macro, struct, enum, type, constant, variable, unimplemented, faq;
                                 -- in section 7 license, charset, boot, crypto, network, language, kernel,
                                 -- reference (entry_kind); NULL: none of those
    UNIQUE(name, section));
CREATE INDEX pages_name ON pages(name COLLATE NOCASE);
CREATE TABLE aliases(
    name    TEXT NOT NULL,
    section TEXT NOT NULL,
    page_id INTEGER NOT NULL REFERENCES pages(id),
    kind    TEXT,               -- as pages.kind, for this name
    PRIMARY KEY(name, section)) WITHOUT ROWID;
CREATE INDEX aliases_name ON aliases(name COLLATE NOCASE);
CREATE VIEW names AS
    SELECT name, section, id AS page_id, 0 AS is_alias, kind FROM pages
    UNION ALL
    SELECT name, section, page_id, 1, kind FROM aliases;
CREATE VIRTUAL TABLE pages_fts USING fts5(
    name, summary, markdown,
    content='pages', content_rowid='id',
    tokenize="unicode61 tokenchars '_'");
"""


def main():
    ap = argparse.ArgumentParser(description='Convert man pages to Markdown in a SQLite database.')
    ap.add_argument('roots', nargs='*', default=['/usr/share/man'],
                    help='man directories holding man1..man9 (default: /usr/share/man)')
    ap.add_argument('-o', '--output', default='mandb.sqlite', help='database to create')
    ap.add_argument('-j', '--jobs', type=int, default=os.cpu_count() or 4)
    ap.add_argument('--only', action='append', default=[],
                    help='convert only NAME.SECTION matching this glob (repeatable)')
    ap.add_argument('--dump-md', metavar='DIR', help='also write each page as DIR/manN/NAME.SEC.md')
    ap.add_argument('--no-mandoc', action='store_true', help='do not use mandoc for mdoc pages')
    ap.add_argument('-v', '--verbose', action='store_true', help='list every warning')
    args = ap.parse_args()

    if not shutil.which('groff'):
        sys.exit('groff is required (apt install groff-base)')
    use_mandoc = not args.no_mandoc and shutil.which('mandoc') is not None
    if not use_mandoc and not args.no_mandoc:
        print('note: mandoc not found; mdoc pages will be rendered as text '
              '(apt install mandoc for better results)', file=sys.stderr)

    t0 = time.time()
    entries = scan(args.roots, args.only)
    owners = load_dpkg_owners()

    seen, jobs, links = set(), [], []
    for p, root, nm, sec in entries:
        if (nm, sec) in seen:
            continue
        seen.add((nm, sec))
        if os.path.islink(p):
            links.append((p, nm, sec))
        else:
            jobs.append((p, root, nm, sec, use_mandoc))
    print('%d files (%d symlinks) under %s' % (len(seen), len(links), ', '.join(args.roots)),
          file=sys.stderr)

    meta_by_path = {j[0]: j for j in jobs}
    pages, stubs, errors, warnings = [], [], [], []
    done = 0
    with ProcessPoolExecutor(max_workers=max(1, args.jobs)) as ex:
        for res in ex.map(process_file, jobs, chunksize=16):
            done += 1
            if done % 500 == 0:
                print('  %d/%d' % (done, len(jobs)), file=sys.stderr)
            p = res['path']
            if res['kind'] == 'error':
                errors.append((p, res['error']))
            elif res['kind'] == 'alias':
                _, _, nm, sec, _ = meta_by_path[p]
                if res['target']:
                    stubs.append((nm, sec, os.path.realpath(p), res['target']))
                else:
                    errors.append((p, 'unresolved .so ' + res['so']))
            else:
                _, root, nm, sec, _ = meta_by_path[p]
                if res.get('warning'):
                    warnings.append((p, res['warning']))
                res.update(name=nm, section=sec, root=root)
                pages.append(res)

    pages.sort(key=lambda r: (r['name'].lower(), r['section']))
    tmp = args.output + '.tmp'
    if os.path.exists(tmp):
        os.remove(tmp)
    db = sqlite3.connect(tmp)
    db.executescript(SCHEMA)
    by_real, by_key, by_id = {}, {}, {}
    for pid, r in enumerate(pages, 1):
        db.execute('INSERT INTO pages VALUES (?,?,?,?,?,?,?,?,?,?,?)', (
            pid, r['name'], r['section'], r['section'][0], r['title'], r['summary'],
            owners.get(r['path']), r['path'], r['format'], r['markdown'],
            entry_kind(r['name'], r['section'], r['name'], r['section'], r['markdown'], r['summary'] or '')))
        by_id[pid] = r
        by_real[os.path.realpath(r['path'])] = pid
        by_key[(r['name'], r['section'])] = pid
        if args.dump_md:
            d = os.path.join(args.dump_md, 'man' + r['section'][0])
            os.makedirs(d, exist_ok=True)
            with open(os.path.join(d, '%s.%s.md' % (r['name'], r['section'])), 'w',
                      encoding='utf-8') as fh:
                fh.write(r['markdown'])

    # .so stubs and symlinks: follow chains of redirections to a real page
    redirect = {src: dst for _, _, src, dst in stubs}

    def resolve(real):
        for _ in range(10):
            if real in by_real:
                return by_real[real]
            if real not in redirect:
                return None
            real = redirect[real]
        return None

    alias_rows, unresolved = [], 0
    for nm, sec, src, dst in stubs:
        pid = resolve(dst)
        if pid:
            alias_rows.append((nm, sec, pid))
        else:
            unresolved += 1
    for p, nm, sec in links:
        pid = resolve(os.path.realpath(p))
        if pid:
            alias_rows.append((nm, sec, pid))
        else:
            unresolved += 1

    def add_alias(nm, sec, pid):
        r = by_id[pid]
        db.execute('INSERT OR IGNORE INTO aliases VALUES (?,?,?,?)', (
            nm, sec, pid, entry_kind(nm, sec, r['name'], r['section'], r['markdown'], r['summary'] or '')))

    for nm, sec, pid in alias_rows:
        if (nm, sec) not in by_key:
            add_alias(nm, sec, pid)
    # names listed in a page's NAME section (whatis entries)
    for r in pages:
        pid = by_key[(r['name'], r['section'])]
        for nm in r['names']:
            if nm != r['name'] and re.fullmatch(r'[\w.:+@-]{1,80}', nm) \
                    and (nm, r['section']) not in by_key:
                add_alias(nm, r['section'], pid)

    db.execute("INSERT INTO pages_fts(pages_fts) VALUES('rebuild')")
    n_alias = db.execute('SELECT count(*) FROM aliases').fetchone()[0]
    mandoc_ver = ''
    if use_mandoc:
        mandoc_ver = 'yes'
    meta = {
        'generator': 'build_mandb.py ' + VERSION,
        'created': time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime()),
        'roots': os.pathsep.join(args.roots),
        'pages': str(len(pages)),
        'aliases': str(n_alias),
        'mandoc': mandoc_ver or 'no',
        'link_scheme': 'man:NAME(SECTION)',
    }
    try:
        with open('/etc/os-release') as fh:
            for line in fh:
                if line.startswith('PRETTY_NAME='):
                    meta['os'] = line.split('=', 1)[1].strip().strip('"')
    except OSError:
        pass
    db.executemany('INSERT INTO meta VALUES (?,?)', meta.items())
    db.commit()
    db.execute('VACUUM')
    db.close()
    os.replace(tmp, args.output)

    fmt_counts = {}
    for r in pages:
        fmt_counts[r['format']] = fmt_counts.get(r['format'], 0) + 1
    print('%d pages (%s), %d aliases, %d unresolved links, %d errors, %d fallbacks, %.1fs -> %s' % (
        len(pages), ', '.join('%s %d' % kv for kv in sorted(fmt_counts.items())), n_alias,
        unresolved, len(errors), len(warnings), time.time() - t0, args.output), file=sys.stderr)
    for p, e in (errors + warnings)[:None if args.verbose else 15]:
        print('  %s: %s' % (p, e), file=sys.stderr)


if __name__ == '__main__':
    main()
