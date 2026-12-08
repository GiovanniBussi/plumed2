#!/usr/bin/env python3
"""Run isolated regression tests for src/header.sh with Python's stdlib."""

import datetime
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "header.sh"
PLUS = "+" * 73
YEAR = datetime.datetime.now().year


def banner(years="2001-2023", opening=73, closing=73):
    return (f"/* {'+' * opening}\n"
            f"   Copyright (c) {years} The plumed team\n"
            f"{'+' * closing} */\n")


class HeaderTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="plumed-header-test-")
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.src = self.root / "src"
        self.module = self.src / "example"
        self.module.mkdir(parents=True)
        shutil.copyfile(SCRIPT, self.src / "header.sh")
        self.env = dict(os.environ, GIT_AUTHOR_NAME="Header Test",
                        GIT_AUTHOR_EMAIL="header@example.invalid",
                        GIT_COMMITTER_NAME="Header Test",
                        GIT_COMMITTER_EMAIL="header@example.invalid",
                        GIT_AUTHOR_DATE="2012-01-01T12:00:00+0000",
                        GIT_COMMITTER_DATE="2012-01-01T12:00:00+0000")
        self.git("init", "-q")

    def git(self, *args):
        return subprocess.check_output(
            ["git", "-c", "commit.gpgsign=false", "-c", "core.hooksPath=/dev/null", *args],
            cwd=self.root, env=self.env, stderr=subprocess.STDOUT)

    def run_header(self, success=True):
        result = subprocess.run(["bash", "header.sh", "example"], cwd=self.src,
                                env=self.env, capture_output=True)
        self.assertEqual(result.returncode == 0, success,
                         (result.stdout + result.stderr).decode())
        return result

    def test_mismatched_borders_preserve_body_and_internal_banners(self):
        body = 'int value;\n' + banner() + 'int other;\n'
        for opening, closing in [(73, 72), (72, 73), (73, 73)]:
            path = self.module / f"border_{opening}_{closing}.cpp"
            path.write_text(banner(opening=opening, closing=closing) + body)
        self.run_header()
        for path in self.module.glob("*.cpp"):
            text = path.read_text()
            self.assertTrue(text.endswith(body))
            self.assertIn(f"Copyright (c) 2001-{YEAR} The plumed team", text)
        first = self.git("diff", "--cached", "--binary")
        self.run_header()
        self.assertEqual(first, self.git("diff", "--cached", "--binary"))

    def test_existing_guard_after_marker_is_not_duplicated(self):
        body = ("// PLUMED_HEADER_ONLY\n"
                "#ifndef __PLUMED_example_guard_h\n"
                "#define __PLUMED_example_guard_h\n"
                "int value;\n#endif\n")
        path = self.module / "guard.h"
        path.write_text(banner(closing=72) + body)
        self.run_header()
        self.assertTrue(path.read_text().endswith(body))
        self.assertEqual(path.read_text().count("#ifndef"), 1)

    def test_unterminated_header_does_not_modify_file_or_index(self):
        path = self.module / "broken.cpp"
        original = f"/* {PLUS}\n   Copyright (c) 2001 The plumed team\n"
        path.write_text(original)
        self.git("add", ".")
        before = self.git("diff", "--cached", "--binary")
        result = self.run_header(success=False)
        self.assertIn(b"unterminated header", result.stdout)
        self.assertEqual(path.read_text(), original)
        self.assertEqual(before, self.git("diff", "--cached", "--binary"))
        self.assertFalse(list(self.module.glob("*.tmp")))

    def test_paired_asmjit_headers_remain_unguarded(self):
        names = ["asmjit_apibegin.h", "asmjit_apiend.h",
                 "asmjit-scope-begin.h", "asmjit-scope-end.h"]
        for name in names:
            (self.module / name).write_text(banner() + "#pragma push_macro(\"min\")\n")
        self.run_header()
        for name in names:
            self.assertNotIn("#ifndef", (self.module / name).read_text())

    def test_guard_names_are_valid_identifiers(self):
        path = self.module / "hyphen-name.h"
        path.write_text("int value;\n")
        self.run_header()
        self.assertIn("#ifndef __PLUMED_example_hyphen_name_h\n", path.read_text())

    def test_existing_year_formats(self):
        for old, expected in [("1998-2023", f"1998-{YEAR}"),
                              ("2001,2002", f"2001-{YEAR}"),
                              ("2000", f"2000-{YEAR}"),
                              (str(YEAR - 1), f"{YEAR - 1},{YEAR}"),
                              (str(YEAR), str(YEAR))]:
            path = self.module / "years.cpp"
            path.write_text(banner(old) + "int value;\n")
            self.run_header()
            self.assertIn(f"Copyright (c) {expected} The plumed team", path.read_text())

    def test_history_and_untracked_fallback(self):
        history = self.module / "history.cpp"
        history.write_text("int value;\n")
        self.git("add", ".")
        self.git("commit", "-qm", "Initial test file")
        self.env["GIT_AUTHOR_DATE"] = "2010-01-01T12:00:00+0000"
        history.write_text("int value;\nint other;\n")
        self.git("add", ".")
        self.git("commit", "-qm", "Earlier author year")
        new = self.module / "new.cpp"
        new.write_text("int newly_added;\n")
        self.run_header()
        self.assertIn(f"Copyright (c) 2010-{YEAR} The plumed team", history.read_text())
        self.assertIn(f"Copyright (c) {YEAR} The plumed team", new.read_text())

    def test_custom_copyright_is_stable(self):
        (self.module / "COPYRIGHT").write_text("Custom copyright 1990-2000\n")
        path = self.module / "custom.cpp"
        path.write_text(banner(closing=72) + "int value;\n")
        self.run_header()
        self.assertEqual(path.read_text(),
                         f"/* {PLUS}\nCustom copyright 1990-2000\n{PLUS} */\nint value;\n")
        first = path.read_bytes()
        self.run_header()
        self.assertEqual(first, path.read_bytes())

    def test_git_file_is_supported(self):
        storage = self.root / "git-storage"
        shutil.move(self.root / ".git", storage)
        (self.root / ".git").write_text(f"gitdir: {storage}\n")
        (self.module / "new.cpp").write_text("int value;\n")
        self.run_header()


if __name__ == "__main__":
    unittest.main()
