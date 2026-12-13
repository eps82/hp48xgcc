# `hp48xgcc` 64-Bit Modernization & HP49G Porting Feasibility Report

## Executive Summary

This report analyzes the source tree of **`hp48xgcc` v1.0.2 (1994–1996)** by Alex T. Ramos (with `CLASS`/`CLLD`/`LKV` by Lutz Vieweg and `objdump`/FP libraries by Eddie C. Dost) to assess the feasibility of porting the toolchain to modern 64-bit **Windows (Visual Studio / MSVC)** and **Linux (GCC / Clang)** hosts, and subsequently adding **HP49G** target support.

### Overall Feasibility Verdict

| Subsystem | Scope (LOC) | 64-Bit Port Feasibility | Estimated Effort | Primary Blocker / Risk |
| :--- | :---: | :--- | :--- | :--- |
| **Binutils (`class`, `clld`, `objdump`)** | ~7,252 (+2,583 LKV) | **High** | Low–Moderate (1–2 weeks) | `LKV` license prohibits distributing modified versions; raw host-type `.o`/`.slo` binary serialization breaks across 32-bit/LP64/LLP64; pre-ISO C++ idioms & GCC extensions. |
| **Target Runtime & Libraries (`lib-source`, `include`)** | ~3,202 | **High** | Low for HP48; Moderate for HP49G | Built by the cross-compiler itself; HP49G requires remapping relocated ROM entry points, replacing `HXSDIV`, updating `"HPHP49-C"` headers, and adapting `libgraph`. |
| **GCC Saturn Backend (`config-saturn`)** | ~3,565 | **Moderate–High** (on GCC 2.7.2)<br>**Very Low** (on modern GCC/LLVM) | Moderate (1–2 weeks for backend fixes) | `BITS_PER_UNIT 4`, `cc0`, and custom BCD float emulation (`struct saturn_real`) are incompatible with modern GCC (11+) and LLVM; `struct saturn_real` padding causes a 64-bit `CONST_DOUBLE` overflow. |
| **Compiler Core (`xgcc`, `cc1`, `cccp`)** | ~300,000+ (external GCC 2.7.2) | **Moderate** (Linux `LP64` / Win32 `x86`)<br>**Moderate–Hard** (Win64 `LLP64` MSVC) | Moderate–High (3–6 weeks) | Upstream GCC 2.7.2 is **not bundled** in the repo; GCC 2.7.2 never supported 64-bit Windows `LLP64` (`sizeof(long) == 4 < sizeof(void*) == 8`), causing pervasive pointer-truncation hazards on `x64` MSVC unless audited to `intptr_t`/`HOST_WIDE_INT = int64_t`. |

### Key Conclusions & Recommendations

1. **Modernizing `hp48xgcc` is feasible, but must be split into two distinct engineering tracks**:
   - **Track A (Host Binutils — Immediate Win)**: Rewrite `class` and `clld` off the legally non-modifiable `LKV` library onto ISO C++17 STL (`std::string`, `std::vector`/`std::list`, `std::map`), replace host-dependent binary `.o`/`.slo` serialization with explicit fixed-width little-endian I/O, and port `objdump` to standard C17/C++17 under **CMake**. This cleanly compiles natively on 64-bit MSVC and 64-bit Linux GCC/Clang.
   - **Track B (Compiler Core — Phased GCC 2.7.2 Modernization)**: Because Saturn is a **4-bit nibble-addressed CPU** (`BITS_PER_UNIT 4`) with **64-bit BCD floating point**, Alex Ramos's battle-tested `config-saturn` backend **cannot** be dropped into modern GCC (11–14+) or LLVM without a ground-up compiler rewrite. The pragmatic baseline is to vendor **upstream GNU GCC 2.7.2** (GPLv2) into a new top-level modernized source tree (leaving `hp48xgcc-1.0.2-source/` strictly untouched per repository policy), wrap its build in **CMake** (eliminating Unix shell/Autoconf dependencies on Windows), fix all 64-bit and latent backend bugs in `config-saturn`, and bring up:
     - **Milestone 1**: Native `x86_64` Linux (`LP64`) + `x86` Win32 MSVC (runs natively on 64-bit Windows via WOW64, immediately validating the entire pipeline without waiting for a full 300k-LOC `LLP64` audit).
     - **Milestone 2**: Full native `x64` MSVC (`LLP64`) support via systematic `intptr_t` / 64-bit `HOST_WIDE_INT` remediation in the vendored GCC 2.7.2 C core (`cccp`, `xgcc`, `cc1`).
2. **Do NOT apply `20070812_patch_lib_source_libgcc_libgcc1.S.txt` blindly**: Inspection uncovered **four concrete defects** in that patch (a syntax-breaking `jsr $HXSDIV` double-`$`, logical `lsr.w` used for arithmetic signed right shifts, a nibble-7 truncation bug in `___moddi3`, and unsigned division used for signed modulo). Re-implement those missing helpers cleanly with unit tests instead.
3. **Keep `class` + `clld` alongside `kasm` (complementary roles)**: `kasm` is a monolithic MASD/SASM single-module assembler, whereas `hp48xgcc` emits Motorola-style CLASS assembly and relies heavily on `clld` + `GCCLDD` for separate compilation and on-calculator **shared libraries** (`.sl`/`.slo`). However, `kasm`'s documentation, ROM entry tables (`entry48.a`/`entry49.a`), and emulator verification harness (`kasm/tests/verify_isa_emu.py`) are major accelerators for validating `hp48xgcc` code generation and implementing **HP49G** support.

> [!IMPORTANT]
> **Critical Licensing Constraint ([`saturn/class/LKV/COPYING`](../hp48xgcc-1.0.2-source/saturn/class/LKV/COPYING))**:
> - `class` and `clld` are placed in the public domain by Lutz Vieweg ([`saturn/class/COPYING`](../hp48xgcc-1.0.2-source/saturn/class/COPYING): *"Do whatever you like with this source"*).
> - **`libLKV.a` (`saturn/class/LKV/*`) explicitly forbids distributing modified versions** (*"You may NOT distribute any modified or crippled version of this library!"*).
> - Because `LKV` uses removed pre-ISO C++98 APIs and cannot compile unmodified on modern MSVC or GCC/Clang, **`LKV` must be completely replaced with ISO C++17 standard library equivalents** in the modernized codebase rather than patched.
> - `hp48xgcc` (`config-saturn`, `objdump/disasm.c`) is **GPLv2**; target runtime libraries (`lib-source`) are **LGPLv2** / GPLv2; `GCCLDD.s` is public domain.

---

## Part 1: Codebase Inventory & Pipeline Architecture

### 1.1 Source Inventory (`hp48xgcc-1.0.2-source`)

The original archive in [`hp48xgcc-1.0.2-source/`](../hp48xgcc-1.0.2-source/) contains **14,593 lines of source code** across 123 code files, plus documentation and one community patch. Crucially, **the upstream GCC 2.7.2 source tree is not included**—only the Saturn machine description and a 39-line upstream patch.

| Component | Directory | Files | LOC | Language | Role | License |
| :--- | :--- | :---: | :---: | :--- | :--- | :--- |
| **GCC Saturn Target** | [`saturn/gcc-target/config-saturn/`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/) | 4 | 3,565 | C (K&R/ANSI) + RTL `.md` | Target backend for GCC 2.7.2 (`local-hp48.h`, `saturn.c`, `saturn.md`, `xm-saturn.h`) | GPLv2 |
| **GCC Upstream Patches & Specs** | [`saturn/gcc-target/`](../hp48xgcc-1.0.2-source/saturn/gcc-target/) | 6 | ~150 | Diff / GCC specs | `patches-2.7.2` (39 lines), older patches (`2.6.2`–`2.7.0`), `specs`, `c-torture` | GPLv2 |
| **CLASS & CLLD** | [`saturn/class/`](../hp48xgcc-1.0.2-source/saturn/class/) (excl. `LKV`) | 16 | 4,760 | Pre-ISO C++ & C | Saturn relocatable assembler (`class`), static/dynamic linker (`clld`), nibble strings, FP helper | Public Domain |
| **LKV Support Library** | [`saturn/class/LKV/`](../hp48xgcc-1.0.2-source/saturn/class/LKV/) | 16 | 2,583 | Pre-ISO C++ | Custom `Str`, `List`, `AVLTree`, `Bstream`, `AllocBuf`, `set_error` | **No Modified Dist.** |
| **OBJDUMP & Disassembler** | [`saturn/objdump/`](../hp48xgcc-1.0.2-source/saturn/objdump/) | 4 | 2,492 | C + 18-line C++ probe | Inspects `.o`/`.slo` & HP48 binaries; Saturn disassembler from `x48` (HP & CLASS syntax) | GPLv2 |
| **Target Libraries & Loader** | [`saturn/lib-source/`](../hp48xgcc-1.0.2-source/saturn/lib-source/) | 40 | 2,211 | CLASS Saturn Asm & C | `GCCLDD` dynamic loader, `crt0`, `libgcc`, `libc`, `libcore`, `libgraph`, `libm`, `libmalloc` | LGPLv2 / GPLv2 / PD |
| **Target C Headers** | [`saturn/include/`](../hp48xgcc-1.0.2-source/saturn/include/) | 21 | 991 | C headers | Minimal freestanding C headers + `<hp48/*.h>` (`core.h`, `lcd.h`, `object.h`, `stack.h`) | LGPLv2 / GPLv2 |
| **Samples & Tests** | [`saturn/samples/`](../hp48xgcc-1.0.2-source/saturn/samples/) | 22 | 461 | C, C++, Saturn Asm | `hello`, `c++-hello`, `lcd`, `mandel`, `float`, `math`, `func`, `asm-test`, `lib-test` | GPLv2 |
| **2007 Community Patch** | [`patches/20070812_patch_lib_source_libgcc_libgcc1.S.txt`](../hp48xgcc-1.0.2-source/patches/20070812_patch_lib_source_libgcc_libgcc1.S.txt) | 1 | 140 | Context diff | Unverified additions to `libgcc1.S` (shifts, XOR, modulo) — **contains bugs** | Unspecified |

