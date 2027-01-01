#!/usr/bin/env python3
"""dubna's site (https://dubna.zakius.xyz): build, publish, and check whether it
needs an update.

  site/site.py build      everything.html from everything.html.in and items.json,
                          and releases.html with its RSS feeds from the browsers'
                          GitHub releases (through gh), and add-on-score.html
                          from webextensions/score/ with its Git history and
                          webextensions/ranking.md,
                          into site/www with the other pages and site/img; the
                          pages' {{name}}s get the current versions, dates and
                          minimum systems (facts())
  site/site.py screenshots  site/img from oganesson's and tennessine's tools/screenshots.py
  site/site.py publish    build, then copy site/www to PUBLISH_TARGET (HOST:DIR, from .env),
                          and server/compose.yaml and nginx.conf next to it, then
                          restarts what changed; the server's windows/ folder
                          (windows/publish.sh in oganesson) is left alone
  site/site.py check      what changed in our repos since the site was last
                          reviewed (reviewed.json): patches added to or removed
                          from a series but not in items.json or still in it, and
                          commits touching what users see, missing or month-old
                          gallery images, and each browser's
                          newest release when the published site doesn't list it
                          yet (a publish fixes that, no commit needed); prints
                          nothing when the site is current
  site/site.py reviewed   record the repos' current commits in reviewed.json,
                          after updating the site

The repos are found next to dubna's main checkout (../oganesson, ../tennessine),
even from a worktree, or through OGANESSON and TENNESSINE. Only our changes are
checked: Helium's series (we move it), our own patches and docs.
"""
import datetime
import email.utils
import hashlib
import html
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

SITE = Path(__file__).resolve().parent
SITE_URL = 'https://dubna.zakius.xyz'
DUBNA = SITE.parent
sys.path.insert(0, str(DUBNA / 'tools'))
import upstream_status  # noqa: E402  pylint: disable=wrong-import-position

# The browsers sit next to dubna's main checkout, also when this is a worktree.
GIT_COMMON = subprocess.run(['git', '-C', str(DUBNA), 'rev-parse', '--path-format=absolute',
                             '--git-common-dir'], capture_output=True, text=True).stdout.strip()
SIDE = DUBNA.parent
if GIT_COMMON.endswith('/.git'):  # not a submodule's .git/modules/dubna
    SIDE = Path(GIT_COMMON).parent.parent
REPOS = {
    'dubna': DUBNA,
    'oganesson': Path(os.environ.get('OGANESSON', SIDE / 'oganesson')),
    'tennessine': Path(os.environ.get('TENNESSINE', SIDE / 'tennessine')),
}
# What users see, per repo: a commit touching these may need a site update.
WATCHED = {
    'dubna': ['patches', 'src', 'rust', 'README.md', 'webextensions/score'],
    'oganesson': ['patches', 'src', 'late', 'linux/late', 'windows/late', 'README.md',
                  'goals.md', 'docs', 'helium', 'linux/helium-linux', 'windows/helium-windows'],
    'tennessine': ['patches', 'src', 'README.md', 'goals.md', 'docs', 'helium'],
}
PAGES = ('index.html', 'install.html', 'firefox-add-ons.html')
# The longest description an everything.html item may have: past this, the page reads as a
# wall of text on a phone. Details go on a page of their own, linked with the item's "u".
WHAT_MAX = 600


def env(name):
    """NAME from the environment, else from dubna's .env, which Git ignores: where things
    are deployed stays out of the repository."""
    if name in os.environ:
        return os.environ[name]
    path = DUBNA / '.env'
    for line in path.read_text().splitlines() if path.exists() else []:
        key, _, value = line.partition('=')
        if key.strip() == name:
            return value.strip()
    sys.exit(f'site.py: set {name} in the environment or in {path}, e.g. {name}=myserver:dubna/www/')


def series(path, prefix=''):
    """Entries of a quilt series file, without .patch, with PREFIX."""
    if not path.exists():
        return []
    out = []
    for line in path.read_text().splitlines():
        line = line.split('#')[0].strip()
        if line:
            out.append(prefix + re.sub(r'\.patch$', '', line))
    return out


def ours():
    """Every patch the site lists one by one, in the repos' current state."""
    og, ts = REPOS['oganesson'], REPOS['tennessine']
    names = series(og / 'helium/patches/series')
    for entry in series(og / 'patches/series'):
        names.append(entry.removeprefix('../'))
    for late in ('late', 'linux/late', 'windows/late'):
        names += series(og / late / 'series', late + '/')
    for entry in series(ts / 'patches/series'):
        if entry.startswith('patches/tennessine/'):
            names.append(entry.removeprefix('patches/'))
        elif entry.startswith('dubna/'):
            names.append(entry)
    return set(names)


def listed(items):
    paths = set()
    for item in items:
        for path in item['p'].split(' · '):
            paths.add(path)
    return paths


def git(repo, *args):
    return subprocess.run(['git', '-C', str(repo), *args], check=True,
                          capture_output=True, text=True).stdout.strip()


def screenshots_due():
    """Use each image's commit date, since a checkout resets file timestamps."""
    cutoff = time.time() - 30 * 86400
    gallery = (SITE / 'index.html').read_text()
    for path in sorted(set(re.findall(r'src="(img/[^"]+\.webp)"', gallery))):
        image = SITE / path
        if not image.is_file():
            yield f'{path} (missing)'
            continue
        stamp = git(DUBNA, 'log', '-1', '--format=%ct', '--', str(image))
        if not stamp or int(stamp) <= cutoff:
            yield path


