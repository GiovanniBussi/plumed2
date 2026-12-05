#define __PLUMED_WRAPPER_IMPLEMENTATION 1
#define __PLUMED_WRAPPER_LINK_RUNTIME 1
#include "plumed/wrapper/Plumed.h"
#include <array>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string>

int main() {
  std::ofstream out("result");
  for(const std::string mode : {"before-natoms","after-natoms","zero-then-natoms","virial-buffer"}) {
    PLMD::Plumed p;
    int precision=sizeof(double),natoms=2,zero=0,step=0;
    double dt=.001,energy=0.;
    p.cmd("setRealPrecision",&precision);
    p.cmd("setLogFile",(mode+".log").c_str());
    if(mode=="before-natoms" || mode=="zero-then-natoms") p.cmd("setNoVirial");
    if(mode=="zero-then-natoms") p.cmd("setNatoms",&zero);
    p.cmd("setNatoms",&natoms);
    if(mode=="after-natoms") p.cmd("setNoVirial");
    p.cmd("setMDEngine","no-virial-regtest");p.cmd("setTimestep",&dt);
    p.cmd("setPlumedDat","plumed.dat");p.cmd("init");
    std::array<double,6> positions{{0,0,0,3,0,0}},forces{};
    std::array<double,2> masses{{1,1}};
    std::array<double,9> box{{10,0,0,0,10,0,0,0,10}},virial{};
    p.cmd("setStep",&step);p.cmd("setMasses",masses.data());
    p.cmd("setPositions",positions.data());p.cmd("setForces",forces.data());
    p.cmd("setEnergy",&energy);p.cmd("setBox",box.data());
    if(mode=="virial-buffer") p.cmd("setVirial",virial.data());
    p.cmd("calc");
    const double expectedVirial=mode=="virial-buffer"?12.:0.;
    if(std::abs(forces[0]-4)>1e-12 || std::abs(forces[3]+4)>1e-12 ||
       std::abs(virial[0]-expectedVirial)>1e-12) {
      throw std::runtime_error("Incorrect independent force/virial control");
    }
    out<<mode<<" "<<forces[0]<<" "<<forces[3]<<" "<<virial[0]<<"\n";
  }
}
