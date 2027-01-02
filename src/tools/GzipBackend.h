/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2027 The plumed team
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
#ifndef __PLUMED_tools_GzipBackend_h
#define __PLUMED_tools_GzipBackend_h
// PLUMED_HEADER_ONLY

#include "GzipFile.h"
#include "core/RegisterBase.h"

namespace PLMD {
namespace gzip {

/// A provider-owned handle. Stream operations report native I/O failures via
/// their return values and cannot throw across the provider boundary.
class Stream {
public:
  virtual ~Stream() = default;
  virtual bool close() noexcept = 0;
  virtual char* gets(char* buffer,int size) noexcept = 0;
  virtual int read(void* buffer,unsigned size) noexcept = 0;
  virtual std::size_t write(const void* buffer,std::size_t size) noexcept = 0;
  virtual void seekRelative(std::int64_t offset) noexcept = 0;
  virtual void flush() noexcept = 0;
  virtual bool hasError() const noexcept = 0;
  virtual void clearError() noexcept = 0;
};

struct Operations {
  std::unique_ptr<Stream> (*open)(const std::string&,const char*);
};

class Registration {
  RegisterBase<Operations>::ID id;
public:
  explicit Registration(const Operations& operations);
  ~Registration();
  Registration(const Registration&)=delete;
  Registration& operator=(const Registration&)=delete;
};

}
}

#endif
