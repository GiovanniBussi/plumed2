cmake_minimum_required(VERSION 3.21)
project(LeptonStackProbe LANGUAGES CXX)
find_package(Threads REQUIRED)

get_filename_component(plumed_src "${CMAKE_CURRENT_SOURCE_DIR}/../../src" ABSOLUTE)
file(GLOB lepton_sources CONFIGURE_DEPENDS "${plumed_src}/lepton/*.cpp")
file(GLOB asmjit_sources CONFIGURE_DEPENDS "${plumed_src}/asmjit/*.cpp")
set(compiled_expression "${plumed_src}/lepton/CompiledExpression.cpp")
list(REMOVE_ITEM lepton_sources "${compiled_expression}")

add_library(lepton-common STATIC ${lepton_sources} ${asmjit_sources})
target_compile_features(lepton-common PUBLIC cxx_std_17)
target_compile_definitions(lepton-common PUBLIC __PLUMED_HAS_ASMJIT=1 LEPTON_BUILDING_STATIC_LIBRARY)
target_include_directories(lepton-common PUBLIC "${plumed_src}" "${plumed_src}/lepton")
target_link_libraries(lepton-common PUBLIC Threads::Threads)

file(READ "${compiled_expression}" enabled_source)
string(REGEX REPLACE "static void touchStack\\(size_t size\\) \\{[^}]*\\}" "static void touchStack(size_t) {}"
       disabled_source "${enabled_source}")
if(disabled_source STREQUAL enabled_source)
    message(FATAL_ERROR "Couldn't disable the stack probe in the negative-control build")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${compiled_expression}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/CompiledExpression-disabled.cpp" CONTENT "${disabled_source}")

add_executable(probed stack-test.cpp "${compiled_expression}")
add_executable(unprobed stack-test.cpp "${CMAKE_CURRENT_BINARY_DIR}/CompiledExpression-disabled.cpp")
target_link_libraries(probed PRIVATE lepton-common)
target_link_libraries(unprobed PRIVATE lepton-common)
