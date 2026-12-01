import os
import sys
import ctypes
import _ctypes
from pathlib import Path

root = Path(__file__).parent
base, addon = map(Path, sys.argv[1:3])
os.environ["PLUMED_AUTOLOAD"] = "0"
os.environ["PLUMED_PLUGIN_PATH"] = str(addon / "lib/plumed/plugins")
kernel = base / "lib/libplumedKernel.so"
extension = addon / "lib/libplumed-ext-pycv.so"
wrapper = ctypes.CDLL(str(root / "wrapper.so"))
wrapper.plumed_create_dlopen.argtypes = [ctypes.c_char_p]
wrapper.plumed_create_dlopen.restype = ctypes.c_void_p
wrapper.plumed_valid.argtypes = [ctypes.c_void_p]
wrapper.plumed_valid.restype = ctypes.c_int
wrapper.plumed_cmd.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_void_p]
wrapper.plumed_finalize.argtypes = [ctypes.c_void_p]

def resident(library):
    try:
        handle = _ctypes.dlopen(str(library), os.RTLD_NOW | os.RTLD_NOLOAD)
    except OSError:
        return False
    _ctypes.dlclose(handle)
    return True

def run(lines):
    print("Creating runtime PLUMED object", flush=True)
    handle = wrapper.plumed_create_dlopen(os.fsencode(kernel))
    assert wrapper.plumed_valid(handle)
    n = ctypes.c_int(2)
    wrapper.plumed_cmd(handle, b"setNatoms", ctypes.byref(n))
    wrapper.plumed_cmd(handle, b"init", None)
    for line in lines:
        print("Input:", line, flush=True)
        wrapper.plumed_cmd(handle, b"readInputLine", ctypes.c_char_p(line))
    print("Finalizing runtime PLUMED object", flush=True)
    wrapper.plumed_finalize(handle)

run([])
print("fresh baseline", "kernel resident:", resident(kernel), flush=True)
if sys.argv[3:] == ["load"]:
    run([b"LOAD MODULE=pycv"])
    print("after LOAD only", "kernel resident:", resident(kernel), "extension resident:", resident(extension), flush=True)
    raise SystemExit(0)
sys.path.insert(0, str(root))
run([b"LOAD MODULE=pycv", b"d: DISTANCE ATOMS=1,2",
     b"f: PYFUNCTION IMPORT=fixture INIT=init CALCULATE=calculate ARG=d"])
import plumedCommunications
method = plumedCommunications.PythonFunction.getStep
print("after closing pycv", "kernel resident:", resident(kernel),
      "extension resident:", resident(extension), flush=True)
try:
    method(object())
except TypeError:
    print("retained Python method remains callable", flush=True)
run([b"LOAD MODULE=pycv", b"d: DISTANCE ATOMS=1,2",
     b"f: PYFUNCTION IMPORT=fixture INIT=init CALCULATE=calculate ARG=d"])
print("kernel reopened and pycv action recreated", flush=True)
