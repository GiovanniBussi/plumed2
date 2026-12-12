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
#include "TypesafePtr.h"
#include "core/PlumedMainInitializer.h"

namespace PLMD {

TypesafePtr TypesafePtr::fromSafePtr(void* safe) {
  auto s=(plumed_safeptr_x*)safe;
  return TypesafePtr(const_cast<void*>(s->ptr), s->nelem, s->shape, s->flags);
}

void TypesafePtr::checkPointerKind(PointerKind expected, bool expectsVoid) const {
  const auto passed=pointerKind();
  if(expected<pointerToPointer) {
    if(expectsVoid && passed==value) {
      throw ExceptionTypeError() << "This command expects a void pointer. It received a value instead"<<extra_msg();
    }
    if(!expectsVoid && passed>=pointerToPointer) {
      throw ExceptionTypeError() << "This command expects a pointer or a value. It received a pointer-to-pointer instead"<<extra_msg();
    }
    if(expected==pointer) {
      if(passed==constPointer) {
        throw ExceptionTypeError() << "This command expects a modifiable pointer (T*). It received a non modifiable pointer instead (const T*)"<<extra_msg();
      }
      if(passed==value) {
        throw ExceptionTypeError() << "This command expects a modifiable pointer (T*). It received a value instead (T)"<<extra_msg();
      }
    }
    return;
  }

  const bool writable=expected==pointerToPointer || expected==pointerToConstPointer;
  if(passed<pointerToPointer) {
    if(!writable) {
      throw ExceptionTypeError() << "This command expects a pointer-to-pointer. It received a value or pointer instead"<<extra_msg();
    }
    if(passed==value) {
      throw ExceptionTypeError() << "This command expects a pointer-to-pointer. It received a value instead"<<extra_msg();
    }
    throw ExceptionTypeError() << "This command expects a pointer-to-pointer. It received a pointer instead"<<extra_msg();
  }
  if(expected==pointerToPointer && passed!=pointerToPointer) {
    throw ExceptionTypeError() << "This command expects a modifiable pointer-to-pointer (T**)"<<extra_msg();
  }
  if(expected==pointerToConstPointer && passed!=pointerToConstPointer) {
    throw ExceptionTypeError() << "This command expects a modifiable pointer to unmodifiable pointer (const T**)"<<extra_msg();
  }
  if(expected==constPointerToPointer && passed!=pointerToPointer && passed!=constPointerToPointer) {
    throw ExceptionTypeError() << "This command expects T*const* pointer, and can only receive T**  or T*const* pointers"<<extra_msg();
  }
}

void TypesafePtr::checkShape(std::size_t nelem, const std::size_t* shape) const {
  if(shape && shape[0] && myshape[0]) {
    for(std::size_t axis=0; axis<myshape.size(); ++axis) {
      if(shape[axis]==0 && myshape[axis]!=0) {
        throw ExceptionTypeError() << "Incorrect number of axis (passed greater than requested)"<<extra_msg();
      }
      if(shape[axis]!=0 && myshape[axis]==0) {
        throw ExceptionTypeError() << "Incorrect number of axis (requested greater than passed)"<<extra_msg();
      }
      if(shape[axis]==0) {
        break;
      }
      // A caller can use fewer rows, but inner extents describe the stride.
      if(shape[axis]>myshape[axis] || (axis>0 && shape[axis]!=myshape[axis])) {
        throw ExceptionTypeError() << "This command wants " << shape[axis] << " elements on axis " << axis << " of this pointer, but " << myshape[axis] << " have been passed"<<extra_msg();
      }
    }
  }
  if(nelem==0 && shape && shape[0]) {
    nelem=1;
    for(std::size_t axis=0; axis<myshape.size() && shape[axis]; ++axis) {
      nelem=shape_product(nelem,shape[axis]);
    }
  }
  if(mynelem>0 && nelem>mynelem) {
    throw ExceptionTypeError() << "This command wants to access " << nelem << " from this pointer, but only " << mynelem << " have been passed"<<extra_msg();
  }
}

TypesafePtr TypesafePtr::copy() const {
  if(pointerKind()==value) {
    throw ExceptionTypeError()<<"PLUMED is trying to copy the pointer of an object passed by value";
  }
  if(myflags & noCopyFlag) {
    throw ExceptionTypeError()<<"PLUMED is trying to copy the pointer of an object for which this was forbidden";
  }
  TypesafePtr ret;
  ret.myptr=myptr;
  ret.myflags=myflags;
  ret.mynelem=mynelem;
  ret.myshape=myshape;
  return ret;
}

std::string TypesafePtr::extra_msg() {
  const char *text = "\n"
                     "If you are sure your code is correct you can disable this check with export PLUMED_TYPESAFE_IGNORE=yes\n"
                     "In case this is necessary, please report an issue to developers of PLUMED and of the MD code\n"
                     "See also https://github.com/plumed/plumed2/pull/653";
  return std::string(text);
}

}