def check():
    items = json.loads((SITE / 'items.json').read_text())
    reviewed = json.loads((SITE / 'reviewed.json').read_text())
    report = []
    due = list(screenshots_due())
    if due:
        report.append('Screenshots missing or due for refresh (see docs/nightly.md):\n'
                      + ''.join(f'  {path}\n' for path in due))
    current, shown = ours(), listed(items)
    new = sorted(current - shown)
    gone = sorted(p for p in shown if '/' in p and p not in current and is_patch(p))
    if new:
        report.append('Patches not on the site:\n' + ''.join(f'  {p}\n' for p in new))
    if gone:
        report.append('Patches on the site but no longer in a series:\n'
                      + ''.join(f'  {p}\n' for p in gone))
    for name, repo in REPOS.items():
        log = git(repo, 'log', '--format=  %h %s', f'{reviewed[name]}..HEAD', '--',
                  *WATCHED[name])
        if log:
            report.append(f'{name}: commits since the site was reviewed:\n{log}\n')
    missing = unpublished()
    if missing:
        report.append('Releases not on the published site yet (publish it):\n'
                      + ''.join(f'  {r["title"]}\n' for r in missing))
    print('\n'.join(report), end='')


def is_patch(path):
    """Whether a site path names a patch in a series (not a source folder or a
    summary item). helium/chromium/ holds the files Helium wrote itself, which it
    moved out of its patches in 0.22.7."""
    return not path.endswith('/') and not path.startswith(('src/', 'tools/', 'README',
                                                           'dubna/README', 'helium/chromium/'))


# everything.html's areas, in page order, with their blurbs.
AREAS = [
    ('Sync', "Firefox-compatible Sync in both browsers, with your own sync server if you like. Helium's dormant sync vault is under Build & plumbing."),
    ('Extensions & uBlock', 'Full uBlock Origin, Manifest V2, Web Store and AMO installs, Chrome extensions on Android.'),
    ('Tabs & windows', 'Firefox tab placement and selection, recently-used Ctrl+Tab, tab menus, split view, web apps.'),
    ('Address bar & search', 'Search engines, suggestions, the address bar itself.'),
    ('Input & shortcuts', 'Mouse gestures, editable keyboard shortcuts, context menus, zoom.'),
    ('History', 'Switches that stop saving history.'),
    ('Media', 'Autoplay, background playback and tab sound indicators.'),
    ('De-Googling & telemetry', 'Connections to Google and telemetry, cut.'),
    ('Fingerprinting', "Fingerprinting defenses: mostly flags, Helium's noise off by default."),
    ('Network & security', 'HTTPS-first, certificate transparency, WebRTC, DNS, TLS and network flags.'),
    ('Helium services', "Helium's own servers (proxy, bangs, updates, crash reports): carried, off by default."),
    ('Importers', 'Import from other browsers.'),
    ('Settings & flags', 'Settings pages, chrome://flags entries and about:config.'),
    ('Look & layout', "Helium's redesign and layouts, toolbars, Android's bottom-first layout."),
    ('Platform & packaging', 'Linux, Windows and Android builds, repositories, profiles.'),
    ('Build & plumbing', 'Build fixes and groundwork other patches need.'),
]
# Item states: label and colour. The page's script filters on these keys.
STATES = {'on': ('on', 'var(--on)'), 'flag': ('flag', 'var(--flag)'),
          'off': ('off by default', 'var(--off)'), 'dropped': ('dropped', 'var(--drop)')}
BROWSER = {'og': 'oganesson', 'ts': 'tennessine'}


# Words in patch names that read wrong once the name becomes a heading.
WORDS = {'ublock': 'uBlock', 'mru': 'MRU', 'ntp': 'NTP', 'webrtc': 'WebRTC', 'webstore': 'Web Store',
         'pdf': 'PDF', 'pwa': 'PWA', 'rbe': 'RBE', 'jit': 'JIT', 'ext': 'extension', 'dont': "don't",
         'mv2': 'MV2', 'ui': 'UI', 'ua': 'UA', 'url': 'URL', 'urls': 'URLs', 'api': 'API', 'gcm': 'GCM',
         'hsts': 'HSTS', 'http': 'HTTP', 'https': 'HTTPS', 'id': 'ID', 'js': 'JS', 'tls': 'TLS', 'ai': 'AI',
         'devtools': 'DevTools', 'webrequest': 'webRequest', 'webapp': 'web app', 'x86': 'x86',
         'reenable': 're-enable', 'degoogle': 'de-Google', 'nativelink': 'NativeLink', 'chrome': 'Chrome',
         'rlz': 'RLZ', 'gaia': 'Gaia', 'mei': 'MEI', 'f1': 'F1', 'ipv6': 'IPv6', 'mdns': 'mDNS',
         'dial': 'DIAL', 'pac': 'PAC', 'webgl': 'WebGL', 'qr': 'QR', 'pip': 'PiP', 'pgo': 'PGO',
         'apk': 'APK', 'wasm': 'Wasm', 'v8': 'V8', 'google': 'Google', 'chromium': 'Chromium',
         'helium': 'Helium', 'brave': 'Brave', 'android': 'Android', 'windows': 'Windows',
         'safebrowsing': 'Safe Browsing', 'trustedcast': 'TrustedCast',
         'sharedfunctioninfo': 'SharedFunctionInfo', 'prunned': 'pruned', 'uneeded': 'unneeded'}


def title(p):
    """An item's heading, from its patch path or project: name."""
    if p.startswith('project:'):
        t = p[8:].replace('-', ' ')
    elif ' ' in p:
        return p
    else:
        t = (re.sub(r'\.patch$', '', p.rstrip('/').split('/')[-1]) or p).replace('-', ' ')
    t = ' '.join(WORDS.get(w.lower(), w) for w in t.split())
    return t if t.startswith(('uBlock', 'webRequest')) else t[:1].upper() + t[1:]


