# hp48xgcc (Modernized 64-Bit Edition)

A modernized **64-bit Windows (MSVC) & Linux (`x86_64` GCC/Clang)** GNU C cross-compiler toolchain for **HP48SX/GX** and **HP49G/HP50g** Saturn-based calculators, revitalized from the 1996 `hp48xgcc 1.0.2` (GCC 2.7.2 + CLASS/CLLD/objdump).

## Highlights

- **Native 64-bit host toolchain** on Windows (`x64` MSVC `LLP64` with `/we4311 /we4312 /we4302`) and Linux (`x86_64` `LP64`, tested on GCC 15.2 & Clang 21.1), plus Windows `x86`.
- **Zero-configuration relocatable driver (`xgcc`)**: automatically resolves `cpp`, `cc1`, `as`, `ld`, `specs`, target headers (`include/`), and target libraries (`lib/hp48/`, `lib/hp49/`) relative to its own executable path — no `-B`, `-I`, `-L`, or `GCC_EXEC_PREFIX` required.
- **Dual calculator target support**:
  - **HP48SX / HP48GX** (`-mhp48`, default): emits `"HPHP48-E"` binaries invoking `GCCLDD`.
  - **HP49G / HP49G+ / HP50g** (`-mhp49`): defines `__HP49__` / `__HP49G__`, emits `"HPHP49-C"` binaries invoking `GCCLDD49`, uses verified HP49G ROM entries (`rom_hp49.h`), HP49G display routines (`libgraph`), and portable BCD math (`libm_hp49.c`).
- **Clean-room C++17 binutils (`class`, `clld`, `objdump`)**: non-modifiable `LKV` library completely replaced with ISO C++17 STL and portable fixed-width little-endian `.o`/`.slo` serialization.
- **Hardened Saturn runtime & backend**: pure-Saturn 16/32/64-bit `libgcc1` (no HP48-only `HXSDIV` dependency), true two's-complement arithmetic right shifts, completed host BCD float folding, and fixes for long-standing 1995 backend bugs (including 4-bit-unit string builtins and frame-pointer optimization across branches).
- **100% bit-for-bit cross-OS parity**: all 14 HP48 & HP49G calculator binaries and shared libraries (`GCCLDD`, `GCCLDD49`, `lib*.sl`) are SHA-256 identical between Windows `x64` MSVC and Linux `x86_64` GCC.
- **Built-in Saturn CPU emulator test suite**: 5 automated CTest suites executing compiled & linked HP48 and HP49G C programs without external emulators or ROM files.

---

## Repository Layout

```text
hp48xgcc/
├── CMakeLists.txt              # Top-level CMake build (binutils + GCC + target libs + tests)
├── CMakePresets.json           # MSVC x64/x86 (VS/Ninja) & Linux GCC/Clang presets
├── src/
│   ├── binutils/               # Modernized C++17/C17 class, clld, objdump (no LKV)
│   ├── gcc/                    # CMake overlay over pristine gcc-2.7.2/ + fixed config/saturn
│   └── target/                 # Public headers, HP48 & HP49G runtime libs, GCCLDD & GCCLDD49
├── tests/
│   ├── unit/                   # Binutils & GCC compilation unit/E2E tests
│   └── emu/                    # Nibble-accurate Saturn CPU emulator + HP48/HP49G runtime tests
├── doc/
│   ├── feasibility.md          # Architectural feasibility report & roadmap
│   └── progress.md             # Phase-by-phase modernization log
├── gcc-2.7.2/                  # Pristine upstream GNU CC 2.7.2 source (unmodified)
└── hp48xgcc-1.0.2-source/      # Original 1996 reference archive (unmodified)
```

---

## Building

### Prerequisites
- **CMake** 3.20+
- **Python 3** (for end-to-end and Saturn emulator tests)
- **Windows**: Visual Studio 2022 or 2026 (C/C++ desktop workload, optional Ninja)
- **Linux**: GCC or Clang + `make` (or `ninja`)

### Windows (MSVC x64)
From an **x64 Native Tools Command Prompt for VS**:
```powershell
cmake --preset win-ninja-x64
cmake --build --preset win-ninja-x64
ctest --preset win-ninja-x64 --output-on-failure
```
Or with Visual Studio solution generation:
```powershell
cmake --preset win-msvc-x64
cmake --build --preset win-msvc-x64-release
```

