"""Keep direct BLAS/LAPACK calls within the numerical backends."""

import re
from pathlib import Path

src = Path(__file__).resolve().parents[2] / "src"
routines = set()
for component in ("blas", "lapack"):
    header = (src / component / f"{component}.h").read_text()
    routines.update(re.findall(r"PLUMED_BLAS_F77_FUNC\(\s*([a-z0-9_]+)\s*,", header))

names = "|".join(sorted(routines))
raw_call = re.compile(
    r"\b(?:plumed_(?:blas|lapack)_\w+|PLUMED_BLAS_F77_FUNC)\b"
    rf"|\b(?:{names})_?\s*\("
    rf"|&\s*(?:{names})_?\b",
    re.IGNORECASE,
)
raw_header = re.compile(r'^\s*#\s*include\s*[<"](?:blas/blas|lapack/lapack)\.h[">]')
exceptions = {"tools/Linalg.cpp", "tools/Tensor.cpp", "linalg/OpenBlas.cpp"}
errors = []
for path in sorted(src.glob("*/*")):
    if path.suffix not in {".cpp", ".c", ".h", ".hpp", ".cu", ".cuh", ".inc"}:
        continue
    relative = path.relative_to(src)
    if relative.parts[0] in {"blas", "lapack"} or str(relative) in exceptions:
        continue
    for number, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
        if raw_header.search(line) or raw_call.search(line):
            errors.append(f"{relative}:{number}: use the typed Linalg interface")

if errors:
    raise SystemExit("\n".join(errors))
print("No direct production BLAS/LAPACK calls outside the backends")
