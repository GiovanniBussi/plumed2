#define _GNU_SOURCE
#define __PLUMED_WRAPPER_LINK_RUNTIME 1
#define __PLUMED_WRAPPER_IMPLEMENTATION 1
#define __PLUMED_HAS_DLOPEN 1
#include "plumed/wrapper/Plumed.h"
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

static int resident(const char* path) {
  void* handle=dlopen(path,RTLD_NOW|RTLD_NOLOAD);
  if(!handle) {
    return 0;
  }
  dlclose(handle);
  return 1;
}

int main(int argc, char** argv) {
  if(argc!=5) {
    return 1;
  }
  plumed p=plumed_create_dlopen(argv[1]);
  if(!plumed_valid(p)) {
    return 2;
  }
  plumed_finalize(p);
  printf("Baseline kernel resident after close: %d\n",resident(argv[1]));
  p=plumed_create_dlopen(argv[1]);
  if(!plumed_valid(p)) {
    return 3;
  }
  int n=0;
  plumed_cmd(p,"setNatoms",&n);
  plumed_cmd(p,"init",NULL);
  plumed_cmd(p,"readInputLine","LOAD MODULE=gpu_cuda_hip");
  if(!resident(argv[2]) || !resident(argv[3])) {
    return 4;
  }
  if(strcmp(argv[4],"runtime")==0) {
    void* runtime=dlopen(argv[3],RTLD_NOW|RTLD_NOLOAD|RTLD_NODELETE);
    if(!runtime) {
      return 5;
    }
    dlclose(runtime);
  }
  plumed_finalize(p);
  const int kernel=resident(argv[1]);
  const int extension=resident(argv[2]);
  const int runtime=resident(argv[3]);
  printf("After close (%s): kernel=%d extension=%d CUDA runtime=%d\n",
         argv[4],kernel,extension,runtime);
  return strcmp(argv[4],"release")==0 && !(kernel && extension && runtime);
}
