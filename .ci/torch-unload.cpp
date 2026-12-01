#define __PLUMED_WRAPPER_LINK_RUNTIME 1
#define __PLUMED_WRAPPER_IMPLEMENTATION 1
#define __PLUMED_HAS_DLOPEN 1
#include "plumed/wrapper/Plumed.h"
#include <dlfcn.h>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

bool resident(const char* path) {
  void* handle=dlopen(path,RTLD_NOW|RTLD_NOLOAD);
  if(!handle) {
    return false;
  }
  dlclose(handle);
  return true;
}

int main(int argc,char** argv) try {
  if(argc!=5) {
    throw std::runtime_error("Expected kernel, extension, module and mode");
  }
  const char* kernel=argv[1];
  const char* extension=argv[2];
  const std::string module=argv[3], mode=argv[4];
  {
    auto baseline=PLMD::Plumed::dlopen(kernel);
    if(!baseline.valid()) {
      throw std::runtime_error("Cannot open the baseline kernel");
    }
  }
  if(resident(kernel)) {
    throw std::runtime_error("Baseline retained the kernel before any extension was loaded");
  }
  for(int iteration=1;iteration<=2;++iteration) {
    {
      auto plumed=PLMD::Plumed::dlopen(kernel);
      if(!plumed.valid()) {
        throw std::runtime_error("Cannot reopen kernel");
      }
      const int natoms=module=="pytorch" ? 22 : module=="isdb-pytorch" ? 234 : 9;
      const double kbt=2.5;
      plumed.cmd("setNatoms",&natoms);
      plumed.cmd("setKbT",&kbt);
      plumed.cmd("init");
      const auto load="LOAD MODULE="+module;
      plumed.cmd("readInputLine",load.c_str());
      if(!resident(extension)) {
        throw std::runtime_error("Extension never loaded");
      }
      if(mode=="action") {
        plumed.cmd("read","plumed.dat");
      }
    }
    std::cout << "RESIDENCY module=" << module << " mode=" << mode
              << " torch_preloaded=" << (std::getenv("LD_PRELOAD")!=nullptr)
              << " iteration=" << iteration << " kernel=" << resident(kernel)
              << " extension=" << resident(extension)
              << " libtorch_cpu=" << resident("libtorch_cpu.so")
              << " metatomic_torch=" << resident("libmetatomic_torch.so") << std::endl;
  }
  return 0;
} catch(const std::exception& e) {
  std::cerr << e.what() << std::endl;
  return 1;
}
