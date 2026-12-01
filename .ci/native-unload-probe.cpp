#define __PLUMED_WRAPPER_LINK_RUNTIME 1
#define __PLUMED_WRAPPER_IMPLEMENTATION 1
#define __PLUMED_HAS_DLOPEN 1
#include "plumed/wrapper/Plumed.h"

#include <dlfcn.h>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using Close=int (*)(void*);
using Handle=std::unique_ptr<void,Close>;

#ifdef TEST_LINKED_KERNEL
extern "C" void* plumed_ci_open_dependency(const char*);
extern "C" int plumed_ci_close_dependency(void*);
#endif

Handle openChecked(void* address,Close close,const char* name) {
  Handle handle(address,close);
  if(!handle) {
    const char* error=dlerror();
    throw std::runtime_error(std::string("Cannot open ")+name+(error ? std::string(": ")+error : ""));
  }
  return handle;
}

void closeChecked(Handle& handle) {
  auto close=handle.get_deleter();
  if(close(handle.release())!=0) {
    throw std::runtime_error("Closing a native handle failed");
  }
}

template<typename Function>
Function findSymbol(void* handle,const char* name) {
  auto result=reinterpret_cast<Function>(dlsym(handle,name));
  if(!result) {
    throw std::runtime_error(std::string("Missing symbol ")+name);
  }
  return result;
}

bool resident(const char* path) {
  if(void* handle=dlopen(path,RTLD_NOW|RTLD_LOCAL|RTLD_NOLOAD)) {
    dlclose(handle);
    return true;
  }
  return false;
}

extern "C" int run_unload_probe(int argc,const char* const* argv) try {
  if(argc<9) {
    throw std::runtime_error("Expected kernel, extension, module, kernel mode, preload mode, exercise, host, Python path and optional runtimes");
  }
  const char* kernel=argv[1];
  const char* extension=argv[2];
  const std::string module=argv[3], kernelMode=argv[4], scope=argv[5], exercise=argv[6], host=argv[7];
  const char* python=argv[8];
  std::vector<const char*> runtimes(argv+9,argv+argc);
#ifdef TEST_LINKED_KERNEL
  if(kernelMode!="linked" || !resident(kernel)) {
    throw std::runtime_error("The linked host must start with the kernel");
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
    return openChecked(dlopen(kernel,flags),&dlclose,kernel);
  };

  Handle embedded(nullptr,&dlclose);
  using RunPython=int (*)(const char*);
  RunPython pythonRun=nullptr;
  if(host=="initialized") {
    embedded=openChecked(dlopen(python,RTLD_NOW|RTLD_GLOBAL),&dlclose,python);
    findSymbol<void (*)()>(embedded.get(),"Py_Initialize")();
    pythonRun=findSymbol<RunPython>(embedded.get(),"PyRun_SimpleString");
  } else if(host=="python") {
    pythonRun=findSymbol<RunPython>(RTLD_DEFAULT,"PyRun_SimpleString");
  }
  const auto runPython=[&](const char* code) {
    if(pythonRun && pythonRun(code)!=0) {
      throw std::runtime_error("Python binding check failed");
    }
  };
  runPython("import sys; sys.path.insert(0, '.')");

  const auto report=[&](int iteration,const char* stage) {
    std::cout << "RESIDENCY iteration=" << iteration << " stage=" << stage
              << " kernel=" << resident(kernel) << " extension=" << resident(extension);
    if(*python) {
      std::cout << " python=" << resident(python);
    }
    for(std::size_t i=0;i<runtimes.size();++i) {
      std::cout << " runtime" << i << "=" << resident(runtimes[i]);
    }
    std::cout << std::endl;
  };

  {
    auto kernelHandle=openKernel();
    {
      auto bare=PLMD::Plumed::dlsym(kernelHandle.get());
      if(!bare.valid()) {
        throw std::runtime_error("Cannot open baseline PLUMED");
      }
    }
    closeChecked(kernelHandle);
    report(0,"baseline");
  }
  for(int iteration=1;iteration<=2;++iteration) {
    auto kernelHandle=openKernel();
#ifdef TEST_LINKED_KERNEL
    auto openDependency=&plumed_ci_open_dependency;
    auto closeDependency=&plumed_ci_close_dependency;
#else
    auto openDependency=findSymbol<void* (*)(const char*)>(kernelHandle.get(),"plumed_ci_open_dependency");
    auto closeDependency=findSymbol<Close>(kernelHandle.get(),"plumed_ci_close_dependency");
#endif
    std::vector<Handle> dependencies;
    if(scope=="local" || scope=="global") {
      for(const char* dependency:runtimes) {
        dependencies.push_back(openChecked(openDependency(dependency),closeDependency,dependency));
      }
    }
    report(iteration,"before_load");
    {
      auto plumed=PLMD::Plumed::dlsym(kernelHandle.get());
      if(!plumed.valid()) {
        throw std::runtime_error("Cannot create PLUMED");
      }
      const int natoms=2;
      plumed.cmd("setNatoms",&natoms);
      plumed.cmd("init");
      const auto load="LOAD MODULE="+module;
      plumed.cmd("readInputLine",load.c_str());
      if(!resident(extension)) {
        throw std::runtime_error("Extension never loaded");
      }
      report(iteration,"loaded");
      if(exercise!="load") {
        plumed.cmd("readInputLine","d: DISTANCE ATOMS=1,2");
        plumed.cmd("readInputLine","f: PYFUNCTION IMPORT=fixture INIT=init CALCULATE=calculate ARG=d");
        report(iteration,"constructed");
        if(exercise=="survivor") {
          runPython("from plumedCommunications import PythonFunction\n"
                    "if '_saved_method' not in globals(): _saved_method = PythonFunction.getStep");
        }
      }
    }
    report(iteration,"after_extension_close");
    while(!dependencies.empty()) {
      closeChecked(dependencies.back());
      dependencies.pop_back();
    }
    report(iteration,"after_dependency_close");
    closeChecked(kernelHandle);
    report(iteration,"after_kernel_close");
    if(exercise=="survivor") {
      std::cout << "CALL_SURVIVOR iteration=" << iteration << std::endl;
      runPython("try:\n _saved_method(object())\nexcept TypeError:\n pass\n"
                "else:\n raise RuntimeError('Expected descriptor to reject object()')");
      std::cout << "SURVIVOR_OK iteration=" << iteration << std::endl;
    }
  }
  if(embedded) {
    std::cout << "FINALIZE_PYTHON" << std::endl;
    if(findSymbol<int (*)()>(embedded.get(),"Py_FinalizeEx")()!=0) {
      throw std::runtime_error("Embedded interpreter finalization failed");
    }
    closeChecked(embedded);
    report(2,"after_host_python_close");
  }
  std::cout << "PROBE_RETURN" << std::endl;
  return 0;
} catch(const std::exception& e) {
  std::cerr << e.what() << std::endl;
  return 1;
}

#ifndef TEST_PROBE_DSO
int main(int argc,char** argv) {
  return run_unload_probe(argc,argv);
}
#endif