### 1.2 End-to-End Compilation & On-Calculator Execution Pipeline

Unlike single-process assemblers such as `kasm`, `hp48xgcc` is a classic multi-stage cross-compiler toolchain paired with an **on-calculator relocating dynamic linker (`GCCLDD`)**:

```mermaid
flowchart LR
    subgraph Host["Host Workstation (Windows x64 / Linux x86_64)"]
        SRC["C / Asm Source (.c, .S)"] --> XGCC["Driver: xgcc (gcc.c + specs)"]
        XGCC --> CPP["Preprocessor: cpp (cccp.c)"]
        CPP --> CC1["Compiler: cc1 (GCC 2.7.2 + config-saturn)"]
        CC1 -->|"CLASS Saturn Asm (.s)"| CLASS["Assembler: as (class)"]
        CLASS -->|"Relocatable Object (.o)"| CLLD["Linker: ld (clld)"]
        SLO["Shared Lib Symbols (.slo)"] --> CLLD
        CRT["crt0.o"] --> CLLD
        CLLD -->|"Executable (HPHP48-E + DOEXT0)"| BIN["Calculator Program"]
        CLLD -->|"Shared Lib Binary (.sl) + Metadata (.slo)"| SL["Shared Library (.sl)"]
    end

    subgraph Calc["Target Calculator (HP48SX/GX or HP49G)"]
        BIN -->|"Pushes lib names & DOEXT0, invokes GCCLDD"| LDD["GCCLDD (Dynamic Linker in HOME)"]
        SL -->|"Recalled onto RPL Stack"| LDD
        LDD -->|"In-place 5-nibble relocation & import patching"| EXEC["Native Saturn Execution (crt0 -> _main -> _exit)"]
    end
```

### 1.3 Saturn ABI & Machine Model in `config-saturn`

Understanding the target ABI ([`local-hp48.h`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/local-hp48.h), [`lib0.S`](../hp48xgcc-1.0.2-source/saturn/lib-source/libgcc/lib0.S)) is essential to understanding why porting `config-saturn` to another compiler infrastructure is non-trivial:

