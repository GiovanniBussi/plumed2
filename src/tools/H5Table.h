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
#ifndef __PLUMED_tools_H5Table_h
#define __PLUMED_tools_H5Table_h
// PLUMED_HEADER_ONLY (the shared helpers are in H5TableInterface.cpp)

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace PLMD {
class PlumedMain;

/// (not "h5": libraries such as ITensor use a global namespace h5)
namespace h5table {

/**
\ingroup TOOLBOX
Tables of fields (the files written with OFile::printField) stored in HDF5 files.

Simulations write them as archives of tables (`.hpa`, see below); a single HDF5 file (`.h5`)
is read, and written only from scratch (by h5convert), never appended to: HDF5 updates it in place,
so that an interrupted run could damage it. Requires libhdf5 (`./configure --enable-libhdf5`).
Layout of a table, version 1:
- the root group has the attribute `plumed_format` = "plumed-table" and `plumed_format_version` = 1;
- the table is made of blocks, `block_0`, `block_1`, ...: a new block starts when the fields
  change (where a text file would print a new `#! FIELDS` header), i.e. when the names or the
  types of the columns or the values of the constant fields change;
- every column of a block is a 1-D dataset with the name of the field (doubles,
  64-bit integers, or strings), in the order given by the attribute `plumed_columns` of the block
  (names separated by spaces);
- the constant fields (`#! SET` in text files) are attributes of the block, listed in order in
  the attribute `plumed_constants`.
Values are stored with full precision, whatever FMT says.

The reader (Reader) presents the table as the lines of the equivalent text file, with the numbers
written with all their digits, so that everything that reads text files (IFile) reads HDF5 files too.

A file whose name ends with `.hpa` (also `.h5.tar`) is an archive of tables: an uncompressed POSIX (ustar) TAR file
whose members (`batch_00000001.h5`, ...) are complete tables with the layout above, and nothing else
(no metadata in the TAR headers). Rows are buffered and every flush (or every 4096 rows, or a change of
the fields) appends a new member at the end of the file: its data, synchronized to the disk behind a
header of zeros, then its header, synchronized too. The members already written are never modified
(but by trimming at a restart). An interruption can only leave a last member not published, or with
its header written in part: the readers ignore it and the writer removes it when it appends to the
archive. The table is the concatenation of the members, where consecutive blocks with the same
signature are the same block. Unlike a single HDF5 file (which HDF5 updates in place, and keeps locked
while it is written), an archive can be read while it is written, and what has been flushed survives
an interruption. Existing files are recognized by their content (an archive before an HDF5 file:
HDF5 would read an archive as its first member).
*/

/// True if the file is an HDF5 table (by its extension, .h5) or an archive of tables (.hpa or .h5.tar):
/// for the files that are written
bool isH5(const std::string& path);

/// True if the file is an archive of tables: by its content if it exists, otherwise by its extension (.hpa or .h5.tar)
bool isArchive(const std::string& path);

/// True if the name of the file ends with .hpa or .h5.tar
bool isArchiveName(const std::string& path);

/// True if the file is an HDF5 table or an archive, by its extension or by its content: for the files that are read
bool isTable(const std::string& path);

/// A value of a field
struct Value {
  enum Type {Double,Int,String};
  Type type=String;
  double d=0.0;
  long long i=0;
  std::string s;
  /// the value as written in a text file, with all the digits for the numbers
  std::string text() const;
  bool operator==(const Value& v) const;
};

/// A field: name and value
struct Field {
  std::string name;
  Value value;
};

/// Writes a table: rows are buffered and written in chunks (flush() writes them all)
class Writer {
public:
  virtual ~Writer() = default;
/// Add a row with these fields and constants (a new block starts if they changed)
  virtual void addRow(const std::vector<Field>& fields,const std::vector<Field>& constants) = 0;
/// Write the buffered rows and flush the file
  virtual void flush() = 0;
};

/// Reads a table as the lines of the equivalent text file
class Reader {
public:
  virtual ~Reader() = default;
/// The next line; false at the end of the table
  virtual bool getline(std::string& line) = 0;
};

struct Backend {
  std::unique_ptr<Reader> (*read)(const std::string&);
  std::unique_ptr<Writer> (*write)(const std::string&,bool,std::size_t);
  void (*copy)(const std::string&,const std::string&,std::size_t);
  unsigned long long (*trimArchive)(const std::string&,double,const std::string&,bool&,bool&);
};

/// Find the table backend on first use. PlumedMain owns the module and must
/// outlive all readers and writers created from the backend.
const Backend& getBackend(PlumedMain& plumed,const std::string& path);

}
}

#endif
