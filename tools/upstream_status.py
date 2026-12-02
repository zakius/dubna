#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
"""Reports what is due for the upstreams under the policy in README.md.

Usage: tools/upstream_status.py [--desktop OGANESSON_CHECKOUT] [--android TENNESSINE_CHECKOUT]

Reads the shared milestone from milestone.txt, each product's current Chromium
version from its checkout (when given), the releases of helium-linux, Vanadium
and Titanium from GitHub, and Chromium's Linux stable releases from
chromiumdash, and the exploits Google reports in the wild from the Chrome
Releases blog. The first line is "status: current" or "status: action"; each
later line is one finding. A `next:` line names Chromium's Linux beta when it is
on the milestone after ours, for the next-milestone check (docs/nightly.md,
"Next milestone"); it is not a finding. GITHUB_TOKEN, when set, goes to
api.github.com only.
"""
import argparse, base64, datetime, html, json, os, re, subprocess, sys, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GH = 'https://api.github.com'
# ponytail: one grace period for every Chromium release; the agent reads the
# release notes for severity when it fires. Split by severity if 7 days proves wrong.
GRACE = datetime.timedelta(days=7)
# Product: (upstream it follows, its GitHub repo).
PRODUCTS = {'oganesson': ('helium-linux', 'imputnet/helium-linux'),
            'tennessine': ('vanadium', 'GrapheneOS/Vanadium')}


def version(text):
    m = re.search(r'(\d+)\.(\d+)\.(\d+)\.(\d+)', text)
    return tuple(map(int, m.groups())) if m else None


def show(v):
    return '.'.join(map(str, v))


def get(url):
    req = urllib.request.Request(url, headers={'User-Agent': 'dubna-upstream-status'})
    if url.startswith(GH + '/'):
        req.add_header('Accept', 'application/vnd.github+json')
        if os.environ.get('GITHUB_TOKEN'):
            req.add_header('Authorization', f'Bearer {os.environ["GITHUB_TOKEN"]}')
    with urllib.request.urlopen(req, timeout=30) as response:
        return json.load(response)


def github_releases(repo):
    """(tag, publish date) of each published release, newest first."""
    return [(r['tag_name'], datetime.date.fromisoformat(r['published_at'][:10]))
            for r in get(f'{GH}/repos/{repo}/releases?per_page=30')
            if not r['draft'] and not r['prerelease']]


def helium_linux_chromium(tag):
    """helium-linux tags don't name Chromium: its helium-chromium submodule's
    chromium_version.txt does."""
    sha = get(f'{GH}/repos/imputnet/helium-linux/contents/helium-chromium?ref={tag}')['sha']
    file = get(f'{GH}/repos/imputnet/helium/contents/chromium_version.txt?ref={sha}')
    return version(base64.b64decode(file['content']).decode())


def upstream_releases(name, repo, milestone):
    """(Chromium version, date, tag) of the releases at or above milestone,
    newest first, and at least the newest one."""
    found = []
    for tag, date in github_releases(repo):
        v = helium_linux_chromium(tag) if name == 'helium-linux' else version(tag)
        if v is None:
            continue
        if found and v[0] < milestone:
            break
        found.append((v, date, tag))
    return found


def stable_times(platform, num):
    """Chromium's NUM newest stable releases on PLATFORM (Linux, Android, ...) in
    chromiumdash: version -> the UTC time it reached stable."""
    url = ('https://chromiumdash.appspot.com/fetch_releases?channel=Stable'
           f'&platform={platform}&num={num}')
    times = {}
    for r in get(url):
        when = datetime.datetime.fromtimestamp(r['time'] / 1000, datetime.timezone.utc)
        v = version(r['version'])
        times[v] = min(when, times.get(v, when))
    return times


def chromium_stable():
    """(version, date) of Chromium's recent Linux stable releases. Vanadium
    tags follow the desktop version numbers, so Linux stands for both."""
    return [(v, when.date()) for v, when in stable_times('Linux', 30).items()]


def chromium_beta():
    """The version of Chromium's newest Linux beta, or None when chromiumdash doesn't give one:
    the next-milestone check is optional, so that doesn't fail the report."""
    url = 'https://chromiumdash.appspot.com/fetch_releases?channel=Beta&platform=Linux&num=1'
    try:
        return version(get(url)[0]['version'])
    except (OSError, ValueError, LookupError):
        return None


