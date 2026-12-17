# PLUMED environment-similarity benchmarks

These fixed-frame benchmarks accompany PLUMED PRs [#1841](https://github.com/plumed/plumed2/pull/1841) and [#1842](https://github.com/plumed/plumed2/pull/1842). They compare stock 2.9, stock and patched 2.10, and stock and patched 2.11 on macOS ARM64 and Linux x86-64. The results are for the revisions pinned in [revisions.tsv](revisions.tsv), which include the original changes submitted for review.

- [Benchmark summary](envsim-benchmarks.md) and [detailed report](performance/report.md)
- [ARM64 raw timings](performance/timings.csv) and [host and compiler details](performance/environment.txt)
- [x86-64 raw timings](performance/mular/timings.csv) and [host and compiler details](performance/mular/environment.txt)
- [Benchmark bundle with runner and fixtures](environment-similarity-mular.tar.gz)

On Linux, extract the bundle and run the smoke test in any writable build directory with several GB free. The first run builds five kernels. Omit `--smoke` for the full benchmark. See the [run instructions](run-instructions.md) for prerequisites, offline sources and prebuilt kernels.

```bash
tar -xzf environment-similarity-mular.tar.gz
cd mular-envsim
bash run.sh /path/to/benchmark-work --only envsim --smoke
```

The runner checks CV values, bias energies, Cartesian forces and virials against stock 2.9. The host metadata omits machine names and uses relative paths for the kernel file locations.
