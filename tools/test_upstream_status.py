#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
"""Checks upstream_status.assess on made-up releases; no network."""
import datetime, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from upstream_status import assess, fix_for, place

D = datetime.date
TODAY = D(2026, 10, 20)


def kinds(releases, stable=(), current=None, today=TODAY, zerodays=()):
    return sorted(k for k, _ in assess(155, releases, list(stable), current or {}, today,
                                       zerodays))


desktop_155 = [((155, 0, 8059, 39), D(2026, 10, 8), '0.19.2.1')]
android_155 = [((155, 0, 8059, 39), D(2026, 10, 8), '155.0.8059.39.0')]
android_156 = [((156, 0, 8078, 25), D(2026, 10, 18), '156.0.8078.25.0')] + android_155
v39 = (155, 0, 8059, 39)

# Both on the milestone, stable not ahead: nothing due.
assert kinds({'oganesson': desktop_155, 'tennessine': android_155}, [(v39, D(2026, 10, 6))]) == []
# One upstream on 156: wait for the other, and the leader stays on 155.
assert kinds({'oganesson': desktop_155, 'tennessine': android_156},
             current={'oganesson': v39, 'tennessine': v39}) == ['waiting']
# Both on 156: move.
desktop_156 = [((156, 0, 8078, 25), D(2026, 10, 19), '0.20.0.1')] + desktop_155
assert kinds({'oganesson': desktop_156, 'tennessine': android_156},
             current={'oganesson': v39, 'tennessine': v39}) == ['milestone', 'update', 'update']
# A newer release in the milestone is taken without waiting for the other upstream.
android_41 = [((155, 0, 8059, 41), D(2026, 10, 15), '155.0.8059.41.0')] + android_155
assert kinds({'oganesson': desktop_155, 'tennessine': android_41},
             current={'oganesson': v39, 'tennessine': v39}) == ['update']
# Stable ahead of what the upstreams offer: security only after the grace period.
stable = [((155, 0, 8059, 50), D(2026, 10, 10)), (v39, D(2026, 10, 6))]
both = {'oganesson': desktop_155, 'tennessine': android_155}
assert kinds(both, stable, today=D(2026, 10, 16)) == []
assert kinds(both, stable, today=D(2026, 10, 18)) == ['security', 'security']
# An exploit in the wild: no grace period, and the milestone rule doesn't hold
# it back. A product already on the fix is left alone.
fixed_in_156 = [((156, 0, 8078, 25), D(2026, 10, 19), ['CVE-2026-1'])]
assert kinds({'oganesson': desktop_155, 'tennessine': android_156}, current={'oganesson': v39,
             'tennessine': (156, 0, 8078, 25)}, zerodays=fixed_in_156) == ['waiting', 'zeroday']
fixed_in_39 = [(v39, D(2026, 10, 8), ['CVE-2026-2'])]
assert kinds(both, current={'oganesson': v39, 'tennessine': v39}, zerodays=fixed_in_39) == []
# A zero-day fix is placed in each milestone: on 2026-11-09 an Extended Stable post for 156 named
# CVE-2026-125350 before the 157 post did, and 157.0.8103.38 still lacked the fix.
posts = [(D(2026, 11, 9), (156, 0, 8078, 96), 'CVE-2026-125350 in the wild'),
         (D(2026, 11, 9), (157, 0, 8103, 50), 'CVE-2026-125350 in the wild'),
         (D(2026, 11, 11), (157, 0, 8103, 78), 'CVE-2026-125350, again')]
fixes, unplaced = place({'CVE-2026-125350', 'CVE-2026-9'}, posts)
assert sorted(fixes) == [((156, 0, 8078, 96), D(2026, 11, 9), ['CVE-2026-125350']),
                         ((157, 0, 8103, 50), D(2026, 11, 9), ['CVE-2026-125350'])]
