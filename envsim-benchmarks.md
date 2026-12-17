# ENVIRONMENTSIMILARITY benchmarks for PLUMED 2.10 and 2.11

| Host | Patched 2.10 vs. stock 2.10 | Patched 2.11 vs. stock 2.11 | Patched 2.11 vs. stock 2.9 |
| --- | ---: | ---: | --- |
| macOS ARM64 | 3.4–6.1× faster | 4.3–14.8× faster | Value-only 2.2–2.4× faster. In quiet biased repeats, BCC ran 2–6% faster and ice took 3–7% longer. |
| Mular x86-64 | 2.5–5.4× faster | 4.9–15.0× faster | Value-only 2.2–2.5× faster. Biased runs took 1–20% longer. |

Patched 2.10 still takes longer than stock 2.9 on every workload. The largest remaining 2.11 gap on Mular is biased BCC at σ = 0.01 nm, at 9.462 versus 7.875 ms/step.

## Method

Both hosts replayed the same fixed coordinates on one PLUMED thread. The four workloads used 1,024 BCC sodium atoms at three Gaussian widths and 864 ice oxygens with four reference environments. The sodium input comes from Masterclass 22.12. Each workload ran with CV evaluation only and with a harmonic bias on the mean. The main tables report median milliseconds per step across three 24-step timing replicates after eight warmup steps. These timings cover PLUMED CV and bias calculations on fixed frames. Issue #1440 reports end-to-end OpenMM throughput. [Masterclass 22.12](https://www.plumed-tutorials.org/lessons/22/012/data/INSTRUCTIONS.html) · [Issue #1440](https://github.com/plumed/plumed2/issues/1440)

| Release | Stock commit | Patched commit |
| --- | --- | --- |
| 2.9 | `98354af35db2fba417058103bfe585264364ae3f` | — |
| 2.10 | `12fae0566244b7b9075f9b82e7c8dcb4616a3570` | [`ed379a499820723fd9f349d2862954d1fb1cb8a4`](https://github.com/GiovanniBussi/plumed2/commit/ed379a499820723fd9f349d2862954d1fb1cb8a4) |
| 2.11 | `16a67ebc90f9a3e28bdce512b766ec8f9b72cbbe` | [`18d1b851ca29504950492de859c5da7d9f1be33a`](https://github.com/GiovanniBussi/plumed2/commit/18d1b851ca29504950492de859c5da7d9f1be33a) |

## macOS ARM64

Apple Clang 17, `-O2`. Unrelated source builds overlapped part of the main timing batch. The paired repeats below give a quieter comparison for the biased runs. [Host and compiler](performance/environment.txt) · [Raw timings](performance/timings.csv)

| Workload | Mode | Stock 2.9 | Stock 2.10 | Patched 2.10 | Stock 2.11 | Patched 2.11 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| BCC, σ 0.01 nm | Value | 3.444 | 154.020 | 43.870 | 6.729 | 1.577 |
| BCC, σ 0.01 nm | Biased | 6.703 | 183.797 | 53.454 | 28.285 | 6.292 |
| BCC, σ 0.06 nm | Value | 5.724 | 490.438 | 80.052 | 18.382 | 2.372 |
| BCC, σ 0.06 nm | Biased | 10.956 | 688.073 | 129.569 | 124.440 | 13.279 |
| BCC, σ 0.12 nm | Value | 19.569 | 1164.500 | 283.206 | 53.266 | 8.387 |
| BCC, σ 0.12 nm | Biased | 28.269 | 1153.820 | 244.600 | 179.649 | 27.271 |
| Ice, σ 0.05 nm | Value | 2.355 | 242.033 | 41.046 | 12.157 | 1.014 |
| Ice, σ 0.05 nm | Biased | 3.393 | 314.911 | 55.390 | 53.846 | 3.644 |

### Quiet ARM64 biased repeats

After the builds finished, three 32-step timing replicates gave the medians below in ms/step. A second quiet series reproduced the direction of all four comparisons. [First repeat](performance/2.11-mask-experiment.log) · [Second repeat](performance/2.11-weight-gate-experiment.log)

| Workload | Stock 2.9 | Patched 2.11 |
| --- | ---: | ---: |
| BCC, σ 0.01 nm | 6.59 | 6.29 |
| BCC, σ 0.06 nm | 10.65 | 10.03 |
| BCC, σ 0.12 nm | 26.97 | 26.41 |
| Ice, σ 0.05 nm | 3.40 | 3.64 |

## Mular x86-64

Intel Core i5-13500, GCC 12.2.0. [Host and compiler](performance/mular/environment.txt) · [Raw timings](performance/mular/timings.csv)

| Workload | Mode | Stock 2.9 | Stock 2.10 | Patched 2.10 | Stock 2.11 | Patched 2.11 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| BCC, σ 0.01 nm | Value | 4.702 | 42.990 | 17.023 | 10.684 | 2.167 |
| BCC, σ 0.01 nm | Biased | 7.875 | 82.339 | 27.002 | 47.104 | 9.462 |
| BCC, σ 0.06 nm | Value | 7.456 | 226.409 | 45.703 | 27.669 | 3.170 |
| BCC, σ 0.06 nm | Biased | 12.759 | 330.752 | 61.699 | 117.813 | 13.465 |
| BCC, σ 0.12 nm | Value | 17.798 | 440.437 | 108.861 | 54.561 | 7.155 |
| BCC, σ 0.12 nm | Biased | 32.089 | 638.131 | 145.417 | 228.475 | 34.807 |
| Ice, σ 0.05 nm | Value | 2.912 | 104.174 | 25.327 | 15.015 | 1.151 |
| Ice, σ 0.05 nm | Biased | 3.955 | 190.999 | 41.091 | 59.984 | 3.997 |

## Correctness and reproduction

The runner compared CV values, bias energy, Cartesian forces, and virials against stock 2.9. All 96 Mular comparisons passed. The ten existing `ENVIRONMENTSIMILARITY` regression tests and the new cutoff test passed on both patched releases. The 2.11 missing-reference diagnostic test also passed. [ARM64 comparisons](performance/numerical-comparisons.txt) · [Mular comparisons](performance/mular/numerical-comparisons.txt)

The benchmark bundle includes the pinned revisions, fixtures, and runner. The detailed performance report includes the follow-up optimization experiments. [Run instructions](run-instructions.md) · [Detailed report](performance/report.md) · [Other shortcut benchmarks](performance/related-shortcuts.md)
