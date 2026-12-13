# `hp48xgcc` Modernization Progress Log

Tracking progress against the roadmap in [`doc/feasibility.md`](feasibility.md).

## Phase Status Overview

| Phase | Description | Status | Notes |
| :---: | :--- | :--- | :--- |
| **Phase 0** | Repository scaffolding, directory layout & CMake presets | **Complete** | Top-level CMake, presets for MSVC x64/x86 & Linux GCC/Clang, overlay layout over pristine `gcc-2.7.2/` & `hp48xgcc-1.0.2-source/`. |
| **Phase 1** | Modernize binutils (`class`, `clld`, `objdump`) — C++17, remove `LKV`, fixed-width `.o`/`.slo` | **Complete** | Zero-warning MSVC x64 & x86 builds; `LKV` fully replaced with C++17 STL + fixed-width LE I/O; CTest unit & E2E pipeline tests passing. |
| **Phase 2** | Bring up GCC 2.7.2 + fixed `config-saturn` via CMake (Win32 MSVC & Linux `x86_64`) | **Complete** | Full CMake overlay (`src/gcc/`) builds all 14 generators, `cpp`, `cc1`, and `xgcc` (with auto-prefix discovery); 14 C samples, BCD FP folding, and full C-to-HP48 binary link (`hello`) passing in CTest. |
| **Phase 3** | Native 64-bit Windows (`x64` MSVC `LLP64`) hardening for GCC core | **Complete** | `obstack.h` `PTR_INT_TYPE=ptrdiff_t`, 64-bit `HOST_WIDE_INT` fixes (`%W1`, `strtoll`, `CONST_INT` TImode), `/we4311 /we4312 /we4302` zero errors, 13/15 byte-identical `.s` parity with `x86` (`hello.c` strictly smaller via inline 64-bit immediate). |
| **Phase 4** | Target runtime libraries, clean `libgcc1` & automated Saturn emulator tests | **Complete** | All 8 HP48 target deliverables (`GCCLDD`, `crt0.o`, `libgcc`, `libc`, `libcore`, `libgraph`, `libm`, `libmalloc`) built via CMake; pure-Saturn `libgcc1` (no `HXSDIV`), true `ashr`, completed `saturn.c` float stubs, fixed 4-bit-unit string builtins, and 7-suite Saturn CPU emulator test suite passing `4/4` on `x64` & `x86`. |
| **Phase 5** | HP49G target support (`rom_hp49.h`, `GCCLDD49`, `"HPHP49-C"`, `libgraph`) | **Complete** | `-mhp48`/`-mhp49` driver/backend/linker flags; `rom_hp49.h` & `GCCLDD49` verified against `kasm/kasm/share/entry49.a`; HP49G `libgraph`, portable `libm_hp49.c`, dual HP48/HP49G library builds, `frame_pointer_used_between_p` `JUMP_INSN` bugfix, and `5/5` CTests passing (including 34 HP49G FP/libm + LCD emulator checks). |
| **Phase 6** | Linux verification, install/packaging & documentation | **Complete** | Verified in WSL2 Ubuntu (`x86_64`, **GCC 15.2.0** & **Clang 21.1.8**) with `5/5` CTests passing; fixed `LP64` `uint64_t` overload ambiguity and glibc `sys_nerr` removal; verified **14/14** SHA-256 bit-for-bit parity between Windows `x64` and Linux `x86_64`; added relocatable `cmake --install` rules and `README.md`. |
| **IDE A–C** | VS Code IDE & C source-level debugging (`ostrich48`) | **Complete** | **Milestone A** (`xgcc` build/load/eval, auto `GCCLDD[49]` + `.sl` install, IntelliSense/snippets/diagnostics), **Milestone B / Tier 1** (`cc1 -g` `.file`/`.loc`/`.func` + `class` `DBG1`/`DBG2` + `clld --debug-map <.dbg.json>`, dynamic `GCCLDD` `code_base` hook, `R1`/`D1` unwinding, recursion-safe C stepping), and **Milestone C / Tier 2** (STABS type/var pipeline, `C Locals`/`C Globals` scopes, structs/arrays/pointers, 16-nibble Saturn BCD float decoding); verified on real HP49G ROM (`6/6` CTests). |

---