assert unplaced == ['CVE-2026-9']
v157_38 = (157, 0, 8103, 38)
desktop_157 = [((157, 0, 8103, 50), D(2026, 11, 9), '0.21.2.1')]
found = assess(157, {'oganesson': desktop_157}, [], {'oganesson': v157_38}, D(2026, 11, 9), fixes)
assert sorted(k for k, _ in found) == ['update', 'zeroday']
# A later milestone's post that names the CVE again doesn't make ours, on its own milestone's
# fix, due for an update.
again = fixes + [((158, 0, 8127, 36), D(2026, 11, 17), ['CVE-2026-125350'])]
desktop_157_78 = [((157, 0, 8103, 78), D(2026, 11, 11), '0.21.3.1')]
found = assess(157, {'oganesson': desktop_157_78}, [], {'oganesson': (157, 0, 8103, 78)},
               D(2026, 11, 18), again)
assert found == [], found
# An upstream release in the next milestone counts only past that milestone's fix.
fixes_157_158 = [((157, 0, 8103, 90), D(2026, 11, 20), ['CVE-2026-3']),
                 ((158, 0, 8127, 36), D(2026, 11, 17), ['CVE-2026-3'])]
helium = [((158, 0, 8127, 36), D(2026, 11, 18), '0.22.1.1'),
          ((158, 0, 8127, 20), D(2026, 11, 16), '0.22.0.1'),
          ((157, 0, 8103, 78), D(2026, 11, 11), '0.21.3.1')]
found = assess(157, {'oganesson': helium}, [], {'oganesson': (157, 0, 8103, 78)},
               D(2026, 11, 20), fixes_157_158)
assert [text for kind, text in found if kind == 'zeroday'][0].endswith('0.22.1.1 has it: take it now')
# Without a fix in its own milestone, a version is judged by the earliest one.
assert fix_for((158, 0, 8127, 20), 'CVE-2026-125350', fixes)[0] == (156, 0, 8078, 96)

# Where the versions come from, with get and github_releases replaced: Helium's Chromium is its
# chromium_version.txt at the tag, helium-linux's that of its helium-chromium submodule's commit,
# and a checkout's that of its helium submodule.
import base64, tempfile
import upstream_status


def chromium_version_file(text):
    return {'content': base64.b64encode(text.encode()).decode()}


answers = {
    'imputnet/helium/contents/chromium_version.txt?ref=0.22.6': chromium_version_file('158.0.8127.100\n'),
    'imputnet/helium/contents/chromium_version.txt?ref=0.21.3': chromium_version_file('157.0.8103.78\n'),
    'imputnet/helium/contents/chromium_version.txt?ref=f00d': chromium_version_file('158.0.8127.107\n'),
    'imputnet/helium-linux/contents/helium-chromium?ref=0.22.6.1': {'sha': 'f00d'},
}
upstream_status.get = lambda url: answers[url.split('/repos/', 1)[1]]
upstream_status.github_releases = lambda repo: [('0.22.6', D(2026, 12, 2)), ('0.21.3', D(2026, 11, 11))]
assert upstream_status.helium_chromium('0.22.6') == (158, 0, 8127, 100)
assert upstream_status.helium_linux_chromium('0.22.6.1') == (158, 0, 8127, 107)
assert upstream_status.upstream_releases('helium', 'imputnet/helium', 158) == [
    ((158, 0, 8127, 100), D(2026, 12, 2), '0.22.6')]
with tempfile.TemporaryDirectory() as desktop, tempfile.TemporaryDirectory() as android:
    for root, text in ((desktop, '158.0.8127.107\n'), (android, '158.0.8127.100\n')):
        (Path(root) / 'helium').mkdir()
        (Path(root) / 'helium/chromium_version.txt').write_text(text)
    assert upstream_status.current_versions(desktop, android) == {
        'oganesson': (158, 0, 8127, 107), 'tennessine': (158, 0, 8127, 100)}
print('ok')
