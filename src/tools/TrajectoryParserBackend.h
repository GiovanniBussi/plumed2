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
#ifndef __PLUMED_tools_TrajectoryParserBackend_h
#define __PLUMED_tools_TrajectoryParserBackend_h
// PLUMED_HEADER_ONLY

#include <array>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace PLMD {

/// A frame as read by a fileParser, in double precision and in nm and ps.
/// TrajectoryParser copies it to the buffers of the caller.
struct RawFrame {
  /// input of readAtoms(): see TrajectoryFrame::readBox
  bool readBox=true;
  /// output: the step stored in the file. Set by readHeader() (dlp4) or by readAtoms() (xtc, trr)
  std::optional<long long> step;
  /// output of readHeader(): the time step stored in the file (dlp4)
  std::optional<double> timestep;
  /// output of readAtoms(): the time of the frame stored in the file (xtc, trr)
  std::optional<double> time;
  /// output of readAtoms(): 3*natoms values, set to the size before the call
  std::vector<double> positions;
  /// output of readAtoms(): the cell vectors, one per row (zero if the file has no box)
  std::array<double,9> box{};
  /// output of readHeader() or readAtoms(): warning to report at EOF
  std::optional<std::string> warning;
  /// output of readAtoms(): natoms values if the file stores masses and charges, empty otherwise
  std::vector<double> masses;
  /// output of readAtoms(): as masses
  std::vector<double> charges;
};

class fileParser {
protected:
  int natoms {-1};
public:
  virtual ~fileParser()=default;
  int nOfAtoms() const {
    return natoms;
  }
  virtual std::optional<std::string> init(std::string_view fmt,
                                          std::string_view fname)=0;
  virtual std::optional<std::string> init(FILE* /*fileHandle*/) {
    return "this trajectory format cannot be read from standard input";
  };
  /// Read the header of the next frame and set natoms
  virtual std::optional<std::string> readHeader(RawFrame& raw)=0;
  /// Read the atoms of the frame whose header was read last
  virtual std::optional<std::string> readAtoms(RawFrame& raw)=0;
  virtual std::optional<std::string> rewind() {
    return "rewind not (yet) implemented for this kind of trajectory file";
  }
};

}

#endif
