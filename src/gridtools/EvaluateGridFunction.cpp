/* +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2015-2026 The plumed team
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
#include "EvaluateGridFunction.h"
#include "core/PlumedMain.h"
#include "core/ActionSet.h"

namespace PLMD {
namespace gridtools {

void EvaluateGridFunction::registerKeywords( Keywords& keys ) {
  keys.add("compulsory","INTERPOLATION_TYPE","spline","the method to use for interpolation.  Can be spline, linear, ceiling or floor.");
  keys.addFlag("ZERO_OUTSIDE_GRID_RANGE",false,"if we are asked to evaluate the function for a number that is outside the range of the grid set it to zero");
  keys.setValueDescription("scalar","interpolation of the input grid to get the value of the function at the input arguments");
}

std::vector<bool> EvaluateGridFunction::getPbc() const {
  const GridCoordinatesObject & gridobject = getGridObject();
  std::vector<bool> ipbc( gridobject.getDimension() );
  for(unsigned i=0; i<ipbc.size(); ++i) {
    ipbc[i] = gridobject.isPeriodic(i);
  }
  return ipbc;
}

void EvaluateGridFunction::read( EvaluateGridFunction& func, ActionWithArguments* action, function::FunctionOptions& options ) {
  func.function = action->getPntrToArgument(0);
  if( func.function->getRank()==0 || !func.function->hasDerivatives() ) {
    action->error("should have one grid as input to this action");
  }
  // Get the input grid
  func.gridact = ActionWithGrid::getInputActionWithGrid( func.function->getPntrToAction() );
  plumed_assert( func.gridact );
  if( func.gridact->getGridCoordinatesObject().getGridType()!="flat" ) {
    action->error("cannot interpolate on fibonacci sphere");
  }
  std::vector<std::string> argn;
  if( action->keywords.exists("ZERO_OUTSIDE_GRID_RANGE") ) {
    action->parseFlag("ZERO_OUTSIDE_GRID_RANGE",func.set_zero_outside_range);
  } else {
    func.set_zero_outside_range=false;
  }
  if( func.set_zero_outside_range ) {
    action->log.printf("  function is zero outside grid range \n");
  }
  // Get the type of interpolation that we are doing
  std::string itype;
  action->parse("INTERPOLATION_TYPE",itype);
  if( itype=="spline" ) {
    func.interpolation_type=spline;
    func.spline_interpolator=Tools::make_unique<Interpolator>( func.function, func.gridact->getGridCoordinatesObject() );
  } else if( itype=="linear" ) {
    func.interpolation_type=linear;
  } else if( itype=="floor" ) {
    func.interpolation_type=floor;
  } else if( itype=="ceiling" ) {
    func.interpolation_type=ceiling;
  } else {
    action->error("type " + itype + " of interpolation is not defined");
  }
  action->log.printf("  generating off grid points using %s interpolation \n", itype.c_str() );
}

double EvaluateGridFunction::getLinearFraction(const GridCoordinatesObject& grid, unsigned axis,
    double coordinate, unsigned index) {
  const double bin = (coordinate-grid.getMinValues()[axis])/grid.getGridSpacing()[axis];
  return bin-(grid.isPeriodic(axis) ? std::floor(bin) : index);
}

void EvaluateGridFunction::calc( const EvaluateGridFunction& func, bool noderiv, const View<const double> args, function::FunctionOutput& funcout ) {
  const GridCoordinatesObject & gridobject = func.getGridObject();
  if( func.set_zero_outside_range && !gridobject.inbounds( args ) ) {
    funcout.values[0]=0.0;
    return;
  }
  unsigned dimension = gridobject.getDimension();
  plumed_dbg_assert( args.size()==dimension && funcout.values.size()==1 );
  if( func.interpolation_type==spline ) {
    std::vector<double> der( dimension );
    funcout.values[0] =  func.spline_interpolator->splineInterpolation( args, der );
    if( noderiv ) {
      return ;
    }
    for(unsigned j=0; j<dimension; ++j) {
      funcout.derivs[0][j] = der[j];
    }
  } else if( func.interpolation_type==linear ) {
    std::vector<unsigned> indices(dimension);
    gridobject.getIndices( args, indices );
    const std::size_t nn=gridobject.getIndex(indices);
    double y1 = func.function->get(nn);
    funcout.values[0] = y1;
    for(unsigned i=0; i<args.size(); ++i) {
      const double ddx=gridobject.getGridSpacing()[i];
      const double X = getLinearFraction(gridobject, i, args[i], indices[i]);
      auto ind = indices;
      ind[i] = getNextIndex( gridobject, i, ind[i] );
      if( ind[i]==indices[i] ) {
        // Use the last interval's slope at the endpoint of a nonperiodic axis.
        if( !noderiv && X<epsilon && indices[i]>0 ) {
          ind[i] = indices[i]-1;
          funcout.derivs[0][i] = (y1-func.function->get( gridobject.getIndex(ind) ))/ddx;
        }
        continue;
      }
      if( noderiv && X<epsilon ) {
        continue ;
      }
      const double dy=func.function->get( gridobject.getIndex(ind) ) - y1;
      if( X>=epsilon ) {
        funcout.values[0] += dy*X;
      }
      if( !noderiv ) {
        funcout.derivs[0][i] = dy/ddx;
      }
    }
  } else if( func.interpolation_type==floor ) {
    std::vector<unsigned> indices(dimension);
    gridobject.getIndices( args, indices );
    std::size_t nn = gridobject.getIndex(indices);
    plumed_dbg_assert( nn<func.function->getNumberOfValues() );
    funcout.values[0] = func.function->get( nn );
    if( noderiv ) {
      return;
    }
    for(unsigned j=0; j<dimension; ++j) {
      funcout.derivs[0][j] = func.function->getGridDerivative( nn, j );
    }
  } else if( func.interpolation_type==ceiling ) {
    std::vector<unsigned> indices(dimension);
    gridobject.getIndices( args, indices );
    for(unsigned i=0; i<indices.size(); ++i) {
      indices[i] = getNextIndex( gridobject, i, indices[i] );
    }
    std::size_t nn = gridobject.getIndex(indices);
    funcout.values[0] = func.function->get( nn );
    if( noderiv ) {
      return;
    }
    for(unsigned j=0; j<dimension; ++j) {
      funcout.derivs[0][j] = func.function->getGridDerivative( nn, j );
    }
  } else {
    plumed_error();
  }
}

}
}