def everything(items):
    """everything.html's stats, filter chips, contents and list, in full so the
    page reads without JS."""
    e = html.escape
    count = lambda f: sum(1 for d in items if f(d))
    stats = ''.join(f'<div class="stat"><b>{n}</b><span>{l}</span></div>' for n, l in [
        (count(lambda d: d['b'] == 'og' and not d.get('own')), 'Helium-series patches'),
        (count(lambda d: d['b'] == 'og' and d.get('own')), 'oganesson items'),
        (count(lambda d: d['b'] == 'both'), 'shared (dubna)'),
        (count(lambda d: d['b'] == 'ts'),
         f"tennessine items, {count(lambda d: d['b'] == 'ts' and d.get('own'))} mine"),
        (count(lambda d: d['s'] == 'flag'), 'behind flags'),
        (count(lambda d: 'drop' in d['s']), 'dropped')])
    chips = ''.join(f'<button class="chipf" data-k="{k}" aria-pressed="true"><i style="background:{c}"></i>{l}</button>'
                    for k, (l, c) in STATES.items())
    toc = main = ''
    for area, blurb in AREAS:
        xs = sorted((d for d in items if d['a'] == area), key=lambda d: (not d.get('own'), d['b']))
        if not xs:
            continue
        aid = re.sub(r'\W+', '-', area).lower()
        toc += f'<a href="#{aid}">{e(area)}<span>{len(xs)}</span></a>'
        main += f'<section class="cat" id="{aid}"><h2>{e(area)}<small>{len(xs)}</small></h2><p>{e(blurb)}</p><div class="list">'
        for d in xs:
            t = d.get('t') or title(d['p'])
            key = ' '.join([t, d['p'], d['w'], d['o'], d['n'], d['a']]).lower()
            badges = '<span class="b own">mine</span>' if d.get('own') else ''
            badges += ''.join(f'<span class="b {b}">{BROWSER[b]}</span>' for b in (('og', 'ts') if d['b'] == 'both' else (d['b'],)))
            badges += '' if d.get('own') else f'<span class="b">{e(d["o"])}</span>'
            badges += f'<span class="s {d["s"].replace(" ", "-")}">{STATES[d["s"]][0]}</span>'
            main += (f'\n<div class="it" data-b="{d["b"]}" data-s="{d["s"]}"{" data-own=1" if d.get("own") else ""} data-k="{e(key)}">'
                     f'<div class="t">{e(t)}</div><div class="meta">{badges}</div>'
                     + (f'<div class="w">{e(d["w"])}</div>' if d['w'] else '')
                     + (f'<div class="n">{e(d["n"])}</div>' if d['n'] else '')
                     + (f'<div class="more"><a href="{e(d["u"])}">More →</a></div>' if d.get('u') else '')
                     + ('' if d['p'].startswith('project:') or '/' not in d['p'] else f'<div class="path">{e(d["p"])}</div>')
                     + '</div>')
        main += '</div></section>\n'
    long = [d['p'] for d in items if len(d['w']) > WHAT_MAX]
    assert not long, f'items.json descriptions over {WHAT_MAX} characters: {long}'
    missing = {d['a'] for d in items} - {a for a, _ in AREAS}
    assert not missing, f'items.json areas not in AREAS: {missing}'
    return {'__STATS__': stats, '__CHIPS__': chips, '__TOC__': toc, '__MAIN__': main}


# Android API levels to the release a user knows (developer.android.com/tools/releases/platforms).
ANDROID = {29: '10', 30: '11', 31: '12', 32: '12L', 33: '13', 34: '14', 35: '15', 36: '16',
           37: '17'}
MONTHS = 'Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec'.split()
FDROID_INDEX = Path.home() / '.local/share/tennessine-fdroid/repo/index-v1.json'


def facts():
    """What the pages say about the current builds: versions, dates, Chromium
    milestones and minimum systems, read from the newest packages (what was
    last published) and the build configuration, so the pages can't drift."""
    og, ts = REPOS['oganesson'], REPOS['tennessine']
    day = lambda stamp: f'{int(stamp[6:8])} {MONTHS[int(stamp[4:6]) - 1]} {stamp[:4]}'

    def newest(folder):
        """VERSION and build date of the newest VERSION-1.TIME package folder."""
        names = sorted((d.name for d in folder.glob('[0-9]*-1.[0-9]*') if d.is_dir()),
                       key=lambda n: n.split('-1.')[1])
        if not names:
            sys.exit(f'site.py: no packages in {folder}')
        version, stamp = names[-1].split('-1.')
        return version, day(stamp)

    og_version, og_date = newest(og / 'work/dl')
    win_version, win_date = newest(og / 'work/dl/windows')
    # Chromium's version, or, in packages before it, Helium's: its own, then the
    # Chromium milestone minus 136.
    def milestone(version):
        major, minor = version.split('.')[:2]
        return major if int(major) >= 100 else str(136 + int(minor))
    apks = json.loads(FDROID_INDEX.read_text())['packages']['io.github.zakius.tennessine']
    apk = max(apks, key=lambda a: a['versionCode'])
    added = time.strftime('%Y%m%d', time.gmtime(apk['added'] / 1000))
    deb = next((og / 'work/dl/latest').glob('oganesson_*.deb'))
    depends = subprocess.run(['dpkg-deb', '-f', str(deb), 'Depends'], check=True,
                             capture_output=True, text=True).stdout
    nsi = (og / 'windows/helium-windows/installer/helium.nsi').read_text()
    score = json.loads((DUBNA / 'webextensions/score/oganesson.json').read_text())
    tests = json.loads((DUBNA / 'webextensions/score/oganesson-firefox-tests.json').read_text())
    return {
        'og_version': og_version, 'og_date': og_date, 'og_milestone': milestone(og_version),
        'win_version': win_version, 'win_date': win_date, 'win_milestone': milestone(win_version),
        'ts_version': apk['versionName'], 'ts_date': day(added),
        'ts_milestone': apk['versionName'].split('.')[0],
        'milestone': (DUBNA / 'milestone.txt').read_text().strip(),
        'linux_cpu': re.search(r'x86-64-v\d', (og / 'linux/container-build.sh').read_text()).group(),
        # The time64 package names ("t64") came with Debian 13 and Ubuntu 24.04.
        'linux_distros': 'Debian 13, Ubuntu 24.04 or newer' if 't64' in depends
                         else 'Debian 12, Ubuntu 22.04 or newer',
        'windows_min': re.search(r'AtLeastWin(\d+)', nsi).group(1),
        'android_min': ANDROID[apk['minSdkVersion']],
        # firefox-add-ons.html's corpus score: the add-ons that reach each level or higher.
        'addons': str(len(score['addons'])), 'addons_l1': str(score['levels']['L1']),
        'addons_l2': str(score['levels']['L2']), 'addons_l3': str(score['levels']['L3']),
        # A score from before the first hand-written test has no L4.
        'addons_l4': str(score['levels'].get('L4', 0)),
        'addons_date': day(score['date'].replace('-', '')),
        'addons_browser': score['browser'].split(' (')[0],
        # Its test score: Firefox's WebExtensions test files that pass, of those
        # ported, of all but those that test Gecko itself.
        'tests_passing': str(tests['passing']), 'tests_ported': str(tests['ported']),
        'tests_total': str(tests['total']),
        'tests_date': day(tests['date'].replace('-', '')),
        'tests_browser': tests['browser'].split(' (')[0],
    }


