# Fortran MPI provider for Open MPI 5

This example injects Open MPI into an MPI-independent PLUMED kernel using
command API 13 and provider ABI 3. The provider and its legacy helpers are
Fortran 2003. The application owns MPI initialization and finalization. Use an
Open MPI 5 `mpi.h` and `mpifort` from the same installation. The generator reads
the header as text to obtain Open MPI's predefined handles and constants and
to check the status layout. The generated Fortran calls the installed MPI
library through `bind(C)`, which lets the adapter forward choice buffers and
native requests with their original addresses and access the C MPI datatypes
PLUMED uses. The provider build uses Python, `mpifort`, and the existing Open
MPI libraries. It compiles no C or C++ source.

With Open MPI 5, the generated descriptor exposes the same 113 MPI functions
and 85 constants as the native C injection adapter. It uses Open MPI's native
representations for communicator, group, datatype, request, operation and
error-handler handles, plus `MPI_Fint` and `MPI_Status`. The MPIW provider
surface leaves MPI startup, finalization, custom operation creation, custom
error-handler creation and `MPI_Pcontrol` to the host. This example provides
explicit injection and the native C tooling also supports library loading and
other MPI implementations.

Generate the provider from the PLUMED source tree and compile it with the host's
Fortran compiler wrapper. Supply the actual `mpi.h` path for your installation.

```sh
python3 fortran/mpiw/generate_openmpi.py /path/to/mpi.h openmpi_provider.f90
mpifort -std=f2003 -c openmpi_provider.f90 fortran/mpiw/plumed_mpiw_legacy.f90
```

Link the resulting objects with the host and the existing PLUMED wrapper.
The provider resolves Open MPI's predefined objects in the process symbol
table. Build and link with the shared Open MPI library. Link with `-ldl` where
the platform requires it. An Open MPI header or library from a different
installation may have incompatible constants or representations.

## Legacy and object callers

For the legacy external interface, call `plumed_f_inject_mpi_provider(handle, status)`
after `plumed_f_create` or `plumed_f_ginject_mpi_provider(status)` after
`plumed_f_gcreate`. These are external subroutines with an integer output
argument. Status 1 means the command succeeded. Statuses -1, -2, and -3 indicate
an older kernel API, an invalid PLUMED object, and a provider initialization
failure, respectively. Continue with the existing `setMPIFComm` and PLUMED
initialization calls.

Module callers can use the same command spelling as C. Import
`plumed_f_mpi_implementation` from `plumed_openmpi_provider`, check that the
kernel supports API 13, and use the command overload for a provider pointer.
For example, after creating the global handle or the F08 object respectively:

```fortran
call plumed_f_gcmd('injectMPIImplementation'//c_null_char, plumed_f_mpi_implementation())
call pl%cmd('injectMPIImplementation', plumed_f_mpi_implementation())
```

`plumed_f_cmd` provides the equivalent overload for a procedural handle.
The F08 `cmd` accepts an optional `plumed_error`. To diagnose provider
construction errors before calling PLUMED, pass a character argument to
`plumed_f_mpi_implementation` and use `c_associated(provider%ptr)` on its result.
The [Fortran interface reference](../README.md) covers object lifetime and
retained arguments.

## Run the checks

Use the kernel and `libplumedWrapper.a` from the PLUMED build. Set `MPIFC` and
`MPIEXEC` to select the matching compiler and launcher if needed. Arguments after
the wrapper archive are passed to the launcher.

```sh
bash fortran/mpiw/check.sh /path/to/mpi.h /path/to/libplumedKernel.so \
  /path/to/libplumedWrapper.a
```

The checks compile and link the provider and all hosts with `mpifort`, disable
runtime provider discovery, and run on one and four ranks. The four-rank inputs
split the world into two communicators with different coordinates and verify
the resulting bias and forces. The legacy checks exercise both direct array
passing, explicit `c_loc` calls, and module overloads. The transport check uses
the provider's `MPI_Sendrecv` and `MPI_Get_count` callbacks.

## AmberTools 26 rc7 example

Apply `sander.patch` in place of the C injection patch in the [MD integration
test](../../.ci/md-integration/README.md#ambertools-sander). Generate and vendor
one Fortran source file containing both the typed `plumed_module` and the
optional Open MPI provider. Copy the PLUMED `Plumed.h` as directed by the
integration test.

```sh
python3 fortran/mpiw/generate_openmpi.py --with-procedural-interface \
  /path/to/mpi.h /path/to/amber/AmberTools/src/sander/Plumed_f90.F90
patch -d /path/to/amber -p1 < fortran/mpiw/sander.patch
```

The patch imports the typed `plumed_f_gcmd` overloads in `runmd.F90`. It passes
positions and forces with their `3 × N` shape via Fortran sequence association,
bounded mass and charge sections, and the scalar `ener%pot%tot`. The updated
wrapper header supplies the safe-pointer entry points used by the typed module.
The patch uses sander's existing global handle and force calls. Configure Amber with
`-DPLUMED_MPIW_OPENMPI=ON` to enable provider injection just after
`plumed_f_gcreate` in MPI builds. That option is off by default. Serial and
other MPI builds can use the typed interface with their existing PLUMED setup.
Amber's CMake configuration can use explicit MPI include and library paths
with `MPI_SKIP_COMPILER_WRAPPER=TRUE`.
