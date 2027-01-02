#!/usr/bin/env bash
set -euo pipefail
export PLUMED_CONDA_BUILD=1
python conda/plumed-chemfiles/private_io.py build
export CPPFLAGS="-I$SRC_DIR/_private_io_bundle/include ${CPPFLAGS:-}"
CHEMFILES_LIBS=$(python conda/plumed-chemfiles/private_io.py link-flags)
export CHEMFILES_LIBS
./configure --with-extension-base="$PREFIX" --enable-extension-modules=chemfiles --prefix="$PREFIX"
make
make install
python conda/plumed-chemfiles/private_io.py audit