## Phase 0 Log
- Verified pristine upstream `gcc-2.7.2/` (1,032 tracked files, includes pre-generated `c-parse.c`, `bi-parser.c`, `c-gperf.h`) and untouched `hp48xgcc-1.0.2-source/`.
- Created modernized parallel tree under `src/` (`binutils/`, `gcc/`, `target/`) and `tests/` (`unit/`, `samples/`, `emu/`).
- Adopted an **overlay architecture** for `src/gcc/`: unmodified upstream files remain untouched in `gcc-2.7.2/`, while Saturn backend files live in `src/gcc/config/saturn/`, host configs in `src/gcc/config/host/`, and patched GCC files in `src/gcc/overrides/`.
- Added root `CMakeLists.txt`, component `CMakeLists.txt` scaffolds, `CMakePresets.json` (VS 2026 x64/x86, VS 2022 x64, Linux GCC/Clang x64), and updated `.gitignore`.
- Verified `cmake --preset win-ninja-x64` configures cleanly on Windows MSVC.

## Phase 1 Log
- Created clean-room ISO C++17 `src/binutils/common/` library completely replacing the non-modifiable `LKV` library:
  - `str.{hpp,cpp}` (`std::string`-backed, embedded-NUL safe for CLASS macros, hex/bin/dec parsing, octal escape implosion)
  - `binary_io.{hpp,cpp}` (explicit fixed-width little-endian `uint8_t`/`uint32_t`/`uint64_t`/`f64` serialization for portable `.o`/`.slo` files across 32-bit, Win64 `LLP64`, and Linux `LP64`)
  - `nib_str.{hpp,cpp}` (`std::vector<uint8_t>`-backed nibble buffer; removed obsolete GCC Named Return Value extension and `bcopy`/`strings.h`)
  - `object.{hpp,cpp}` (`std::list`/`std::map`-backed `ObjectFile`, `Symbol`, `Reloc`, `Import`)
  - `source_line.{hpp,cpp}`, `fp_support.{h,c}` (ISO C17, no CRT `strrev` clash), `compat_error.{hpp,cpp}`, `version.cpp`
- Ported `class` (`src/binutils/class/class.cpp`) and `clld` (`src/binutils/clld/{clld.hpp,clld.cpp,resolve.cpp}`):
  - Fixed `big_endian()` triple-read bug (`*(lword+1)`) and 8-byte over-read on LP64.
  - Fixed MSVC-illegal VLA (`incfile`), LP64 `unsigned int` vs `(unsigned long)~0` infinite loop, `index()+1 == ~0` wrap bug, fixed 200-char line buffer, CRLF line endings, Windows `\` paths, and `ios::bin`.
  - Added `-hp49` / `--hp49` header support (`"HPHP49-C"`) in `clld` alongside default HP48 (`"HPHP48-E"`).
- Ported `objdump` (`src/binutils/objdump/{objdump.cpp,disasm.h,disasm.c}`):
  - Eliminated `bool.cc` probe and `<unistd.h>` / missing `O_BINARY` bug; added `"HPHP49-"` binary support and `--hp` / `--class` disassembly flags.
- Added CTest suite (`tests/unit/test_binutils_common.cpp` and `tests/unit/test_binutils_pipeline.py`) verifying unit primitives, `GCCLDD.s`, `len1.S`–`len3.S`, `crt0.s`, multi-module static/shared linking, macros, CRLF, `"ABCD"` literal decoding, and `objdump` output.

## Phase 2 Log
- Created unified host configuration `src/gcc/config/host/xm-host.h` supporting Windows MSVC (`x86`/`x64`) and Linux (`x86_64`), fixing UCRT `X_OK` crash (`#define X_OK 4` on `_WIN32`) and setting `OBJECT_SUFFIX ".o"`.
- Ported and fixed Saturn target backend in `src/gcc/config/saturn/` (`local-hp48.h`, `saturn.c`, `saturn.md`):
  - Reordered `struct saturn_real` to a consistent 16-byte layout on all 32/64-bit ABIs (preventing `CONST_DOUBLE` RTL overflow).
  - Fixed `RETURN_POPS_ARGS`, `bcopy` -> `memcpy`, `HOST_WIDE_INT` print formats, `fake_indexed_addressing` OOB read, `saturn_real_add` struct mismatch, `saturn_real_div` arity bug, `saturn_real_from_ulong` `data[15]` buffer overflow, `saturn_real_from_uint` mantissa scale, `saturn_real_cmp` sign/exponent bugs, `REAL_VALUE_NEGATIVE`, `saturn_output_ascii` unsigned octal cast, and `saturn.md` (`___extendti` typo & `negti2` mode mismatch).
