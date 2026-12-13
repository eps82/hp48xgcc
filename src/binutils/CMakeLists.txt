# Modernized 64-bit C++17 / C17 Saturn Binutils (class, clld, objdump)

add_library(saturn_binutils_common STATIC
  common/binary_io.cpp
  common/compat_error.cpp
  common/fp_support.c
  common/nib_str.cpp
  common/object.cpp
  common/source_line.cpp
  common/str.cpp
  common/version.cpp
)

target_include_directories(saturn_binutils_common PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/common"
)

if(MSVC)
  target_compile_definitions(saturn_binutils_common PUBLIC _CRT_SECURE_NO_WARNINGS)
  target_compile_options(saturn_binutils_common PRIVATE /W3)
else()
  target_compile_options(saturn_binutils_common PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# class: Saturn 1LT8 relocatable assembler (also invoked as 'as' by xgcc)
# ---------------------------------------------------------------------------
add_executable(class
  class/class.cpp
)
target_link_libraries(class PRIVATE saturn_binutils_common)
if(MSVC)
  target_compile_options(class PRIVATE /W3)
else()
  target_compile_options(class PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ---------------------------------------------------------------------------
# clld: Saturn static & dynamic linker (also invoked as 'ld' by xgcc)
# ---------------------------------------------------------------------------
add_executable(clld
  clld/clld.cpp
  clld/resolve.cpp
)
target_link_libraries(clld PRIVATE saturn_binutils_common)
if(MSVC)
  target_compile_options(clld PRIVATE /W3)
else()
  target_compile_options(clld PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# objdump: Object (.o/.slo) & HP48/HP49 binary inspector + Saturn disassembler
# ---------------------------------------------------------------------------
add_executable(saturn-objdump
  objdump/objdump.cpp
  objdump/disasm.c
)
set_target_properties(saturn-objdump PROPERTIES OUTPUT_NAME "objdump")
target_link_libraries(saturn-objdump PRIVATE saturn_binutils_common)
if(MSVC)
  target_compile_options(saturn-objdump PRIVATE /W3)
else()
  target_compile_options(saturn-objdump PRIVATE -Wall -Wextra)
endif()

install(TARGETS class clld saturn-objdump
  RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)
