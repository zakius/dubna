#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
"""site.py's release notes without the network: notes become escaped paragraphs and
lists, a feed is valid RSS that links each release to its card, a Chromium update's
security line, and the releases releases.html keeps."""
import datetime
import importlib.util
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

# Loaded by path: "import site" finds Python's own site module.
spec = importlib.util.spec_from_file_location('site_py', Path(__file__).with_name('site.py'))
site_py = importlib.util.module_from_spec(spec)
spec.loader.exec_module(site_py)
feed, notes_html, release_list = site_py.feed, site_py.notes_html, site_py.release_list
title, security_line, shown = site_py.title, site_py.security_line, site_py.shown

NOTES = '''Changes since v1:

- Tabs: <b> & friends (05a545c)
- Sync: no hash here

WebExtensions climb (zakius/dubna#85): L2 861 → 882.
'''
RELEASE = {'b': 'og', 'tag': 'v2', 'title': 'oganesson 2 (1.2)', 'date': '2026-11-15T14:23:31Z',
           'notes': NOTES, 'url': 'https://github.com/zakius/oganesson/releases/tag/v2'}


class SiteTest(unittest.TestCase):

    def test_notes(self):
        self.assertEqual(notes_html(NOTES, 'oganesson'),
                         '<p>Changes since v1:</p>'
                         '<ul><li>Tabs: &lt;b&gt; &amp; friends <a href="https://github.com/zakius/'
                         'oganesson/commit/05a545c"><code>05a545c</code></a></li>'
                         '<li>Sync: no hash here</li></ul>'
                         '<p>WebExtensions climb (<a href="https://github.com/zakius/dubna/issues/85">'
                         'zakius/dubna#85</a>): L2 861 → 882.</p>')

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


if __name__ == '__main__':
    unittest.main()
