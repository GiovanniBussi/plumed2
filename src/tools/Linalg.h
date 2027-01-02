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

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace PLMD {

template <typename T> class Matrix;
class DLLoader;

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
  const char* name;

  template <typename T> const Lapack<T>& routines() const {
    static_assert(std::is_same_v<T,double> || std::is_same_v<T,float>,
                  "LAPACK is supported for float and double");
    if constexpr (std::is_same_v<T,double>) {
      return doublePrecision;
    } else {
      return singlePrecision;
    }
  }
};

}

/// Linear algebra for one PLUMED client or standalone calculation.
class Linalg {
public:
  enum class Preference { automatic, internal };

  /// A standalone client owns its selected backend. Automatic access follows PLUMED_AUTOLOAD.
  explicit Linalg(Preference preference=Preference::automatic);
  /// Select a backend from an explicit extension filename.
  explicit Linalg(const std::string& moduleFile);
  /// For a PLUMED client. The loader must outlive this object.
  Linalg(DLLoader& loader, bool onDemand);
  ~Linalg();

  /// Context-free callers always use the bundled routines.
  static const Linalg& standalone();

  template <typename T> const linalg::Lapack<T>& lapack() const {
    return selectedBackend().routines<T>();
  }

  /// Report the backend, selecting it first if necessary.
  std::string_view backendName() const {
    return selectedBackend().name;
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
  struct Standalone;
  mutable std::atomic<const linalg::Backend*> backend{nullptr};
  mutable std::mutex selectionMutex;
  mutable std::unique_ptr<Standalone> owner;
  DLLoader* const clientLoader;
  const bool onDemand;

  const linalg::Backend& resolveBackend() const;
  const linalg::Backend& selectedBackend() const {
    const auto* selected=backend.load(std::memory_order_acquire);
    return selected ? *selected : resolveBackend();
  }
};

}
#endif
