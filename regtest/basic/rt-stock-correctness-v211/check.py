"""Small end-to-end checks for the v2.11 correctness fixes."""

import math
import os
from pathlib import Path
import shlex
import subprocess
import sys

PLUMED = shlex.split(sys.argv[1])
MD = "d: DISTANCE ATOMS=1,2 NOPBC\n"


def field_rows(path):
    return [
        list(map(float, line.split()))
        for line in path.read_text().splitlines()
        if line and not line.startswith("#")
    ]


def trajectory(path, distances):
    path.write_text(
        "".join(
            f"3\n10 10 10\nX 0 0 0\nX {d} 0 0\nX 0 {2 + 0.02 * d} 0\n"
            for d in distances
        )
    )


def create(name, deck):
    path = Path(name)
    path.mkdir()
    (path / "plumed.dat").write_text(deck)
    return path


def run(path, cmd, error=None, stdin=None):
    process = subprocess.run(
        [*PLUMED, *cmd],
        cwd=path,
        text=True,
        input=stdin,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        env=os.environ | {"PLUMED_STACK_TRACE": "no"},
    )
    if error is None:
        assert process.returncode == 0, process.stdout
    else:
        assert process.returncode != 0 and error in process.stdout, process.stdout


def driver(path, *args, error=None):
    run(
        path,
        ["driver", "--ixyz", "traj.xyz", "--length-units", "nm", "--kt", "1", *args],
        error=error,
    )


def projection():
    case = create(
        "projection",
        "p: PROJECTION_ON_AXIS AXIS_ATOMS=1,2 ATOM=3 NOPBC\n"
        "BIASVALUE ARG=p.ext\nPRINT ARG=p.* FILE=COLVAR FMT=%.15g\n",
    )
    xyz = case / "traj.xyz"
    xyz.write_text(
        "3\n10 10 10\nX 0 0 0\nX 2 2 2\nX 1.00000001 1 1\n"
        "3\n10 10 10\nX 0 0 0\nX 2 0 0\nX 1 0 0\n"
    )
    driver(case, "--dump-forces", "forces")
    rows = field_rows(case / "COLVAR")
    assert math.isclose(rows[0][2], math.sqrt(2 / 3) * 1e-8, rel_tol=3e-8)
    assert rows[1][2] == 0.0
    assert "nan" not in (case / "forces").read_text().lower()
    xyz.write_text("3\n10 10 10\nX 0 0 0\nX 0 0 0\nX 1 0 0\n")
    driver(case, error="must have distinct positions")
    print("Projection resolves small extensions and rejects coincident endpoints.")


def grid_consumers():
    base = (
        "a: REFERENCE_GRID FUNC=x VAR=x GRID_MIN=0 GRID_MAX=2 GRID_BIN=2 PERIODIC=NO\n"
    )
    same = create(
        "same-grid",
        base + "g: GATHER_REPLICAS ARG=a\n"
        "DUMPGRID ARG=a FILE=original STRIDE=1\nDUMPGRID ARG=g.rep-1 FILE=gathered STRIDE=1\n",
    )
    trajectory(same / "traj.xyz", [1])
    driver(same)
    assert field_rows(same / "original") == field_rows(same / "gathered")
    shifted = create(
        "shifted-grid",
        base
        + "b: REFERENCE_GRID FUNC=x VAR=x GRID_MIN=1 GRID_MAX=3 GRID_BIN=2 PERIODIC=NO\n"
        "c: CUSTOM ARG=a,b FUNC=x+y PERIODIC=NO\nDUMPGRID ARG=c FILE=wrong STRIDE=1\n",
    )
    trajectory(shifted / "traj.xyz", [1])
    driver(shifted, error="input grids must have identical coordinates")
    print(
        "Replica grids retain their coordinates and pointwise functions reject shifted axes."
    )


def kde_zero():
    common = (
        " GRID_MIN=0,0 GRID_MAX=3,3 GRID_BIN=24,24 NO_EXTEND\n"
        "a: INTEGRATE_GRID ARG=h PERIODIC=NO\nPRINT ARG=a FILE=VOL FMT=%.15g\n"
    )
    literal = create(
        "literal-width",
        MD + "h: HISTOGRAM ARG=d,d BANDWIDTH=0.2,0 NORMALIZATION=true" + common,
    )
    named = create(
        "named-width",
        MD + "x: CUSTOM ARG=d FUNC=x/7.5 PERIODIC=NO\n"
        "y: CUSTOM ARG=d FUNC=x-1.5 PERIODIC=NO\n"
        "b: CONCATENATE ARG=x,y\nh: HISTOGRAM ARG=d,d BANDWIDTH=b NORMALIZATION=true"
        + common,
    )
    for case in (literal, named):
        trajectory(case / "traj.xyz", [1.5, 1.5])
        driver(case)
    value = field_rows(literal / "VOL")[-1][1]
    assert math.isfinite(value) and math.isclose(
        field_rows(named / "VOL")[-1][1], value, rel_tol=1e-12
    )
    print("Literal and dynamic zero bandwidth give the same finite normalization.")


