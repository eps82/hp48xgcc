#!/usr/bin/env python3
"""End-to-end HP49G target verification & Saturn CPU execution test suite.

Verifies:
  1. GCCLDD49 and all 6 HP49G shared libraries (HPHP49-C headers & HP49G ROM entries)
  2. -mhp49 driver flags (-D__HP49__/-D__HP49G__, HPHP49-C header, GCCLDD49 call, lib/hp49)
  3. HP49G integer, libc, and libmalloc execution on SaturnCPU
  4. HP49G floating-point arithmetic & comparisons (floatlib.S + HP49G ROM entries)
  5. HP49G libm transcendentals & rounding (sqrt, fabs, hypot, floor, ceil, exp,
     expm1, log, log10, log1p, sin, cos, tan, atan, atan2, asin, acos, sinh,
     cosh, tanh, asinh, acosh, atanh, lgamma)
  6. HP49G libgraph (initscr, clrscr, setpixel, clrpixel, exitscr) LCD register behavior
  7. Compiling & linking original samples (hello, lcdtest, gamma, mandel) with -mhp49
"""

from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from saturn_emu import SaturnCPU, bytes_to_nibbles  # noqa: E402


def compile_hp49(
    xgcc: Path,
    td: Path,
    name: str,
    c_src: str,
    extra_flags: list[str] | None = None,
) -> Path:
    src = td / f"{name}.c"
    exe = td / name
    src.write_text(c_src, encoding="ascii")
    cmd = [str(xgcc), "-mhp49", "-O2", str(src), *(extra_flags or []), "-o", str(exe)]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise AssertionError(
            f"xgcc -mhp49 failed for {name} (rc={res.returncode}):\n"
            f"CMD: {' '.join(cmd)}\nSTDOUT:\n{res.stdout}\nSTDERR:\n{res.stderr}"
        )
    raw = exe.read_bytes()
    assert raw[:8] == b"HPHP49-C", f"{name}: expected HPHP49-C header, got {raw[:8]!r}"
    # Verify GCCLDD49 identifier appears in binary
    assert b"GCCLDD49" in raw or _nib_contains_ascii(raw, "GCCLDD49"), (
        f"{name}: expected GCCLDD49 reference in HP49G executable"
    )
    return exe


def _nib_contains_ascii(raw: bytes, text: str) -> bool:
    nibs = bytes_to_nibbles(raw)
    needle = bytearray()
    for ch in text.encode("ascii"):
        needle.append(ch & 0xF)
        needle.append((ch >> 4) & 0xF)
    return bytes(needle) in bytes(nibs)


def test_gccldd49_and_shlibs(dl_hp49_dir: Path, lib_hp49_dir: Path) -> None:
    gccldd49 = dl_hp49_dir / "GCCLDD49"
    assert gccldd49.exists(), f"Missing {gccldd49}"
    raw = gccldd49.read_bytes()
    assert raw[:8] == b"HPHP49-C", f"Bad GCCLDD49 header: {raw[:8]!r}"
    nibs = bytes_to_nibbles(raw)

    def rn(off: int, cnt: int) -> int:
        v = 0
        for i in range(cnt):
            v |= nibs[off + i] << (i * 4)
        return v

    # Check DOCOL, HP49G CK1NOLASTWD (26297), DOCOL, HP49G CK&DISPATCH1 (26328)
    assert rn(16, 5) == 0x02D9D, f"Expected DOCOL, got {rn(16, 5):05X}"
    assert rn(21, 5) == 0x26297, f"Expected HP49G CK1NOLASTWD=26297, got {rn(21, 5):05X}"
    assert rn(26, 5) == 0x02D9D
    assert rn(31, 5) == 0x26328, f"Expected HP49G CK&DISPATCH1=26328, got {rn(31, 5):05X}"

    for lib in ("libgcc", "libc", "libcore", "libgraph", "libm", "libmalloc"):
        sl = dl_hp49_dir / f"{lib}.sl"
        slo = lib_hp49_dir / f"{lib}.slo"
        assert sl.exists(), f"Missing {sl}"
        assert slo.exists(), f"Missing {slo}"
        assert sl.read_bytes()[:8] == b"HPHP49-C", f"{sl}: bad header"
    assert (lib_hp49_dir / "crt0.o").exists()


