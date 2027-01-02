"""Build and audit the Conda extension's private Chemfiles archive."""

import argparse
import os
import runpy
import shlex
import shutil
import sys
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[2]
PRIVATE_IO = ROOT / "_private_io_bundle"
ARCHIVES = ("libchemfiles.a",)


def build(recipe, prefix):
    template = (ROOT / "conda/plumed-chemfiles/meta.yaml").read_text()
    source_block = template.split("\nsource:\n", 1)[1].split("\nbuild:\n", 1)[0]
    archive = next(source for source in yaml.safe_load(source_block) if "url" in source)
    if (archive["url"], archive["sha256"]) != recipe["LIBRARIES"]["chemfiles"][1:]:
        raise SystemExit("Conda and wheel Chemfiles source pins differ")
    source = ROOT / archive["folder"]
    recipe["build_chemfiles"](
        "cmake", source, PRIVATE_IO / "build", PRIVATE_IO, zlib_prefix=prefix
    )
    destination = PRIVATE_IO / "licenses" / "chemfiles"
    for filename in recipe["LICENSE_FILES"]["chemfiles"]:
        shutil.copy2(source / filename, destination)


def link_flags(recipe, prefix):
    zlib = "libz.1.dylib" if sys.platform == "darwin" else "libz.so.1"
    return [
        *recipe["private_visibility_flags"](PRIVATE_IO / "chemfiles.symbols", ARCHIVES),
        *recipe["private_link_libraries"](PRIVATE_IO, ARCHIVES),
        str(prefix / "lib" / zlib),
    ]


def audit(recipe, prefix):
    suffix = "dylib" if sys.platform == "darwin" else "so"
    recipe["audit_private_exports"](
        prefix / f"lib/libplumed-ext-chemfiles.{suffix}",
        ROOT,
        PRIVATE_IO,
        ARCHIVES,
        objects=tuple(sorted((ROOT / "_extensions/chemfiles").glob("*.o"))),
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("build", "link-flags", "audit"))
    args = parser.parse_args()
    recipe = runpy.run_path(str(ROOT / "python/build_dependencies.py"))
    prefix = Path(os.environ["PREFIX"])
    if args.action == "link-flags":
        print(shlex.join(link_flags(recipe, prefix)))
    elif args.action == "audit":
        audit(recipe, prefix)
    else:
        build(recipe, prefix)
