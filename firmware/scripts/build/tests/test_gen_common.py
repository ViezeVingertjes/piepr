"""Tests for gen_common.py. Run: python3 -m unittest discover -s firmware/scripts/build"""
import os
import tempfile
import unittest

import gen_common


class WriteIfChanged(unittest.TestCase):
    def test_write_if_changed_creates_the_folder(self):
        with tempfile.TemporaryDirectory() as root:
            path = os.path.join(root, "gen", "x.h")
            gen_common.write_if_changed(path, "a\n")
            with open(path, encoding="utf-8") as f:
                self.assertEqual(f.read(), "a\n")

    def test_an_unchanged_file_is_left_alone(self):
        with tempfile.TemporaryDirectory() as root:
            path = os.path.join(root, "x.h")
            gen_common.write_if_changed(path, "a\n")
            os.utime(path, (1, 1))
            gen_common.write_if_changed(path, "a\n")
            self.assertEqual(os.path.getmtime(path), 1)

    def test_a_changed_file_is_rewritten(self):
        with tempfile.TemporaryDirectory() as root:
            path = os.path.join(root, "x.bin")
            gen_common.write_if_changed(path, b"a")
            gen_common.write_if_changed(path, b"b")
            with open(path, "rb") as f:
                self.assertEqual(f.read(), b"b")


if __name__ == "__main__":
    unittest.main()
