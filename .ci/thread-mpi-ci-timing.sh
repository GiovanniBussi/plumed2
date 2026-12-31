#!/usr/bin/env bash
set -euo pipefail

root=${TIMING_DIR:?}
results="$root/results"
mkdir -p "$results"

build_pair() {
  local mode flags actual
  local -a config
  case "$1" in
    nodlopen) config=(--disable-dlopen) ;;
    clang-noopenmp)
      config=(--disable-openmp --enable-werror 'CXXFLAGS=-O2 -Wall -Wextra -Wno-unused-parameter')
      ;;
    *) echo "Unknown Linux configuration $1" >&2; return 2 ;;
  esac

  {
    printf 'source: '
    git rev-parse HEAD
    uname -sm
    cat /etc/os-release
    "$CXX" --version
    nproc
    taskset -pc "$$"
  } | tee "$results/runner.txt"

  ccache -s -M 500M
  for mode in spin yield; do
    mkdir "$root/$mode"
    git archive HEAD | tar -xf - -C "$root/$mode"
    flags=${CPPFLAGS:-}
    if [[ $mode == yield ]]; then
      flags="${flags:+$flags }-DTMPI_WAIT_FOR_NO_ONE=1 -DHAVE_SCHED_H"
    fi
    (
      cd "$root/$mode"
      ./configure CXX="ccache $CXX" CPPFLAGS="$flags" --disable-mpi --enable-thread-mpi \
        --disable-python --disable-doc --disable-dependency-tracking --enable-modules=all \
        --prefix="$root/prefix-$mode" "${config[@]}"
    ) > "$results/$mode-configure.log" 2>&1 || {
      tail -60 "$results/$mode-configure.log"
      return 1
    }
    (
      cd "$root/$mode"
      make -j 4
      make install
    ) > "$results/$mode-build.log" 2>&1 || {
      tail -60 "$results/$mode-build.log"
      return 1
    }
    actual=$(nm -u "$root/$mode/src/thread_mpi/barrier.o" | awk '$NF == "sched_yield" { found = 1 } END { print found + 0 }')
    if [[ $mode == yield ]]; then
      test "$actual" -eq 1
    else
      test "$actual" -eq 0
    fi
  done
}

run_suite() (
  local mode=$1
  local prefix="$root/prefix-$mode"
  local make_status=0 check_status=0
  cd "$root/$mode"
  export PATH="$prefix/bin:$PATH"
  export LD_LIBRARY_PATH="$prefix/lib:${LD_LIBRARY_PATH:-}"
  unset PLUMED_CLI_PROGRAM_NAME PLUMED_MPIRUN PLUMED_MPI_WRAPPER PLUMED_MPI_WRAPPER_FORCE
  plumed --no-mpi --has-thread-mpi
  if plumed --no-mpi --has-real-mpi; then
    echo "$mode build selected real MPI" >&2
    exit 1
  fi

  export TIMING_FIXTURES="$results/$mode-fixtures.tsv"
  printf 'fixture\tevent\tepoch_s\tstatus\n' > "$TIMING_FIXTURES"
  mv regtest/scripts/run regtest/scripts/run.uninstrumented
  trap 'mv -f regtest/scripts/run.uninstrumented regtest/scripts/run' EXIT
  cat > regtest/scripts/run <<'WRAPPER'
#!/usr/bin/env bash
group=${PWD%/*}
fixture="${group##*/}/${PWD##*/}"
printf '%s\tstart\t%s\t\n' "$fixture" "$EPOCHREALTIME" >> "$TIMING_FIXTURES"
"$0.uninstrumented" "$@"
status=$?
printf '%s\tfinish\t%s\t%d\n' "$fixture" "$EPOCHREALTIME" "$status" >> "$TIMING_FIXTURES"
exit "$status"
WRAPPER
  chmod +x regtest/scripts/run

  echo "Starting $mode at $(date '+%Y-%m-%dT%H:%M:%S%z')"
  /usr/bin/time -p -o "$results/$mode-time.txt" \
    make --no-print-directory -j 2 -C regtest testclean > "$results/$mode-regtests.log" 2>&1 || make_status=$?
  make -C regtest checkfail > "$results/$mode-check.txt" 2>&1 || check_status=$?
  cp regtest/summary.json "$results/$mode-summary.json"
  printf '%s %s\n' "$make_status" "$check_status" > "$results/$mode-status.txt"
  cat "$results/$mode-time.txt"
  tail -15 "$results/$mode-check.txt"
)

compare() {
  local mode
  for mode in "$@"; do
    run_suite "$mode"
  done

  python3 - "$results" <<'PY'
import csv
import json
from pathlib import Path
import sys

results = Path(sys.argv[1])
print("| Wait policy | Elapsed (s) | Passed | Failed | Inapplicable |")
print("| --- | ---: | ---: | ---: | ---: |")
durations = {}
statuses = {}
def test_times(path):
    starts = {}
    elapsed = {}
    with path.open(newline="") as stream:
        for record in csv.DictReader(stream, delimiter="\t"):
            fixture = record["fixture"]
            timestamp = float(record["epoch_s"])
            if record["event"] == "start":
                starts[fixture] = timestamp
            else:
                elapsed[fixture] = timestamp - starts.pop(fixture)
    if starts:
        raise SystemExit(f"Unfinished fixtures in {path.name}: {list(starts)}")
    return elapsed
for mode in ("spin", "yield"):
    wall = (results / f"{mode}-time.txt").read_text().splitlines()[0].split()[1]
    suite = json.loads((results / f"{mode}-summary.json").read_text())
    durations[mode] = test_times(results / f"{mode}-fixtures.tsv")
    statuses[mode] = {case["test"]: case["status"] for case in suite["tests"]}
    counts = suite["counts"]
    print(f"| {mode} | {wall} | {counts['ok']} | {counts['failure']} | {counts['not_applicable']} |")
    for test, status in statuses[mode].items():
        if status == "failure":
            print(f"{mode} failure: {test}", file=sys.stderr)
if durations["spin"].keys() != durations["yield"].keys():
    raise SystemExit("The suites visited different fixture sets")
for fixture in sorted(statuses["spin"].keys() | statuses["yield"].keys()):
    spin = statuses["spin"].get(fixture, "missing")
    yielded = statuses["yield"].get(fixture, "missing")
    if spin != yielded:
        print(f"Status change: {fixture}: {spin} -> {yielded}")
for direction in (-1, 1):
    changes = {name: direction * (seconds - durations["yield"][name]) for name, seconds in durations["spin"].items()}
    cases = sorted((name for name, change in changes.items() if change < 0), key=changes.get)
    print("\nLargest speedups:" if direction == -1 else "\nLargest slowdowns:")
    for name in cases[:8]:
        print(f"{durations['spin'][name]:.2f} -> {durations['yield'][name]:.2f} s  {name}")
if any((results / f"{mode}-status.txt").read_text().split() != ["0", "0"] for mode in ("spin", "yield")):
    raise SystemExit("A regression suite reported a failure. Both measurements were saved.")
PY
}

case "$1" in
  build) build_pair "$2" ;;
  compare) shift; compare "$@" ;;
  *) exit 2 ;;
esac
