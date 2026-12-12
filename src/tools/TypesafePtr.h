/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2018-2026 The plumed team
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
#ifndef __PLUMED_tools_TypesafePtr_h
#define __PLUMED_tools_TypesafePtr_h

#include "Exception.h"
#if defined(__PLUMED_HAS_MPI) || defined(__PLUMED_MPIWRAP)
#include "../mpiwrap/mpi-types.h"
#endif

#include <memory>
#include <iosfwd>
#include <map>
#include <utility>
#include <mutex>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <cstring>
#include <type_traits>
#include <new>
#include <limits>
#include <initializer_list>
#include <algorithm>

namespace PLMD {
namespace mpiwrap {
struct plumed_mpi_provider;
}

static inline bool typesafePtrSkipCheck() {
  static const bool ret=std::getenv("PLUMED_TYPESAFE_IGNORE");
  return ret;
}

template<class T>
constexpr std::size_t typesafePtrSizeof() {
  if constexpr(std::is_same_v<T,void> || std::is_same_v<T,const void>
               || std::is_same_v<std::remove_const_t<T>,mpiwrap::plumed_mpi_provider>) {
    return 0;
  } else {
    return sizeof(T);
  }
}

/**
\ingroup TOOLBOX
Class to deal with propoagation of typesafe pointers.

*/
class TypesafePtr {
  /// Small structure used to pass elements of a shape initializer_list
  struct SizeLike {
    std::size_t size;
    SizeLike(short unsigned dim): size(dim) {}
    SizeLike(unsigned dim): size(dim) {}
    SizeLike(long unsigned dim): size(dim) {}
    SizeLike(long long unsigned dim): size(dim) {}
    SizeLike(short dim): size(std::size_t(dim)) {}
    SizeLike(int dim): size(std::size_t(dim)) {}
    SizeLike(long int dim): size(std::size_t(dim)) {}
    SizeLike(long long int dim): size(std::size_t(dim)) {}
  };

  // Saturate instead of wrapping: SIZE_MAX (also from negative dimensions)
  // intentionally denotes an unknown/effectively unlimited number of elements.
  static std::size_t shape_product(std::size_t a, std::size_t b) {
    const auto limit=std::numeric_limits<std::size_t>::max();
    return b && a>limit/b ? limit : a*b;
  }

  inline void init_shape(const std::size_t* shape) {
    if(shape && *shape>0) {
      std::size_t nelem_=1;
      unsigned i=0;
      for(i=0; i<myshape.size(); i++) {
        myshape[i]=*shape;
        if(*shape==0) {
          break;
        }
        nelem_=shape_product(nelem_,*shape);
        shape++;
      }
      plumed_assert(i<myshape.size()); // check that last element is actually zero
      if(mynelem==0) {
        mynelem=nelem_;
      }
      plumed_assert(mynelem==nelem_) << "Inconsistent shape/nelem";
    }
  }

  static std::string extra_msg();

  // These values are part of the plumed_safeptr flags exchanged with wrappers.
  static constexpr std::size_t typeShift=16;
  static constexpr std::size_t pointerShift=25;
  static constexpr std::size_t unsignedFlag=0x1000000u;
  static constexpr std::size_t noCopyFlag=0x10000000u;
  static constexpr std::size_t notMpiCommFlag=0x20000000u;
  static constexpr std::size_t providerType=6;

  enum PointerKind {
    value=1,
    pointer=2,
    constPointer=3,
    pointerToPointer=4,
    constPointerToPointer=5,
    pointerToConstPointer=6,
    constPointerToConstPointer=7
  };

  std::size_t argumentType() const {
    return (myflags >> typeShift) & 0xffu;
  }

  std::size_t pointerKind() const {
    return (myflags >> pointerShift) & 0x7u;
  }

  template<class T>
  static constexpr std::size_t mpiCommExclusionFlag() {
#if defined(__PLUMED_HAS_MPI) || defined(__PLUMED_MPIWRAP)
    if constexpr(!(std::is_same_v<T,void*> || std::is_same_v<T,const void*>
                   || std::is_convertible_v<T,const MPI_Comm*>)) {
      return notMpiCommFlag;
    }
#endif
    return 0;
  }

