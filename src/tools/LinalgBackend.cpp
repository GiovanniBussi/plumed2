/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2011-2026 The plumed team
   (see the PEOPLE file at the root of the distribution for a list of names)

   See http://www.plumed.org for more information.

   This file is part of plumed, version 2.

   plumed is free software: you can redistribute it and/or modify
   it under the terms of the GNU Lesser General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   plumed is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public License
   along with plumed.  If not, see <http://www.gnu.org/licenses/>.
+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++ */
#include "LinalgBackend.h"

namespace PLMD {
namespace linalg {
namespace {

RegisterBase<BackendRegistration::Factory>& registerInstance() {
  static RegisterBase<BackendRegistration::Factory> registry;
  return registry;
}

// Initialize before a module can register while holding the registration lock.
[[maybe_unused]] const auto& initializedBackendRegister=registerInstance();

}

const RegisterBase<BackendRegistration::Factory>& backendRegister() {
  return registerInstance();
}

BackendRegistration::BackendRegistration(Factory factory):
  id(registerInstance().add(moduleName,factory,this)) {}

BackendRegistration::~BackendRegistration() {
  registerInstance().remove(id);
}

}
}
