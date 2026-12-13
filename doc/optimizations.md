# Saturn Backend Code-Generation Optimizations

This document describes the control-structure and code-generation optimizations implemented in the modernized `hp48xgcc` Saturn backend (`src/gcc/config/saturn/`), the three latent upstream compiler bugs discovered and fixed during benchmarking, and the before/after execution-step and binary-size measurements across six benchmarks and all HP48/HP49G target shared libraries.

---

## Summary of Results

Across the 6-benchmark Saturn emulator suite (`tests/emu/bench_optimizations.py`, compiled at `-O2`) and the C-implemented target libraries:

| Benchmark | Baseline Steps | Final Steps | Step Change | Baseline Bytes | Final Bytes | Size Change |
|---|---:|---:|---:|---:|---:|---:|
| `loop_sum_up_signed` | 3,927 | 3,094 | **−21.2%** | 321 | 234 | **−27.1%** |
| `loop_sum_down_unsigned` | 915 | 684 | **−25.2%** | 237 | 189 | **−20.3%** |
| `leaf_calls_100x` | 13,251 | 7,347 | **−44.6%** | 504 | 403 | **−20.0%** |
| `signed_char_short_branch` | 13,082 | 10,691 | **−18.3%** | 723 | 582 | **−19.5%** |
| `bubblesort_20` | 23,486 | 17,472 | **−25.6%** | 1,049 | 882 | **−15.9%** |
| `hp49_libm_transcendentals` | 15,736 | 14,866 | **−5.5%** | 1,517 | 1,499 | **−1.2%** |

Target shared libraries built from C sources:

| Shared Library | Baseline (bytes) | Final (bytes) | Delta |
|---|---:|---:|---:|
| `hp48/libc.sl` & `hp49/libc.sl` | 549 | 399 | **−150 B (−27.3%)** |
| `hp49/libm.sl` (`libm_hp49.c` + `lgamma.c`) | 11,486 | 10,403 | **−1,083 B (−9.4%)** |
| `hp48/libmalloc.sl` & `hp49/libmalloc.sl` | 261 | 240 | **−21 B (−8.0%)** |
| `hp48/libm.sl` (`lgamma.c` + asm) | 2,717 | 2,576 | **−141 B (−5.2%)** |

*(Pure assembly libraries `libgcc.sl`, `libcore.sl`, and `libgraph.sl` remain unchanged.)*

---

## Implemented Optimizations

All cycle counts reference the Saturn CPU instruction timings in `kasm/doc/saturn-instruction-reference.md`.

### Optimization 1: Immediate `±1..±16` in `add{hi,si,di,ti}3`
- **Files**: `src/gcc/config/saturn/saturn.md`, `src/gcc/config/saturn/saturn.c`, `src/gcc/config/saturn/local-hp48.h`
- **Problem**: Although `saturn.md` had standalone `add1` (`inc`/`dec`) and `addI` (`add #n`/`sub #n`) patterns, the named `addhi3`/`addsi3`/`adddi3`/`addti3` expanders only accepted `register_operand` for operand 2. Whenever GCC emitted an addition via the named optab (loop induction updates, pointer stride adjustments, array indexing), it loaded the small constant into a register via `move.1 #0,p; move.8 #$...,r; move.1 #7,p` (14–17 nibbles, ~20+ cycles) and performed a register-register `add`.
- **Change**: Added `saturn_add_operand()` (matching registers or `CONST_INT` in `[-16, -1] ∪ [1, 16]`) and `saturn_output_add()` (emitting `inc.<fs>`, `dec.<fs>`, `add.<fs> #n`, or `sub.<fs> #n`), and updated `addhi3`, `addsi3`, `adddi3`, and `addti3` to accept `"I,J"` immediate alternatives alongside register operands.
- **Impact**: Eliminates constant-materialization sequences inside loops; cut `bubblesort_20` execution steps by **−27.7%** in Step 2 alone.

