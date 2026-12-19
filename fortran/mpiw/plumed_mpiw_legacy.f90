! Optional injection helpers for the external PLUMED Fortran interfaces.
module plumed_mpiw_legacy
  use, intrinsic :: iso_c_binding
  use plumed_openmpi_provider, only: plumed_mpiw_provider
  implicit none
  private
  public :: plumed_mpiw_inject, plumed_mpiw_inject_global

  interface
    subroutine plumed_f_valid(handle, valid) bind(C)
      import c_char, c_int
      character(kind=c_char), intent(in) :: handle(32)
      integer(c_int), intent(out) :: valid
    end subroutine

    subroutine plumed_f_gvalid(valid) bind(C)
      import c_int
      integer(c_int), intent(out) :: valid
    end subroutine

    subroutine plumed_f_cmd(handle, key, value) bind(C)
      import c_char, c_ptr
      character(kind=c_char), intent(in) :: handle(*), key(*)
      type(c_ptr), value :: value
    end subroutine

    subroutine plumed_f_gcmd(key, value) bind(C)
      import c_char, c_ptr
      character(kind=c_char), intent(in) :: key(*)
      type(c_ptr), value :: value
    end subroutine
  end interface

contains

  ! 1 on success, -1 for command APIs below 13, -2 for an invalid PLUMED
  ! handle, and -3 if the provider could not be constructed. Command errors
  ! use the same fatal error handling as the rest of the legacy interface.
  function plumed_mpiw_inject(handle, error) result(status)
    character(kind=c_char, len=32), intent(in) :: handle
    character(len=*), optional, intent(out) :: error
    integer :: status
    integer(c_int), target :: api
    integer(c_int) :: valid
    type(c_ptr) :: descriptor

    if (present(error)) error = ''
    call plumed_f_valid(handle, valid)
    status = -2
    if (valid == 0) return
    call plumed_f_cmd(handle, 'getApiVersion'//c_null_char, c_loc(api))
    status = -1
    if (api < 13) return
    descriptor = plumed_mpiw_provider(error)
    status = -3
    if (.not. c_associated(descriptor)) return
    call plumed_f_cmd(handle, 'injectMPIImplementation'//c_null_char, descriptor)
    status = 1
  end function

  function plumed_mpiw_inject_global(error) result(status)
    character(len=*), optional, intent(out) :: error
    integer :: status
    integer(c_int), target :: api
    integer(c_int) :: valid
    type(c_ptr) :: descriptor

    if (present(error)) error = ''
    call plumed_f_gvalid(valid)
    status = -2
    if (valid == 0) return
    call plumed_f_gcmd('getApiVersion'//c_null_char, c_loc(api))
    status = -1
    if (api < 13) return
    descriptor = plumed_mpiw_provider(error)
    status = -3
    if (.not. c_associated(descriptor)) return
    call plumed_f_gcmd('injectMPIImplementation'//c_null_char, descriptor)
    status = 1
  end function
end module plumed_mpiw_legacy
