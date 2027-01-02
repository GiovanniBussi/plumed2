"""Exercise command and action loading with a source-loaded PDB reader."""

import os
from pathlib import Path
import shutil
import subprocess
import sys

program = sys.argv[1:]
source = Path(__file__).resolve().parent
for name in ("conf.pdb", "topol.tpr"):
    shutil.copyfile(source.parent / "rt-molinfo-tpr" / name, name)
shutil.copyfile(source.parent.parent / "trajectories/trajectory.xyz", "trajectory.xyz")
shutil.copyfile(source / "ReadTpr.cpp", "ReadTpr.cpp")


def run(*arguments, mode="AUTO", error=None):
    result = subprocess.run(
        [*program, *arguments],
        env=dict(os.environ, PLUMED_AUTOLOAD=mode, PLUMED_STACK_TRACE="no"),
        capture_output=True,
        text=True,
        timeout=120,
    )
    diagnostic = result.stdout + result.stderr
    if error is None:
        assert result.returncode == 0, (arguments, diagnostic)
    else:
        assert 0 < result.returncode < 128 and error in diagnostic, (
            arguments,
            diagnostic,
        )
    return result.stdout


assert "--itraj" in run("driver", "--help", mode="0")
Path("plumed.dat").write_text("LOAD FILE=ReadTpr.cpp\nREAD_TPR_FOR_TEST\n")
action = ("driver", "--ipdb", "conf.pdb", "--plumed", "plumed.dat")
trajectory = ("driver", "--itraj", "topol.tpr", "--plumed", "/dev/null")

run(*action)
run(*trajectory)
builtin = "chemfiles" in run("--list-modules", mode="0").split()
if builtin:
    run(*action, mode="0")
    run(*trajectory, mode="0")
else:
    for args in (action, trajectory):
        run(*args, mode="0", error="Chemfiles support requires the chemfiles module")
        run("--load-module=chemfiles", *args, mode="0")
        run(*args, mode="1")
    library = run(
        "--load-module=chemfiles", "modules", "--library", "chemfiles"
    ).strip()
    run(f"--load={library}", *trajectory, mode="0")
    for load in ("MODULE=chemfiles", f"FILE={{{library}}}"):
        Path("plumed.dat").write_text(
            f"LOAD {load}\nLOAD FILE=ReadTpr.cpp\nREAD_TPR_FOR_TEST\n"
        )
        run(*action, mode="0")

test_library = next(
    path.resolve()
    for path in Path(".").glob("ReadTpr.*")
    if path.suffix in {".dylib", ".so"}
)
run(f"--load={test_library}", "check_chemfiles_lifetime", mode="0")

print("Chemfiles command and action-input policies: OK")
