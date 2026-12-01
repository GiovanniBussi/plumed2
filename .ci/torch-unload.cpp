#define __PLUMED_WRAPPER_LINK_RUNTIME 1
#define __PLUMED_WRAPPER_IMPLEMENTATION 1
#define __PLUMED_HAS_DLOPEN 1
#include "plumed/wrapper/Plumed.h"
#include <dlfcn.h>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

constexpr char torch[]="libtorch_cpu.so";
constexpr char metatomic[]="libmetatomic_torch.so";

bool resident(const char* path) {
  void* handle=dlopen(path,RTLD_NOW|RTLD_NOLOAD);
  if(!handle) {
    return false;
  }
  dlclose(handle);
  return true;
}

using DynamicHandle=std::unique_ptr<void,decltype(&dlclose)>;

DynamicHandle openDependency(const char* name,int flags) {
  DynamicHandle handle(dlopen(name,flags),&dlclose);
  if(!handle) {
    throw std::runtime_error(std::string("Cannot open ")+name+": "+dlerror());
  }
  return handle;
}

int main(int argc,char** argv) try {
  if(argc!=7) {
    throw std::runtime_error("Expected kernel, extension, module, mode, scope and dependency selection");
  }
  const char* kernel=argv[1];
  const char* extension=argv[2];
  const std::string module=argv[3], mode=argv[4], scope=argv[5], selection=argv[6];
  {
    auto baseline=PLMD::Plumed::dlopen(kernel);
    if(!baseline.valid()) {
      throw std::runtime_error("Cannot open the baseline kernel");
    }
  }
  if(resident(kernel)) {
    throw std::runtime_error("Baseline retained the kernel before any extension was loaded");
  }
  const auto report=[&](int iteration,const char* stage) {
    std::cout << "RESIDENCY module=" << module << " mode=" << mode
              << " scope=" << scope << " dependencies=" << selection
              << " iteration=" << iteration << " stage=" << stage
              << " kernel=" << resident(kernel)
              << " extension=" << resident(extension)
              << " libtorch_cpu=" << resident(torch)
              << " metatomic_torch=" << resident(metatomic) << std::endl;
  };
  report(0,"baseline");
  for(int iteration=1;iteration<=2;++iteration) {
    std::vector<DynamicHandle> dependencies;
    {
      auto plumed=PLMD::Plumed::dlopen(kernel);
      if(!plumed.valid()) {
        throw std::runtime_error("Cannot reopen kernel");
      }
      if(scope=="local" || scope=="global") {
        const int flags=RTLD_NOW|(scope=="local" ? RTLD_LOCAL : RTLD_GLOBAL);
        if(selection=="torch" || selection=="both") {
          dependencies.push_back(openDependency(torch,flags));
        }
        if(selection=="metatomic" || selection=="both") {
          dependencies.push_back(openDependency(metatomic,flags));
        }
      }
      report(iteration,"before_load");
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
    report(iteration,"after_plumed_close");
    while(!dependencies.empty()) {
      if(dlclose(dependencies.back().release())!=0) {
        throw std::runtime_error("Closing external dependency failed");
      }
      dependencies.pop_back();
    }
    report(iteration,"after_dependency_close");
  }
  return 0;
} catch(const std::exception& e) {
  std::cerr << e.what() << std::endl;
  return 1;
}
