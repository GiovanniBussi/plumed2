# Related cutoff shortcuts

The ARM64 and Mular suites use the same fixed coordinates, PLUMED inputs and two experimental source patches. Each result below compares stock and experimental early cutoff handling within the same release. The related shortcuts have no directly comparable command in 2.9. In particular, 2.9's `TETRAHEDRAL` is a different cubic-harmonic order parameter. [2.9 tetrahedral source](https://github.com/plumed/plumed2/blob/98354af35db2fba417058103bfe585264364ae3f/src/crystallization/Tetrahedral.cpp)

## RDF

`RDF` already computes a radial weight before its histogram or KDE. Pruning the distance matrix at that same radius can preserve the contributing pairs. The 2.11 candidate also masks the radial weight by the distance matrix, so a missing matrix entry cannot look like a zero distance in the `step` function. It restricts the change to averaged RDF. The initial prototype changed the existing per-center `NO_AVERAGE` reference in 2.11. With an averaged-only guard, the existing `rt-rdf` comparison passes on both lines.

| Averaged RDF, ARM64 | 2.10 before | 2.10 pruned | 2.11 before | 2.11 pruned |
| --- | ---: | ---: | ---: | ---: |
| Discrete, ms/step | 33.15 | 12.48 | 8.26 | 1.74 |
| Gaussian, ms/step | 43.45 | 25.42 | 13.22 | 6.17 |

| Averaged RDF, Mular x86-64 | 2.10 before | 2.10 pruned | 2.11 before | 2.11 pruned |
| --- | ---: | ---: | ---: | ---: |
| Discrete, ms/step | 24.16 | 12.16 | 10.31 | 1.52 |
| Gaussian, ms/step | 31.74 | 22.33 | 16.37 | 6.70 |

On Mular the speedups were 2.0× and 1.4× for the discrete and Gaussian cases in 2.10, and 6.8× and 2.4× in 2.11. All four matched stock at the reported precision. [Mular related summary](mular/related-summary.tsv) · [Raw timings](mular/related-timings.csv)

The reported grid values and derivatives matched at every finite grid point. Both forms print `nan` at the singular zero-radius point. The benchmark uses distinct groups, `MAXR=1.15`, and `CLEAR=0` to exercise stock 2.11's supported path. The smaller sparse-grid smoke originally exposed a stock 2.11 sparsity error for unmasked weights. `CLEAR=1` with a discrete kernel also errors in stock 2.11. Those inputs were excluded from the timing comparisons. [RDF shortcut](https://github.com/plumed/plumed2/blob/16a67ebc90f9a3e28bdce512b766ec8f9b72cbbe/src/gridtools/RDF.cpp#L192)

## Tetrahedrality

Pruning speeds up value-only `TETRA_ANGULAR` and `TETRA_RADIAL` by 3.5–5.1× on the dense BCC fixture, with matching values. Both pruned variants stop with too few stored neighbors on the dilute fixture, where the stock versions still succeed. The shortcuts select the four closest available neighbors, and the current link-cell cutoff can retain pairs beyond its stated radius. Exact pruning therefore changes behavior on supported inputs. A 2.10 dense angular force trial also changed a numerical output. Stock 2.11 refuses force requests via `NEIGHBORS`; the shared benchmark uses the value path. [Angular shortcut](https://github.com/plumed/plumed2/blob/16a67ebc90f9a3e28bdce512b766ec8f9b72cbbe/src/symfunc/AngularTetra.cpp#L126) · [Radial shortcut](https://github.com/plumed/plumed2/blob/16a67ebc90f9a3e28bdce512b766ec8f9b72cbbe/src/symfunc/RadialTetra.cpp#L130)

Mular reproduced the dense-case values and gave 3.1–5.5× speedups. Every pruned dilute-case invocation ended with a nonzero exit status, while all stock invocations completed. The archive contains the exit statuses. The ARM64 logs identify the insufficient-neighbors error. [Mular related summary](mular/related-summary.tsv)

`BOPS`, `DOPS`, and `ROPS` are superficially similar Gaussian-kernel pipelines. Their radial Gaussians can contribute beyond the link-cell cutoff. Imposing a hard cutoff would change the CV, so they were screened out under the numerical-equivalence criterion. Local Steinhardt shortcuts already use contact weights. [BOPS](https://github.com/plumed/plumed2/blob/16a67ebc90f9a3e28bdce512b766ec8f9b72cbbe/src/crystdistrib/BopsShortcut.cpp#L180) · [DOPS](https://github.com/plumed/plumed2/blob/16a67ebc90f9a3e28bdce512b766ec8f9b72cbbe/src/crystdistrib/DopsShortcut.cpp#L141) · [ROPS](https://github.com/plumed/plumed2/blob/16a67ebc90f9a3e28bdce512b766ec8f9b72cbbe/src/crystdistrib/RopsShortcut.cpp#L159) · [Local Steinhardt](https://github.com/plumed/plumed2/blob/16a67ebc90f9a3e28bdce512b766ec8f9b72cbbe/src/symfunc/LocalSteinhardt.cpp#L628)

The averaged RDF change is the candidate for a separate patch. Both architectures reproduce the stock grids and show a speedup on each release. The dilute tetrahedrality cases rule out applying the same pruning unconditionally there. The experiments and their controls are in the [Mular bundle](../environment-similarity-mular.tar.gz). [ARM64 related summary](related-summary.tsv) · [ARM64 raw timings](related-timings.csv)