  template<class T>
  static constexpr std::size_t typeFlags() {
    if constexpr(std::is_integral_v<T>) {
      // Preserve the wire flag even though kernel checks ignore integer sign.
      return sizeof(T) | (is_integral << typeShift) | (std::is_unsigned_v<T> ? unsignedFlag : 0);
    } else if constexpr(std::is_floating_point_v<T>) {
      return sizeof(T) | (is_floating_point << typeShift);
    } else if constexpr(std::is_same_v<T,FILE>) {
      return is_file << typeShift;
    } else if constexpr(std::is_same_v<T,mpiwrap::plumed_mpi_provider>) {
      return providerType << typeShift;
    } else {
      return 1u << typeShift;
    }
  }

  template<class T>
  static constexpr PointerKind qualifiedPointerKind() {
    using Pointee=std::remove_const_t<T>;
    if constexpr(std::is_pointer_v<Pointee>) {
      if constexpr(std::is_const_v<std::remove_pointer_t<Pointee>>) {
        return std::is_const_v<T> ? constPointerToConstPointer : pointerToConstPointer;
      } else {
        return std::is_const_v<T> ? constPointerToPointer : pointerToPointer;
      }
    } else {
      return std::is_const_v<T> ? constPointer : pointer;
    }
  }

  template<class T>
  static constexpr std::size_t taggedPointerFlags() {
    using Base=std::remove_const_t<std::remove_pointer_t<std::remove_const_t<T>>>;
    return typeFlags<Base>() | (qualifiedPointerKind<T>() << pointerShift) | mpiCommExclusionFlag<T*>();
  }

  template<class T>
  static void* erase(T* ptr) {
    return const_cast<void*>(static_cast<const void*>(ptr));
  }

  void checkPointerKind(PointerKind expected, bool expectsVoid) const;
  void checkShape(std::size_t nelem, const std::size_t* shape) const;

public:

  TypesafePtr(void* ptr, std::size_t nelem, const std::size_t* shape, std::size_t flags):
    myptr(ptr),
    mynelem(nelem),
    myflags(flags) {
    init_shape(shape);
  }

  static constexpr unsigned maxrank=4;
  static TypesafePtr fromSafePtr(void* safe);
  static TypesafePtr setNelemAndShape(const TypesafePtr &other, std::size_t nelem, const std::size_t* shape) {
    TypesafePtr result(other.myptr,nelem,shape,other.myflags);
    if(other.myptr==&other.buffer) {
      result.buffer=other.buffer;
      result.myptr=&result.buffer;
    }
    return result;
  }
  static TypesafePtr unchecked(const void* ptr) {
    return TypesafePtr(const_cast<void*>(ptr),0,nullptr,0);
  }
  static constexpr unsigned short is_integral=3;
  static constexpr unsigned short is_floating_point=4;
  static constexpr unsigned short is_file=5;

  TypesafePtr(): TypesafePtr(nullptr,0,nullptr,0) {}

  TypesafePtr(std::nullptr_t): TypesafePtr() {}

  template<class T>
  TypesafePtr(T* ptr, std::size_t nelem=0, const std::size_t* shape=nullptr):
    // Opaque pointers carry only the outer constness and the void type tag.
    TypesafePtr(erase(ptr),nelem,shape,
                typeFlags<void>() | ((std::is_const_v<T> ? constPointer : pointer) << pointerShift)
                | mpiCommExclusionFlag<T*>()) {}

  // Non-template overloads also accept arguments implicitly convertible to
  // these pointer types. The template handles all encoding and storage.
#define PLMD_TYPESAFEPTR_POINTER(type) \
  TypesafePtr(type* p, std::size_t n=0, const std::size_t* s=nullptr): \
    TypesafePtr(erase(p),n,s,taggedPointerFlags<type>()) {}
#define PLMD_TYPESAFEPTR_POINTERS(type) \
  PLMD_TYPESAFEPTR_POINTER(type) \
  PLMD_TYPESAFEPTR_POINTER(const type) \
  PLMD_TYPESAFEPTR_POINTER(type*) \
  PLMD_TYPESAFEPTR_POINTER(type* const) \
  PLMD_TYPESAFEPTR_POINTER(const type*) \
  PLMD_TYPESAFEPTR_POINTER(const type* const)