KEV = 'https://www.cisa.gov/sites/default/files/feeds/known_exploited_vulnerabilities.json'


def zero_days(today, since=None):
    """([(fixed version, date, CVEs)], [unplaced CVE]) for the Chromium exploits
    known in the wild, from the Chrome Releases posts since SINCE (a date, by
    default 30 days before TODAY). The CVEs come from two sources: the Chrome
    Releases sentences that say "in the wild" (Google's only marker; severity is
    no sign), and the Chromium entries CISA added to its Known Exploited
    Vulnerabilities catalog since SINCE. place() finds the releases that fix
    them."""
    since = since or today - datetime.timedelta(days=30)
    posts = []
    # The feed gives at most 80 posts a page.
    start = 1
    while True:
        feed = get('https://chromereleases.googleblog.com/feeds/posts/default'
                   f'?alt=json&max-results=80&start-index={start}')['feed'].get('entry', [])
        for post in feed:
            text = re.sub(r'\s+', ' ', html.unescape(re.sub('<[^>]+>', ' ', post['content']['$t'])))
            if 'Desktop' in post['title']['$t'] and version(text):
                posts.append((datetime.date.fromisoformat(post['published']['$t'][:10]),
                              version(text), text))
        if not feed or feed[-1]['published']['$t'][:10] < since.isoformat():
            break
        start += len(feed)
    wild = {cve for _, _, text in posts for sentence in re.findall(r'[^.]*in the wild[^.]*', text)
            for cve in re.findall(r'CVE-\d+-\d+', sentence)}
    wild |= {v['cveID'] for v in get(KEV)['vulnerabilities']
             if v['vendorProject'] == 'Google' and 'Chromium' in v['product']
             and v['dateAdded'] >= since.isoformat()}
    return place(wild, posts)


def place(cves, posts):
    """([(fixed version, date, CVEs)], [unplaced CVE]): each CVE is fixed, in each
    milestone, in the earliest of POSTS [(date, version, text)] that names it in
    that milestone. The first full version in a desktop post is the Linux one. An
    Extended Stable post can name the CVE in the milestone before, on the same day:
    that fix doesn't cover the current milestone's releases. An unplaced CVE needs
    a reader."""
    fixes, unplaced = {}, []
    for cve in sorted(cves):
        naming = sorted((date, v) for date, v, text in posts if cve in text)
        if not naming:
            unplaced.append(cve)
        firsts = {}
        for date, v in naming:
            firsts.setdefault(v[0], (v, date))
        for fix in firsts.values():
            fixes.setdefault(fix, []).append(cve)
    return [(v, date, cves) for (v, date), cves in fixes.items()], unplaced


def fix_for(version, cve, zerodays):
    """The (fixed version, date) of CVE that VERSION is judged by: the fix in VERSION's own
    milestone, or without one, the earliest fix. VERSION has the fix when it is at least that.
    A later milestone's post may name the CVE again, and an Extended Stable post may fix it in
    an earlier milestone after this one's first releases: neither decides for this milestone."""
    fixes = sorted((v, date) for v, date, cves in zerodays if cve in cves)
    own = [fix for fix in fixes if fix[0][0] == version[0]]
    return (own or fixes)[0]


def current_versions(desktop, android):
    current = {}
    if desktop:
        current['oganesson'] = version((Path(desktop) / 'helium/chromium_version.txt').read_text())
    if android:
        # Vanadium's tag names the version (158.0.8127.107.0 is Chromium 158.0.8127.107):
        # its args.gn no longer does.
        tag = subprocess.run(['git', '-C', str(Path(android) / 'vanadium'), 'describe', '--tags',
                              '--exact-match'], stdout=subprocess.PIPE, text=True, check=True)
        current['tennessine'] = version(tag.stdout)
    return current


