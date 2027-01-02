/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2025,2026,2027 The plumed team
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
#include "ChemfilesBackend.h"
#include "Exception.h"
#include "Tools.h"
#include "TrajectoryParserBackend.h"
#include "core/PlumedMain.h"

namespace PLMD {
namespace {

constexpr const char* backendName="chemfiles";
constexpr const char* installHint="Install plumed-ext-chemfiles or configure PLUMED with --enable-libchemfiles. "
                                  "For static linking, configure with --with-module-placement=chemfiles=kernel.";

RegisterBase<ChemfilesOperations>& backendRegister() {
  static RegisterBase<ChemfilesOperations> registry;
  return registry;
}

// Initialize before loading modules can take the registration lock.
[[maybe_unused]] const auto& initializedBackendRegister=backendRegister();

template<class Function>
decltype(auto) invokeBackend(Function&& function) {
  std::string message;
  try {
    return function();
  } catch(...) {
    // Drop extension-owned exceptions while the image is still retained.
    message=Tools::concatenateExceptionMessages();
  }
  throw ExceptionError()<<(message.empty() ? "Unknown Chemfiles backend error" : message);
}

}

ChemfilesBackendRegistration::ChemfilesBackendRegistration(const ChemfilesOperations& operations):
  id(backendRegister().add(backendName,operations,this)) {}

ChemfilesBackendRegistration::~ChemfilesBackendRegistration() {
  backendRegister().remove(id);
}

ChemfilesBackend::ChemfilesBackend(const std::string& context):
  operations(resolve(context)) {}

ChemfilesOperations ChemfilesBackend::resolve(const std::string& context) {
  const auto& registry=backendRegister();
  auto* client=PlumedMain::actionInputClient();
  auto* scopedLoader=client ? &client->dlloader : ModuleLoader::Context::loader();
  auto& visibleLoader=scopedLoader ? *scopedLoader : loader;
  const auto& handles=visibleLoader.getHandles();
  if(!registry.check(handles,backendName)) {
    if(!scopedLoader) {
      ModuleLoader::autoload(loader);
    }
    const bool onDemand=client ? client->autoloadModules : ModuleLoader::onDemand();
    if(onDemand && !registry.check(handles,backendName)) {
      try {
        ModuleLoader::load(backendName,visibleLoader);
      } catch(const std::exception& error) {
        std::string detail=error.what();
        if(!detail.empty() && detail.back()!='.') {
          detail+='.';
        }
        plumed_merror(context+": cannot load the chemfiles module: "+detail+" "+installHint);
      }
      plumed_massert(registry.check(handles,backendName),
                     context+": module chemfiles did not register its reader backend");
    }
  }
  if(!registry.check(handles,backendName)) {
    plumed_merror(context+": Chemfiles support requires the chemfiles module. "+std::string(installHint)+
                  " With PLUMED_AUTOLOAD=0, use LOAD MODULE=chemfiles or --load-module=chemfiles.");
  }
  const auto& selected=registry.get(handles,backendName);
  if(scopedLoader || ModuleLoader::Context::hasImages()) {
    // A trajectory can outlast the command or action-construction scope.
    // Built-in registrations have no library path and need no extra handle.
    bool retained;
    {
      const ModuleLoader::Context ownContext(loader);
      const auto& owned=loader.getHandles();
      retained=registry.check(owned,backendName) && &registry.get(owned,backendName)==&selected;
    }
    if(!retained) {
      loader.load(registry.getFullPath(handles,backendName));
    }
  }
  return selected;
}

std::unique_ptr<fileParser> ChemfilesBackend::makeTrajectory(std::string_view format) const {
  return invokeBackend([&] { return operations.makeTrajectory(format); });
}

void ChemfilesBackend::readTpr(PDB& pdb,const std::string& file,double scale) const {
  invokeBackend([&] { operations.readTpr(pdb,file,scale); });
}

}
