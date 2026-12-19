program object
  use, intrinsic :: iso_c_binding
  use plumed_f08_module
  use plumed_openmpi_provider, only: plumed_mpiw_provider
  use test_system
  implicit none
  type(plumed) :: pl
  type(plumed_error) :: error
  type(c_ptr) :: descriptor
  character(len=100) :: reason
  real(c_double), pointer :: xyz(:,:), force(:,:), lattice(:,:), stress(:,:), mass(:), charge(:)

  call start_mpi()
  call plumed_create(pl)
  descriptor = plumed_mpiw_provider(reason)
  call require(c_associated(descriptor), 'could not construct provider: '//trim(reason))
  call pl%cmd_const_ptr('injectMPIImplementation', descriptor, error=error)
  call require(error%code /= 0, 'generic c_ptr should fail the provider type check')
  call pl%inject_mpi_provider(c_null_ptr, error=error)
  call require(error%code /= 0, 'null provider should return an error')
  call pl%inject_mpi_provider(descriptor, error=error)
  if (error%code /= 0 .and. allocated(error%what)) write(*,'(a)') error%what
  call require(error%code == 0, 'object injection failed')
  call pl%cmd_val('setMPIFComm', comm)
  call pl%cmd_val('setNatoms', natoms)
  call pl%cmd_val('setTimestep', 1._c_double)
  call pl%cmd('init')
  call pl%cmd_val('readInputLine', 'd: DISTANCE ATOMS=1,2 NOPBC')
  call pl%cmd_val('readInputLine', 'RESTRAINT ARG=d AT=1 KAPPA=1')
  call pl%cmd_val('setAtomsNlocal', local)
  call pl%cmd_val('setAtomsGatindex', indices(:local))
  call pl%cmd_val('setStep', 0)
  lattice => box
  xyz => positions(:,:local)
  force => forces(:,:local)
  stress => virial
  mass => masses(:local)
  charge => charges(:local)
  call pl%cmd_const_ptr('setBox', lattice)
  call pl%cmd_const_ptr('setPositions', xyz)
  call pl%cmd_ptr('setForces', force)
  call pl%cmd_ptr('setVirial', stress)
  call pl%cmd_const_ptr('setMasses', mass)
  call pl%cmd_const_ptr('setCharges', charge)
  call pl%cmd('calc')
  call pl%cmd_ref('getBias', bias)
  call check_result()
  call pl%finalize()
  call finish_mpi()
end program object
