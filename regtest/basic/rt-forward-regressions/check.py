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


def run(
    deck,
    frames=((0, 0.2, 0.4),),
    files=None,
    error=None,
    grid=None,
    diagnostic_count=None,
):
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
        if diagnostic_count is not None:
            diagnostic, expected_count = diagnostic_count
            if result.stdout.count(diagnostic) != expected_count:
                raise AssertionError(
                    f"expected {expected_count} occurrences of {diagnostic!r}\n{result.stdout[-1400:]}"
                )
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


def path_lambda():
    reference = "".join(f"REMARK ARG=d.x d.x={i}\nEND\n" for i in (1, 2, 3))
    template = (
        DISTANCE
        + "p: PATH ARG=d.x REFERENCE=path.pdb TYPE=EUCLIDEAN LAMBDA=LAMBDA_VALUE"
    )
    deck = template + "\nb: BIASVALUE ARG=p.zpath" + output("p.spath,p.zpath")
    frames = ((0, 1.25, 0), (0, 2.1, 0))
    control, force = run(
        deck.replace("LAMBDA_VALUE", "0.5"), frames, {"path.pdb": reference}
    )
    for value in ("1/2", "0.25+0.25"):
        data, other_force = run(
            deck.replace("LAMBDA_VALUE", value), frames, {"path.pdb": reference}
        )
        for actual, expected in zip(data, control):
            same(actual, expected)
        same([item[1][0] for item in other_force], [item[1][0] for item in force])
    run(
        deck.replace("LAMBDA_VALUE", "0"),
        frames,
        {"path.pdb": reference},
        error="LAMBDA must be",
    )


def property_labels():
    first = "".join(f"REMARK ARG=d d={i} X={i}\nEND\n" for i in (1, 2, 3))
    second = "".join(f"REMARK ARG=d d={i} X={10 * i}\nEND\n" for i in (1, 2, 3))
    deck = """d: DISTANCE ATOMS=1,2 NOPBC
p: GPROPERTYMAP REFERENCE=first.pdb TYPE=EUCLIDEAN PROPERTY=X LAMBDA=2
q: GPROPERTYMAP REFERENCE=second.pdb TYPE=EUCLIDEAN PROPERTY=X LAMBDA=2"""
    data, _ = run(
        deck + output("p_X,q_X"),
        ((0, 1.25, 0),),
        {"first.pdb": first, "second.pdb": second},
    )
    close(data[0][1], 10 * data[0][0])


def geometric_path_weights():
    reference = [
        ((0, 0, 0), (x, 0, 0), (0, 0.3, 0), (0, 0, 0.3)) for x in (0.32, 0.52, 0.72)
    ]
    pdb = "".join(pdb_frame(frame, beta=(1, 2, 4, 8)) for frame in reference)
    deck = """g: GPATH REFERENCE=path.pdb TYPE=OPTIMAL
correct: GEOMETRIC_PATH ARG=g_data.disp PROPERTY=g_ind REFERENCE=g_data_ref METRIC={RMSD DISPLACEMENT TYPE=OPTIMAL ALIGN=1,1,1,1 DISPLACE=1,2,4,8} METRIC_COMPONENT=disp"""
    current = ((0, 0, 0), (0.37, 0.06, 0), (0, 0.3, 0), (0.02, 0, 0.35))
    data, _ = run(
        deck + output("g.s,g.z,correct.s,correct.z"), (current,), {"path.pdb": pdb}
    )
    same(data[0][:2], data[0][2:])


def drmsd_units():
    frame = ((0, 0, 0), (0.3, 0, 0), (0.9, 0, 0))
    deck = "r: DRMSD REFERENCE=ref.pdb SQUARED NOPBC\nb: BIASVALUE ARG=r" + output("r")
    for units in ("", "UNITS LENGTH=A\n"):
        data, force = run(units + deck, (frame,), {"ref.pdb": pdb_frame(frame)})
        close(data[0][0], 0)
        close(force[0][1][0], 0)


