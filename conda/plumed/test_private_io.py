"""Check private I/O linkage and kernel residency in a Conda test prefix."""

import ctypes
import gzip
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from _ctypes import dlclose


def loader_probe(kernel, visibility, h5py=None):
    def loaded():
        try:
            handle = ctypes.CDLL(str(kernel), mode=os.RTLD_NOLOAD | os.RTLD_LOCAL)
        except OSError:
            return False
        dlclose(handle._handle)
        return True

    def run(library, arguments):
        create = library.plumed_plumedmain_create
        create.argtypes = []
        create.restype = ctypes.c_void_p
        cmd = library.plumed_plumedmain_cmd
        cmd.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_void_p]
        cmd.restype = None
        finalize = library.plumed_plumedmain_finalize
        finalize.argtypes = [ctypes.c_void_p]
        finalize.restype = None
        state = create()
        assert state
        result = ctypes.c_int(-1)
        cmd(state, b"CLTool setArgvLine", ctypes.c_char_p(arguments))
        cmd(state, b"CLTool run", ctypes.byref(result))
        finalize(state)
        assert result.value == 0, (arguments, result.value)

    if os.environ.get("PLUMED_COLD_PROBE"):
        lib = ctypes.CDLL(str(kernel), mode=visibility)
        dlclose(lib._handle)
        print(f"cold loaded after dlclose mode {visibility}: {loaded()}", flush=True)
        return

    Path("traj.xyz").write_text("2\nprobe\nAr 0 0 0\nAr 0 0 10\n")
    with gzip.open("input.gz", "wt") as stream:
        stream.write("#! FIELDS time q\n0.0 2.5\n")
    Path("plumed.dat").write_text(
        "d: DISTANCE ATOMS=1,2 NOPBC\n"
        "q: READ FILE=input.gz VALUES=q IGNORE_TIME\n"
        "PRINT ARG=d,q FILE=colvar.gz\n"
        "PRINT ARG=d,q FILE=table.hpa\n"
    )
    Path("restart.dat").write_text(
        "d: DISTANCE ATOMS=1,2 NOPBC\nPRINT ARG=d FILE=restart.hpa\n"
    )
    for cycle in range(2):
        assert not loaded(), ("already loaded", visibility, cycle)
        library = ctypes.CDLL(str(kernel), mode=visibility)
        run(library, b"plumed driver --itraj traj.xyz")
        Path("table.txt").unlink(missing_ok=True)
        run(library, b"plumed h5convert --input table.hpa --output table.txt")
        if cycle == 0:
            Path("restart.xyz").write_text(
                Path("traj.xyz").read_text() + "2\nold tail\nAr 0 0 0\nAr 0 0 20\n"
            )
            run(library, b"plumed driver --itraj restart.xyz --plumed restart.dat")
        else:
            Path("restart.xyz").write_text("2\nnew tail\nAr 0 0 0\nAr 0 0 40\n")
            run(
                library,
                b"plumed driver --itraj restart.xyz --plumed restart.dat --restart --initial-step 1",
            )
            run(library, b"plumed h5convert --input restart.hpa --output restart.txt")
            rows = [
                tuple(map(float, line.split()))
                for line in Path("restart.txt").read_text().splitlines()
                if not line.startswith("#")
            ]
            assert rows == [(0.0, 1.0), (1.0, 4.0)], rows
        if h5py is not None:
            Path("table.h5").unlink(missing_ok=True)
            run(library, b"plumed h5convert --input table.hpa --output table.h5")
            with h5py.File("table.h5") as table:
                (block,) = table.values()
                assert list(block["d"]) == [1.0]
                assert list(block["q"]) == [2.5]
            with h5py.File("h5py.h5", "w") as table:
                table["value"] = [5.0]
            with h5py.File("h5py.h5") as table:
                assert list(table["value"]) == [5.0]
        with gzip.open("colvar.gz", "rt") as stream:
            for content in (stream.read(), Path("table.txt").read_text()):
                rows = [
                    line.split()[1:]
                    for line in content.splitlines()
                    if not line.startswith("#")
                ]
                assert [tuple(map(float, row)) for row in rows] == [(1.0, 2.5)], rows
        dlclose(library._handle)
        assert not loaded(), ("still loaded after closing", visibility, cycle)


