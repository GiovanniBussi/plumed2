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
#include "plumed/tools/Matrix.h"
#include "plumed/tools/Tensor.h"
#include <cmath>
#include <fstream>
#include <limits>

using namespace PLMD;

template <class T>
void checkNumerics(const Linalg& linalg) {
  const T tolerance=256*std::numeric_limits<T>::epsilon();
  const auto near=[&](T actual, T expected) {
    plumed_massert(std::abs(actual-expected)<tolerance, "unexpected numerical result");
  };

  Matrix<T> symmetric(3,3);
  symmetric=0;
  symmetric(0,0)=symmetric(1,1)=2;
  symmetric(0,1)=symmetric(1,0)=1;
  symmetric(2,2)=7;
  Matrix<T> vectors, legacyVectors;
  std::vector<T> values, legacyValues;
  plumed_assert(linalg.diagMatRange(symmetric,1,1,values,vectors)==0);
  plumed_assert(diagMat(symmetric,legacyValues,legacyVectors)==0);
  near(values[1],T(3));
  near(values[1],legacyValues[1]);
  near(vectors(1,0),std::sqrt(T(0.5)));
  near(vectors(1,1),vectors(1,0));
  near(vectors(1,2),T(0));

  // A repeated eigenvalue does not select a unique basis. Check the
  // eigenpair residual and orthogonality instead.
  symmetric(2,2)=3;
  plumed_assert(linalg.diagMat(symmetric,values,vectors)==0);
  near(values[0],T(1));
  near(values[1],T(3));
  near(values[2],T(3));
  for(unsigned i=0; i<3; ++i) {
    for(unsigned j=0; j<3; ++j) {
      T av=0;
      T dot=0;
      for(unsigned k=0; k<3; ++k) {
        av+=symmetric(j,k)*vectors(i,k);
        dot+=vectors(i,k)*vectors(j,k);
      }
      near(av,values[i]*vectors(i,j));
      near(dot,i==j ? T(1) : T(0));
    }
  }

  TensorTyped<T,3,3> fixed;
  for(unsigned i=0; i<3; ++i) {
    for(unsigned j=0; j<3; ++j) {
      fixed(i,j)=symmetric(i,j);
    }
  }
  VectorTyped<T,1> lowest;
  TensorTyped<T,1,3> fixedVector;
  diagMatSym(fixed,lowest,fixedVector);
  near(lowest[0],T(1));
  near(fixedVector(0,0),std::sqrt(T(0.5)));
  near(fixedVector(0,1),-fixedVector(0,0));
  near(fixedVector(0,2),T(0));

  Matrix<T> rectangular(3,2), inverse;
  rectangular=0;
  rectangular(0,0)=2;
  rectangular(1,1)=4;
  plumed_assert(linalg.pseudoInvert(rectangular,inverse)==0);
  plumed_assert(inverse.nrows()==2 && inverse.ncols()==3);
  near(inverse(0,0),T(0.5));
  near(inverse(1,1),T(0.25));
  near(inverse(0,2),T(0));

  Matrix<T> nonsymmetric(2,2);
  nonsymmetric(0,0)=2;
  nonsymmetric(0,1)=2;
  nonsymmetric(1,0)=0;
  nonsymmetric(1,1)=4;
  plumed_assert(linalg.invert(nonsymmetric,inverse)==0);
  near(inverse(0,0),T(0.5));
  near(inverse(0,1),T(-0.25));
  near(inverse(1,0),T(0));
  near(inverse(1,1),T(0.25));
  nonsymmetric(1,1)=0;
  plumed_assert(linalg.invert(nonsymmetric,inverse)>0);

  T logdetResult=0;
  plumed_assert(linalg.logdet(symmetric,logdetResult)==0);
  near(logdetResult,std::log(T(9)));
}

int main() {
  Linalg explicitLinalg;
  checkNumerics<double>(explicitLinalg);
  checkNumerics<float>(explicitLinalg);
  std::ofstream("output")<<"linear algebra checks passed\n";
}
