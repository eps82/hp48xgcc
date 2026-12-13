#!/usr/bin/env python3
"""End-to-end integration tests for xgcc + cpp + cc1 + class + clld + objdump."""

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path


def run(cmd, cwd=None):
    res = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(
            f"Command failed (rc={res.returncode}): {' '.join(map(str, cmd))}\n"
            f"STDOUT:\n{res.stdout}\nSTDERR:\n{res.stderr}"
        )
    return res


def test_compile_samples(xgcc: Path, objdump: Path, orig_src: Path, workdir: Path):
    inc_dir = orig_src / "saturn" / "include"
    samples = [
        orig_src / "saturn" / "samples" / "hello" / "hello.c",
        orig_src / "saturn" / "samples" / "mandel" / "mandel.c",
        orig_src / "saturn" / "samples" / "float" / "mandel.c",
        orig_src / "saturn" / "samples" / "func" / "function.c",
        orig_src / "saturn" / "samples" / "func" / "external.c",
        orig_src / "saturn" / "samples" / "lcd" / "lcdtest.c",
        orig_src / "saturn" / "samples" / "math" / "gamma.c",
        orig_src / "saturn" / "samples" / "lib-test" / "addr_of.c",
        orig_src / "saturn" / "samples" / "lib-test" / "cmp.c",
        orig_src / "saturn" / "samples" / "lib-test" / "fortytwo.c",
        orig_src / "saturn" / "samples" / "lib-test" / "inc.c",
        orig_src / "saturn" / "samples" / "lib-test" / "len.c",
        orig_src / "saturn" / "samples" / "lib-test" / "quadtest.c",
        orig_src / "saturn" / "samples" / "lib-test" / "reverse.c",
    ]

    for idx, src in enumerate(samples):
        obj = workdir / f"sample_{idx}_{src.stem}.o"
        run([str(xgcc), "-O2", f"-I{inc_dir}", "-c", str(src), "-o", str(obj)])
        assert obj.read_bytes()[:4] == b"DLLC", f"Invalid .o header for {src.name}"
        dump = run([str(objdump), str(obj)]).stdout
        assert "Code len:" in dump, f"objdump failed for {src.name}"
        print(f"  [PASS] {src.parent.name}/{src.name} -> {obj.stat().st_size} bytes")


def test_full_c_link_to_hp48_binary(
    xgcc: Path, clld: Path, objdump: Path, orig_src: Path, workdir: Path
):
    """Build crt0, minimal libgcc/libc/libcore, and link hello.c into a real HP48 binary."""
    inc_dir = orig_src / "saturn" / "include"
    lib_inc = orig_src / "saturn" / "lib-source" / "include"
    lib_src = orig_src / "saturn" / "lib-source"

    # Assemble/compile minimal runtime needed for hello.c
    crt0_o = workdir / "crt0.o"
    run([str(xgcc), "-O2", f"-I{lib_inc}", "-c", str(lib_src / "stub" / "crt0.S"), "-o", str(crt0_o)])

    lib0_o = workdir / "lib0.o"
    run([str(xgcc), "-O2", f"-I{lib_inc}", "-c", str(lib_src / "libgcc" / "lib0.S"), "-o", str(lib0_o)])

    libgcc1_o = workdir / "libgcc1.o"
    run([str(xgcc), "-O2", f"-I{lib_inc}", "-c", str(lib_src / "libgcc" / "libgcc1.S"), "-o", str(libgcc1_o)])

    string_o = workdir / "string_c.o"
    run([str(xgcc), "-O2", f"-I{inc_dir}", "-c", str(lib_src / "libc" / "string_c.c"), "-o", str(string_o)])

    mem_o = workdir / "memory.o"
    run([str(xgcc), "-O2", f"-I{lib_inc}", "-c", str(lib_src / "libcore" / "memory.S"), "-o", str(mem_o)])

    # Link libgcc.sl/.slo as shared library
    run([str(clld), "-shared", "-o", str(workdir / "libgcc"), str(lib0_o), str(libgcc1_o)])
    assert (workdir / "libgcc.sl").exists() and (workdir / "libgcc.slo").exists()

    # Compile hello.c
    hello_o = workdir / "hello.o"
    run([str(xgcc), "-O2", f"-I{inc_dir}", "-c", str(orig_src / "saturn" / "samples" / "hello" / "hello.c"), "-o", str(hello_o)])

    # Link final HP48 executable!
    hello_bin = workdir / "hello"
    run([
        str(clld),
        f"-L{workdir}",
        "-o", str(hello_bin),
        str(crt0_o), str(hello_o), str(string_o), str(mem_o),
        "-lgcc",
    ])
    raw = hello_bin.read_bytes()
    assert raw[:8] == b"HPHP48-E", f"Expected HPHP48-E header, got {raw[:8]!r}"

    dump = run([str(objdump), str(hello_bin)]).stdout
    assert "HP48 binary Rev E" in dump
    assert "Need shared library 0: `libgcc.sl'" in dump
    assert "Loader: `GCCLDD'" in dump
    print(f"  [PASS] Full C-to-HP48 binary link: hello -> {len(raw)} bytes (depends on libgcc.sl + GCCLDD)")


