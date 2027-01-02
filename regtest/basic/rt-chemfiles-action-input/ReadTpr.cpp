#include "cltools/CLTool.h"
#include "config/Config.h"
#include "core/ActionRegister.h"
#include "core/ActionSetup.h"
#include "core/CLToolRegister.h"
#include "core/ModuleLoader.h"
#include "tools/DLLoader.h"
#include "tools/PDB.h"
#include "tools/TrajectoryParser.h"

#include <algorithm>

namespace PLMD {
namespace {

// Model a source-loaded action that uses the public PDB API without having
// a PLUMED client attached to either PDB object.
class ReadTprForTest : public ActionSetup {
  PDB reference;
  PDB structure;
public:
  explicit ReadTprForTest(const ActionOptions& options): Action(options), ActionSetup(options) {
    plumed_massert(reference.read("conf.pdb",false,0.1),"missing PDB fixture");
    plumed_massert(structure.read("topol.tpr",false,0.1),"missing TPR fixture");
    plumed_massert(structure.size()==reference.size(),"different number of atoms");
    const auto atom=structure.getAtomNumbers().front();
    plumed_massert(structure.getAtomName(atom)==reference.getAtomName(atom),"different atom name");
    plumed_massert(structure.getChainID(atom)==reference.getChainID(atom),"different chain");
    plumed_massert(structure.getResidueNumber(atom)==reference.getResidueNumber(atom),"different residue number");
    plumed_massert(structure.getElement(atom)=="C","missing carbon element");
    const auto delta=structure.getPositions().front()-reference.getPositions().front();
    plumed_massert(delta.modulo2()<1e-6,"different scaled coordinates");
    plumed_massert((structure.getBoxAxs()-reference.getBoxAxs()).modulo2()<1e-6,"different scaled box");
    checkRead();
  }
};

PLUMED_REGISTER_ACTION(ReadTprForTest,"READ_TPR_FOR_TEST")

class CheckTrajectoryLifetime : public CLTool {
public:
  explicit CheckTrajectoryLifetime(const CLToolOptions& options): CLTool(options) {
    inputdata=inputType::commandline;
  }
  std::string description() const override {
    return "test that a trajectory keeps its backend after a module snapshot is destroyed";
  }
  int main(FILE*,FILE*,Communicator&) override {
    const auto modules=config::getBuiltInModules();
    const bool builtin=std::find(modules.begin(),modules.end(),"chemfiles")!=modules.end();
    for(int repeat=0; repeat<2; ++repeat) {
      TrajectoryParser parser;
      {
        ModuleLoader::Lifetime lifetime;
        DLLoader loader;
        ModuleLoader::load("chemfiles",loader);
        // The default context exposes the module without lending its loader.
        const ModuleLoader::Context context(loader);
        plumed_massert(!ModuleLoader::Context::loader(),"the snapshot borrowed a loader");
        const auto failure=parser.init("traj","trajectory.xyz");
        plumed_massert(!failure,failure.value_or(""));
      }

      // The parser still uses the selected backend after that loader died.
      TrajectoryFrame<double> frame;
      auto failure=parser.readHeader(frame);
      plumed_massert(!failure,failure.value_or(""));
      std::vector<double> positions(3*parser.nOfAtoms());
      frame.positions=positions.data();
      failure=parser.readAtoms(frame);
      plumed_massert(!failure,failure.value_or(""));
      failure=parser.rewind();
      plumed_massert(!failure,failure.value_or(""));

      if(!builtin) {
        // The extra handle keeps the first parser alive without giving a
        // different parser access to the private registration.
        TrajectoryParser other;
        failure=other.init("traj","trajectory.xyz");
        plumed_massert(failure && failure->find("requires the chemfiles module")!=std::string::npos,
                       "a second parser inherited the first parser's private handle");
      }

      // Replace the extension parser before releasing its library handle.
      failure=parser.init("xyz","trajectory.xyz");
      plumed_massert(!failure,failure.value_or(""));
      failure=parser.readHeader(frame);
      plumed_massert(!failure,failure.value_or(""));
    }
    return 0;
  }
};

PLUMED_REGISTER_CLTOOL(CheckTrajectoryLifetime,"check_chemfiles_lifetime")

}
}
