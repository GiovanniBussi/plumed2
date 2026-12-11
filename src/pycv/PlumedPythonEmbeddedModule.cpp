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

#include <pybind11/embed.h>
#include <pybind11/numpy.h>
#include <memory>
#include <stdexcept>

namespace PLMD {
namespace pycv {

struct PythonActionDispatch {
  void* action;
  PythonDispatch invoke;
};

namespace py=pybind11;
namespace {
struct CV {};
struct Function {};
struct Pbc {};
struct Neighbors {};

template<class Tag>
struct Binding {
  std::shared_ptr<PythonActionDispatch> dispatch;

  template<class... Args>
  py::object call(PythonOperation operation, Args&&... args) const {
    if(!dispatch->action) {
      throw std::runtime_error("This PLUMED action has been destroyed");
    }
    auto arguments=py::make_tuple(std::forward<Args>(args)...);
    PyObject* result=dispatch->invoke(dispatch->action,operation,arguments.ptr());
    if(!result) {
      throw py::error_already_set();
    }
    return py::reinterpret_steal<py::object>(result);
  }
};

using Op=PythonOperation;

template<class Tag>
auto bindAction(py::module_& module,const char* name) {
  using Action=Binding<Tag>;
  py::class_<Action> result(module,name);
  result
  .def("getStep",[](const Action& action) {
    return action.call(Op::step);
  },"Returns the current step")
  .def("getTime",[](const Action& action) {
    return action.call(Op::time);
  },"Return the present time")
  .def("getTimeStep",[](const Action& action) {
    return action.call(Op::timestep);
  },"Return the timestep")
  .def("isRestart",[](const Action& action) {
    return action.call(Op::restart);
  },"Return true if we are doing a restart")
  .def("isExchangeStep",[](const Action& action) {
    return action.call(Op::exchange);
  },"Check if we are on an exchange step")
  .def("isCalculationOnly",[](const Action& action) {
    return action.call(Op::calculationOnly);
  },
  "Check if calculate is evaluating an auxiliary configuration without updating persistent state")
  .def_property_readonly("label",[](const Action& action) {
    return action.call(Op::label);
  },"Returns the label")
  .def("log",[](const Action& action,py::object s) {
    action.call(Op::log,py::str(s));
  },
  "Writes a string to the PLUMED output",py::arg("s"))
  .def("lognl",[](const Action& action,py::object s) {
    action.call(Op::lognl,py::str(s));
  },
  "Writes a string and a newline to the PLUMED output",py::arg("s"));
  return result;
}
}

void registerPythonBindings() {
  py::gil_scoped_acquire gil;
  auto modules=py::module_::import("sys").attr("modules");
  if(modules.contains("plumedCommunications")) {
    return;
  }
  static PyModuleDef definition{};
  auto m=py::module_::create_extension_module("plumedCommunications",nullptr,&definition);
  auto defaults=m.def_submodule("defaults","Submodule with the default definitions");
  defaults.attr("COMPONENT")=py::dict(py::arg("period")=py::none(),py::arg("derivative")=true);
  defaults.attr("COMPONENT_NODEV")=py::dict(py::arg("period")=py::none(),py::arg("derivative")=false);

  using CVAction=Binding<CV>;
  bindAction<CV>(m,"PythonCVInterface")
  .def_property("data",[](const CVAction& action) {
    return action.call(Op::getData);
  },
  [](const CVAction& action,py::dict data) {
    action.call(Op::setData,data);
  },
  "Dictionary that persists for the lifetime of the action")
  .def("getPosition",[](const CVAction& action,int i) {
    return action.call(Op::position,i);
  },py::arg("i"))
  .def_property_readonly("nat",[](const CVAction& action) {
    return action.call(Op::natoms);
  })
  .def("makeWhole",[](const CVAction& action) {
    action.call(Op::makeWhole);
  },
  "Make atoms whole, assuming they are in the proper order")
  .def("getPositions",[](const CVAction& action) {
    return action.call(Op::positions);
  })
  .def("getPbc",[](const CVAction& action) {
    // Check the action before returning another view of it.
    action.call(Op::natoms);
    return Binding<Pbc> {action.dispatch};
  })
  .def("getNeighbourList",[](const CVAction& action) {
    action.call(Op::checkNeighbors);
    return Binding<Neighbors> {action.dispatch};
  })
  .def("absoluteIndexes",[](const CVAction& action) {
    return action.call(Op::indexes);
  })
  .def("charge",[](const CVAction& action,int i) {
    return action.call(Op::charge,i);
  },py::arg("i"))
  .def("mass",[](const CVAction& action,int i) {
    return action.call(Op::mass,i);
  },py::arg("i"))
  .def("masses",[](const CVAction& action) {
    return action.call(Op::masses);
  })
  .def("charges",[](const CVAction& action) {
    return action.call(Op::charges);
  });

  using PbcView=Binding<Pbc>;
  py::class_<PbcView>(m,"Pbc")
  .def("apply",[](const PbcView& view,py::array_t<double,py::array::c_style|py::array::forcecast> deltas) {
    if(deltas.ndim()!=2 || deltas.shape(1)!=3) {
      throw py::value_error("apply needs an array of shape (n,3)");
    }
    return view.call(Op::applyPbc,deltas,deltas.shape(0));
  },"Apply PBC to a set of positions or distance vectors")
  .def("getBox",[](const PbcView& view) {
    return view.call(Op::box);
  })
  .def("getInvBox",[](const PbcView& view) {
    return view.call(Op::inverseBox);
  });

  using NeighborView=Binding<Neighbors>;
  const auto neighborCount=[](const NeighborView& view) {
    return view.call(Op::neighborCount);
  };
  py::class_<NeighborView>(m,"NeighborList")
  .def_property_readonly("size",neighborCount)
  .def("__len__",neighborCount)
  .def("getClosePairs",[](const NeighborView& view) {
    return view.call(Op::pairs);
  });

  using FunctionAction=Binding<Function>;
  bindAction<Function>(m,"PythonFunction")
  .def("argument",[](const FunctionAction& action,int i) {
    return action.call(Op::argument,i);
  },py::arg("i"))
  .def("arguments",[](const FunctionAction& action) {
    return action.call(Op::arguments);
  })
  .def_property_readonly("nargs",[](const FunctionAction& action) {
    return action.call(Op::argumentCount);
  })
  .def("difference",[](const FunctionAction& action,int i,double x,double y) {
    return action.call(Op::difference,i,x,y);
  },py::arg("i"),py::arg("x"),py::arg("y"))
  .def("bringBackInPbc",[](const FunctionAction& action,int i,double x) {
    return action.call(Op::bringBack,i,x);
  },py::arg("i"),py::arg("x"));
  modules["plumedCommunications"]=m;
}

void initializePythonInterpreter() {
  py::initialize_interpreter(false);
}

void finalizePythonInterpreter() {
  py::finalize_interpreter();
}

PythonArrayData readPythonArray(PyObject* object) {
  py::array_t<double,py::array::c_style|py::array::forcecast> array(py::reinterpret_borrow<py::object>(object));
  const auto dimensions=array.ndim();
  const auto rows=dimensions>0 ? array.shape(0) : 0;
  const auto columns=dimensions>1 ? array.shape(1) : 0;
  const auto* values=array.data();
  return {array.release().ptr(),values,dimensions,rows,columns};
}

template<typename T>
static PythonArrayStorage allocateArray(Py_ssize_t rows,Py_ssize_t columns) {
  auto array=columns<0 ? py::array_t<T>(rows) : py::array_t<T>({rows,columns});
  auto* values=array.mutable_data();
  return {array.release().ptr(),values};
}

PythonArrayStorage allocatePythonArray(PythonArrayType type,Py_ssize_t rows,Py_ssize_t columns) {
  switch(type) {
  case PythonArrayType::real:
    return allocateArray<double>(rows,columns);
  case PythonArrayType::index:
    return allocateArray<unsigned>(rows,columns);
  case PythonArrayType::pairIndex:
    return allocateArray<unsigned long>(rows,columns);
  }
  throw std::logic_error("Invalid Python array type");
}

double* mutablePythonArrayData(PyObject* object) {
  return py::reinterpret_borrow<py::array_t<double>>(object).mutable_data();
}

PythonBindingHandle makePythonBinding(void* action,PythonDispatch invoke,bool isCV) {
  auto dispatch=std::make_shared<PythonActionDispatch>(PythonActionDispatch {action,invoke});
  auto object=isCV ? py::cast(Binding<CV> {dispatch}) : py::cast(Binding<Function> {dispatch});
  return {object.release().ptr(),dispatch.get()};
}

void revokePythonBinding(PythonActionDispatch* dispatch) noexcept {
  if(dispatch) {
    dispatch->action=nullptr;
    dispatch->invoke=nullptr;
  }
}

}
}
