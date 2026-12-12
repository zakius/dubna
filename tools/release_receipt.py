#!/usr/bin/env python3
"""A trusted self-hosted runner records the files produced after release gates pass.
Only an earlier attempt of this same run at the same main tip can supply them.
Keep the receipt out of shared work/ so a cache restore cannot replace both.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys


def checksum(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError(f'not a regular artifact: {path}')
    sha = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            sha.update(chunk)
    return sha.hexdigest()


def receipt(action, platform, files):
    env = os.environ
    head = subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip()
    if head != env['RELEASE_SHA']:
        sys.exit('Checkout moved since release selection')
    attempt = int(env['GITHUB_RUN_ATTEMPT'])
    key = [env['GITHUB_REPOSITORY'], env['GITHUB_RUN_ID'], head, platform]
    path = Path.home() / '.local/state/superheavy' / env['GITHUB_REPOSITORY'] / platform
    if action == 'save':
        data = dict(key=key, attempt=attempt, files={str(f): checksum(f) for f in files})
        path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        tmp = path.with_suffix('.new')
        tmp.write_text(json.dumps(data))
        tmp.replace(path)
        return True
    try:
        data = json.loads(path.read_text())
        if data['key'] != key or not 1 <= data['attempt'] < attempt:
            return False
        return data['files'] == {str(f): checksum(f) for f in files}
    except (OSError, KeyError, TypeError, ValueError):
        return False


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['save', 'check'])
    parser.add_argument('platform', choices=['linux', 'windows', 'android'])
    parser.add_argument('files', nargs='+', type=Path)
    args = parser.parse_args()
    sys.exit(0 if receipt(args.action, args.platform, args.files) else 1)
