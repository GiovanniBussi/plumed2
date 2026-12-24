import os
from pathlib import Path
import subprocess
import sys


build = Path(sys.argv[1]).resolve()
suffix = ".exe" if os.name == "nt" else ""
# Windows reports a skipped guard page as an access violation; the POSIX
# guard-page model reports the same condition with its own exit code.
skipped = 0xC0000005 if os.name == "nt" else 86


def run(variant, mode, api, fixture, count):
    command = [str(build / f"{variant}{suffix}"), mode, api, fixture, str(count)]
    print("\n", " ".join(command), flush=True)
    result = subprocess.run(command, timeout=120, check=False)
    code = result.returncode & 0xFFFFFFFF
    print(f"Exit code {code:#x} ({result.returncode})", flush=True)
    return code


for api in ("explicit", "bound"):
    if run("probed", "plain", api, "gaussians", 384):
        sys.exit("Numerical control failed on an ordinary thread")
    ordinary_result = run("unprobed", "plain", api, "gaussians", 384)
    if ordinary_result not in (0, skipped) or (os.name != "nt" and ordinary_result):
        sys.exit(
            "The original fixture failed on an ordinary thread for an unexpected reason"
        )
    original_result = run("unprobed", "guarded", api, "gaussians", 384)
    if original_result not in (0, skipped):
        sys.exit("The original fixture failed for an unexpected reason")
    if run("probed", "guarded", api, "gaussians", 384):
        sys.exit("The original fixture failed even with probing")
    trials = (
        (("guarded", 8192), ("guarded", 16384), ("fiber", 8192))
        if os.name == "nt"
        else (("guarded", 2048),)
    )
    for mode, count in trials:
        if run("probed", mode, api, "variables", count):
            sys.exit("Probing did not protect the many-variable test")
        unprobed_result = run("unprobed", mode, api, "variables", count)
        if unprobed_result == skipped:
            break
        if unprobed_result:
            sys.exit("The unprobed test failed for an unexpected reason")
    else:
        sys.exit("The many-variable test did not detect the missing probe")