### Optimization 2: Safe Leaf-Function `___prologue` / `___epilogue` Elision
- **Files**: `src/gcc/config/saturn/saturn.c`
- **Problem**: Every function unconditionally emitted `move.a #10,d0; jsr ___prologue` on entry and `jmp ___epilogue` on exit (~35 Saturn instructions / ~220 cycles of round-trip stack-frame overhead per call), even for small leaf functions with no local frame.
- **Change**: Added `saturn_can_omit_prologue()` and `saturn_func_mentions_reg()`. Because `FRAME_POINTER_REQUIRED` is `1`, `reload1.c` unconditionally sets `regs_ever_live[REG_D1] = 1`, so `saturn_func_mentions_reg()` scans the actual RTL insn stream instead. When optimizing (`-O1`/`-O2`) and a function is a leaf (`leaf_function_p()`), has `local_storage_size == 0`, `current_function_args_size == 0`, no varargs/stdarg, and never references `D1` (`FRAME_POINTER_REGNUM`) or `R1` (`STACK_POINTER_REGNUM`), the prologue is omitted and the epilogue emits a single `rtn` (16 cycles, 2 nibbles).
- **Impact**: Cut `leaf_calls_100x` execution steps by **−42.3%** in Step 3 alone (`13,251 -> 7,651` steps) and shrank `sum_up`, `sum_down`, `clamp_pos`, `mix`, `count_neg_char`, and `libc.sl` leaf routines.

