#include <execinfo.h>
#include <signal.h>
#include <unistd.h>

static void dump_stack(int ignored) {
  void* frames[72];
  int size=backtrace(frames,72);
  backtrace_symbols_fd(frames,size,STDERR_FILENO);
  _exit(86);
}

__attribute__((constructor)) static void register_signal(void) {
  void* frames[2];
  backtrace(frames,2);
  signal(SIGUSR2,dump_stack);
}
