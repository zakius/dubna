#!/usr/bin/env python3
"""Warm or adopt one milestone build tree. See docs/nightly.md, Candidate builds.

Run from the private candidate checkout to warm, from the update checkout
to adopt. OTHER is the production checkout for warm and the candidate for adopt.
"""
import argparse
from contextlib import ExitStack
import fcntl
import os
from pathlib import Path
import shutil
import subprocess
import sys

# Keep the paths inside the containers unchanged. Both Android ABIs share one tree.
TARGETS = {
    'linux': ('helium-linux/build', 'oganesson.py', '--release'),
    'windows': ('helium-windows/build', 'oganesson.py', '--windows'),
    'android': ('build', 'tennessine.py', 'x64'),
}


def seed(source, dest):
    if dest.exists():
        return
    dest.parent.mkdir(parents=True, exist_ok=True)
    # A failed or interrupted copy must never look like a usable build tree.
    # Only this tool uses the staging path, under the builds lock. A group
    # kill can interrupt cp without running Python cleanup.
    partial = dest.with_name('.' + dest.name + '.candidate-seed')
    if partial.exists():
        shutil.rmtree(partial)
    subprocess.run(['cp', '-a', '--reflink=always', source, partial], check=True)
    partial.rename(dest)


def version(root):
    return (root / 'helium/chromium_version.txt').read_text().strip()


def candidate(action, target, other):
    root = Path.cwd()
    main, staging = (other, root) if action == 'warm' else (root, other)
    folder, driver, flag = TARGETS[target]
    if not all((repo / driver).is_file() for repo in (main, staging)):
        sys.exit(f'Both checkouts must contain {driver}')
    active = (main / 'work').resolve()
    private = staging / 'work'
    if private.is_symlink() or private.resolve() == active:
        sys.exit('Use a candidate checkout with its own work directory')
    source, dest = active / folder, private / folder
    marker = dest / '.candidate-version'
    if source.resolve() == dest.resolve() or dest.resolve() != private.resolve() / folder:
        sys.exit("Candidate build directory must be private")
    if action == "adopt":
        if not marker.is_file() or marker.read_text() != version(root):
            sys.exit('No completed candidate at the update Chromium version')
        # One atomic exchange, leaving the outgoing build intact. Never swap
        # packages, scores, release settings or the checkout lock.
        with ExitStack() as locks:
            if driver == 'oganesson.py':
                for tree in (active, private):
                    lock = locks.enter_context((tree / '.checkout.lock').open('a'))
                    try:
                        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                    except BlockingIOError:
                        sys.exit(f'Checkout busy: {tree}')
            subprocess.run(['mv', '-T', '--exchange', source, dest], check=True)
            (source / marker.name).unlink()
        return

    if int(version(root).split('.')[0]) != int(version(main).split('.')[0]) + 1:
        sys.exit('Warm only the next milestone')
    space = shutil.disk_usage(active)
    if space.free < space.total * 0.20:
        sys.exit('Skip speculative builds below 20% free space')
    seed(source, dest)
    marker.unlink(missing_ok=True)
    if target == 'windows':
        seed(active / 'win/toolchain', private / 'win/toolchain')
    subprocess.run([root / driver, 'build', flag], check=True)
    if target == 'android':
        subprocess.run([root / driver, 'build', '--release'], check=True)
    marker.write_text(version(root))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['warm', 'adopt'])
    parser.add_argument('target', choices=TARGETS)
    parser.add_argument('other', type=Path)
    args = parser.parse_args()
    with open(os.environ['BUILDS_LOCK'], 'a') as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            sys.exit('Build machine busy, skipping candidate work')
        candidate(args.action, args.target, args.other.resolve())


if __name__ == '__main__':
    main()