  PLMD_TYPESAFEPTR_POINTERS(void)
  PLMD_TYPESAFEPTR_POINTERS(char)
  PLMD_TYPESAFEPTR_POINTERS(signed char)
  PLMD_TYPESAFEPTR_POINTERS(unsigned char)
  PLMD_TYPESAFEPTR_POINTERS(short)
  PLMD_TYPESAFEPTR_POINTERS(unsigned short)
  PLMD_TYPESAFEPTR_POINTERS(int)
  PLMD_TYPESAFEPTR_POINTERS(unsigned int)
  PLMD_TYPESAFEPTR_POINTERS(long)
  PLMD_TYPESAFEPTR_POINTERS(unsigned long)
  PLMD_TYPESAFEPTR_POINTERS(long long)
  PLMD_TYPESAFEPTR_POINTERS(unsigned long long)
  PLMD_TYPESAFEPTR_POINTERS(float)
  PLMD_TYPESAFEPTR_POINTERS(double)
  PLMD_TYPESAFEPTR_POINTERS(long double)
  PLMD_TYPESAFEPTR_POINTERS(FILE)
  PLMD_TYPESAFEPTR_POINTERS(mpiwrap::plumed_mpi_provider)

#undef PLMD_TYPESAFEPTR_POINTERS
#undef PLMD_TYPESAFEPTR_POINTER

  // Keep the scalar overloads so promotions and implicit conversions select
  // the same stored type as before (for example bool is stored as int).
  TypesafePtr(char v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::c,shape) {}
  TypesafePtr(signed char v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::sc,shape) {}
  TypesafePtr(unsigned char v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::uc,shape) {}
  TypesafePtr(short v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::s,shape) {}
  TypesafePtr(unsigned short v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::us,shape) {}
  TypesafePtr(int v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::i,shape) {}
  TypesafePtr(unsigned int v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::ui,shape) {}
  TypesafePtr(long v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::l,shape) {}
  TypesafePtr(unsigned long v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::ul,shape) {}
  TypesafePtr(long long v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::ll,shape) {}
  TypesafePtr(unsigned long long v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::ull,shape) {}
  TypesafePtr(float v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::f,shape) {}
  TypesafePtr(double v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::d,shape) {}
  TypesafePtr(long double v, std::size_t=0, const std::size_t* shape=nullptr):
    TypesafePtr(v,&ScalarStorage::ld,shape) {}

  ~TypesafePtr() {
  }


  TypesafePtr(const TypesafePtr&other) = delete;

  TypesafePtr & operator=(const TypesafePtr & other) = delete;

  TypesafePtr(TypesafePtr&&other):
    buffer(other.buffer),
    myptr(other.myptr==&other.buffer ? &buffer : other.myptr),
    mynelem(other.mynelem),
    myshape(other.myshape),
    myflags(other.myflags) {
    other.myptr=nullptr;
  }

  TypesafePtr copy() const;

  void forbidCopy() noexcept {
    myflags|=noCopyFlag;
  }

  TypesafePtr & operator=(TypesafePtr && other) {
    myptr=(other.myptr==&other.buffer ? &buffer : other.myptr);
    myflags=other.myflags;
    mynelem=other.mynelem;
    myshape=other.myshape;
    buffer=other.buffer;
    other.myptr=nullptr;
    return *this;
  }

  std::string type_str() const {
    switch(argumentType()) {
    case 0:
      return "wildcard";
    case 1:
      return "void";
    case 2:
    case is_integral:
      return "integral";
    case is_floating_point:
      return "floating point";
    case is_file:
      return "FILE";
    case providerType:
      return "MPI provider descriptor";
    default:
      return "unknown";
    }
  }

private:

