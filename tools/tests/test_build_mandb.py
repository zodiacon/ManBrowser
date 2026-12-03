"""Tests of build_mandb.py's roff-to-Markdown conversion.

    python3 -m unittest discover -s tools/tests -v

The tables (tbl) are rendered by groff: those tests are skipped where groff isn't installed (Windows). The others
run anywhere.
"""

import os
import shutil
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import build_mandb as b  # noqa: E402

HAVE_GROFF = shutil.which('groff') is not None


def convert(src, name='demo', section='2'):
    return b.ManConverter(src, '/nonexistent', '/nonexistent/man%s/%s.%s' % (section[0], name, section),
                          name, section).convert()


def md(src, **kw):
    return convert(src, **kw)['markdown']


class TitleAndName(unittest.TestCase):
    PAGE = r'''.TH FORK 2 2024-05-02 "Linux man-pages 6.9"
.SH NAME
fork \- create a child process
'''

    def test_title_line(self):
        out = md(self.PAGE, name='fork')
        self.assertTrue(out.startswith('# fork(2)\n'))
        self.assertIn('*2024-05-02 · Linux man-pages 6.9*', out)

    def test_summary_and_names(self):
        r = convert(self.PAGE, name='fork')
        self.assertEqual(r['summary'], 'create a child process')
        self.assertEqual(r['names'], ['fork'])
        self.assertEqual(r['title'], 'FORK')

    def test_several_names(self):
        r = convert('.TH OPEN 2 x\n.SH NAME\nopen, openat, creat \\- open and possibly create a file\n')
        self.assertEqual(r['names'], ['open', 'openat', 'creat'])
        self.assertEqual(r['summary'], 'open and possibly create a file')

    def test_section_headings(self):
        out = md('.TH T 1 x\n.SH "EXIT STATUS"\ntext\n.SS Details\nmore\n')
        self.assertIn('\n## EXIT STATUS\n', out)
        self.assertIn('\n### Details\n', out)


class Inline(unittest.TestCase):
    def body(self, text):
        return md('.TH T 2 x\n.SH DESCRIPTION\n' + text)

    def test_fonts(self):
        out = self.body('Text with \\fBbold\\fR and \\fIitalic\\fP.\n')
        self.assertIn('Text with **bold** and *italic*.', out)

    def test_font_macros(self):
        out = self.body('.B bold\n.I italic\n.BI \\-n " count"\n')
        self.assertIn('**bold**', out)
        self.assertIn('*italic*', out)
        self.assertIn('**-n** *count*', out)

    def test_markdown_characters_escaped(self):
        out = self.body('a *star*, 2 < 3, [brackets]\n')
        self.assertIn('a \\*star\\*, 2 \\< 3, \\[brackets\\]', out)

    def test_underscore_inside_a_word_kept(self):
        self.assertIn('an_underscore', self.body('an_underscore\n'))

    def test_special_characters(self):
        out = self.body('a \\(em b \\- c \\(bu d\n')
        self.assertIn('a — b - c • d', out)

    def test_line_starts_that_would_be_markdown(self):
        out = self.body('1. not a list\n.br\n# not a heading\n.br\n- not a bullet\n')
        self.assertIn('1\\. not a list', out)
        self.assertIn('\\# not a heading', out)
        self.assertIn('\\- not a bullet', out)


class CrossReferences(unittest.TestCase):
    def body(self, text):
        return md('.TH T 2 x\n.SH SEE ALSO\n' + text)

    def test_br_macro(self):
        self.assertIn('[**wait**(2)](man:wait(2))', self.body('.BR wait (2)\n'))

    def test_mr_macro(self):
        self.assertIn('[**exit**(3)](man:exit(3)).', self.body('.MR exit 3 .\n'))

    def test_section_with_suffix(self):
        self.assertIn('[**printf**(3p)](man:printf(3p))', self.body('.BR printf (3p)\n'))

    def test_function_call_isnt_a_reference(self):
        out = self.body('.BR fork ()\ncreates a process.\n')
        self.assertIn('**fork**()', out)
        self.assertNotIn('man:', out)

    def test_linkify(self):
        self.assertEqual(b.linkify('see **wait**(2) and **x**(3p)'),
                         'see [**wait**(2)](man:wait(2)) and [**x**(3p)](man:x(3p))')


