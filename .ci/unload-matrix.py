"""Run each loader configuration in an isolated process and retain its trace."""

import argparse
import ctypes
import os
import platform
import re
import subprocess
import sys
from pathlib import Path


def run_python_host(library, arguments):
    probe = ctypes.PyDLL(library, mode=os.RTLD_LOCAL)
    run = probe.run_unload_probe
    run.argtypes = [ctypes.c_int, ctypes.POINTER(ctypes.c_char_p)]
    run.restype = ctypes.c_int
    argv = [os.fsencode(arg) for arg in arguments]
    return run(len(argv), (ctypes.c_char_p * len(argv))(*argv))


def run_matrix(args):
    linux = platform.system() == "Linux"
    suffix = "so" if linux else "dylib"
    base = args.base / "lib" / f"libplumedKernel.{suffix}"
    library = args.addons / "lib" / f"libplumed-ext-{args.module}.{suffix}"
    artifacts = args.logs
    artifacts.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env["PLUMED_AUTOLOAD"] = "0"
    env["PLUMED_LOAD_NODEEPBIND"] = "yes"
    env["PLUMED_PLUGIN_PATH"] = str(args.addons / "lib/plumed/plugins")
    env["PYTHONPATH"] = str(args.fixture)
    env["PYTHONUNBUFFERED"] = "1"
    env.pop("LD_PRELOAD", None)
    env.pop("DYLD_INSERT_LIBRARIES", None)
    scopes = ["cold", "local", "global", "startup"] if args.runtime else ["cold"]
    print(f"RUNTIMES module={args.module} paths={args.runtime}", flush=True)
    failures = 0
    for host in args.host:
        exercises = ["load", "action"] if args.module == "pycv" else ["load"]
        if args.module == "pycv" and host != "plain":
            exercises.append("survivor")
        for exercise in exercises:
            for kernel_mode in ("local", "global", "linked"):
                name = f"probe-{'linked' if kernel_mode == 'linked' else 'runtime'}"
                command = [str(args.probes / name)]
                if host == "python":
                    command = [
                        sys.executable,
                        "-u",
                        "-X",
                        "faulthandler",
                        str(Path(__file__).resolve()),
                        "python-host",
                        str(args.probes / f"{name}.{suffix}"),
                    ]
                for scope in scopes:
                    environ = env.copy()
                    if args.module == "pycv" and args.variant == "unpinned":
                        environ["PLUMED_TEST_NO_PYCV_PIN"] = "1"
                    environ["PLUMED_CI_DEPENDENCY_SCOPE"] = scope
                    if scope == "startup":
                        key = "LD_PRELOAD" if linux else "DYLD_INSERT_LIBRARIES"
                        environ[key] = ":".join(args.runtime)
                    environ["LD_DEBUG" if linux else "DYLD_PRINT_LIBRARIES"] = (
                        "files" if linux else "1"
                    )
                    key = f"{args.module}-{args.variant}-{host}-{exercise}-{kernel_mode}-{scope}"
                    try:
                        result = subprocess.run(
                            [
                                *command,
                                str(base),
                                str(library),
                                args.module,
                                kernel_mode,
                                scope,
                                exercise,
                                host,
                                args.python,
                                *args.runtime,
                            ],
                            env=environ,
                            cwd=args.fixture,
                            capture_output=True,
                            text=True,
                            errors="replace",
                            timeout=45,
                        )
                        out, err, status = (
                            result.stdout,
                            result.stderr,
                            result.returncode,
                        )
                    except subprocess.TimeoutExpired as timeout:
                        out = (timeout.stdout or b"").decode(errors="replace")
                        err = (timeout.stderr or b"").decode(errors="replace")
                        status = 124
                    (artifacts / f"{key}.log").write_text(
                        out + "\n--- stderr ---\n" + err
                    )
                    events = re.findall(
                        r"^(?:RESIDENCY |CALL_SURVIVOR |SURVIVOR_OK |FINALIZE_PYTHON|PROBE_RETURN).*$",
                        out,
                        re.MULTILINE,
                    )
                    print(
                        f"RESULT {key} exit={status} {' | '.join(events)}", flush=True
                    )
                    if status:
                        relevant = [
                            line
                            for line in err.splitlines()
                            if re.search(
                                r"Error|Fatal|Cannot|Missing symbol|failed|Segmentation|Aborted|symbol not found",
                                line,
                                re.IGNORECASE,
                            )
                        ]
                        print("\n".join(relevant[-10:]), flush=True)
                    if args.module != "pycv":
                        failures += (
                            bool(status) or out.count("stage=after_kernel_close") != 2
                        )
                    else:
                        # Unpinned action cases may crash. A missing baseline or LOAD
                        # marker indicates a broken fixture, regardless of the pin.
                        mac_local_rejection = (
                            not linux
                            and host == "plain"
                            and scope == "local"
                            and status == 1
                            and "symbol not found in flat namespace '_PyBaseObject_Type'"
                            in err
                        )
                        failures += not mac_local_rejection and (
                            "stage=baseline" not in out
                            or "stage=loaded" not in out
                            or (args.variant == "pinned" and bool(status))
                            or (exercise == "load" and bool(status))
                        )
    return int(bool(failures))


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[1] == "python-host":
        sys.exit(run_python_host(sys.argv[2], [sys.argv[2], *sys.argv[3:]]))
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("base", "addons", "logs", "probes", "fixture"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    parser.add_argument("--module", required=True)
    parser.add_argument("--variant", required=True)
    parser.add_argument("--host", nargs="+", default=["plain"])
    parser.add_argument("--python", default="")
    parser.add_argument("--runtime", nargs="*", default=[])
    sys.exit(run_matrix(parser.parse_args()))
