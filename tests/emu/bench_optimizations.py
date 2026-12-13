#!/usr/bin/env python3
"""Benchmark suite measuring Saturn execution steps and binary sizes before/after
compiler optimizations across control structures, loops, leaf calls, signed
comparisons, and shared libraries.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from saturn_emu import SaturnCPU  # noqa: E402

BENCHMARKS: list[tuple[str, str, list[str], int]] = [
    (
        "loop_sum_up_signed",
        """
        volatile int N = 200;
        int sum_up(int n) {
            int i, s = 0;
            for (i = 0; i < n; i++) s += i;
            return s;
        }
        int main(void) {
            int r = sum_up(N);
            return (r == 19900) ? 0 : 1;
        }
        """,
        [],
        0,
    ),
    (
        "loop_sum_down_unsigned",
        """
        volatile unsigned int N = 200;
        unsigned int sum_down(unsigned int n) {
            unsigned int s = 0;
            while (n > 0) { s += n; n--; }
            return s;
        }
        int main(void) {
            unsigned int r = sum_down(N);
            return (r == 20100U) ? 0 : 1;
        }
        """,
        [],
        0,
    ),
    (
        "leaf_calls_100x",
        """
        int clamp_pos(int x) {
            if (x < 0) return 0;
            return x + 1;
        }
        int mix(int a, int b) {
            return (a < b) ? (b - a) : (a - b);
        }
        volatile int N = 100;
        int main(void) {
            int i, acc = 0;
            for (i = -50; i < N - 50; i++) {
                acc += clamp_pos(i) + mix(i, 10);
            }
            /* sum_{i=0..49}(i+1) = 1275; sum_{i=-50..49}|i-10| = sum_{k=1..60}k + sum_{k=1..39}k = 1830 + 780 = 2610 */
            return (acc == 3885) ? 0 : acc;
        }
        """,
        [],
        0,
    ),
    (
        "signed_char_short_branch",
        """
        int count_neg_char(const signed char *p, int n) {
            int i, c = 0;
            for (i = 0; i < n; i++) {
                if (p[i] < 0) c++;
            }
            return c;
        }
        int count_neg_short(const short *p, int n) {
            int i, c = 0;
            for (i = 0; i < n; i++) {
                if (p[i] < 0) c++;
            }
            return c;
        }
        static const signed char cb[16] = {-1, 2, -3, 4, -5, 6, -7, 8, -9, 10, 0, -128, 127, -1, 0, 1};
        static const short sb[16] = {-1, 2, -300, 4, -5000, 6, -7, 8, -9, 10, 0, -32768, 32767, -1, 0, 1};
        int main(void) {
            int r1 = 0, r2 = 0, k;
            for (k = 0; k < 10; k++) {
                r1 += count_neg_char(cb, 16);
                r2 += count_neg_short(sb, 16);
            }
            return (r1 == 70 && r2 == 70) ? 0 : 1;
        }
        """,
        [],
        0,
    ),
    (
        "bubblesort_20",
        """
        void bsort(int *a, int n) {
            int i, j, t;
            for (i = 0; i < n - 1; i++) {
                for (j = 0; j < n - 1 - i; j++) {
                    if (a[j] > a[j + 1]) {
                        t = a[j];
                        a[j] = a[j + 1];
                        a[j + 1] = t;
                    }
                }
            }
        }
        int main(void) {
            int a[20];
            int i;
            for (i = 0; i < 20; i++) a[i] = 20 - i;
            bsort(a, 20);
            for (i = 0; i < 20; i++) {
                if (a[i] != i + 1) return i + 1;
            }
            return 0;
        }
        """,
        [],
        0,
    ),
    (
        "hp49_libm_transcendentals",
        """
        #include <math.h>
        volatile double x = 0.75;
        int main(void) {
            double s = sin(x) + cos(x) + exp(x) + log(x + 1.0) + atan(x);
            /* 0.68163876 + 0.73168887 + 2.11700002 + 0.55961579 + 0.64350111 = 4.73344455 */
            return (fabs(s - 4.73344455) < 1e-6) ? 0 : 1;
        }
        """,
        ["-mhp49", "-lm"],
        0,
    ),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--xgcc", default="build/win-ninja-x64/bin/xgcc.exe")
    ap.add_argument("--lib-hp48", default="build/win-ninja-x64/bin/lib/hp48")
    ap.add_argument("--lib-hp49", default="build/win-ninja-x64/bin/lib/hp49")
    ap.add_argument("--out-json", default=None)
    args = ap.parse_args()

    xgcc = Path(args.xgcc)
    lib48 = Path(args.lib_hp48)
    lib49 = Path(args.lib_hp49)

    results: dict[str, dict] = {"benchmarks": {}, "libraries": {}}

    with tempfile.TemporaryDirectory(prefix="hp48_bench_") as tmp:
        td = Path(tmp)
        for name, src_code, flags, expected in BENCHMARKS:
            c_path = td / f"{name}.c"
            exe_path = td / name
            c_path.write_text(src_code, encoding="ascii")
            cmd = [str(xgcc), "-O2", *flags, str(c_path), "-o", str(exe_path)]
            res = subprocess.run(cmd, capture_output=True, text=True)
            if res.returncode != 0:
                raise RuntimeError(f"Compile failed for {name}:\n{res.stderr}")
            cpu = SaturnCPU()
            shlib_dir = lib49 if "-mhp49" in flags else lib48
            cpu.load_and_link(exe_path, shlib_dir)
            rc = cpu.run(max_steps=5_000_000)
            assert rc == expected, f"{name}: expected {expected}, got {rc}"
            size = exe_path.stat().st_size
            results["benchmarks"][name] = {"steps": cpu.steps, "bytes": size}
            print(f"  {name:28s}: {cpu.steps:8d} steps | {size:5d} bytes")

    for tgt, ldir in (("hp48", lib48), ("hp49", lib49)):
        for lib in ("libgcc.sl", "libc.sl", "libgraph.sl", "libm.sl", "libmalloc.sl"):
            p = ldir / lib
            if p.exists():
                results["libraries"][f"{tgt}/{lib}"] = p.stat().st_size

    if args.out_json:
        Path(args.out_json).write_text(json.dumps(results, indent=2), encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
