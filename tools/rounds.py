#!/usr/bin/env python3
"""Pauses and resumes the nightly rounds (docs/nightly.md, "Rounds").

  rounds.py pause [REASON]   no new round starts until resume
  rounds.py resume           rounds start again in the daily chain
  rounds.py status

A pause is the file work/rounds-paused, with the reason in it. A round that
is running finishes, and then the chain goes on to its release. resume starts
nothing: rounds go on in the open chain, unless it is already past them
(`rounds done` in its log), or in the next one at 18:00.
"""
import subprocess
import sys
import urllib.request
from pathlib import Path


def main_checkout():
    """dubna's main checkout, also when this runs from one of its worktrees."""
    common = subprocess.run(['git', '-C', str(Path(__file__).parent), 'rev-parse',
                             '--path-format=absolute', '--git-common-dir'],
                            capture_output=True, text=True, check=True).stdout.strip()
    return Path(common).parent


# From here to main(), security_watch.py imports most of it.
WORK = main_checkout() / 'work'
PAUSE = WORK / 'rounds-paused'
LOG = WORK / 'nightly.log'
WEBHOOKS = Path.home() / '.config/dubna/stage-webhooks.tsv'


def last_chain():
    """The log's lines from the last `begin`, without their times."""
    events = [line.split(' ', 1)[1] for line in LOG.read_text().splitlines() if ' ' in line]
    begins = [n for n, event in enumerate(events) if event == 'begin']
    return events[begins[-1]:] if begins else []


def webhook(stage):
    """The stage's webhook URL, or None. The URL is a secret: never print it."""
    return next((line.split('\t')[1] for line in WEBHOOKS.read_text().splitlines()
                 if line.startswith(f'{stage}\t')), None)


def post(url):
    """Posts to a stage's webhook and returns the HTTP status. An error's message can
    carry the URL: report only its type and code. The relay's Cloudflare answers 403 to
    Python's default User-Agent, so send our own."""
    headers = {'content-type': 'application/json', 'user-agent': 'dubna-nightly'}
    request = urllib.request.Request(url, data=b'{}', method='POST', headers=headers)
    with urllib.request.urlopen(request, timeout=30) as response:
        return response.status


def main():
    command = sys.argv[1] if len(sys.argv) > 1 else 'status'
    if command == 'pause':
        PAUSE.write_text((' '.join(sys.argv[2:]) or 'paused by hand') + '\n')
        print(f'paused: {PAUSE.read_text().strip()}')
        chain = last_chain()
        if chain and not any(event.startswith('end chain') for event in chain):
            print(f'a chain is open ({chain[-1]}): its round finishes, then it releases')
        return 0
    if command == 'resume':
        PAUSE.unlink(missing_ok=True)
        print('rounds go on in the open chain if its release has not begun, else at 18:00')
        return 0
    if command == 'status':
        print(f'paused: {PAUSE.read_text().strip()}' if PAUSE.exists() else 'not paused')
        chain = last_chain()
        print(f'last event: {chain[-1] if chain else "none"}')
        return 0
    sys.exit(__doc__)


if __name__ == '__main__':
    sys.exit(main())
