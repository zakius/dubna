#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
"""site.py's release notes without the network: notes become escaped paragraphs and
lists, a feed is valid RSS that links each release to its card, a Chromium update's
security line, the releases releases.html keeps, the open climb issues that
firefox-add-ons.html lists, and add-on-score.html's numbers."""
import contextlib
import datetime
import importlib.util
import io
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
from unittest.mock import patch

# Loaded by path: "import site" finds Python's own site module.
spec = importlib.util.spec_from_file_location('site_py', Path(__file__).with_name('site.py'))
site_py = importlib.util.module_from_spec(spec)
spec.loader.exec_module(site_py)
feed, notes_html, release_list = site_py.feed, site_py.notes_html, site_py.release_list
title, security_line, shown = site_py.title, site_py.security_line, site_py.shown
climb_steps = site_py.climb_steps

NOTES = '''Changes since v1:

- Tabs: <b> & friends (05a545c)
- Sync: no hash here

WebExtensions climb (zakius/dubna#85): L2 861 → 882.
'''
RELEASE = {'b': 'og', 'tag': 'v2', 'title': 'oganesson 2 (1.2)', 'date': '2026-11-15T14:23:31Z',
           'notes': NOTES, 'url': 'https://github.com/zakius/oganesson/releases/tag/v2'}


