import os
import shutil
import subprocess
import sys
import textwrap

import pytest

# PLUMED runs within Python, which keeps plumedCommunications after the Plumed
# object has been finalized (and the pycv library released by PLUMED): using it,
# creating a new Plumed object and exiting must work. In a subprocess, so that a
# crash at exit is a failure of this test.

USER_MODULE = """
import plumedCommunications

kept = []
get_step = plumedCommunications.PythonFunction.getStep


def plumedInit(action):
    assert get_step(action) == 0
    kept.append(action)
    return {"Value": plumedCommunications.defaults.COMPONENT_NODEV}


def plumedCalculate(action):
    return 2.0
"""

SCRIPT = """
import ctypes
import os
import sys
from _ctypes import dlclose
from plumed import Plumed


def mapped(path):
    try:
        image = ctypes.CDLL(path, mode=os.RTLD_NOW | os.RTLD_NOLOAD)
    except OSError:
        return False
    dlclose(image._handle)
    return True


def run():
    plmd = Plumed()
    plmd.cmd("setNatoms", 1)
    plmd.cmd("setLogFile", "test.log")
    plmd.cmd("init")
    plmd.cmd("readInputLine", "LOAD MODULE=pycv")
    plmd.cmd("readInputLine", "x: CONSTANT VALUE=2")
    plmd.cmd("readInputLine", "f: PYFUNCTION ARG=x IMPORT=lifetime_user")
    if extension:
        assert mapped(extension)
        assert mapped(kernel)
    plmd.finalize()
    if check_unload:
        assert not mapped(extension), extension
        assert not mapped(kernel), kernel

    import lifetime_user

    for action in lifetime_user.kept:
        try:
            lifetime_user.get_step(action)
        except RuntimeError as error:
            assert "action has been destroyed" in str(error)
        else:
            raise AssertionError("A finalized action can still be called")


extension = sys.argv[1]
kernel = os.environ.get("PLUMED_KERNEL")
check_unload = False
if extension:
    baseline = Plumed()
    baseline.finalize()
    check_unload = not mapped(kernel)

run()
import plumedCommunications

kept = plumedCommunications
run()
print("kept:", kept.defaults.COMPONENT_NODEV["derivative"])
"""


# with autoload, and with the explicit LOAD MODULE only
@pytest.mark.parametrize("autoload", ["1", "0"])
def test_module_kept_after_finalize(tmp_path, autoload):
    (tmp_path / "lifetime_user.py").write_text(textwrap.dedent(USER_MODULE))
    (tmp_path / "lifetime_script.py").write_text(textwrap.dedent(SCRIPT))
    program = shutil.which("plumed")
    extension = ""
    if program and os.environ.get("PLUMED_KERNEL"):
        library = subprocess.run(
            [program, "--load-module=pycv", "modules", "--library", "pycv"],
            env=dict(os.environ, PLUMED_AUTOLOAD="0"),
            capture_output=True,
            text=True,
            timeout=30,
            check=False,
        )
        if library.returncode == 0 and os.path.isfile(library.stdout.strip()):
            extension = library.stdout.strip()
    result = subprocess.run(
        [sys.executable, "lifetime_script.py", extension],
        cwd=tmp_path,
        env=dict(os.environ, PLUMED_AUTOLOAD=autoload, PLUMED_LOAD_DLCLOSE="yes"),
        capture_output=True,
        text=True,
        timeout=120,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    assert "kept: False" in result.stdout
