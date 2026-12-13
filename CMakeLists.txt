cmake_minimum_required(VERSION 3.20)

if(POLICY CMP0141)
  cmake_policy(SET CMP0141 NEW)
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "Embedded" CACHE STRING "MSVC debug info format")
endif()

project(hp48xgcc
  VERSION 2.0.0
  DESCRIPTION "Modernized 64-bit GNU C Cross-Compiler for HP48x / HP49G Saturn Calculators"
  LANGUAGES C CXX
)

# ---------------------------------------------------------------------------
# Language standards (applied cleanly to modernized code; GCC 2.7.2 overrides
# its own C dialect per-target in src/gcc/CMakeLists.txt)
# ---------------------------------------------------------------------------
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)
include(CTest)

# ---------------------------------------------------------------------------
# Build options
# ---------------------------------------------------------------------------
option(HP48XGCC_BUILD_BINUTILS     "Build modernized Saturn binutils (class, clld, objdump)" ON)
option(HP48XGCC_BUILD_GCC          "Build GCC 2.7.2 Saturn cross-compiler (xgcc, cc1, cpp)"  OFF)
option(HP48XGCC_BUILD_TARGET_LIBS  "Build HP48/HP49G target libraries (requires xgcc)"       OFF)
option(HP48XGCC_BUILD_TESTS        "Build and register unit/integration tests"               ON)

set(HP48XGCC_DEFAULT_TARGET "hp48" CACHE STRING "Default calculator target (hp48 or hp49)")
set_property(CACHE HP48XGCC_DEFAULT_TARGET PROPERTY STRINGS "hp48" "hp49")

# Reference directories (read-only upstream baselines)
set(HP48XGCC_UPSTREAM_GCC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/gcc-2.7.2"
  CACHE PATH "Path to pristine upstream GCC 2.7.2 source tree")
set(HP48XGCC_ORIG_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/hp48xgcc-1.0.2-source"
  CACHE PATH "Path to original hp48xgcc 1.0.2 reference source tree")

if(NOT EXISTS "${HP48XGCC_UPSTREAM_GCC_DIR}/toplev.c")
  message(WARNING "Upstream GCC 2.7.2 source not found at: ${HP48XGCC_UPSTREAM_GCC_DIR}")
endif()

# ---------------------------------------------------------------------------
# Unified output layout so xgcc locates sub-tools relative to its executable
# ---------------------------------------------------------------------------
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# ---------------------------------------------------------------------------
# Host architecture diagnostics
# ---------------------------------------------------------------------------
message(STATUS "hp48xgcc ${PROJECT_VERSION} configuration:")
message(STATUS "  Host OS / Arch : ${CMAKE_SYSTEM_NAME} / ${CMAKE_SYSTEM_PROCESSOR} (void* = ${CMAKE_SIZEOF_VOID_P} bytes)")
message(STATUS "  C Compiler     : ${CMAKE_C_COMPILER_ID} ${CMAKE_C_COMPILER_VERSION}")
message(STATUS "  CXX Compiler   : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  Default Target : ${HP48XGCC_DEFAULT_TARGET}")
message(STATUS "  Upstream GCC   : ${HP48XGCC_UPSTREAM_GCC_DIR}")

# ---------------------------------------------------------------------------
# Subdirectories
# ---------------------------------------------------------------------------
add_subdirectory(src)

if(BUILD_TESTING AND HP48XGCC_BUILD_TESTS)
  add_subdirectory(tests)
endif()
