#include "lepton/Lepton.h"
#include "../../regtest/basic/rt-make-lepton-input/guarded-stack.h"

#include <iostream>

int main() {
#ifdef _WIN32
  SetErrorMode(SEM_NOGPFAULTERRORBOX);
#endif
  std::cout << "Running the checked-in guarded-stack Lepton regression" << std::endl;
  leptonStackTest::run();
  std::cout << "Guarded-stack Lepton checks passed" << std::endl;
}