def fill(text, values):
    """Replaces each {{name}} in TEXT with its value."""
    return re.sub(r'\{\{(\w+)\}\}', lambda m: html.escape(values[m.group(1)]), text)


def climb_issues():
    """The open climb issues of every repo, read through gh."""
    return json.loads(subprocess.run(
        ['gh', 'search', 'issues', '--owner', 'zakius', '--label', 'climb', '--state', 'open',
         '--limit', '500', '--json', 'repository,number,title,url,body'],
        check=True, capture_output=True, text=True).stdout)


def climb_steps(issues, page):
    """firefox-add-ons.html's "Still missing" rows: the open climb issues for Firefox add-on
    APIs and behaviour, so PAGE lists every known gap. An issue that a "partly" cell of
    PAGE links to is left out: that cell already names the gap."""
    linked = set(re.findall(r'href="(https://github\.com/zakius/[^"]+/issues/\d+)"', page))
    for url in sorted(linked - {i['url'] for i in issues}):
        print(f'site.py: firefox-add-ons.html links {url}, which is no open climb issue: '
              'update its cell', file=sys.stderr)
    steps = [i for i in issues if i['title'].startswith('Firefox add-ons: ')]
    if not steps:
        sys.exit('site.py: no open climb issues for Firefox add-ons on GitHub')
    e = html.escape
    rows = ''
    for issue in sorted(steps, key=lambda i: i['title'].lower()):
        if issue['url'] in linked:
            continue
        what = issue['title'].removeprefix('Firefox add-ons: ')
        repo = issue['repository']['name']
        no = (f'<i class="d n"><span class="sr">no</span></i><span class="c">'
              f'<a href="{e(issue["url"])}">{e(repo)}#{issue["number"]}</a></span>')
        # Each climb issue's "**tennessine:**" line says what tennessine gets: "Nothing for
        # now" or "Never" when it doesn't apply there, "This step is tennessine only" for
        # a step oganesson doesn't need.
        says = re.search(r'\*\*tennessine:\*\*\s*(.*)', issue['body'] or '')
        says = says.group(1).lower() if says else ''
        dash = '<span class="c" aria-hidden="true">–</span><span class="sr">not applicable</span>'
        og = dash if 'tennessine only' in says else no
        ts = dash if says.startswith(('nothing', 'never')) else no
        rows += f'  <tr><th scope="row">{e(what)}</th><td class="og">{og}</td><td class="ts">{ts}</td></tr>\n'
    return rows


# add-on-score.html: what each corpus level means (webextensions/README.md, "Corpus score"), and
# the lines of its charts, as (key in the score file, label, CSS class).
LEVELS = {
    'L0': 'its manifest can be read',
    'L1': 'it installs',
    'L2': 'its background starts, with no error about a missing API or manifest key',
    'L3': 'its popup opens and its content scripts run',
    'L4': 'it passes a test written for it',
}
LEVEL_LINES = [('L0', 'L0, the add-ons tested', 'k0'), ('L1', 'L1', 'k1'), ('L2', 'L2', 'k2'),
               ('L3', 'L3', 'k3')]
TEST_LINES = [('ported', 'run here', 'k2'), ('passing', 'pass', 'k1')]
MISSING_SHOWN = 20


def date_text(date):
    return f'{date.day} {MONTHS[date.month - 1]} {date.year}'


def score_history(path):
    """Every committed version of the score file PATH, oldest first, as (commit, its time,
    the score). It needs Git's full history, which the checkout that publishes has."""
    out = []
    for line in git(DUBNA, 'log', '--reverse', '--format=%H %cI', '--', path).splitlines():
        commit, stamp = line.split()
        out.append((commit, datetime.datetime.fromisoformat(stamp),
                    json.loads(git(DUBNA, 'show', f'{commit}:{path}'))))
    return out


