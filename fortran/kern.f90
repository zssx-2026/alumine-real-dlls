! Alumine Fortran numeric kernel - compiled by real gfortran into the DLL.
subroutine alumine_fsum(n, r)
  implicit none
  integer, intent(in) :: n
  integer, intent(out) :: r
  integer :: i
  r = 0
  do i = 1, n
     r = r + i
  end do
end subroutine alumine_fsum

subroutine alumine_nprimes(n, r)
  implicit none
  integer, intent(in) :: n
  integer, intent(out) :: r
  integer :: i, j, c
  logical :: isp
  r = 0
  do i = 2, n
     isp = .true.
     do j = 2, int(sqrt(real(i)))
        if (mod(i, j) == 0) then
           isp = .false.
           exit
        end if
     end do
     if (isp) r = r + 1
  end do
end subroutine alumine_nprimes

! real double-precision numeric integration: integral of x^2 from 0 to a
subroutine alumine_integ(a, r)
  implicit none
  double precision, intent(in) :: a
  double precision, intent(out) :: r
  integer, parameter :: steps = 1000000
  double precision :: h, x
  integer :: i
  h = a / dble(steps)
  r = 0.0d0
  do i = 0, steps - 1
     x = (dble(i) + 0.5d0) * h
     r = r + x * x * h
  end do
end subroutine alumine_integ
