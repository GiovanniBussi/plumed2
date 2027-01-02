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
#ifndef __PLUMED_tools_ChemfilesBackend_h
#define __PLUMED_tools_ChemfilesBackend_h

#include "DLLoader.h"
#include "core/ModuleLoader.h"
#include "core/RegisterBase.h"

#include <memory>
#include <string>
#include <string_view>

namespace PLMD {
class fileParser;
class PDB;

struct ChemfilesOperations {
  std::unique_ptr<fileParser> (*makeTrajectory)(std::string_view);
  void (*readTpr)(PDB&,const std::string&,double);
};

class ChemfilesBackendRegistration {
  RegisterBase<ChemfilesOperations>::ID id;
public:
  explicit ChemfilesBackendRegistration(const ChemfilesOperations& operations);
  ~ChemfilesBackendRegistration();
  ChemfilesBackendRegistration(const ChemfilesBackendRegistration&)=delete;
  ChemfilesBackendRegistration& operator=(const ChemfilesBackendRegistration&)=delete;
};

/// An opened trajectory owns its backend until its fileParser is destroyed.
class ChemfilesBackend {
  ModuleLoader::Lifetime lifetime;
  DLLoader loader;
  const ChemfilesOperations operations;
  ChemfilesOperations resolve(const std::string& context);
public:
  explicit ChemfilesBackend(const std::string& context);
  std::unique_ptr<fileParser> makeTrajectory(std::string_view format) const;
  void readTpr(PDB& pdb,const std::string& file,double scale) const;
};

}

#endif