def chart(name, lines, points):
    """A line chart as inline SVG, called NAME. POINTS are (time, {key: count}), oldest first;
    LINES as LEVEL_LINES. A key that the first points lack starts its line later."""
    e = html.escape
    left, right, top, bottom = 58, 510, 12, 258
    counts = [v[key] for _, v in points for key, _, _ in lines if key in v]
    step = next(s for s in (1, 2, 5, 10, 20, 50, 100, 200, 500, 1000)
                if max(counts) - min(counts) <= 4 * s)
    low, high = min(counts) // step * step, -(-max(counts) // step) * step
    start, end = points[0][0], points[-1][0]
    x = lambda t: left + (right - left) * ((t - start) / (end - start) if end > start else 1)
    y = lambda n: bottom - (bottom - top) * (n - low) / ((high - low) or 1)
    out = ''
    for n in range(low, high + 1, step):
        out += (f'<path class="grid" d="M{left} {y(n):.1f}H{right}"/>'
                f'<text x="{left - 8}" y="{y(n):.1f}" dy=".35em" text-anchor="end">{n}</text>')
    for i in range(4):
        t = start + (end - start) * i / 3
        out += (f'<text x="{x(t):.1f}" y="{bottom + 34}" text-anchor="middle">'
                f'{t.day} {MONTHS[t.month - 1]}</text>')
    ends = []
    for key, _, css in lines:
        dots = [(x(t), y(v[key])) for t, v in points if key in v]
        out += (f'<polyline class="{css}" points="{" ".join(f"{a:.1f},{b:.1f}" for a, b in dots)}"/>'
                f'<path class="dots {css}" d="{"".join(f"M{a:.1f} {b:.1f}h0" for a, b in dots)}"/>')
        ends.append((dots[-1][1], key, points[-1][1][key]))
    # The labels at the lines' ends, from the bottom up, each clear of the one below it.
    below = bottom + 22
    for at, key, n in sorted(ends, reverse=True):
        below = min(at, below - 22)
        label = key if key in LEVELS else dict((k, l) for k, l, _ in lines)[key]
        out += f'<text class="end" x="{right + 10}" y="{below:.1f}" dy=".35em">{e(label)} {n}</text>'
    # A tooltip for each point, over the whole height and halfway to its neighbours.
    xs = [x(t) for t, _ in points]
    edges = [left] + [(a + b) / 2 for a, b in zip(xs, xs[1:])] + [right]
    for (t, v), a, b in zip(points, edges, edges[1:]):
        says = ', '.join(f'{label.split(",")[0]} {v[key]}' for key, label, _ in lines if key in v)
        out += (f'<rect class="hit" x="{a:.1f}" y="{top}" width="{b - a:.1f}" height="{bottom - top}">'
                f'<title>{date_text(t)}: {says}</title></rect>')
    legend = ''.join(f'<span><i class="{css}"></i>{e(label)}</span>' for _, label, css in lines)
    title = f'{name}, {date_text(start)} to {date_text(end)}'
    return (f'<figure><figcaption>{e(name)}</figcaption><div class="legend" aria-hidden="true">{legend}</div>'
            f'<svg viewBox="0 0 640 300" role="img" aria-label="{e(title)}"><title>{e(title)}</title>'
            f'{out}</svg></figure>')


def history_table(columns, history, values):
    """The numbers of a chart, newest first. VALUES gives a score's {column: count}."""
    head = ''.join(f'<th scope="col">{c}</th>' for c in columns)
    rows = ''
    for commit, _, score in reversed(history):
        found = values(score)
        date = date_text(datetime.date.fromisoformat(score['date']))
        rows += (f'<tr><th scope="row"><a href="https://github.com/zakius/dubna/commit/{commit}">{date}</a></th>'
                 + ''.join(f'<td>{found.get(c, "–")}</td>' for c in columns) + '</tr>\n')
    return (f'<details><summary>All {len(history)} scores as a table</summary><div class="tbl"><table class="num">'
            f'<thead><tr><th scope="col">Measured</th>{head}</tr></thead><tbody>\n{rows}</tbody></table></div></details>')


def corpus_section(history):
    """A browser's corpus score: its newest counts for each level, and how they moved."""
    e = html.escape
    score = history[-1][2]
    stops = [addon['level'] for addon in score['addons'].values()]
    rows = ''.join(
        f'<tr><th scope="row">{level}<small>{e(what)}</small></th>'
        f'<td>{score["levels"].get(level, 0)}</td><td>{stops.count(level)}</td></tr>\n'
        for level, what in LEVELS.items())
    date = date_text(datetime.date.fromisoformat(score['date']))
    return (f'<h3>Add-ons</h3><p>{len(stops)} add-ons, measured on {e(score["browser"].split(" (")[0])}, {date}. '
            'Each level includes the ones below it.</p>'
            '<div class="tbl"><table class="num"><thead><tr><th scope="col">Level</th>'
            '<th scope="col">Reach it</th><th scope="col">Stop there</th></tr></thead>'
            f'<tbody>\n{rows}</tbody></table></div>'
            + chart('Add-ons that reach each level', LEVEL_LINES,
                    [(when, s['levels']) for _, when, s in history])
            + history_table(LEVELS, history, lambda s: s['levels']))


def tests_section(history):
    """A browser's Firefox test score, and how it moved."""
    e = html.escape
    score = history[-1][2]
    date = date_text(datetime.date.fromisoformat(score['date']))
    names = {'passing': 'Pass', 'ported': 'Run here', 'total': 'In Firefox'}
    return (f'<h3>Firefox\'s own tests</h3><p>{score["passing"]} test files pass, of {score["ported"]} that run here. '
            f'Firefox has {score["total"]} that test what add-ons see; the rest are not ported yet. '
            f'Measured on {e(score["browser"].split(" (")[0])}, {date}.</p>'
            + chart('Firefox test files', TEST_LINES, [(when, s) for _, when, s in history])
            + history_table(names.values(), history,
                            lambda s: {label: s[key] for key, label in names.items()}))