### Optimization 3: Relative `bra.3`/`bra.4` Jumps & Direct Short Conditional `GOYES` Branches
- **Files**: `src/gcc/config/saturn/saturn.md`, `src/gcc/config/saturn/saturn.c`, `src/gcc/config/saturn/local-hp48.h`
- **Problem**: Every unconditional jump and every conditional branch trampoline emitted an absolute 5-nibble `jmp @L` (`GOVLNG`, 7 nibbles + 5-nibble relocation entry = 12 nibbles total, 14 cycles), and every conditional branch used an inverted test jumping over a `jmp` trampoline (paying an extra branch on every taken path).
- **Change**:
  - Defined `(define_attr "length" "" (const_int 16))` in `saturn.md` and `#define ADJUST_INSN_LENGTH` -> `saturn_insn_length()` in `saturn.c` to enable GCC's `shorten_branches()` pass.
  - `saturn_insn_length()` computes a guaranteed conservative upper bound in Saturn nibbles for every RTL instruction (including `move.k #imm,a` up to 25 nibbles, `move.* r*,a/c` at 6 nibbles, `add/sub #n` at 6 nibbles, constant `ashr` shifts, `addpdi3_const` unrolls, inline `asm`, and `cmp_jmp` worst cases), ensuring estimated branch distances never underestimate true Saturn nibble offsets.
  - Unconditional jumps (`saturn_output_jump()`) and `cmp_jmp` long targets now emit `bra.3` (`GOTO`, 4 nibbles, 11 cycles, 0 relocations) when `|dist| <= 1900` nibbles, `bra.4` (`GOLONG`, 6 nibbles, 14 cycles, 0 relocations) when `|dist| <= 30000` nibbles, and fall back to `jmp` only beyond ±30,000 nibbles.
  - When `dist ∈ [-100, +115]` nibbles (safely within Saturn's `[-125, +127]` nibble `GOYES` range), `cmp_jmp()` emits direct conditional branches with no trampoline:
    - Float: `bcs %0` / `bcc %0` (3 nibbles).
    - Unsigned/equality with fieldspec (`HI`/`PDI`/`DI`/`TI`): `b<op>.<fs> %1,%2,%0` (5 nibbles).
    - 4/8/16-bit signed-vs-zero in `A`/`C`: `bbs`/`bbc #bit,%1,%0` (7 nibbles).
    - 32-bit signed-vs-zero (`lt`/`ge`) when operand is dead on the taken path: `add.p %1,%1; bcs/bcc %0`.
    - 32-bit 2-register signed compare when both operands are dead on the taken path: `add.p #8,%1; add.p #8,%2; b<op>.wp %1,%2,%0`.
- **Impact**: Eliminates intra-function relocations and halves branch overhead in tight loops (`loop_sum_down_unsigned` dropped from 884 to 684 steps, `hp49/libm.sl` shrank by −545 bytes in Step 5 alone).

### Optimization 4: Dead-Register Restore Elision (`cmp_jmp` & `movpdi`)
- **Files**: `src/gcc/config/saturn/saturn.c`, `src/gcc/config/saturn/saturn.md`
- **Problem**:
  1. Saturn lacks signed integer comparisons, so `cmp_jmp` mutates the top nibble (`add.p #8` for 2-register signed compares, `add.p %1,%1` for signed-vs-zero) and then unconditionally restored the operands (`sub.p #8` or `not.p; lsr.p #1; not.p`) on **both** taken and fall-through paths—even when the operands were immediately overwritten or dead.
  2. `movpdi` alternative 6 (`q <- D`, `saturn.md`) unconditionally emitted `exg.a %1,%0; move.a %0,%1  ; optimize me` even when `D0` was dead.
- **Change**:
  - Recorded `cmp_insn = insn` in every `tst*`/`cmp*` pattern so `cmp_jmp()` can query `find_regno_note (cmp_insn, REG_DEAD, ...)`.
  - Added a conservative per-path straight-line liveness check `saturn_reg_dead_at(start, reg)` that checks whether `reg` (at least `GET_MODE_SIZE(reg)` nibbles wide) is overwritten before any read on the taken path (`label`) and fall-through path (`NEXT_INSN(insn)`) independently.
  - Omitted `sub.p #8` and `not.p/lsr.p/not.p` restores on whichever path(s) the operand is provably dead.
  - Added `saturn_output_movpdi()` to omit the trailing `move.a %0,%1` when `operands[1]` is dead (and is not `D1`).

### Optimization 5: Single-Instruction `?ABIT` / `?CBIT` (`bbs`/`bbc`) for 4/8/16-bit Signed vs. Zero
- **Files**: `src/gcc/config/saturn/saturn.c`, `src/gcc/config/saturn/saturn.md`
- **Problem**: Comparing a `signed char` (`HImode`, 8-bit) or `short` (`SImode`, 16-bit) against `0` previously emitted `move.1 #1/#3,p; add.p r,r; bc<c|s>; not.p/lsr.p/not.p; move.1 #7,p; jmp ...` (up to 10 instructions).
- **Change**: When `cmp_op0` is in `A` or `C` and has width ≤ 16 bits (`QImode` bit 3, `HImode` bit 7, `SImode` bit 15), `cmp_jmp()` uses Saturn's non-destructive bit-test instructions `bbs #bit,%1` / `bbc #bit,%1` (`8086`/`8087`/`808A`/`808B`, 7 nibbles, 8 cycles not taken / 15 cycles taken). This requires zero `P`-register changes for `< 0`, `>= 0` (and 8-bit `<= 0`, `> 0`), zero register mutation, and zero restore instructions. Updated `tsthi`/`tstsi` constraints to `"q,?b,?d"` to prefer `A`/`C` when available.

### Optimization 6: Raise `saturn_add_unroll` Threshold (`64` -> `112`)
- **Files**: `src/gcc/config/saturn/saturn.c`
- **Problem**: `expand_inline_add_const()` switches from inline `add.a #16,d1` (7 cycles, 3 nibbles each) to a `push/move.1 #0,p/move.5 #c,c/exg.a/add.a/exg.a/move.1 #7,p/pop` sequence (~56 cycles, 24 nibbles) above `-munroll-adds-above-N` (formerly `64`, i.e., 4 adds = 28 cycles).
- **Change**: Raised the default `saturn_add_unroll` from `"64"` to `"112"` (7 inline adds = 49 cycles vs. ~56 cycles for the push/pop path).

---

## Latent Upstream Compiler Bugs Fixed During This Pass

Three pre-existing bugs from the 1994–1996 Saturn backend were uncovered and fixed while building and verifying the optimizations:

1. **`sub{hi,si,di,ti}3` wrongly marked commutative (`saturn.md`)**: Operand 1 of `minus` had constraint `"%0,0,0"`, telling GCC's reload/CSE passes that subtraction is commutative (`a - b == b - a`). This miscompiled `mix(a, b) = (a < b) ? (b - a) : (a - b)` into `b - a` unconditionally. Fixed to `"0,0,0"`.
2. **Signed `x <= 0` corrupted live `x == 0` (`saturn.c:cmp_jmp`)**: When `x == 0`, `beq.wp %1,0,.J<win>` jumped *before* `add.p %1,%1` had executed, directly into `restore_full` (`not.p; lsr.p #1; not.p`), transforming `0` into `0x80000000`. Fixed by placing the zero-match label `.J<win0>` *after* the restore block.
3. **`R1` (`STACK_POINTER_REGNUM`) missing from `FIXED_REGISTERS` (`local-hp48.h`)**: `FIXED_REGISTERS` had `0` for `REG_R1` (register 7) and `REG_ALLOC_ORDER` placed `7` second overall (`6,7,8,9,10,...`), allowing the register allocator to allocate the hardware stack pointer as a scratch register. Marked `REG_R1` as fixed (`1`) and moved it to the end of `R0..R4` in `REG_ALLOC_ORDER`.

All three fixes are covered by permanent runtime regression tests in `tests/emu/test_emu_c_runtime.py` (`test_optimizations_and_edge_cases`).

---

## Before / After Assembly Examples

### 1. Unsigned Countdown Loop (`sum_down`)

**Before (Baseline — 19 instructions, 2 relocations, prologue/epilogue):**
```asm
_sum_down
	move.a #10,d0
	jsr ___prologue
	clr.wp c
	bne.wp b,0,.J0
	jmp @L3
.J0
@L4
	add.wp b,c
	dec.wp b
	beq.wp b,0,.J1
	jmp @L4
.J1
@L3
	jmp ___epilogue
```

**After (Final — 7 instructions, 0 relocations, no prologue/epilogue):**
```asm
_sum_down
	;; regs used:  d1 b c (leaf: no prologue)
	clr.wp c
	beq.wp b,0,@L3
@L4
	add.wp b,c
	dec.wp b
	bne.wp b,0,@L4
@L3
	rtn
```

### 2. Leaf Clamp with Signed-vs-Zero Branch (`clamp_pos`)

**Before (Baseline — 15 instructions, 2 relocations, prologue/epilogue):**
```asm
_clamp_pos
	move.a #10,d0
	jsr ___prologue
	add.p b,b
	bcc .J0
.J2
	not.p b
	lsr.p #1,b
	not.p b
	jmp @L2
.J0
	lsr.p #1,b
.J1
	move.wp b,a
	move.wp a,c
	inc.wp c
	jmp @L3
@L2
	clr.wp c
@L3
	jmp ___epilogue
```

**After (Final — 9 instructions, 0 relocations, taken-path dead restore elided):**
```asm
_clamp_pos
	;; regs used:  d1 a b c (leaf: no prologue)
	add.p b,b
	bcs @L2
	lsr.p #1,b
	move.wp b,a
	move.wp a,c
	inc.wp c
	bra.3 @L3
@L2
	clr.wp c
@L3
	rtn
```

### 3. 16-bit Signed Comparison Against Zero (`count_neg_short` inner check)

**Before (Baseline — 10 instructions, 1 relocation):**
```asm
	move.a (d0),a
	move.a a,r3
	move.1 #3,p
	add.p a,a
	bcs .J6
.J8
	lsr.p #1,a
	move.1 #7,p
	jmp @L11
.J6
	not.p a
	lsr.p #1,a
	not.p a
.J7
	move.1 #7,p
```

**After (Final — 1 instruction, 0 relocations):**
```asm
	move.a (d0),a
	move.a a,r4
	bbc #15,a,@L11
```

### 4. Signed Loop Back-Edge (`sum_up`)

**Before (Baseline — 8 instructions + 1 relocation):**
```asm
@L7
	move.wp r1,c
	add.p #8,a
	add.p #8,c
	bge.wp a,c,.J0
	sub.p #8,a
	sub.p #8,c
	jmp @L5
.J0
	sub.p #8,a
	sub.p #8,c
	move.wp r0,c
	jmp ___epilogue
```

**After (Final — 3 instructions + 0 relocations):**
```asm
@L7
	move.wp r2,c
	add.p #8,a
	add.p #8,c
	blt.wp a,c,@L5
	move.wp r0,c
	rtn
```

---

## Incremental Benchmark Progression

Measured with `python tests/emu/bench_optimizations.py` on `win-ninja-x64` at `-O2`:
- **Step 2**: Opt #1 (`add*3` immediates) + Opt #6 (`saturn_add_unroll = 112`)
- **Step 3**: + Opt #2 (leaf-function prologue/epilogue elision)
- **Step 4**: + Opt #4 (dead-register restore elision in `cmp_jmp`/`movpdi`) + Opt #5 (`bbs`/`bbc`) + `FIXED_REGISTERS[R1]` & `le 0` fixes
- **Step 5**: + Opt #3 (`shorten_branches()`, `bra.3`/`bra.4`, direct short conditional `GOYES`)

### Execution Steps (lower is better)

| Benchmark | Baseline | Step 2 | Step 3 | Step 4 | Step 5 (Final) | Total Change |
|---|---:|---:|---:|---:|---:|---:|
| `loop_sum_up_signed` | 3,927 | 3,725 | 3,725 | 3,295 | **3,094** | **−21.2%** |
| `loop_sum_down_unsigned` | 915 | 912 | 884 | 884 | **684** | **−25.2%** |
| `leaf_calls_100x` | 13,251 | 13,251 | 7,651 | 7,398 | **7,347** | **−44.6%** |
| `signed_char_short_branch` | 13,082 | 13,132 | 13,132 | 10,782 | **10,691** | **−18.3%** |
| `bubblesort_20` | 23,486 | 16,983 | 16,983 | 17,492* | **17,472** | **−25.6%** |
| `hp49_libm_transcendentals` | 15,736 | 14,963 | 14,963 | 14,886 | **14,866** | **−5.5%** |

*\*Note on `bubblesort_20` Step 4: Marking `R1` (`STACK_POINTER_REGNUM`) fixed in `FIXED_REGISTERS` eliminated a latent stack-pointer corruption hazard at the cost of one fewer scratch register in `bsort`, adding ~509 steps while still shrinking code size by 77 bytes and remaining −25.6% faster than baseline overall.*

### Executable Sizes (bytes, lower is better)

| Benchmark | Baseline | Step 2 | Step 3 | Step 4 | Step 5 (Final) | Total Change |
|---|---:|---:|---:|---:|---:|---:|
| `loop_sum_up_signed` | 321 | 283 | 283 | 250 | **234** | **−27.1%** |
| `loop_sum_down_unsigned` | 237 | 229 | 207 | 207 | **189** | **−20.3%** |
| `leaf_calls_100x` | 504 | 504 | 461 | 435 | **403** | **−20.0%** |
| `signed_char_short_branch` | 723 | 716 | 716 | 624 | **582** | **−19.5%** |
| `bubblesort_20` | 1,049 | 997 | 997 | 920 | **882** | **−15.9%** |
| `hp49_libm_transcendentals` | 1,517 | 1,505 | 1,505 | 1,505 | **1,499** | **−1.2%** |

### Target Shared Library Sizes (bytes)

| Library | Baseline | Step 2 | Step 3 | Step 4 | Step 5 (Final) | Total Change |
|---|---:|---:|---:|---:|---:|---:|
| `hp48/libc.sl` | 549 | 487 | 487 | 429 | **399** | **−150 B (−27.3%)** |
| `hp48/libmalloc.sl` | 261 | 260 | 246 | 244 | **240** | **−21 B (−8.0%)** |
| `hp48/libm.sl` | 2,717 | 2,647 | 2,647 | 2,636 | **2,576** | **−141 B (−5.2%)** |
| `hp49/libc.sl` | 549 | 487 | 487 | 429 | **399** | **−150 B (−27.3%)** |
| `hp49/libmalloc.sl` | 261 | 260 | 246 | 244 | **240** | **−21 B (−8.0%)** |
| `hp49/libm.sl` | 11,486 | 11,075 | 11,075 | 10,948 | **10,403** | **−1,083 B (−9.4%)** |

---

## Cross-Platform Verification

All 5 CTest suites (`binutils_common_unit`, `binutils_pipeline_e2e`, `gcc_saturn_compile_e2e`, `emu_c_runtime_e2e` including the new `test_optimizations_and_edge_cases` suite, and `hp49_target_e2e`) were built and verified across all four host compiler configurations:

| Build Preset | Host OS / Compiler | CTest Result |
|---|---|---|
| `win-ninja-x64` | Windows x64 / MSVC 19.52 (`LLP64`) | **5 / 5 PASS** |
| `win-ninja-x86` | Windows x86 / MSVC 19.52 (`ILP32`) | **5 / 5 PASS** |
| `linux-gcc-x64` | Ubuntu Linux (WSL2) / GCC 15.2.0 (`LP64`) | **5 / 5 PASS** |
| `linux-clang-x64` | Ubuntu Linux (WSL2) / Clang 21.1.8 (`LP64`) | **5 / 5 PASS** |

**Bit-for-bit cross-OS SHA-256 parity**: All **12 / 12** linked target shared libraries (`hp48` and `hp49` `libgcc.sl`, `libc.sl`, `libcore.sl`, `libgraph.sl`, `libmalloc.sl`, `libm.sl`) produce identical SHA-256 hashes across `win-ninja-x64`, `linux-gcc-x64`, and `linux-clang-x64`.
