#!/usr/bin/env python3
"""End-to-end integration tests for modernized Saturn binutils (class, clld, objdump)."""

import argparse
import os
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


def read_nibbles(data: bytes, nib_offset: int, count: int) -> int:
    val = 0
    for i in range(count - 1, -1, -1):
        pos = nib_offset + i
        b = data[pos >> 1]
        nib = (b >> 4) & 0xF if (pos & 1) else (b & 0xF)
        val = (val << 4) | nib
    return val


def test_gccldd(class_exe: Path, orig_src: Path, workdir: Path):
    gccldd_s = orig_src / "saturn" / "lib-source" / "gccldd" / "GCCLDD.s"
    out_bin = workdir / "GCCLDD"
    run([str(class_exe), "-a", str(gccldd_s), "-o", str(out_bin), "-exe"])

    data = out_bin.read_bytes()
    assert data[:8] == b"HPHP48-E", f"Unexpected header: {data[:8]!r}"
    # Check DOCOL (02d9d), CK1NOLASTWD (18ab2), DOCOL (02d9d), CKandDISPATCH1 (18fb2)
    payload = data[8:]
    assert read_nibbles(payload, 0, 5) == 0x02D9D, "Missing DOCOL prolog"
    assert read_nibbles(payload, 5, 5) == 0x18AB2, "Missing CK1NOLASTWD"
    assert read_nibbles(payload, 10, 5) == 0x02D9D, "Missing inner DOCOL"
    assert read_nibbles(payload, 15, 5) == 0x18FB2, "Missing CKandDISPATCH1"
    assert read_nibbles(payload, 20, 5) == 0x02911, "Missing DOBINT"
    assert read_nibbles(payload, 25, 5) == 0x000AF, "Missing LibraryData type mask"
    assert read_nibbles(payload, 30, 5) == 0x02D9D, "Missing action DOCOL"
    assert read_nibbles(payload, 35, 5) == 0x05F42, "Missing GARBAGE"
    assert read_nibbles(payload, 40, 5) == 0x02DCC, "Missing DOCODE"
    code_len = read_nibbles(payload, 45, 5)
    assert code_len > 400, f"Unexpectedly small GCCLDD code section: {code_len} nibbles"
    # After DOCODE body (45 + code_len), GCCLDD ends with 3x SEMI (0312b)
    end_off = 45 + code_len
    for k in range(3):
        assert read_nibbles(payload, end_off + k * 5, 5) == 0x0312B, f"Missing SEMI #{k}"
    print(f"  [PASS] GCCLDD.s -> {len(data)} bytes ({code_len} nibbles CODE, verified prologs & 3x SEMI)")


def test_orig_asm_samples(class_exe: Path, objdump_exe: Path, orig_src: Path, workdir: Path):
    samples = [
        orig_src / "saturn" / "samples" / "asm-test" / "len1.S",
        orig_src / "saturn" / "samples" / "asm-test" / "len2.S",
        orig_src / "saturn" / "samples" / "asm-test" / "len3.S",
        orig_src / "saturn" / "class" / "crt0.s",
    ]
    for src in samples:
        obj = workdir / (src.stem + ".o")
        run([str(class_exe), str(src), "-o", str(obj)])
        assert obj.read_bytes()[:4] == b"DLLC", f"Bad CLLD magic in {obj}"
        dump = run([str(objdump_exe), str(obj)]).stdout
        assert "Code len:" in dump, f"objdump output missing Code len for {src.name}"
        print(f"  [PASS] {src.name} -> {obj.stat().st_size} bytes (.o verified by objdump)")


