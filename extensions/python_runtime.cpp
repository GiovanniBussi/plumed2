/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
Copyright (c) 2019 of Toni Giorgino

The pycv module is free software: you can redistribute it and/or modify
it under the terms of the GNU Lesser General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

The pycv module is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public License
along with plumed.  If not, see <http://www.gnu.org/licenses/>.
+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++ */

// macOS only. Supply libpython for embedded Python and expose its API to
// the two pycv libraries linked with -undefined dynamic_lookup.

#include <Python.h>
#include <dlfcn.h>

namespace {
class PythonLibrary {
  void* handle=nullptr;
public:
  PythonLibrary() {
    Dl_info info{};
    if(dladdr(reinterpret_cast<const void*>(&Py_Initialize),&info) && info.dli_fname) {
      handle=dlopen(info.dli_fname,RTLD_NOW|RTLD_GLOBAL);
    }
  }
  ~PythonLibrary() {
    if(handle) {
      dlclose(handle);
    }
  }
};
PythonLibrary python;
}
