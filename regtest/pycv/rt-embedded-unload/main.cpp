#include "plumed/wrapper/Plumed.h"
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <exception>
#include <fstream>
#include <future>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
void require(bool condition,const char* message) {
  if(!condition) {
    throw std::runtime_error(message);
  }
}

bool mapped(const char* path) {
  auto handle=dlopen(path,RTLD_NOW|RTLD_LOCAL|RTLD_NOLOAD);
  if(!handle) {
    return false;
  }
  dlclose(handle);
  return true;
}
}

int main() try {
  const char* kernel=std::getenv("PLUMED_KERNEL");
  require(kernel,"PLUMED_KERNEL is required");
  const char* extension=std::getenv("PLUMED_PYCV_TEST_LIBRARY");
  const bool separate=extension && *extension && std::string(extension)!=kernel;
  {
    auto p=PLMD::Plumed::dlopen(kernel);
    require(p.valid(),"Cannot load the baseline kernel");
    require(mapped(kernel),"Cannot see the live kernel");
  }
  const bool baselineUnloads=!mapped(kernel);

  for(unsigned cycle=0; cycle<2; ++cycle) {
    std::promise<void> finalized, checked;
    auto finalizedFuture=finalized.get_future();
    auto checkedFuture=checked.get_future();
    std::exception_ptr error;
    std::thread worker([&] {
      try {
        auto p=PLMD::Plumed::dlopen(kernel);
        require(p.valid(),"Cannot create PLUMED");
        const int natoms=0;
        p.cmd("setNatoms",&natoms);
        p.cmd("setLogFile","/dev/null");
        p.cmd("init");
        p.cmd("readInputLine","LOAD MODULE=pycv");
        p.cmd("readInputLine","x: CONSTANT VALUE=2");
        p.cmd("readInputLine","f: PYFUNCTION ARG=x IMPORT=unload_user INIT=initialize CALCULATE=calculate");
      } catch(...) {
        error=std::current_exception();
      }
      finalized.set_value();
      // The worker still owns its Python thread-exit data during the check.
      checkedFuture.wait();
    });
    finalizedFuture.wait();
    const bool retained=mapped(kernel);
    const bool retainedExtension=separate && mapped(extension);
    checked.set_value();
    worker.join();
    if(error) {
      std::rethrow_exception(error);
    }
#if defined(__linux__)
    require(!baselineUnloads || !retained,"Embedded pycv retained an otherwise unloadable kernel");
#else
    require(!separate || !baselineUnloads || !retained,"Embedded pycv retained an otherwise unloadable kernel");
#endif
    require(!retainedExtension,"Embedded pycv extension stayed loaded");
  }
  std::ofstream("output")<<"Embedded Python teardown passed\n";
} catch(const std::exception& error) {
  std::fprintf(stderr,"%s\n",error.what());
  return 1;
}
