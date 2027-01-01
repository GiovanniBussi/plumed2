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
#include "H5TableBackend.h"
#include "Tools.h"
#include "FileTools.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace PLMD {
namespace h5table {

unsigned tarChecksum(const char* h) {
  unsigned sum=0;
  for(unsigned k=0; k<tarRecord; k++) {
    sum+= (k>=148 && k<156) ? static_cast<unsigned>(' ') : static_cast<unsigned char>(h[k]);
  }
  return sum;
}

namespace {

bool getOctal(const char* p,unsigned n,unsigned long long& v) {
  v=0;
  unsigned k=0;
  while(k<n && p[k]==' ') {
    k++;
  }
  const unsigned first=k;
  for(; k<n && p[k]>='0' && p[k]<='7'; k++) {
    v=v*8+(p[k]-'0');
  }
  if(k==first) {
    return false;
  }
  for(; k<n; k++) {
    if(p[k]!=' ' && p[k]!='\0') {
      return false;
    }
  }
  return true;
}

}

/// a valid ustar header, and the size of its entry
/// (POSIX ustar, pax and GNU formats; the size in octal, or in base 256 as GNU tar writes large sizes)
bool validTarHeader(const char* h,unsigned long long& size) {
  unsigned long long sum=0;
  if(std::memcmp(h+257,"ustar",5)!=0 || !getOctal(h+148,8,sum) || sum!=tarChecksum(h)) {
    return false;
  }
  if(static_cast<unsigned char>(h[124])&0x80) {
    size=0;
    for(unsigned k=125; k<136; k++) {
      if(size>>56) {
        return false;
      }
      size=(size<<8)|static_cast<unsigned char>(h[k]);
    }
    return (static_cast<unsigned char>(h[124])&0x7f)==0;
  }
  return getOctal(h+124,12,size);
}

namespace {

bool hasArchiveExtension(const std::string& path) {
  return Tools::extension(path)=="hpa" ||
         (path.size()>7 && path.compare(path.size()-7,7,".h5.tar")==0);
}

enum class Content {Unknown,HDF5,Archive};

/// what an existing file contains, from its first bytes
Content sniff(const std::string& path) {
  // (opened with fopenUTF8, as all the files that PLUMED opens)
  unique_FILE in(fopenUTF8(path,"rb"));
  if(!in) {
    return Content::Unknown;
  }
  char h[tarRecord]= {};
  const auto n=std::fread(h,1,tarRecord,in.get());
  static const char signature[8]= {'\x89','H','D','F','\r','\n','\x1a','\n'};
  if(n>=8 && std::memcmp(h,signature,8)==0) {
    return Content::HDF5;
  }
  unsigned long long size=0;
  if(n==tarRecord && validTarHeader(h,size)) {
    return Content::Archive;
  }
  return Content::Unknown;
}

}

bool isArchive(const std::string& path) {
  // by content: HDF5 would read an archive as its first member (it looks for its
  // signature also at byte 512), so an archive is recognized before an HDF5 file
  switch(sniff(path)) {
  case Content::Archive:
    return true;
  case Content::HDF5:
    return false;
  default:
    return hasArchiveExtension(path);
  }
}

bool isArchiveName(const std::string& path) {
  return hasArchiveExtension(path);
}

bool isH5(const std::string& path) {
  return Tools::extension(path)=="h5" || hasArchiveExtension(path);
}

bool isTable(const std::string& path) {
  return isH5(path) || sniff(path)!=Content::Unknown;
}

std::string Value::text() const {
  if(type==String) {
    return s;
  }
  if(type==Int) {
    return std::to_string(i);
  }
  if(std::isnan(d)) {
    return "nan";
  }
  if(std::isinf(d)) {
    return d>0 ? "inf" : "-inf";
  }
  char buf[64];
  std::snprintf(buf,sizeof(buf),"%.17g",d);
  return buf;
}

bool Value::operator==(const Value& v) const {
  if(type!=v.type) {
    return false;
  }
  if(type==String) {
    return s==v.s;
  }
  if(type==Int) {
    return i==v.i;
  }
  return d==v.d || (std::isnan(d) && std::isnan(v.d));
}

ServiceRegister<Backend>& backendRegister() {
  static ServiceRegister<Backend> instance;
  return instance;
}

namespace {
// Initialize before any thread can enter the module registration lock.
const auto& registeredBackends=backendRegister();
}

const Backend& getBackend(PlumedMain& plumed,const std::string& path) {
  if(const auto factory=registeredBackends.resolve(plumed,"hdf5")) {
    return factory();
  }
  plumed_merror("file "+path+": HDF5 table support requires the hdf5 module. "
                "Install plumed-ext-hdf5 or build PLUMED with libhdf5. "
                "With PLUMED_AUTOLOAD=0, use LOAD MODULE=hdf5 or --load-module=hdf5.");
}

}
}
