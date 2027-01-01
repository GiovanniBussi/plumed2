/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2026 The plumed team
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
#ifndef __PLUMED_tools_H5TableBackend_h
#define __PLUMED_tools_H5TableBackend_h
// PLUMED_HEADER_ONLY

#include "H5Table.h"
#include "core/ServiceRegister.h"

namespace PLMD {
namespace h5table {

constexpr unsigned long long tarRecord=512;
unsigned tarChecksum(const char* header);
bool validTarHeader(const char* header,unsigned long long& size);
ServiceRegister<Backend>& backendRegister();

}
}

#endif