  template<typename T>
  T* get_priv(std::size_t nelem, const std::size_t* shape, bool byvalue) const {

    if(typesafePtrSkipCheck()) {
      return static_cast<T*>(myptr);
    }
    using T_noptr=std::remove_pointer_t<T>;
#if defined(__PLUMED_HAS_MPI) || defined(__PLUMED_MPIWRAP)
    // A native MPI_Comm can point to an incomplete implementation type.
    // Check the handle size, without dereferencing that opaque type.
    using T_size=std::conditional_t<std::is_same_v<std::remove_cv_t<T>,MPI_Comm>,T,T_noptr>;
#else
    using T_size=T_noptr;
#endif
    if(myflags==0) {
      return static_cast<T*>(myptr);  // no check
    }
    auto size=myflags&0xffff;
    const auto type=argumentType();

    // A communicator request consumes negative information supplied by the
    // caller, whose native MPI_Comm may differ from this kernel's wrapper.
    bool communicator=false;
#if defined(__PLUMED_HAS_MPI) || defined(__PLUMED_MPIWRAP)
    communicator=!byvalue && std::is_same_v<std::remove_cv_t<T>,MPI_Comm>;
#endif
#if !defined(__PLUMED_HAS_MPI)
    if(communicator && ((myflags & notMpiCommFlag) || type==providerType)) {
      throw ExceptionTypeError()<<"This command expects a pointer to MPI_Comm"<<extra_msg();
    }
#endif
    constexpr bool provider=std::is_same_v<std::remove_cv_t<T>,mpiwrap::plumed_mpi_provider>;
    // This new API requires its dedicated type tag. Calls without any type
    // metadata (the untyped C interface) already returned above.
    if(provider && type!=providerType) {
      throw ExceptionTypeError()<<"This command expects an MPI provider descriptor pointer. Received a "<<type_str()<<" instead"<<extra_msg();
    }
    const bool untypedCommunicator=communicator && (type==0 || type==1);
    // type=0: ignore check; type>6: reserved for future extensions.
    if(type!=0 && type<=providerType && !untypedCommunicator) {
      if(std::is_integral<T_noptr>::value && (type!=is_integral)) {
        throw ExceptionTypeError() <<"This command expects an integer type. Received a " << type_str() << " instead"<<extra_msg();
      }
      if(std::is_floating_point<T_noptr>::value && (type!=is_floating_point)) {
        throw ExceptionTypeError() <<"This command expects a floating point type. Received a " << type_str() << " instead"<<extra_msg();
      }
      if(std::is_same<FILE,typename std::remove_const<T_noptr>::type>::value && (type!=is_file)) {
        throw ExceptionTypeError() <<"This command expects a FILE. Received a " << type_str() << " instead"<<extra_msg();
      }
    }

    bool nativeSize=true;
#if defined(__PLUMED_MPIWRAP) && !defined(__PLUMED_HAS_MPI)
    nativeSize=!communicator; // native bytes, not sizeof(the wrapper class)
#endif
    constexpr auto expectedSize=typesafePtrSizeof<T_size>();
    if(nativeSize && size>0 && expectedSize>0 && expectedSize!=size) {
      throw ExceptionTypeError() << "This command expects a type with size " << expectedSize << ". Received type has size " << size << " instead"<<extra_msg();
    }

    if(!byvalue && pointerKind()==value) {
      throw ExceptionTypeError() << "This command is trying to take the address of an argument that was passed by value"<<extra_msg();
    }
    if(pointerKind()!=0 && !untypedCommunicator) {
      checkPointerKind(qualifiedPointerKind<T>(),std::is_void_v<T>);
    }
    if(shape || nelem) {
      checkShape(nelem,shape);
    }
    return static_cast<T*>(myptr);
  }

public:

#if defined(__PLUMED_HAS_MPI) || defined(__PLUMED_MPIWRAP)
  const MPI_Comm* getMPIComm() const {
#if defined(__PLUMED_HAS_MPI)
    // A native MPI_Comm can alias int or void*. Only an explicit communicator
    // request may consume this flag; ordinary get<int*>() must ignore it.
    if(!typesafePtrSkipCheck() && ((myflags & notMpiCommFlag) || argumentType()==providerType)) {
      throw ExceptionTypeError()<<"This command expects a pointer to MPI_Comm"<<extra_msg();
    }
#endif
    return get<const MPI_Comm*>();
  }
#endif

