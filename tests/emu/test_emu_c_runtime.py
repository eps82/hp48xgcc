#!/usr/bin/env python3
"""End-to-end Saturn CPU execution test suite for hp48xgcc + target libraries.

Compiles C programs using the modernized xgcc toolchain, links them against the
built HP48 runtime libraries (crt0.o, libgcc.sl, libc.sl, libcore.sl,
libmalloc.sl), loads the resulting HPHP48-E binaries + shared libraries into
SaturnCPU, executes them to completion, and asserts exact return values.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from saturn_emu import SaturnCPU  # noqa: E402


def compile_and_run(
    xgcc: Path,
    shlib_dir: Path,
    td: Path,
    name: str,
    c_src: str,
    extra_flags: list[str] | None = None,
    max_steps: int = 500_000,
) -> int:
    src = td / f"{name}.c"
    exe = td / name
    src.write_text(c_src, encoding="ascii")
    cmd = [str(xgcc), "-O2", str(src), *(extra_flags or []), "-o", str(exe)]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise AssertionError(
            f"xgcc failed for {name} (rc={res.returncode}):\n"
            f"CMD: {' '.join(cmd)}\nSTDOUT:\n{res.stdout}\nSTDERR:\n{res.stderr}"
        )
    cpu = SaturnCPU()
    cpu.load_and_link(exe, shlib_dir)
    rc = cpu.run(max_steps=max_steps)
    return rc


def test_control_flow_and_recursion(xgcc: Path, shlib_dir: Path, td: Path) -> None:
    rc = compile_and_run(
        xgcc,
        shlib_dir,
        td,
        "ctrl_rec",
        """
        int fib(int n) {
            if (n <= 1) return n;
            return fib(n - 1) + fib(n - 2);
        }
        int sum7(int a, int b, int c, int d, int e, int f, int g) {
            return a + 2*b + 3*c + 4*d + 5*e + 6*f + 7*g;
        }
        int main(void) {
            int r1 = fib(10); /* 55 */
            int r2 = sum7(1, 2, 3, 4, 5, 6, 7); /* 1+4+9+16+25+36+49 = 140 */
            if (r1 != 55) return 1;
            if (r2 != 140) return 2;
            return 0xCAFE;
        }
        """,
    )
    assert rc == 0xCAFE, f"ctrl_rec failed: got 0x{rc:X}"


def test_integer_arith_and_xor(xgcc: Path, shlib_dir: Path, td: Path) -> None:
    rc = compile_and_run(
        xgcc,
        shlib_dir,
        td,
        "int_arith",
        """
        volatile int a32 = 12345;
        volatile int b32 = -678;
        volatile unsigned short u16a = 300;
        volatile unsigned short u16b = 200;
        volatile long long a64 = 0x100000005LL;
        volatile long long b64 = 0x000000003LL;

        int main(void) {
            int p32 = a32 * b32;
            if (p32 != -8369910) return 1;
            if ((a32 ^ b32) != (12345 ^ -678)) return 2;
            if (((short)0x1234 ^ (short)0x0F0F) != (short)0x1D3B) return 3;
            if ((unsigned short)(u16a * u16b) != (unsigned short)60000) return 4;
            if ((a64 * b64) != 0x30000000FLL) return 5;
            if ((a64 ^ 0xFF0000000000000FLL) != 0xFF0000010000000ALL) return 6;
            /* Signed vs unsigned comparisons */
            if (!(b32 < a32)) return 7;
            if (!((unsigned int)b32 > (unsigned int)a32)) return 8;
            return 0;
        }
        """,
    )
    assert rc == 0, f"int_arith failed at check {rc}"


def test_div_and_mod(xgcc: Path, shlib_dir: Path, td: Path) -> None:
    rc = compile_and_run(
        xgcc,
        shlib_dir,
        td,
        "div_mod",
        """
        volatile int p17 = 17, m17 = -17, p5 = 5, m5 = -5;
        volatile unsigned int ubig = 0xFFFFFFF0U, udiv = 10U;
        volatile unsigned short us_a = 65000, us_b = 251;
        volatile long long ll_a = -1000000000007LL, ll_b = 1000000LL;
        volatile unsigned long long ull_a = 0x123456789ABCDEF0ULL, ull_b = 0x100000000ULL;
        volatile int int_min = (-2147483647 - 1), two = 2;

        int main(void) {
            /* Signed 32-bit truncating division and remainder */
            if (p17 / p5 != 3) return 1;
            if (p17 % p5 != 2) return 2;
            if (m17 / p5 != -3) return 3;
            if (m17 % p5 != -2) return 4;
            if (p17 / m5 != -3) return 5;
            if (p17 % m5 != 2) return 6;
            if (m17 / m5 != 3) return 7;
            if (m17 % m5 != -2) return 8;
            if (int_min / two != -1073741824) return 9;

            /* Unsigned 32-bit */
            if (ubig / udiv != 429496728U) return 10;
            if (ubig % udiv != 0U) return 11;

            /* Unsigned 16-bit */
            if ((unsigned short)(us_a / us_b) != 258) return 12;
            if ((unsigned short)(us_a % us_b) != 242) return 13;

            /* Signed & unsigned 64-bit */
            if (ll_a / ll_b != -1000000LL) return 14;
            if (ll_a % ll_b != -7LL) return 15;
            if (ull_a / ull_b != 0x12345678ULL) return 16;
            if (ull_a % ull_b != 0x9ABCDEF0ULL) return 17;
            return 0;
        }
        """,
    )
    assert rc == 0, f"div_mod failed at check {rc}"


def test_shifts_const_and_variable(xgcc: Path, shlib_dir: Path, td: Path) -> None:
    rc = compile_and_run(
        xgcc,
        shlib_dir,
        td,
        "shifts",
        """
        volatile int neg32 = -128;
        volatile int pos32 = 0x12345678;
        volatile unsigned int u32 = 0x80000010U;
        volatile int cnt0 = 0, cnt1 = 1, cnt3 = 3, cnt5 = 5, cnt31 = 31;
        volatile long long neg64 = -1024LL;
        volatile unsigned long long u64 = 0x8000000000000010ULL;
        volatile int cnt4 = 4, cnt33 = 33;

        int main(void) {
            /* Constant arithmetic right shift (negative & positive!) */
            if ((neg32 >> 1) != -64) return 1;
            if ((neg32 >> 4) != -8) return 2;
            if ((neg32 >> 7) != -1) return 3;
            if ((neg32 >> 31) != -1) return 4;
            if ((pos32 >> 4) != 0x01234567) return 5;

            /* Constant logical right shift */
            if ((u32 >> 1) != 0x40000008U) return 6;
            if ((u32 >> 4) != 0x08000001U) return 7;

            /* Variable 32-bit shifts (including shift-by-0 and count preservation!) */
            if ((neg32 >> cnt0) != -128) return 8;
            if ((neg32 >> cnt1) != -64) return 9;
            if ((neg32 >> cnt3) != -16) return 10;
            if ((neg32 >> cnt5) != -4) return 11;
            if ((neg32 >> cnt31) != -1) return 12;
            if ((pos32 >> cnt3) != (0x12345678 >> 3)) return 13;
            if ((u32 >> cnt1) != 0x40000008U) return 14;
            if ((1 << cnt5) != 32) return 15;

            /* Verify shift count register is preserved across consecutive shifts */
            {
                int n = cnt3;
                int a = (neg32 >> n) + (pos32 >> n) + (1 << n);
                if (a != (-16 + (0x12345678 >> 3) + 8)) return 16;
            }

            /* 64-bit constant and variable shifts */
            if ((neg64 >> 3) != -128LL) return 17;
            if ((neg64 >> cnt4) != -64LL) return 18;
            if ((u64 >> cnt4) != 0x0800000000000001ULL) return 19;
            if ((1LL << cnt33) != 0x200000000LL) return 20;
            return 0;
        }
        """,
    )
    assert rc == 0, f"shifts failed at check {rc}"


def test_extensions_and_pointers(xgcc: Path, shlib_dir: Path, td: Path) -> None:
    rc = compile_and_run(
        xgcc,
        shlib_dir,
        td,
        "ext_ptr",
        """
        volatile signed char sc_neg = -42, sc_pos = 42;
        volatile unsigned char uc_hi = 200;
        volatile short s_neg = -1234, s_pos = 1234;
        volatile unsigned short us_hi = 60000;
        volatile int i_neg = -100000, i_pos = 100000;

        struct Pair {
            int x;
            int y;
        };
        static struct Pair g_arr[3] = { {10, 20}, {30, 40}, {50, 60} };

        int add_fn(int a, int b) { return a + b; }
        int (*volatile fn_ptr)(int, int) = add_fn;

        int main(void) {
            /* Sign & zero extensions */
            if ((int)sc_neg != -42) return 1;
            if ((int)sc_pos != 42) return 2;
            if ((int)uc_hi != 200) return 3;
            if ((short)sc_neg != -42) return 4;
            if ((int)s_neg != -1234) return 5;
            if ((int)s_pos != 1234) return 6;
            if ((int)us_hi != 60000) return 7;
            if ((long long)sc_neg != -42LL) return 8;
            if ((long long)sc_pos != 42LL) return 9;
            if ((long long)s_neg != -1234LL) return 10;
            if ((long long)s_pos != 1234LL) return 11;
            if ((long long)i_neg != -100000LL) return 12;
            if ((long long)i_pos != 100000LL) return 13;

            /* Globals, pointers, structs, function pointers (tests relocations!) */
            if (g_arr[0].x + g_arr[1].y + g_arr[2].x != 100) return 14;
            if (fn_ptr(19, 23) != 42) return 15;
            return 0;
        }
        """,
    )
    assert rc == 0, f"ext_ptr failed at check {rc}"


def test_libc_and_libmalloc(xgcc: Path, shlib_dir: Path, td: Path) -> None:
    rc = compile_and_run(
        xgcc,
        shlib_dir,
        td,
        "libc_malloc",
        """
        #include <string.h>
        #include <malloc.h>

        int main(void) {
            char buf[32];
            char *p;
            strcpy(buf, "HP48XGCC");
            if (strlen(buf) != 8) return 1;
            if (buf[0] != 'H' || buf[7] != 'C') return 2;

            p = (char *)malloc(16);
            if (!p) return 3;
            memcpy(p, buf, 9);
            if (strlen(p) != 8) return 4;
            if (p[2] != '4' || p[3] != '8') return 5;
            return 0;
        }
        """,
        extra_flags=["-lmalloc", "-lcore"],
    )
    assert rc == 0, f"libc_malloc failed at check {rc}"


def test_host_float_const_folding(xgcc: Path, shlib_dir: Path, td: Path) -> None:
    rc = compile_and_run(
        xgcc,
        shlib_dir,
        td,
        "float_fold",
        """
        int main(void) {
            /* Constant-folded float->int conversions verified via saturn_real_to_int */
            int a = (int)(3.7);
            int b = (int)(-3.7);
            unsigned int c = (unsigned int)(42.9);
            int d = (int)(1.5 + 2.75);
            int e = (int)(10.0 * 12.5);
            if (a != 3) return 1;
            if (b != -3) return 2;
            if (c != 42U) return 3;
            if (d != 4) return 4;
            if (e != 125) return 5;
            return 0;
        }
        """,
    )
    assert rc == 0, f"float_fold failed at check {rc}"


def test_optimizations_and_edge_cases(xgcc: Path, shlib_dir: Path, td: Path) -> None:
    rc = compile_and_run(
        xgcc,
        shlib_dir,
        td,
        "opt_regressions",
        """
        /* Regression 1: sub* must NOT be marked commutative */
        int abs_diff(int a, int b) {
            return (a < b) ? (b - a) : (a - b);
        }

        /* Regression 2: signed x <= 0 and x > 0 must NOT corrupt x == 0 when live */
        int check_le_zero_live(int x) {
            int tag = 0;
            if (x <= 0) {
                tag = 100 + x; /* x must still be 0 when x == 0! */
            } else {
                tag = 200 + x;
            }
            return tag;
        }
        int check_gt_zero_live(int x) {
            int tag = 0;
            if (x > 0) {
                tag = 300 + x;
            } else {
                tag = 400 + x; /* x must still be 0 when x == 0! */
            }
            return tag;
        }

        /* Regression 3: 8-bit and 16-bit signed comparisons against 0 (bbs/bbc) */
        int classify_schar(signed char v) {
            int r = 0;
            if (v < 0) r |= 1;
            if (v >= 0) r |= 2;
            if (v <= 0) r |= 4;
            if (v > 0) r |= 8;
            return r;
        }
        int classify_sshort(short v) {
            int r = 0;
            if (v < 0) r |= 1;
            if (v >= 0) r |= 2;
            if (v <= 0) r |= 4;
            if (v > 0) r |= 8;
            return r;
        }

        /* Regression 4: add/sub immediates (-16..+16) across widths */
        int imm_ops(int x) {
            x += 1; x += 5; x += 16; x -= 1; x -= 7; x -= 16;
            return x; /* net -2 */
        }

        /* Regression 5: leaf calls with no prologue called inside non-leaf loop */
        int leaf_inc(int x) { return x + 3; }

        int main(void) {
            volatile int a = 3, b = 10, z = 0, neg = -7, pos = 9;
            if (abs_diff(a, b) != 7) return 1;
            if (abs_diff(b, a) != 7) return 2;
            if (abs_diff(-5, 10) != 15) return 3;
            if (abs_diff(10, -5) != 15) return 4;

            if (check_le_zero_live(z) != 100) return 5;
            if (check_le_zero_live(neg) != 93) return 6;
            if (check_le_zero_live(pos) != 209) return 7;
            if (check_gt_zero_live(z) != 400) return 8;
            if (check_gt_zero_live(neg) != 393) return 9;
            if (check_gt_zero_live(pos) != 309) return 10;

            if (classify_schar(-128) != (1 | 4)) return 11;
            if (classify_schar(-1)   != (1 | 4)) return 12;
            if (classify_schar(0)    != (2 | 4)) return 13;
            if (classify_schar(1)    != (2 | 8)) return 14;
            if (classify_schar(127)  != (2 | 8)) return 15;

            if (classify_sshort(-32768) != (1 | 4)) return 16;
            if (classify_sshort(-1)     != (1 | 4)) return 17;
            if (classify_sshort(0)      != (2 | 4)) return 18;
            if (classify_sshort(1)      != (2 | 8)) return 19;
            if (classify_sshort(32767)  != (2 | 8)) return 20;

            if (imm_ops(100) != 98) return 21;

            {
                int i, s = 0;
                for (i = 0; i < 20; i++) s += leaf_inc(i);
                if (s != 250) return 22;
            }
            return 0;
        }
        """,
    )
    assert rc == 0, f"opt_regressions failed at check {rc}"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--xgcc-exe", required=True)
    ap.add_argument("--shlib-dir", required=True)
    args = ap.parse_args()

    xgcc = Path(args.xgcc_exe)
    shlib_dir = Path(args.shlib_dir)

    with tempfile.TemporaryDirectory(prefix="hp48_emu_") as tmp:
        td = Path(tmp)
        tests = [
            test_control_flow_and_recursion,
            test_integer_arith_and_xor,
            test_div_and_mod,
            test_shifts_const_and_variable,
            test_extensions_and_pointers,
            test_libc_and_libmalloc,
            test_host_float_const_folding,
            test_optimizations_and_edge_cases,
        ]
        for fn in tests:
            fn(xgcc, shlib_dir, td)
            print(f"[PASS] {fn.__name__}")

    print(f"All {len(tests)} Saturn emulator C runtime tests passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