- Created minimal overlay in `src/gcc/overrides/` over pristine `gcc-2.7.2/`:
  - `rtl.c` (`BITS_PER_FLOAT_BYTE` patch) and `real.c` (`EXTERNAL_REAL_EMULATION` patch) matching `patches-2.7.2`.
  - `getpwd.c` (portable `_getcwd`/`getcwd`), `spawnv.c` (`intptr_t` process handles, space/quote escaping, `hp48_get_exe_dir`), and `gcc.c` (auto-resolving `GCC_EXEC_PREFIX` from executable directory, proper Win32 `_cwait` exit-code handling).
- Authored `src/gcc/CMakeLists.txt` building all 11 `gen*` tools, 3 `bi-*` tools, `cpp`, `cc1`, and `xgcc` (staging `specs`, `as`, and `ld` alongside `xgcc`).
- Added `tests/unit/test_gcc_compile.py` (CTest `gcc_saturn_compile_e2e`): verified BCD float constant folding, all 14 original C samples, and a full C-to-HP48 executable link (`hello` -> 965 bytes, linked against `libgcc.sl` + `GCCLDD`) with `3/3` tests passing on MSVC x86.

## Phase 3 Log
- Fixed 64-bit Windows `LLP64` `obstack` pointer truncation crash (`0xC0000005` / `0xC0000374` in `gen*` tools):
  - Created `src/gcc/overrides/obstack.h` (`PTR_INT_TYPE` set to `ptrdiff_t`, fixed `(int)` truncation in `obstack_free`) and `src/gcc/overrides/obstack.c`.
  - Pre-included `overrides/obstack.h` from `src/gcc/config/host/xm-host.h` so every translation unit sees the identical 88-byte `struct obstack` layout before upstream `gcc-2.7.2/obstack.h` can be picked up via relative include search.
- Fixed x64 UCRT declaration conflict in `src/gcc/overrides/gcc.c` (guarded `extern int execv(), execvp();` with `#ifndef _WIN32`).
- Fixed 64-bit `HOST_WIDE_INT` (`long long`) constant codegen bugs uncovered by `x64` vs `x86` assembly diffing:
  - `src/gcc/config/saturn/saturn.md` & `saturn.c`: Added `'W'` operand format (`$%016llx`) for `movti`, switched integer print formats to `%lld`, fixed `case 16:` (`TImode` `CONST_INT`) in `saturn_output_addr_const` (preventing OOB jump into `CONST_DOUBLE`), and updated `CONST_DOUBLE` formatting for 64-bit `HOST_WIDE_INT` (eliminating all `C4477` warnings in `saturn.c`).
  - `src/gcc/overrides/rtl.c`: Switched `read_rtx` `'w'` parsing from 32-bit `atol()` to `strtoll()` when `HOST_BITS_PER_WIDE_INT > HOST_BITS_PER_INT`.
- Enforced pointer-truncation diagnostics as hard errors (`/we4311 /we4312 /we4302`) in `src/gcc/CMakeLists.txt` — clean 147/147 target build on MSVC `x64` with zero pointer-truncation errors.
- Enabled `HP48XGCC_BUILD_GCC=ON` by default in `CMakeLists.txt` and all `x64`/`x86` presets in `CMakePresets.json`.
- Added 64-bit constant & bitfield regression test (`test_64bit_constants_and_bitfields`) to `tests/unit/test_gcc_compile.py`.
- Verified `3/3` CTest passing on both `build/win-ninja-x64` and `build/win-ninja-x86`, and cross-checked all 15 original C samples:
  - `13/15` produce byte-for-byte identical `.s` assembly between `x64` and `x86`.
  - `hello.c` emits cleaner inline `move.16 #$ffffff00000fffff,c` on `x64` (saving constant pool + 16 nibbles of stack frame; verified via `objdump`).
  - `reverse.c` differs only in equivalent register allocation ordering (`r0`/`r1`/`r3`).