  template<typename T>
  void set(T val) const {
    *get_priv<T>(0,nullptr,false)=val;
  }

  template<class T>
  T get() const {
    if constexpr(std::is_pointer_v<T>) {
      return get_priv<std::remove_pointer_t<T>>(0,nullptr,false);
    } else {
      const auto ptr=get_priv<const T>(1,nullptr,true);
      if constexpr(std::is_arithmetic_v<T> || std::is_enum_v<T>) {
        // Older wrappers may pass unaligned byte storage for scalar values.
        std::remove_cv_t<T> result;
        std::memcpy(&result,static_cast<const void*>(ptr),sizeof(T));
        return result;
      } else {
        return *ptr;
      }
    }
  }

  // this will make sure that a null character is present
  const char* getCString() const {
    const char* ptr=get_priv<const char>(0,nullptr,false);
    if(!typesafePtrSkipCheck() && mynelem>0 && mynelem<std::numeric_limits<std::size_t>::max()) {
      std::size_t i=0;
      for(; i<mynelem; i++)
        if(ptr[i]==0) {
          break;
        }
      if(i==mynelem) {
        throw ExceptionTypeError() << "PLUMED is expecting a null terminated string, but no null character was found";
      }
    }
    return ptr;
  }

  template<typename T,typename I>
  typename std::enable_if<std::is_integral<I>::value, T>::type get(I nelem) const {
    static_assert(std::is_pointer<T>::value,"only pointer types allowed here");
    using T_noptr=std::remove_pointer_t<T>;
    return get_priv<T_noptr>(std::size_t(nelem),nullptr,false);
  }

  template<typename T>
  T get(std::initializer_list<SizeLike> shape) const {
    static_assert(std::is_pointer<T>::value,"only pointer types allowed here");
    plumed_assert(shape.size()<=maxrank);
    std::array<std::size_t,maxrank+1> shape_;
    using T_noptr=std::remove_pointer_t<T>;
    unsigned j=0;
    for(auto i : shape) {
      shape_[j]=i.size;
      j++;
    }
    shape_[j]=0;
    return get_priv<T_noptr>(0,&shape_[0],false);
  }

  operator bool() const noexcept {
    return myptr;
  }

  void* getRaw() const noexcept {
    return myptr;
  }

  std::size_t getNelem() const noexcept {
    return mynelem;
  }

  const std::size_t* getShape() const noexcept {
    return myshape.data();
  }

  std::size_t getFlags() const noexcept {
    return myflags;
  }

private:
  // A live typed member is needed when getRaw() is forwarded to an older kernel.
  // Trivial union copies also start the corresponding scalar lifetime on moves.
  union ScalarStorage {
    char bytes[32];
    char c;
    signed char sc;
    unsigned char uc;
    short s;
    unsigned short us;
    int i;
    unsigned int ui;
    long l;
    unsigned long ul;
    long long ll;
    unsigned long long ull;
    float f;
    double d;
    long double ld;
    ScalarStorage() {
      bytes[0]='\0';
    }
  };
  static_assert(std::is_trivially_copy_constructible<ScalarStorage>::value,
                "scalar storage must preserve union copy semantics");
  static_assert(std::is_trivially_copy_assignable<ScalarStorage>::value,
                "scalar storage must preserve union assignment semantics");
  template<class T>
  TypesafePtr(T val, T ScalarStorage::* member, const std::size_t* shape):
    mynelem(1),
    myflags(typeFlags<T>() | (value << pointerShift) | mpiCommExclusionFlag<T>()) {
    static_assert(sizeof(T)<=sizeof(ScalarStorage::bytes),"scalar exceeds inline storage");
    // Start the typed member's lifetime before handing its address to callers.
    myptr=::new (static_cast<void*>(&(buffer.*member))) T(val);
    init_shape(shape);
  }

  ScalarStorage buffer;
  void* myptr=nullptr;
  std::size_t mynelem=0;
  std::array<std::size_t,maxrank+1> myshape{};
  std::size_t myflags=0;
};

}


#endif
