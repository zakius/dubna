import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

TOOL = Path(__file__).with_name('candidate.py').resolve()


class CandidateTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.main = self.root / 'main'
        self.next = self.root / 'next'
        for repo, version in ((self.main, '158.0.1.1'), (self.next, '159.0.2.1')):
            (repo / 'helium').mkdir(parents=True)
            (repo / 'helium/chromium_version.txt').write_text(version)
            (repo / 'tennessine.py').touch()
        self.active = self.main / 'work/build'
        self.private = self.next / 'work/build'
        self.active.mkdir(parents=True)
        self.private.mkdir(parents=True)
        (self.active / 'previous').touch()
        (self.private / '.candidate-version').write_text('159.0.2.1')

    def adopt(self):
        return subprocess.run([sys.executable, TOOL, 'adopt', 'android', self.next],
                              cwd=self.main, capture_output=True, text=True,
                              env={**os.environ, 'BUILDS_LOCK': str(self.root / 'lock')})

    def test_exact_version_once(self):
        self.assertNotEqual(self.adopt().returncode, 0)
        self.assertTrue((self.active / 'previous').exists())
        (self.main / 'helium/chromium_version.txt').write_text('159.0.2.1')
        (self.private / 'warm').touch()
        result = self.adopt()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue((self.active / 'warm').exists())
        self.assertTrue((self.private / 'previous').exists())
        self.assertNotEqual(self.adopt().returncode, 0)

    def test_seed_after_interruption(self):
        from candidate import seed
        dest = self.root / 'build'
        partial = self.root / '.build.candidate-seed'
        partial.mkdir()
        (partial / 'stale').touch()
        # Exercise staging independently of the test runner's filesystem.
        def copy(args, check):
            shutil.copytree(*args[-2:])
        with patch('candidate.subprocess.run', side_effect=copy):
            seed(self.active, dest)
        self.assertFalse((dest / 'stale').exists())
        self.assertFalse(partial.exists())
        self.assertTrue((dest / 'previous').exists())
        (dest / 'previous').write_text('private')
        self.assertEqual((self.active / 'previous').read_text(), '')

    def test_desktop_checkout_in_use(self):
        import fcntl
        for repo in (self.main, self.next):
            (repo / 'oganesson.py').touch()
            (repo / 'work/helium-linux/build').mkdir(parents=True)
        marker = self.next / 'work/helium-linux/build/.candidate-version'
        marker.write_text('158.0.1.1')
        for tree in (self.main, self.next):
            with (tree / 'work/.checkout.lock').open('a') as lock:
                fcntl.flock(lock, fcntl.LOCK_EX)
                result = subprocess.run([sys.executable, TOOL, 'adopt', 'linux', self.next],
                                        cwd=self.main, capture_output=True, text=True,
                                        env={**os.environ, 'BUILDS_LOCK': str(self.root / 'lock')})
                self.assertIn('Checkout busy', result.stderr)
                self.assertTrue(marker.exists())

    def test_completion_requires_both_android_architectures(self):
        from types import SimpleNamespace
        import candidate
        marker = self.private / '.candidate-version'
        with patch.object(Path, 'cwd', return_value=self.next), \
                patch.object(candidate.shutil, 'disk_usage', return_value=SimpleNamespace(free=50, total=100)), \
                patch.object(candidate.subprocess, 'run') as command:
            command.side_effect = [None, subprocess.CalledProcessError(1, 'arm64')]
            with self.assertRaises(subprocess.CalledProcessError):
                candidate.candidate('warm', 'android', self.main)
            self.assertFalse(marker.exists())
            command.reset_mock(side_effect=True)
            candidate.candidate('warm', 'android', self.main)
            self.assertEqual([call.args[0][-1] for call in command.call_args_list], ['x64', '--release'])
            self.assertEqual(marker.read_text(), '159.0.2.1')
