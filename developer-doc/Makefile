# include the machine dependent configuration
ifneq ($(MAKECMDGOALS),clean)
  -include ../Makefile.conf
endif

.PHONY: all clean coverage

all:
ifeq ($(make_doc),yes)
	./extract
	./go-doxygen
	cp *png html/
endif

clean:
	rm -fr automatic html latex *~ links-to-user-manual.md plumedcheck.md coverage.info coverage-full.info coverage-libs.info coverage coverage-libs

coverage_libraries := "*/blas/*" "*/lapack/*" "*/lepton/*" "*/asmjit/*" "*/xdrfile/*" "*/gemmi/*"
# GCC assigns several Fortran wrappers in Plumed.h the same start line but
# different end lines. It can also report hits only on the inlined body.
# Keep these diagnostics visible without rejecting the coverage report.
coverage_ignored_errors := inconsistent

coverage:
# capture only sources under src/, including vendored libraries
	lcov --rc ignore_errors=$(coverage_ignored_errors) -c -d ../src/ --no-external --output-file coverage-full.info
# some vendored libraries may be absent from a particular coverage build
	lcov --rc ignore_errors=$(coverage_ignored_errors),unused -o coverage.info -r coverage-full.info $(coverage_libraries)
# generate coverage
	genhtml --rc ignore_errors=$(coverage_ignored_errors) -o coverage -t "plumed test coverage" coverage.info
# keep only third-party libraries
	lcov --rc ignore_errors=$(coverage_ignored_errors),unused -o coverage-libs.info -e coverage-full.info $(coverage_libraries)
# generate coverage
	genhtml --rc ignore_errors=$(coverage_ignored_errors) -o coverage-libs -t "plumed test coverage (other modules)" coverage-libs.info
