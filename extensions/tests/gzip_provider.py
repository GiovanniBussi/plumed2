#!/usr/bin/env python3
"""Exercise gzip provider activation and interoperability through the CLI."""

import argparse
import gzip
import os
import shutil
import subprocess
import tempfile
from pathlib import Path


def check(plumed, work, native_catalog):
    base = dict(os.environ, PLUMED_AUTOLOAD="0", PLUMED_STACK_TRACE="no")
    automatic = dict(base, PLUMED_AUTOLOAD="AUTO")
    (work / "trajectory.xyz").write_text("2\n20 20 20\nX 0 0 0\nX 0 0 10\n")
    # Concatenated gzip members assembled independently of PLUMED.
    (work / "table.gz").write_bytes(
        gzip.compress(b"#! FIELDS time q\n") + gzip.compress(b"0.0 2.5\n")
    )
    inputs = "q: READ FILE=table.gz VALUES=q IGNORE_TIME\nPRINT ARG=q FILE=colvar.gz\n"

    def run(*arguments, env=base, error=None):
        result = subprocess.run(
            [plumed, *arguments],
            cwd=work,
            env=env,
            text=True,
            capture_output=True,
            check=False,
        )
        if error is None:
            assert result.returncode == 0, (arguments, result.stdout, result.stderr)
        else:
            assert result.returncode != 0 and error in result.stderr, result.stderr
        return result.stdout.strip()

    def driver(text, *flags, env=base, error=None):
        (work / "plumed.dat").write_text(text)
        run(
            *flags,
            "driver",
            "--plumed",
            "plumed.dat",
            "--ixyz",
            "trajectory.xyz",
            env=env,
            error=error,
        )

    def assert_output():
        output = gzip.decompress((work / "colvar.gz").read_bytes()).decode()
        rows = [
            line.split() for line in output.splitlines() if not line.startswith("#")
        ]
        assert [tuple(map(float, row)) for row in rows] == [(0.0, 2.5)], output

    built_in = "zlib" in run("modules", "--list").split()
    if not built_in:
        library = run("--load-module=zlib", "modules", "--library", "zlib")
        assert Path(library).is_file(), library
        original = b"existing output that must survive a failed gzip open"
        (work / "colvar.gz").write_bytes(original)
        output_only = "d: DISTANCE ATOMS=1,2 NOPBC\nPRINT ARG=d FILE=colvar.gz\n"
        driver(output_only, error="gzip support requires the zlib module")
        assert (work / "colvar.gz").read_bytes() == original
        assert not list(work.glob("bck.*.colvar.gz"))

        for flags, prefix, env in (
            (("--load-module=zlib",), "", base),
            ((f"--load={library}",), "", base),
            ((), "LOAD MODULE=zlib\n", base),
            ((), f"LOAD FILE={{{library}}}\n", base),
            ((), "", dict(base, PLUMED_AUTOLOAD="1")),
        ):
            driver(prefix + inputs, *flags, env=env)
            assert_output()

        if native_catalog:
            # The build-tree kernel has no adjacent installed extension.
            empty = work / "registrations"
            empty.mkdir()
            env = dict(automatic, PLUMED_MODULE_PATH=str(empty))
            for diagnostic in (
                "is unavailable in this PLUMED installation",
                "was built for a different PLUMED base",
            ):
                (work / "colvar.gz").write_bytes(original)
                backups = sorted(work.glob("bck.*.colvar.gz"))
                driver(output_only, env=env, error=diagnostic)
                assert (work / "colvar.gz").read_bytes() == original
                assert sorted(work.glob("bck.*.colvar.gz")) == backups
                (empty / "zlib.plumed").write_text(
                    f"module zlib\nbuild incompatible\nlibrary {library}\n"
                )
            driver(inputs, f"--load={library}", env=dict(env, PLUMED_AUTOLOAD="0"))
            assert_output()
    driver(inputs, env=base if built_in else automatic)
    assert_output()

    shutil.copyfile(Path(__file__).with_name("zlib_action.cpp"), work / "action.cpp")
    expect_load = "" if built_in else " EXPECT_LOAD"
    driver(
        f"LOAD FILE=action.cpp\np: ZLIB_REGRESSION_PROBE{expect_load}\n", env=automatic
    )
    assert (work / "plain.txt").read_text() == "text\n"
    assert gzip.decompress((work / "init.gz").read_bytes()) == b"init\ncalculate\n"
    assert gzip.decompress((work / "calculate.gz").read_bytes()) == b"standalone\n"
    if not built_in:
        driver(
            f"LOAD FILE=action.cpp\np: ZLIB_REGRESSION_PROBE SNAPSHOT_LIBRARY={{{library}}}\n"
        )
        assert (
            gzip.decompress((work / "snapshot.gz").read_bytes())
            == b"retained after snapshot\n"
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--plumed", type=Path, required=True)
    parser.add_argument(
        "--native-catalog",
        action="store_true",
        help="check the isolated build-tree catalog",
    )
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="plumed-zlib-") as directory:
        check(args.plumed.resolve(), Path(directory), args.native_catalog)
