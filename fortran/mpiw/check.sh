#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 3 ]]; then
  echo "Usage: $0 MPI_HEADER PLUMED_KERNEL PLUMED_WRAPPER_ARCHIVE [MPIEXEC_ARGS...]" >&2
  exit 2
fi

root=$(cd "$(dirname "$0")/../.." && pwd)
mpi_header=$(realpath "$1")
PLUMED_KERNEL=$(realpath "$2")
export PLUMED_KERNEL
wrapper=$(realpath "$3")
shift 3

fc=$(command -v "${MPIFC:-mpifort}")
launcher=$(command -v "${MPIEXEC:-mpiexec}")
fc=$(cd "$(dirname "$fc")" && pwd)/$(basename "$fc")
launcher=$(cd "$(dirname "$launcher")" && pwd)/$(basename "$launcher")
for path in "$mpi_header" "$PLUMED_KERNEL" "$wrapper"; do
  if [[ ! -f "$path" ]]; then
    echo "Missing input $path" >&2
    exit 2
  fi
done

build=$(mktemp -d "${TMPDIR:-/tmp}/plumed-mpiw-fortran.XXXXXXXX")
trap 'rm -rf -- "$build"' EXIT
cd "$build"

export MPICC=/usr/bin/false MPICXX=/usr/bin/false
export PLUMED_MPI_WRAPPER="$build/nonexistent-provider" PLUMED_MPI_WRAPPER_FORCE=0
export PLUMED_NUM_THREADS=1 PLUMED_ASYNC_SHARE=yes

src="$root/fortran/mpiw"
strict=(-std=f2003 -O2 -Wall -Wextra -Werror)
set -x
python3 "$src/generate_openmpi.py" "$mpi_header" openmpi_provider.f90
"$fc" "${strict[@]}" -c openmpi_provider.f90 "$src/plumed_mpiw_legacy.f90" "$src/tests/system.f90"
"$fc" "${strict[@]}" -c "$root/fortran/plumed.f90"
"$fc" "${strict[@]}" "$src/tests/legacy.f90" "$src/tests/legacy_arrays.f90" \
  system.o plumed.o plumed_mpiw_legacy.o openmpi_provider.o "$wrapper" -ldl -o legacy
"$fc" -std=f2018 -O2 -c "$root/fortran/plumed_f08.f90"
"$fc" -std=f2018 -O2 "$src/tests/object.f90" system.o plumed_f08.o openmpi_provider.o "$wrapper" -ldl -o object
"$fc" "${strict[@]}" "$src/tests/transport.f90" system.o openmpi_provider.o -ldl -o transport
set +x

for ranks in 1 4; do
  for case in legacy legacy_pointer global global_pointer typed global_typed object transport; do
    case $case in
      legacy) args=(./legacy) ;;
      legacy_pointer) args=(./legacy ptr) ;;
      global) args=(./legacy global) ;;
      global_pointer) args=(./legacy globalptr) ;;
      typed) args=(./legacy typed) ;;
      global_typed) args=(./legacy globaltyped) ;;
      *) args=(./"$case") ;;
    esac
    if ! "$launcher" "$@" -n "$ranks" "${args[@]}" > "$case-$ranks.log" 2>&1; then
      cat "$case-$ranks.log" >&2
      exit 1
    fi
    echo "$case passed on $ranks rank(s)"
  done
done
