#include "core/ActionPilot.h"
#include "core/ActionRegister.h"
#include "core/ModuleLoader.h"
#include "core/PlumedMain.h"
#include "tools/File.h"
#include "tools/DLLoader.h"

#include <string>

namespace PLMD {
namespace {

class GzipProbe final : public ActionPilot {
  OFile initFile;
  std::string snapshotLibrary;
public:
  explicit GzipProbe(const ActionOptions& options):
    Action(options), ActionPilot(options) {
    bool expectLoad=false;
    parseFlag("EXPECT_LOAD",expectLoad);
    parse("SNAPSHOT_LIBRARY",snapshotLibrary);
    checkRead();
    if(!snapshotLibrary.empty()) {
      return;
    }
    const auto loaded=plumed.getLoadedLibraryHandles().size();
    {
      OFile text;
      text.link(*this);
      text.open("plain.txt");
      text.printf("text\n");
    }
    plumed_assert(plumed.getLoadedLibraryHandles().size()==loaded);
    initFile.open("init.gz");
    initFile.printf("init\n");
    if(expectLoad) {
      // The unlinked file must use the active client's constructor context.
      plumed_assert(plumed.getLoadedLibraryHandles().size()>loaded);
    }
  }

  static void registerKeywords(Keywords& keys) {
    Action::registerKeywords(keys);
    ActionPilot::registerKeywords(keys);
    keys.add("compulsory","STRIDE","1","frequency for running this action");
    keys.addFlag("EXPECT_LOAD",false,"check that gzip open loads the provider into the client");
    keys.add("optional","SNAPSHOT_LIBRARY","the provider exposed through a temporary context snapshot");
  }

  void calculate() override {
    if(!snapshotLibrary.empty()) {
      OFile file;
      {
        DLLoader loader;
        loader.load(snapshotLibrary);
        const ModuleLoader::Context snapshot(loader);
        file.open("snapshot.gz");
      }
      file.printf("retained after snapshot\n");
      return;
    }
    initFile.printf("calculate\n");
    // Implicit constructor context is no longer active at this point.
    OFile calculateFile;
    calculateFile.open("calculate.gz");
    calculateFile.printf("standalone\n");
  }

  void apply() override {}
};

PLUMED_REGISTER_ACTION(GzipProbe,"ZLIB_REGRESSION_PROBE")

}
}