def dubna_api_files():
    """The text that dubna adds to Chromium's extension API files (schemas and _*_features.json),
    by file name without its extension: new files in src/ and the lines its patches add."""
    folder = re.compile(r'extensions/(common/)?api/[^/]+\.(json|idl|webidl)$')
    files = {}
    for path in (DUBNA / 'src').rglob('*'):
        if folder.search(path.as_posix()):
            files[path.stem] = files.get(path.stem, '') + path.read_text()
    for patch in (DUBNA / 'patches').glob('*.patch'):
        name = None
        for line in patch.read_text().splitlines():
            if line.startswith('+++ '):
                name = Path(line[4:]).stem if folder.search(line) else None
            elif name and line.startswith('+'):
                files[name] = files.get(name, '') + line[1:] + '\n'
    return files


def dubna_has(kind, name, files):
    """Whether dubna adds NAME, a row of ranking.md's section KIND. FILES: dubna_api_files()."""
    quoted = lambda file: f'"{name}"' in files.get(file, '')
    if kind == 'Manifest keys':
        return quoted('_manifest_features')
    # An API that is an alias, such as menus, brings its permission along.
    if quoted('_api_features') or (kind == 'Permissions' and quoted('_permission_features')):
        return True
    namespace, _, member = name.partition('.')
    schema = files.get(re.sub(r'([A-Z])', r'_\1', namespace).lower(), '')
    return bool(kind == 'APIs' and member and re.search(rf'\b{member}\b', schema))


def names(title, kind, name):
    """Whether an issue's TITLE names NAME, a row of ranking.md's section KIND. A title can name
    an API's members in short: "tabs.print, printPreview and saveAsPDF"."""
    words = set(re.findall(r'\w+(?:\.\w+)*', title))
    if kind == 'Manifest keys':  # "container" in a title is a manifest key only if it says so
        return {name, 'key'} <= words
    namespace, _, member = name.partition('.')
    return name in words or (member in words and namespace in {w.split('.')[0] for w in words})


def missing_apis(ranking, files, issues):
    """The rows of RANKING (ranking.md's text) that dubna lacks and an open climb issue names,
    the most add-ons first, and how many names dubna lacks without an issue. ranking.md is a scan
    of plain Chromium and matches names in scripts, so it also lists misspellings and add-ons' own
    names; the climb files an issue for each one that is a Firefox API."""
    rows, others, kind = {}, set(), ''
    for line in ranking.splitlines():
        if line.startswith('## '):
            kind = line[3:]
        row = re.match(r'\| `(.+?)` \| (\d+) \| (.*) \|$', line)
        if not row or dubna_has(kind, row[1], files):
            continue
        name, count = row[1], int(row[2])
        issue = next((i for i in issues if names(i['title'], kind, name)), None)
        if not issue:
            others.add(name)
            continue
        found = rows.setdefault(name, {'name': name, 'kinds': [], 'count': 0, 'issue': issue})
        found['kinds'].append({'Manifest keys': 'manifest key', 'Permissions': 'permission',
                               'APIs': 'API'}[kind])
        if count > found['count']:
            found.update(count=count, which=row[3])
    return sorted(rows.values(), key=lambda r: (-r['count'], r['name'])), len(others)


def score_page(issues):
    """add-on-score.html, from the committed scores and ranking.md."""
    e = html.escape
    scores = ''
    for name in BROWSER.values():
        corpus = score_history(f'webextensions/score/{name}.json')
        tests = score_history(f'webextensions/score/{name}-firefox-tests.json')
        found = (corpus_section(corpus) if corpus else '') + (tests_section(tests) if tests else '')
        scores += f'<section id="{name}"><h2>{name}</h2>{found or "<p>Not measured yet.</p>"}</section>\n'
    rows, others = missing_apis((DUBNA / 'webextensions/ranking.md').read_text(),
                                dubna_api_files(), issues)
    missing = ''.join(
        f'<tr><th scope="row"><code>{e(r["name"])}</code><small>{" and ".join(r["kinds"])}</small></th>'
        f'<td>{r["count"]}</td><td>{e(r["which"])}</td><td><a href="{e(r["issue"]["url"])}">'
        f'{e(r["issue"]["repository"]["name"])}#{r["issue"]["number"]}</a></td></tr>\n'
        for r in rows[:MISSING_SHOWN]) or '<tr><td colspan="4">None.</td></tr>\n'
    page = (SITE / 'add-on-score.html.in').read_text()
    return (page.replace('__SCORES__', scores).replace('__MISSING__', missing)
            .replace('__SHOWN__', str(MISSING_SHOWN)).replace('__OTHERS__', str(others)))


def build():
    www = SITE / 'www'
    www.mkdir(exist_ok=True)
    items = json.loads((SITE / 'items.json').read_text())
    page = (SITE / 'everything.html.in').read_text()
    for k, v in everything(items).items():
        page = page.replace(k, v)
    (www / 'everything.html').write_text(page)
    values = facts()
    issues = climb_issues()
    for page in PAGES:
        text = fill((SITE / page).read_text(), values)
        if page == 'firefox-add-ons.html':
            text = text.replace('__CLIMB__', climb_steps(issues, text))
        if page == 'index.html':
            text = re.sub(r'id="count">\d+ →', f'id="count">{len(items)} →', text)
            # Version thumbnails and their full-size links together.
            for image in (SITE / 'img').glob('*.webp'):
                version = hashlib.sha256(image.read_bytes()).hexdigest()[:8]
                text = text.replace(f'img/{image.name}"', f'img/{image.name}?v={version}"')
        (www / page).write_text(text)
    (www / 'add-on-score.html').write_text(score_page(issues))
    build_releases(www)
    shutil.copy2(SITE / 'style.css', www / 'style.css')
    # Cloudflare and browsers keep style.css for 31 days: a new address per version
    # makes each publish's styles show at once.
    version = hashlib.sha256((SITE / 'style.css').read_bytes()).hexdigest()[:8]
    for page in www.glob('*.html'):
        page.write_text(page.read_text().replace('href="style.css"', f'href="style.css?v={version}"'))
    shutil.copytree(SITE / 'img', www / 'img', dirs_exist_ok=True)


