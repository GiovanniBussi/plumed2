/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2026 The plumed team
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
// PLUMED_HEADER_ONLY
#ifndef __PLUMED_tools_CmdArgument_h
#define __PLUMED_tools_CmdArgument_h
#include "TypesafePtr.h"
#include <array>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

namespace PLMD {

/// Specialize for packed fixed arrays, providing value_type. The type must
/// consist entirely of contiguous value_type objects, without padding.
/// Unlike size()/data() containers, these can also be nested inside arrays.
template<class T> struct CmdArray : std::false_type {};
template<class T, std::size_t N>
struct CmdArray<T[N]> : std::true_type {
  using value_type=T;
};
template<class T, std::size_t N>
struct CmdArray<std::array<T,N>> : std::true_type {
  using value_type=T;
};

template<class T, unsigned N> class VectorTyped;
template<class T, unsigned N, unsigned M> class TensorTyped;
template<class T, unsigned N>
struct CmdArray<VectorTyped<T,N>> : std::true_type {
  using value_type=T;
};
template<class T, unsigned N, unsigned M>
struct CmdArray<TensorTyped<T,N,M>> : std::true_type {
  using value_type=T;
};

namespace cmd_detail {
template<class T, class=void> struct HasSize : std::false_type {};
template<class T> struct HasSize<T,std::void_t<decltype(std::declval<T&>().size())>> : std::true_type {};
template<class T, class=void> struct HasSizeData : std::false_type {};
template<class T> struct HasSizeData<T,std::void_t<
decltype(std::declval<T&>().size()),decltype(std::declval<T&>().data())>> : std::true_type {};

/// Generic custom arrays use the same explicit layout contract as the wrapper.
template<class T> struct FixedArray {
  using value_type=typename CmdArray<T>::value_type;
  static_assert(std::is_standard_layout<T>::value,"cmd custom arrays must have standard layout");
  static_assert(sizeof(T)%sizeof(value_type)==0,"cmd custom array has padding");
  static constexpr std::array<std::size_t,1> shape{sizeof(T)/sizeof(value_type)};
  template<class U> static auto data(U* ptr) {
    using V=std::conditional_t<std::is_const<U>::value,const value_type,value_type>;
    return reinterpret_cast<V*>(ptr);
  }
};
template<class T, std::size_t N> struct FixedArray<T[N]> {
  static constexpr std::array<std::size_t,1> shape{N};
  template<class U> static auto data(U* ptr) {
    return ptr ? *ptr : static_cast<std::remove_extent_t<U>*>(nullptr);
  }
};
template<class T, std::size_t N> struct FixedArray<std::array<T,N>> {
  static constexpr std::array<std::size_t,1> shape{N};
  template<class U> static auto data(U* ptr) {
    using P=decltype(ptr->data());
    static_assert(N==0 || sizeof(U)==N*sizeof(T),"cmd array has padding");
    return ptr ? ptr->data() : P(nullptr);
  }
};
template<class T, unsigned N> struct FixedArray<VectorTyped<T,N>> {
  static constexpr std::array<std::size_t,1> shape{N};
  template<class U> static auto data(U* ptr) {
    static_assert(std::is_standard_layout<U>::value && sizeof(U)==N*sizeof(T),"cmd vector has padding");
    return ptr ? ptr->data() : decltype(ptr->data())(nullptr);
  }
};
template<class T, unsigned N, unsigned M> struct FixedArray<TensorTyped<T,N,M>> {
  static constexpr std::array<std::size_t,2> shape{N,M};
  template<class U> static auto data(U* ptr) {
    static_assert(std::is_standard_layout<U>::value && sizeof(U)==N*M*sizeof(T),"cmd tensor has padding");
    return ptr ? ptr->data() : decltype(ptr->data())(nullptr);
  }
};

// A zero extent cannot be represented in the zero-terminated wire shape.
class Shape {
  std::array<std::size_t,TypesafePtr::maxrank+1> dims{};
  std::size_t rank=0;
  bool empty=false;

public:
  void append(std::size_t extent) {
    if(rank==TypesafePtr::maxrank) {
      throw ExceptionTypeError()<<"Maximum shape size is "<<TypesafePtr::maxrank;
    }
    empty=empty || extent==0;
    dims[rank++]=extent;
  }

  bool isEmpty() const {
    return empty;
  }

  const std::size_t* data() const {
    return dims.data();
  }
};

template<class T>
constexpr bool inferShape() {
  using U=std::remove_reference_t<T>;
  if constexpr(std::is_array_v<U>) {
    // Keep flat C arrays on the pointer overload. Callers also use them as
    // backing storage for matrices, such as a flat buffer for a 3x3 box.
    return CmdArray<std::remove_cv_t<std::remove_extent_t<U>>>::value;
  } else if constexpr(CmdArray<std::remove_cv_t<std::remove_pointer_t<U>>>::value) {
    return true;
  } else if constexpr(HasSizeData<U>::value) {
    return !std::is_constructible_v<TypesafePtr,T>;
  }
  return false;
}

/// Peel only fixed arrays. A container of dynamic containers is not contiguous
/// scalar storage, even if both levels expose size()/data().
template<class T>
TypesafePtr pointer(T* ptr, Shape shape, bool temporary=false) {
  using U=std::remove_cv_t<T>;
  if constexpr(CmdArray<U>::value) {
    for(auto extent: FixedArray<U>::shape) {
      shape.append(extent);
    }
    return pointer(FixedArray<U>::data(shape.isEmpty() ? nullptr : ptr),shape,temporary);
  } else {
    static_assert(!HasSize<U>::value,"cmd cannot flatten nested dynamic containers");
    if(shape.isEmpty()) {
      ptr=nullptr;
    }
    TypesafePtr result(ptr,0,ptr ? shape.data() : nullptr);
    if(temporary) {
      result.forbidCopy();
    }
    return result;
  }
}

template<class T> TypesafePtr argument(T&& val) {
  using U=std::remove_reference_t<T>;
  using V=std::remove_cv_t<U>;
  constexpr bool temporary=!std::is_lvalue_reference_v<T>;
  Shape shape;
  if constexpr(CmdArray<V>::value) {
    return pointer(std::addressof(val),shape,temporary);
  } else if constexpr(std::is_pointer_v<V>) {
    if(val) {
      shape.append(std::numeric_limits<std::size_t>::max());
    }
    return pointer(val,shape);
  } else if constexpr(std::is_pointer_v<decltype(val.data())>) {
    std::size_t size=val.size();
    if constexpr(std::is_same_v<V,std::string>) {
      ++size; // std::string owns the terminating null.
    }
    shape.append(size);
    return pointer(val.data(),shape,temporary);
  } else {
    static_assert(std::is_pointer_v<decltype(val.data())>,"cmd container data() must return a pointer");
    return {};
  }
}
}
}
#endif
