/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2025,2026,2027 The plumed team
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
#include "tools/ChemfilesBackend.h"
#include "tools/PDB.h"
#include "tools/Tools.h"
#include "tools/TrajectoryParserBackend.h"

#include <chemfiles.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace PLMD {
namespace chemfiles {
namespace {

/// Any trajectory format read by chemfiles (--itraj). chemfiles guesses the format from the extension
/// of the file (including the compression: .gz, .xz, .bz2), unless it is given (--traj-format).
/// The step, when the file stores it, and the time are passed as for xtc and trr files.
/// Masses and charges are passed only for the formats that store both of them (TPR, LAMMPS Data):
/// for the other formats chemfiles guesses the masses from the atom names and sets the charges to zero
class chemfilesParser final : public fileParser {
  std::string trajectoryFile;
  /// the format given by the user, empty to let chemfiles guess it
  std::string format;
  std::unique_ptr<::chemfiles::Trajectory> trajectory;
  /// the frame whose header was read last
  ::chemfiles::Frame frame;
  long long frameNumber{0};
  long long skippedTrrFrames{0};
  bool isTrr{false};
  bool massesAndCharges{false};
  std::string where() const {
    return "frame "+std::to_string(frameNumber)+" of the trajectory file "+trajectoryFile;
  }
  /// the name of the format (e.g. "XTC"), from the format given by the user or from the extension of the file
  std::string formatName() const {
    if(!format.empty()) {
      // the name is before the compression, as in "XYZ / GZ"
      std::string name=format.substr(0,format.find('/'));
      Tools::trim(name);
      return name;
    }
    std::string fname=trajectoryFile;
    const std::array<std::string,3> compressions{".gz",".xz",".bz2"};
    for(const auto & compression : compressions) {
      if(fname.size()>compression.size() && fname.compare(fname.size()-compression.size(),compression.size(),compression)==0) {
        fname.resize(fname.size()-compression.size());
        break;
      }
    }
    const auto dot=fname.rfind('.');
    if(dot==std::string::npos) {
      return "";
    }
    const std::string extension=fname.substr(dot);
    for(const auto & metadata : ::chemfiles::formats_list()) {
      if(metadata.get().extension && *metadata.get().extension==extension) {
        return metadata.get().name;
      }
    }
    return "";
  }
public:
  explicit chemfilesParser(std::string_view fmt):
    format(fmt) {
  }
  std::optional<std::string> init(std::string_view /*fmt*/,
                                  std::string_view fname) override {
    try {
      trajectoryFile=std::string(fname);
      frameNumber=0;
      skippedTrrFrames=0;
      natoms=-1;
      trajectory=std::make_unique<::chemfiles::Trajectory>(trajectoryFile,'r',format);
      const std::string name=formatName();
      isTrr=(name=="TRR");
      massesAndCharges=(name=="TPR" || name=="LAMMPS Data");
      return std::nullopt;
    } catch(...) {
      return "cannot open the trajectory file "+trajectoryFile+" with chemfiles: "+Tools::concatenateExceptionMessages();
    }
  }
  std::optional<std::string> rewind() override {
    const int nat=natoms;
    auto error=init("",trajectoryFile);
    natoms=nat;
    return error;
  }
  std::optional<std::string> readHeader(RawFrame& raw) override {
    // chemfiles reads the whole frame: it is kept until readAtoms()
    try {
      while(true) {
        if(trajectory->done()) {
          if(skippedTrrFrames>0) {
            if(skippedTrrFrames==frameNumber) {
              return "could not read any frame with positions from the trr file "+trajectoryFile;
            }
            raw.warning="skipped "+std::to_string(skippedTrrFrames)+" trr frames without positions";
          }
          return "EOF";
        }
        ++frameNumber;
        frame=trajectory->read();
        if(!isTrr || frame.get<::chemfiles::Property::BOOL>("has_positions").value_or(true)) {
          break;
        }
        ++skippedTrrFrames;
      }
    } catch(...) {
      return "cannot read "+where()+" with chemfiles: "+Tools::concatenateExceptionMessages();
    }
    const auto n=frame.size();
    if(n==0) {
      return where()+" has no atoms";
    }
    if(natoms>=0 && n!=std::size_t(natoms)) {
      return where()+" has "+std::to_string(n)+" atoms, the first frame has "+std::to_string(natoms);
    }
    if(n>std::size_t(std::numeric_limits<int>::max())) {
      return where()+" has too many atoms";
    }
    natoms=int(n);
    return std::nullopt;
  }
  std::optional<std::string> readAtoms(RawFrame& raw) override {
    try {
      // chemfiles works in A, ps and degrees
      const auto & pos=frame.positions();
      for(int i=0; i<natoms; i++) {
        for(unsigned j=0; j<3; j++) {
          raw.positions[3*i+j]=pos[i][j]/10.;
        }
      }
      if(raw.readBox) {
        const auto matrix=frame.cell().matrix();
        for(unsigned i=0; i<3; i++) {
          for(unsigned j=0; j<3; j++) {
#if CHEMFILES_VERSION_MAJOR==0 && CHEMFILES_VERSION_MINOR<11
            // chemfiles 0.10: the cell vectors are the columns of the matrix
            raw.box[3*i+j]=matrix[j][i]/10.;
#else
            raw.box[3*i+j]=matrix[i][j]/10.;
#endif
          }
        }
      }
#if CHEMFILES_VERSION_MAJOR==0 && CHEMFILES_VERSION_MINOR<11
      // chemfiles 0.10: the step of the simulation for the formats that store it, the index of the frame otherwise
      raw.step=static_cast<long long>(frame.step());
#else
      if(const auto step=frame.get("simulation_step")) {
        if(step->kind()==::chemfiles::Property::DOUBLE) {
          raw.step=std::llround(step->as_double());
        }
      }
#endif
      if(const auto time=frame.get("time")) {
        if(time->kind()==::chemfiles::Property::DOUBLE) {
          raw.time=time->as_double();
        }
      }
      if(massesAndCharges) {
        raw.masses.resize(natoms);
        raw.charges.resize(natoms);
        for(int i=0; i<natoms; i++) {
          raw.masses[i]=frame[i].mass();
          raw.charges[i]=frame[i].charge();
        }
      }
      return std::nullopt;
    } catch(...) {
      return "cannot read "+where()+" with chemfiles: "+Tools::concatenateExceptionMessages();
    }
  }
};

std::unique_ptr<fileParser> makeTrajectory(std::string_view format) {
  return std::make_unique<chemfilesParser>(format);
}

/// chain ids A, B, ... Z, AA, AB, ...
std::string chainName(std::size_t n) {
  std::string s;
  for(n++; n>0; n/=26) {
    n--;
    s.insert(s.begin(),static_cast<char>('A'+n%26));
  }
  return s;
}

}

class TprReader {
public:
  static void read(PDB& pdb,const std::string& file,double scale);
};

void TprReader::read(PDB& pdb,const std::string& file,double scale) {
  // the TPR format was added in chemfiles 0.10.4
  bool hasTpr=false;
  for(const auto & metadata : ::chemfiles::formats_list()) {
    hasTpr=hasTpr || metadata.get().name==std::string("TPR");
  }
  if(!hasTpr) {
    plumed_merror("cannot read the TPR file " + file + ": this needs chemfiles 0.10.4 or later");
  }
  ::chemfiles::Frame frame;
  try {
    ::chemfiles::Trajectory trajectory(file,'r',"TPR");
    frame=trajectory.read();
  } catch(const std::exception & e) {
    plumed_merror("cannot read the TPR file " + file + " with chemfiles: " + e.what());
  }
  const std::size_t natoms=frame.size();
  if(natoms==0) {
    plumed_merror("the TPR file " + file + " has no atoms");
  }
  if(natoms>std::size_t(std::numeric_limits<int>::max())) {
    plumed_merror("the TPR file " + file + " has too many atoms");
  }
  const auto & topology=frame.topology();
  const auto & residues=topology.residues();

  // the residues in the order of their atoms
  std::vector<std::size_t> residueOfAtom(natoms,residues.size());
  for(std::size_t r=0; r<residues.size(); r++) {
    for(const auto a : residues[r]) {
      residueOfAtom[a]=r;
    }
  }
  std::vector<std::size_t> sequence;
  std::vector<std::size_t> position(residues.size(),0);
  for(std::size_t i=0; i<natoms; i++) {
    const std::size_t r=residueOfAtom[i];
    if(r==residues.size()) {
      plumed_merror("the atom " + std::to_string(i+1) + " of the TPR file " + file + " is not in a residue");
    }
    if(sequence.empty() || sequence.back()!=r) {
      position[r]=sequence.size();
      sequence.push_back(r);
    }
  }

  // the chains are the sequences of residues bonded to the next one (protein and nucleic acid chains...):
  // as gmx editconf does, they are named A, B, ... and keep their residue numbers, while the other
  // residues (water, ions...) have no chain and are numbered after the largest residue number of the chains
  std::vector<bool> bondedToNext(sequence.size(),false);
  for(const auto & bond : topology.bonds()) {
    const std::size_t p1=std::min(position[residueOfAtom[bond[0]]],position[residueOfAtom[bond[1]]]);
    const std::size_t p2=std::max(position[residueOfAtom[bond[0]]],position[residueOfAtom[bond[1]]]);
    if(p2==p1+1) {
      bondedToNext[p1]=true;
    }
  }
  std::vector<int> number(sequence.size(),0);
  std::vector<bool> inChain(sequence.size(),false);
  int lastNumber=0;
  for(std::size_t k=0; k<sequence.size(); k++) {
    const auto & res=residues[sequence[k]];
    if(res.id()) {
      const auto id=*res.id();
      if(id<std::numeric_limits<int>::min() || id>std::numeric_limits<int>::max()) {
        plumed_merror("the TPR file " + file + " has the residue number " + std::to_string(id) + ", which is too large");
      }
      number[k]=static_cast<int>(id);
    }
    inChain[k]=bondedToNext[k] || (k>0 && bondedToNext[k-1]);
    if(inChain[k]) {
      lastNumber=std::max(lastNumber,number[k]);
    }
  }
  std::vector<std::string> chainOf(sequence.size()," ");
  std::size_t nchains=0;
  for(std::size_t k=0; k<sequence.size(); k++) {
    if(inChain[k]) {
      chainOf[k]=(k>0 && bondedToNext[k-1] ? chainOf[k-1] : chainName(nchains++));
    } else {
      if(lastNumber==std::numeric_limits<int>::max()) {
        plumed_merror("the TPR file " + file + " has too many residues");
      }
      number[k]=++lastNumber;
    }
  }

  const auto coordinates=frame.positions();
  for(std::size_t i=0; i<natoms; i++) {
    const std::size_t k=position[residueOfAtom[i]];
    const auto & res=residues[sequence[k]];
    const auto & atom=frame[i];
    std::string resname=res.name();
    // as in the columns 18-20 of a PDB file, where short names are right-justified
    if(resname.length()<3) {
      resname=std::string(3-resname.length(),' ')+resname;
    }
    std::string icode;
    const auto ic=res.get<::chemfiles::Property::STRING>("insertion_code");
    if(ic && *ic!=" ") {
      icode=*ic;
    }
    AtomNumber a;
    a.setIndex(i);
    const Vector p(coordinates[i][0],coordinates[i][1],coordinates[i][2]);
    pdb.addAtom(a,atom.name(),resname,number[k],chainOf[k],icode,(atom.atomic_number() ? atom.type() : ""),p*scale,1.0,1.0);
  }
  pdb.block_ends.push_back( pdb.size() );

  // the simulation box, as the CRYST1 record written by gmx editconf
  const auto & cell=frame.cell();
  if(cell.shape()!=::chemfiles::UnitCell::INFINITE) {
    const auto lengths=cell.lengths();
    const auto angles=cell.angles();
    pdb.BoxXYZ=Vector(lengths[0],lengths[1],lengths[2]);
    pdb.BoxXYZ*=scale;
    pdb.BoxABG=Vector(angles[0],angles[1],angles[2]);
    pdb.setBoxFromLengthsAndAngles();
    pdb.spaceGroup="P 1";
  }
}

namespace {
const ChemfilesBackendRegistration registration({makeTrajectory,TprReader::read});
}

}
}