def screenshots():
    """site/img from oganesson's tools/screenshots.py, with the installed package
    unless OGANESSON_BINARY says otherwise, and tennessine's on the emulator."""
    og = REPOS['oganesson']
    environ = dict(os.environ, TMPDIR=str(og / 'work/tmp'))
    environ.setdefault('OGANESSON_BINARY', '/opt/oganesson/oganesson')
    subprocess.run([sys.executable, str(og / 'tools/screenshots.py'), str(SITE / 'img')],
                   env=environ, check=True)
    # tennessine's on the Android emulator, from its newest x86_64 build.
    ts = REPOS['tennessine']
    apks = sorted((ts / 'work/build/tennessine/chromium/src/out/release').glob('*-x86_64.apk'),
                  key=lambda f: f.stat().st_mtime)
    if not apks:
        sys.exit('site.py: no x86_64 APK; build one with ./tennessine.py build x64')
    subprocess.run([sys.executable, str(ts / 'tools/screenshots.py'), str(apks[-1]),
                    str(SITE / 'img')], check=True)


def publish():
    build()
    target = env('PUBLISH_TARGET')
    subprocess.run(['rsync', '-a', '--delete', '--exclude=windows/', f'{SITE}/www/',
                    target], check=True)
    # The server's compose project and nginx config sit next to www/.
    host, path = target.split(':', 1)
    project = os.path.dirname(path.rstrip('/')) or '.'
    changed = subprocess.run(['rsync', '-a', '--out-format=%n', f'{SITE}/server/compose.yaml',
                              f'{SITE}/server/nginx.conf', f'{host}:{project}/'],
                             check=True, capture_output=True, text=True).stdout.split()
    # compose recreates the container for a changed compose.yaml only, and the nginx.conf bind
    # mount keeps the file rsync replaced: a new config needs a restart.
    restart = ' && docker compose restart site' if 'nginx.conf' in changed else ''
    subprocess.run(['ssh', host, f'cd {project} && docker compose up -d --quiet-pull{restart}'],
                   check=True)


# Releases each browser lists on releases.html, beside its Chromium updates of the current and
# the previous milestone, and items per RSS feed.
RELEASES_SHOWN = 50
FEED_ITEMS = 30
# Where chromiumdash has the Chrome stable release that each browser's Chromium version follows.
STABLE_PLATFORM = {'og': 'Linux', 'ts': 'Linux'}


def releases():
    """Every release of each browser on GitHub, newest first. A release that moved its
    browser's Chromium version, as its tag names it (v<Chromium version>-...), has the
    version it moved from in "from"."""
    out = []
    for key, name in BROWSER.items():
        pages = json.loads(subprocess.run(
            ['gh', 'api', '--paginate', '--slurp', f'repos/zakius/{name}/releases?per_page=100'],
            check=True, capture_output=True, text=True).stdout)
        found = [r for page in pages for r in page if not r['draft']]
        if not found:
            sys.exit(f'site.py: no releases of {name} on GitHub')
        before = None
        for r in sorted(found, key=lambda r: r['published_at']):
            release = {'b': key, 'tag': r['tag_name'], 'title': r['name'] or r['tag_name'],
                       'date': r['published_at'], 'notes': r['body'] or '',
                       'url': r['html_url']}
            chromium = upstream_status.version(r['tag_name'])
            if before and chromium and chromium != before:
                release['from'] = before
            before = chromium or before
            out.append(release)
    return sorted(out, key=lambda r: r['date'], reverse=True)


def shown(rels, milestone):
    """The releases releases.html lists: each browser's newest RELEASES_SHOWN, and every
    release that moved Chromium to MILESTONE or the one before it."""
    count = {key: 0 for key in BROWSER}
    out = []
    for r in rels:
        count[r['b']] += 1
        update = 'from' in r and upstream_status.version(r['tag'])[0] >= milestone - 1
        if count[r['b']] <= RELEASES_SHOWN or update:
            out.append(r)
    return out


def security_line(release, stable, zerodays):
    """The notes' first line for a release that moved Chromium: the version, how long after
    Chrome stable (STABLE: version -> time) it shipped, and whether it fixes a bug exploited
    in the wild (ZERODAYS, from upstream_status.zero_days)."""
    new, old = upstream_status.version(release['tag']), release['from']
    line = f'Security: Chromium {upstream_status.show(new)} and its security fixes'
    if new in stable:
        hours = round((when(release) - stable[new]).total_seconds() / 3600)
        line += (f', {hours} hours after Chrome stable' if hours >= 0
                 else f', {-hours} hours before Chrome stable')
    fixed = lambda v, cve: v >= upstream_status.fix_for(v, cve, zerodays)[0]
    cves = sorted({cve for _, _, found in zerodays for cve in found
                   if fixed(new, cve) and not fixed(old, cve)})
    if cves:
        return f'{line}. Zero-day: it fixes {", ".join(cves)}, exploited in the wild.'
    return f'{line}. None of them is known to be exploited in the wild.'


def anchor(release):
    return f"{BROWSER[release['b']]}-{release['tag']}"


def html_list(items):
    return '<ul>' + ''.join(f'<li>{i}</li>' for i in items) + '</ul>'


