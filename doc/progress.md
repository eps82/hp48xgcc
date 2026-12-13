# `hp48xgcc` Modernization Progress Log

Tracking progress against the roadmap in [`doc/feasibility.md`](feasibility.md).

## Phase Status Overview

| Phase | Description | Status | Notes |
| :---: | :--- | :--- | :--- |
| **Phase 0** | Repository scaffolding, directory layout & CMake presets | **Complete** | Top-level CMake, presets for MSVC x64/x86 & Linux GCC/Clang, overlay layout over pristine `gcc-2.7.2/` & `hp48xgcc-1.0.2-source/`. |
| **Phase 1** | Modernize binutils (`class`, `clld`, `objdump`) — C++17, remove `LKV`, fixed-width `.o`/`.slo` | **Complete** | Zero-warning MSVC x64 & x86 builds; `LKV` fully replaced with C++17 STL + fixed-width LE I/O; CTest unit & E2E pipeline tests passing. |
| **Phase 2** | Bring up GCC 2.7.2 + fixed `config-saturn` via CMake (Win32 MSVC & Linux `x86_64`) | Pending | Next milestone (overlay `src/gcc/` over `gcc-2.7.2/`). |
| **Phase 3** | Native 64-bit Windows (`x64` MSVC `LLP64`) hardening for GCC core | Pending | `intptr_t` / 64-bit `HOST_WIDE_INT` audit + bit-for-bit parity check. |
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

