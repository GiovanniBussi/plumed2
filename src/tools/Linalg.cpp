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
#include "Linalg.h"
#include "lapack/lapack.h"

namespace PLMD {
namespace {

constexpr linalg::Backend configuredBackend{
  {plumed_lapack_dsyevr, plumed_lapack_dgesdd, plumed_lapack_dgetrf, plumed_lapack_dgetri},
  {plumed_lapack_ssyevr, plumed_lapack_sgesdd, plumed_lapack_sgetrf, plumed_lapack_sgetri},
#ifdef __PLUMED_HAS_EXTERNAL_LAPACK
  true
#else
  // Bundled xSYEVR can access memory outside the output for a subset of eigenpairs.
  false
#endif
};

}

Linalg::Linalg() : backend(&configuredBackend) {}

const Linalg& Linalg::standalone() {
  static const Linalg instance;
  return instance;
}

}