def energy_drift():
    cases = (
        "e: ENERGY\n",
        "e: LENNARD_JONES GROUPA=1,2 SIGMA=1 EPSILON=1 CUTOFF=2.5\n",
    )
    for n, head in enumerate(cases):
        case = create(
            f"drift-{n}",
            head + "BIASVALUE ARG=e\n"
            "EFFECTIVE_ENERGY_DRIFT PRINT_STRIDE=25 FILE=effective FMT=%18.10f\n",
        )
        (case / "input.xyz").write_text("2\n10 10 10\nX 0 0 0\nX 1.5 0 0\n")
        run(
            case,
            ["simplemd"],
            stdin=(
                "inputfile input.xyz\noutputfile output.xyz\n"
                "temperature NVE\ntstep 0.002\nnstep 250\nepsilon 1\n"
                "nstat 25 energies.dat\nnconfig 25 frames.xyz\nplumed plumed.dat\n"
            ),
        )
    a, b = Path("drift-0"), Path("drift-1")
    assert (a / "frames.xyz").read_bytes() == (b / "frames.xyz").read_bytes()
    left, right = field_rows(a / "effective"), field_rows(b / "effective")
    assert len(left) == len(right)
    for x, y in zip(left, right):
        assert math.isclose(x[1], y[1], abs_tol=1e-9), (x, y)
    print(
        "ENERGY and explicit Lennard-Jones biases give the same effective-energy drift."
    )


def accumulated_histogram():
    deck = (
        "CHECKPOINT FILE=plumed.cpt\n"
        + MD
        + "h: HISTOGRAM ARG=d GRID_MIN=0 GRID_MAX=5 GRID_BIN=20 BANDWIDTH=0.25\n"
        "DUMPGRID ARG=h FILE=grid STRIDE=1 PRINT_ONE_FILE FMT=%.15g\n"
    )
    full = create("hist-full", deck)
    split = create("hist-split", deck)
    trajectory(full / "traj.xyz", [1, 2, 3, 4])
    trajectory(split / "traj.xyz", [1, 2, 3])
    driver(full, "--initial-step", "1", "--checkpoint-stride", "2")
    driver(split, "--initial-step", "1", "--checkpoint-stride", "2")
    trajectory(split / "traj.xyz", [1, 2, 3, 4])
    driver(split, "--initial-step", "1", "--restart-from-checkpoint", "plumed.cpt")
    assert (split / "grid").read_bytes() == (full / "grid").read_bytes()
    print("An expanding histogram resumes with an identical grid history.")


def checkpoint_arguments():
    for name, options in (
        ("METAD", "HEIGHT=1 BIASFACTOR=10"),
        ("PBMETAD", "HEIGHT=1 BIASFACTOR=10"),
        ("OPES_METAD", "BARRIER=10"),
        ("OPES_METAD_EXPLORE", "BARRIER=10"),
    ):
        deck = (
            "CHECKPOINT FILE=plumed.cpt\n"
            + MD
            + "b: DISTANCE ATOMS=1,3 NOPBC\n"
            + f"m: {name} ARG=d,b TEMP=120.272355 PACE=2 SIGMA=0.1,0.1 {options}\n"
            "PRINT ARG=m.bias FILE=COLVAR\n"
        )
        case = create(name.lower(), deck)
        trajectory(case / "traj.xyz", [1 + i * 0.01 for i in range(10)])
        driver(case, "--checkpoint-stride", "4")
        (case / "plumed.dat").write_text(deck.replace("ARG=d,b", "ARG=b,d"))
        driver(
            case,
            "--restart-from-checkpoint",
            "plumed.cpt",
            error="different argument order",
        )
        (case / "plumed.dat").write_text(deck)
        driver(case, "--restart-from-checkpoint", "plumed.cpt")
    print(
        "Four checkpointed biases reject reordered arguments and accept the original order."
    )