class SiteTest(unittest.TestCase):

    def test_screenshots_due(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(site_py, 'SITE', Path(tmp)):
            site = Path(tmp)
            (site / 'img').mkdir()
            (site / 'index.html').write_text(''.join(
                f'<img src="img/{name}.webp">' for name in ['new', 'old', 'old', 'missing']))
            for name in ['new', 'old']:
                (site / 'img' / f'{name}.webp').touch()
            with patch.object(site_py.time, 'time', return_value=31 * 86400), \
                    patch.object(site_py, 'git', side_effect=['86401', '86400']):
                self.assertEqual(list(site_py.screenshots_due()),
                                 ['img/missing.webp (missing)', 'img/old.webp'])

    def test_notes(self):
        self.assertEqual(notes_html(NOTES, 'oganesson'),
                         '<p>Changes since v1:</p>'
                         '<ul><li>Tabs: &lt;b&gt; &amp; friends <a href="https://github.com/zakius/'
                         'oganesson/commit/05a545c"><code>05a545c</code></a></li>'
                         '<li>Sync: no hash here</li></ul>'
                         '<p>WebExtensions climb (<a href="https://github.com/zakius/dubna/issues/85">'
                         'zakius/dubna#85</a>): L2 861 → 882.</p>')

    def test_notes_of_a_pull_request(self):
        self.assertEqual(notes_html('- A batch (#7)\n  - Step <1>\n  - Step 2\n- Alone (#8)', 'tennessine'),
                         '<ul><li>A batch <a href="https://github.com/zakius/tennessine/pull/7">#7</a>'
                         '<ul><li>Step &lt;1&gt;</li><li>Step 2</li></ul></li>'
                         '<li>Alone <a href="https://github.com/zakius/tennessine/pull/8">#8</a></li></ul>')

    def test_feed(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'releases.xml'
            feed(path, 'oganesson releases', [RELEASE])
            item = ET.parse(path).getroot().find('channel/item')
        link = 'https://dubna.zakius.xyz/releases.html#oganesson-v2'
        self.assertEqual(item.find('link').text, link)
        self.assertEqual(item.find('guid').text, link)
        self.assertEqual(item.find('pubDate').text, 'Sun, 15 Nov 2026 14:23:31 GMT')
        self.assertEqual(item.find('description').text, notes_html(NOTES, 'oganesson'))
        self.assertIn('id="oganesson-v2"', release_list([RELEASE]))

    def test_climb_steps(self):
        def issue(number, title):
            return {'repository': {'name': 'dubna'}, 'number': number, 'title': title, 'body': '',
                    'url': f'https://github.com/zakius/dubna/issues/{number}'}
        issues = [issue(1, 'Firefox add-ons: in a cell'), issue(2, 'Firefox add-ons: missing'),
                  issue(3, 'WebExtensions climb: tool work')]
        page = ('<td><a href="https://github.com/zakius/dubna/issues/1">dubna#1</a> '
                '<a href="https://github.com/zakius/dubna/issues/4">dubna#4</a></td>')
        errors = io.StringIO()
        with contextlib.redirect_stderr(errors):
            rows = climb_steps(issues, page)
        self.assertEqual(rows.count('<tr>'), 1)
        self.assertIn('<th scope="row">missing</th>', rows)
        # A cell whose issue has closed is stale.
        self.assertIn('dubna/issues/4', errors.getvalue())
        self.assertNotIn('dubna/issues/1', errors.getvalue())
        # No row is left when the cells link every issue, but no issue at all is an error.
        with contextlib.redirect_stderr(errors):
            self.assertEqual(climb_steps(issues[:1], page), '')
            with self.assertRaises(SystemExit):
                climb_steps([], page)

    def test_titles(self):
        self.assertEqual(title('ungoogled-chromium/fix-building-with-prunned-binaries'),
                         'Fix building with pruned binaries')
        self.assertEqual(title('ungoogled-chromium/remove-uneeded-ui'), 'Remove unneeded UI')
        self.assertEqual(title('inox-patchset/disable-rlz'), 'Disable RLZ')
        self.assertEqual(title('tennessine/smaller-apk'), 'Smaller APK')
        self.assertEqual(title('ungoogled-chromium/fix-building-without-mdns-and-service-discovery'),
                         'Fix building without mDNS and service discovery')

    def test_security_line(self):
        update = {'b': 'og', 'tag': 'v157.0.8103.50-1.20261110133706', 'from': (157, 0, 8103, 38),
                  'date': '2026-11-10T13:57:00Z'}
        stable = {(157, 0, 8103, 50): datetime.datetime(2026, 11, 9, 20, 47,
                                                        tzinfo=datetime.timezone.utc)}
        # 156's Extended Stable fixed it too, after 157.0.8103.38 was out.
        zerodays = [((156, 0, 8078, 96), datetime.date(2026, 11, 9), ['CVE-2026-125350']),
                    ((157, 0, 8103, 50), datetime.date(2026, 11, 9), ['CVE-2026-125350'])]
        self.assertEqual(security_line(update, stable, zerodays),
                         'Security: Chromium 157.0.8103.50 and its security fixes, 17 hours after '
                         'Chrome stable. Zero-day: it fixes CVE-2026-125350, exploited in the wild.')
        before = dict(update, tag='v157.0.8103.38-1.20261106051039', **{'from': (156, 0, 8078, 79)})
        self.assertEqual(security_line(before, {}, zerodays),
                         'Security: Chromium 157.0.8103.38 and its security fixes. None of them is '
                         'known to be exploited in the wild.')
        # From the milestone before, short of its fix, to one no post names it in.
        move = dict(update, tag='v158.0.8127.36-1.20261119194927', **{'from': (157, 0, 8103, 38)})
        self.assertIn('Zero-day: it fixes CVE-2026-125350', security_line(move, {}, zerodays))

    def test_shown(self):
        newest = [{'b': 'og', 'tag': f'v158.0.8127.88-{n}'} for n in range(60)]
        updates = [{'b': 'og', 'tag': 'v157.0.8103.50-1', 'from': (157, 0, 8103, 38)},
                   {'b': 'og', 'tag': 'v156.0.8078.79-1', 'from': (156, 0, 8078, 73)}]
        tennessine = [{'b': 'ts', 'tag': 'v158.0.8127.92-1'}]
        kept = shown(newest + tennessine + updates, 158)
        self.assertEqual(kept, newest[:50] + tennessine + updates[:1])

    def test_missing_apis(self):
        ranking = """## Manifest keys
| `container` | 1 | shortcuts |
| `user_scripts` | 1 | tampermonkey |
## Permissions
| `menus` | 46 | ublock-origin, and 45 more |
| `pkcs11` | 1 | belgium-eid |
## APIs
| `tabs.hide` | 7 | sidebery |
| `tabs.printPreview` | 3 | gesturefy |
| `tabs.queryAsync` | 2 | wikibuy |
| `windows.onUpdated` | 1 | tile-tabs-we |
| `pkcs11` | 2 | belgium-eid, other |
"""
        files = {'_api_features': '"menus": {', 'tabs': '"name": "hide"'}
        issues = [{'title': f'Firefox add-ons: {t}'} for t in (
            'menus and tabs.hide', "proxy.onRequest's tab and container", 'the pkcs11 API',
            'the user_scripts manifest key', 'tabs.print, printPreview and saveAsPDF',
            'theme.onUpdated for incognito windows')]
        rows, others = site_py.missing_apis(ranking, files, issues)
        self.assertEqual([(r['name'], r['kinds'], r['count'], r['which']) for r in rows],
                         [('tabs.printPreview', ['API'], 3, 'gesturefy'),
                          ('pkcs11', ['permission', 'API'], 2, 'belgium-eid, other'),
                          ('user_scripts', ['manifest key'], 1, 'tampermonkey')])
        self.assertEqual(others, 3)

    def test_dubna_api_files(self):
        """What dubna has is read from its own src/ and patches/."""
        files = site_py.dubna_api_files()
        for kind, name in (('APIs', 'find'), ('APIs', 'webRequest.filterResponseData'),
                           ('APIs', 'contextualIdentities.getSupportedIcons'),
                           ('Permissions', 'menus'), ('Permissions', 'tabHide')):
            self.assertTrue(site_py.dubna_has(kind, name, files), name)
        self.assertFalse(site_py.dubna_has('APIs', 'tabs.queryAsync', files))

    def test_score(self):
        def score(day, levels, addons):
            return (f'c{day}', datetime.datetime(2026, 11, day, tzinfo=datetime.timezone.utc),
                    {'date': f'2026-11-{day}', 'browser': 'oganesson 1 (Chromium 1)',
                     'levels': levels, 'addons': {str(i): {'level': l} for i, l in enumerate(addons)}})
        # The first score is from before L3 was measured.
        page = site_py.corpus_section([
            score(14, {'L0': 3, 'L1': 2, 'L2': 1}, ['L0', 'L1', 'L2']),
            score(16, {'L0': 4, 'L1': 4, 'L2': 3, 'L3': 2}, ['L1', 'L2', 'L3', 'L3'])])
        self.assertIn('4 add-ons, measured on oganesson 1, 16 Nov 2026', page)
        cells = lambda level: page.split(f'<th scope="row">{level}<')[1].split('</tr>')[0]
        self.assertIn('<td>4</td><td>1</td>', cells('L1'))
        self.assertIn('<td>2</td><td>2</td>', cells('L3'))
        self.assertIn('14 Nov 2026: L0 3, L1 2, L2 1</title>', page)
        self.assertIn('commit/c14">14 Nov 2026</a></th><td>3</td><td>2</td><td>1</td><td>–</td>', page)
        svg = ET.fromstring(page[page.index('<svg'):page.index('</svg>') + 6])
        points = {line.get('class'): len(line.get('points').split()) for line in svg.iter('polyline')}
        self.assertEqual(points, {'k0': 2, 'k1': 2, 'k2': 2, 'k3': 1})


if __name__ == '__main__':
    unittest.main()
