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
#include "tools/FileTools.h"
#include "tools/GzipBackend.h"

#include <algorithm>
#include <limits>
#include <utility>
#include <zlib.h>

namespace PLMD {
namespace zlib {
namespace {

using gzip::Stream;

class ZlibStream final : public Stream {
  gzFile stream;
public:
  explicit ZlibStream(gzFile stream) noexcept: stream(stream) {}
  ~ZlibStream() override {
    close();
  }
  bool close() noexcept override {
    return !stream || gzclose(std::exchange(stream,nullptr))==Z_OK;
  }
  char* gets(char* buffer,int size) noexcept override {
    return gzgets(stream,buffer,size);
  }
  int read(void* buffer,unsigned size) noexcept override {
    return gzread(stream,buffer,size);
  }
  std::size_t write(const void* buffer,std::size_t size) noexcept override {
    const auto* bytes=static_cast<const char*>(buffer);
    constexpr auto maxChunk=static_cast<std::size_t>(std::numeric_limits<int>::max());
    std::size_t written=0;
    while(written<size) {
      const auto chunk=static_cast<unsigned>(std::min(size-written,maxChunk));
      const int count=gzwrite(stream,bytes+written,chunk);
      if(count<=0) {
        break;
      }
      written+=count;
    }
    return written;
  }
  void seekRelative(std::int64_t offset) noexcept override {
#ifdef Z_LARGE64
    gzseek64(stream,offset,SEEK_CUR);
#else
    gzseek(stream,offset,SEEK_CUR);
#endif
  }
  void flush() noexcept override {
    gzflush(stream,Z_FULL_FLUSH);
  }
  bool hasError() const noexcept override {
    int code=0;
    gzerror(stream,&code);
    return code!=Z_OK && code!=Z_BUF_ERROR;
  }
  void clearError() noexcept override {
    gzclearerr(stream);
  }
};

std::unique_ptr<Stream> open(const std::string& path,const char* mode) {
#ifdef _WIN32
  gzFile stream=gzopen_w(pathFromUTF8(path).c_str(),mode);
#else
  gzFile stream=gzopen(path.c_str(),mode);
#endif
  if(!stream) {
    return nullptr;
  }
  // An allocation failure must still close the native file.
  auto guard=std::unique_ptr<gzFile_s,decltype(&gzclose)>(stream,gzclose);
  auto result=std::make_unique<ZlibStream>(stream);
  guard.release();
  return result;
}

}

const gzip::Registration& registerGzipBackend() {
  static const gzip::Registration registration({open});
  return registration;
}

namespace {
// A dynamically loaded module registers before its loader returns.
[[maybe_unused]] const auto& registered=registerGzipBackend();
}

}
}
