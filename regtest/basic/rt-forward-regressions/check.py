"""Small numerical and input-validation checks for the 2.10 regression fixes."""

import math
import subprocess
import sys
import tempfile
from pathlib import Path


def close(actual, expected, tolerance=1e-8):
    if not math.isclose(actual, expected, rel_tol=tolerance, abs_tol=tolerance):
        raise AssertionError(f"expected {expected}, got {actual}")


def same(actual, expected):
    if len(actual) != len(expected):
        raise AssertionError(f"expected {len(expected)} values, got {len(actual)}")
    for x, y in zip(actual, expected):
        close(x, y)


def rows(path):
    return [
        [float(value) for value in line.split()]
        for line in path.read_text().splitlines()
        if line.strip() and not line.startswith("#")
    ]


def run(deck, frames=((0, 0.2, 0.4),), files=None, error=None, grid=None):
    with tempfile.TemporaryDirectory(dir=".") as scratch:
        work = Path(scratch)
        (work / "plumed.dat").write_text(deck + "\n")
        trajectory = ""
        for frame in frames:
            trajectory += f"{len(frame)}\n10 10 10\n"
            for atom in frame:
                xyz = (atom, 0, 0) if isinstance(atom, (int, float)) else atom
                trajectory += "C " + " ".join(map(str, xyz)) + "\n"
        (work / "traj.xyz").write_text(trajectory)
        for name, contents in (files or {}).items():
            (work / name).write_text(contents)
        result = subprocess.run(
            sys.argv[1:]
            + [
                "driver",
                "--ixyz",
                "traj.xyz",
                "--length-units",
                "nm",
                "--timestep",
                "1",
                "--dump-forces",
                "forces",
                "--dump-forces-fmt",
                "%.12g",
            ],
            cwd=work,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=30,
        )
        if error is not None:
            if result.returncode == 0 or error not in result.stdout:
                raise AssertionError(
                    f"expected diagnostic {error!r}\n{result.stdout[-1400:]}"
                )
            return None
        if result.returncode:
            raise AssertionError(result.stdout[-2000:])
        if grid is not None:
            return [rows(work / name) for name in grid]
        forces = (work / "forces").read_text().splitlines()
        return [row[1:] for row in rows(work / "out")], [
            [
                tuple(map(float, line.split()[1:]))
                for line in forces[i + 2 : i + 2 + len(frames[0])]
            ]
            for i in range(0, len(forces), len(frames[0]) + 2)
        ]


def output(args):
    return f"\nPRINT ARG={args} FILE=out FMT=%.14g"


def pdb_frame(frame, order=None, beta=None, occupancy=None):
    order = range(len(frame)) if order is None else order
    beta = [1] * len(frame) if beta is None else beta
    occupancy = [1] * len(frame) if occupancy is None else occupancy
    return (
        "".join(
            f"ATOM  {i + 1:5d}  C   GLY A   1    "
            + "".join(f"{10 * x:8.3f}" for x in frame[i])
            + f"{occupancy[i]:6.2f}{beta[i]:6.2f}\n"
            for i in order
        )
        + "END\n"
    )


DISTANCE = "d: DISTANCE ATOMS=1,2 COMPONENTS NOPBC\n"
VECTOR = "d: DISTANCE ATOMS1=1,2 ATOMS2=1,3 COMPONENTS NOPBC\n"


def squared_threshold():
    frames = ((0, 0.2, 0.4), (0, 0.20001, 0.4), (0, 0.19999, 0.4))
    deck = (
        VECTOR
        + """r2: CUSTOM ARG=d.x FUNC=x*x PERIODIC=NO
a: MORE_THAN ARG=d.x SWITCH={RATIONAL R_0=0.2}
t: MORE_THAN ARG=r2 SQUARED SWITCH={RATIONAL R_0=0.2}
s: SUM ARG=t PERIODIC=NO
b: BIASVALUE ARG=s"""
    )
    data, forces = run(deck + output("a,t,b.bias"), frames)
    same(data[0][:2], data[0][2:4])
    close(forces[0][1][0], -(data[1][-1] - data[2][-1]) / 2e-5, 1e-7)
    data, forces = run(
        deck.replace("MORE_THAN", "LESS_THAN") + output("a,t,b.bias"), frames
    )
    same(data[0][:2], data[0][2:4])
    close(forces[0][1][0], -(data[1][-1] - data[2][-1]) / 2e-5, 1e-7)


def squared_switch_offset():
    frames = ((0, 0.05), (0, 0.2), (0, 0.21))
    for offset in (0, 0.1):
        template = (
            "c: COORDINATION GROUPA=1 GROUPB=2 NOPBC "
            f"SWITCH={{CUSTOM R_0=0.1 D_0={offset} D_MAX=10 FUNC=EXPRESSION}}\n"
            "b: BIASVALUE ARG=c"
        )
        direct, direct_forces = run(
            template.replace("EXPRESSION", "1/(1+x^6)") + output("c"), frames
        )
        squared, squared_forces = run(
            template.replace("EXPRESSION", "1/(1+x2^3)") + output("c"), frames
        )
        same([row[0] for row in direct], [row[0] for row in squared])
        same(
            [frame[1][0] for frame in direct_forces],
            [frame[1][0] for frame in squared_forces],
        )


def numbered_contacts():
    switch = "{RATIONAL R_0=0.25 D_MAX=0.8}"
    deck = f"""a: CONTACT_MATRIX NOPBC GROUP=1-4 SWITCH={switch}
m: CONTACT_MATRIX NOPBC GROUP1=1,2 GROUP2=3,4 SWITCH11={switch} SWITCH12={switch} SWITCH22={switch}"""
    data, _ = run(deck + output("a,m"), ((0.1, 0.2, 9.7, 9.8),))
    same(data[0][:16], data[0][16:])
    components = "w,x,y,z".split(",")
    args = ",".join(
        f"{label}.{component}" for label in ("a", "m") for component in components
    )
    deck = deck.replace("NOPBC", "NOPBC COMPONENTS").replace(
        "GROUP1=1,2 GROUP2=3,4", "GROUP1=1 GROUP2=2,3,4"
    )
    data, _ = run(deck + output(args), ((0.1, 0.2, 0.4, 9.8),))
    same(data[0][:64], data[0][64:])


def distinct_contacts():
    switch = "{RATIONAL R_0=0.25 D_MAX=0.8}"
    deck = f"""m: CONTACT_MATRIX GROUPA=1 GROUPB=2 NOPBC SWITCH={switch}
s: CONTACT_MATRIX GROUPA=1 GROUPB=1 NOPBC SWITCH={switch}
c: COORDINATION GROUPA=1 GROUPB=2 NOPBC SWITCH={switch}"""
    data, _ = run(deck + output("m,s,c"), ((0, 0), (0, 1e-8), (0, 1e-6), (0, 0.1)))
    for weight, self_weight, coordination in data:
        close(weight, coordination)
        close(self_weight, 0)


CHECKS = (
    squared_threshold,
    squared_switch_offset,
    numbered_contacts,
    distinct_contacts,
)

if __name__ == "__main__":
    failures = 0
    for check in CHECKS:
        try:
            check()
        except (AssertionError, ValueError, OSError, subprocess.TimeoutExpired) as exc:
            failures += 1
            print(f"{check.__name__}: {exc}", file=sys.stderr)
        else:
            print(check.__name__)
    sys.exit(bool(failures))