def test_static_shared_link_and_regressions(
    class_exe: Path, clld_exe: Path, objdump_exe: Path, workdir: Path
):
    # 1. Shared library source (with CRLF, >250-char comment line, octal escapes, 4-char big-endian literal)
    long_comment = "; " + ("X" * 260)
    lib_src = (
        f"{long_comment}\r\n"
        "\txdef\t_helper\r\n"
        "\txdef\t_magic4\r\n"
        "_magic4\tequ\t\"ABCD\"\r\n"
        "_helper\r\n"
        "\tadd.a\t#1,c\r\n"
        "\trtn\r\n"
        "_msg\r\n"
        "\ttextr\t\"Hi\\041\\000\"\r\n"
    )
    lib_s = workdir / "libfoo.s"
    lib_s.write_bytes(lib_src.encode("ascii"))
    lib_o = workdir / "libfoo.o"
    run([str(class_exe), str(lib_s), "-o", str(lib_o)])

    # Check _magic4 big-endian value ("ABCD" == 0x41424344) via objdump!
    lib_dump = run([str(objdump_exe), str(lib_o)]).stdout
    assert "0000000041424344" in lib_dump, f"big_endian('ABCD') bug regressed!\n{lib_dump}"

    # Build shared library libfoo.sl + libfoo.slo
    lib_base = workdir / "libfoo"
    run([str(clld_exe), "-shared", "-o", str(lib_base), str(lib_o)])
    assert (workdir / "libfoo.sl").exists()
    assert (workdir / "libfoo.slo").exists()

    # 2. Main program using macro (-macros), local labels, external call to shared lib, and relocation
    main_src = (
        "INC2\tmacro\treg\r\n"
        "\tinc.a\treg\r\n"
        "\tinc.a\treg\r\n"
        "\tendmac\r\n"
        "\txref\t_helper\r\n"
        "\txdef\t_start\r\n"
        "_start\r\n"
        "\tclr.a\tc\r\n"
        "\tINC2\tc\r\n"
        "\tjsr\t_helper\r\n"
        ".done\r\n"
        "\tmove.ao\t#_data,d0\r\n"
        "\tbra\t.done\r\n"
        "_data\r\n"
        "\tdcr.5\t$12345\r\n"
    )
    main_s = workdir / "main.s"
    main_s.write_bytes(main_src.encode("ascii"))
    main_o = workdir / "main.o"
    run([str(class_exe), "-macros", str(main_s), "-o", str(main_o)])

    # Link HP48 executable against -lfoo
    prog48 = workdir / "prog48"
    run([str(clld_exe), f"-L{workdir}", "-o", str(prog48), str(main_o), "-lfoo"])
    data48 = prog48.read_bytes()
    assert data48[:8] == b"HPHP48-E"

    dump48 = run([str(objdump_exe), str(prog48)]).stdout
    assert "HP48 binary Rev E" in dump48
    assert "Need shared library 0: `libfoo.sl'" in dump48
    assert "Loader: `GCCLDD'" in dump48
    assert "into `libfoo.sl'" in dump48

    # Also test HP mnemonics mode in objdump
    dump48_hp = run([str(objdump_exe), "--hp", str(prog48)]).stdout
    assert "C=0" in dump48_hp or "C=C+1" in dump48_hp

    # Link HP49 executable against -lfoo
    prog49 = workdir / "prog49"
    run([str(clld_exe), "-hp49", f"-L{workdir}", "-o", str(prog49), str(main_o), "-lfoo"])
    data49 = prog49.read_bytes()
    assert data49[:8] == b"HPHP49-C"
    dump49 = run([str(objdump_exe), str(prog49)]).stdout
    assert "HP49 binary Rev C" in dump49

    print("  [PASS] Multi-module static/shared link, macros, CRLF, big_endian('ABCD'), HP48/HP49 headers, objdump")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--class-exe", required=True, type=Path)
    parser.add_argument("--clld-exe", required=True, type=Path)
    parser.add_argument("--objdump-exe", required=True, type=Path)
    parser.add_argument("--orig-src", required=True, type=Path)
    args = parser.parse_args()

    with tempfile.TemporaryDirectory(prefix="hp48xgcc_binutils_test_") as td:
        workdir = Path(td)
        test_gccldd(args.class_exe, args.orig_src, workdir)
        test_orig_asm_samples(args.class_exe, args.objdump_exe, args.orig_src, workdir)
        test_static_shared_link_and_regressions(
            args.class_exe, args.clld_exe, args.objdump_exe, workdir
        )

    print("All binutils end-to-end pipeline tests passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
