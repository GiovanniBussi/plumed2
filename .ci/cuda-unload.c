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
  if(argc!=2) {
    return 1;
  }
  plumed p=plumed_create_dlopen(argv[1]);
  if(!plumed_valid(p)) {
    return 2;
  }
  void* handle=dlopen(argv[1],RTLD_NOW|RTLD_NOLOAD);
  if(!handle) {
    return 3;
  }
  void* symbol=dlsym(handle,"plumed_plumedmain_create");
  dlclose(handle);
  plumed_finalize(p);
  Dl_info info;
  printf("Baseline kernel resident after close: dladdr=%d noload=%d\n",
         !!dladdr(symbol,&info),resident(argv[1]));
  return 0;
}