## Phase 4 Log
- Ported HP48 public headers (`src/target/include/`) and runtime library sources (`src/target/lib-source/`) into a clean CMake build (`src/target/CMakeLists.txt`), building and staging `GCCLDD`, `crt0.o`, `libgcc`, `libc`, `libcore`, `libgraph`, `libm`, and `libmalloc` alongside `xgcc`.
- Added automatic `<exe_dir>/include` discovery in `src/gcc/overrides/gcc.c`, allowing zero-flag compilation and linking (`xgcc -O2 hello.c -lcore -o hello`) with no `-I`, `-L`, or `-B` flags.
- Rewrote `src/target/lib-source/libgcc/libgcc1.S` as clean, pure-Saturn assembly (zero HP48-only ROM `HXSDIV` dependency, ready for HP49G):
  - Sign-extension: `___extendti` (fixed positive-path `P=7` restoration bug), `___extenddi`, `___extendsi`, `___extendsidi2`; fixed `saturn.md` `extendhiti2` (`#1,p`) and added `extendsiti2`.
  - Variable shifts (`___ashldi2`, `___lshrdi2`, `___ashrdi2`, `___ashlti2`, `___lshrti2`, `___ashrti2`) preserving `C` via hardware `RSTK` (`push`/`pop`), plus true two's-complement arithmetic right shift (`~lshr(~x, n)`) for both variable and constant shifts (`saturn.c:output_shift_insn`).
  - Bitwise XOR (`___xorhi3`, `___xorsi3`, `___xordi3`, `___xorti3`), multiplication (`___mulsi3`, `___mulpdi3`, `___muldi3`, `___multi3`), and pure-Saturn 64-bit unsigned/signed division & modulo (`___udivsi3`/`___umodsi3`/`___divsi3`/`___modsi3`/`___udivdi3`/`___umoddi3`/`___divdi3`/`___moddi3`/`___udivti3`/`___umodti3`/`___divti3`/`___modti3`).
- Completed host constant-folding float routines in `src/gcc/config/saturn/saturn.c` & `local-hp48.h`: fixed `saturn_real_ldexp` (`x * 2^n` instead of `x * n`), implemented `saturn_real_to_int`, `saturn_real_fix`, `saturn_real_unsigned_fix`, `saturn_real_rndzint`, and 16-nibble BCD pack/unpack (`saturn_real_{to,from}_{float,double}`).
- Fixed two additional real compiler/binutils bugs uncovered by emulator execution:
  - Disabled GCC's broken 8-bit-unit string builtins (`-fno-builtin` by default in `src/gcc/specs`) which truncated constant `strcpy`/`memcpy` lengths in half on 4-bit-unit Saturn.
  - Fixed `DImode` unsigned high-bit `dcr.8` emission in `saturn.c:saturn_output_addr_const` and two opcode decoding bugs (`CRnEX` and `rSRB.F`) in `src/binutils/objdump/disasm.c`.
- Built self-contained nibble-accurate Saturn CPU emulator + `clld`/`GCCLDD` binary loader (`tests/emu/saturn_emu.py`) and 7-suite C runtime execution test (`tests/emu/test_emu_c_runtime.py`, CTest `emu_c_runtime_e2e`) verifying recursion, 8/16/32/64-bit arithmetic, signed/unsigned `/` and `%`, constant & variable shifts, extensions, relocations, `libc`, `libmalloc`, and host float folding.
- Enabled `HP48XGCC_BUILD_TARGET_LIBS=ON` by default in `CMakeLists.txt` and `CMakePresets.json`; verified `4/4` CTest suites passing on both `win-ninja-x64` and `win-ninja-x86`.

## Phase 5 Log
- Added first-class HP49G target selection (`-mhp48` default / `-mhp49`) across the entire toolchain:
  - `src/gcc/config/saturn/local-hp48.h`: Added `TARGET_HP49` (`-mhp49` / `-mhp48`) to `TARGET_SWITCHES`.
  - `src/gcc/specs`: Defined `__HP49__` + `__HP49G__` under `-mhp49` (vs `__HP48__` by default) and forwarded `-hp49` to `clld`.
  - `src/gcc/overrides/gcc.c`: Automatically prepends `<bin>/lib/hp49/` vs `<bin>/lib/hp48/` to `startfile_prefixes` based on `-mhp49`/`-mhp48`, enabling zero-flag HP49G builds (`xgcc -mhp49 -O2 hello.c -lcore -o hello49`).
  - `src/binutils/clld/clld.cpp`: Emits `"HPHP49-C"` binary headers and `DOIDNT "GCCLDD49"` dynamic linker invocations under `-hp49`.
- Created verified calculator ROM headers and HP49G dynamic linker from `kasm/kasm/share/entry49.a` and `kasm/doc/hp49g_hp48gii_listing.txt`:
  - `src/target/lib-source/include/rom_hp48.h`, `rom_hp49.h`, and `rom.h` dispatcher (`CK1NOLASTWD=26297`, `CKandDISPATCH1=26328`, `GPErrjmpC=266DB`, `setmemerr=04FB6`, `d0_row1=2677C`, `DispOn=2679F`, `LINECOUNTg=8069A`, `SPLITA=31131`, `SPLITAC=31187`, `TST15=3125D`, `ADDF=315BB`, `MULTF=316FD`, `DIVF=31756`, `SQRTF=317EE`).
  - `src/target/lib-source/gccldd/GCCLDD49.s` assembled into `download/hp49/GCCLDD49`.