def drmsd_models():
    first = ((0, 0, 0), (0.3, 0, 0), (0.9, 0, 0))
    second = ((0, 0, 0), (0.4, 0, 0), (1.1, 0, 0))
    deck = "r: DRMSD REFERENCE=ref.pdb SQUARED NOPBC" + output("r")
    for order in ((0, 1, 2), (0, 2, 1)):
        data, _ = run(
            deck,
            (first, second),
            {"ref.pdb": pdb_frame(first) + pdb_frame(second, order)},
        )
        close(data[0][0], 0)
        close(data[1][1], 0)
    run(
        deck,
        (first,),
        {"ref.pdb": pdb_frame(first) + pdb_frame(second, (0, 1, 1))},
        error="duplicate atom serial",
    )


def pca_precision():
    pdb = "REMARK ARG=a,b,c a=0.2 b=0.2 c=0.2\nEND\nREMARK TYPE=DIRECTION ARG=a,b,c a=1 b=1 c=0\nEND\n"
    deck = """a: DISTANCE ATOMS=1,2 NOPBC
b: DISTANCE ATOMS=1,3 NOPBC
c: DISTANCE ATOMS=1,4 NOPBC
p: PCAVARS ARG=a,b,c TYPE=EUCLIDEAN REFERENCE=ref.pdb"""
    data, _ = run(deck + output("p.*"), ((0, 1.2, 1.2, 0.2001),), {"ref.pdb": pdb})
    same(data[0], (math.sqrt(2), 0.0001))


def pca_order():
    frame = ((0, 0, 0), (0.3, 0, 0), (0, 0.3, 0), (0, 0, 0.3))
    direction = ((0, 0, 0), (0.1, 0, 0), (0, 0, 0), (0, 0, 0))
    deck = "p: PCAVARS TYPE=SIMPLE REFERENCE=ref.pdb NOPBC" + output("p.*")
    run(deck, (frame,), {"ref.pdb": pdb_frame(frame) + pdb_frame(direction)})
    run(
        deck,
        (frame,),
        {"ref.pdb": pdb_frame(frame) + pdb_frame(direction, (0, 2, 1, 3))},
        error="direction atoms must match",
    )


def mass_charge_order():
    frame = ((0, 0, 0), (0.2, 0, 0))
    deck = """READMASSCHARGE PDBFILE=atoms.pdb
m: MASS ATOMS=1,2
q: CHARGE ATOMS=1,2"""
    for order in ((0, 1), (1, 0)):
        pdb = pdb_frame(frame, order, occupancy=(12, 16), beta=(0.25, -0.25))
        data, _ = run(deck + output("m,q"), (frame,), {"atoms.pdb": pdb})
        same(data[0], (12, 16, 0.25, -0.25))
    pdb = pdb_frame(frame, (0, 0), occupancy=(12, 16), beta=(0.25, -0.25))
    run(deck + output("m,q"), (frame,), {"atoms.pdb": pdb}, error="each atom serial")


def fixed_metadata():
    deck = """f1: FIXEDATOM AT=0.1,0,0 SET_MASS=2 SET_CHARGE=-1
f2: FIXEDATOM AT=0.3,0,0 SET_MASS=3 SET_CHARGE=1
m: MASS ATOMS=f1,f2
q: CHARGE ATOMS=f1,f2
ms: MASS ATOMS=f2
qs: CHARGE ATOMS=f1"""
    data, _ = run(deck + output("m,q,ms,qs"))
    same(data[0], (2, 3, -1, 1, 3, -1))


def phase_weights():
    template = """w: CONSTANT VALUES=-1,-2
c: CENTER ATOMS=1,2 PHASES WEIGHTS=WEIGHT
p: POSITION ATOM=c NOPBC
d: DISTANCE ATOMS=c,3
b: BIASVALUE ARG=d"""
    frame = ((0.1, 0.1, 0.1), (0.25, 0.1, 0.1), (0.4, 0.2, 0.1))
    inline, inline_force = run(
        template.replace("WEIGHT\n", "-1,-2\n") + output("p.x,p.y,p.z,d"), (frame,)
    )
    vector, vector_force = run(
        template.replace("WEIGHT\n", "w\n") + output("p.x,p.y,p.z,d"), (frame,)
    )
    same(vector[0], inline[0])
    same(vector_force[0][1], inline_force[0][1])


