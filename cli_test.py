"""Integration tests for the built CLI. Run with its path as the only argument."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

BINARY = str(Path(sys.argv.pop(1)).resolve())


class QueryTool(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.values = Path(self.tmp.name) / "sensor values.txt"
        self.values.write_bytes(b"90\r\n-3\r\n\r\n12")

    def query(self, ranges, *args):
        return subprocess.run(
            [BINARY, str(self.values), "-", *args], input=ranges,
            capture_output=True, check=False,
        )

    def test_stream(self):
        run = self.query(b"0 2\n0 0\n1 2")
        self.assertEqual((run.returncode, run.stdout.splitlines()), (0, [b"-3", b"90", b"-3"]))

    def test_file_queries_and_extremes(self):
        self.values.write_text("9223372036854775807\n-9223372036854775808")
        queries = self.values.parent / "queries.txt"
        queries.write_text("1 1\n0 0")
        run = subprocess.run([BINARY, str(self.values), str(queries)], capture_output=True)
        self.assertEqual(run.returncode, 0)
        self.assertEqual(run.stdout.splitlines(), [b"-9223372036854775808", b"9223372036854775807"])

    def test_bad_ranges(self):
        for bad in (b"2 0", b"0 3", b"-1 1", b"0 one", b"0 0 extra", b"0", b"0 0\x00"):
            with self.subTest(bad=bad):
                run = self.query(b"0 2\n" + bad)
                self.assertNotEqual(run.returncode, 0)
                self.assertIn(b"stdin:2:", run.stderr)
                self.assertEqual(run.stdout.splitlines(), [b"-3"])

    def test_budget(self):
        self.assertNotEqual(self.query(b"", "0").returncode, 0)
        self.assertNotEqual(self.query(b"", "-1").returncode, 0)

    def test_bad_value(self):
        for bad in (b"9223372036854775808", b"0 1", b"9" * 270, b"2.4"):
            self.values.write_bytes(b"1\n" + bad)
            run = self.query(b"0 0")
            self.assertNotEqual(run.returncode, 0)
            self.assertIn(b":2:", run.stderr)

    def test_empty_or_missing(self):
        self.values.write_bytes(b"")
        self.assertEqual(self.query(b"").returncode, 0)
        self.assertNotEqual(self.query(b"0 0").returncode, 0)
        self.values.unlink()
        self.assertNotEqual(self.query(b"").returncode, 0)


if __name__ == "__main__":
    unittest.main()
