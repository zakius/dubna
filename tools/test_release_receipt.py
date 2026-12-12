import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from release_receipt import receipt


class ReceiptTest(unittest.TestCase):
    def test_only_unchanged_files_from_an_earlier_attempt(self):
        head = subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip()
        with tempfile.TemporaryDirectory() as home, patch.dict(
                os.environ, HOME=home, GITHUB_REPOSITORY='owner/product',
                GITHUB_RUN_ID='42', GITHUB_RUN_ATTEMPT='1', RELEASE_SHA=head):
            apk = Path(home) / 'release.apk'
            apk.write_bytes(b'original')
            receipt('save', 'android', [apk])
            self.assertFalse(receipt('check', 'android', [apk]))
            os.environ['GITHUB_RUN_ATTEMPT'] = '2'
            self.assertTrue(receipt('check', 'android', [apk]))
            with patch.dict(os.environ, GITHUB_RUN_ID='43'):
                self.assertFalse(receipt('check', 'android', [apk]))
            with patch.dict(os.environ, RELEASE_SHA='abc'):
                with self.assertRaises(SystemExit):
                    receipt('check', 'android', [apk])
            apk.write_bytes(b'replaced')
            self.assertFalse(receipt('check', 'android', [apk]))
            apk.unlink()
            self.assertFalse(receipt('check', 'android', [apk]))
