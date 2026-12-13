# ---------------------------------------------------------------------------
# Phase 4-5: Dual HP48 & HP49G target runtime libraries & headers
# Builds:
#   HP48  : GCCLDD,   crt0.o, libgcc, libc, libcore, libgraph, libm, libmalloc
#   HP49G : GCCLDD49, crt0.o, libgcc, libc, libcore, libgraph, libm, libmalloc
# ---------------------------------------------------------------------------

if(NOT TARGET xgcc)
  message(WARNING "src/target: xgcc target not enabled; skipping target library build")
  return()
endif()

set(HP48_TARGET_SRC_DIR     "${CMAKE_CURRENT_SOURCE_DIR}/lib-source")
set(HP48_TARGET_PUBLIC_INC  "${CMAKE_CURRENT_SOURCE_DIR}/include")
set(HP48_TARGET_INTERN_INC  "${HP48_TARGET_SRC_DIR}/include")
set(HP48_BIN_DIR            "$<TARGET_FILE_DIR:xgcc>")

set(HP48_TOOLCHAIN_DEPS xgcc xgcc_specs cc1 saturn-cpp class clld)

file(GLOB_RECURSE HP48_PUBLIC_HEADERS CONFIGURE_DEPENDS "${HP48_TARGET_PUBLIC_INC}/*")
file(GLOB_RECURSE HP48_INTERN_HEADERS CONFIGURE_DEPENDS "${HP48_TARGET_INTERN_INC}/*")

# ---------------------------------------------------------------------------
# Stage public headers into $<TARGET_FILE_DIR:xgcc>/include so xgcc finds
# standard headers automatically without explicit -I flags.
# ---------------------------------------------------------------------------
set(HP48_HEADERS_STAMP "${CMAKE_CURRENT_BINARY_DIR}/headers.stamp")
add_custom_command(
  OUTPUT "${HP48_HEADERS_STAMP}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${HP48_BIN_DIR}/include"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${HP48_TARGET_PUBLIC_INC}"
    "${HP48_BIN_DIR}/include"
  COMMAND ${CMAKE_COMMAND} -E touch "${HP48_HEADERS_STAMP}"
  DEPENDS ${HP48_PUBLIC_HEADERS}
  COMMENT "Staging HP48/HP49G target headers"
)
add_custom_target(hp48_target_headers DEPENDS "${HP48_HEADERS_STAMP}")

