"""Resolve the Mach-O Python dependency recorded in the installed pycv helper."""

import subprocess
import sys
import sysconfig
from pathlib import Path

library = Path(sys.argv[1])
links = subprocess.check_output(["otool", "-L", str(library)], text=True)
name = next(
    line.strip().split(" (compatibility", 1)[0]
    for line in links.splitlines()[1:]
    if "Python.framework/" in line or "libpython" in line
)
path = Path(name)
if name.startswith("@loader_path/"):
    path = library.parent / name.removeprefix("@loader_path/")
elif name.startswith("@rpath/"):
    commands = subprocess.check_output(["otool", "-l", str(library)], text=True)
    lines = commands.splitlines()
    candidates = []
    for index, line in enumerate(lines):
        if line.strip() == "cmd LC_RPATH":
            raw = lines[index + 2].strip().removeprefix("path ").split(" (offset", 1)[0]
            raw = raw.replace("@loader_path", str(library.parent))
            candidates.append(Path(raw) / name.removeprefix("@rpath/"))
    for key in ("LIBDIR", "PYTHONFRAMEWORKPREFIX"):
        value = sysconfig.get_config_var(key)
        if value:
            candidates.append(Path(value) / name.removeprefix("@rpath/"))
    path = next((candidate for candidate in candidates if candidate.is_file()), path)
if not path.is_file():
    sys.exit(f"Could not resolve {name} linked by {library}")
print(path.resolve())