class Links(unittest.TestCase):
    def test_url_with_text(self):
        out = md('.TH T 7 x\n.SH SEE ALSO\n.UR https://example.com/a\nthe site\n.UE .\n')
        self.assertIn('[the site](<https://example.com/a>).', out)

    def test_mail_without_text(self):
        out = md('.TH T 7 x\n.SH AUTHOR\nWrite to\n.MT someone@example.com\n.ME .\n')
        self.assertIn('Write to <mailto:someone@example.com>.', ' '.join(out.split()))

    def test_links_one_after_another(self):
        # (the second had no space before it; a line break is one in Markdown)
        out = md('.TH T 7 x\n.SH SEE ALSO\n.UR https://example.com/a\nthe site\n.UE .\n'
                 '.MT someone@example.com\n.ME\n')
        self.assertIn('[the site](<https://example.com/a>). <mailto:someone@example.com>', ' '.join(out.split()))


class Blocks(unittest.TestCase):
    def test_synopsis_code_block(self):
        out = md('.TH T 2 x\n.SH SYNOPSIS\n.nf\n.B #include <unistd.h>\n.P\n.B pid_t fork(void);\n.fi\n')
        self.assertIn('```\n#include <unistd.h>\n\npid_t fork(void);\n```', out)

    def test_tagged_paragraphs_are_a_list(self):
        out = md('.TH T 1 x\n.SH OPTIONS\n.TP\n.B \\-a\nAll the things.\n.TP\n.B \\-b\nSome.\n')
        self.assertIn('- **-a**\n\n  All the things.\n\n- **-b**\n\n  Some.', out)

    def test_nested_list(self):
        out = md('.TH T 1 x\n.SH OPTIONS\n.TP\n.B \\-n\nCount them.\n.RS\n.IP \\(bu 3\none\n.IP \\(bu\ntwo\n.RE\n')
        self.assertIn('- **-n**\n\n  Count them.\n\n  - one\n\n  - two', out)

    def test_paragraphs(self):
        out = md('.TH T 1 x\n.SH DESCRIPTION\nfirst\n.PP\nsecond\n')
        self.assertIn('first\n\nsecond', out)

    @unittest.skipUnless(HAVE_GROFF, 'groff renders the tables')
    def test_table_is_a_text_block(self):
        out = md('.TH T 7 x\n.SH TABLE\n.TS\nl l.\na\tb\ncc\tdd\n.TE\n')
        self.assertRegex(out, r'```\na +b\ncc +dd\n```')


class Helpers(unittest.TestCase):
    def test_detect_format(self):
        self.assertEqual(b.detect_format('.Dd Jan 1, 2024\n.Dt LS 1\n.Os\n'), 'mdoc')
        self.assertEqual(b.detect_format('.TH LS 1\n'), 'man')

    def test_so_stub(self):
        self.assertEqual(b.so_stub_target('.so man2/wait.2\n'), 'man2/wait.2')
        self.assertIsNone(b.so_stub_target('.TH X 1\n.SH NAME\nx \\- y\n'))

    def test_numbers_are_left_to_right(self):
        # roff has no precedence: 2+3*4 is (2+3)*4
        self.assertEqual(b.eval_num('2+3*4'), 20)
        self.assertEqual(b.eval_num('10-2-3'), 5)

    def test_escaping(self):
        self.assertEqual(b.md_escape('a*b [d]'), 'a\\*b \\[d\\]')


@unittest.skipUnless(os.path.isdir('/usr/share/man/man2'), 'no man pages here')
class InstalledPages(unittest.TestCase):
    """Real pages, where there are some: they convert (without the groff fallback) and have their parts."""

    def page(self, name, section):
        for ext in ('.gz', '', '.xz', '.bz2'):
            path = '/usr/share/man/man%s/%s.%s%s' % (section[0], name, section, ext)
            if os.path.exists(path):
                return b.process_file((path, '/usr/share/man', name, section, False))
        self.skipTest('%s(%s) is not installed' % (name, section))

    def test_fork(self):
        r = self.page('fork', '2')
        self.assertEqual(r['kind'], 'page')
        self.assertEqual(r['format'], 'man')
        self.assertIsNone(r['warning'])
        self.assertIn('## SYNOPSIS', r['markdown'])
        self.assertIn('(man:', r['markdown'])

    def test_a_page_with_tables(self):
        if not HAVE_GROFF:
            self.skipTest('groff renders the tables')
        r = self.page('ascii', '7')
        self.assertEqual(r['format'], 'man')
        self.assertIsNone(r['warning'])
        self.assertIn('```', r['markdown'])


if __name__ == '__main__':
    unittest.main()
