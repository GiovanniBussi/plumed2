#!/usr/bin/env bash
set -euo pipefail

base="$RUNNER_TEMP/base"
addons="$RUNNER_TEMP/addons"
logs="$RUNNER_TEMP/traces"
fixture="$RUNNER_TEMP/fixture"
mkdir -p "$logs" "$fixture"
export PATH="$base/bin:$PATH"
export PYTHON_BIN
PYTHON_BIN=$(command -v python)
export PYTHONHOME
PYTHONHOME=$(python -c 'import sys; print(sys.base_prefix)')
python -m pip install 'pybind11>=3.0' numpy

cat > "$fixture/fixture.py" <<'PY'
import plumedCommunications

def init(_):
    return {"Value": plumedCommunications.defaults.COMPONENT}

def calculate(action):
    return action.argument(0), [1.0]
PY

# Use an environment switch in one binary so each comparison uses the same
# extension and the only behavior change is the lifetime pin at acquire().
python - <<'PY'
from pathlib import Path

path = Path("src/pycv/ActionWithPython.cpp")
code = path.read_text().replace("#include <cstring>\n", "#include <cstring>\n#include <cstdlib>\n")
needle = "    keepThisLibraryLoaded();"
assert code.count(needle) == 1
path.write_text(code.replace(needle, """    if(!std::getenv("PLUMED_TEST_NO_PYCV_PIN")) {
      keepThisLibraryLoaded();
    }"""))
PY
./configure --with-extension-base="$base" --enable-extension-modules=pycv --prefix="$addons"
make -j 4 install

if [[ $(uname) == Linux ]]; then
  library="$addons/lib/libplumed-ext-pycv.so"
  readelf -d "$library" | tee "$logs/pycv.dynamic"
  ldd "$library" | tee "$logs/pycv.ldd"
  python_path=$(awk '/libpython[^ ]*\.so/ && $2 == "=>" {print $3; exit}' "$logs/pycv.ldd")
else
  library="$addons/lib/libplumed-ext-pycv.dylib"
  helper="$addons/lib/libplumed-ext-pycv-python.dylib"
  otool -L "$library" | tee "$logs/pycv.otool"
  otool -l "$helper" > "$logs/pycv-helper.load-commands"
  otool -L "$helper" | tee "$logs/pycv-helper.otool"
  python_path=$(python .ci/resolve-unload-libpython.py "$helper")
fi
test -f "$python_path"
printf 'PYTHON_RUNTIME %s\n' "$python_path" | tee "$logs/pycv.runtime"
failed=0
for variant in pinned unpinned; do
  python .ci/unload-matrix.py --base "$base" --addons "$addons" --logs "$logs" \
    --probes "$RUNNER_TEMP" --fixture "$fixture" --module pycv --variant "$variant" \
    --host plain initialized python --python "$python_path" --runtime "$python_path" || failed=1
done
exit "$failed"