- Added HP49G display & math library support:
  - `src/target/lib-source/libgraph/{detect.S, lcd.S}`: Added `#ifdef __HP49__` paths using HP49G `LINECOUNTg` (`0x8069A`), `d0_row1` (`0x2677C`), and `DispOn` (`0x2679F`) instead of HP48-only `0x00029`/`INITDISP`.
  - `src/target/lib-source/libm/libm_hp49.c`: Implemented all 20 transcendental and rounding math functions portably on top of supported HP49G ML arithmetic (`ADDF`/`MULTF`/`DIVF`/`SQRTF`), eliminating all unsupported bank-0 HP48 math jump-table addresses.
  - Updated `src/target/CMakeLists.txt` to build and stage complete dual target suites (`lib/hp48/` + `download/hp48/` and `lib/hp49/` + `download/hp49/`).
- Fixed a 31-year-old frame-pointer corruption bug in `src/gcc/config/saturn/saturn.c:frame_pointer_used_between_p` (uncovered by Saturn emulator execution of `exp()`): added `JUMP_INSN` and `BARRIER` checks so `optimize_adjacent_addition()` never merges `D1` frame-pointer adjustments across branches.
- Extended `tests/emu/saturn_emu.py` with 15-digit decimal ML floating-point (`SPLITA`, `SPLITAC`, `ADDF`, `MULTF`, `DIVF`, `SQRTF`, `TST15`) and HP49G display (`d0_row1`, `DispOn`) ROM traps, and added `tests/emu/test_hp49_target.py` (CTest `hp49_target_e2e`).
- Verified `5/5` CTest suites passing on both `win-ninja-x64` and `win-ninja-x86`.

## Phase 6 Log
- Verified full Linux `x86_64` (`LP64`) builds and all `5/5` CTest suites in WSL2 Ubuntu under **both GCC 15.2.0 (`linux-gcc-x64`) and Clang 21.1.8 (`linux-clang-x64`)**:
  - Fixed `LP64` `Symbol(..., uint64_t)` overload ambiguity in `tests/unit/test_binutils_common.cpp` (`unsigned long long` vs `uint64_t`).
  - Fixed glibc 2.32+ `sys_nerr` removal in `src/gcc/overrides/gcc.c` (`pfatal_with_name`, `perror_with_name`, `perror_exec` now call `my_strerror(errno)` directly under `HAVE_STRERROR`).
  - Added `-Wno-deprecated-non-prototype` for Clang builds of legacy K&R GCC 2.7.2 sources in `src/gcc/CMakeLists.txt`.
- Verified **14 / 14 SHA-256 bit-for-bit binary parity** across all HP48 and HP49G deliverables (`GCCLDD`, `GCCLDD49`, and all 12 `.sl` shared libraries) between Windows `x64` MSVC (`LLP64`) and Linux `x86_64` GCC 15.2 (`LP64`).
- Added complete relocatable `cmake --install` rules in `src/gcc/CMakeLists.txt` (`as`/`ld`) and `src/target/CMakeLists.txt` (`include/`, `lib/hp48/`, `lib/hp49/`, `download/hp48/`, `download/hp49/`) and verified standalone installed `xgcc` compiling & linking both HP48 (`HPHP48-E`) and HP49G (`HPHP49-C`) binaries on both Windows `x64` and Linux `x86_64`.
- Authored top-level `README.md` with build, install, `-mhp48`/`-mhp49` usage, calculator deployment, and test documentation.

## Post-Phase 6 Optimization Pass
- Prototyped, benchmarked, implemented, and verified 6 Saturn backend optimizations (documented in `doc/optimizations.md`, benchmarked via `tests/emu/bench_optimizations.py`):
  1. Immediate `±1..±16` operands (`inc`/`dec`/`add #n`/`sub #n`) in `add{hi,si,di,ti}3`.
  2. Safe leaf-function `___prologue`/`___epilogue` elision (`rtn` directly).
  3. Relative `bra.3`/`bra.4` intra-function jumps (0 relocations) and direct short conditional `GOYES` branches via GCC `shorten_branches()` + conservative Saturn nibble-length estimator `saturn_insn_length()`.
  4. Per-path dead-register restore elision in `cmp_jmp` and `movpdi` (`REG_DEAD` + `saturn_reg_dead_at()`).
  5. Single-instruction `?ABIT`/`?CBIT` (`bbs`/`bbc`) for 4/8/16-bit signed comparisons against zero.
  6. Raised `saturn_add_unroll` threshold from `64` to `112`.