def periodic_average():
    for bounds in ("2,7", "1+1,7", "-PI,PI"):
        deck = (
            DISTANCE + f"q: CUSTOM ARG=d.x FUNC=x PERIODIC={bounds}\na: AVERAGE ARG=q"
        )
        data, _ = run(deck + output("q,a"), ((0, 2.5),) * 3)
        same(data[-1], (2.5, 2.5))


def equivalent_domains():
    for action, args, suffix in (
        ("MOMENTS", "a,b", " POWERS=2"),
        ("VSTACK", "a,b", ""),
        ("CONCATENATE", "a,b", ""),
    ):
        head = DISTANCE if action == "MOMENTS" else VECTOR
        deck = (
            head
            + "a: CUSTOM ARG=d.x FUNC=0.1*x PERIODIC=0,1\nb: CUSTOM ARG=d.x FUNC=0.3*x PERIODIC=BOUNDS\n"
        )
        deck += f"s: {action} ARG={args}{suffix}" + output(
            "s.*" if action == "MOMENTS" else "s"
        )
        control, _ = run(deck.replace("BOUNDS", "0,1"))
        equal, _ = run(deck.replace("BOUNDS", "0.000,1.000"))
        same(equal[0], control[0])
        run(deck.replace("BOUNDS", "0,1.1"), error="domain")


def periodic_selection():
    deck = (
        VECTOR
        + """q: CUSTOM ARG=d.x FUNC=x PERIODIC=-2,2
v: CUSTOM ARG=d.x FUNC=x+0.01 PERIODIC=-2,2
m: VSTACK ARG=q,v
f: FLATTEN ARG=m
a: SELECT_COMPONENTS ARG=q COMPONENTS=1
b: SELECT_COMPONENTS ARG=m COMPONENTS=1.1
c: SELECT_COMPONENTS ARG=f COMPONENTS=1
ba: RESTRAINT ARG=a AT=1.9 KAPPA=1
bb: RESTRAINT ARG=b AT=1.9 KAPPA=1
bc: RESTRAINT ARG=c AT=1.9 KAPPA=1"""
    )
    data, force = run(deck + output("ba.bias,bb.bias,bc.bias"), ((0, -1.9, 0.2),))
    same(data[0], (0.02, 0.02, 0.02))
    close(force[0][1][0], -0.6)


def determinant():
    for size in (9, 10, 12):
        values = ",".join(
            str(2 if i == j else 0) for i in range(size) for j in range(size)
        )
        deck = f"a: CONSTANT NROWS={size} NCOLS={size} VALUES={values}\nd: DETERMINANT ARG=a"
        data, _ = run(deck + output("d"))
        close(data[0][0], 2**size)


def inverse_failure():
    deck = """v: CONSTANT VALUES=1,0
h: CONSTANT VALUES=0,1
d: DISTANCE ATOMS1=1,3 ATOMS2=1,2 COMPONENTS NOPBC
w: CUSTOM ARG=d.x,h,v FUNC=x*(1-y)+(2-x)*y+1.75*z PERIODIC=NO
m: VSTACK ARG=v,w
i: INVERT_MATRIX ARG=m"""
    data, _ = run(deck + output("i"), ((0, 1, 0.25), (0, 1.5, 0.25)))
    same(data[0], (1, -2, 0, 1))
    run(
        deck + output("i"),
        ((0, 1, 0.25), (0, 2, 0.25), (0, 1.5, 0.25)),
        error="cannot invert",
    )
    run(
        "a: CONSTANT NROWS=2 NCOLS=2 VALUES=1,0,0,0\ni: INVERT_MATRIX ARG=a"
        + output("i"),
        error="cannot invert",
    )


