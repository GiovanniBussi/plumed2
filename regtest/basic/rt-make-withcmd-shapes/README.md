This exercises internal WithCmd shape deduction rather than the standalone wrapper.
`matrix.cpp` reuses rt-make-10/main.inc and compares its numerical output and
success/failure decisions with that wrapper fixture. Case 8 accepts a flat C
array in the kernel because the legacy pointer overload leaves its shape
unspecified. The comparison normalizes trailing spaces and exception prose.

`main.cpp` checks scalar types, constness, ranks, extents, element counts,
copy/temporary flags, old/new virtual overrides, all key types, explicit
TypesafePtr arguments, empty containers, strings and native/custom fixed types.
Real PlumedMain commands check positions, writable forces, shape rejection and
retention rejection. `rejected.make`, invoked by the normal regression hook,
requires compilation to reject nested dynamic containers (including nested bool
vectors), vector<bool>, and containers whose data() does not return a pointer.

Run after building and sourcing sourceme.sh:

    make -C regtest/basic/rt-make-withcmd-shapes test

The public internal customization is PLMD::CmdArray<T>, with value_type and a
true_type base. Like the wrapper's customization, it asserts that the object
consists of packed, contiguous value_type elements. C++ standard-layout and size
checks catch some mistakes; the specialization author remains responsible for
the actual layout contract. Constness is propagated by the helper. Native
VectorTyped/TensorTyped use their actual data() accessors.

Raw scalar pointers and flat C arrays keep unknown size when passed without
explicit metadata. Flat C arrays can back matrices and other layouts. A pointer
to fixed arrays has an unknown outer extent (SIZE_MAX), followed by fixed
extents. Zero terminates shape metadata. Empty containers and fixed arrays
produce a typed null pointer with no dimensions.
