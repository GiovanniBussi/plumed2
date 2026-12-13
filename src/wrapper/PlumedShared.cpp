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
#define __PLUMED_WRAPPER_SHARED_DLOPEN 1
#define __PLUMED_WRAPPER_CXX 0
#define __PLUMED_WRAPPER_IMPLEMENTATION 1
#define __PLUMED_WRAPPER_FORTRAN 1
#include "Plumed.h"

#include <cstring>
#include <new>

namespace {
struct Kernel {
  void* handle=nullptr;
  plumed_symbol_table_type* table=nullptr;
  const char* error=nullptr;

  Kernel() {
    const int scope=plumed_load_global() ? RTLD_GLOBAL : RTLD_LOCAL;
    handle=dlopen(__PLUMED_SHARED_KERNEL_PATH,RTLD_NOW|scope);
    if(!handle) {
      saveError("Cannot load " __PLUMED_SHARED_KERNEL_PATH);
      return;
    }
    // Older kernels can still require explicit symbol table initialization.
    if(auto* init=dlsym(handle,"plumed_symbol_table_init")) {
      reinterpret_cast<void (*)()>(init)();
    }
    dlerror();
    auto* symbols=static_cast<plumed_symbol_table_type*>(dlsym(handle,"plumed_symbol_table"));
    if(!symbols) {
      saveError("Cannot find the PLUMED symbol table in " __PLUMED_SHARED_KERNEL_PATH);
    } else if(!symbols->functions.create || !symbols->functions.cmd || !symbols->functions.finalize) {
      error="Incomplete PLUMED symbol table in " __PLUMED_SHARED_KERNEL_PATH;
    } else {
      table=symbols;
    }
  }

  ~Kernel() {
    if(handle) {
      dlclose(handle);
    }
    delete[] savedError;
  }

private:
  char* savedError=nullptr;

  void saveError(const char* fallback) {
    error=fallback;
    if(const char* message=dlerror()) {
      const auto size=std::strlen(message)+1;
      // Link the C++ runtime before opening the kernel, even in a pure C host.
      savedError=new(std::nothrow) char[size];
      if(savedError) {
        std::memcpy(savedError,message,size);
        error=savedError;
      }
    }
  }
};

Kernel kernel;
}

plumed_symbol_table_type* plumed_symbol_table_reexport(void) {
  return kernel.table;
}

static const char* plumed_shared_load_error(void) {
  return kernel.error;
}