# ---------------------------------------------------------------------------
# Helper: compile a single .c or .S source file for a calculator target
# ---------------------------------------------------------------------------
function(saturn_compile_obj OUT_OBJ TARGET_ID TARGET_FLAG SUBDIR SRC_NAME)
  set(SRC_PATH "${HP48_TARGET_SRC_DIR}/${SUBDIR}/${SRC_NAME}")
  get_filename_component(STEM "${SRC_NAME}" NAME_WE)
  set(OBJ_DIR  "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_ID}/obj/${SUBDIR}")
  set(OBJ_PATH "${OBJ_DIR}/${STEM}.o")

  get_filename_component(EXT "${SRC_NAME}" EXT)
  if(EXT STREQUAL ".c")
    set(FLAGS ${TARGET_FLAG} -Wall -O2)
  else()
    set(FLAGS ${TARGET_FLAG})
  endif()

  add_custom_command(
    OUTPUT "${OBJ_PATH}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${OBJ_DIR}"
    COMMAND "$<TARGET_FILE:xgcc>" -c ${FLAGS}
      -I"${HP48_TARGET_PUBLIC_INC}"
      -I"${HP48_TARGET_INTERN_INC}"
      "${SRC_PATH}" -o "${OBJ_PATH}"
    DEPENDS ${HP48_TOOLCHAIN_DEPS} "${SRC_PATH}" ${HP48_PUBLIC_HEADERS} ${HP48_INTERN_HEADERS}
    COMMENT "Compiling [${TARGET_ID}] ${SUBDIR}/${SRC_NAME}"
  )
  set(${OUT_OBJ} "${OBJ_PATH}" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------
# Helper: build & stage a shared calculator library (<name>.sl + <name>.slo)
# ---------------------------------------------------------------------------
function(saturn_add_shared_lib TARGET_ID TARGET_FLAG STAGE_DIR DL_DIR MIRROR_TOP LIB_NAME SUBDIR)
  set(OBJS)
  foreach(SRC IN LISTS ARGN)
    saturn_compile_obj(OBJ "${TARGET_ID}" "${TARGET_FLAG}" "${SUBDIR}" "${SRC}")
    list(APPEND OBJS "${OBJ}")
  endforeach()

  set(BUILD_LIB_BASE "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_ID}/${LIB_NAME}")
  set(BUILD_SL       "${BUILD_LIB_BASE}.sl")
  set(BUILD_SLO      "${BUILD_LIB_BASE}.slo")
  set(STAGE_STAMP    "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_ID}/${LIB_NAME}.staged")

  add_custom_command(
    OUTPUT "${BUILD_SL}" "${BUILD_SLO}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_ID}"
    COMMAND "$<TARGET_FILE:xgcc>" ${TARGET_FLAG} -nostdlib -shared -o "${BUILD_LIB_BASE}" ${OBJS}
    DEPENDS ${HP48_TOOLCHAIN_DEPS} ${OBJS}
    COMMENT "Linking [${TARGET_ID}] shared library ${LIB_NAME}"
  )

  set(MIRROR_CMDS)
  if(MIRROR_TOP)
    list(APPEND MIRROR_CMDS
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${BUILD_SLO}" "${HP48_BIN_DIR}/${LIB_NAME}.slo"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${BUILD_SL}"  "${HP48_BIN_DIR}/${LIB_NAME}.sl"
    )
  endif()

  add_custom_command(
    OUTPUT "${STAGE_STAMP}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${STAGE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${DL_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${BUILD_SLO}" "${STAGE_DIR}/${LIB_NAME}.slo"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${BUILD_SL}"  "${STAGE_DIR}/${LIB_NAME}.sl"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${BUILD_SL}"  "${DL_DIR}/${LIB_NAME}.sl"
    ${MIRROR_CMDS}
    COMMAND ${CMAKE_COMMAND} -E touch "${STAGE_STAMP}"
    DEPENDS "${BUILD_SL}" "${BUILD_SLO}"
    COMMENT "Staging [${TARGET_ID}] shared library ${LIB_NAME}"
  )

  add_custom_target("${TARGET_ID}_${LIB_NAME}" DEPENDS "${STAGE_STAMP}")
endfunction()

# ---------------------------------------------------------------------------
# Build a complete calculator target library suite (hp48 or hp49)
# ---------------------------------------------------------------------------
function(saturn_add_target_suite TARGET_ID TARGET_FLAG GCCLDD_NAME GCCLDD_SRC MIRROR_TOP)
  set(STAGE_DIR "${HP48_BIN_DIR}/lib/${TARGET_ID}")
  set(DL_DIR    "${CMAKE_BINARY_DIR}/download/${TARGET_ID}")

  # crt0.o
  saturn_compile_obj(CRT0_OBJ "${TARGET_ID}" "${TARGET_FLAG}" "stub" "crt0.S")
  set(CRT0_STAMP "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_ID}/crt0.staged")
  set(CRT0_MIRROR)
  if(MIRROR_TOP)
    list(APPEND CRT0_MIRROR
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CRT0_OBJ}" "${HP48_BIN_DIR}/crt0.o"
    )
  endif()
  add_custom_command(
    OUTPUT "${CRT0_STAMP}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${STAGE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CRT0_OBJ}" "${STAGE_DIR}/crt0.o"
    ${CRT0_MIRROR}
    COMMAND ${CMAKE_COMMAND} -E touch "${CRT0_STAMP}"
    DEPENDS "${CRT0_OBJ}"
    COMMENT "Staging [${TARGET_ID}] crt0.o"
  )
  add_custom_target("${TARGET_ID}_crt0" DEPENDS "${CRT0_STAMP}")

  # GCCLDD / GCCLDD49
  set(GCCLDD_SRC_PATH "${HP48_TARGET_SRC_DIR}/gccldd/${GCCLDD_SRC}")
  set(GCCLDD_OUT      "${DL_DIR}/${GCCLDD_NAME}")
  add_custom_command(
    OUTPUT "${GCCLDD_OUT}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${DL_DIR}"
    COMMAND "$<TARGET_FILE:class>" -exe -o "${GCCLDD_OUT}" "${GCCLDD_SRC_PATH}"
    DEPENDS class "${GCCLDD_SRC_PATH}"
    COMMENT "Assembling [${TARGET_ID}] ${GCCLDD_NAME} dynamic linker"
  )
  add_custom_target("${TARGET_ID}_gccldd" DEPENDS "${GCCLDD_OUT}")

  # Shared libraries
  saturn_add_shared_lib("${TARGET_ID}" "${TARGET_FLAG}" "${STAGE_DIR}" "${DL_DIR}" "${MIRROR_TOP}"
    libgcc    libgcc    lib0.S libgcc1.S floatlib.S)
  saturn_add_shared_lib("${TARGET_ID}" "${TARGET_FLAG}" "${STAGE_DIR}" "${DL_DIR}" "${MIRROR_TOP}"
    libc      libc      stack.S string_c.c)
  saturn_add_shared_lib("${TARGET_ID}" "${TARGET_FLAG}" "${STAGE_DIR}" "${DL_DIR}" "${MIRROR_TOP}"
    libcore   libcore   coreleft.S memory.S)
  saturn_add_shared_lib("${TARGET_ID}" "${TARGET_FLAG}" "${STAGE_DIR}" "${DL_DIR}" "${MIRROR_TOP}"
    libgraph  libgraph  detect.S lcd.S __fb.c)
  saturn_add_shared_lib("${TARGET_ID}" "${TARGET_FLAG}" "${STAGE_DIR}" "${DL_DIR}" "${MIRROR_TOP}"
    libmalloc libmalloc malloc.c)

  if(TARGET_ID STREQUAL "hp49")
    # HP49G: use supported ML entries (fabs, sqrt, hypot) + portable libm_hp49.c
    saturn_add_shared_lib("${TARGET_ID}" "${TARGET_FLAG}" "${STAGE_DIR}" "${DL_DIR}" "${MIRROR_TOP}"
      libm libm fabs.S sqrt.S hypot.S lgamma.c libm_hp49.c)
  else()
    saturn_add_shared_lib("${TARGET_ID}" "${TARGET_FLAG}" "${STAGE_DIR}" "${DL_DIR}" "${MIRROR_TOP}"
      libm libm
      acos.S acosh.S asin.S asinh.S atan.S atan2.S atanh.S
      ceil.S cos.S cosh.S exp.S expm1.S fabs.S floor.S
      hypot.S lgamma.c log.S log10.S log1p.S sin.S sinh.S
      sqrt.S tan.S tanh.S
    )
  endif()

  add_custom_target("${TARGET_ID}_libs"
    DEPENDS
      hp48_target_headers
      "${TARGET_ID}_crt0"
      "${TARGET_ID}_gccldd"
      "${TARGET_ID}_libgcc"
      "${TARGET_ID}_libc"
      "${TARGET_ID}_libcore"
      "${TARGET_ID}_libgraph"
      "${TARGET_ID}_libmalloc"
      "${TARGET_ID}_libm"
  )

  # Relocatable install layout alongside xgcc
  install(FILES "${CRT0_OBJ}"
    DESTINATION "${CMAKE_INSTALL_BINDIR}/lib/${TARGET_ID}"
  )
  install(FILES "${GCCLDD_OUT}"
    DESTINATION "download/${TARGET_ID}"
  )
  foreach(LIB IN ITEMS libgcc libc libcore libgraph libmalloc libm)
    install(FILES
      "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_ID}/${LIB}.slo"
      "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_ID}/${LIB}.sl"
      DESTINATION "${CMAKE_INSTALL_BINDIR}/lib/${TARGET_ID}"
    )
    install(FILES
      "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_ID}/${LIB}.sl"
      DESTINATION "download/${TARGET_ID}"
    )
  endforeach()
endfunction()

install(DIRECTORY "${HP48_TARGET_PUBLIC_INC}/"
  DESTINATION "${CMAKE_INSTALL_BINDIR}/include"
)

# Build both HP48 (default, also mirrored at bin/ top-level) and HP49G
saturn_add_target_suite(hp48 -mhp48 GCCLDD   GCCLDD.s   TRUE)
saturn_add_target_suite(hp49 -mhp49 GCCLDD49 GCCLDD49.s FALSE)

add_custom_target(hp48_target_libs ALL
  DEPENDS hp48_libs hp49_libs
)
