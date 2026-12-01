#include <cstdlib>
#include <cstring>
#include <dlfcn.h>

// This file is compiled into the kernel only by the isolated CI experiment.
extern "C" void* plumed_ci_open_dependency(const char* name) {
  const char* scope=std::getenv("PLUMED_CI_DEPENDENCY_SCOPE");
  const int visibility=scope && std::strcmp(scope,"global")==0 ? RTLD_GLOBAL : RTLD_LOCAL;
  return dlopen(name,RTLD_NOW|visibility);
}

extern "C" int plumed_ci_close_dependency(void* handle) {
  return dlclose(handle);
}
