# ENVIRONMENTSIMILARITY release performance

The release patches keep existing `ENVIRONMENTSIMILARITY` inputs working. They generate `CONTACT_MATRIX` with a radial bound and skip the Gaussian sums for excluded pairs. The original distance-matrix expansion is used when the lower cutoff can admit near-coincident pairs or cannot safely be interpreted as a numeric literal. The shortcut retains the original radial gates, with a small search-radius margin for floating-point rounding.

## Pinned matrix

| Release | Stock | Patched |
| --- | --- | --- |
| 2.9 | `98354af35db2fba417058103bfe585264364ae3f` | |
| 2.10 | `12fae0566244b7b9075f9b82e7c8dcb4616a3570` | [`ed379a499`](https://github.com/GiovanniBussi/plumed2/commit/ed379a499820723fd9f349d2862954d1fb1cb8a4) |
| 2.11 | `16a67ebc90f9a3e28bdce512b766ec8f9b72cbbe` | [`18d1b851c`](https://github.com/GiovanniBussi/plumed2/commit/18d1b851ca29504950492de859c5da7d9f1be33a) |

## ARM64

The five-way comparison ran on native macOS ARM64, with Apple Clang 17, `-O2`, one thread, and the same three 24-step timing replicates after eight warmup steps. The table gives median milliseconds per step. The 1,024-atom BCC inputs mirror the tutorial's lattice and widths. The 864-oxygen ice fixture uses four references from the envsim regtests. The force column applies a harmonic restraint to the mean and measures PLUMED only. Values, bias energies, individual force components, and virials were checked against stock 2.9 for every replicate. [Raw timing samples](timings.csv) · [Numerical comparisons](numerical-comparisons.txt) · [Compiler and host](environment.txt)

| Workload | Mode | 2.9 | 2.10 before | 2.10 after | 2.11 before | 2.11 after | 2.11 after / 2.9 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| BCC, σ 0.01 nm | Value | 3.444 | 154.020 | 43.870 | 6.729 | 1.577 | 0.458 |
| BCC, σ 0.01 nm | Force | 6.703 | 183.797 | 53.454 | 28.285 | 6.292 | 0.939 |
| BCC, σ 0.06 nm | Value | 5.724 | 490.438 | 80.052 | 18.382 | 2.372 | 0.414 |
| BCC, σ 0.06 nm | Force | 10.956 | 688.073 | 129.569 | 124.440 | 13.279 | 1.212 |
| BCC, σ 0.12 nm | Value | 19.569 | 1,164.500 | 283.206 | 53.266 | 8.387 | 0.429 |
| BCC, σ 0.12 nm | Force | 28.269 | 1,153.820 | 244.600 | 179.649 | 27.271 | 0.965 |
| Ice, σ 0.05 nm | Value | 2.355 | 242.033 | 41.046 | 12.157 | 1.014 | 0.431 |
| Ice, σ 0.05 nm | Force | 3.393 | 314.911 | 55.390 | 53.846 | 3.644 | 1.074 |

2.10 improved 3.4–6.1×. Patched 2.11 improved 4.3–14.8× and was 2.2–2.4× faster than 2.9 for the four value-only workloads. With a restraint, it beat 2.9 on the narrow and wide BCC cases. It took 21% longer on BCC at σ = 0.06 nm and 7% longer on the ice fixture. Related source builds overlapped part of the batch, so small differences should be interpreted with the raw spread in mind. The two releases use different matrix frameworks. The 2.11 Apple Silicon build also uses the AArch64 Lepton JIT, which 2.10 cannot use. [2.11 ARM64 JIT change](https://github.com/plumed/plumed2/pull/1533)

The earlier audit used published Masterclass 22.12 sodium frames and established the original cross-release regression. [Masterclass 22.12](https://www.plumed-tutorials.org/lessons/22/012/data/INSTRUCTIONS.html)

### Quiet biased repeats and 2.11 follow-up checks

When the unrelated builds finished, a repeat with three 32-step timing replicates put the **pushed** 2.11 branch at 6.29, 10.03, and 26.41 ms/step on the three BCC inputs, versus 6.59, 10.65, and 26.97 ms on 2.9. A second quiet set reproduced the same direction. Ice remained about 3–7% slower in the paired repeats, with one smoke trial essentially tied. Thus the original mid-width BCC gap did not persist under quiet conditions. [Paired repeat and mask experiment](2.11-mask-experiment.log) · [Second repeat and weight-gate experiment](2.11-weight-gate-experiment.log)

Moving the radial gate into the 2.11 contact weight retained the numerical results and passed the full envsim suite and the cutoff test. It reduced ice from 3.64 to 3.57 ms/step in the second quiet series (2.9 was 3.51 ms). Its effect on the BCC workloads was small. The faster structural-mask variant failed the cutoff test because a stored zero-weight contact can still belong to the matrix's sparsity pattern. Neither alternative was pushed, keeping the Mular revisions pinned to the tested release branches.

## Native x86-64

Mular ran the same five revisions and fixed-frame fixtures on an Intel Core i5-13500 with GCC 12.2.0 and one PLUMED thread. The table gives median milliseconds per step from three 24-step timing replicates. The embedded envsim archive in `mular-results.tar.gz` is byte-identical to the separately supplied `envsim-results.tar.gz`. The 120 timing samples reproduce the supplied medians. [Mular host and compiler](mular/environment.txt) · [Revisions](mular/revisions.tsv) · [Raw timings](mular/timings.csv)

| Workload | Mode | 2.9 | 2.10 before | 2.10 after | 2.11 before | 2.11 after | 2.11 after / 2.9 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| BCC, σ 0.01 nm | Value | 4.702 | 42.990 | 17.023 | 10.684 | 2.167 | 0.461 |
| BCC, σ 0.01 nm | Force | 7.875 | 82.339 | 27.002 | 47.104 | 9.462 | 1.202 |
| BCC, σ 0.06 nm | Value | 7.456 | 226.409 | 45.703 | 27.669 | 3.170 | 0.425 |
| BCC, σ 0.06 nm | Force | 12.759 | 330.752 | 61.699 | 117.813 | 13.465 | 1.055 |
| BCC, σ 0.12 nm | Value | 17.798 | 440.437 | 108.861 | 54.561 | 7.155 | 0.402 |
| BCC, σ 0.12 nm | Force | 32.089 | 638.131 | 145.417 | 228.475 | 34.807 | 1.085 |
| Ice, σ 0.05 nm | Value | 2.912 | 104.174 | 25.327 | 15.015 | 1.151 | 0.395 |
| Ice, σ 0.05 nm | Force | 3.955 | 190.999 | 41.091 | 59.984 | 3.997 | 1.011 |

The patch improved 2.10 by 2.5–5.4× and 2.11 by 4.9–15.0× relative to their stock builds. Patched 2.11 was 2.2–2.5× faster than 2.9 on the four value-only workloads, consistent with ARM64. The biased calculations on Mular took 1–20% longer than 2.9. The narrow-width BCC gap was consistent across the three replicates (19–21%). For the 0.06 and 0.12 nm widths, the median gaps were 5.5% and 8.5%. Ice was close to parity at 1.1% slower. The paired ARM64 repeats put all three biased BCC cases slightly ahead of 2.9, with some remaining overhead for ice.

All 96 Mular comparisons against 2.9 passed. The largest absolute differences over all kernels and workloads were `1.44e-15` for CVs, `1.39e-15` for bias energies, `2.08e-17` for Cartesian force components, and `6.00e-14` for virial components. [Numerical comparisons](mular/numerical-comparisons.txt) · [Cross-architecture follow-ups](related-shortcuts.md)

## Correctness and scope

The 2.10 candidate passed the ten existing envsim cases and the new cutoff test. The 2.11 candidate passed those eleven plus the existing invalid-input test. The test reference covers both sides of the physical cutoff and demonstrates the near-coincident `LCUTOFF=0` behavior. Required bundled AStyle passed on both checked commits. Ruff 0.14.14 lint and format passed on 2.11. Focused `plumedcheck` reported no errors. Focused Cppcheck 2.21 reported the same warnings on the corresponding stock and patched sources.

The OpenMM report in #1440 compares runs with PLUMED and biasing enabled or disabled, and reports a throughput change from about 10 to 1 ns/day. This fixed-frame experiment isolates the release regression and does not measure OpenMM, GPU transfers, or OPES updates. [Issue #1440](https://github.com/plumed/plumed2/issues/1440)
