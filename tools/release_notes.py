#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
"""The notes of a GitHub release: what landed since the previous release. A
pull request shows as its title, and below it the subjects of its commits, its
steps, the first STEPS of them. Our titles and subjects already say what
changed for the user, so no one writes the notes. Commits that only touch SKIP
paths (docs, CI, test and dev tooling) are left out, and so is a pull request
with no others.

A shared change is in dubna, and the browser's pull request only moves the
submodule to it. So the steps are the browser's own, and then dubna's commits
behind that move, those that touch what this browser builds: SHIPPED, and the
patches that its patches/series names.

Notes that touch WebExtensions end with the score of Firefox's own WebExtensions
tests (webextensions/README.md, "Test score"): how many pass, of all the test
files that aren't n/a. They touch WebExtensions when a change's subject names
WebExtensions or Firefox add-ons, or when dubna's webextensions/ changed since
the previous release (a move of the dubna submodule).

The previous release is the newest tag starting with "v" that HEAD contains.
Without one, the notes say this is the first release on GitHub, with the last
LIMIT changes.

Usage: release_notes.py REPO [--skip PATH...] [--limit N]
A PATH ending in / is a folder. In others * stands for anything, also a /:
"*.md" means any Markdown file.
"""
import argparse
import fnmatch
import json
import re
import subprocess
import sys
from pathlib import Path

# The score of the dubna tree that holds this file: the browser's submodule.
TEST_SCORE = Path(__file__).resolve().parent.parent / 'webextensions/score/oganesson-firefox-tests.json'
# The parts of dubna that both browsers are built from.
SHIPPED = ('src/', 'l10n/', 'rust/')
STEPS = 8
MERGE = re.compile(r'Merge pull request #(\d+) ')
WEBEXTENSIONS = re.compile(r'WebExtensions|Firefox add-on', re.IGNORECASE)


def git(repo, *args):
    return subprocess.run(['git', '-C', repo, *args], capture_output=True, text=True,
                          check=True).stdout


def skipped(path, skip):
    for entry in skip:
        if entry.endswith('/') and path.startswith(entry):
            return True
        if fnmatch.fnmatchcase(path, entry):
            return True
    return False


def dubna_webextensions_changed(repo, since):
    """Whether webextensions/ in the repo's dubna submodule changed from the
    commit `since` to HEAD. False when there is no submodule, or its checkout
    lacks a commit."""
    try:
        old = git(repo, 'rev-parse', f'{since}:dubna').strip()
        new = git(repo, 'rev-parse', 'HEAD:dubna').strip()
        changed = git(str(Path(repo, 'dubna')), 'diff', '--name-only', old, new, '--',
                      'webextensions/')
    except subprocess.CalledProcessError:
        return False
    return changed.strip() != ''


def dubna_steps(repo, before, after):
    """The subjects of the commits that a move of the dubna submodule between
    two of the repo's commits brings to the browser, oldest first. Their #N
    names dubna, since the notes are in the browser's repo. None when the move
    isn't forward, dubna's checkout lacks a commit, or `before` has no submodule."""
    try:
        old = git(repo, 'rev-parse', f'{before}:dubna').strip()
        new = git(repo, 'rev-parse', f'{after}:dubna').strip()
        dubna = str(Path(repo, 'dubna'))
        git(dubna, 'merge-base', '--is-ancestor', old, new)  # fails when it isn't
        series = git(repo, 'show', f'{after}:patches/series')
        # tennessine's series names them dubna/patches/, oganesson's ../dubna/patches/.
        patches = re.findall(r'^(?:\.\./)?dubna/(patches/\S+)', series, re.MULTILINE)
        log = git(dubna, 'log', '--no-merges', '--reverse', '--format=%s', f'{old}..{new}', '--',
                  *SHIPPED, *patches)
    except subprocess.CalledProcessError:
        return None
    return re.sub(r'(?<![\w/])#(\d+)', r'zakius/dubna#\1', log).splitlines()


def change(repo, skip, sha):
    """The lines for one commit of main, a merged pull request or not. None at
    all when it changes nothing that ships."""
    subject, _, body = git(repo, 'show', '-s', '--format=%s%n%b', sha).strip().partition('\n')
    title = f'{subject} ({sha})'
    commits = ['-1', sha]
    pull = MERGE.match(subject)
    if pull:
        # GitHub puts the pull request's title in the merge's body. The merge's
        # first parent is main before it.
        title = f'{body.strip() or subject} (#{pull[1]})'
        commits = [f'{sha}^1..{sha}']

    own = []
    log = git(repo, 'log', '--no-merges', '--reverse', '--format=%x00%s', '--name-only', *commits)
    for record in log.split('\0')[1:]:
        step, *files = [line for line in record.splitlines() if line]
        own.append((step, {f for f in files if not skipped(f, skip)}))

    shared = None
    if any('dubna' in files for _, files in own):
        shared = dubna_steps(repo, f'{sha}^1', sha)
    if shared is not None:
        # dubna's subjects stand for a commit that only moves dubna and lists its new
        # patch. Without any, a changed series takes up or drops an older patch.
        moves = {'dubna', 'patches/series'} if shared else {'dubna'}
        own = [(step, files) for step, files in own if 'dubna' not in files or files - moves]
    steps = [step for step, files in own if files] + (shared or [])

    if not steps:
        return []
    lines = [f'- {title}']
    if len(steps) > 1:
        lines += [f'  - {step}' for step in steps[:STEPS]]
    if len(steps) > STEPS:
        lines.append(f'  - and {len(steps) - STEPS} more')
    return lines


def test_score(path):
    """The Firefox test score's line, or None without a score."""
    if not path.is_file():
        return None
    score = json.loads(path.read_text())
    return (f"Firefox's WebExtensions tests: {score['passing']} of {score['total']} pass "
            f"({score['ported']} ported so far), on {score['browser']}, {score['date']}.")


def notes(repo, skip, limit, score=TEST_SCORE):
    tags = [t for t in git(repo, 'tag', '--merged', 'HEAD', '--sort=-creatordate', 'v*').split()]
    span = f'{tags[0]}..HEAD' if tags else 'HEAD'
    lines, changes = [], 0
    for sha in git(repo, 'log', '--first-parent', '--format=%h', span).split():
        if not tags and changes == limit:
            break
        found = change(repo, skip, sha)
        lines += found
        changes += bool(found)
    if not tags:
        text = ['First release on GitHub. The latest changes:', '', *lines]
    elif not lines:
        return f'A rebuild of {tags[0]}, without changes to the browser.'
    else:
        text = [f'Changes since {tags[0]}:', '', *lines]
    webextensions = any(WEBEXTENSIONS.search(line) for line in lines)
    if tags and not webextensions:
        webextensions = dubna_webextensions_changed(repo, tags[0])
    score_line = test_score(score)
    if webextensions and score_line:
        text += ['', score_line]
    return '\n'.join(text)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('repo')
    parser.add_argument('--skip', nargs='*', default=[])
    parser.add_argument('--limit', type=int, default=20)
    args = parser.parse_args()
    sys.stdout.write(notes(args.repo, args.skip, args.limit) + '\n')


if __name__ == '__main__':
    main()
