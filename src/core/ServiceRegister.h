/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2027 The plumed team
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
#ifndef __PLUMED_core_ServiceRegister_h
#define __PLUMED_core_ServiceRegister_h
// PLUMED_HEADER_ONLY

#include "PlumedMain.h"
#include "RegisterBase.h"
#include <algorithm>

namespace PLMD {

/// A kernel-owned registry for the operations supplied by an optional module.
template<class Service>
class ServiceRegister {
public:
  using Factory=const Service& (*)();

private:
  RegisterBase<Factory> registry;

  static Factory findFactory(const RegisterBase<Factory>& registry,
                             const std::vector<void*>& images,const std::string& module) {
    for(auto image=images.rbegin(); image!=images.rend(); ++image) {
      if(const auto* factory=registry.findInImage(*image,module)) {
        return *factory;
      }
    }
    const auto* factory=registry.findInImage(nullptr,module);
    return factory ? *factory : nullptr;
  }

public:
  class Registration {
    ServiceRegister& owner;
    typename RegisterBase<Factory>::ID id;
  public:
    Registration(ServiceRegister& owner,const std::string& module,Factory factory):
      owner(owner), id(owner.registry.add(module,factory,this)) {}
    ~Registration() {
      owner.registry.remove(id);
    }
    Registration(const Registration&)=delete;
    Registration& operator=(const Registration&)=delete;
  };

  /// Select a factory visible to this client, loading its module on demand.
  Factory resolve(PlumedMain& plumed,const std::string& module) const {
    const auto& images=plumed.getLoadedLibraryHandles();
    if(const auto factory=findFactory(registry,images,module)) {
      return factory;
    }
    if(plumed.isOnDemandLoadingEnabled()) {
      const auto installed=ModuleLoader::installedModules();
      if(std::find(installed.begin(),installed.end(),module)!=installed.end()) {
        plumed.loadModule(module);
        const auto factory=findFactory(registry,images,module);
        plumed_assert(factory)<<"Module "<<module<<" did not register its service";
        return factory;
      }
    }
    return nullptr;
  }
};

}

#endif
