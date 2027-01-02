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
#ifndef __PLUMED_tools_LinalgBackend_h
#define __PLUMED_tools_LinalgBackend_h

#include "Linalg.h"
#include "core/RegisterBase.h"

namespace PLMD {
namespace linalg {

inline constexpr const char* moduleName="linalg";

/// Construct the backend after the module has loaded, so validation errors
/// propagate as ordinary kernel errors rather than escaping a dlopen initializer.
class BackendRegistration {
public:
  using Factory=const Backend& (*)();
  explicit BackendRegistration(Factory);
  ~BackendRegistration();
  BackendRegistration(const BackendRegistration&)=delete;
  BackendRegistration& operator=(const BackendRegistration&)=delete;
private:
  RegisterBase<Factory>::ID id;
};

const RegisterBase<BackendRegistration::Factory>& backendRegister();

}
}
#endif
