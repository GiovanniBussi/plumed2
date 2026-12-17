# Mular benchmarks for radial pair pruning

Run this on native x86-64 Linux. The suite compares stock 2.9, stock and patched 2.10, and stock and patched 2.11. The source revisions and fork heads are pinned in `revisions.tsv`. The embedded patches reproduce the pushed branches from the pinned release tips. The same bundle also compares stock and experimental early pruning for `RDF`, `TETRA_ANGULAR`, and `TETRA_RADIAL` in 2.10 and 2.11. No OpenMM, MPI, or GPU is required.

## Run

Prerequisites are a C++ compiler, `make`, Python 3.9 or later, `git`, `curl`, `tar`, and an ordinary PLUMED build environment. The runner defaults to four build jobs and one PLUMED thread. Set `CXX` if you want to override the compiler. Use a user-writable directory with several GB free for the builds and logs.

```bash
tar -xzf environment-similarity-mular.tar.gz
cd mular-envsim
bash run.sh /scratch/$USER/envsim-mular --smoke
bash run.sh /scratch/$USER/envsim-mular --jobs 4
```

The smoke test checks two envsim fixtures across all five kernels, and runs all follow-up cases once. The full run reuses those builds and times three repetitions on 1,024 BCC atoms at three Gaussian widths and 864 ice oxygens with four references. Use `--only envsim` or `--only related` to run a single group. If you already ran the earlier envsim-only bundle, use `--only related` with the same working directory to keep the envsim results. It alternates the order of the kernels, evaluates CV-only and restrained steps separately, and excludes eight warmup steps per run. It verifies CVs, bias energies, Cartesian forces, and virials against the 2.9 control. A ratio below `1` in the last column of `summary.tsv` means the patched 2.11 is faster than 2.9 on that workload.

If the earlier runner stopped after building 2.9 with `libplumedKernel.so: cannot open shared object file`, extract this revision and rerun with the same work directory. The runner now reads the build configuration directly and reuses the configured source and compiled objects.

Return `/scratch/$USER/envsim-mular/mular-results.tar.gz`, which contains the pinned revisions, host/compiler information, raw timings, numerical comparisons and median tables. An envsim-only run also leaves `envsim-results.tar.gz`. If the run fails, return the relevant `logs/*.log` or `runs/*/*/*/*/stderr.txt` and the command output.

## Offline source option

Provide one upstream source archive per stock revision in a directory, named `SHA.tar.gz`, with a single top-level source directory. Use the second column of `revisions.tsv` for the SHA names. For example `git archive --prefix=plumed/ SHA | gzip > SHA.tar.gz` from a checkout containing the commit.

```bash
bash run.sh /scratch/$USER/envsim-mular --offline /path/to/archives --jobs 4
```

For an already built matching matrix, `--prebuilt FILE` accepts five tab-separated `label<TAB>absolute-kernel-path` rows in this order: `v2.9-before`, `v2.10-before`, `v2.10-after`, `v2.11-before`, `v2.11-after`. The full ARM experiment uses this mode with the same fixtures, runner, compiler optimization level and numerical checks.

## Follow-up experiments

The follow-ups reuse the BCC coordinates. For the RDF, the discrete and Gaussian inputs compare the output grid and its printed derivatives. For `TETRA_ANGULAR` and `TETRA_RADIAL`, a dense BCC replay checks the global mean. These comparisons use values only because stock 2.11 rejects force requests on `NEIGHBORS`-based actions. A deliberately expanded BCC box tests whether the candidate changes which neighbors are available when fewer than four lie inside `CUTOFF`. The corresponding shortcuts are absent in 2.9, so this part compares before and after within each newer release. The related patches are screening experiments and are separate from the envsim branch patches. A finite timing alone does not establish equivalence. The RDF comparison accepts matching `nan` values at the singular zero-radius grid point and checks all other grid entries.

The `related/summary.tsv` table reports the timing ratio and maximum numerical difference. An infinite difference or nonzero exit status in `related/timings.csv` indicates that the candidate did not reproduce the stock calculation on that case.
