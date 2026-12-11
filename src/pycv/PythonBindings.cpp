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

#include "PythonBindings.h"
#include "PythonCVInterface.h"
#include "PythonFunction.h"
#include "tools/NeighborList.h"

#include <utility>

namespace PLMD {
namespace pycv {

namespace py=pybind11;
namespace {
using Op=PythonOperation;

unsigned index(const py::tuple& args,std::size_t count,const char* message) {
  const int value=args[0].cast<int>();
  if(value<0 || static_cast<std::size_t>(value)>=count) {
    throw py::index_error(message);
  }
  return value;
}

template<class T>
auto array(PythonArrayType type,Py_ssize_t rows,Py_ssize_t columns=-1) {
  auto storage=allocatePythonArray(type,rows,columns);
  auto object=py::reinterpret_steal<py::object>(storage.object);
  return std::pair(std::move(object),static_cast<T*>(storage.values));
}

py::object matrix(const Tensor& tensor) {
  auto [object,values]=array<double>(PythonArrayType::real,3,3);
  for(unsigned i=0; i<3; ++i) {
    for(unsigned j=0; j<3; ++j) {
      values[3*i+j]=tensor(i,j);
    }
  }
  return object;
}

py::object invoke(PythonCVInterface& action,Op operation,const py::tuple& args) {
  const auto atoms=action.getPositions().size();
  switch(operation) {
  case Op::getData:
    return action.dataContainer;
  case Op::setData:
    action.dataContainer=args[0].cast<py::dict>();
    return py::none();
  case Op::position: {
    const auto atom=index(args,atoms,"atom index out of range");
    auto [object,values]=array<double>(PythonArrayType::real,3);
    const auto& position=action.getPosition(atom);
    for(unsigned i=0; i<3; ++i) {
      values[i]=position[i];
    }
    return object;
  }
  case Op::natoms:
    return py::cast(atoms);
  case Op::makeWhole:
    action.makeWhole();
    return py::none();
  case Op::positions: {
    auto [object,values]=array<double>(PythonArrayType::real,atoms,3);
    for(std::size_t i=0; i<atoms; ++i) {
      for(unsigned j=0; j<3; ++j) {
        values[3*i+j]=action.getPosition(i)[j];
      }
    }
    return object;
  }
  case Op::indexes: {
    auto [object,values]=array<unsigned>(PythonArrayType::index,atoms);
    for(std::size_t i=0; i<atoms; ++i) {
      values[i]=action.getAbsoluteIndexes()[i].index();
    }
    return object;
  }
  case Op::charge:
    return py::cast(action.getCharge(index(args,atoms,"atom index out of range")));
  case Op::mass:
    return py::cast(action.getMass(index(args,atoms,"atom index out of range")));
  case Op::masses:
  case Op::charges: {
    auto [object,values]=array<double>(PythonArrayType::real,atoms);
    for(std::size_t i=0; i<atoms; ++i) {
      values[i]=operation==Op::masses ? action.getMass(i) : action.getCharge(i);
    }
    return object;
  }
  case Op::applyPbc: {
    auto deltas=py::reinterpret_borrow<py::object>(args[0]);
    auto elements=args[1].cast<std::size_t>();
    if(elements) {
      action.getPbc().apply(VectorView(mutablePythonArrayData(deltas.ptr()),elements));
    }
    return deltas;
  }
  case Op::box:
    return matrix(action.getPbc().getBox());
  case Op::inverseBox:
    return matrix(action.getPbc().getInvBox());
  case Op::checkNeighbors:
    action.getNL();
    return py::none();
  case Op::neighborCount:
    return py::cast(action.getNL().size());
  case Op::pairs: {
    const auto& neighbors=action.getNL();
    const auto count=neighbors.size();
    auto [object,values]=array<unsigned long>(PythonArrayType::pairIndex,count,2);
    for(std::size_t i=0; i<count; ++i) {
      const auto pair=neighbors.getClosePair(i);
      values[2*i]=pair.first;
      values[2*i+1]=pair.second;
    }
    return object;
  }
  default:
    throw std::logic_error("Invalid Python CV operation");
  }
}

py::object invoke(PythonFunction& action,Op operation,const py::tuple& args) {
  const auto count=action.getNumberOfArguments();
  switch(operation) {
  case Op::argument:
    return py::cast(action.getArgument(index(args,count,"argument index out of range")));
  case Op::arguments: {
    auto [object,values]=array<double>(PythonArrayType::real,count);
    for(unsigned i=0; i<count; ++i) {
      values[i]=action.getArgument(i);
    }
    return object;
  }
  case Op::argumentCount:
    return py::cast(count);
  case Op::difference:
    return py::cast(action.difference(index(args,count,"argument index out of range"),
                                      args[1].cast<double>(),args[2].cast<double>()));
  case Op::bringBack:
    return py::cast(action.bringBackInPbc(index(args,count,"argument index out of range"),
                                          args[1].cast<double>()));
  default:
    throw std::logic_error("Invalid Python function operation");
  }
}

template<class Action>
py::object invokeAction(Action& action,Op operation,const py::tuple& args) {
  switch(operation) {
  case Op::step:
    return py::cast(action.getStep());
  case Op::time:
    return py::cast(action.getTime());
  case Op::timestep:
    return py::cast(action.getTimeStep());
  case Op::restart:
    return py::cast(action.getRestart());
  case Op::exchange:
    return py::cast(action.getExchangeStep());
  case Op::calculationOnly:
    return py::cast(action.isCalculationOnly());
  case Op::label:
    return py::cast(action.getLabel());
  case Op::log:
  case Op::lognl:
    action.log<<args[0].cast<std::string>();
    if(operation==Op::lognl) {
      action.log<<"\n";
    }
    return py::none();
  default:
    return invoke(action,operation,args);
  }
}

template<class Action>
PyObject* dispatch(void* context,Op operation,PyObject* arguments) noexcept {
  try {
    auto args=py::reinterpret_borrow<py::tuple>(arguments);
    return invokeAction(*static_cast<Action*>(context),operation,args).release().ptr();
  } catch(py::error_already_set& error) {
    error.restore();
  } catch(const py::builtin_exception& error) {
    error.set_error();
  } catch(const std::exception& error) {
    PyErr_SetString(PyExc_RuntimeError,error.what());
  } catch(...) {
    PyErr_SetString(PyExc_RuntimeError,"Unknown error in PLUMED Python action");
  }
  return nullptr;
}
}

PythonBindingHandle bindPythonAction(PythonCVInterface* action) {
  return makePythonBinding(action,&dispatch<PythonCVInterface>,true);
}

PythonBindingHandle bindPythonAction(PythonFunction* action) {
  return makePythonBinding(action,&dispatch<PythonFunction>,false);
}

}
}
