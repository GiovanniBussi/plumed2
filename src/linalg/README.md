# OpenBLAS for PLUMED

The PLUMED kernel always contains bundled BLAS and LAPACK. Install the optional
`plumed-ext-linalg` package to let PLUMED use an LP64 OpenBLAS build. The module
connects four LAPACK routines in single and double precision. OpenBLAS supplies
BLAS to its own LAPACK implementation. PLUMED's native matrix products and
Cholesky factorization remain available in either configuration.

On-demand loading selects the backend when a client first uses LAPACK. That
selection lasts until the client is destroyed, even when actions are cleared or
a later `LOAD` directive loads a different provider. To choose the module explicitly, use `LOAD MODULE=linalg`
or `LOAD FILE=/path/to/libplumed-ext-linalg.so` before an action uses LAPACK.
`PLUMED_AUTOLOAD=1` loads the installed module eagerly. `PLUMED_AUTOLOAD=0`
uses the bundled backend unless the client explicitly loads an extension or the
provider is built into the kernel. A missing optional module uses the bundled
backend. A discovered module that fails to load or register reports an error.

`plumed config has libopenblas -q` reports a provider built into the kernel.
`plumed --load-module=linalg modules --module linalg --has-feature libopenblas -q`
checks the available provider. The module uses the standard module build identity
and registration checks.

Use `plumed.linalg` in actions and pass a `const Linalg&` to numerical helpers.
The context-free functions in `tools/Matrix.h` and the fixed-size tensor helpers
always use bundled LAPACK. An explicit `Linalg` object can follow the same
automatic policy as a client, select the internal provider, or take an extension
filename. Keep a client-supplied `Linalg&` within the lifetime of that client.

## Building

Autoconf probes for OpenBLAS and normally builds it as a separate module.
`OPENBLAS_LIBS` can point at a particular shared library. An explicit
`--enable-external-blas` or `--enable-external-lapack` requires a single
compatible provider for both. Either `--disable-external-blas` or
`--disable-external-lapack` disables the probe and leaves the bundled provider.
For statically linking PLUMED, the bundled routines require no external library.
An explicit `--with-module-placement=linalg=kernel` links OpenBLAS into the
kernel. CMake defaults to the bundled routines and supports
`-DPLUMED_ENABLE_OPENBLAS=ON` for the explicit built-in configuration.
Official wheels use the bundled provider.

The supported provider has 32-bit Fortran integers and the conventional
underscore-suffixed LAPACK symbols. At runtime the module checks the provider
configuration and resolves the entry points from one native image where
`dlopen` and `dladdr` are available. PLUMED's bundled symbols have C++ namespaces
to avoid shadowing native BLAS/LAPACK. An OpenBLAS library's own internal ELF
symbol binding still depends on how that library was linked and what the host
has already loaded.

## Threading

The module leaves OpenBLAS thread counts, affinity and callbacks under the
host's control. Calls from OpenMP or thread-MPI may overlap, and a multithreaded
provider can oversubscribe the machine. For a pthread OpenBLAS build, users
running PLUMED in parallel can set `OPENBLAS_NUM_THREADS=1` in the process
environment before startup. An OpenMP OpenBLAS build follows the OpenMP
runtime settings, which also affect other OpenMP code. Choose a provider built
to support concurrent calls, including `USE_LOCKING=1` for a sequential
OpenBLAS build used by multiple caller threads.

See the OpenBLAS [runtime variables](https://www.openmathlib.org/OpenBLAS/docs/runtime_variables/)
and [threading FAQ](https://www.openmathlib.org/OpenBLAS/docs/faq/).
