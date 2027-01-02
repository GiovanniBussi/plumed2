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
#ifndef __PLUMED_tools_GzipFile_h
#define __PLUMED_tools_GzipFile_h

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace PLMD {
class PlumedMain;

namespace gzip {
struct Operations;
class Stream;

/// A gzip stream with the selected provider retained until the stream is closed.
/// Construction resolves the provider without opening or modifying any file.
class File {
  struct Standalone;
  std::unique_ptr<Standalone> standalone;
  const Operations& operations;
  std::unique_ptr<Stream> stream;
  const Operations& resolve(const std::string& path,PlumedMain* plumed);
public:
  explicit File(const std::string& path,PlumedMain* plumed=nullptr);
  ~File();
  File(const File&)=delete;
  File& operator=(const File&)=delete;

  bool open(const std::string& path,const char* mode);
  bool isOpen() const noexcept;
  /// Close the current stream, keeping its provider available for a reopen.
  bool close() noexcept;
  char* gets(char* buffer,int size) noexcept;
  int read(void* buffer,unsigned size) noexcept;
  std::size_t write(const void* buffer,std::size_t size) noexcept;
  void seekRelative(std::int64_t offset) noexcept;
  void flush() noexcept;
  bool hasError() const noexcept;
  void clearError() noexcept;
};
}
}

#endif
