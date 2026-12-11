/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2011-2026 The plumed team
   (see the PEOPLE file at the root of the distribution for a list of names)

   See http://www.plumed.org for more information.

   This file is part of plumed, version 2.

   plumed is free software: you can redistribute it and/or modify
   it under the terms of the GNU Lesser General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   plumed is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public License
   along with plumed.  If not, see <http://www.gnu.org/licenses/>.
+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++ */
// macOS only. The compiler-generated pybind11 TLS descriptors belong to
// the unloadable extension. Allocate their storage in the bindings library,
// so that the pthread destructor is still callable when a host thread exits.

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <pthread.h>
#include <vector>

namespace {
struct Descriptor {
  // Compiler-rt's emulated TLS control object ABI.
  std::size_t size;
  std::size_t alignment;
  std::size_t index;
  const void* initial;
};

struct ThreadStorage {
  std::vector<void*> slots;
  ~ThreadStorage() {
    for(void* slot:slots) {
      std::free(slot);
    }
  }
};

void releaseStorage(void* storage) {
  delete static_cast<ThreadStorage*>(storage);
}

pthread_key_t storageKey() {
  static const pthread_key_t key=[] {
    pthread_key_t result{};
    if(pthread_key_create(&result,releaseStorage)) {
      std::abort();
    }
    return result;
  }();
  return key;
}
}

extern "C" __attribute__((visibility("default")))
void* __emutls_get_address(Descriptor* descriptor) noexcept {
  // Assign IDs monotonically. A module can be reopened at the same address
  // while a host thread still holds storage for its previous instance.
  static std::atomic<std::size_t> nextId{1};
  auto id=__atomic_load_n(&descriptor->index,__ATOMIC_ACQUIRE);
  if(!id) {
    const auto candidate=nextId.fetch_add(1,std::memory_order_relaxed);
    if(__atomic_compare_exchange_n(&descriptor->index,&id,candidate,false,
                                   __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
      id=candidate;
    }
  }

  const auto key=storageKey();
  auto* storage=static_cast<ThreadStorage*>(pthread_getspecific(key));
  if(!storage) {
    auto owner=std::make_unique<ThreadStorage>();
    if(pthread_setspecific(key,owner.get())) {
      std::abort();
    }
    storage=owner.release();
  }
  if(storage->slots.size()<id) {
    storage->slots.resize(id,nullptr);
  }
  auto*& slot=storage->slots[id-1];
  if(!slot) {
    const auto alignment=descriptor->alignment<sizeof(void*) ? sizeof(void*) : descriptor->alignment;
    if(posix_memalign(&slot,alignment,descriptor->size)) {
      std::abort();
    }
    if(descriptor->initial) {
      std::memcpy(slot,descriptor->initial,descriptor->size);
    } else {
      std::memset(slot,0,descriptor->size);
    }
  }
  return slot;
}
