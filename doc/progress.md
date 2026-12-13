# `hp48xgcc` Modernization Progress Log

Tracking progress against the roadmap in [`doc/feasibility.md`](feasibility.md).

## Phase Status Overview

| Phase | Description | Status | Notes |
| :---: | :--- | :--- | :--- |
| **Phase 0** | Repository scaffolding, directory layout & CMake presets | **Complete** | Top-level CMake, presets for MSVC x64/x86 & Linux GCC/Clang, overlay layout over pristine `gcc-2.7.2/` & `hp48xgcc-1.0.2-source/`. |
| **Phase 1** | Modernize binutils (`class`, `clld`, `objdump`) — C++17, remove `LKV`, fixed-width `.o`/`.slo` | **Complete** | Zero-warning MSVC x64 & x86 builds; `LKV` fully replaced with C++17 STL + fixed-width LE I/O; CTest unit & E2E pipeline tests passing. |
| **Phase 2** | Bring up GCC 2.7.2 + fixed `config-saturn` via CMake (Win32 MSVC & Linux `x86_64`) | **Complete** | Full CMake overlay (`src/gcc/`) builds all 14 generators, `cpp`, `cc1`, and `xgcc` (with auto-prefix discovery); 14 C samples, BCD FP folding, and full C-to-HP48 binary link (`hello`) passing in CTest. |
| **Phase 3** | Native 64-bit Windows (`x64` MSVC `LLP64`) hardening for GCC core | **Complete** | `obstack.h` `PTR_INT_TYPE=ptrdiff_t`, 64-bit `HOST_WIDE_INT` fixes (`%W1`, `strtoll`, `CONST_INT` TImode), `/we4311 /we4312 /we4302` zero errors, 13/15 byte-identical `.s` parity with `x86` (`hello.c` strictly smaller via inline 64-bit immediate). |
| **Phase 4** | Target runtime libraries, clean `libgcc1` & automated Saturn emulator tests | Pending | Re-implement missing `libgcc1` helpers cleanly; reuse `kasm` emulator harness. |
| **Phase 5** | HP49G target support (`rom_hp49.h`, `GCCLDD49`, `"HPHP49-C"`, `libgraph`) | Pending | Verified against `kasm/kasm/share/entry49.a`. |
| **Phase 6** | Linux verification, CI & polish | Pending | GitHub Actions matrix (MSVC `x64` + Ubuntu `x86_64`). |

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



