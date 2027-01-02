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
#ifndef __PLUMED_tools_Linalg_h
#define __PLUMED_tools_Linalg_h

#include <type_traits>
#include <vector>

namespace PLMD {

template <typename T> class Matrix;

namespace linalg {

/// The LP64 LAPACK operations used by PLUMED, in both supported precisions.
template <typename T> struct Lapack {
  void (*syevr)(const char* jobz, const char* range, const char* uplo, int* n,
                T* a, int* lda, T* vl, T* vu, int* il, int* iu, T* abstol,
                int* m, T* w, T* z, int* ldz, int* isuppz, T* work, int* lwork,
                int* iwork, int* liwork, int* info);
  void (*gesdd)(const char* jobz, int* m, int* n, T* a, int* lda, T* s, T* u,
                int* ldu, T* vt, int* ldvt, T* work, int* lwork, int* iwork, int* info);
  void (*getrf)(int* m, int* n, T* a, int* lda, int* ipiv, int* info);
  void (*getri)(int* n, T* a, int* lda, int* ipiv, T* work, int* lwork, int* info);
};

struct Backend {
  Lapack<double> doublePrecision;
  Lapack<float> singlePrecision;
  bool partialEigenpairs;
};

}

/// Linear algebra for one PLUMED client or standalone calculation.
class Linalg {
public:
  Linalg();

  /// Backend for the context-free matrix API.
  static const Linalg& standalone();

  template <typename T> const linalg::Lapack<T>& lapack() const {
    static_assert(std::is_same_v<T,double> || std::is_same_v<T,float>,
                  "LAPACK is supported for float and double");
    if constexpr (std::is_same_v<T,double>) {
      return backend->doublePrecision;
    } else {
      return backend->singlePrecision;
    }
  }

  bool supportsPartialEigenpairs() const {
    return backend->partialEigenpairs;
  }

  /// Eigenvectors are stored as rows in ascending eigenvalue order.
  template <typename T> int diagMat(const Matrix<T>&, std::vector<T>&, Matrix<T>&) const;
  /// Compute eigenpairs first through last, using zero-based indices.
  template <typename T> int diagMatRange(const Matrix<T>&, unsigned first, unsigned last,
                                         std::vector<T>&, Matrix<T>&) const;
  template <typename T> int pseudoInvert(const Matrix<T>&, Matrix<T>&) const;
  template <typename T> int invert(const Matrix<T>&, Matrix<T>&) const;
  template <typename T> int logdet(const Matrix<T>&, T&) const;

private:
  const linalg::Backend* backend;
};

}
#endif
