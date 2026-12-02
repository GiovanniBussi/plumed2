"""Fork-only LD_DEBUG probe for the installed Linux wheel."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from plumed.runtime import kernel_path

script = r"""
import _ctypes
import ctypes
import os
from pathlib import Path
import sys

path, mode, preload = sys.argv[1:]
if preload == "yes":
    runtime = ctypes.CDLL("libstdc++.so.6", mode=os.RTLD_GLOBAL)

kernel = ctypes.CDLL(path, mode=os.RTLD_LOCAL)
if mode != "idle":
    create = kernel.plumed_plumedmain_create
    create.restype = ctypes.c_void_p
    cmd = kernel.plumed_plumedmain_cmd
    cmd.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_void_p]
    cmd.restype = None
    finalize = kernel.plumed_plumedmain_finalize
    finalize.argtypes = [ctypes.c_void_p]
    finalize.restype = None
    xyz = "2\nprobe\nAr 0 0 0\nAr 0 0 10\n"
    if mode == "chemfiles":
        Path("traj.xyz").write_text(xyz)
        arguments = b"plumed driver --itraj traj.xyz"
    else:
        Path("traj.xyz").write_text(xyz)
        arguments = b"plumed driver --ixyz traj.xyz"
    extension = {"hdf5": ".hpa", "gzip": ".gz", "chemfiles": ".txt"}[mode]
    Path("plumed.dat").write_text(
        "d: DISTANCE ATOMS=1,2 NOPBC\n"
        f"PRINT ARG=d FILE=COLVAR{extension}\n"
    )
    state = create()
    result = ctypes.c_int(-1)
    cmd(state, b"CLTool setArgvLine", ctypes.c_char_p(arguments))
    cmd(state, b"CLTool run", ctypes.byref(result))
    finalize(state)
    assert result.value == 0, result.value
_ctypes.dlclose(kernel._handle)
print("AFTER CLOSE:", any(Path(path).name in row for row in Path("/proc/self/maps").read_text().splitlines()))
"""

kernel = kernel_path()
table = subprocess.check_output(["readelf", "--dyn-syms", "--wide", str(kernel)], text=True)
unique = [line for line in table.splitlines() if re.search(r"\bUNIQUE\b", line)]
print("GNU UNIQUE count", len(unique), *unique[:10], sep="\n", flush=True)
for mode in ("idle", "gzip", "hdf5", "chemfiles"):
    for preload in ("no", "yes"):
        with tempfile.TemporaryDirectory() as work:
            result = subprocess.run(
                [sys.executable, "-c", script, str(kernel), mode, preload],
                cwd=work, env={**os.environ, "LD_DEBUG": "files,bindings"}, capture_output=True, text=True,
            )
        print(f"MODE {mode} libstdc++ preloaded: {preload}. Exit {result.returncode}", flush=True)
        for line in result.stdout.splitlines():
            if line.startswith("AFTER CLOSE:"):
                print(line)
        for line in result.stderr.splitlines():
            if (
                "NODELETE" in line
                or ("relocation dependency" in line and "libplumedKernel" in line)
                or ("binding file" in line and "libstdc++.so" in line.split(" to ")[0] and "libplumedKernel" in line.split(" to ")[-1])
                or "Traceback" in line
                or "AssertionError" in line
            ):
                print(line)
        if result.returncode:
            raise SystemExit(result.returncode)