def assess(milestone, releases, stable, current, today, zerodays=()):
    """Findings, each (kind, text). releases: product -> [(version, date, tag)];
    stable: [(version, date)]; current: product -> version, for the given ones;
    zerodays: [(fixed version, date, CVEs)]. Kinds: zeroday, milestone, waiting,
    update, security."""
    findings = []
    newest_ms = {p: max(v[0] for v, _, _ in rs) for p, rs in releases.items()}
    ahead = {p: min(d for v, d, _ in rs if v[0] > milestone)
             for p, rs in releases.items() if newest_ms[p] > milestone}
    target = milestone
    if len(ahead) == len(releases):
        target = min(newest_ms.values())
        findings.append(('milestone', f'every upstream has Chromium {target}: move both '
                                      f'products and milestone.txt to {target}'))
    for lagging in (releases.keys() - ahead.keys()) if ahead else ():
        leader = min(ahead, key=ahead.get)
        findings.append(('waiting', f'{lagging}: {PRODUCTS[lagging][0]} is still on '
                                    f'{milestone}; {PRODUCTS[leader][0]} moved on '
                                    f'{ahead[leader]} ({(today - ahead[leader]).days} days)'))
    for p, rs in releases.items():
        allowed = ([r for r in rs if r[0][0] == target]
                   or [r for r in rs if r[0][0] <= target])
        if not allowed:
            continue
        best, _, tag = max(allowed)
        if p in current and best > current[p]:
            findings.append(('update', f'{p}: {PRODUCTS[p][0]} {tag} has Chromium '
                                       f'{show(best)}, we build {show(current[p])}'))
        since = [d for v, d in stable if v > best]
        if since and today - min(since) > GRACE:
            findings.append(('security', f'{p}: Chromium stable has {show(max(stable)[0])}, '
                                         f'newer than {show(best)} since {min(since)} '
                                         f'({(today - min(since)).days} days), and nothing '
                                         f'newer from {PRODUCTS[p][0]} fits milestone {target}'))
        # An exploit in the wild overrides the milestone rule: any upstream
        # release with the fix, or our own update when there is none.
        ours = current.get(p, best)
        for cve in sorted({cve for _, _, cves in zerodays for cve in cves}):
            fixed, date = fix_for(ours, cve, zerodays)
            if ours >= fixed:
                continue
            # A release in another milestone has the fix by that milestone's own.
            fix = [r for r in rs if r[0] >= fix_for(r[0], cve, zerodays)[0]]
            then = (f'{PRODUCTS[p][0]} {min(fix)[2]} has it: take it now' if fix
                    else f'{PRODUCTS[p][0]} has no release with it: update ourselves')
            findings.append(('zeroday', f'{p}: {cve} exploited in the wild, fixed '
                                        f'in Chromium {show(fixed)} ({date}); we build '
                                        f'{show(ours)}; {then}'))
    return findings


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--desktop', help='an oganesson checkout')
    parser.add_argument('--android', help='a tennessine checkout')
    args = parser.parse_args()
    milestone = int((ROOT / 'milestone.txt').read_text())
    releases = {p: upstream_releases(name, repo, milestone)
                for p, (name, repo) in PRODUCTS.items()}
    stable = chromium_stable()
    titanium = github_releases('jqssun/android-titanium-browser')[0]
    today = datetime.date.today()
    fixes, unplaced = zero_days(today)
    findings = assess(milestone, releases, stable, current_versions(args.desktop, args.android),
                      today, fixes)
    findings += [('zeroday', f'{cve} is exploited in the wild (CISA KEV) but no recent Chrome '
                             f'Releases post names it: find the version that fixes it')
                 for cve in unplaced]
    print('status: action' if findings else 'status: current')
    for kind, text in findings:
        print(f'{kind}: {text}')
    beta = chromium_beta()
    # Only the milestone after ours: while the upstreams wait on N+1, a beta on N+2 would check
    # our N patches two milestones ahead.
    if beta and beta[0] == milestone + 1:
        print(f'next: Chromium beta {show(beta)} is milestone {beta[0]}')
    print(f'info: milestone {milestone}; ' + '; '.join(
        f'{PRODUCTS[p][0]} {rs[0][2]} = Chromium {show(rs[0][0])} ({rs[0][1]})'
        for p, rs in releases.items())
        + f'; titanium {titanium[0]} ({titanium[1]}); '
        f'Linux stable {show(max(stable)[0])}')


if __name__ == '__main__':
    sys.exit(main())
