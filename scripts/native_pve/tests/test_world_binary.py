import fcntl
import hashlib
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from world_binary import snapshot_binary


class WorldBinaryTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.lock = self.root / '.lock'
        self.binary = self.root / 'src/test/unit_tests'
        self.binary.parent.mkdir(parents=True)
        self.binary.write_bytes(b'original')
        self.expected = hashlib.sha256(b'original').hexdigest()

    def test_writer_can_rebuild_while_running_without_changing_world_binary(self):
        with snapshot_binary(self.root, self.lock, self.root, self.expected) as copy:
            with self.lock.open('a') as writer:
                fcntl.flock(writer, fcntl.LOCK_EX | fcntl.LOCK_NB)
                self.binary.write_bytes(b'new')
            self.assertEqual((copy / 'src/test/unit_tests').read_bytes(), b'original')
        self.assertFalse(copy.exists())
        self.assertEqual(self.binary.read_bytes(), b'new')

    def test_stale_receipt_rejected_before_launch_and_copy_removed(self):
        with self.assertRaises(ValueError):
            with snapshot_binary(self.root, self.lock, self.root, 'wrong'):
                self.fail('unexpected launch')
        self.assertFalse(list(self.root.glob('.world-test-*')))

    def test_failed_launch_removes_only_the_private_copy(self):
        with self.assertRaises(RuntimeError):
            with snapshot_binary(self.root, self.lock, self.root, self.expected) as copy:
                raise RuntimeError('fixture failure')
        self.assertFalse(copy.exists())
        self.assertEqual(self.binary.read_bytes(), b'original')
