import importlib.util
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location(
    'make_word_lists', Path(__file__).resolve().parents[1] / 'tools/words/make_word_lists.py')
words = importlib.util.module_from_spec(spec)
spec.loader.exec_module(words)


class WordListTest(unittest.TestCase):
    def test_lines_are_sorted_unique_and_tab_separated(self):
        freq = {'gravel': 3.7, 'Gravel': 3.7, 'grave': 4.314, 'Aachen': 2.6, 'a': 7.36, 'A': 7.36, 'café': 3.75}
        lines = words.list_lines(['gravel', 'grave', 'Gravel', 'grave', 'café', 'a', 'A', 'Aachen'], freq.get)
        # A capitalised word with a lowercase twin gets 0; the twin keeps the count.
        self.assertEqual(lines, ['A\t0\n', 'a\t736\n', 'Aachen\t260\n', 'café\t375\n',
                                 'grave\t431\n', 'Gravel\t0\n', 'gravel\t370\n'])

    def test_only_ascii_letters_fold(self):
        # É is not folded: it sorts by its UTF-8 bytes, after every ASCII letter.
        self.assertLess(words.sort_key('Zoo'), words.sort_key('Éclair'))
        self.assertEqual(words.sort_key('ABC')[0], b'abc')

    def test_scowl_words_drop_the_not_suggested(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'scowl').write_text(
                "import sys\nopen('args.txt', 'w').write(' '.join(sys.argv[1:]))\n"
                "print('gravel\\nrude/!\\n\\ndon\\'t')\n")
            (root / 'scowl.db').write_bytes(b'')
            self.assertEqual(words.scowl_words(root, 60, 'B'), ['gravel', "don't"])
            args = (root / 'args.txt').read_text().split(' ')
        self.assertEqual(args[:6], ['--db', 'scowl.db', 'word-list', '60', 'B', '1'])
        self.assertIn('--categories=', args)
        self.assertEqual(args[args.index('--nosuggest') + 1], words.OFFENSIVE)

    def test_notice_names_both_sources(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'Copyright').write_text('Copyright 2000-2026 by Kevin Atkinson\n\n===\n\nUKACD terms\n')
            scowl = words.scowl_notice(root)
        self.assertNotIn('UKACD', scowl)
        text = words.licenses_text(scowl, '2026.02.25', 60, '## License\nCC BY-SA 4.0, SUBTLEX\n', '3.1.1')
        for expected in ('en-GB.txt, en-US.txt', 'SCOWL', '2026.02.25, size 60', 'Kevin Atkinson',
                         'wordfreq 3.1.1', 'Robyn Speer', 'by-sa/4.0', 'SUBTLEX'):
            self.assertIn(expected, text)

    def test_wordfreq_notice_keeps_the_citations(self):
        readme = '# wordfreq\n## Usage\nx\n## License\nCC BY-SA (see citations below)\n## Citing wordfreq\ny\n' \
                 '## Citations to work that wordfreq is built on\nBrysbaert & New 2009\n'
        notice = words.wordfreq_notice(readme)
        self.assertTrue(notice.startswith('## License'))
        self.assertNotIn('## Usage', notice)
        self.assertIn('Brysbaert & New 2009', notice)
        with self.assertRaises(SystemExit):
            words.wordfreq_notice('## Usage\nno licence here\n')

    def test_large_sizes_are_refused(self):
        with self.assertRaises(SystemExit):
            words.main(['--scowl', '.', '--scowl-version', 'x', '--out', '.', '--size', '95'])


if __name__ == '__main__':
    unittest.main()
