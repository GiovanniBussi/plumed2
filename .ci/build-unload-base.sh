#!/usr/bin/env bash
set -euo pipefail

cp .ci/kernel-preload-probe.cpp src/core/KernelPreloadProbe.cpp
flags=-O2
if [[ $(uname) == Linux ]]; then flags+=' -fno-gnu-unique'; fi
./configure CXXFLAGS="$flags" --disable-dependency-tracking --disable-doc --disable-python \
  --disable-libsearch --disable-mpi --disable-openmp --disable-static-archive \
  --enable-modules="none:+setup:+cltools:+colvar${BASE_EXTRA:-}" --prefix="$RUNNER_TEMP/base"
make -j 4 install
base="$RUNNER_TEMP/base"
if [[ $(uname) == Linux ]]; then
  ext=so
  ld=-ldl
  shared=(-shared -fPIC)
else
  ext=dylib
  ld=
  shared=(-dynamiclib -fPIC)
fi
kernel="$base/lib/libplumedKernel.$ext"
source=.ci/native-unload-probe.cpp
c++ -std=c++17 -I"$base/include" "$source" ${ld:+"$ld"} -o "$RUNNER_TEMP/probe-runtime"
c++ -std=c++17 -DTEST_LINKED_KERNEL -I"$base/include" "$source" \
  "$kernel" "-Wl,-rpath,$base/lib" ${ld:+"$ld"} -o "$RUNNER_TEMP/probe-linked"
if [[ ${BUILD_PYTHON_PROBES:-0} == 1 ]]; then
  c++ -std=c++17 -DTEST_PROBE_DSO -I"$base/include" "${shared[@]}" "$source" \
    ${ld:+"$ld"} -o "$RUNNER_TEMP/probe-runtime.$ext"
  c++ -std=c++17 -DTEST_PROBE_DSO -DTEST_LINKED_KERNEL -I"$base/include" "${shared[@]}" "$source" \
    "$kernel" "-Wl,-rpath,$base/lib" ${ld:+"$ld"} -o "$RUNNER_TEMP/probe-linked.$ext"
fi
if [[ $(uname) == Linux ]]; then
  if readelf -d "$RUNNER_TEMP/probe-runtime" | grep 'NEEDED.*libplumedKernel'; then exit 1; fi
  readelf -d "$RUNNER_TEMP/probe-linked" | grep 'NEEDED.*libplumedKernel'
else
  if otool -L "$RUNNER_TEMP/probe-runtime" | grep libplumedKernel; then exit 1; fi
  otool -L "$RUNNER_TEMP/probe-linked" | grep libplumedKernel
fi