def check_package(prefix):
    macos = sys.platform == "darwin"
    suffix = "dylib" if macos else "so"
    kernel = prefix / f"lib/libplumedKernel.{suffix}"
    record = None
    for path in (prefix / "conda-meta").glob("plumed-*.json"):
        candidate = json.loads(path.read_text())
        if candidate["name"] == "plumed":
            record = candidate
            break
    assert record is not None, prefix
    private = {"chemfiles-lib", "hdf5", "libzlib", "zlib"}
    for field in ("depends", "constrains"):
        leaks = {spec.split()[0] for spec in record.get(field, ())} & private
        assert not leaks, (field, leaks)
    for binary in (kernel, prefix / "bin/plumed"):
        command = ["otool", "-L"] if macos else ["readelf", "-d"]
        imports = subprocess.check_output([*command, binary], text=True)
        assert not re.search(r"lib(?:chemfiles|hdf5(?:_hl)?|z)\.", imports), imports
    if macos:
        for mode in ("RTLD_LOCAL", "RTLD_GLOBAL"):
            with tempfile.TemporaryDirectory() as work:
                subprocess.run(
                    [sys.executable, __file__, str(kernel), mode], cwd=work, check=True
                )
        return
    print(subprocess.check_output(["readelf", "-d", kernel], text=True), flush=True)
    symbols = subprocess.check_output(["readelf", "-W", "--dyn-syms", kernel], text=True)
    for line in symbols.splitlines():
        if "UNIQUE" in line or "__cxa_thread_atexit" in line:
            print("ELF symbol", line, flush=True)
    failed = False
    for mode in ("RTLD_LOCAL", "RTLD_GLOBAL"):
        for cold in (True, False):
            with tempfile.TemporaryDirectory() as work:
                env = dict(os.environ, LD_DEBUG="files,bindings")
                if cold:
                    env["PLUMED_COLD_PROBE"] = "1"
                file = Path(work) / "trace"
                with file.open("w") as trace:
                    result = subprocess.run(
                        [sys.executable, __file__, str(kernel), mode], cwd=work, env=env, stderr=trace
                    )
                failed |= result.returncode != 0
                print(f"diagnostic {mode} cold={cold} returncode={result.returncode}", flush=True)
                for line in file.read_text().splitlines():
                    if re.search(r"NODELETE|relocation dependency|__cxa_thread_atexit|calling fini:.*libplumedKernel|libplumedKernel.*destroying link map|still loaded", line, re.IGNORECASE):
                        print(line, flush=True)
                    elif "binding file" in line and " to " in line:
                        caller, target = line.split(" to ",1)
                        if "libplumedKernel" not in caller and "libplumedKernel" in target:
                            print(line, flush=True)
    assert not failed


if __name__ == "__main__":
    if sys.argv[1] == "--with-h5py":
        kernel = Path(sys.argv[2]).resolve()
        shared_hdf5 = kernel.with_name(f"libhdf5{kernel.suffix}")
        hdf5 = ctypes.CDLL(str(shared_hdf5), mode=os.RTLD_GLOBAL)

        import h5py

        print("Shared HDF5 from h5py:", h5py.version.hdf5_version, flush=True)
        assert h5py.version.hdf5_version != sys.argv[3]
        with tempfile.TemporaryDirectory() as work:
            os.chdir(work)
            loader_probe(kernel, os.RTLD_GLOBAL, h5py=h5py)
        dlclose(hdf5._handle)
    elif len(sys.argv) == 3:
        loader_probe(Path(sys.argv[1]), getattr(os, sys.argv[2]))
    else:
        check_package(Path(sys.argv[1]))
