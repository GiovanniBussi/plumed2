#include "lepton/Lepton.h"

#include <cmath>
#include <limits>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <process.h>
#else
#include <alloca.h>
#include <csignal>
#include <pthread.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

using namespace PLMD::lepton;

struct Evaluation {
  const CompiledInputExpression* explicitInputs;
  const CompiledExpression* bound;
  const double* values;
  double result = 0;
  std::size_t stackBytes = 0;

  void run() {
    result = bound ? bound->evaluate() : explicitInputs->evaluate(values, nullptr);
  }
};

#ifdef _WIN32
static void evaluateOnWindowsStack(Evaluation& evaluation) {
  MEMORY_BASIC_INFORMATION memory{};
  if (VirtualQuery(&memory, &memory, sizeof(memory))) {
    evaluation.stackBytes = reinterpret_cast<std::uintptr_t>(&memory)
                            - reinterpret_cast<std::uintptr_t>(memory.BaseAddress);
  }
  evaluation.run();
}

static unsigned __stdcall evaluateThread(void* data) {
  evaluateOnWindowsStack(*static_cast<Evaluation*>(data));
  return 0;
}

struct FiberEvaluation {
  Evaluation& evaluation;
  void* parent;
};

static void WINAPI evaluateFiber(void* data) {
  auto& fiber = *static_cast<FiberEvaluation*>(data);
  evaluateOnWindowsStack(fiber.evaluation);
  SwitchToFiber(fiber.parent);
}

static void runFiber(Evaluation& evaluation) {
  SYSTEM_INFO info{};
  GetSystemInfo(&info);
  void* parent = ConvertThreadToFiber(nullptr);
  if (!parent) {
    throw std::runtime_error("Could not convert thread to fiber");
  }
  FiberEvaluation data{evaluation, parent};
  void* fiber = CreateFiberEx(info.dwPageSize, 1024 * 1024, 0, evaluateFiber, &data);
  if (!fiber) {
    ConvertFiberToThread();
    throw std::runtime_error("Could not create fiber with one committed page");
  }
  SwitchToFiber(fiber);
  DeleteFiber(fiber);
  if (!ConvertFiberToThread()) {
    throw std::runtime_error("Could not restore the ordinary stack");
  }
}

static void runGuarded(Evaluation& evaluation) {
  SYSTEM_INFO info{};
  GetSystemInfo(&info);
  const auto thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, info.dwPageSize, evaluateThread, &evaluation, 0, nullptr));
  if (!thread) {
    throw std::runtime_error("Could not start thread with one committed page");
  }
  const auto wait = WaitForSingleObject(thread, INFINITE);
  DWORD result = 0;
  const bool finished = wait == WAIT_OBJECT_0 && GetExitCodeThread(thread, &result);
  CloseHandle(thread);
  if (!finished || result) {
    throw std::runtime_error("Windows test thread did not complete");
  }
}
#else
struct GuardedStack {
  Evaluation& evaluation;
  const std::size_t page;
  const std::size_t size;
  char* const base;
  std::vector<char> signalStack = std::vector<char>(128 * 1024);
  std::uintptr_t committed = 0;
  std::size_t entrySpace = 0;
  volatile std::sig_atomic_t pages = 0;
  bool ran = false;
};

static GuardedStack* guarded;

static void growStack(int, siginfo_t* fault, void*) {
  const auto address = reinterpret_cast<std::uintptr_t>(fault->si_addr);
  const auto base = reinterpret_cast<std::uintptr_t>(guarded->base);
  const auto next = guarded->committed - guarded->page;
  if (address < base || address >= guarded->committed) {
    _exit(87);
  }
  if (address < next) {
    constexpr char message[] = "JIT skipped the next stack page\n";
    const auto written = write(STDERR_FILENO, message, sizeof(message) - 1);
    if (written < 0) {
      _exit(88);
    }
    _exit(86);
  }
  if (mprotect(reinterpret_cast<void*>(next), guarded->page, PROT_READ | PROT_WRITE)) {
    _exit(88);
  }
  guarded->committed = next;
  guarded->pages = guarded->pages + 1;
}

[[gnu::noinline]] static void evaluateOnProtectedStack(GuardedStack& stack) {
  stack_t alternative{};
  alternative.ss_sp = stack.signalStack.data();
  alternative.ss_size = stack.signalStack.size();
  if (sigaltstack(&alternative, nullptr)) {
    return;
  }
  const auto position = reinterpret_cast<std::uintptr_t>(&alternative);
  const auto base = reinterpret_cast<std::uintptr_t>(stack.base);
  stack.entrySpace = position % stack.page;
  stack.committed = position - stack.entrySpace;
  if (stack.committed <= base || stack.committed >= base + stack.size ||
      mprotect(stack.base, stack.committed - base, PROT_NONE)) {
    return;
  }
  stack.evaluation.run();
  stack.ran = true;
}

static void* evaluateThread(void* data) {
  auto& stack = *static_cast<GuardedStack*>(data);
  if (stack.page > 4096) {
    // Leave roughly a quarter page below the entry point, so a frame just
    // larger than one page still exercises a skipped guard page.
    volatile char position = 0;
    const auto offset = reinterpret_cast<std::uintptr_t>(&position) % stack.page;
    const auto size = (offset + stack.page - stack.page / 4) % stack.page + stack.page;
    auto* padding = static_cast<volatile char*>(alloca(size));
    padding[0] = 0;
    evaluateOnProtectedStack(stack);
    padding[size - 1] = position;
  } else {
    evaluateOnProtectedStack(stack);
  }
  return nullptr;
}

