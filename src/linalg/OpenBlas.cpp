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
#include "tools/Exception.h"
#include "tools/LinalgBackend.h"
#include <cstring>

#if defined(__PLUMED_HAS_DLOPEN) && defined(__PLUMED_HAS_DLADDR)
#include <dlfcn.h>
#include <memory>
#endif

extern "C" char* openblas_get_config();

namespace PLMD {
namespace linalg {
namespace {

static_assert(sizeof(int)==4,"OpenBLAS requires a 32-bit Fortran integer ABI");

void checkIntegerWidth(const char* config) {
  plumed_massert(config && std::strstr(config,"OpenBLAS") && !std::strstr(config,"USE64BITINT"),
                 "The linalg module requires LP64 OpenBLAS (32-bit BLAS/LAPACK integers)");
}

#if defined(__PLUMED_HAS_DLOPEN) && defined(__PLUMED_HAS_DLADDR)
struct CloseImage {
  void operator()(void* image) const noexcept {
    dlclose(image);
  }
};
using Image=std::unique_ptr<void,CloseImage>;

constexpr int openFlags=RTLD_NOW|RTLD_LOCAL
#ifdef RTLD_NOLOAD
                        |RTLD_NOLOAD
#endif
                        ;

template<class T,class Function>
Function findRoutine(void* image,const void* base,const char* symbol,Function Lapack<T>::*) {
  auto* address=dlsym(image,symbol);
  Dl_info info;
  plumed_massert(address && dladdr(address,&info) && info.dli_fbase==base,
                 std::string("The selected OpenBLAS library does not export ")+symbol);
  return reinterpret_cast<Function>(address);
}

Backend makeBackend() {
  // Look up OpenBLAS through this image's dependencies, then resolve LAPACK
  // from that same native library rather than through the global namespace.
  Dl_info module;
  plumed_massert(dladdr(reinterpret_cast<const void*>(&makeBackend),&module),
                 "Cannot identify the linalg module image");
  Image origin(dlopen(module.dli_fname,openFlags));
  using Config=decltype(&openblas_get_config);
  // A statically linked PLUMED executable may not itself have a dlopen
  // handle. The linked OpenBLAS config symbol still identifies its provider.
  const auto config=origin ? reinterpret_cast<Config>(dlsym(origin.get(),"openblas_get_config")) : &openblas_get_config;
  Dl_info native;
  plumed_massert(config && dladdr(reinterpret_cast<const void*>(config),&native),
                 "Cannot identify the linked OpenBLAS library");
  Image provider(dlopen(native.dli_fname,openFlags));
  plumed_massert(provider,"Cannot acquire the linked OpenBLAS library");
  checkIntegerWidth(config());
  auto lookup=[&](auto field,const char* name) {
    return findRoutine(provider.get(),native.dli_fbase,name,field);
  };
  return {
    {
      lookup(&Lapack<double>::syevr,"dsyevr_"), lookup(&Lapack<double>::gesdd,"dgesdd_"),
      lookup(&Lapack<double>::getrf,"dgetrf_"), lookup(&Lapack<double>::getri,"dgetri_")
    },
    {
      lookup(&Lapack<float>::syevr,"ssyevr_"), lookup(&Lapack<float>::gesdd,"sgesdd_"),
      lookup(&Lapack<float>::getrf,"sgetrf_"), lookup(&Lapack<float>::getri,"sgetri_")
    },
    true,
    "openblas"
  };
}
#else
// The explicit built-in configuration on platforms without dlopen uses the
// native linker. Derive the declarations from the same table as the module.
extern "C" {
  std::remove_pointer_t<decltype(Lapack<double>::syevr)> dsyevr_;
  std::remove_pointer_t<decltype(Lapack<double>::gesdd)> dgesdd_;
  std::remove_pointer_t<decltype(Lapack<double>::getrf)> dgetrf_;
  std::remove_pointer_t<decltype(Lapack<double>::getri)> dgetri_;
  std::remove_pointer_t<decltype(Lapack<float>::syevr)> ssyevr_;
  std::remove_pointer_t<decltype(Lapack<float>::gesdd)> sgesdd_;
  std::remove_pointer_t<decltype(Lapack<float>::getrf)> sgetrf_;
  std::remove_pointer_t<decltype(Lapack<float>::getri)> sgetri_;
}

Backend makeBackend() {
  checkIntegerWidth(openblas_get_config());
  return {
    {dsyevr_,dgesdd_,dgetrf_,dgetri_},
    {ssyevr_,sgesdd_,sgetrf_,sgetri_},
    true,
    "openblas"
  };
}
#endif

const Backend& getBackend() {
  static const Backend backend=makeBackend();
  return backend;
}

BackendRegistration registration(getBackend);

}
}
}
