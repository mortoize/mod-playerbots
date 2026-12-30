"""Hold the shared compiler lock only while taking a verified private executable copy."""
from contextlib import contextmanager
import fcntl
import hashlib
from pathlib import Path
import shutil
import tempfile


@contextmanager
def snapshot_binary(build, lock_path, evidence, expected):
    with tempfile.TemporaryDirectory(prefix='.world-test-', dir=evidence) as directory:
        root = Path(directory)
        relative = Path('src/test/unit_tests')
        executable = root / relative
        executable.parent.mkdir(parents=True)
        with lock_path.open('a') as lock:
            fcntl.flock(lock, fcntl.LOCK_SH)
            shutil.copyfile(build / relative, executable)
        executable.chmod(0o500)
        with executable.open('rb') as stream:
            if hashlib.file_digest(stream, 'sha256').hexdigest() != expected:
                raise ValueError('Native test executable differs from the verified build receipt')
        yield root