- **4-Bit Addressable Units (`BITS_PER_UNIT 4`)**: Every memory address increments by 1 nibble (4 bits).
  - `QImode` = 4 bits (1 nibble), `HImode` = 8 bits (`char` = 2 nibbles), `SImode` = 16 bits (`short` = 4 nibbles), `PDImode` = 20-bit pointer stored in 32-bit `Pmode` (5 nibbles), `DImode` = 32 bits (`int`/`long` = 8 nibbles), `TImode` = 64 bits (`long long` = 16 nibbles = full Saturn register `W`).
  - `BITS_PER_WORD` = 64 (`UNITS_PER_WORD` = 16).
  - `BITS_PER_FLOAT_BYTE` = 8 (custom `rtl.c` patch in [`patches-2.7.2`](../hp48xgcc-1.0.2-source/saturn/gcc-target/patches-2.7.2#L7-L18)), with `float` and `double` both mapped to 64-bit (16-nibble) HP BCD reals (`DFmode`) and `long double` mapped to 128-bit extended BCD reals (`TFmode`, unimplemented at runtime).
- **Register Allocation & Calling Convention**:
  - `D1`: Frame pointer (`FRAME_POINTER_REQUIRED = 1`).
  - `R1`: Software stack pointer (2048-nibble stack allocated as a temporary HP string `DOCSTR` via `CREATETEMP` in `___makestack`).
  - `P`: Maintained at **`P = 7`** across all C calls so `.wp` operations operate on 32-bit `int`/`long` (`DImode`, nibbles 0–7) without reloading `P`.
  - `B, R0, R2, R3, R4`: First 5 function arguments (`TARGET_REGPARM`, default on); remaining arguments on stack.
  - `C`: Return value register; `D`: struct-value pointer; `D0`: static chain / scratch address register.
  - **All registers are caller-saved** (`CALL_USED_REGISTERS` = all 1s), except `D1`, `R1`, and `P=7`.
- **Fake Indexed Addressing (`MACHINE_DEPENDENT_REORG`)**: Saturn has no `(D1 + offset)` addressing mode. `config-saturn` allows `(PLUS D1 const)` during reload, then rewrites it in [`fake_indexed_addressing()`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L999-L1091) into `add D1, +off; mem(D1); add D1, -off`, and relies on [`optimize_adjacent_addition()`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L973-L996) (which only runs when `optimize != 0`) to coalesce offsets. This is why **`-O2` is mandatory** and `-O0` emits invalid `(%s+%d)` syntax ([`saturn.c:481-485`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L481-L485)).

---

## Part 2: Deep Technical Audit & Portability Blockers

### 2.1 GCC Core & Saturn Backend (`config-saturn` + GCC 2.7.2)

#### A. Why Modern GCC (11–14+) and LLVM Cannot Directly Host `config-saturn`

1. **`BITS_PER_UNIT == 4` Violation**: Both modern GCC and LLVM fundamentally assume 8-bit minimum addressable units (`BITS_PER_UNIT == 8`; LLVM `i8` byte addressing and `CHAR_BIT >= 8` per ISO C/C++). GCC 2.7.2 was one of the last eras where `BITS_PER_UNIT 4` with `CHAR_TYPE_SIZE 8` (`HImode`) worked cleanly across RTL, `expr.c`, and `stor-layout.c` (with only a 12-line `BITS_PER_FLOAT_BYTE` patch in `rtl.c`).
2. **Deletion of `cc0` & Legacy Backend Infrastructure**: `saturn.md` relies completely on legacy `cc0` condition codes (`tst*`/`cmp*` stashing operands in globals `cmp_op0`/`cmp_op1` consumed by `cond_branch`). Upstream GCC **completely removed `cc0` in GCC 11**, replaced target macros with `TARGET_*` hook structs, replaced `reload` with LRA, and deleted the `EXTERNAL_REAL_EMULATION` bypass in `real.c` back in GCC 3.3.
3. **BCD Floating Point (`struct saturn_real`)**: HP48/49G hardware/ROM math operates on 16-nibble BCD reals (12-digit mantissa, 3-digit 10's-complement exponent, 1-nibble sign). Modern GCC's `real.c` (MPFR-backed binary floats) and LLVM's `APFloat` only model IEEE/binary formats natively (decimal floating-point `_Decimal64` uses DPD/BID IEEE-754-2008 encodings, not HP Saturn BCD).

#### B. Concrete 64-Bit, MSVC, and Latent Bugs Found in `config-saturn`

A full read of [`local-hp48.h`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/local-hp48.h), [`saturn.c`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c), and [`saturn.md`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.md) identified **14 concrete defects** that break 64-bit hosts, MSVC compilation, or correctness:

| # | Severity | Location | Issue & Impact on 64-Bit / MSVC |
| :-: | :--- | :--- | :--- |
| 1 | **Critical (64-bit Crash)** | [`local-hp48.h:957-994`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/local-hp48.h#L957-L994) | **`struct saturn_real` alignment bloat overflows `CONST_DOUBLE` RTL**: On 32-bit x86 (4-byte `long long` alignment), `struct saturn_real { char sign; unsigned long long mant; char esign; unsigned short exp; }` is **16 bytes**. On 64-bit `x86_64` / `x64` (8-byte alignment), `sizeof(struct saturn_real)` becomes **24 bytes**! `REAL_VALUE_FROM_CONST_DOUBLE` executes `bcopy(&CONST_DOUBLE_LOW(FROM), &u, sizeof u)` (24 bytes) out of a `CONST_DOUBLE` RTX with only 2 `HOST_WIDE_INT` slots (16 bytes on LP64, 8 bytes on 32-bit `long` LLP64) -> **heap corruption / crash**. Fix: reorder fields to `{ uint64_t mant; uint16_t exp; int8_t sign; int8_t esign; }` (16 bytes on all 32/64-bit ABIs) and ensure `CONST_DOUBLE` reserves enough `HOST_WIDE_INT` slots. |
| 2 | **Critical (64-bit LP64)** | [`saturn.c:534-555`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L534-L555), [`483-484`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L483-L484), [`630-653`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L630-L653) | **`HOST_WIDE_INT` format-string mismatches**: `INTVAL(x)` has type `HOST_WIDE_INT` (64-bit on LP64/Win64) but is passed to `fprintf(..., "%d", ...)` and `"$%08x"`. Must use `HOST_WIDE_INT_PRINT_DEC` / `PRId64` / explicit casts. |
| 3 | **Critical (MSVC Compile)** | [`local-hp48.h:342`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/local-hp48.h#L342) | `#define RETURN_POPS_ARGS(ARGS...) 0` uses GCC's non-standard named variadic macro extension; rejected by MSVC and strict ISO C. Must be `(FUNDECL, FUNTYPE, SIZE)` (matching GCC 2.7.2) or `(...)`. |
| 4 | **High (MSVC Compile)** | [`local-hp48.h:992`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/local-hp48.h#L992), [`saturn.c:1226`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L1226) | Uses deprecated POSIX `bcopy()` (unavailable in MSVC CRT). Replace with `memcpy()`. |
| 5 | **High (Modern C / MSVC)** | [`saturn.c:1511`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L1511) | `return saturn_real_normalize (e);` omits the required 2nd parameter (`mode`). Only compiled in 1995 because `saturn_real_normalize` was defined in K&R style without a prototype; hard error in ISO C / MSVC. |
| 6 | **High (Memory Safety)** | [`saturn.c:1547-1550`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L1547-L1550) | **Stack buffer overflow**: `unsigned char data[15]; for (i = 0; i < 16; i++) data[i] = 0;` writes `data[15]` out of bounds. |
| 7 | **High (Memory Safety)** | [`saturn.c:1010-1015`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L1010-L1015) | **Out-of-bounds RTX read**: `(mem = XEXP (PATTERN(insn), xop)), xop<=1 && ...` evaluates `XEXP(PATTERN(insn), 2)` on a 2-operand `SET` RTX before checking `xop <= 1`. |
| 8 | **High (Type/UB Bug)** | [`saturn.c:1346,1356-1358`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L1346-L1358) | `saturn_real_copy(&d1, &tmp)` copies `REAL_VALUE_TYPE` (`struct saturn_real`) into `struct saturn_ereal tmp` and back—incompatible struct layouts and pointer types (hard error with prototypes). |
| 9 | **Medium (Logic Bug)** | [`saturn.c:1744-1753`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L1744-L1753), [`local-hp48.h:1058`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/local-hp48.h#L1058) | `else if (x.esign < x.esign)` is always false (typo for `x.esign < y.esign`). Also `saturn_real_cmp` checks `x.sign == 0` and `REAL_VALUE_NEGATIVE` checks `(X).sign == 9`, whereas `saturn_real` stores `sign` as `+1`/`-1`! |
| 10 | **Medium (Logic Bug)** | [`saturn.c:1628`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L1628) | `saturn_real_from_uint` sets `one.mant = 1000000000000000ULL` ($10^{15}$, unnormalized) instead of `100000000000000ULL` ($10^{14}$, as in `saturn_real_from_int:1598`). |
| 11 | **Medium (Codegen Bug)** | [`saturn.md:884`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.md#L884), [`960`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.md#L960) | `extendhiti2` calls misspelled `jsr ___extenditi` (instead of `___extendti`); `negti2` has mode mismatch `(neg:DI (match_operand:TI ...))`. |
| 12 | **Medium (Char Sign Bug)** | [`saturn.c:2046-2051`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L2046-L2051) | `fprintf(file, "\\%03o", *p)` passes signed `char` -> non-ASCII bytes (`>= 0x80`) sign-extend to `37777777xxx`. Must cast `(unsigned char)*p`. |
| 13 | **Medium (Modern C)** | [`saturn.c`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c), [`local-hp48.h:922-930`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/local-hp48.h#L922-L930) | Mixes K&R definitions with ANSI prototypes and unprototyped `extern` declarations; triggers errors under modern GCC 14+ / Clang / C++ modes. |
| 14 | **Low (Unfinished)** | [`saturn.c:1576-1677`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L1576-L1677), [`local-hp48.h:1068-1076`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/local-hp48.h#L1068-L1076) | `saturn_real_to_int`, `saturn_real_from_float/double`, `saturn_real_to_float/double`, and `REAL_VALUE_FIX` are `UNFINISHED` stubs (compile-time float-to-int folding returns 0). |

#### C. Upstream GCC 2.7.2 Host Portability Challenges (Windows MSVC `x64` vs. Linux `x86_64`)

Compiling upstream GCC 2.7.2 itself on modern 64-bit hosts introduces challenges separate from `config-saturn`:

1. **`LLP64` (Windows `x64` MSVC) vs. `LP64` (Linux `x86_64`)**:
   - In 1995, GCC 2.7.2 supported 64-bit `LP64` Unix hosts (DEC Alpha: `sizeof(long) == sizeof(void*) == 8`) and 32-bit Windows NT MSVC (`config/winnt/`, `sizeof(long) == sizeof(void*) == 4`).
   - **GCC 2.7.2 never supported `LLP64`** (`sizeof(int) == 4`, `sizeof(long) == 4`, `sizeof(void*) == 8`). Throughout GCC 2.7.2 (`obstack.c`, `tree.h`, `rtl.h`, `c-lex.c`, `cse.c`, `hash`, `gcc.c`, `gen*.c`), pointers are cast to `long` or `unsigned long` and stored in `HOST_WIDE_INT`-sized slots. On `x64` MSVC, casting a 64-bit pointer to 32-bit `long` silently truncates the upper 32 bits and causes immediate access violations.
   - **Remediation**: Either (a) build GCC 2.7.2 as **32-bit `x86` MSVC** initially (safe on 64-bit Windows via WOW64, zero LLP64 truncation) while keeping `class`/`clld`/`objdump` 64-bit native, OR (b) create a dedicated `xm-win64.h` defining `HOST_WIDE_INT` as `long long` (`int64_t`) and systematically patch pointer-integer casts across GCC 2.7.2 to `intptr_t` / `uintptr_t` (typically ~50–150 sites, cleanly flagged by MSVC `/W3 /Wp64` and `C4311`/`C4312`/`C4302` warnings-as-errors).
2. **Modern Compiler Strictness (GCC 14+ / Clang 18+ / MSVC 2022)**:
   - Upstream GCC 2.7.2 contains K&R function definitions, implicit `int` returns, legacy `sys_errlist[]` declarations (removed in modern glibc—must switch to `strerror()`), `bcopy`/`bzero`/`index`/`rindex`, and `varargs.h` fallbacks (avoided when `__STDC__` is enabled via `gstdarg.h`).
   - Under Linux GCC/Clang, `-std=gnu89 -Wno-implicit-int -Wno-implicit-function-declaration` (or targeted ANSI-fication) lets the C core build rapidly, whereas MSVC requires replacing POSIX process/header calls (`unistd.h`, `fork`/`execv`/`wait` in `gcc.c`, `alloca` -> `_alloca`, `open`/`read`/`write` -> `_open`/`_read`/`_write` with `_O_BINARY`). Notably, GCC 2.7.2's own `config/winnt/` already contains reference `xm-winnt.h` and `spawnv.c` glue that can be modernized into clean Win32 `CreateProcess()` wrappers.
3. **Build System**:
   - GCC 2.7.2's 1995 `configure` and `Makefile.in` do not know about `x86_64-pc-linux-gnu` or modern Visual Studio, and invoke ~12 build-time code generators (`genflags`, `gencodes`, `genconfig`, `genemit`, `genextract`, `genopinit`, `genoutput`, `genpeep`, `genrecog`, `genattr`, `genattrtab`, plus `bi-arity`/`bi-opcode`/`bi-opname`) plus `bison` for `c-parse.y`.
   - Wrapping the `cccp`, `xgcc`, and `cc1` targets (only the C frontend is needed initially; ObjC/C++ can follow if desired) in **CMake** gives a single reproducible build for Visual Studio / Ninja on Windows and Make / Ninja on Linux.

---

### 2.2 CLASS Assembler, CLLD Linker & LKV Library (`saturn/class`)

#### A. Licensing & LKV Replacement Analysis

Every component of `class` and `clld` depends on only **five small abstractions** from `saturn/class/LKV/`:

| `LKV` Class | Used By | ISO C++17 Replacement |
| :--- | :--- | :--- |
| `Str` (`LKV/Str.h`, `Str.cc`) | `class`, `clld`, `object`, `NibStr`, `SourceLine` | Thin wrapper around `std::string` (preserving `before`/`after`/`left`/`right`/`index`/`rindex`/`val`/`vall`/`to_upper`, 0-byte-safe) |
| `List<T>` / `ListItem<T>` (`LKV/List.h`) | `class`, `clld`, `resolve`, `object` | `std::list<T>` (preserves stable iterators/pointers needed by `InternalReloc`!) |
| `AVLTree<T>` / `AVLItem<T>` (`LKV/AVLTree.h`) | `class` (`l_arr`), `object` (`exports`), `resolve` (`unrefs`) | `std::map<std::string, Symbol>` / `std::set<std::string>` |
| `BOstream` / `BIstream` (`LKV/Bstream.h`) | `class`, `clld`, `object`, `NibStr` | Custom `BinaryWriter` / `BinaryReader` over `std::ostream`/`std::istream` using **explicit fixed-width little-endian serialization** |
| `set_error` / `add_error` / `disp_error` | `class`, `clld`, `NibStr`, `object` | ~30-line `std::vector<std::string>` error stack helper |

Removing `LKV` simultaneously:
1. Eliminates the **non-modifiable redistribution license violation** (`LKV/COPYING`).
2. Eliminates `#pragma interface`/`#pragma implementation`, `class_templates.cc`/`clld_templates.cc`, `extern template`, `LKV/AllocBuf.h`, and `*((unsigned long*)~0) = 0x44` deliberate segfaults in `AVLTree.h`.
3. Eliminates the 64-bit object-file ABI break in `Bstream.h`.

#### B. Concrete Portability & 64-Bit Bugs Found in `class` and `clld`

| # | Severity | Location | Issue & Required Fix |
| :-: | :--- | :--- | :--- |
| 1 | **Critical (64-bit ABI)** | [`LKV/Bstream.h:28-34,58-64`](../hp48xgcc-1.0.2-source/saturn/class/LKV/Bstream.h#L28-L34), [`object.cc:10-118`](../hp48xgcc-1.0.2-source/saturn/class/object.cc#L10-L118) | **Host-dependent `.o`/`.slo` binary format**: Writes raw `sizeof(unsigned long)` (4B on Win64/x86, **8B on Linux `x86_64`**) and `sizeof(bool)` (4B in GCC 2.7, **1B in ISO C++**) in native endianness. Must standardize on explicit little-endian `uint32_t`, `uint64_t`, `uint8_t`, and IEEE-754 `double` (plus a magic/version bump if needed, or maintain 32-bit LE layout with 1-byte `uint8_t` booleans for `objdump` parity). |
| 2 | **Critical (MSVC/C++17)** | [`NibStr.cc:87-88`](../hp48xgcc-1.0.2-source/saturn/class/NibStr.cc#L87-L88) | `NibStr NibStr::operator+ (...) const return res(...)` uses GCC's long-removed **Named Return Value extension** (removed in GCC 3.1, never valid in MSVC or ISO C++). Rewrite with local `NibStr res(...)` and `return res;`. |
| 3 | **Critical (MSVC Compile)** | [`class.cc:2904`](../hp48xgcc-1.0.2-source/saturn/class/class.cc#L2904) | `char incfile[strlen(lbuf)];` is a **Variable-Length Array (VLA)** in C++—rejected by MSVC (`/permissive-` and default). Replace with `std::string` / `std::vector<char>`. |
| 4 | **Critical (64-bit Infinite Loop)** | [`class.cc:2876-2883`](../hp48xgcc-1.0.2-source/saturn/class/class.cc#L2876-L2883) | `unsigned int z = a.index(...); if (z == (unsigned long)~0) break;` — on 64-bit Linux `LP64`, `z` (32-bit `0xFFFFFFFF`) is **never equal** to `(unsigned long)~0` (64-bit `0xFFFFFFFFFFFFFFFF`), causing an **infinite loop** during macro expansion! Use `std::string::npos` (`size_t`). |
| 5 | **Critical (Logic & 64-bit Over-Read)** | [`class.cc:420-434`](../hp48xgcc-1.0.2-source/saturn/class/class.cc#L420-L434) | `big_endian(const char *lword)` has TWO bugs: (a) on little-endian hosts it reads `*(lword+1)` three times instead of `+1, +2, +3` (corrupting 3–4 byte char literals!), and (b) on big-endian 64-bit LP64, `*((long*)lword)` reads 8 bytes from a 4-byte `char tmp[4]`. Replace with explicit 4-byte `uint32_t` big-endian decode. |
| 6 | **High (C++17 Compile)** | [`class.cc:42-43,3313`](../hp48xgcc-1.0.2-source/saturn/class/class.cc#L42-L43), [`clld.cc:8,133,335,531`](../hp48xgcc-1.0.2-source/saturn/class/clld.cc#L133), [`resolve.cc:4`](../hp48xgcc-1.0.2-source/saturn/class/resolve.cc#L4) | Removed pre-ISO headers (`<iostream.h>`, `<fstream.h>`), unqualified `cerr`/`ios`, and removed `ios::bin` (must be `std::ios::binary`). |
| 7 | **High (Windows / MSVC)** | [`NibStr.cc:6-13`](../hp48xgcc-1.0.2-source/saturn/class/NibStr.cc#L6-L13), [`object.h:139`](../hp48xgcc-1.0.2-source/saturn/class/object.h#L139), [`NibStr.h:60`](../hp48xgcc-1.0.2-source/saturn/class/NibStr.h#L60), [`clld.h:79`](../hp48xgcc-1.0.2-source/saturn/class/clld.h#L79) | `#include <strings.h>` and `bcopy()` fail on MSVC; non-standard tokens after `#endif` (`#endif object_h`); `#pragma implementation` warnings. |
| 8 | **Medium (Windows Paths & CRLF)** | [`class.cc:105,2892-2900,3253`](../hp48xgcc-1.0.2-source/saturn/class/class.cc#L2892-L2900), [`clld.cc:235`](../hp48xgcc-1.0.2-source/saturn/class/clld.cc#L235) | Hardcoded `'/'` path separator (fails on Windows `\` paths); fixed 200-char line buffer (`char lbuf[200]`) truncates/fails on long assembly lines; `if (f->eof()) break;` drops the last line if no trailing newline; CRLF (`\r\n`) leaves trailing `\r` on Linux. Replace with `std::getline(stream, line)` + `\r` stripping + `std::filesystem::path`. |
| 9 | **Low (Latent Bug)** | [`class.cc:2919`](../hp48xgcc-1.0.2-source/saturn/class/class.cc#L2919) | Checks `i != (char)54` (`'6'`) instead of `59` (`';'`) when detecting comment-only lines without leading whitespace. |

---

### 2.3 OBJDUMP & Disassembler (`saturn/objdump`)

[`saturn/objdump/`](../hp48xgcc-1.0.2-source/saturn/objdump/) consists of [`objdump.c`](../hp48xgcc-1.0.2-source/saturn/objdump/objdump.c) (641 LOC), [`disasm.c`](../hp48xgcc-1.0.2-source/saturn/objdump/disasm.c) (1,980 LOC), [`disasm.h`](../hp48xgcc-1.0.2-source/saturn/objdump/disasm.h), and a 18-line build-time probe [`bool.cc`](../hp48xgcc-1.0.2-source/saturn/objdump/bool.cc).

- **Portability Issues**:
  1. **Binary `.o` Deserialization (`objdump.c:109, 389-555`)**: Uses `TREAD(fp, var, unsigned long)` / `TREAD(fp, var, long)` / `TREAD(fp, var, bool)` directly against host `sizeof()`. Breaks on 64-bit Linux `LP64` and whenever `sizeof(bool)` differs from the writer. Fix: share the exact fixed-width little-endian reader/format spec with `class`/`clld`, and delete `bool.cc`.
  2. **Windows Binary File Corruption (`objdump.c:102`)**: `open(objname, O_RDONLY)` omits `O_BINARY`! On Windows MSVC, text mode translates `\r\n` and truncates reads at `0x1A` (Ctrl-Z). Replace POSIX `open`/`read`/`lseek`/`fstat` (`<unistd.h>`) with portable `FILE *` (`fopen(..., "rb")`, `fread`, `fseek`).
  3. **Path Separator (`objdump.c:89`)**: `strrchr(argv[0], '/')` ignores `\` on Windows.
  4. **`disasm.c`**: Very clean standalone C89 code (uses only `<stdlib.h>`, `<stdio.h>`, `<string.h>`). Only needs `const char *` cleanup for C++17 or `-Wall` C17 cleanliness and fixed-width `uint32_t` addresses.

---

### 2.4 Target Runtime Libraries & Audit of the 2007 Patch (`saturn/lib-source` & `patches/`)

The target libraries in [`saturn/lib-source/`](../hp48xgcc-1.0.2-source/saturn/lib-source/) (`GCCLDD.s`, `crt0.S`, `libgcc`, `libc`, `libcore`, `libgraph`, `libm`, `libmalloc`) are assembled and compiled **by `hp48xgcc` itself** for the Saturn CPU, so they have no 64-bit host portability problems—only build-system modernization (replacing GNU Make + Unix shell loops + `dos-make.bat` with CMake custom targets) and target correctness improvements.

#### Caution Audit: [`20070812_patch_lib_source_libgcc_libgcc1.S.txt`](../hp48xgcc-1.0.2-source/patches/20070812_patch_lib_source_libgcc_libgcc1.S.txt)

This patch attempts to add 9 missing `libgcc1` routines (`___ashlti2`, `___ashldi2`, `___ashrdi2`, `___ashrti2`, `___xordi3`, `___xorsi3`, `___moddi3`, `___modti3`, `___umodsi3`) referenced by `saturn.c`/`saturn.md` (e.g., variable shifts in [`saturn.c:1141`](../hp48xgcc-1.0.2-source/saturn/gcc-target/config-saturn/saturn.c#L1141)). However, inspection revealed **four concrete bugs**:

1. **Syntax Error (`line 133`)**: `___umodsi3` writes `jsr $HXSDIV`, but `HXSDIV` in [`rom.h:72`](../hp48xgcc-1.0.2-source/saturn/lib-source/include/rom.h#L72) already expands to `$65807`, producing invalid `jsr $$65807`.
2. **Wrong Shift Semantics (`lines 58–74`)**: `___ashrdi2` and `___ashrti2` (**arithmetic** right shifts for signed `int`/`long long`) use `lsr.w #1,a` (**logical** right shift, zero-filling the MSB instead of sign-extending!).
3. **Corrupted High Nibble in 32-Bit Masking (`lines 107–115`)**: `___moddi3` sets `move.1 #7,p` and then `move.8 #0,a.p`, which zeroes nibbles `7..14`—destroying nibble 7 (bits 28–31, the top nibble of a 32-bit `DImode` value!). Notice `___ashldi2` (line 53) and `___ashrdi2` (line 60) correctly use `move.1 #8,p` (nibbles `8..15`). *(Note: the original `___divdi3` in [`libgcc1.S:55-61`](../hp48xgcc-1.0.2-source/saturn/lib-source/libgcc/libgcc1.S#L55-L61) has this exact same pre-existing bug!)*
4. **Unsigned Division for Signed Modulo (`lines 107–124`)**: `___moddi3` and `___modti3` invoke unsigned `HXSDIV` directly without handling negative dividend/divisor signs.

**Verdict on 2007 Patch**: Treat strictly as a **checklist of missing `libgcc1` symbols**—do **not** apply verbatim. Implement clean, emulator-verified versions of all missing shifts, XOR, signed/unsigned division, and modulo routines instead.

Other notable target-library gaps:
- [`libmalloc/malloc.c:41-45`](../hp48xgcc-1.0.2-source/saturn/lib-source/libmalloc/malloc.c#L41-L45): `free()` is an unimplemented stub (`((nib*)ptr)->nib = 1;`) and `malloc()` allocates HP temporary string objects via `sys_malloc()` (`CREATETEMP`) without a real free-list allocator.
- [`libgcc/lib0.S:112-115`](../hp48xgcc-1.0.2-source/saturn/lib-source/libgcc/lib0.S#L112-L115): `argc` is always `0` and `argv` is `NULL`.
- `stdio` is unimplemented (`saturn/include/stdio.h` is a minimal stub).

---

### 2.5 HP49G Target Support & Synergy with `kasm`

Because the **HP49G** uses the exact same **Saturn (1LT8 / Yorke / Clarke)** ISA (and the HP49g+/50g runs Saturn emulation), the `config-saturn` code generator and `class` assembler require **zero CPU ISA changes** to emit valid HP49G machine code!

However, cross-referencing [`saturn/lib-source/include/rom.h`](../hp48xgcc-1.0.2-source/saturn/lib-source/include/rom.h) and [`saturn/lib-source/gccldd/GCCLDD.s`](../hp48xgcc-1.0.2-source/saturn/lib-source/gccldd/GCCLDD.s) against the verified entry tables in [`kasm/kasm/share/entry48.a`](../kasm/kasm/share/entry48.a) and [`kasm/kasm/share/entry49.a`](../kasm/kasm/share/entry49.a) reveals the exact runtime/linker changes needed for HP49G:

| Symbol / Feature | HP48SX / GX | HP49G | Used By | Required Action for HP49G |
| :--- | :---: | :---: | :--- | :--- |
| Transfer Header | `"HPHP48-E"` | `"HPHP49-C"` | [`clld.cc:518-521`](../hp48xgcc-1.0.2-source/saturn/class/clld.cc#L518-L521), [`GCCLDD.s:26`](../hp48xgcc-1.0.2-source/saturn/lib-source/gccldd/GCCLDD.s#L26) | Add target flag (`-mhp49` / `--target=hp49`) to `xgcc` & `clld` |
| Prologs (`DOCOL`, `SEMI`, `DOEXT0`, `DOIDNT`, `DOCSTR`, `DOBINT`, `DOCODE`, `DOHSTR`) | `#02D9D`, `#0312B`, `#02B88`, ... | **Unchanged** | `clld.cc`, `GCCLDD.s`, `lib0.S`, `malloc.c` | None |
| Core Kernel (`GARBAGE`, `SAVPTR`, `GETPTR`, `CREATETEMP`, `PUSHhxsLoop`, `MAKE$`, `SETMEMERR`) | `#05F42`, `#0679B`, `#067D2`, `#06AD8`, `#0596D`, `#05B79`, `#04FB6` | **Unchanged** | `GCCLDD.s`, `lib0.S`, `memory.S` | None *(note: verify `#04FBB` vs `#04FB6` `SETMEMERR`)* |
| `CK1NOLASTWD` | `#18AB2` | **`#26297`** | `GCCLDD.s`, `rom.h` | Parameterize `rom.h` (`#ifdef TARGET_HP49`) & build `GCCLDD49` |
| `CK&DISPATCH1` | `#18FB2` | **`#26328`** | `GCCLDD.s`, `rom.h` | Parameterize `rom.h` / `GCCLDD.s` |
| `GPErrjmpC` | `#10F40` | **`#266DB`** | `GCCLDD.s:188,193` | Parameterize `GCCLDD.s` |
| `SPLITA` / `TST15` | `#2BC4A` / `#2BD76` | **`#31131` / `#3125D`** | `rom.h`, `floatlib.S` | Parameterize `rom.h` |
| `ADDF` / `MULTF` / `DIVF` | `#2B7DC` / `#2B91E` / `#2B977` | **`#315BB` / `#316FD` / `#31756`** | `rom.h`, `floatlib.S` | Parameterize `rom.h` (plus audit all `libm/*.S` math ROM entries) |
| `HXSDIV` (64-bit int div/mod) | `#65807` (unsupported HP48 entry) | **Not at `#65807`** | `libgcc1.S` | **Replace with pure-Saturn software div/mod in `libgcc1.S`** (works identically on HP48SX/GX & HP49G!) |
| `D0->Row1` / LCD DMA & `detect.S` | `#01C31` / `#00029` / `BASENIB` | **`#2677C`** / HP49G LCD | `libgraph/detect.S`, `lcd.S` | Add HP49G display initialization path (or `libgraph49`) |

#### Role of `kasm` in This Project

Can `kasm` replace `class` + `clld`? **No, they serve complementary roles**:
- **Syntax mismatch**: `config-saturn` emits **CLASS (Motorola-style)** syntax (`move.a (d1),c`, `add.wp b,a`, `dcr.5`, `xref`, `xdef`), whereas `kasm` parses **MASD / HP SASM** syntax (`C=DAT1 A`, `A=A+B WP`, `CON(5)`).
- **Linking architecture**: `class` + `clld` + `GCCLDD` provide separate compilation (`.o`), dead-object elimination, and **on-calculator shared libraries (`.sl`/`.slo`)**, which are vital to fit multiple C programs into HP48/49G RAM. `kasm` is a monolithic single-file assembler without relocatable `.o` linking.
- **High-value `kasm` synergy**:
  1. Reuse `kasm/doc/saturn-instruction-reference.md` and `kasm/kasm/share/entry48.a` & `entry49.a` as the authoritative ROM/ISA reference for HP48 and HP49G.
  2. Reuse `kasm/tests/verify_isa_emu.py` (Saturn CPU emulator harness) to build an **automated end-to-end execution test suite** for `hp48xgcc` binaries (verifying C arithmetic, pointers, BCD floats, `libgcc`, and `samples/` on every commit without needing physical hardware!).
  3. Adopt `kasm`'s proven **CMake + C++17 + MSVC/Linux** build conventions.

---

## Part 3: Compiler Core Architectural Options

Because `hp48xgcc-1.0.2-source` does not ship a compiler frontend/middle-end, selecting the right C compiler core strategy is the single most consequential architectural decision.

| Criterion | Option 1A: GCC 2.7.2 (`x86` MSVC / `x86_64` Linux) + 64-bit Binutils | Option 1B: GCC 2.7.2 (True `x64` MSVC `LLP64` & `x86_64` Linux) + 64-bit Binutils | Option 2: Port Backend to GCC 3.4 / 4.x | Option 3: New Backend (Modern GCC 14+ / LLVM / VBCC / Custom C11) |
| :--- | :--- | :--- | :--- | :--- |
| **4-Bit `BITS_PER_UNIT=4` Support** | Native & proven | Native & proven | Bit-rotted; high breakage | **Unsupported** in GCC 14+ & LLVM (requires 8-bit virtual bytes & pointer scaling) |
| **HP BCD Float Support** | Native (`saturn_real`) | Native (`saturn_real`) | `real.c` rewritten in GCC 3.3 | Must build from scratch |
| **C Language Standard** | C89 / GNU89 | C89 / GNU89 | C89 / partial C99 | C11 / C17 |
| **64-Bit Host Compatibility** | Linux `x86_64` native; Windows `x86` runs natively via WOW64 (`class`/`clld`/`objdump` are `x64`) | **100% native 64-bit** on both Windows `x64` and Linux `x86_64` | Native 64-bit (still lacks MSVC support) | Native 64-bit |
| **Visual Studio / MSVC Build** | **Feasible** (low risk via Win32) | **Feasible** (requires `LLP64` `intptr_t` audit of GCC 2.7.2) | Very hard (GCC dropped MSVC in 3.x) | Feasible (LLVM/custom) |
| **Time to Working HP48 Binary** | **Fast (3–5 weeks)** | **Medium (5–8 weeks)** | Slow (3–6 months) | Very Slow (6–18+ months) |
| **Engineering Risk** | **Low–Moderate** | **Moderate** | High (worst of both worlds) | Very High |

### Recommended Strategy: Progressive Option 1A -> Option 1B

1. **Reject Option 2 (GCC 3.4/4.x)**: High backend rewrite cost while still yielding an obsolete, non-MSVC-friendly compiler.
2. **Defer Option 3 (Modern C11/LLVM rewrite)** as a potential long-term research initiative *after* a working modernized `hp48xgcc` exists as a reference oracle.
3. **Execute Option 1A immediately, then harden to Option 1B**:
   - Port `class`, `clld`, and `objdump` directly to **native 64-bit C++17/C17** on MSVC `x64` and Linux `x86_64` first (eliminating `LKV` and fixing `.o` serialization).
   - Vendor upstream **GCC 2.7.2** (C frontend: `xgcc`, `cccp`, `cc1`) under a clean **CMake** build outside `hp48xgcc-1.0.2-source/`.
   - First validate GCC 2.7.2 + fixed `config-saturn` on **MSVC `x86` (Win32)** and **Linux `x86_64` (`LP64`)**—getting a working, emulator-tested cross-compiler quickly.
   - Then complete the **`LLP64` (`x64` MSVC) pointer-safety pass** on the vendored GCC 2.7.2 C files (`HOST_WIDE_INT = long long`, `intptr_t` for pointer-to-integer casts, `/W3` + `/we4311 /we4312 /we4302` enforcement) so every binary in the toolchain is native 64-bit on both Windows and Linux.

---

## Part 4: Proposed Modernization Roadmap

### Recommended Repository Layout

Per [`GEMINI.md`](../GEMINI.md), `hp48xgcc-1.0.2-source/` must remain untouched (except markdown files). All modernized sources should live in a clean parallel tree:

```text
hp48xgcc/
├── CMakeLists.txt              # Top-level CMake superbuild (MSVC x64 + Linux x86_64)
├── doc/
│   └── feasibility.md          # This report
├── hp48xgcc-1.0.2-source/      # Untouched historical reference archive
├── kasm/                       # Submodule (Saturn docs, entry48/49.a, emulator tests)
├── src/
│   ├── binutils/               # Modernized C++17 class, clld, objdump (no LKV)
│   ├── gcc-2.7.2/              # Vendored & CMake-wrapped GCC 2.7.2 + modernized config/saturn
│   └── target/                 # Modernized include/ & lib-source/ (HP48 + HP49G support)
└── tests/                      # Automated unit tests, samples/, & Saturn emulator harness
```

### Phased Execution Plan

```mermaid
flowchart TD
    P0["Phase 0: Scaffolding & CMake Setup"] --> P1["Phase 1: Modernize class, clld & objdump (64-bit C++17, Remove LKV)"]
    P1 --> P2["Phase 2: Vendor GCC 2.7.2 + Fix config-saturn (Win32 MSVC & Linux x86_64)"]
    P2 --> P3["Phase 3: True 64-Bit MSVC (x64 LLP64) Remediation for GCC Core"]
    P3 --> P4["Phase 4: Target Runtime, Clean libgcc1 & Automated Emulator Verification"]
    P4 --> P5["Phase 5: HP49G Target Support (ROM Tables, GCCLDD49, HPHP49-C, libgraph)"]
    P5 --> P6["Phase 6: Quality-of-Life, Linux CI Verification & Packaging"]
```

#### Phase 0: Repository Scaffolding & Toolchain Baseline (1–2 days)
- Create top-level `CMakeLists.txt` targeting C17 / C++17 with Visual Studio (MSVC) and Linux (GCC/Clang) preset configurations (`CMakePresets.json`).
- Obtain canonical `gcc-2.7.2.tar.gz` (verify SHA-256 checksum from GNU archive) and extract only the required C cross-compiler subset (`cccp`, `xgcc`, `cc1`, `gen*`, `config/saturn`) into `src/gcc-2.7.2/` with intact GPLv2 notices.
- **Exit Criteria**: Clean empty CMake configure on Windows MSVC and Linux.

#### Phase 1: Modernize Binutils — `class`, `clld`, `objdump` (1–2 weeks)
- Copy `saturn/class` (excluding `LKV/`) and `saturn/objdump` into `src/binutils/`.
- Replace `LKV` completely with an internal STL compatibility layer (`Str`, `std::list`, `std::map`/`std::set`, error stack) and a **fixed-width little-endian `BinaryStream`** (`uint8_t`, `uint32_t`, `uint64_t`, IEEE `double`).
- Fix all cataloged bugs:
  - `NibStr.cc` GCC Named Return Value syntax & `bcopy`/`strings.h`.
  - `class.cc` VLA (`incfile`), `big_endian()` byte-index/over-read bug, LP64 `unsigned int` vs `(unsigned long)~0` macro loop, 200-byte line buffer & CRLF handling, Windows `\` path support, `ios::bin` -> `std::ios::binary`.
  - `objdump.c` fixed-width `.o` reader (delete `bool.cc`), `fopen(..., "rb")` replacing `<unistd.h>` `open()` without `O_BINARY`.
- **Exit Criteria**:
  - `class`, `clld`, and `objdump` compile with zero errors on **64-bit MSVC (`x64`)** and **64-bit Linux (`x86_64`)**.
  - Unit tests verify byte-identical HP48 output when assembling `GCCLDD.s`, `crt0.S`, and `asm-test/*.S`, and cross-host `.o`/`.slo` binary interoperability between Windows `x64` and Linux `x86_64`.

#### Phase 2: Bring Up GCC 2.7.2 + `config-saturn` via CMake (2–3 weeks)
- Apply [`patches-2.7.2`](../hp48xgcc-1.0.2-source/saturn/gcc-target/patches-2.7.2) (`rtl.c` `BITS_PER_FLOAT_BYTE` and `real.c` `EXTERNAL_REAL_EMULATION`) and add the `saturn-local-hp48` target configuration.
- Fix all 14 cataloged bugs in `src/gcc-2.7.2/config/saturn/` (`struct saturn_real` 16-byte layout, `HOST_WIDE_INT` print formats, `RETURN_POPS_ARGS`, `bcopy` -> `memcpy`, `saturn_real_normalize` arity, `data[15]` overflow, `saturn_real_add` struct mismatch, `saturn_real_cmp` bugs, `fake_indexed_addressing` OOB read, `saturn.md` `___extenditi`/`negti2`, `saturn_output_ascii` unsigned cast).
- Write `src/gcc-2.7.2/CMakeLists.txt` to compile build-time generators (`genflags`, `gencodes`, `genconfig`, `genemit`, `genextract`, `genopinit`, `genoutput`, `genpeep`, `genrecog`, `genattr`, `genattrtab`, `bi-*`), generate `insn-*.{h,c}` and `c-parse.c`, and build `cccp`, `cc1`, and `xgcc` (using Win32 `CreateProcess` / `_spawnv` on Windows and `fork`/`execv` on Linux).
- Remove hardcoded `/usr/lib/gcc-lib/...` paths: make `xgcc` resolve `cpp`, `cc1`, `as` (`class`), `ld` (`clld`), `specs`, and target libraries **relative to its own executable path** (`GetModuleFileName` / `/proc/self/exe`), eliminating the notorious `-B` / `C:\usr` installation requirement!
- **Exit Criteria**:
  - Clean build of `xgcc`, `cpp`, and `cc1` on **Windows MSVC (`x86` first)** and **Linux (`x86_64`)**.
  - Successfully compiles all `samples/` (`hello`, `mandel`, `float`, `func`, `lcd`, `math`, `lib-test`) into valid HP48 binaries inspected by `objdump`.

#### Phase 3: True Native 64-Bit Windows (`x64` MSVC `LLP64`) Hardening (1–2 weeks)
- Add `xm-win64.h` with 64-bit `HOST_WIDE_INT` (`long long` / `int64_t`) and `HOST_BITS_PER_WIDE_INT 64`.
- Compile `cccp`, `cc1`, and `xgcc` with MSVC `x64` and `/we4311 /we4312 /we4302 /we4244` (pointer truncation as hard errors).
- Audit and convert pointer-integer casts (`long`/`unsigned long` <-> `void*`/`char*`/`rtx`/`tree`) to `intptr_t`/`uintptr_t` across GCC 2.7.2 core files (`obstack.c`, `gcc.c`, `cccp.c`, `tree.c`, `rtl.c`, `cse.c`, `reload*.c`, `c-*.c`, `gen*.c`).
- Verify `REAL_VALUE_TYPE` / `CONST_DOUBLE` sizing and host-independent assembly output.
- **Exit Criteria**:
  - 100% native `x64` MSVC build of the entire toolchain.
  - **Bit-for-bit identical `.s` assembly and HP48 binary outputs** between Windows `x64`, Windows `x86`, and Linux `x86_64` across all samples and libraries.

#### Phase 4: Target Libraries, Clean `libgcc1` & Emulator Test Suite (1–2 weeks)
- Port `saturn/lib-source/` and `saturn/include/` into `src/target/` driven by CMake custom targets (building `crt0.o`, `GCCLDD`, `libgcc.{sl,slo}`, `libc`, `libcore`, `libgraph`, `libm`, `libmalloc`).
- Fix `___divdi3` nibble-7 bug in `libgcc1.S`, replace HP48-specific ROM `HXSDIV` with a self-contained Saturn 32/64-bit division/modulo routine, and implement properly tested `___ashlti2`, `___ashldi2`, `___ashrdi2` (true sign-extending arithmetic shift!), `___ashrti2`, `___xorsi3`, `___xordi3`, `___moddi3`, `___modti3`, `___umodsi3`.
- Complete the `UNFINISHED` host constant-folding float stubs (`saturn_real_to_int`, `saturn_real_from_float/double`) in `saturn.c`.
- Build an automated Python test runner leveraging `kasm`'s Saturn emulator harness (`kasm/tests/verify_isa_emu.py` or a Saturn emulator like Emu48/x48/saturn-emu) to execute compiled C regression tests (arithmetic, signed/unsigned comparisons, shifts, pointers, structs, recursion, BCD floats) and port applicable `c-torture` cases.
- **Exit Criteria**: Full automated test suite passing on both Windows `x64` and Linux `x86_64`.

#### Phase 5: HP49G Target Support (2–3 weeks)
- Add `-mhp48` (default) / `-mhp49` driver & linker flags (or `--target=hp49`):
  - Emit `"HPHP49-C"` binary headers in `clld` and `GCCLDD49`.
  - Predefine `-D__HP49__` vs `-D__HP48__` in `xgcc`/`specs`.
- Create `src/target/include/rom_hp48.h` and `src/target/include/rom_hp49.h` verified directly against `kasm/kasm/share/entry48.a` and `entry49.a` (`CK1NOLASTWD`, `CK&DISPATCH1`, `GPErrjmpC`, `SPLITA`, `SPLITAC`, `TST15`, `ADDF`, `MULTF`, `DIVF`, `SQRTF`, `libm` transcendental entries, `D0->Row1`).
- Build dual target library sets (`lib/hp48/` and `lib/hp49/`), including `GCCLDD49` and HP49G display support in `libgraph`.
- **Exit Criteria**: Sample programs (`hello`, `mandel`, `float`, `math`, `lcd`) compile and execute cleanly on an HP49G emulator (e.g., Emu48 with HP49G ROM) as well as HP48GX.

#### Phase 6: Cross-Platform Polish, CI & Optional Future Enhancements (Ongoing)
- Verify full Linux `x86_64` GCC and Clang builds + GitHub Actions CI matrix (Windows MSVC `x64` + Ubuntu `x86_64`).
- Optional future tracks:
  - Improve `libmalloc` with a proper free-list allocator and implement basic `argc`/`argv` (RPL stack marshaling).
  - Add C++ (`cc1plus`) support if needed (sample `c++-hello` already exists in the original tree).
  - Investigate `-O0` support (making `fake_indexed_addressing` safe without `optimize_adjacent_addition` or always running the pass).
  - Evaluate a modern C99/C11 frontend (e.g., Clang/custom C11 -> Saturn IR or VBCC-style backend) only if C89 proves too limiting for users.

---

### Risk Matrix

| Risk | Likelihood | Impact | Mitigation |
| :--- | :---: | :---: | :--- |
| Subtle `LLP64` pointer truncation inside vendored GCC 2.7.2 on MSVC `x64` | High | High | Use Phase 2 (`x86` Win32 + `x86_64` Linux) as a golden reference oracle; enable MSVC `/we4311 /we4312 /we4302` + ASan during Phase 3 and diff generated `.s` files bit-for-bit against the reference. |
| Missing or moved HP49G ROM math entries (`libm/*.S` / `POTF` / `INITDISP`) | Medium | Medium | Audit every single `#define` in `rom.h` against `kasm/kasm/share/entry49.a` and `kasm/doc/hp49g_hp48gii_listing.txt` before Phase 5; replace unsupported entries (like `HXSDIV`) with portable Saturn code. |
| `LKV` semantic subtleties when replacing with STL (e.g., `Str` 1-based vs 0-based `after()`/`before()`, embedded NUL bytes in macro bodies) | Medium | Medium | Write comprehensive unit tests for the new `Str`/`NibStr` wrapper matching `class.cc`'s exact edge cases (notice `class.cc:2972` embeds `(char)0` as a line delimiter inside macro strings—`std::string` handles embedded NULs natively if `size()` is used instead of `c_str()`!). |
| GCC 2.7.2 K&R C compilation failures on newer Linux GCC 14+ / Clang | High | Low | Use explicit `-std=gnu89` (or CMake compiler flags) on the vendored GCC 2.7.2 target only, keeping all new/modernized code in `src/binutils/` strictly warning-clean ISO C17/C++17. |
| Upstream `gcc-2.7.2.tar.gz` acquisition & GPLv2 compliance | Low | Low | Fetch from official GNU mirror (`ftp.gnu.org/old-gnu/gcc/gcc-2.7.2.tar.gz`), preserve all FSF copyright headers and `COPYING`, and isolate `class`/`clld` cleanly with `LKV` completely removed. |

---

## Part 5: VS Code IDE Integration & C Source-Level Debugging

This section evaluates the effort and architecture required to integrate the modernized `hp48xgcc` toolchain into an existing VS Code extension that already provides System RPL/Saturn assembly support, an integrated Saturn emulator, and a Debug Adapter Protocol (DAP) debugger.

### Current Toolchain Debug-Info Status

As of the modernized post-Phase 6 release, **no debug-info pipeline is emitted yet**:
- **`cc1` (`src/gcc/config/saturn/local-hp48.h:623`)**: `DBX_DEBUGGING_INFO` is commented out, and `ASM_OUTPUT_SOURCE_LINE` is not wired up. However, upstream GCC 2.7.2's complete STABS emitter (`gcc-2.7.2/dbxout.c`) is already compiled and linked into `cc1`.
- **Assembler (`src/binutils/class/class.cpp`) & Object Format (`src/binutils/common/object.hpp`)**: `class` supports no debug pseudo-directives (`.file`/`.loc`/`.stabs`), and `ObjectFile` stores only `relocs`, `imports`, `exports`, and `body`.
- **Linker (`src/binutils/clld/clld.cpp`)**: `clld` strips all non-exported symbols and emits no symbol map or debug sidecar file.

### 5.1 Compiler & Build Integration — Low Complexity (~1–2 days)

Integrating C compilation and execution without C source debugging is immediately viable with zero changes to `hp48xgcc`:
- **Self-contained distribution**: `cmake --install` produces a relocatable directory (`bin/`, `include/`, `lib/{hp48,hp49}`, `download/{hp48,hp49}`) with no external runtime DLLs or hardcoded paths (`xgcc` resolves all sub-tools and libraries relative to its own executable).
- **Problem matching**: `xgcc` emits standard GCC `file.c:line: message` diagnostics, compatible with VS Code's built-in `$gcc` problem matcher.
- **Emulator execution**: `-mhp48` (default) and `-mhp49` produce standard `HPHP48-E` / `HPHP49-C` binaries that load and run directly alongside `GCCLDD` / `GCCLDD49` and the target `.sl` shared libraries.

### 5.2 C Source-Level Debugging — Tiered Complexity Roadmap

```mermaid
flowchart LR
    C["C Source (.c)"] -->|xgcc -g| S["Saturn ASM (.s)<br/>.file / .loc / .stabs"]
    S -->|class| O["Object (.o)<br/>+ optional debug section"]
    O -->|clld --debug-map| BIN["HP48/HP49 Binary"]
    O -->|clld --debug-map| MAP["Sidecar (.dbg.json)<br/>relocated base-relative offsets"]
    BIN --> EMU["IDE Saturn Emulator<br/>(captures GCCLDD base_addr)"]
    MAP --> DAP["VS Code DAP Adapter"]
    EMU <--> DAP
```

#### Tier 1: C Breakpoints, Line Stepping, Call Stack, Disassembly & Registers — Medium-Low (~3–5 days)
Provides source-level breakpoints, `stepOver`/`stepIn`/`stepOut`, C call-stack frames, and synchronized assembly/register views with ~300–400 LOC of toolchain changes:

1. **`cc1` (`local-hp48.h` / `saturn.c`)**: Under `-g`, emit lightweight pseudo-directives (e.g., `.file "foo.c"`, `.loc <line>`, `.func _foo <frame_size>`) via `ASM_OUTPUT_SOURCE_FILENAME` and `ASM_OUTPUT_SOURCE_LINE`.
2. **`class` (`class.cpp` & `object.hpp`)**: Parse those directives and append an optional debug metadata section to `.o` recording `(nibble_offset, file, line)` entries and internal/function symbol offsets (keeping backward compatibility with existing `.o`/`.sl` files).
3. **`clld` (`clld.cpp`)**: Add a `--debug-map <file.dbg.json>` (or `-g`) option that relocates every function, global symbol, and `(file, line) -> [start_nib, end_nib]` entry relative to the linked program's code base (`0x00000`) and writes a JSON sidecar alongside the calculator binary.
4. **Call-stack unwinding**: In `src/target/lib-source/libgcc/lib0.S:38-68`, every standard C frame maintains a linked chain via `D1`:
   - `[D1 + 0..4]` = 5-nibble return address
   - `[D1 + 5..9]` = 5-nibble saved caller `D1`
   - Leaf-function prologue elision only activates when `optimize != 0`, so compiling debug builds with `-O0 -g` guarantees uniform `D1` frames for every function. (Under `-O2`, an active leaf frame's return address is simply on top of the hardware `RSTK`.)
5. **DAP stepping**: Translate DAP `setBreakpoints` to `base_addr + nibble_offset`; implement `next`/`stepIn`/`stepOut` by stepping the emulator until `PC` exits the current `(file, line)` nibble range while tracking call depth (`D1` / `RSTK`).

#### Tier 2: Variable Inspection (Globals, Locals, Parameters, Arrays & Structs) — Medium-High (~1.5–3 weeks)
Populates VS Code's **Variables** pane with typed C values and expandable pointers/arrays/structs:

1. **Enable STABS (`DBX_DEBUGGING_INFO`) in `cc1`**: Uncomment `#define DBX_DEBUGGING_INFO` in `local-hp48.h` and configure `ASM_OUTPUT_SOURCE_LINE` / STABS macros so `dbxout.c` emits `.stabs` / `.stabn` records carrying full C type graphs (primitives, pointers, arrays, structs/unions, typedefs), globals (`N_GSYM`), parameters (`N_PSYM`), frame locals (`N_LSYM` with exact `D1` nibble offsets), register variables (`N_RSYM`), functions (`N_FUN`), and source lines (`N_SLINE`).
2. **Pass STABS through `class` → `clld` → `.dbg.json`**: Capture `.stabs`/`.stabn` directives in `class` (attaching the current nibble address), relocate symbol/line addresses in `clld`, and emit them in the JSON sidecar.
3. **TypeScript STABS parser in the IDE**: A ~300–500 LOC STABS parser in the VS Code extension resolves scopes (`Locals`, `Globals`, `Saturn Registers`) and lazily expands pointers, arrays, and struct fields directly from emulator RAM.
4. **Optimization caveat**: Debug builds should use `-O0 -g`, where GCC 2.7.2 keeps locals consistently in the `D1` stack frame. Under `-O2`, GCC 2.7.2 STABS lacks DWARF-style live-range location lists, so register-promoted or elided locals may be unavailable.

#### Tier 3: Watch Expressions & C Expression Evaluator — High (1+ month)
Supporting arbitrary C expressions in VS Code's Watch / Debug Console (e.g., `nodes[i + 1]->val * 2`) requires a C expression parser/evaluator in TypeScript operating over the STABS type table. In practice, **Tier 1 + Tier 2** covers the vast majority of embedded/calculator debugging workflows.

### 5.3 Saturn-Specific Integration Constraints

| Constraint | Impact on IDE / Debugger | Recommended Handling |
| :--- | :--- | :--- |
| **Dynamic relocation by `GCCLDD` / `GCCLDD49`** | HP48/HP49 RAM objects have no fixed link-time address; `GCCLDD` relocates the binary to a runtime `base_addr` before jumping into `crt0`/`_main`. | Store all `.dbg.json` addresses as **base-relative nibble offsets**. Add an emulator launch hook (detecting `GCCLDD` jumping into `crt0` or reading `GCCLDD`'s base-address table) to capture `base_addr` at runtime and bind pending breakpoints. |
| **4-bit nibble addressing (`BITS_PER_UNIT = 4`)** | Every symbol address, struct member offset, and `D1` frame offset emitted by `cc1` is measured in **nibbles**, not 8-bit bytes (`char`=2, `short`=4, `ptr`=5, `int`/`long`=8, `long long`=16 nibbles). | Read emulator memory directly in little-endian nibbles using the widths from STABS/ABI rather than assuming 8-bit byte scaling. |
| **Saturn BCD floating-point (`float`/`double`)** | `float` and `double` are 16-nibble Saturn BCD (`sign` + 12-digit mantissa + 3-digit signed exponent), not IEEE-754. | Decode 16-nibble BCD values in the DAP variable formatter (see `_decode_bcd` in `tests/emu/saturn_emu.py` for reference). |
| **Debug builds vs. `-O2` optimizations** | Leaf-function prologue elision and register promotion complicate unwinding/variable lookup under `-O2`. | Default IDE debug launch configs to `-O0 -g` (uniform `D1` frames, stack-resident locals); optionally offer `-O2 -g` for release profiling/line stepping. |

### 5.4 Recommended Phasing from the IDE Side

1. **Milestone A (Complete):** Integrate `xgcc` build tasks, problem matcher, and emulator launch (`-mhp48`/`-mhp49`) with automatic `GCCLDD[49]` + `.sl` runtime installation.
2. **Milestone B / Tier 1 (Complete):** Add `-g` (`.file`/`.loc`/`.func`) + `clld --debug-map <.dbg.json>` in `hp48xgcc`, wire the `GCCLDD` runtime `base_addr` hook in `ostrich48-server`, and enable C breakpoints, native-speed line stepping (`stepIn`/`next`/recursion-safe `stepOut`), and `R1`/`D1`/`RSTK` call-stack unwinding.
3. **Milestone C / Tier 2 (Complete):** Capture and relocate STABS (`DBX_DEBUGGING_INFO`) through `class` (`DBG2`) → `clld` → `.dbg.json`, and inspect `C Locals` (per stack frame) and `C Globals` (primitives, pointers, arrays, structs/unions, and 16-nibble Saturn BCD floats) directly in the DAP **Variables** view (`server/stabs.c`).

