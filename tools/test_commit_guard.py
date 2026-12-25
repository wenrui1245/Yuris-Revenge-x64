from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest


GUARD = Path(__file__).resolve().parent / 'hooks/guard.sh'


class CommitGuardStreamTests(unittest.TestCase):
    def check_guard(self, content, blocked):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            subprocess.run(['git', 'init', '-q', str(root)], check=True)
            for key, value in (('user.name', 'test'),
                               ('user.email', '1+test@users.noreply.github.com'),
                               ('core.autocrlf', 'false')):
                subprocess.run(['git', 'config', key, value], cwd=root, check=True)
            hooks = root / 'hooks'
            hooks.mkdir()
            hook = hooks / 'pre-commit'
            hook.write_text('#!/bin/sh\nexec ' + shlex.quote(GUARD.as_posix()) + ' staged\n')
            hook.chmod(0o755)
            (root / 'fixture.txt').write_bytes(content)
            subprocess.run(['git', 'add', 'fixture.txt'], cwd=root, check=True)
            result = subprocess.run(['git', '-c', 'core.hooksPath=' + str(hooks),
                                     'commit', '-qm', 'guard fixture'], cwd=root,
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            self.assertEqual(result.returncode, 1 if blocked else 0, result.stderr)
            self.assertNotIn('unable to stream', result.stderr)
            return result.stderr

    def test_large_text_drains_blob_without_false_fatal(self):
        self.check_guard(b'plain text\n' * 100000, False)

    def test_large_disguised_executable_still_blocked(self):
        error = self.check_guard(b'MZ' + b'\0' * 1000000, True)
        self.assertIn('Windows executable', error)

    def test_many_secret_matches_still_blocked_with_pipefail(self):
        token = 'sk-' + 'x' * 40
        error = self.check_guard(((token + '\n') * 10000).encode(), True)
        self.assertIn('looks like a secret', error)


if __name__ == '__main__':
    unittest.main()