def singleton_covariance():
    deck = VECTOR + "w: CONSTANT VALUES=2,1\nc: COVARIANCE_MATRIX ARG=d.x WEIGHTS=w"
    data, _ = run(deck + output("c"), ((0, 1, 3),))
    close(data[0][0], 11 / 3)


def periodic_grid():
    deck = """g: REFERENCE_GRID GRID_MIN=0 GRID_MAX=1 GRID_BIN=5 FUNC=cos(2*pi*x) PERIODIC=YES
f: EVALUATE_FUNCTION_FROM_GRID GRID=g ARG=d.x INTERPOLATION_TYPE=linear
b: BIASVALUE ARG=f"""
    frames = tuple((0, position) for position in (0.07, 1.07, -0.93, 0.97, 1.97, -0.03))
    data, forces = run(DISTANCE + deck + output("f"), frames)
    for start in (0, 3):
        value = data[start][0]
        force = forces[start][1][0]
        for i in (start + 1, start + 2):
            close(data[i][0], value)
            close(forces[i][1][0], force)


def interpolated_periodic_grid():
    deck = (
        DISTANCE
        + """g: REFERENCE_GRID GRID_MIN=0 GRID_MAX=1 GRID_BIN=5 FUNC=cos(2*pi*x) PERIODIC=YES
i: INTERPOLATE_GRID ARG=g INTERPOLATION_TYPE=linear GRID_MIN=1.1 GRID_MAX=2.1 GRID_BIN=5
v: EVALUATE_FUNCTION_FROM_GRID GRID=i ARG=d.x INTERPOLATION_TYPE=linear
b: BIASVALUE ARG=v"""
        + output("v")
    )
    frames = ((0, 0.87), (0, 0.870001), (0, 0.869999))
    values, forces = run(deck, frames)
    midpoint = (math.cos(2 * math.pi * 0.8) + 1) / 2
    previous = (math.cos(2 * math.pi * 0.6) + math.cos(2 * math.pi * 0.8)) / 2
    close(values[0][0], previous + (midpoint - previous) * 0.85)
    close(forces[0][1][0], -(values[1][0] - values[2][0]) / 2e-6, 1e-6)


def upper_endpoint():
    deck = """g: REFERENCE_GRID GRID_MIN=0 GRID_MAX=3 GRID_BIN=3 FUNC=x PERIODIC=NO
f: EVALUATE_FUNCTION_FROM_GRID GRID=g ARG=d.x INTERPOLATION_TYPE=linear
b: BIASVALUE ARG=f"""
    data, force = run(DISTANCE + deck + output("f"), ((0, 2.75), (0, 3)))
    same([row[0] for row in data], (2.75, 3))
    same([row[1][0] for row in force], (-1, -1))


def infinite_extrema():
    deck = (
        DISTANCE
        + """g: REFERENCE_GRID FUNC=x PERIODIC=NO GRID_MIN=2 GRID_MAX=3 GRID_BIN=4
f: CUSTOM ARG=g,d.x FUNC=1/(x-y) PERIODIC=NO
n: CUSTOM ARG=f FUNC=-x PERIODIC=NO
hi: FIND_GRID_MAXIMUM ARG=f NOINTERPOL
lo: FIND_GRID_MINIMUM ARG=n NOINTERPOL"""
    )
    data, _ = run(deck + output("hi.*,lo.*"), ((0, 1.9), (0, 2.5), (0, 2.42)))
    same(data[1], (2.5, math.inf, 2.5, -math.inf))
    if not all(math.isfinite(x) for x in data[2]):
        raise AssertionError(data[2])