static void runGuarded(Evaluation& evaluation) {
  const auto pageSize = sysconf(_SC_PAGESIZE);
  if (pageSize <= 0) {
    throw std::runtime_error("Could not read the page size");
  }
  const auto page = static_cast<std::size_t>(pageSize);
  const std::size_t size = 1024 * 1024;
  auto* base = static_cast<char*>(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0));
  if (base == MAP_FAILED) {
    throw std::runtime_error("Could not reserve a guarded stack");
  }
  GuardedStack stack{evaluation, page, size, base};
  guarded = &stack;
  struct sigaction action {
  }, previousSegv{}, previousBus{};
  action.sa_sigaction = growStack;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGSEGV, &action, &previousSegv) || sigaction(SIGBUS, &action, &previousBus)) {
    throw std::runtime_error("Could not install stack fault handlers");
  }
  pthread_attr_t attributes;
  pthread_t thread;
  if (pthread_attr_init(&attributes) || pthread_attr_setstack(&attributes, base, size) ||
      pthread_create(&thread, &attributes, evaluateThread, &stack) || pthread_join(thread, nullptr)) {
    throw std::runtime_error("Could not run a thread with a guarded stack");
  }
  pthread_attr_destroy(&attributes);
  sigaction(SIGBUS, &previousBus, nullptr);
  sigaction(SIGSEGV, &previousSegv, nullptr);
  munmap(base, size);
  if (!stack.ran) {
    throw std::runtime_error("Could not configure the guarded thread");
  }
  std::cout << "Committed " << stack.pages << " stack pages of " << page << " bytes (" << stack.entrySpace << " entry bytes)\n";
}
#endif

static std::string balancedSum(const std::vector<std::string>& names, std::size_t first, std::size_t last) {
  if (last == first + 1) {
    return names[first];
  }
  const auto middle = first + (last - first) / 2;
  return "(" + balancedSum(names, first, middle) + "+" + balancedSum(names, middle, last) + ")";
}

int main(int argc, char** argv) {
#ifdef _WIN32
  SetErrorMode(SEM_NOGPFAULTERRORBOX);
#endif
  if (argc != 5) {
    throw std::runtime_error("Usage: stack-test plain|guarded explicit|bound gaussians|variables count");
  }
  const std::string mode = argv[1], api = argv[2], fixture = argv[3];
  const auto count = std::stoul(argv[4]);
  if (!count || (mode != "plain" && mode != "guarded" && mode != "fiber") || (api != "explicit" && api != "bound")) {
    throw std::runtime_error("Invalid stack test options");
  }
  std::vector<std::string> names;
  std::vector<double> values;
  std::string formula;
  double expected = 0;
  if (fixture == "gaussians" || fixture == "derivative") {
    formula = "0";
    names = {"x", "y"};
    values = {0.3, 0.4};
    for (std::size_t i = 1; i <= count; ++i) {
      const double amplitude = 0.5 + 0.001*i;
      const double xCoeff = 0.8 + 0.002*i, yCoeff = 0.7 + 0.001*i;
      const double xCenter = 0.01*i, yCenter = 0.015*i;
      formula += "+" + std::to_string(amplitude) + "*exp(-" + std::to_string(xCoeff) +
                 "*(x-" + std::to_string(xCenter) + ")^2-" + std::to_string(yCoeff) +
                 "*(y-" + std::to_string(yCenter) + ")^2)";
      const double dx = values[0] - xCenter, dy = values[1] - yCenter;
      const double term = amplitude * std::exp(-xCoeff*dx*dx - yCoeff*dy*dy);
      expected += fixture == "derivative" ? -2*xCoeff*dx*term : term;
    }
  } else if (fixture == "variables") {
    for (std::size_t i = 0; i < count; ++i) {
      names.push_back("v" + std::to_string(i));
      values.push_back(1.0 + i % 16);
      expected += values.back();
    }
    formula = balancedSum(names, 0, names.size());
  } else {
    throw std::runtime_error("Unknown expression fixture");
  }

  const auto parsed = Parser::parse(formula);
  const auto expression = (fixture == "derivative" ? parsed.differentiate("x") : parsed).optimize();
  const CompiledInputExpression explicitInputs(expression.getRootNode(), names);
  if (explicitInputs.scratchSize()) {
    throw std::runtime_error("Test requires generated Lepton code");
  }
  CompiledExpression bound;
  if (api == "bound") {
    bound = expression.createCompiledExpression();
    for (std::size_t i = 0; i < names.size(); ++i) {
      bound.getVariableReference(names[i]) = values[i];
    }
  }
  Evaluation evaluation{&explicitInputs, api == "bound" ? &bound : nullptr, values.data()};
#ifndef _WIN32
  // Resolve any lazy symbols on the ordinary stack and check the numerical answer.
  evaluation.run();
  if (!(std::abs(evaluation.result - expected) <= 1e-12 * (1 + std::abs(expected)))) {
    return 3;
  }
#endif
  evaluation.result = std::numeric_limits<double>::quiet_NaN();
  std::cout << mode << ' ' << api << ' ' << fixture << ' ' << count << std::endl;
  if (mode == "fiber") {
#ifdef _WIN32
    runFiber(evaluation);
#else
    throw std::runtime_error("Fiber test requires Windows");
#endif
  } else if (mode == "guarded") {
    runGuarded(evaluation);
  } else {
    std::thread thread([&evaluation] { evaluation.run(); });
    thread.join();
  }
  if (!(std::abs(evaluation.result - expected) <= 1e-12 * (1 + std::abs(expected)))) {
    return 4;
  }
#ifdef _WIN32
  if (evaluation.stackBytes) {
    std::cout << evaluation.stackBytes << " committed bytes below the Windows evaluation entry\n";
  }
#endif
  std::cout << "Correct result\n";
}
