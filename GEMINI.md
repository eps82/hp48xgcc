# GNU C Compiler for HP48x calculators

This repository is based on hp48xgcc 1.0.2, a cross compiler made to run on Windows 95/NT/Linux in 1996 (32 bits) and generate binary code for the HP48x calculators. The purpose of this project is to modernize the original compiler to make it compilable on modern 64-bit Windows/Linux, and eventually add support for target HP49G

* The original project is in directory hp48xgcc-1.0.2-source
    * Files in this directory will not be modified with the exception of markdown files that may be added/updated
    * A more recent patch 20070812_patch_lib_source_libgcc_libgcc1.S is available, although instructions on how to use it are not available. Treat this with caution
    * Compilation instructions for the old environment (now obsolete) are available here hp48xgcc-1.0.2-source/saturn/doc/old-hp48xgcc.doc
    * gcc 2.7.2, the GNU C Compiler version on which hp48xgcc is based, is available in directory gcc-2.7.2/
* Submodule kasm is a modern Saturn assembler, with abundant information on the Saturn architecture available in the directory kasm/doc
* hp48xgcc will be modernized running on a Windows platform with Visual Studio/MSVC, but with modern PC Linux support in mind (it will eventually be tested on such OS)