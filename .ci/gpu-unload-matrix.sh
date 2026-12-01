#!/usr/bin/env bash
set -euo pipefail

toolchain=$1
shift
base="$RUNNER_TEMP/base"
addons="$RUNNER_TEMP/addons"
logs="$RUNNER_TEMP/traces"
export PATH="$base/bin:$PATH"
mkdir -p "$logs"
if [[ $toolchain == openacc ]]; then
  modules=(gpu_openacc)
  labels=(static)
  options=(ACCTARGET=gpu,host)
elif [[ $toolchain == hip ]]; then
  modules=(gpu_cuda_hip gpu_voronoi)
  labels=(shared)
  options=(--enable-hip HIP_ARCHITECTURES=gfx90a)
else
  modules=(gpu_cuda_hip gpu_voronoi)
  labels=(shared static)
  options=(NVCCFLAGS=-arch=sm_80)
fi

# Relink with the same objects and change only the direct linker option.
python3 - <<'PY'
from pathlib import Path

path = Path("extensions/build.py")
code = path.read_text()
needle = '    numeric_flags, imported_numeric = numeric_link_flags(objects)'
assert code.count(needle) == 1
path.write_text(code.replace(needle, '''    if os.environ.get("PLUMED_TEST_REMOVE_NODELETE"):
        toolchain_link = [flag for flag in toolchain_link if flag != "-Wl,-z,nodelete"]
''' + needle))
PY

failed=0
for linkage in "${labels[@]}"; do
  ./configure --with-extension-base="$base" --prefix="$addons" \
    --enable-extension-modules="$(IFS=:; echo "${modules[*]}")" \
    --with-cudart="$linkage" "${options[@]}"
  for pin in pinned unpinned; do
    unset PLUMED_TEST_REMOVE_NODELETE
    if [[ $pin == unpinned ]]; then export PLUMED_TEST_REMOVE_NODELETE=1; fi
    make -j 4 install
    for module in "${modules[@]}"; do
      library="$addons/lib/libplumed-ext-$module.so"
      variant="$toolchain-$linkage-$pin"
      readelf -d "$library" | tee "$logs/$module-$variant.dynamic"
      ldd "$library" | tee "$logs/$module-$variant.ldd"
      if [[ $pin == pinned ]]; then
        grep -q 'FLAGS_1.*NODELETE' "$logs/$module-$variant.dynamic"
      elif grep -q 'FLAGS_1.*NODELETE' "$logs/$module-$variant.dynamic"; then
        exit 1
      fi
      # Preserve the selected link's actual dependency identities and distinguish
      # a runtime copied into the extension from a preloaded shared counterpart.
      mapfile -t runtimes < <(
        awk '/lib(cudart|amdhip64|hsa-runtime64|amd_comgr|acc[^e]|nv[^i]|pg)[^ ]*\.so/ && $2 == "=>" && $3 ~ /^\// {print $3}' \
          "$logs/$module-$variant.ldd"
      )
      if [[ $toolchain == cuda && $linkage == static ]]; then
        if grep -q 'NEEDED.*libcudart' "$logs/$module-$variant.dynamic"; then exit 1; fi
        nm --defined-only "$library" | grep -E 'cudaRegisterFatBinary|cudaMalloc' > "$logs/$module-$variant.bundled"
        sed -n '1,12p' "$logs/$module-$variant.bundled"
        shared_runtime=$(find "$CUDA_ROOT" -name 'libcudart.so.*' -type f -print -quit)
        test -n "$shared_runtime"
        echo "Static CUDA: independent comparison uses shared counterpart $shared_runtime"
        runtimes=("$shared_runtime")
      elif [[ $toolchain == cuda || $toolchain == hip ]]; then
        test "${#runtimes[@]}" -gt 0
      else
        nm --defined-only "$library" | grep -E 'acc_(init|shutdown)|__pgi_' > "$logs/$module-$variant.bundled"
        sed -n '1,12p' "$logs/$module-$variant.bundled"
      fi
      python3 .ci/unload-matrix.py --base "$base" --addons "$addons" --logs "$logs" \
        --probes "$RUNNER_TEMP" --fixture "$PWD" --module "$module" --variant "$variant" \
        --runtime "${runtimes[@]}" || failed=1
    done
  done
done
exit "$failed"
