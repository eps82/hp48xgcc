# CMake overlay build for GCC 2.7.2 + modernized Saturn (HP48/HP49G) backend.
# Unmodified upstream sources are read directly from ${HP48XGCC_UPSTREAM_GCC_DIR};
# patched/modernized sources live in overrides/ and config/saturn/.

set(GCC_UPSTREAM "${HP48XGCC_UPSTREAM_GCC_DIR}")
set(GCC_OVERLAY  "${CMAKE_CURRENT_SOURCE_DIR}/overrides")
set(GCC_GEN_DIR  "${CMAKE_CURRENT_BINARY_DIR}")
set(SATURN_MD    "${CMAKE_CURRENT_SOURCE_DIR}/config/saturn/saturn.md")

# Resolve a GCC source file: prefer overrides/<name>, fall back to upstream gcc-2.7.2/<name>
function(gcc_src out_var name)
  if(EXISTS "${GCC_OVERLAY}/${name}")
    set(${out_var} "${GCC_OVERLAY}/${name}" PARENT_SCOPE)
  else()
    set(${out_var} "${GCC_UPSTREAM}/${name}" PARENT_SCOPE)
  endif()
endfunction()

function(gcc_srcs out_var)
  set(result)
  foreach(name IN LISTS ARGN)
    gcc_src(resolved "${name}")
    list(APPEND result "${resolved}")
  endforeach()
  set(${out_var} "${result}" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------
# Generate configuration wrapper headers in ${GCC_GEN_DIR}
# ---------------------------------------------------------------------------
file(WRITE "${GCC_GEN_DIR}/tm.h"       "#include \"saturn/local-hp48.h\"\n")
file(WRITE "${GCC_GEN_DIR}/config.h"   "#include \"host/xm-host.h\"\n")
file(WRITE "${GCC_GEN_DIR}/hconfig.h"  "#include \"host/xm-host.h\"\n")
file(WRITE "${GCC_GEN_DIR}/tconfig.h"  "#include \"host/xm-host.h\"\n")
file(WRITE "${GCC_GEN_DIR}/specs.h"    "/* C-only specs */\n")
file(WRITE "${GCC_GEN_DIR}/options.h"  "/* C-only options */\n")
file(WRITE "${GCC_GEN_DIR}/multilib.h" "#define MULTILIB_SELECT \". ;\"\n")

# Common include directories (generated headers & overrides come first)
set(GCC_INCLUDE_DIRS
  "${GCC_GEN_DIR}"
  "${GCC_OVERLAY}"
  "${CMAKE_CURRENT_SOURCE_DIR}/config"
  "${GCC_UPSTREAM}"
  "${GCC_UPSTREAM}/config"
)

# Legacy C89 compile flags tailored for GCC 2.7.2 C sources
function(gcc_apply_c_flags target_name)
  target_include_directories(${target_name} PRIVATE ${GCC_INCLUDE_DIRS})
  target_compile_definitions(${target_name} PRIVATE
    IN_GCC
    CROSS_COMPILE
  )
  if(MSVC)
    set_target_properties(${target_name} PROPERTIES
      C_STANDARD 99
      C_STANDARD_REQUIRED OFF
      C_EXTENSIONS ON
    )
    target_compile_definitions(${target_name} PRIVATE
      _CRT_SECURE_NO_WARNINGS
      _CRT_NONSTDC_NO_DEPRECATE
      _CRT_NONSTDC_NO_WARNINGS
      POSIX_C_SOURCE=0
    )
    # Suppress legacy K&R / narrowing noise in upstream 1995 GCC code,
    # while enforcing LLP64 pointer-truncation diagnostics (C4311/C4312/C4302) as errors.
    target_compile_options(${target_name} PRIVATE
      /W1
      /we4311 /we4312 /we4302
      /wd4013 /wd4018 /wd4024 /wd4028 /wd4047 /wd4090 /wd4101 /wd4113
      /wd4133 /wd4146 /wd4244 /wd4267 /wd4273 /wd4996
    )
  else()
    set_target_properties(${target_name} PROPERTIES
      C_STANDARD 90
      C_STANDARD_REQUIRED OFF
      C_EXTENSIONS ON
    )
    target_compile_options(${target_name} PRIVATE
      -std=gnu89
      -Wno-implicit-int
      -Wno-implicit-function-declaration
      -Wno-return-type
      -Wno-incompatible-pointer-types
      -Wno-int-conversion
      -Wno-unused
      -Wno-parentheses
      -Wno-switch
      -Wno-format
    )
    if(CMAKE_C_COMPILER_ID MATCHES "Clang")
      target_compile_options(${target_name} PRIVATE
        -Wno-deprecated-non-prototype
      )
    endif()
  endif()
endfunction()

# Win32 compatibility shims (MSVC already provides POSIX aliases via oldnames.lib)
set(GCC_WIN32_SHIMS)

# ---------------------------------------------------------------------------
# Build-time support library for gen* and bi-* tools
# ---------------------------------------------------------------------------
gcc_srcs(GCC_GEN_RTL_SRCS rtl.c obstack.c)
add_library(gcc_gen_rtl STATIC ${GCC_GEN_RTL_SRCS} ${GCC_WIN32_SHIMS})
gcc_apply_c_flags(gcc_gen_rtl)

gcc_srcs(GCC_BI_COMMON_SRCS bi-parser.c bi-lexer.c bi-reverse.c obstack.c)
add_library(gcc_bi_common STATIC ${GCC_BI_COMMON_SRCS} ${GCC_WIN32_SHIMS})
gcc_apply_c_flags(gcc_bi_common)

# ---------------------------------------------------------------------------
# 11 insn-* generator tools (genconfig, genflags, gencodes, ...)
# ---------------------------------------------------------------------------
set(GEN_TOOLS_SIMPLE
  genconfig
  genflags
  gencodes
  genemit
  genopinit
  genrecog
  genextract
  genpeep
  genattr
  genoutput
)

foreach(tool IN LISTS GEN_TOOLS_SIMPLE)
  gcc_src(tool_src "${tool}.c")
  add_executable(${tool} ${tool_src})
  set_target_properties(${tool} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${GCC_GEN_DIR}/gen"
  )
  target_link_libraries(${tool} PRIVATE gcc_gen_rtl)
  gcc_apply_c_flags(${tool})
endforeach()

gcc_srcs(GENATTRTAB_SRCS genattrtab.c print-rtl.c rtlanal.c)
add_executable(genattrtab ${GENATTRTAB_SRCS})
set_target_properties(genattrtab PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${GCC_GEN_DIR}/gen"
)
target_link_libraries(genattrtab PRIVATE gcc_gen_rtl)
gcc_apply_c_flags(genattrtab)

# Helper to register an insn-* generation command
function(add_insn_gen tool out_file)
  set(out_path "${GCC_GEN_DIR}/${out_file}")
  add_custom_command(
    OUTPUT "${out_path}"
    COMMAND $<TARGET_FILE:${tool}> "${SATURN_MD}" > "${out_path}"
    DEPENDS ${tool} "${SATURN_MD}"
    COMMENT "Generating ${out_file} from saturn.md"
  )
endfunction()

add_insn_gen(genconfig  insn-config.h)
add_insn_gen(genflags   insn-flags.h)
add_insn_gen(gencodes   insn-codes.h)
add_insn_gen(genattr    insn-attr.h)
add_insn_gen(genemit    insn-emit.c)
add_insn_gen(genrecog   insn-recog.c)
add_insn_gen(genopinit  insn-opinit.c)
add_insn_gen(genextract insn-extract.c)
add_insn_gen(genpeep    insn-peep.c)
add_insn_gen(genattrtab insn-attrtab.c)
add_insn_gen(genoutput  insn-output.c)

# genextract and genattrtab include insn-config.h at compile time
add_custom_target(gcc_insn_config_h DEPENDS "${GCC_GEN_DIR}/insn-config.h")
add_dependencies(genextract gcc_insn_config_h)
add_dependencies(genattrtab gcc_insn_config_h)

# ---------------------------------------------------------------------------
# 3 bytecode header generator tools (bi-arity, bi-opcode, bi-opname)
# ---------------------------------------------------------------------------
foreach(bi_tool bi-arity bi-opcode bi-opname)
  gcc_src(bi_src "${bi_tool}.c")
  add_executable(${bi_tool} ${bi_src})
  set_target_properties(${bi_tool} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${GCC_GEN_DIR}/gen"
  )
  target_link_libraries(${bi_tool} PRIVATE gcc_bi_common)
  gcc_apply_c_flags(${bi_tool})
endforeach()

function(add_bi_gen tool out_file)
  set(out_path "${GCC_GEN_DIR}/${out_file}")
  add_custom_command(
    OUTPUT "${out_path}"
    COMMAND $<TARGET_FILE:${tool}> < "${GCC_UPSTREAM}/bytecode.def" > "${out_path}"
    DEPENDS ${tool} "${GCC_UPSTREAM}/bytecode.def"
    COMMENT "Generating ${out_file} from bytecode.def"
  )
endfunction()

add_bi_gen(bi-arity  bc-arity.h)
add_bi_gen(bi-opcode bc-opcode.h)
add_bi_gen(bi-opname bc-opname.h)

set(GCC_GENERATED_HEADERS
  "${GCC_GEN_DIR}/insn-config.h"
  "${GCC_GEN_DIR}/insn-flags.h"
  "${GCC_GEN_DIR}/insn-codes.h"
  "${GCC_GEN_DIR}/insn-attr.h"
  "${GCC_GEN_DIR}/bc-arity.h"
  "${GCC_GEN_DIR}/bc-opcode.h"
  "${GCC_GEN_DIR}/bc-opname.h"
)

set(GCC_GENERATED_SOURCES
  "${GCC_GEN_DIR}/insn-emit.c"
  "${GCC_GEN_DIR}/insn-recog.c"
  "${GCC_GEN_DIR}/insn-opinit.c"
  "${GCC_GEN_DIR}/insn-extract.c"
  "${GCC_GEN_DIR}/insn-peep.c"
  "${GCC_GEN_DIR}/insn-attrtab.c"
  "${GCC_GEN_DIR}/insn-output.c"
)

add_custom_target(gcc_generated_headers DEPENDS ${GCC_GENERATED_HEADERS})

# ---------------------------------------------------------------------------
# cpp (cccp): C Preprocessor
# ---------------------------------------------------------------------------
gcc_srcs(CPP_SRCS cccp.c cexp.c version.c obstack.c)
add_executable(saturn-cpp ${CPP_SRCS} ${GCC_WIN32_SHIMS})
set_target_properties(saturn-cpp PROPERTIES OUTPUT_NAME "cpp")
gcc_apply_c_flags(saturn-cpp)
target_compile_definitions(saturn-cpp PRIVATE
  GCC_INCLUDE_DIR="include"
  GPLUSPLUS_INCLUDE_DIR="include/g++"
  LOCAL_INCLUDE_DIR="include/local"
  CROSS_INCLUDE_DIR="include"
  TOOL_INCLUDE_DIR="include"
)

# ---------------------------------------------------------------------------
# cc1: C Compiler proper (GCC 2.7.2 C frontend + Saturn backend)
# ---------------------------------------------------------------------------
gcc_srcs(CC1_C_SRCS
  c-parse.c c-lang.c c-lex.c c-pragma.c
  c-decl.c c-typeck.c c-convert.c c-aux-info.c c-common.c c-iterate.c
)

gcc_srcs(CC1_CORE_SRCS
  toplev.c version.c tree.c print-tree.c stor-layout.c fold-const.c
  function.c stmt.c expr.c calls.c expmed.c explow.c optabs.c varasm.c
  rtl.c print-rtl.c rtlanal.c emit-rtl.c real.c
  dbxout.c sdbout.c dwarfout.c xcoffout.c
  integrate.c jump.c cse.c loop.c unroll.c flow.c stupid.c combine.c
  regclass.c local-alloc.c global.c reload.c reload1.c caller-save.c
  reorg.c sched.c final.c recog.c reg-stack.c
  getpwd.c convert.c obstack.c
)

gcc_srcs(CC1_BC_SRCS bc-emit.c bc-optab.c)

add_executable(cc1
  ${CC1_C_SRCS}
  ${CC1_CORE_SRCS}
  ${CC1_BC_SRCS}
  ${GCC_GENERATED_SOURCES}
  "${CMAKE_CURRENT_SOURCE_DIR}/config/saturn/saturn.c"
  ${GCC_WIN32_SHIMS}
)
add_dependencies(cc1 gcc_generated_headers)
gcc_apply_c_flags(cc1)

# ---------------------------------------------------------------------------
# xgcc: Compiler driver (resolves cpp, cc1, as, ld, specs relative to itself)
# ---------------------------------------------------------------------------
gcc_srcs(XGCC_SRCS gcc.c version.c obstack.c)
set(XGCC_EXTRA_SRCS ${GCC_WIN32_SHIMS})
if(WIN32)
  list(APPEND XGCC_EXTRA_SRCS "${GCC_OVERLAY}/spawnv.c")
endif()

add_executable(xgcc ${XGCC_SRCS} ${XGCC_EXTRA_SRCS})
gcc_apply_c_flags(xgcc)
target_compile_definitions(xgcc PRIVATE
  STANDARD_STARTFILE_PREFIX=""
  STANDARD_EXEC_PREFIX=""
  DEFAULT_TARGET_VERSION="2.7.2"
  DEFAULT_TARGET_MACHINE="saturn-local-hp48"
  TOOLDIR_BASE_PREFIX=""
)

# Stage specs, as (class), and ld (clld) alongside xgcc in ${CMAKE_BINARY_DIR}/bin
set(GCC_SPECS_STAGED "${CMAKE_CURRENT_BINARY_DIR}/specs.staged")
add_custom_command(
  OUTPUT "${GCC_SPECS_STAGED}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/specs"
    "$<TARGET_FILE_DIR:xgcc>/specs"
  COMMAND ${CMAKE_COMMAND} -E touch "${GCC_SPECS_STAGED}"
  DEPENDS xgcc "${CMAKE_CURRENT_SOURCE_DIR}/specs"
  COMMENT "Staging xgcc specs"
)
add_custom_target(xgcc_specs ALL DEPENDS "${GCC_SPECS_STAGED}")

if(TARGET class)
  add_dependencies(xgcc class)
  add_custom_command(TARGET xgcc POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "$<TARGET_FILE:class>"
      "$<TARGET_FILE_DIR:xgcc>/as${CMAKE_EXECUTABLE_SUFFIX}"
  )
endif()

if(TARGET clld)
  add_dependencies(xgcc clld)
  add_custom_command(TARGET xgcc POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "$<TARGET_FILE:clld>"
      "$<TARGET_FILE_DIR:xgcc>/ld${CMAKE_EXECUTABLE_SUFFIX}"
  )
endif()

install(TARGETS xgcc cc1 saturn-cpp
  RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/specs"
  DESTINATION "${CMAKE_INSTALL_BINDIR}"
)
if(TARGET class)
  install(PROGRAMS "$<TARGET_FILE:class>"
    DESTINATION "${CMAKE_INSTALL_BINDIR}"
    RENAME "as${CMAKE_EXECUTABLE_SUFFIX}"
  )
endif()
if(TARGET clld)
  install(PROGRAMS "$<TARGET_FILE:clld>"
    DESTINATION "${CMAKE_INSTALL_BINDIR}"
    RENAME "ld${CMAKE_EXECUTABLE_SUFFIX}"
  )
endif()