def notes_html(text, repo):
    """A release's notes as HTML, with links to GitHub. release_notes.py writes them as
    paragraphs and lists of "- subject (hash)", a commit of REPO, or "- title (#N)", a pull
    request, with its steps as "  - subject" below it; issues appear as zakius/<repo>#N."""
    def links(line):
        line = re.sub(r'\bzakius/(\w+)#(\d+)\b',
                      r'<a href="https://github.com/zakius/\1/issues/\2">\g<0></a>', line)
        line = re.sub(r' \(#(\d+)\)$',
                      rf' <a href="https://github.com/zakius/{repo}/pull/\1">#\1</a>', line)
        return re.sub(r' \(([0-9a-f]{7,40})\)$',
                      rf' <a href="https://github.com/zakius/{repo}/commit/\1"><code>\1</code></a>',
                      line)
    out, items = [], []
    for line in text.splitlines() + ['']:
        if line.startswith('  - ') and items:
            items[-1][1].append(links(html.escape(line[4:])))
            continue
        line = line.strip()
        if line.startswith('- '):
            items.append((links(html.escape(line[2:])), []))
            continue
        if items:
            out.append(html_list(item + (html_list(steps) if steps else '')
                                 for item, steps in items))
            items = []
        if line:
            out.append(f'<p>{links(html.escape(line))}</p>')
    return ''.join(out)


def when(release):
    return datetime.datetime.fromisoformat(release['date'].replace('Z', '+00:00'))


def release_list(rels):
    """releases.html's list: one card per release."""
    e = html.escape
    out = ''
    for r in rels:
        t = when(r)
        stamp = f'{t.day} {MONTHS[t.month - 1]} {t.year}, {t:%H:%M} UTC'
        out += (f'\n<article class="rel" id="{e(anchor(r))}" data-b="{r["b"]}"><div class="head">'
                f'<span class="b {r["b"]}">{BROWSER[r["b"]]}</span>'
                f'<h2><a href="#{e(anchor(r))}">{e(r["title"])}</a></h2>'
                f'<time datetime="{e(r["date"])}">{stamp}</time>'
                f'<a class="gh" href="{e(r["url"])}">on GitHub</a></div>'
                f'<div class="notes">{notes_html(r["notes"], BROWSER[r["b"]])}</div></article>')
    return out


def feed(path, title, rels):
    """An RSS 2.0 feed of the newest FEED_ITEMS of RELS. Its date is the newest
    release's, so a build without new releases writes the same file."""
    e = html.escape
    rels = rels[:FEED_ITEMS]
    date = lambda r: email.utils.format_datetime(when(r), usegmt=True)
    items = ''
    for r in rels:
        link = f'{SITE_URL}/releases.html#{anchor(r)}'
        items += (f'<item><title>{e(r["title"])}</title><link>{e(link)}</link>'
                  f'<guid>{e(link)}</guid><pubDate>{date(r)}</pubDate>'
                  f'<category>{BROWSER[r["b"]]}</category>'
                  f'<description>{e(notes_html(r["notes"], BROWSER[r["b"]]))}</description></item>\n')
    path.write_text(
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<rss version="2.0" xmlns:atom="http://www.w3.org/2005/Atom"><channel>\n'
        f'<title>{e(title)}</title><link>{SITE_URL}/releases.html</link>\n'
        f'<description>{e(title)}: what changed in each release.</description><language>en</language>\n'
        f'<atom:link href="{SITE_URL}/{path.name}" rel="self" type="application/rss+xml"/>\n'
        f'<lastBuildDate>{date(rels[0])}</lastBuildDate>\n'
        f'{items}</channel></rss>\n')


def build_releases(www):
    milestone = int((DUBNA / 'milestone.txt').read_text())
    rels = shown(releases(), milestone)
    updates = [r for r in rels if 'from' in r]
    if updates:
        since = min(when(r) for r in updates).date() - datetime.timedelta(days=30)
        zerodays, _ = upstream_status.zero_days(datetime.date.today(), since)
        stable = {key: upstream_status.stable_times(platform, 200)
                  for key, platform in STABLE_PLATFORM.items()}
        for r in updates:
            r['notes'] = security_line(r, stable[r['b']], zerodays) + '\n\n' + r['notes']
    page = (SITE / 'releases.html.in').read_text()
    page = (page.replace('__SHOWN__', str(RELEASES_SHOWN))
            .replace('__MILESTONES__', f'{milestone - 1} or {milestone}')
            .replace('__RELEASES__', release_list(rels)))
    (www / 'releases.html').write_text(page)
    feed(www / 'releases.xml', 'oganesson and tennessine releases', rels)
    for key, name in BROWSER.items():
        feed(www / f'releases-{name}.xml', f'{name} releases', [r for r in rels if r['b'] == key])


def unpublished():
    """Each browser's newest release that its feed on the published site doesn't list."""
    newest = {}
    for r in releases():
        newest.setdefault(r['b'], r)
    missing = []
    for r in newest.values():
        try:
            with urllib.request.urlopen(f'{SITE_URL}/releases-{BROWSER[r["b"]]}.xml',
                                        timeout=60) as response:
                live = response.read().decode()
        except urllib.error.HTTPError as err:
            if err.code != 404:
                raise
            live = ''
        if f'<guid>{SITE_URL}/releases.html#{anchor(r)}</guid>' not in live:
            missing.append(r)
    return missing


def mark_reviewed():
    (SITE / 'reviewed.json').write_text(json.dumps(
        {name: git(repo, 'rev-parse', 'HEAD') for name, repo in REPOS.items()}, indent=2) + '\n')


if __name__ == '__main__':
    commands = {'build': build, 'publish': publish, 'screenshots': screenshots, 'check': check,
                'reviewed': mark_reviewed}
    if len(sys.argv) != 2 or sys.argv[1] not in commands:
        sys.exit(__doc__)
    commands[sys.argv[1]]()