def test_hp49_macros_and_runtime(xgcc: Path, lib_hp49_dir: Path, td: Path) -> None:
    exe = compile_hp49(
        xgcc,
        td,
        "hp49_macros",
        """
        #include <string.h>
        #include <malloc.h>

        #ifndef __HP49__
        #error "__HP49__ must be defined under -mhp49"
        #endif
        #ifndef __HP49G__
        #error "__HP49G__ must be defined under -mhp49"
        #endif
        #ifdef __HP48__
        #error "__HP48__ must NOT be defined under -mhp49"
        #endif

        volatile int x = -123456;
        volatile int y = 17;

        int main(void) {
            char *p;
            if (x / y != -7262) return 1;
            if (x % y != -2) return 2;
            p = (char *)malloc(16);
            if (!p) return 3;
            strcpy(p, "HP49G");
            if (strlen(p) != 5) return 4;
            return 0x4949;
        }
        """,
        extra_flags=["-lmalloc", "-lcore"],
    )
    cpu = SaturnCPU()
    cpu.load_and_link(exe, lib_hp49_dir)
    rc = cpu.run()
    assert rc == 0x4949, f"hp49_macros failed: got 0x{rc:X}"


def test_hp49_float_and_libm(xgcc: Path, lib_hp49_dir: Path, td: Path) -> None:
    exe = compile_hp49(
        xgcc,
        td,
        "hp49_math",
        """
        #include <math.h>

        static int near(double a, double b, double eps) {
            return fabs(a - b) <= eps;
        }

        volatile double v2 = 2.0, v3 = 3.0, v4 = 4.0, v9 = 9.0;
        volatile double vhalf = 0.5, vneg = -3.7, vpos = 3.7;
        volatile double vone = 1.0, vzero = 0.0;

        int main(void) {
            /* Basic floatlib.S arithmetic & comparisons (via HP49G ADDF/MULTF/DIVF/TST15) */
            if (!near(v2 + v3, 5.0, 1e-10)) return 1;
            if (!near(v3 - v4, -1.0, 1e-10)) return 2;
            if (!near(v3 * v4, 12.0, 1e-10)) return 3;
            if (!near(v9 / v4, 2.25, 1e-10)) return 4;

            /* Supported ML SQRTF, fabs, hypot */
            if (!near(sqrt(v9), 3.0, 1e-10)) return 5;
            if (!near(sqrt(v2), 1.41421356237, 1e-9)) return 6;
            if (!near(fabs(vneg), 3.7, 1e-10)) return 7;
            if (!near(hypot(v3, v4), 5.0, 1e-9)) return 8;

            /* floor & ceil */
            if (!near(floor(vpos), 3.0, 1e-10)) return 9;
            if (!near(ceil(vpos), 4.0, 1e-10)) return 10;
            if (!near(floor(vneg), -4.0, 1e-10)) return 11;
            if (!near(ceil(vneg), -3.0, 1e-10)) return 12;

            /* exp, expm1, log, log10, log1p */
            if (!near(exp(vone), 2.71828182846, 1e-8)) return 13;
            if (!near(exp(-vone), 0.36787944117, 1e-8)) return 14;
            if (!near(expm1(0.01), 0.010050167084, 1e-9)) return 15;
            if (!near(log(exp(v3)), 3.0, 1e-8)) return 16;
            if (!near(log10(1000.0), 3.0, 1e-8)) return 17;
            if (!near(log1p(0.01), 0.009950330853, 1e-9)) return 18;

            /* sin, cos, tan */
            if (!near(sin(M_PI_2), 1.0, 1e-9)) return 19;
            if (!near(cos(M_PI), -1.0, 1e-9)) return 20;
            if (!near(sin(M_PI_4), 0.707106781187, 1e-9)) return 21;
            if (!near(tan(M_PI_4), 1.0, 1e-9)) return 22;
            if (!near(sin(10.0), -0.544021110889, 1e-8)) return 23;

            /* atan, atan2, asin, acos */
            if (!near(atan(vone), M_PI_4, 1e-9)) return 24;
            if (!near(atan2(vone, -vone), 3.0 * M_PI_4, 1e-8)) return 25;
            if (!near(asin(vhalf), M_PI / 6.0, 1e-8)) return 26;
            if (!near(acos(vhalf), M_PI / 3.0, 1e-8)) return 27;

            /* sinh, cosh, tanh, asinh, acosh, atanh */
            if (!near(sinh(vone), 1.17520119364, 1e-8)) return 28;
            if (!near(cosh(vone), 1.54308063482, 1e-8)) return 29;
            if (!near(tanh(vone), 0.761594155956, 1e-8)) return 30;
            if (!near(asinh(sinh(vone)), 1.0, 1e-8)) return 31;
            if (!near(acosh(cosh(v2)), 2.0, 1e-8)) return 32;
            if (!near(atanh(tanh(vhalf)), 0.5, 1e-8)) return 33;

            /* lgamma(5.0) = ln(4!) = ln(24) ~= 3.17805383035 */
            if (!near(lgamma(5.0), 3.17805383035, 1e-7)) return 34;

            return 0;
        }
        """,
        extra_flags=["-lm"],
    )
    cpu = SaturnCPU()
    cpu.load_and_link(exe, lib_hp49_dir)
    rc = cpu.run(max_steps=2_000_000)
    assert rc == 0, f"hp49_math failed at check {rc}"


