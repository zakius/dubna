#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
"""release_notes.py on a throwaway repo: the first release lists the latest
changes, a later one the changes since its tag, docs-only commits are left
out, a merged pull request shows as its title and its steps, which are dubna's
commits where it moves the submodule, a release without changes says it's a
rebuild, and notes that touch WebExtensions end with the Firefox test score."""
import json
import subprocess
import tempfile
import unittest
from pathlib import Path

from release_notes import notes

SKIP = ['docs/', '*.md', '.github/']


class ReleaseNotesTest(unittest.TestCase):

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.repo = self.tmp.name
        self.git('init', '-q')

    def tearDown(self):
        self.tmp.cleanup()

    def git(self, *args, repo=None):
        return subprocess.run(['git', '-C', repo or self.repo, '-c', 'user.name=t', '-c',
                               'user.email=t@t', *args], check=True, capture_output=True,
                              text=True).stdout.strip()

    def commit(self, path, subject, repo=None, text=None):
        file = Path(repo or self.repo, path)
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(text or subject)
        self.git('add', '-A', repo=repo)
        self.git('commit', '-q', '-m', subject, repo=repo)

    def score(self):
        path = Path(self.tmp.name, 'score.json')
        path.write_text(json.dumps({'date': '2026-11-16', 'browser': 'oganesson 157.0.1',
                                    'passing': 3, 'ported': 13, 'total': 843}))
        return path

    def test_first_release(self):
        self.commit('src/a.cc', 'Feature A')
        self.commit('docs/a.md', 'Docs: A')
        self.commit('src/b.cc', 'Feature B')
        text = notes(self.repo, SKIP, limit=1)
        self.assertIn('First release on GitHub', text)
        self.assertIn('Feature B', text)
        self.assertNotIn('Feature A', text)  # past the limit
        self.assertNotIn('Docs: A', text)

    def test_since_previous_release(self):
        self.commit('src/a.cc', 'Feature A')
        self.git('tag', 'v1')
        self.commit('README.md', 'README: wording')
        self.commit('.github/workflows/r.yml', 'CI')
        self.commit('src/b.cc', 'Feature B')
        text = notes(self.repo, SKIP, limit=20)
        self.assertTrue(text.startswith('Changes since v1:'))
        self.assertIn('Feature B', text)
        for left_out in ('Feature A', 'README', 'CI'):
            self.assertNotIn(left_out, text)

    def merge(self, number, title, *commits):
        """Merges a pull request with COMMITS, functions that make them, as GitHub does."""
        self.git('checkout', '-q', '-b', f'pr{number}')
        for commit in commits:
            commit()
        self.git('checkout', '-q', '-')
        self.git('merge', '-q', '--no-ff', '-m', f'Merge pull request #{number} from o/pr{number}',
                 '-m', title, f'pr{number}')

    def changes(self):
        """The notes' lines after "Changes since"."""
        return notes(self.repo, SKIP, limit=20).split('\n\n', 1)[1].splitlines()

    def test_pull_request(self):
        """Its title, and its steps when it has more than one."""
        self.commit('src/a.cc', 'Feature A')
        self.git('tag', 'v1')
        self.merge(1, 'Feature B', lambda: self.commit('src/b.cc', 'Add B'))
        self.merge(2, 'Features C and D', lambda: self.commit('src/c.cc', 'Feature C'),
                   lambda: self.commit('docs/c.md', 'Docs: C'),
                   lambda: self.commit('src/d.cc', 'Feature D'))
        self.merge(3, 'Docs', lambda: self.commit('docs/e.md', 'Docs: E'))
        self.assertEqual(self.changes(), ['- Features C and D (#2)', '  - Feature C',
                                          '  - Feature D', '- Feature B (#1)'])

    def test_many_steps(self):
        self.commit('src/a.cc', 'Feature A')
        self.git('tag', 'v1')
        self.merge(1, 'A batch', *[lambda n=n: self.commit(f'src/{n}.cc', f'Step {n}')
                                   for n in range(1, 12)])
        changes = self.changes()
        self.assertEqual(changes[:2] + changes[-2:],
                         ['- A batch (#1)', '  - Step 1', '  - Step 8', '  - and 3 more'])

    def test_pull_request_that_moves_dubna(self):
        """dubna's commits that ship are the steps, not the browser's moves to them."""
        dubna = Path(self.repo, 'dubna')
        dubna.mkdir()
        dubna = str(dubna)
        self.git('init', '-q', repo=dubna)
        self.commit('src/a.cc', 'Feature A', repo=dubna)
        self.commit('README.md', 'Move dubna')
        self.git('tag', 'v1')
        before = self.git('rev-parse', 'HEAD', repo=dubna)
        self.commit('patches/b.patch', 'dubna: B (#7)', repo=dubna)
        self.commit('patches/other.patch', "Only the other browser's", repo=dubna)
        self.commit('site/b.html', 'Site: B', repo=dubna)
        self.merge(1, 'The batch',
                   lambda: self.commit('patches/series', 'Move dubna for B',
                                       text='dubna/patches/b.patch\n'),
                   lambda: self.commit('src/c.cc', 'C'))
        batch = ['- The batch (#1)', '  - C', '  - dubna: B (zakius/dubna#7)']
        self.assertEqual(self.changes(), batch)
        # oganesson's series names the patches from its own patches/. This move brings
        # no commit of dubna's, but takes up an older patch.
        self.commit('site/b2.html', 'Site: B again', repo=dubna)
        self.merge(4, 'The other patch too',
                   lambda: self.commit('patches/series', 'Take up the other patch',
                                       text='../dubna/patches/b.patch\n../dubna/patches/other.patch\n'))
        self.assertEqual(self.changes(), ['- The other patch too (#4)', *batch])
        self.commit('patches/other.patch', 'The other patch, changed', repo=dubna)
        self.merge(5, 'Move dubna', lambda: self.commit('README.md', 'Move dubna'))
        self.assertEqual(self.changes(), ['- Move dubna (#5)', '- The other patch too (#4)', *batch])
        # Only what doesn't ship changed in dubna.
        self.git('tag', '-d', 'v1')  # both tags are of the same second
        self.git('tag', 'v2')
        self.commit('site/c.html', 'Site: C', repo=dubna)
        self.merge(2, 'Move dubna', lambda: self.commit('README.md', 'Move dubna for the site'))
        self.assertIn('A rebuild of v2', notes(self.repo, SKIP, limit=20))
        # A move back takes a change out.
        self.git('checkout', '-q', before, repo=dubna)
        self.merge(3, 'Take B back', lambda: self.commit('README.md', 'Move dubna back'))
        self.assertEqual(self.changes(), ['- Take B back (#3)'])

    def test_skip_pattern(self):
        self.commit('src/a.cc', 'Feature A')
        self.git('tag', 'v1')
        self.commit('tools/a_test.py', 'Test A')
        self.commit('tools/names.py', 'The name')
        text = notes(self.repo, ['tools/*_test.py'], limit=20)
        self.assertIn('The name', text)
        self.assertNotIn('Test A', text)

    def test_rebuild(self):
        self.commit('src/a.cc', 'Feature A')
        self.git('tag', 'v1')
        self.commit('docs/a.md', 'Docs: A')
        self.assertEqual(notes(self.repo, SKIP, limit=20),
                         'A rebuild of v1, without changes to the browser.')

    def test_score_when_a_subject_names_webextensions(self):
        self.commit('src/a.cc', 'Feature A')
        self.git('tag', 'v1')
        self.commit('src/b.cc', 'Firefox add-ons: tabs.query')
        text = notes(self.repo, SKIP, limit=20, score=self.score())
        self.assertTrue(text.endswith("\n\nFirefox's WebExtensions tests: 3 of 843 pass "
                                      '(13 ported so far), on oganesson 157.0.1, 2026-11-16.'))

    def test_no_score_without_webextensions(self):
        self.commit('src/a.cc', 'Feature A')
        self.git('tag', 'v1')
        self.commit('src/b.cc', 'Feature B')
        self.commit('docs/c.md', 'WebExtensions climb: docs')  # left out of the notes
        text = notes(self.repo, SKIP, limit=20, score=self.score())
        self.assertNotIn('Firefox', text)

    def test_score_when_dubna_webextensions_changed(self):
        dubna = Path(self.repo, 'dubna')
        dubna.mkdir()
        dubna = str(dubna)
        self.git('init', '-q', repo=dubna)
        self.commit('src/a.cc', 'Feature A', repo=dubna)
        self.commit('README.md', 'Move dubna')
        self.git('tag', 'v1')
        self.commit('src/b.cc', 'Feature B', repo=dubna)
        self.commit('README.md', 'Move dubna: feature B')
        self.assertNotIn('Firefox', notes(self.repo, SKIP, limit=20, score=self.score()))
        self.git('tag', 'v2')
        self.commit('webextensions/score/x.json', 'Scores', repo=dubna)
        self.commit('README.md', 'Move dubna: tests ported')
        self.assertIn("Firefox's WebExtensions tests: 3 of 843",
                      notes(self.repo, SKIP, limit=20, score=self.score()))


if __name__ == '__main__':
    unittest.main()