def normalization():
    deck = (
        MD + "m: METAD ARG=d HEIGHT=6 SIGMA=0.1 PACE=4 BIASFACTOR=10 "
        "GRID_MIN=0 GRID_MAX=2 GRID_BIN=100 CALC_RCT ACCELERATION FREQUENCY_ADAPTIVE "
        "FA_UPDATE_FREQUENCY=1 FA_MAX_PACE=10\n"
        "PRINT ARG=m.bias,m.rct,m.rbias,m.pace FILE=COLVAR FMT=%.15g\n"
    )
    case = create("metad-rct", deck)
    trajectory(case / "traj.xyz", [1] * 16)
    driver(case, "--timestep", "1")
    rows = field_rows(case / "COLVAR")
    assert all(
        math.isclose(bias - rct, rbias, abs_tol=1e-12)
        for _, bias, rct, rbias, _ in rows
    )
    assert rows[11][2] > rows[10][2] > 0
    big = create(
        "metad-overflow",
        deck.replace("HEIGHT=6", "HEIGHT=25")
        .replace("PACE=4", "PACE=100")
        .replace("FA_MAX_PACE=10", "FA_MAX_PACE=1000"),
    )
    trajectory(big / "traj.xyz", [1] * 105)
    driver(big, "--timestep", "1")
    assert field_rows(big / "COLVAR")[101][4] == 1000
    print("METAD reports contemporaneous normalization and caps the adaptive pace.")


def metad_grid_history():
    for name in ("METAD", "PBMETAD"):
        multifile = name == "PBMETAD"
        suffix = "S" if multifile else ""
        files = ("BIAS1", "BIAS2") if multifile else ("BIAS",)
        deck = (
            MD
            + "b: DISTANCE ATOMS=1,3 NOPBC\n"
            + f"m: {name} ARG=d,b TEMP=120.272355 PACE=2 SIGMA=0.1,0.1 HEIGHT=1 "
            "BIASFACTOR=10 GRID_MIN=0.5,1.5 GRID_MAX=1.5,2.5 GRID_BIN=20,20"
        )
        output = "\nPRINT ARG=m.bias FILE=COLVAR FMT=%.15g\n"
        history = create(
            name.lower() + "-grid-writer",
            deck
            + " STORE_GRIDS GRID_WSTRIDE=4 "
            + f"GRID_WFILE{suffix}="
            + ",".join(files)
            + output,
        )
        trajectory(history / "traj.xyz", [1] * 8 + [2.4] * 5)
        driver(history)
        results = []
        for mode in ("append", "last"):
            case = create(
                name.lower() + "-grid-" + mode,
                deck
                + " UPDATE_UNTIL=0 "
                + f"GRID_RFILE{suffix}="
                + ",".join(files)
                + output,
            )
            for name_in in files:
                contents = (history / name_in).read_bytes()
                if mode == "last":
                    contents = contents[contents.rfind(b"#! FIELDS ") :]
                (case / name_in).write_bytes(contents)
            trajectory(case / "traj.xyz", [1.01, 2.41])
            driver(case)
            results.append((case / "COLVAR").read_bytes())
        assert results[0] == results[1]
    print("Appended growing METAD and PBMETAD grid histories restore the last lattice.")


def opes_state_history():
    for name, expression in (
        ("OPES_METAD", "ARG=d SIGMA=0.2 BARRIER=10 FILE=KERNELS"),
        ("OPES_METAD_EXPLORE", "ARG=d SIGMA=0.2 BARRIER=10 FILE=KERNELS"),
        ("OPES_EXPANDED", "ARG=ec.* OBSERVATION_STEPS=1 FILE=DELTAFS"),
    ):
        deck = MD
        if name == "OPES_EXPANDED":
            deck += "ec: ECV_UMBRELLAS_LINE ARG=d CV_MIN=0 CV_MAX=2 SIGMA=0.2 TEMP=120.272355\n"
        deck += f"o: {name} PACE=2 {expression}"
        output = "\nPRINT ARG=o.bias FILE=COLVAR FMT=%.15g\n"
        writer = create(
            name.lower() + "-state-writer",
            deck + " STATE_WFILE=STATE STATE_WSTRIDE=4 STORE_STATES" + output,
        )
        trajectory(writer / "traj.xyz", [1 + i * 0.02 for i in range(13)])
        driver(writer)
        contents = (writer / "STATE").read_bytes()
        assert contents.count(b"#! FIELDS ") > 1
        for mode in ("append", "last"):
            reader = create(
                name.lower() + "-state-" + mode,
                deck + " RESTART=YES STATE_RFILE=STATE" + output,
            )
            trajectory(reader / "traj.xyz", [1])
            data = (
                contents
                if mode == "append"
                else contents[contents.rfind(b"#! FIELDS ") :]
            )
            (reader / "STATE").write_bytes(data)
            expected = (
                "STATE_RFILE contains multiple snapshots" if mode == "append" else None
            )
            driver(reader, error=expected)
    print(
        "All three OPES readers diagnose appended histories and read a single snapshot."
    )


if __name__ == "__main__":
    projection()
    grid_consumers()
    kde_zero()
    energy_drift()
    accumulated_histogram()
    checkpoint_arguments()
    normalization()
    metad_grid_history()
    opes_state_history()