- Fixed 3 latent upstream compiler bugs uncovered during optimization benchmarking (`sub{hi,si,di,ti}3` erroneous `%` commutative constraint, signed `<= 0` zero-value corruption when live, and `R1` `STACK_POINTER_REGNUM` missing from `FIXED_REGISTERS`), with regression coverage added to `tests/emu/test_emu_c_runtime.py`.
- Achieved **−5.5% to −44.6%** execution-step reductions, **−15.9% to −27.1%** binary-size reductions across control-flow benchmarks, **−27.3%** size reduction on `libc.sl`, and **−9.4%** (−1,083 B) on `hp49/libm.sl`.
- Verified `5/5` CTest suites passing on `win-ninja-x64`, `win-ninja-x86`, `linux-gcc-x64`, and `linux-clang-x64`, with 12/12 SHA-256 bit-for-bit parity across all 64-bit host builds.

## VS Code IDE & C Debugging Integration Log (`ostrich48` Milestones A, B & C)
- **Milestone A (Compiler, Build & Emulator Deploy):**
  - Integrated `hp48xgcc` into `ostrich48` via `ExternalProject_Add` (`OSTRICH48_BUILD_HP48XGCC=ON`), installing the relocatable toolchain (`bin/xgcc`, `bin/include/`, `bin/lib/{hp48,hp49}/`, `download/{hp48,hp49}/`) into `build/<preset>/hp48xgcc/`.
  - Added `vscode-extension/xgccProvider.js` with auto-discovery, `#include`-based library auto-linking (`-lcore`, `-lgraph`, `-lm`, `-lmalloc`), `// @hp48xgcc:` flag directives, live `xgcc -fsyntax-only` diagnostics on save, hover/autocomplete for `<hp48/*.h>`, C snippets, `xgcc` VS Code Task Provider + `hp48xgcc` Problem Matcher, `Configure C/C++ IntelliSense`, and automatic `GCCLDD[49]` + `.sl` installation into `{ HOME }`.
- **Milestone B (Tier 1 — C Breakpoints, Line Stepping & Call-Stack Unwinding):**
  - **`cc1` (`src/gcc/config/saturn/local-hp48.h`, `saturn.c`, `specs`):** Enabled `DBX_DEBUGGING_INFO` hooks so `-g` emits `.file`, `.loc`, `.func <name>,<frame_size>,<is_leaf>`, `.endfunc`, and `.stabs` while forwarding `-g` to `clld` (non-`-g` builds remain byte-identical).
  - **`class` & `ObjectFile` (`src/binutils/class/class.cpp`, `src/binutils/common/object.{hpp,cpp}`):** Parsed `.file`/`.loc`/`.func`/`.endfunc` and appended an optional backward-compatible `DBG1`/`DBG2` debug trailer to `.o` files.
  - **`clld` (`src/binutils/clld/clld.cpp`):** Added `-g` and `--debug-map <file.dbg.json>` emitting base-relative functions, line ranges, and symbols into `.dbg.json`.
  - **`emu48_core` & `ostrich48-server`:** Added dynamic `GCCLDD`/`GCCLDD49` `code_base` entry hook (`PC=(A)` with `A == R3`), `R1 + (frame_size - 10)` canonical frame-pointer + `D1`/`RSTK` call-stack unwinding, and native-speed C `stepIn`, `next`, and recursion-safe `stepOut`.
- **Milestone C (Tier 2 — STABS Variable Inspection & Saturn BCD Decoding):**
  - Extended `class` (`DBGSTAB`), `ObjectFile` (`DBG2`), and `clld` (`version: 2` `.dbg.json`) to capture and relocate `.stabs` records (including resolving `N_GSYM` globals against exported `_<name>` symbols).
  - Added zero-dependency C11 STABS type/variable inspector (`server/stabs.{h,c}`) wired into DAP `scopes` / `variables` (`C Locals` per selected Call Stack frame + `C Globals`), supporting primitives, pointers (with `char *` string preview), arrays, structs/unions, bitfields, and 16-nibble Saturn BCD `float`/`double` decoding.
  - Verified end-to-end on real HP49G ROM via `tests/test_xgcc_e2e.py` (`6/6` CTests passing).






