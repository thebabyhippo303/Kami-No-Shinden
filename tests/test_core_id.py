# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the same build ID generator used by the port builders."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from kami_core_id import stamp


class BuildIdTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.original = self.root / "original"
        self.original.mkdir()
        (self.original / "module.c").write_text("int original;")

    def build(self, folder, *, cold=False, crlf=False, value=42, **recipe):
        dest = self.root / folder
        dest.mkdir()
        placement = ', section(".text.unlikely")' if cold else ''
        code = f'__attribute__((noinline, cold{placement})) void test_orig() {{}}\n'
        (dest / "module.c").write_bytes(code.replace("\n", "\r\n" if crlf else "\n").encode())
        (dest / "constants.h").write_text(f"#define DEMO {value}\n")
        plan = dict(units=["module.c"], flags=["-fPIC"])
        (dest / "build.json").write_text(json.dumps(plan))
        args = dict(optimization="O3", psfast=True, fastmem=False)
        args.update(recipe)
        tag = stamp(self.original, dest, **args)
        self.assertIn(tag, (dest / "module.c").read_text())
        with self.assertRaises(ValueError):
            stamp(self.original, dest, **args)
        return tag

    def test_layout_and_line_endings(self):
        a = self.build("desktop", cold=False, crlf=True)
        b = self.build("mobile", cold=True)
        self.assertEqual(a, b)
        self.assertEqual((self.original / "module.c").read_text(), "int original;")

    def test_code_and_recipe_mismatch(self):
        tag = self.build("plain")
        for i, variation in enumerate((dict(value=43), dict(optimization="O2"), dict(psfast=False), dict(fastmem=True))):
            self.assertNotEqual(tag, self.build(f"changed {i}", **variation))

    def test_original_is_never_stamped(self):
        with self.assertRaises(ValueError):
            stamp(self.original, self.original, optimization="O3", psfast=True, fastmem=False)


if __name__ == "__main__":
    unittest.main()
