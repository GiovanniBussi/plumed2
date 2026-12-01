#define __PLUMED_WRAPPER_LINK_RUNTIME 1
#define __PLUMED_WRAPPER_IMPLEMENTATION 1
#define __PLUMED_HAS_DLOPEN 1
#include "plumed/wrapper/Plumed.h"
#include <dlfcn.h>
#include <cstdio>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

constexpr char torch[]="libtorch_cpu.so";
constexpr char metatomic[]="libmetatomic_torch.so";
using OpenDependency=void* (*)(const char*);
using CloseDependency=int (*)(void*);

#ifdef TEST_LINKED_KERNEL
extern "C" void* plumed_ci_open_dependency(const char*);
extern "C" int plumed_ci_close_dependency(void*);
#endif

bool resident(const char* path) {
  void* handle=dlopen(path,RTLD_NOW|RTLD_LOCAL|RTLD_NOLOAD);
  if(!handle) {
    return false;
  }
  dlclose(handle);
  return true;
}

using DynamicHandle=std::unique_ptr<void,CloseDependency>;

DynamicHandle checkedOpen(void* address,CloseDependency close,const char* name) {
  DynamicHandle handle(address,close);
  if(!handle) {
    const char* error=dlerror();
    throw std::runtime_error(std::string("Cannot open ")+name+(error ? std::string(": ")+error : ""));
  }
  return handle;
}

void checkedClose(DynamicHandle& handle) {
  auto close=handle.get_deleter();
  if(close(handle.release())!=0) {
    throw std::runtime_error("Closing a native handle failed");
  }
}

int main(int argc,char** argv) try {
  if(argc!=8) {
    throw std::runtime_error("Expected kernel, extension, module, mode, scope, dependencies and kernel mode");
  }
  const char* kernel=argv[1];
  const char* extension=argv[2];
  const std::string module=argv[3], mode=argv[4], scope=argv[5], selection=argv[6], kernelMode=argv[7];
#ifdef TEST_LINKED_KERNEL
  if(kernelMode!="linked" || !resident(kernel)) {
    throw std::runtime_error("The normally linked host must start with the kernel mapped");
  }
#else
  if(kernelMode=="linked" || resident(kernel)) {
    throw std::runtime_error("The runtime host must start without the kernel");
  }
#endif
  const auto openKernel=[&] {
    int flags=RTLD_NOW|(kernelMode=="global" ? RTLD_GLOBAL : RTLD_LOCAL);
    if(kernelMode=="linked") {
      flags|=RTLD_NOLOAD;
    }
    return checkedOpen(dlopen(kernel,flags),&dlclose,kernel);
  };
  const auto report=[&](int iteration,const char* stage) {
    std::cout << "RESIDENCY kernel_mode=" << kernelMode << " module=" << module << " mode=" << mode
              << " scope=" << scope << " dependencies=" << selection
              << " iteration=" << iteration << " stage=" << stage
              << " kernel=" << resident(kernel)
              << " extension=" << resident(extension)
              << " libtorch_cpu=" << resident(torch)
              << " metatomic_torch=" << resident(metatomic) << std::endl;
  };

  {
    auto kernelHandle=openKernel();
    {
      auto bare=PLMD::Plumed::dlsym(kernelHandle.get());
      if(!bare.valid()) {
        throw std::runtime_error("Cannot open baseline PLUMED");
      }
    }
    checkedClose(kernelHandle);
    report(0,"baseline");
  }
  for(int iteration=1;iteration<=2;++iteration) {
    auto kernelHandle=openKernel();
#ifdef TEST_LINKED_KERNEL
    OpenDependency openDependency=&plumed_ci_open_dependency;
    CloseDependency closeDependency=&plumed_ci_close_dependency;
#else
    auto openDependency=reinterpret_cast<OpenDependency>(dlsym(kernelHandle.get(),"plumed_ci_open_dependency"));
    auto closeDependency=reinterpret_cast<CloseDependency>(dlsym(kernelHandle.get(),"plumed_ci_close_dependency"));
#endif
    if(!openDependency || !closeDependency) {
      throw std::runtime_error("The kernel preload test hook is missing");
    }
    std::vector<DynamicHandle> dependencies;
    if(scope=="local" || scope=="global") {
      if(selection=="torch" || selection=="both") {
        dependencies.push_back(checkedOpen(openDependency(torch),closeDependency,torch));
      }
      if(selection=="metatomic" || selection=="both") {
        dependencies.push_back(checkedOpen(openDependency(metatomic),closeDependency,metatomic));
      }
    }
    report(iteration,"before_load");
    {
      auto plumed=PLMD::Plumed::dlsym(kernelHandle.get());
      if(!plumed.valid()) {
        throw std::runtime_error("Cannot create a PLUMED client");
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
    report(iteration,"after_extension_close");
    while(!dependencies.empty()) {
      checkedClose(dependencies.back());
      dependencies.pop_back();
    }
    report(iteration,"after_dependency_close");
    checkedClose(kernelHandle);
    report(iteration,"after_kernel_close");
  }
  return 0;
} catch(const std::exception& e) {
  std::cerr << e.what() << std::endl;
  return 1;
}
