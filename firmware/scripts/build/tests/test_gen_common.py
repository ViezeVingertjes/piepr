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


class CDefines(unittest.TestCase):
    def header(self, text):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        path = os.path.join(folder.name, "x.h")
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
        return path

    def test_numbers_and_strings_are_read(self):
        path = self.header('#define A 32\n#define  B   "piepr" /* x */\n#define AB 7\n')
        self.assertEqual(gen_common.c_defines(path, ["A", "B"]), {"A": "32", "B": "piepr"})

    def test_a_define_that_is_missing_is_named(self):
        with self.assertRaisesRegex(ValueError, "x.h.*MISSING"):
            gen_common.c_defines(self.header("#define A 32\n"), ["MISSING"])

    def test_a_define_that_is_not_a_plain_value_is_named(self):
        with self.assertRaisesRegex(ValueError, "x.h.*C"):
            gen_common.c_defines(self.header("#define C (5 * 60)\n"), ["C"])


if __name__ == "__main__":
    unittest.main()