def test_hp49_libgraph(xgcc: Path, lib_hp49_dir: Path, td: Path) -> None:
    exe = compile_hp49(
        xgcc,
        td,
        "hp49_graph",
        """
        #include <hp48/lcd.h>

        int main(void) {
            initscr();
            clrscr();
            setpixel(0, 0);
            setpixel(5, 2);
            clrpixel(0, 0);
            exitscr();
            return 0x600D;
        }
        """,
        extra_flags=["-lgraph"],
    )
    cpu = SaturnCPU()
    # Initialize HP49G LINECOUNTg ghost byte at 0x8069A to 0x3F (64 lines)
    cpu.write_nibs(0x8069A, 0x3F, 2)
    cpu.load_and_link(exe, lib_hp49_dir)
    rc = cpu.run(max_steps=500_000)
    assert rc == 0x600D, f"hp49_graph failed: got 0x{rc:X}"
    # Verify exitscr restored display DMA (0x00120) to mock system display 0x80000
    assert cpu.read_nibs(0x00120, 5) == 0x80000, (
        f"Expected LCD DMA restored to 0x80000, got 0x{cpu.read_nibs(0x00120, 5):05X}"
    )
    # Verify LINECOUNT (0x00128) restored to 0x3F
    assert cpu.read_nibs(0x00128, 2) == 0x3F, (
        f"Expected LINECOUNT restored to 0x3F, got 0x{cpu.read_nibs(0x00128, 2):02X}"
    )


def test_hp49_original_samples(xgcc: Path, orig_src: Path, td: Path) -> None:
    samples = orig_src / "saturn" / "samples"
    cases = [
        ("hello49", [str(samples / "hello" / "hello.c"), "-lcore"]),
        ("lcdtest49", [str(samples / "lcd" / "lcdtest.c"), "-lgraph"]),
        ("gamma49", [str(samples / "math" / "gamma.c"), "-lm", "-lcore"]),
        ("mandel49", [str(samples / "float" / "mandel.c"), "-lgraph", "-lm"]),
    ]
    for name, flags in cases:
        out = td / name
        cmd = [str(xgcc), "-mhp49", "-O2", *flags, "-o", str(out)]
        res = subprocess.run(cmd, capture_output=True, text=True)
        assert res.returncode == 0, f"{name} failed: {res.stderr}"
        raw = out.read_bytes()
        assert raw[:8] == b"HPHP49-C", f"{name}: expected HPHP49-C, got {raw[:8]!r}"
        assert _nib_contains_ascii(raw, "GCCLDD49"), f"{name}: missing GCCLDD49 call"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--xgcc-exe", required=True)
    ap.add_argument("--lib-hp49-dir", required=True)
    ap.add_argument("--dl-hp49-dir", required=True)
    ap.add_argument("--orig-src", required=True)
    args = ap.parse_args()

    xgcc = Path(args.xgcc_exe)
    lib_hp49 = Path(args.lib_hp49_dir)
    dl_hp49 = Path(args.dl_hp49_dir)
    orig_src = Path(args.orig_src)

    with tempfile.TemporaryDirectory(prefix="hp49_test_") as tmp:
        td = Path(tmp)
        tests = [
            ("test_gccldd49_and_shlibs", lambda: test_gccldd49_and_shlibs(dl_hp49, lib_hp49)),
            ("test_hp49_macros_and_runtime", lambda: test_hp49_macros_and_runtime(xgcc, lib_hp49, td)),
            ("test_hp49_float_and_libm", lambda: test_hp49_float_and_libm(xgcc, lib_hp49, td)),
            ("test_hp49_libgraph", lambda: test_hp49_libgraph(xgcc, lib_hp49, td)),
            ("test_hp49_original_samples", lambda: test_hp49_original_samples(xgcc, orig_src, td)),
        ]
        for label, fn in tests:
            fn()
            print(f"[PASS] {label}")

    print(f"All {len(tests)} HP49G target tests passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
