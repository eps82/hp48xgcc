if(HP48XGCC_BUILD_BINUTILS)
  add_subdirectory(binutils)
endif()

if(HP48XGCC_BUILD_GCC)
  add_subdirectory(gcc)
endif()

if(HP48XGCC_BUILD_TARGET_LIBS)
  add_subdirectory(target)
endif()
