/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2013-2026 The plumed team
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
#include "core/ActionShortcut.h"
#include "core/ActionRegister.h"
#include "core/PlumedMain.h"
#include "core/ActionSet.h"
#include "core/Group.h"
#include "AdjacencyMatrixBase.h"

//+PLUMEDOC MATRIX CONTACT_MATRIX
/*
Adjacency matrix in which two atoms are adjacent if they are within a certain cutoff.

As discussed in the section of the manual on \ref contactmatrix a useful tool for developing complex collective variables is the notion of the
so called adjacency matrix.  An adjacency matrix is an \f$N \times N\f$ matrix in which the \f$i\f$th, \f$j\f$th element tells you whether
or not the \f$i\f$th and \f$j\f$th atoms/molecules from a set of \f$N\f$ atoms/molecules are adjacent or not.  These matrices can then be further
analyzed using a number of other algorithms as is detailed in \cite tribello-clustering.

For this action the elements of the contact matrix are calculated using:

\f[
 a_{ij} = \sigma( |\mathbf{r}_{ij}| )
\f]

where \f$|\mathbf{r}_{ij}|\f$ is the magnitude of the vector connecting atoms \f$i\f$ and \f$j\f$ and where \f$\sigma\f$ is a \ref switchingfunction.

\par Examples

The input shown below calculates a \f$6 \times 6\f$ matrix whose elements are equal to one if atom \f$i\f$ and atom \f$j\f$ are within 0.3 nm
of each other and which is zero otherwise.  The columns in this matrix are then summed so as to give the coordination number for each atom.
The final quantity output in the colvar file is thus the average coordination number.

\plumedfile
mat: CONTACT_MATRIX ATOMS=1-6 SWITCH={EXP D_0=0.2 R_0=0.1 D_MAX=0.66}
COLUMNSUMS MATRIX=mat MEAN LABEL=csums
PRINT ARG=csums.* FILE=colvar
\endplumedfile

*/
//+ENDPLUMEDOC

