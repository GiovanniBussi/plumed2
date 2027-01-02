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
#include "Linalg.h"
#include "LinalgBackend.h"
#include "DLLoader.h"
#include "Exception.h"
#include "Tools.h"
#include "core/ModuleLoader.h"
#include "lapack/lapack.h"
#include <algorithm>

namespace PLMD {
namespace {

constexpr linalg::Backend internalBackend{
  {plumed_lapack_dsyevr, plumed_lapack_dgesdd, plumed_lapack_dgetrf, plumed_lapack_dgetri},
  {plumed_lapack_ssyevr, plumed_lapack_sgesdd, plumed_lapack_sgetrf, plumed_lapack_sgetri},
  // Bundled xSYEVR can access memory outside the output for a subset of eigenpairs.
  false,
  "internal"
};

const linalg::Backend& selectBackend(DLLoader& loader, bool onDemand) {
  const auto& registry=linalg::backendRegister();
  const auto& handles=loader.getHandles();
  const auto* moduleName=linalg::moduleName;
  bool registered=registry.check(handles,moduleName);
  if(!registered && onDemand) {
    const auto installed=ModuleLoader::installedModules();
    if(std::find(installed.begin(),installed.end(),moduleName)!=installed.end()) {
      ModuleLoader::load(moduleName,loader);
      registered=registry.check(handles,moduleName);
    }
  }
  if(!registered) {
    plumed_massert(!ModuleLoader::available(moduleName,loader),
                   "module linalg did not register a BLAS/LAPACK backend");
    return internalBackend;
  }

  const auto factory=registry.get(handles,moduleName);
  if(ModuleLoader::Context::loader()!=&loader && ModuleLoader::Context::hasImages()) {
    // A filename load in the parent command need not have an installed
    // manifest. Keep its image while the client can use the selected table.
    std::string path=registry.getFullPath(handles,moduleName);
    if(!path.empty()) {
      bool retained;
      {
        const ModuleLoader::Context ownContext(loader);
        retained=registry.check(handles,moduleName) && registry.get(handles,moduleName)==factory;
      }
      if(!retained) {
        loader.load(path);
      }
    }
  }
  return factory();
}

const linalg::Backend& checkedBackend(DLLoader& loader, bool onDemand) {
  std::string detail;
  try {
    return selectBackend(loader,onDemand);
  } catch(...) {
    // Destroy extension-owned exception data before releasing the module.
    detail=Tools::concatenateExceptionMessages();
  }
  plumed_merror("Cannot select the linalg backend: "+detail);
}

}

struct Linalg::Standalone {
  ModuleLoader::Lifetime lifetime;
  DLLoader loader;
};

Linalg::Linalg(Preference preference):
  backend(preference==Preference::internal ? &internalBackend : nullptr),
  clientLoader(nullptr),
  onDemand(false) {}

Linalg::Linalg(const std::string& moduleFile):
  owner(std::make_unique<Standalone>()),
  clientLoader(nullptr),
  onDemand(false) {
  const auto image=owner->loader.load(moduleFile);
  plumed_massert(!linalg::backendRegister().getKeysWithDLHandle(image).empty(),
                 "The library "+moduleFile+" did not register a BLAS/LAPACK backend");
  backend.store(&checkedBackend(owner->loader,false),std::memory_order_relaxed);
}

Linalg::Linalg(DLLoader& loader, bool autoload):
  clientLoader(&loader),
  onDemand(autoload) {}

Linalg::~Linalg()=default;

const linalg::Backend& Linalg::resolveBackend() const {
  std::lock_guard<std::mutex> lock(selectionMutex);
  if(const auto* selected=backend.load(std::memory_order_relaxed)) {
    return *selected;
  }
  const linalg::Backend* selected;
  if(clientLoader) {
    selected=&checkedBackend(*clientLoader,onDemand);
  } else {
    auto standaloneOwner=std::make_unique<Standalone>();
    ModuleLoader::autoload(standaloneOwner->loader);
    selected=&checkedBackend(standaloneOwner->loader,ModuleLoader::onDemand());
    owner=std::move(standaloneOwner);
  }
  backend.store(selected,std::memory_order_release);
  return *selected;
}

const Linalg& Linalg::standalone() {
  static const Linalg instance(Preference::internal);
  return instance;
}

}
