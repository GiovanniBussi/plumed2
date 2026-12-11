/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
Copyright (c) 2023 Daniele Rapetti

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
// PLUMED_FILE_COPYRIGHT
#ifndef __PLUMED_pycv_PythonBindings_h
#define __PLUMED_pycv_PythonBindings_h

#include <Python.h>

namespace PLMD {
namespace pycv {

enum class PythonOperation {
  step, time, timestep, restart, exchange, calculationOnly, label, log, lognl,
  getData, setData, position, natoms, makeWhole, positions, indexes, charge, mass,
  masses, charges, applyPbc, box, inverseBox, checkNeighbors, neighborCount, pairs,
  argument, arguments, argumentCount, difference, bringBack
};

// The bindings library owns Python's types and dispatch objects. PLUMED owns the
// action and revokes the dispatch before destroying it. All calls hold the GIL.
using PythonDispatch = PyObject* (*)(void*, PythonOperation, PyObject*) noexcept;

struct PythonActionDispatch;

struct PythonBindingHandle {
  PyObject* object;
  // Valid while object or one of its views is alive.
  PythonActionDispatch* dispatch;
};

enum class PythonArrayType { real, index, pairIndex };

struct PythonArrayData {
  PyObject* object=nullptr;
  const void* values=nullptr;
  Py_ssize_t dimensions=0, rows=0, columns=0;
};

struct PythonArrayStorage {
  PyObject* object=nullptr;
  void* values=nullptr;
};

// Keep pybind11's NumPy API capsule and its destructor in the bindings library.
PythonArrayData readPythonArray(PyObject*);
PythonArrayStorage allocatePythonArray(PythonArrayType,Py_ssize_t,Py_ssize_t=-1);
double* mutablePythonArrayData(PyObject*);

void registerPythonBindings();
void initializePythonInterpreter();
void finalizePythonInterpreter();
PythonBindingHandle makePythonBinding(void* action, PythonDispatch dispatch, bool isCV);
void revokePythonBinding(PythonActionDispatch* dispatch) noexcept;

}
}
#endif