namespace PLMD {
namespace adjmat {

class ContactMatrixShortcut : public ActionShortcut {
public:
  static void registerKeywords(Keywords& keys);
  explicit ContactMatrixShortcut(const ActionOptions&);
};

PLUMED_REGISTER_ACTION(ContactMatrixShortcut,"CONTACT_MATRIX")

void ContactMatrixShortcut::registerKeywords(Keywords& keys) {
  AdjacencyMatrixBase::registerKeywords( keys );
  keys.remove("GROUP");
  keys.add("numbered","GROUP","specifies the list of atoms that should be assumed indistinguishable");
  keys.add("compulsory","NN","6","The n parameter of the switching function ");
  keys.add("compulsory","MM","0","The m parameter of the switching function; 0 implies 2*NN");
  keys.add("compulsory","D_0","0.0","The d_0 parameter of the switching function");
  keys.add("compulsory","R_0","The r_0 parameter of the switching function");
  keys.add("numbered","SWITCH","specify the switching function to use between two sets of indistinguishable atoms");
  keys.addActionNameSuffix("_PROPER");
  keys.needsAction("TRANSPOSE");
  keys.needsAction("CONCATENATE");
}

ContactMatrixShortcut::ContactMatrixShortcut(const ActionOptions& ao):
  Action(ao),
  ActionShortcut(ao) {
  std::vector<std::string> grp_str;
  std::string atomsstr="";
  std::vector<std::string> atomsvec;
  parseVector("ATOMS",atomsvec);
  if( atomsvec.size()>0 )  {
    for(unsigned i=0; i<atomsvec.size(); ++i) {
      Group* gg = plumed.getActionSet().selectWithLabel<Group*>( atomsvec[i] );
      if( gg ) {
        grp_str.push_back( atomsvec[i] );
      }
    }
    if( grp_str.size()!=atomsvec.size() ) {
      grp_str.resize(0);
      std::vector<std::string> expanded;
      expandAtomList("ATOMS",atomsvec,expanded);
      atomsvec.swap(expanded);
      atomsstr = " ATOMS=" + atomsvec[0];
      for(unsigned i=1; i<atomsvec.size(); ++i) {
        atomsstr += "," + atomsvec[i];
      }
    }
  } else {
    // Remove the unnumbered form before asking for numbered vectors: the
    // numbered-vector parser treats an unnumbered GROUP as malformed GROUP1.
    std::string ordinary;
    parse("GROUP",ordinary);
    if(!ordinary.empty()) {
      atomsstr = " GROUP={" + ordinary + "}";
    }
    for(unsigned i=1;; ++i) {
      std::vector<std::string> input, expanded;
      if(!parseNumberedVector("GROUP",i,input)) {
        break;
      }
      std::string number;
      Tools::convert(i,number);
      expandAtomList("GROUP" + number,input,expanded);
      std::string grp_inpt;
      for(const auto& atom : expanded) {
        if(!grp_inpt.empty()) {
          grp_inpt += ",";
        }
        grp_inpt += atom;
      }
      grp_str.push_back(grp_inpt);
    }
    if(!ordinary.empty() && !grp_str.empty()) {
      error("use GROUP or numbered GROUP keywords, not both");
    }
  }
  if( grp_str.size()>9 ) {
    error("cannot handle more than 9 groups");
  }
  if( grp_str.size()==0 )  {
    readInputLine( getShortcutLabel() + ": CONTACT_MATRIX_PROPER " + atomsstr + " " + convertInputLineToString() );
    return;
  }

  bool nopbc, components;
  parseFlag("NOPBC",nopbc);
  parseFlag("COMPONENTS",components);
  std::string options = nopbc ? " NOPBC" : "";
  if( components ) {
    options += " COMPONENTS";
  }
  std::vector<std::string> componentsToJoin{""};
  if( components ) {
    componentsToJoin = {"w","x","y","z"};
  }
  std::vector<std::vector<std::string>> blocks(grp_str.size(), std::vector<std::string>(grp_str.size()));
  for(unsigned i=0; i<grp_str.size(); ++i) {
    std::string sw, num;
    Tools::convert(i+1,num);
    parseNumbered("SWITCH", (i+1)*11, sw);
    if( sw.empty() ) {
      error("missing SWITCH" + num + num + " keyword");
    }
    blocks[i][i] = getShortcutLabel() + num + num;
    readInputLine(blocks[i][i] + ": CONTACT_MATRIX_PROPER GROUP=" + grp_str[i] + " SWITCH={" + sw + "}" + options);
    for(unsigned j=0; j<i; ++j) {
      std::string jnum;
      Tools::convert(j+1,jnum);
      sw.clear();
      parseNumbered("SWITCH", (j+1)*10 + i+1, sw);
      if( sw.empty() ) {
        error("missing SWITCH" + jnum + num + " keyword");
      }
      blocks[j][i] = getShortcutLabel() + jnum + num;
      blocks[i][j] = getShortcutLabel() + num + jnum;
      readInputLine(blocks[j][i] + ": CONTACT_MATRIX_PROPER GROUPA=" + grp_str[j] + " GROUPB=" + grp_str[i] + " SWITCH={" + sw + "}" + options);
      if( components ) {
        // The displacement components change sign when the groups are reversed.
        readInputLine(blocks[i][j] + ": CONTACT_MATRIX_PROPER GROUPA=" + grp_str[i] + " GROUPB=" + grp_str[j] + " SWITCH={" + sw + "}" + options);
      } else {
        readInputLine(blocks[i][j] + ": TRANSPOSE ARG=" + blocks[j][i]);
      }
    }
  }
  for(const auto& component : componentsToJoin) {
    std::string suffix, sourceSuffix;
    if( !component.empty() ) {
      suffix = "_" + component;
      sourceSuffix = "." + component;
    }
    std::string join = getShortcutLabel() + suffix + ": CONCATENATE";
    for(unsigned i=0; i<grp_str.size(); ++i) {
      for(unsigned j=0; j<grp_str.size(); ++j) {
        std::string number;
        Tools::convert((i+1)*10+j+1, number);
        join += " MATRIX" + number + "=" + blocks[i][j] + sourceSuffix;
      }
    }
    readInputLine(join);
  }
}

}
}
