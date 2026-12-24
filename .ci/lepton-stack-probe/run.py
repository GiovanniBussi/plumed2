import os
from pathlib import Path
import subprocess
import sys


build = Path(sys.argv[1]).resolve()
suffix = ".exe" if os.name == "nt" else ""
for variant, expected in (
    ("probed", 0),
    ("unprobed", 0xC0000005 if os.name == "nt" else 86),
):
    print(f"\nRunning checked-in regression with variant {variant}", flush=True)
    result = subprocess.run(
        [str(build / f"{variant}{suffix}")], timeout=120, check=False
    )
    code = result.returncode & 0xFFFFFFFF
    print(f"Exit code {code:#x} ({result.returncode})", flush=True)
    if code != expected:
        sys.exit(f"Expected exit {expected:#x} from {variant}")
