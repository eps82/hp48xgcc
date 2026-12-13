find_package(Python3 COMPONENTS Interpreter QUIET)

if(HP48XGCC_BUILD_BINUTILS)
  add_executable(test_binutils_common
    unit/test_binutils_common.cpp
  )
  target_link_libraries(test_binutils_common PRIVATE saturn_binutils_common)
  if(MSVC)
    target_compile_options(test_binutils_common PRIVATE /W3)
  else()
    target_compile_options(test_binutils_common PRIVATE -Wall -Wextra)
  endif()

  add_test(NAME binutils_common_unit
    COMMAND test_binutils_common
  )

  if(Python3_FOUND)
    add_test(NAME binutils_pipeline_e2e
      COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_binutils_pipeline.py"
        --class-exe "$<TARGET_FILE:class>"
        --clld-exe "$<TARGET_FILE:clld>"
        --objdump-exe "$<TARGET_FILE:saturn-objdump>"
        --orig-src "${HP48XGCC_ORIG_SOURCE_DIR}"
    )
  else()
    message(WARNING "Python3 not found: skipping binutils_pipeline_e2e CTest registration")
  endif()
endif()

if(HP48XGCC_BUILD_GCC AND HP48XGCC_BUILD_BINUTILS AND Python3_FOUND)
  add_test(NAME gcc_saturn_compile_e2e
    COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_gcc_compile.py"
      --xgcc-exe "$<TARGET_FILE:xgcc>"
      --clld-exe "$<TARGET_FILE:clld>"
      --objdump-exe "$<TARGET_FILE:saturn-objdump>"
      --orig-src "${HP48XGCC_ORIG_SOURCE_DIR}"
  )

  if(HP48XGCC_BUILD_TARGET_LIBS)
    add_test(NAME emu_c_runtime_e2e
      COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/emu/test_emu_c_runtime.py"
        --xgcc-exe "$<TARGET_FILE:xgcc>"
        --shlib-dir "$<TARGET_FILE_DIR:xgcc>/lib/hp48"
    )
    add_test(NAME hp49_target_e2e
      COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/emu/test_hp49_target.py"
        --xgcc-exe "$<TARGET_FILE:xgcc>"
        --lib-hp49-dir "$<TARGET_FILE_DIR:xgcc>/lib/hp49"
        --dl-hp49-dir "${CMAKE_BINARY_DIR}/download/hp49"
        --orig-src "${HP48XGCC_ORIG_SOURCE_DIR}"
    )
  endif()
endif()
