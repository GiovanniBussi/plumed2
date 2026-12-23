#include "plumed/wrapper/Plumed.h"

int main() {
  PLMD::Plumed p;
  p.cmd("setNatoms",1);
  p.cmd("setTimestep",0.001);
  p.cmd("init");
  p.cmd("readInputLines",
        "a: FIXEDATOM AT=0.1,0,0 SET_MASS=2 SET_CHARGE=-1\n"
        "b: FIXEDATOM AT=0.3,0,0 SET_MASS=3 SET_CHARGE=2\n"
        "m: MASS ATOMS=a,b\n"
        "q: CHARGE ATOMS=a,b\n"
        "PRINT ARG=m,q FILE=colvar FMT=%.1f\n");
  double positions[3]= {}, forces[3]= {}, virial[9]= {};
  const double box[9]= {1,0,0,0,1,0,0,0,1};
  p.cmd("setStep",0);
  p.cmd("setPositions",&positions[0]);
  p.cmd("setForces",&forces[0]);
  p.cmd("setBox",&box[0]);
  p.cmd("setVirial",&virial[0]);
  // All requested properties belong to the virtual atoms.
  p.cmd("calc");
}