def grid_lattices():
    deck = """g: REFERENCE_GRID FUNC=x PERIODIC=NO GRID_MIN=0 GRID_MAX=2 GRID_BIN=4
h: REFERENCE_GRID FUNC=x PERIODIC=NO GRID_MIN=MINIMUM GRID_MAX=MAXIMUM GRID_BIN=4
a: CUSTOM ARG=g,h FUNC=x+y PERIODIC=NO
DUMPGRID ARG=a FILE=grid STRIDE=1"""
    (grid,) = run(deck.replace("MINIMUM", "0").replace("MAXIMUM", "2"), grid=("grid",))
    for x, value, *_ in grid:
        close(value, 2 * x)
    shifted = deck.replace("MINIMUM", "1").replace("MAXIMUM", "3")
    diagnostic = "Combining grid values by index."
    (legacy,) = run(
        shifted, ((0, 0.2),) * 3, grid=("grid",), diagnostic_count=(diagnostic, 1)
    )
    by_index = shifted.replace("a: CUSTOM", "a: CUSTOM_GRID").replace(
        "FUNC=x+y PERIODIC=NO", "FUNC=x+y PERIODIC=NO MATCH_GRID_BY_INDEX"
    )
    (grid,) = run(
        by_index, ((0, 0.2),) * 3, grid=("grid",), diagnostic_count=(diagnostic, 0)
    )
    if legacy != grid:
        raise AssertionError("explicit grid index matching changed the result")
    for x, value, *_ in grid:
        close(value, 2 * x + 1)


def gathered_grid():
    deck = (
        DISTANCE
        + """h: KDE ARG=d.x BANDWIDTH=0.1 GRID_MIN=0 GRID_MAX=3 GRID_BIN=60
g: GATHER_REPLICAS ARG=h
DUMPGRID ARG=h FILE=direct STRIDE=1
DUMPGRID ARG=g.rep-1 FILE=gathered STRIDE=1"""
    )
    direct, gathered = run(deck, grid=("direct", "gathered"))
    for a, b in zip(direct, gathered):
        same(a, b)


def histogram_normalization():
    deck = (
        DISTANCE
        + """w: CUSTOM ARG=d.x FUNC=log(5*x) PERIODIC=NO
h: HISTOGRAM ARG=d.x KERNEL=DISCRETE GRID_MIN=0 GRID_MAX=1 GRID_BIN=5 LOGWEIGHTS=w NORMALIZATION=MODE
DUMPGRID ARG=h FILE=hist STRIDE=2"""
    )
    frames = ((0, 0.2), (0, 0.2), (0, 0.8))
    for mode in ("true", "false", "ndata"):
        run(deck.replace("MODE", mode), frames, grid=("hist",))
    run(deck.replace("MODE", "typo"), frames, error="NORMALIZATION must be")


def envelope_cutoff():
    deck = """e: INENVELOPE ATOMS=1,3 FIELD_ATOMS=2 BANDWIDTH=0.25,0.05,0.05 CUTOFF=3.125 CONTOUR={EXP R_0=10}
s: SUM ARG=e PERIODIC=NO
b: BIASVALUE ARG=s"""
    frames = tuple(((0, y, 0), (0, 0, 0), (1.3, 1.3, 0)) for y in (0.12, 0.13))
    data, forces = run(deck + output("b.bias"), frames)
    if data[0][0] <= 0 or abs(forces[0][0][1]) < 1e-6:
        raise AssertionError((data, forces))
    close(data[1][0], 0)
    same(forces[1][0], (0, 0, 0))


CHECKS = (
    squared_threshold,
    squared_switch_offset,
    numbered_contacts,
    distinct_contacts,
    path_lambda,
    property_labels,
    geometric_path_weights,
    drmsd_units,
    drmsd_models,
    pca_precision,
    pca_order,
    mass_charge_order,
    fixed_metadata,
    phase_weights,
    periodic_average,
    equivalent_domains,
    periodic_selection,
    determinant,
    inverse_failure,
    singleton_covariance,
    periodic_grid,
    interpolated_periodic_grid,
    upper_endpoint,
    infinite_extrema,
    grid_lattices,
    gathered_grid,
    histogram_normalization,
    envelope_cutoff,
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
