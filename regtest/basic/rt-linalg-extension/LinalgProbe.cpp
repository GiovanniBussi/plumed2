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
#include "core/ActionRegister.h"
#include "core/ActionSetup.h"
#include "core/PlumedMain.h"
#include "tools/DLLoader.h"
#include "tools/Matrix.h"
#include <cmath>

namespace PLMD {
namespace {

class LinalgProbe : public ActionSetup {
public:
  explicit LinalgProbe(const ActionOptions& options);
  static void registerKeywords(Keywords& keys);
};

PLUMED_REGISTER_ACTION(LinalgProbe,"LINALG_PROBE")

void LinalgProbe::registerKeywords(Keywords& keys) {
  ActionSetup::registerKeywords(keys);
  keys.add("compulsory","BACKEND","name of the expected linear algebra backend");
  keys.add("optional","SNAPSHOT","extension filename for the standalone lifetime check");
}

LinalgProbe::LinalgProbe(const ActionOptions& options):
  Action(options), ActionSetup(options) {
  std::string expected;
  parse("BACKEND",expected);
  std::string snapshot;
  parse("SNAPSHOT",snapshot);
  checkRead();

  Matrix<double> a(2,2), vectors;
  a=0;
  a(0,0)=2;
  a(1,1)=3;
  std::vector<double> values;
  if(plumed.linalg.diagMatRange(a,1,1,values,vectors)!=0 || std::abs(values[1]-3)>1e-12) {
    error("partial eigendecomposition failed");
  }
  if(plumed.linalg.backendName()!=expected) {
    error("expected "+expected+", selected "+std::string(plumed.linalg.backendName()));
  }
  if(Linalg::standalone().backendName()!="internal") {
    error("legacy linear algebra must use the bundled provider");
  }
  if(!snapshot.empty()) {
    Linalg standalone;
    {
      DLLoader source;
      source.load(snapshot);
      const ModuleLoader::Context context(source);
      if(standalone.backendName()!="openblas") {
        error("standalone client could not see the provider in the loader snapshot");
      }
    }
    if(standalone.diagMatRange(a,1,1,values,vectors)!=0 || std::abs(values[1]-3)>1e-12) {
      error("standalone client did not retain the provider from the loader snapshot");
    }
  }
}

}
}