### Linux (`x86_64` GCC or Clang)
```bash
cmake --preset linux-gcc-x64
cmake --build --preset linux-gcc-x64 -j$(nproc)
ctest --preset linux-gcc-x64 --output-on-failure
```
*(Use `linux-clang-x64` to build with Clang.)*

### Installing a Standalone Portable Toolchain
```bash
cmake --install build/linux-gcc-x64 --prefix /path/to/hp48xgcc-dist
```
On Windows:
```powershell
cmake --install build/win-ninja-x64 --prefix C:\tools\hp48xgcc
```
The resulting `bin/` directory is completely self-contained and relocatable, and `download/hp48/` + `download/hp49/` contain the binaries to transfer to your calculator.

---

## Usage

Always compile with **`-O2`** (the Saturn backend relies on the `-O2` optimization pass).

### Compile & Link for HP48SX/GX (default)
```bash
xgcc -O2 hello.c -lcore -o hello
xgcc -O2 mandel.c -lgraph -lm -o mandel
```

### Compile & Link for HP49G / HP49G+ / HP50g (`-mhp49`)
```bash
xgcc -mhp49 -O2 hello.c -lcore -o hello49
xgcc -mhp49 -O2 mandel.c -lgraph -lm -o mandel49
```

### Disassemble Object Files or Calculator Binaries
```bash
objdump -d hello.o          # CLASS syntax (default)
objdump --hp -d hello       # HP SASM syntax
```

### Running on Calculator / Emulator (Emu48, etc.)
1. Transfer the dynamic linker from `download/` into `{ HOME }`:
   - **HP48**: transfer `download/hp48/GCCLDD` as `GCCLDD`
   - **HP49G / HP50g**: transfer `download/hp49/GCCLDD49` as `GCCLDD49`
2. Transfer any `.sl` shared libraries referenced by your program (typically `libgcc.sl`, `libc.sl`, and optionally `libcore.sl`, `libgraph.sl`, `libm.sl`, `libmalloc.sl`) from `download/hp48/` or `download/hp49/` into `{ HOME }` (or the program's directory).
3. Transfer your compiled executable (e.g., `hello` or `hello49`) and execute it on the calculator!

---

## Automated Test Suite

Running `ctest` executes 5 test suites covering the full stack:
1. `binutils_common_unit` — C++17 `Str`, `NibStr`, fixed-width little-endian `BinaryIO`, `ObjectFile`, and BCD FP helpers.
2. `binutils_pipeline_e2e` — Assembling `GCCLDD.s`, `crt0.s`, `len1..3.S`, static/shared linking, macros, CRLF, `"HPHP48-E"`/`"HPHP49-C"` headers, and `objdump`.
3. `gcc_saturn_compile_e2e` — BCD float constant folding, 64-bit `TImode` constants, all 14 original C samples, and full C-to-HP48 binary link.
4. `emu_c_runtime_e2e` — Executes 7 compiled & linked HP48 C programs on `tests/emu/saturn_emu.py` (recursion, 8/16/32/64-bit arithmetic, signed/unsigned `/` and `%`, constant & variable shifts, sign/zero extensions, relocations, `libc`, `libmalloc`, host float folding).
5. `hp49_target_e2e` — Verifies `GCCLDD49`, all 6 HP49G `.sl` libraries, `-mhp49` driver macros/headers, 34 HP49G floating-point & `libm` transcendental checks, HP49G `libgraph` LCD DMA/restore, and original samples built for HP49G.

---

## Licensing

- Upstream GCC 2.7.2 (`gcc-2.7.2/`) and Saturn backend (`src/gcc/`) are licensed under the **GNU General Public License v2** (`GPL-2.0`).
- HP48/HP49G target runtime libraries (`src/target/`) are licensed under the **GNU Library/Lesser General Public License v2** / **GPL-2.0** (with `GCCLDD`/`GCCLDD49` in the public domain).
- Modernized binutils (`src/binutils/`) remove the non-modifiable `LKV` library cleanly.
