"""Cache input contracts: partial or reverted builds must not reuse newer stale objects."""
import importlib.util
from pathlib import Path
import unittest


SPEC = importlib.util.spec_from_file_location('build_foundation', Path(__file__).parents[1] / 'build_foundation.py')
builder = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(builder)


class NativeBuildInputTest(unittest.TestCase):
    def test_missing_suite_cannot_hide_behind_more_tests_in_another_suite(self):
        rows = [dict(name=name, testsuite=[{}]) for name in builder.SUITES]
        self.assertEqual(builder.missing_suites(dict(testsuites=rows)), [])
        rows[0]['testsuite'] = []
        rows[1]['testsuite'] *= 10
        self.assertEqual(builder.missing_suites(dict(testsuites=rows)), [builder.SUITES[0]])

    def test_partial_build_retains_dirty_source_even_after_revert(self):
        original = dict(files=[dict(path='src/Actor.cpp', sha256='original')])
        self.assertEqual(builder.dirty_inputs(original, original, ['src/Actor.cpp']), ['src/Actor.cpp'])

    def test_removed_and_added_headers_remain_dirty(self):
        previous = dict(files=[dict(path='src/Removed.h', sha256='old')])
        current = dict(files=[dict(path='src/Added.h', sha256='new')])
        self.assertEqual(builder.dirty_inputs(previous, current, []), ['src/Added.h', 'src/Removed.h'])

    def test_unchanged_sources_do_not_force_an_unrelated_rebuild(self):
        manifest = dict(files=[dict(path='src/Actor.cpp', sha256='same')])
        self.assertEqual(builder.dirty_inputs(manifest, manifest, []), [])


if __name__ == '__main__':
    unittest.main()
