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
#include "GzipFile.h"
#include "GzipBackend.h"
#include "DLLoader.h"
#include "Exception.h"
#include "Tools.h"
#include "core/ModuleLoader.h"
#include "core/PlumedMain.h"

namespace PLMD {
#ifdef __PLUMED_HAS_ZLIB
namespace zlib {
const gzip::Registration& registerGzipBackend();
}
#endif
namespace gzip {
namespace {

constexpr const char* name="zlib";
constexpr const char* installHint="Install plumed-ext-zlib or configure PLUMED with --enable-zlib. "
                                  "For static linking, configure with --with-module-placement=zlib=kernel.";

RegisterBase<Operations>& backendRegister() {
  static RegisterBase<Operations> registry;
  return registry;
}

// Initialize before any thread can load a module with the registration lock held.
[[maybe_unused]] const auto& initializedBackendRegister=backendRegister();

}

Registration::Registration(const Operations& operations):
  id(backendRegister().add(name,operations,this)) {}

Registration::~Registration() {
  backendRegister().remove(id);
}

struct File::Standalone {
  ModuleLoader::Lifetime lifetime;
  DLLoader loader;
};

File::File(const std::string& path,PlumedMain* plumed):
  standalone(plumed ? nullptr : std::make_unique<Standalone>()),
  operations(resolve(path,plumed)) {}

File::~File() = default;

const Operations& File::resolve(const std::string& path,PlumedMain* plumed) {
#ifdef __PLUMED_HAS_ZLIB
  // Refer to the built-in provider so static archive links retain its registration.
  zlib::registerGzipBackend();
#endif
  auto* client=plumed ? plumed : PlumedMain::actionInputClient();
  auto& loader=client ? client->dlloader : standalone->loader;
  auto& owner=standalone ? standalone->loader : loader;
  const auto& registry=backendRegister();
  const auto& handles=loader.getHandles();
  const bool onDemand=client ? client->isOnDemandLoadingEnabled() : ModuleLoader::onDemand();
  if(!registry.check(handles,name)) {
    try {
      if(!client) {
        ModuleLoader::autoload(loader);
      }
      if(!registry.check(handles,name) && onDemand) {
        ModuleLoader::load(name,loader);
        plumed_massert(registry.check(handles,name),
                       "module zlib did not register its gzip backend");
      }
    } catch(...) {
      plumed_merror("file "+path+": cannot load the zlib module: "+
                    Tools::concatenateExceptionMessages()+". "+installHint);
    }
  }
  if(!registry.check(handles,name)) {
    plumed_merror("file "+path+": gzip support requires the zlib module. "+
                  std::string(installHint)+" With PLUMED_AUTOLOAD=0, use LOAD MODULE=zlib or --load-module=zlib.");
  }

  const auto& selected=registry.get(handles,name);
  const auto* command=ModuleLoader::Context::loader();
  if(&owner!=&loader || (command && command!=&owner && !command->getHandles().empty())) {
    bool retained;
    {
      // Ignore the command's borrowed registrations while checking the owner.
      const ModuleLoader::Context ownContext(owner);
      const auto& ownedHandles=owner.getHandles();
      retained=registry.check(ownedHandles,name) && &registry.get(ownedHandles,name)==&selected;
    }
    if(!retained) {
      owner.load(registry.getFullPath(handles,name));
    }
  }
  return selected;
}

bool File::open(const std::string& path,const char* mode) {
  plumed_assert(!stream);
  std::string message;
  try {
    stream=operations.open(path,mode);
    return isOpen();
  } catch(...) {
    // Destroy the provider's exception before it can outlive the loader.
    message=Tools::concatenateExceptionMessages();
  }
  plumed_merror("file "+path+": cannot open gzip stream: "+message);
}

bool File::isOpen() const noexcept {
  return bool(stream);
}

bool File::close() noexcept {
  const bool ok=!stream || stream->close();
  stream.reset();
  return ok;
}

char* File::gets(char* buffer,int size) noexcept {
  return stream->gets(buffer,size);
}

int File::read(void* buffer,unsigned size) noexcept {
  return stream->read(buffer,size);
}

std::size_t File::write(const void* buffer,std::size_t size) noexcept {
  return stream->write(buffer,size);
}

void File::seekRelative(std::int64_t offset) noexcept {
  stream->seekRelative(offset);
}

void File::flush() noexcept {
  stream->flush();
}

bool File::hasError() const noexcept {
  return stream->hasError();
}

void File::clearError() noexcept {
  stream->clearError();
}

}
}