def test_bcd_float_constant_folding(xgcc: Path, workdir: Path):
    """Verify fixed 16-byte struct saturn_real BCD float emission and constant folding."""
    c_file = workdir / "fp_const.c"
    c_file.write_text(
        "double get_pi(void) { return 3.14159265359; }\n"
        "double get_neg(void) { return -2.5; }\n"
        "double add_const(void) { return 1.25 + 2.75; }\n"
    )
    s_file = workdir / "fp_const.s"
    run([str(xgcc), "-O2", "-S", str(c_file), "-o", str(s_file)])
    asm = s_file.read_text()
    assert "dcr.16\t$0314159265359000" in asm, f"Unexpected pi BCD encoding:\n{asm}"
    assert "dcr.16\t$9250000000000000" in asm, f"Unexpected -2.5 BCD encoding:\n{asm}"
    assert "dcr.16\t$0400000000000000" in asm, f"Unexpected 1.25+2.75 BCD folding:\n{asm}"
    print("  [PASS] BCD floating-point constant emission & compile-time folding verified")


def test_64bit_constants_and_bitfields(xgcc: Path, workdir: Path):
    """Regression test: 64-bit CONST_INT (TImode) must NOT truncate to 32 bits on x64 hosts."""
    c_file = workdir / "const64.c"
    c_file.write_text(
        "unsigned long long g_val = 0x123456789ABCDEF0ULL;\n"
        "unsigned long long g_mask = 0xFFFFFF00000FFFFFULL;\n"
        "unsigned long long get_big(void) { return 0xFEDCBA9876543210ULL; }\n"
    )
    s_file = workdir / "const64.s"
    run([str(xgcc), "-O2", "-S", str(c_file), "-o", str(s_file)])
    asm = s_file.read_text().lower()
    assert "$123456789abcdef0" in asm, f"64-bit global g_val corrupted:\n{asm}"
    assert "$ffffff00000fffff" in asm, f"64-bit global g_mask corrupted:\n{asm}"
    assert "$fedcba9876543210" in asm, f"64-bit literal get_big corrupted:\n{asm}"
    # Also assemble to verify CLASS accepts the emitted 16-nibble syntax cleanly
    o_file = workdir / "const64.o"
    run([str(xgcc), "-O2", "-c", str(c_file), "-o", str(o_file)])
    assert o_file.read_bytes()[:4] == b"DLLC"
    print("  [PASS] 64-bit integer constants & TImode initializers verified (no LLP64 truncation)")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--xgcc-exe", required=True, type=Path)
    parser.add_argument("--clld-exe", required=True, type=Path)
    parser.add_argument("--objdump-exe", required=True, type=Path)
    parser.add_argument("--orig-src", required=True, type=Path)
    args = parser.parse_args()

    with tempfile.TemporaryDirectory(prefix="hp48xgcc_gcc_test_") as td:
        workdir = Path(td)
        test_bcd_float_constant_folding(args.xgcc_exe, workdir)
        test_64bit_constants_and_bitfields(args.xgcc_exe, workdir)
        test_compile_samples(args.xgcc_exe, args.objdump_exe, args.orig_src, workdir)
        test_full_c_link_to_hp48_binary(
            args.xgcc_exe, args.clld_exe, args.objdump_exe, args.orig_src, workdir
        )

    print("All GCC Saturn cross-compilation tests passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
