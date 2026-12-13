#!/usr/bin/env python3
"""Self-contained nibble-accurate Saturn CPU emulator and HP48/clld binary loader.

Loads unmodified clld-linked HP48/HP49G executables and their referenced `.sl`
shared libraries into 1 MiB nibble-addressable RAM, performs GCCLDD-equivalent
relocation and dynamic import resolution, provides minimal HP48 ROM service
traps (`save_regs`, `restore_regs`, `CREATETEMP`, `PUSHhxsLoop`, `setmemerr`),
and executes the program to completion.
"""

from __future__ import annotations

from decimal import Decimal, localcontext
from pathlib import Path
from typing import Optional

MASK64 = (1 << 64) - 1
MASK20 = (1 << 20) - 1

# Standard HP48 & HP49G ROM entry points referenced by runtime libraries
ROM_PUSHhxsLoop  = 0x0596D
ROM_save_regs    = 0x0679B
ROM_restore_regs = 0x067D2
ROM_CREATETEMP   = 0x06AD8
ROM_setmemerr_48 = 0x04FBB
ROM_setmemerr_49 = 0x04FB6
ROM_Errjmp       = 0x05023

# Display ROM entries (HP48 & HP49G)
ROM_INITDISP_48  = 0x01C7F
ROM_d0_row1_49   = 0x2677C
ROM_DispOn_49    = 0x2679F

# ML Floating-point ROM entries (HP48 & HP49G)
ROM_SPLITA_SET   = {0x2BC4A, 0x31131}
ROM_SPLITAC_SET  = {0x2BCA0, 0x31187}
ROM_TST15_SET    = {0x2BD76, 0x3125D}
ROM_ADDF_SET     = {0x2B7DC, 0x315BB}
ROM_MULTF_SET    = {0x2B91E, 0x316FD}
ROM_DIVF_SET     = {0x2B977, 0x31756}
ROM_SQRTF_SET    = {0x2B9F3, 0x317EE}


def _bcd12_to_ext(reg: int) -> tuple[int, int]:
    """HP SPLITA: convert 12-digit real in reg -> 15-digit extended real (exp_sign, mant15)."""
    sign = 9 if ((reg >> 60) & 0xF) >= 8 else 0
    mant12 = (reg >> 12) & ((1 << 48) - 1)
    if mant12 == 0:
        return (sign << 60), 0
    e3 = ((reg >> 8) & 0xF) * 100 + ((reg >> 4) & 0xF) * 10 + (reg & 0xF)
    exp = e3 if e3 < 500 else (e3 - 1000)
    e5 = exp if exp >= 0 else (100000 + exp)
    a_val = sign << 60
    for i in range(5):
        a_val |= (e5 % 10) << (i * 4)
        e5 //= 10
    b_val = mant12 << 12  # 12 digits in nibbles 14..3, 3 zero guard digits in 2..0
    return a_val, b_val


def _ext_to_decimal(a_reg: int, b_reg: int) -> Decimal:
    """Decode HP 15-digit extended real (A, B) into Python Decimal."""
    sign = -1 if ((a_reg >> 60) & 0xF) >= 8 else 1
    digits = []
    for i in range(14, -1, -1):
        d = (b_reg >> (i * 4)) & 0xF
        digits.append(str(min(d, 9)))
    if all(ch == "0" for ch in digits):
        return Decimal(0)
    e5 = 0
    for i in range(4, -1, -1):
        e5 = e5 * 10 + ((a_reg >> (i * 4)) & 0xF)
    exp = e5 if e5 < 50000 else (e5 - 100000)
    s = ("-" if sign < 0 else "") + digits[0] + "." + "".join(digits[1:]) + f"E{exp}"
    return Decimal(s)


def _decimal_to_ext(val: Decimal) -> tuple[int, int]:
    """Encode Python Decimal into HP 15-digit extended real (A, B)."""
    if val == 0:
        return 0, 0
    with localcontext() as ctx:
        ctx.prec = 15
        val = +val
        sign = 9 if val.is_signed() else 0
        t = val.as_tuple()
        digs = list(t.digits)
        while len(digs) < 15:
            digs.append(0)
        digs = digs[:15]
        exp = t.exponent + len(t.digits) - 1
        if exp > 49999:
            exp = 49999
        elif exp < -49999:
            return 0, 0
        e5 = exp if exp >= 0 else (100000 + exp)
        a_val = sign << 60
        for i in range(5):
            a_val |= (e5 % 10) << (i * 4)
            e5 //= 10
        b_val = 0
        for i, d in enumerate(digs):
            b_val |= (d & 0xF) << ((14 - i) * 4)
        return a_val, b_val

# Field selector index (0..7 for B-table / 0..15 for A-table) -> (lo, hi) nibbles
def _field_range(f: int, p: int) -> tuple[int, int]:
    f &= 0xF
    if f == 0:
        return (p, p)       # P
    if f == 1:
        return (0, p)       # WP
    if f == 2:
        return (2, 2)       # XS
    if f == 3:
        return (0, 2)       # X
    if f == 4:
        return (15, 15)     # S
    if f == 5:
        return (3, 14)      # M
    if f == 6:
        return (0, 1)       # B
    if f == 7:
        return (0, 15)      # W
    if f == 15:
        return (0, 4)       # A
    raise RuntimeError(f"Invalid Saturn field selector: {f:#x}")


def _get_field(val: int, lo: int, hi: int) -> int:
    width = hi - lo + 1
    return (val >> (lo * 4)) & ((1 << (width * 4)) - 1)


def _set_field(val: int, lo: int, hi: int, fval: int) -> int:
    width = hi - lo + 1
    mask = ((1 << (width * 4)) - 1) << (lo * 4)
    return (val & ~mask) | ((fval << (lo * 4)) & mask)


def _sign_ext(val: int, nibs: int) -> int:
    bits = nibs * 4
    if val & (1 << (bits - 1)):
        return val - (1 << bits)
    return val


def _saturn_add(x: int, y: int, width: int, dec: bool) -> tuple[int, int]:
    if not dec:
        mask = (1 << (width * 4)) - 1
        s = x + y
        return s & mask, 1 if s > mask else 0
    carry = 0
    res = 0
    for i in range(width):
        s = ((x >> (i * 4)) & 0xF) + ((y >> (i * 4)) & 0xF) + carry
        if s >= 10:
            s = (s - 10) & 0xF
            carry = 1
        else:
            carry = 0
        res |= s << (i * 4)
    return res, carry


def _saturn_sub(x: int, y: int, width: int, dec: bool) -> tuple[int, int]:
    if not dec:
        mask = (1 << (width * 4)) - 1
        d = x - y
        if d < 0:
            return (d + mask + 1) & mask, 1
        return d & mask, 0
    borrow = 0
    res = 0
    for i in range(width):
        d = ((x >> (i * 4)) & 0xF) - ((y >> (i * 4)) & 0xF) - borrow
        if d < 0:
            d = (d + 10) & 0xF
            borrow = 1
        else:
            borrow = 0
        res |= d << (i * 4)
    return res, borrow


def _saturn_not(x: int, width: int, dec: bool) -> int:
    if not dec:
        mask = (1 << (width * 4)) - 1
        return (~x) & mask
    res = 0
    for i in range(width):
        nx = (x >> (i * 4)) & 0xF
        res |= ((9 - nx) & 0xF) << (i * 4)
    return res


def bytes_to_nibbles(data: bytes) -> bytearray:
    out = bytearray(len(data) * 2)
    for i, b in enumerate(data):
        out[2 * i] = b & 0xF
        out[2 * i + 1] = (b >> 4) & 0xF
    return out


class SaturnCPU:
    """Nibble-accurate Saturn CPU interpreter with HP48/clld loader."""

    def __init__(self) -> None:
        self.mem = bytearray(1 << 20)  # 1 MiB nibble-addressable space (0x00000..0xFFFFF)
        self.regs = [0, 0, 0, 0]       # A=0, B=1, C=2, D=3 (64-bit)
        self.r = [0, 0, 0, 0, 0]       # R0..R4 (64-bit)
        self.d = [0, 0]                # D0, D1 (20-bit)
        self.pc = 0
        self.p = 0
        self.st = 0                    # 16-bit status
        self.hst = 0                   # 4-bit hardware status (XM=1, SB=2, SR=4, MP=8)
        self.carry = 0
        self.dec = False               # False=HEX, True=DEC
        self.rstk = [0] * 8
        self.rstk_ptr = 0
        self.halted = False
        self.exit_code: Optional[int] = None
        self.steps = 0
        self.heap_ptr = 0x90000        # Bump allocator for CREATETEMP

    def push_rstk(self, addr: int) -> None:
        self.rstk[self.rstk_ptr] = addr & MASK20
        self.rstk_ptr = (self.rstk_ptr + 1) & 7

    def pop_rstk(self) -> int:
        self.rstk_ptr = (self.rstk_ptr - 1) & 7
        val = self.rstk[self.rstk_ptr]
        self.rstk[self.rstk_ptr] = 0
        return val

    def read_nib(self, addr: int) -> int:
        return self.mem[addr & MASK20]

    def write_nib(self, addr: int, val: int) -> None:
        self.mem[addr & MASK20] = val & 0xF

    def read_nibs(self, addr: int, count: int) -> int:
        v = 0
        a = addr & MASK20
        for i in range(count):
            v |= self.mem[(a + i) & MASK20] << (i * 4)
        return v

    def write_nibs(self, addr: int, val: int, count: int) -> None:
        a = addr & MASK20
        for i in range(count):
            self.mem[(a + i) & MASK20] = (val >> (i * 4)) & 0xF

    def fetch(self) -> int:
        v = self.mem[self.pc & MASK20]
        self.pc = (self.pc + 1) & MASK20
        return v

    def fetch_nibs(self, count: int) -> int:
        v = 0
        for i in range(count):
            v |= self.fetch() << (i * 4)
        return v

    def _test_branch(self, cond: bool, disp_addr: int) -> None:
        disp = self.fetch_nibs(2)
        self.carry = 1 if cond else 0
        if cond:
            if disp == 0:
                self.pc = self.pop_rstk()
            else:
                self.pc = (disp_addr + _sign_ext(disp, 2)) & MASK20

    def _handle_rom_trap(self) -> bool:
        pc = self.pc
        if pc == ROM_save_regs or pc == ROM_restore_regs:
            self.pc = self.pop_rstk()
            return True
        if pc == ROM_CREATETEMP:
            # Allocate C.A nibbles from emulator heap; return address in D0, Carry=0
            size = self.regs[2] & MASK20
            addr = self.heap_ptr
            if addr + size + 16 > 0xE0000:
                self.carry = 1
            else:
                self.d[0] = addr
                self.heap_ptr = (addr + size + 15) & ~0xF
                self.carry = 0
            self.pc = self.pop_rstk()
            return True
        if pc == ROM_PUSHhxsLoop:
            # _exit jumps here with return value in A.WP (32-bit, P=7)
            self.exit_code = _get_field(self.regs[0], 0, self.p)
            self.halted = True
            return True
        if pc in (ROM_setmemerr_48, ROM_setmemerr_49, ROM_Errjmp):
            raise RuntimeError(f"HP48/HP49G ROM error trap at PC=0x{pc:05X}")
        # Display ROM entries
        if pc == ROM_INITDISP_48 or pc == ROM_DispOn_49:
            self.pc = self.pop_rstk()
            return True
        if pc == ROM_d0_row1_49:
            # Return mock HP49G system display grob address in D0 and A.A
            self.d[0] = 0x80000
            self.regs[0] = _set_field(self.regs[0], 0, 4, 0x80000)
            self.pc = self.pop_rstk()
            return True
        # Floating-point ML ROM entries (HP48 & HP49G)
        if pc in ROM_SPLITA_SET:
            self.dec = True
            self.regs[0], self.regs[1] = _bcd12_to_ext(self.regs[0])
            self.pc = self.pop_rstk()
            return True
        if pc in ROM_SPLITAC_SET:
            self.dec = True
            self.regs[0], self.regs[1] = _bcd12_to_ext(self.regs[0])
            self.regs[2], self.regs[3] = _bcd12_to_ext(self.regs[2])
            self.pc = self.pop_rstk()
            return True
        if pc in ROM_ADDF_SET:
            with localcontext() as ctx:
                ctx.prec = 15
                x = _ext_to_decimal(self.regs[0], self.regs[1])
                y = _ext_to_decimal(self.regs[2], self.regs[3])
                self.regs[0], self.regs[1] = _decimal_to_ext(x + y)
            self.hst &= ~0x3
            self.pc = self.pop_rstk()
            return True
        if pc in ROM_MULTF_SET:
            with localcontext() as ctx:
                ctx.prec = 15
                x = _ext_to_decimal(self.regs[0], self.regs[1])
                y = _ext_to_decimal(self.regs[2], self.regs[3])
                self.regs[0], self.regs[1] = _decimal_to_ext(x * y)
            self.hst &= ~0x3
            self.pc = self.pop_rstk()
            return True
        if pc in ROM_DIVF_SET:
            x = _ext_to_decimal(self.regs[0], self.regs[1])
            y = _ext_to_decimal(self.regs[2], self.regs[3])
            if y == 0:
                self.hst |= 0x1  # XM = 1 (Infinite / Undefined)
                self.p = 3 if x != 0 else 0
            else:
                with localcontext() as ctx:
                    ctx.prec = 15
                    self.regs[0], self.regs[1] = _decimal_to_ext(x / y)
                self.hst &= ~0x3
            self.pc = self.pop_rstk()
            return True
        if pc in ROM_SQRTF_SET:
            with localcontext() as ctx:
                ctx.prec = 15
                x = _ext_to_decimal(self.regs[0], self.regs[1])
                self.regs[0], self.regs[1] = _decimal_to_ext(x.sqrt() if x >= 0 else Decimal(0))
            self.hst &= ~0x3
            self.pc = self.pop_rstk()
            return True
        if pc in ROM_TST15_SET:
            x = _ext_to_decimal(self.regs[0], self.regs[1])
            y = _ext_to_decimal(self.regs[2], self.regs[3])
            p = self.p
            if p == 1:
                cond = x < y
            elif p == 2:
                cond = x == y
            elif p == 3:
                cond = x <= y
            elif p == 4:
                cond = x > y
            elif p == 6:
                cond = x >= y
            elif p == 13:
                cond = x != y
            else:
                raise RuntimeError(f"Unsupported TST15 predicate P={p}")
            self.carry = 1 if cond else 0
            self.pc = self.pop_rstk()
            return True
        return False

    def step(self) -> None:
        if self.halted:
            return
        if self._handle_rom_trap():
            return

        self.steps += 1
        start_pc = self.pc
        op = self.fetch()

        if op == 0x0:
            n = self.fetch()
            if n == 0x0:    # RTNSXM
                self.hst |= 0x1
                self.pc = self.pop_rstk()
            elif n == 0x1:  # RTN
                self.pc = self.pop_rstk()
            elif n == 0x2:  # RTNSC
                self.carry = 1
                self.pc = self.pop_rstk()
            elif n == 0x3:  # RTNCC
                self.carry = 0
                self.pc = self.pop_rstk()
            elif n == 0x4:  # SETHEX
                self.dec = False
            elif n == 0x5:  # SETDEC
                self.dec = True
            elif n == 0x6:  # RSTK=C (push)
                self.push_rstk(self.regs[2] & MASK20)
            elif n == 0x7:  # C=RSTK (pop)
                self.regs[2] = _set_field(self.regs[2], 0, 4, self.pop_rstk())
            elif n == 0x8:  # CLRST
                self.st &= ~0xFFF
            elif n == 0x9:  # C=ST
                self.regs[2] = (self.regs[2] & ~0xFFF) | (self.st & 0xFFF)
            elif n == 0xA:  # ST=C
                self.st = (self.st & ~0xFFF) | (self.regs[2] & 0xFFF)
            elif n == 0xB:  # CSTEX
                old_c = self.regs[2] & 0xFFF
                old_st = self.st & 0xFFF
                self.regs[2] = (self.regs[2] & ~0xFFF) | old_st
                self.st = (self.st & ~0xFFF) | old_c
            elif n == 0xC:  # P=P+1
                v = self.p + 1
                self.p = v & 0xF
                self.carry = 1 if v > 0xF else 0
            elif n == 0xD:  # P=P-1
                v = self.p - 1
                self.p = v & 0xF
                self.carry = 1 if v < 0 else 0
            elif n == 0xE:  # 0E f x : AND / OR
                f = self.fetch()
                x = self.fetch()
                lo, hi = _field_range(f, self.p)
                pairs = [(0, 1), (1, 2), (2, 0), (3, 2), (1, 0), (2, 1), (0, 2), (2, 3)]
                dst, src = pairs[x & 7]
                v1 = _get_field(self.regs[dst], lo, hi)
                v2 = _get_field(self.regs[src], lo, hi)
                res = (v1 & v2) if x < 8 else (v1 | v2)
                self.regs[dst] = _set_field(self.regs[dst], lo, hi, res)
            elif n == 0xF:  # RTI
                self.pc = self.pop_rstk()

        elif op == 0x1:
            n = self.fetch()
            if n in (0x0, 0x1, 0x2):
                fn = self.fetch()
                ac = 0 if fn < 8 else 2
                rn = fn & 7
                if rn > 4:
                    rn -= 4
                if n == 0x0:    # Rn=A / Rn=C
                    self.r[rn] = self.regs[ac]
                elif n == 0x1:  # A=Rn / C=Rn
                    self.regs[ac] = self.r[rn]
                else:           # ARnEX / CRnEX
                    self.regs[ac], self.r[rn] = self.r[rn], self.regs[ac]
            elif n == 0x3:
                x = self.fetch()
                ac = 2 if (x & 4) else 0
                dn = x & 1
                short = x >= 8
                exg = bool(x & 2)
                if short:
                    if exg:
                        old_d = self.d[dn] & 0xFFFF
                        old_r = self.regs[ac] & 0xFFFF
                        self.d[dn] = (self.d[dn] & 0xF0000) | old_r
                        self.regs[ac] = (self.regs[ac] & ~0xFFFF) | old_d
                    else:
                        self.d[dn] = (self.d[dn] & 0xF0000) | (self.regs[ac] & 0xFFFF)
                else:
                    if exg:
                        old_d = self.d[dn]
                        old_r = self.regs[ac] & MASK20
                        self.d[dn] = old_r
                        self.regs[ac] = _set_field(self.regs[ac], 0, 4, old_d)
                    else:
                        self.d[dn] = self.regs[ac] & MASK20
            elif n in (0x4, 0x5):
                fn = self.fetch()
                if n == 0x4:
                    lo, hi = (0, 4) if fn < 8 else (0, 1)
                else:
                    sub = self.fetch()
                    if fn < 8:
                        lo, hi = _field_range(sub, self.p)
                    else:
                        lo, hi = (0, sub)
                width = hi - lo + 1
                ac = 2 if (fn & 4) else 0
                dn = fn & 1
                is_load = bool(fn & 2)
                if is_load:
                    val = self.read_nibs(self.d[dn], width)
                    self.regs[ac] = _set_field(self.regs[ac], lo, hi, val)
                else:
                    val = _get_field(self.regs[ac], lo, hi)
                    self.write_nibs(self.d[dn], val, width)
            elif n in (0x6, 0x7, 0x8, 0xC):
                imm = self.fetch() + 1
                dn = 0 if n in (0x6, 0x8) else 1
                if n < 0x8:
                    v = self.d[dn] + imm
                    self.d[dn] = v & MASK20
                    self.carry = 1 if v > MASK20 else 0
                else:
                    v = self.d[dn] - imm
                    self.d[dn] = v & MASK20
                    self.carry = 1 if v < 0 else 0
            elif n in (0x9, 0xA, 0xB, 0xD, 0xE, 0xF):
                dn = 0 if n < 0xD else 1
                cnt = {1: 2, 2: 4, 3: 5}[n & 3]
                val = self.fetch_nibs(cnt)
                mask = (1 << (cnt * 4)) - 1
                self.d[dn] = (self.d[dn] & ~mask) | val
            else:
                raise RuntimeError(f"Unknown opcode 1{n:X} at 0x{start_pc:05X}")

        elif op == 0x2:
            self.p = self.fetch()

        elif op == 0x3:
            cnt = self.fetch() + 1
            for i in range(cnt):
                pos = (self.p + i) & 0xF
                nib = self.fetch()
                self.regs[2] = _set_field(self.regs[2], pos, pos, nib)

        elif op in (0x4, 0x5):
            disp_addr = self.pc
            disp = self.fetch_nibs(2)
            take = (self.carry == 1) if op == 0x4 else (self.carry == 0)
            if take:
                if disp == 0:
                    self.pc = self.pop_rstk()
                else:
                    self.pc = (disp_addr + _sign_ext(disp, 2)) & MASK20

        elif op == 0x6:
            disp_addr = self.pc
            disp = self.fetch_nibs(3)
            self.pc = (disp_addr + _sign_ext(disp, 3)) & MASK20

        elif op == 0x7:
            disp = self.fetch_nibs(3)
            ret = self.pc
            self.push_rstk(ret)
            self.pc = (ret + _sign_ext(disp, 3)) & MASK20

        elif op == 0x8:
            fn = self.fetch()
            if fn == 0x0:
                n = self.fetch()
                if n == 0x7:    # SHUTDN
                    self.halted = True
                elif n == 0x9:  # C+P+1
                    s = (self.regs[2] & MASK20) + self.p + 1
                    self.regs[2] = _set_field(self.regs[2], 0, 4, s & MASK20)
                    self.carry = 1 if s > MASK20 else 0
                elif n == 0x8:
                    sub = self.fetch()
                    if sub == 0x2:  # LA(n)
                        cnt = self.fetch() + 1
                        for i in range(cnt):
                            pos = (self.p + i) & 0xF
                            nib = self.fetch()
                            self.regs[0] = _set_field(self.regs[0], pos, pos, nib)
                    elif sub in (0x4, 0x5, 0x8, 0x9):  # ABIT/CBIT = 0/1
                        bit = self.fetch()
                        ac = 2 if (sub & 8) else 0
                        if sub & 1:
                            self.regs[ac] |= (1 << bit)
                        else:
                            self.regs[ac] &= ~(1 << bit)
                    elif sub in (0x6, 0x7, 0xA, 0xB):  # ?ABIT/?CBIT
                        bit = self.fetch()
                        ac = 2 if sub >= 0xA else 0
                        want = 1 if (sub & 1) else 0
                        cond = ((self.regs[ac] >> bit) & 1) == want
                        self._test_branch(cond, self.pc)
                    elif sub == 0xC:  # PC=(A)
                        self.pc = self.read_nibs(self.regs[0] & MASK20, 5)
                    elif sub == 0xE:  # PC=(C)
                        self.pc = self.read_nibs(self.regs[2] & MASK20, 5)
                    elif sub in (0x0, 0xF):  # INTON / INTOFF
                        pass
                    else:
                        raise RuntimeError(f"Unknown opcode 808{sub:X} at 0x{start_pc:05X}")
                elif n == 0xC:  # C=P n
                    pos = self.fetch()
                    self.regs[2] = _set_field(self.regs[2], pos, pos, self.p)
                elif n == 0xD:  # P=C n
                    pos = self.fetch()
                    self.p = _get_field(self.regs[2], pos, pos)
                elif n == 0xF:  # CPEX n
                    pos = self.fetch()
                    old = _get_field(self.regs[2], pos, pos)
                    self.regs[2] = _set_field(self.regs[2], pos, pos, self.p)
                    self.p = old
                else:
                    raise RuntimeError(f"Unknown opcode 80{n:X} at 0x{start_pc:05X}")

            elif fn == 0x1:
                n = self.fetch()
                if n < 4:  # rSLC
                    v = self.regs[n]
                    self.regs[n] = ((v << 4) & MASK64) | ((v >> 60) & 0xF)
                elif n < 8:  # rSRC
                    r = n & 3
                    v = self.regs[r]
                    self.regs[r] = (v >> 4) | ((v & 0xF) << 60)
                elif n == 8:  # r=r+/-CON fs, d
                    f = self.fetch()
                    rn = self.fetch()
                    d = self.fetch() + 1
                    lo, hi = _field_range(f, self.p)
                    width = hi - lo + 1
                    r = rn & 3
                    fv = _get_field(self.regs[r], lo, hi)
                    if rn < 8:
                        res, cy = _saturn_add(fv, d, width, self.dec)
                    else:
                        res, cy = _saturn_sub(fv, d, width, self.dec)
                    self.regs[r] = _set_field(self.regs[r], lo, hi, res)
                    self.carry = cy
                elif n == 9:  # rSRB.F fs
                    f = self.fetch()
                    r = self.fetch() & 3
                    lo, hi = _field_range(f, self.p)
                    fv = _get_field(self.regs[r], lo, hi)
                    if fv & 1:
                        self.hst |= 0x2
                    self.regs[r] = _set_field(self.regs[r], lo, hi, fv >> 1)
                elif n == 0xA:  # Rn=A/C.F / A/C=Rn.F / A/CRnEX.F
                    f = self.fetch()
                    mode = self.fetch()
                    c = self.fetch()
                    lo, hi = _field_range(f, self.p)
                    ac = 0 if c < 8 else 2
                    rn = c & 7
                    if mode == 0:
                        self.r[rn] = _set_field(self.r[rn], lo, hi, _get_field(self.regs[ac], lo, hi))
                    elif mode == 1:
                        self.regs[ac] = _set_field(self.regs[ac], lo, hi, _get_field(self.r[rn], lo, hi))
                    elif mode == 2:
                        va = _get_field(self.regs[ac], lo, hi)
                        vr = _get_field(self.r[rn], lo, hi)
                        self.regs[ac] = _set_field(self.regs[ac], lo, hi, vr)
                        self.r[rn] = _set_field(self.r[rn], lo, hi, va)
                    else:
                        raise RuntimeError(f"Unknown 81A mode {mode} at 0x{start_pc:05X}")
                elif n == 0xB:
                    sub = self.fetch()
                    if sub == 2:    # PC=A
                        self.pc = self.regs[0] & MASK20
                    elif sub == 3:  # PC=C
                        self.pc = self.regs[2] & MASK20
                    elif sub == 4:  # A=PC
                        self.regs[0] = _set_field(self.regs[0], 0, 4, self.pc)
                    elif sub == 5:  # C=PC
                        self.regs[2] = _set_field(self.regs[2], 0, 4, self.pc)
                    elif sub == 6:  # APCEX
                        old_pc = self.pc
                        self.pc = self.regs[0] & MASK20
                        self.regs[0] = _set_field(self.regs[0], 0, 4, old_pc)
                    elif sub == 7:  # CPCEX
                        old_pc = self.pc
                        self.pc = self.regs[2] & MASK20
                        self.regs[2] = _set_field(self.regs[2], 0, 4, old_pc)
                    else:
                        raise RuntimeError(f"Unknown 81B{sub:X} at 0x{start_pc:05X}")
                elif n >= 0xC:  # rSRB (W)
                    r = n & 3
                    if self.regs[r] & 1:
                        self.hst |= 0x2
                    self.regs[r] >>= 1
            elif fn == 0x2:  # HST &= ~n
                self.hst &= (~self.fetch()) & 0xF
            elif fn == 0x3:  # ?HST=0 n
                mask = self.fetch()
                self._test_branch((self.hst & mask) == 0, self.pc)
            elif fn == 0x4:  # ST=0 n
                self.st &= ~(1 << self.fetch())
            elif fn == 0x5:  # ST=1 n
                self.st |= (1 << self.fetch())
            elif fn in (0x6, 0x7):  # ?ST=0/1 n
                bit = self.fetch()
                want = 0 if fn == 0x6 else 1
                self._test_branch(((self.st >> bit) & 1) == want, self.pc)
            elif fn in (0x8, 0x9):  # ?P# / ?P=
                val = self.fetch()
                cond = (self.p != val) if fn == 0x8 else (self.p == val)
                self._test_branch(cond, self.pc)
            elif fn in (0xA, 0xB):  # A-field tests (?A=B, ?A>B, etc.)
                self._exec_test_9(0xF, 0 if fn == 0xA else 1)
            elif fn == 0xC:  # GOLONG
                disp_addr = self.pc
                disp = self.fetch_nibs(4)
                self.pc = (disp_addr + _sign_ext(disp, 4)) & MASK20
            elif fn == 0xD:  # GOVLNG
                self.pc = self.fetch_nibs(5)
            elif fn == 0xE:  # GOSUBL
                disp = self.fetch_nibs(4)
                ret = self.pc
                self.push_rstk(ret)
                self.pc = (ret + _sign_ext(disp, 4)) & MASK20
            elif fn == 0xF:  # GOSBVL
                target = self.fetch_nibs(5)
                self.push_rstk(self.pc)
                self.pc = target

        elif op == 0x9:
            fn = self.fetch()
            self._exec_test_9(fn & 7, 0 if fn < 8 else 1)

        elif op in (0xA, 0xB, 0xC, 0xD, 0xE, 0xF):
            if op in (0xA, 0xB):
                fn = self.fetch()
                c = 0 if fn < 8 else 1
                f = fn & 7
                grp = op
            else:
                f = 0xF
                c = op & 1
                grp = 0xA if op in (0xC, 0xD) else 0xB
            n = self.fetch()
            lo, hi = _field_range(f, self.p)
            width = hi - lo + 1
            self._exec_alu(grp, c, n, lo, hi, width)

        else:
            raise RuntimeError(f"Unknown opcode {op:X} at 0x{start_pc:05X}")

    def _exec_test_9(self, f: int, c: int) -> None:
        n = self.fetch()
        lo, hi = _field_range(f, self.p)
        pairs = [(0, 1), (1, 2), (2, 0), (3, 2)]
        r1, r2 = pairs[n & 3]
        v1 = _get_field(self.regs[r1], lo, hi)
        if c == 0 and n >= 8:
            v2 = 0
        else:
            v2 = _get_field(self.regs[r2], lo, hi)
        kind = ((n >> 2) & 3) + 4 * c
        if kind in (0, 2):
            cond = (v1 == v2)
        elif kind in (1, 3):
            cond = (v1 != v2)
        elif kind == 4:
            cond = (v1 > v2)
        elif kind == 5:
            cond = (v1 < v2)
        elif kind == 6:
            cond = (v1 >= v2)
        elif kind == 7:
            cond = (v1 <= v2)
        else:
            raise RuntimeError(f"Bad test kind {kind}")
        self._test_branch(cond, self.pc)

    def _exec_alu(self, grp: int, c: int, n: int, lo: int, hi: int, width: int) -> None:
        # Pair tables matching Saturn ISA (disasm.c op_str_af / hp_reg_1_af / hp_reg_2_af)
        add_pairs = [
            (0, 0, 1), (1, 1, 2), (2, 2, 0), (3, 3, 2),  # 0..3: A=A+B, B=B+C, C=C+A, D=D+C
            (0, 0, 0), (1, 1, 1), (2, 2, 2), (3, 3, 3),  # 4..7: r=r+r
            (1, 1, 0), (2, 2, 1), (0, 0, 2), (2, 2, 3),  # 8..B: B=B+A, C=C+B, A=A+C, C=C+D
            (0, 1, 0), (1, 2, 1), (2, 0, 2), (3, 2, 3),  # C..F: A=B-A, B=C-B, C=A-C, D=C-D
        ]
        # Copy / Exg pairs for grp==A, c==1 (n=4..F)
        copy_pairs = {
            4: (0, 1), 5: (1, 2), 6: (2, 0), 7: (3, 2),
            8: (1, 0), 9: (2, 1), 10: (0, 2), 11: (2, 3),
            12: (0, 1), 13: (1, 2), 14: (2, 0), 15: (3, 2),
        }

        if grp == 0xA:
            if c == 0:
                if n < 0xC:  # ADD
                    dst, r1, r2 = add_pairs[n]
                    v1 = _get_field(self.regs[r1], lo, hi)
                    v2 = _get_field(self.regs[r2], lo, hi)
                    res, cy = _saturn_add(v1, v2, width, self.dec)
                    self.regs[dst] = _set_field(self.regs[dst], lo, hi, res)
                    self.carry = cy
                else:  # DEC (r=r-1)
                    r = n & 3
                    v = _get_field(self.regs[r], lo, hi)
                    res, cy = _saturn_sub(v, 1, width, self.dec)
                    self.regs[r] = _set_field(self.regs[r], lo, hi, res)
                    self.carry = cy
            else:
                if n < 4:  # r=0
                    self.regs[n] = _set_field(self.regs[n], lo, hi, 0)
                elif n < 0xC:  # r1=r2
                    dst, src = copy_pairs[n]
                    self.regs[dst] = _set_field(self.regs[dst], lo, hi, _get_field(self.regs[src], lo, hi))
                else:  # r1r2EX
                    r1, r2 = copy_pairs[n]
                    v1 = _get_field(self.regs[r1], lo, hi)
                    v2 = _get_field(self.regs[r2], lo, hi)
                    self.regs[r1] = _set_field(self.regs[r1], lo, hi, v2)
                    self.regs[r2] = _set_field(self.regs[r2], lo, hi, v1)
        else:  # grp == 0xB
            if c == 0:
                if 4 <= n <= 7:  # INC (r=r+1)
                    r = n & 3
                    v = _get_field(self.regs[r], lo, hi)
                    res, cy = _saturn_add(v, 1, width, self.dec)
                    self.regs[r] = _set_field(self.regs[r], lo, hi, res)
                    self.carry = cy
                else:  # SUB / SUBR
                    dst, r1, r2 = add_pairs[n]
                    v1 = _get_field(self.regs[r1], lo, hi)
                    v2 = _get_field(self.regs[r2], lo, hi)
                    res, cy = _saturn_sub(v1, v2, width, self.dec)
                    self.regs[dst] = _set_field(self.regs[dst], lo, hi, res)
                    self.carry = cy
            else:
                r = n & 3
                fv = _get_field(self.regs[r], lo, hi)
                if n < 4:  # rSL (left shift 1 nibble)
                    mask = (1 << (width * 4)) - 1
                    self.regs[r] = _set_field(self.regs[r], lo, hi, (fv << 4) & mask)
                elif n < 8:  # rSR (right shift 1 nibble)
                    if fv & 0xF:
                        self.hst |= 0x2
                    self.regs[r] = _set_field(self.regs[r], lo, hi, fv >> 4)
                elif n < 0xC:  # NEG (r=-r)
                    res, cy = _saturn_sub(0, fv, width, self.dec)
                    self.regs[r] = _set_field(self.regs[r], lo, hi, res)
                    self.carry = cy
                else:  # NOT (r=-r-1)
                    self.regs[r] = _set_field(self.regs[r], lo, hi, _saturn_not(fv, width, self.dec))
                    self.carry = 0

    def load_and_link(self, exe_path: Path, shlib_dir: Path) -> int:
        """Load a clld-linked HP48 executable + its `.sl` shared libraries into RAM.
        Returns the entry PC of the relocated program."""
        exe_raw = exe_path.read_bytes()
        assert exe_raw[:8] in (b"HPHP48-E", b"HPHP49-C"), f"Bad header: {exe_raw[:8]!r}"
        nibs = bytes_to_nibbles(exe_raw)

        def rn(buf: bytearray, off: int, cnt: int) -> int:
            v = 0
            for i in range(cnt):
                v |= buf[off + i] << (i * 4)
            return v

        pos = 16
        assert rn(nibs, pos, 5) == 0x02D9D, "Expected DOCOL"
        pos += 5

        # Read DOIDNT shared library names (stored in reverse order for RPL stack)
        shlib_names: list[str] = []
        while rn(nibs, pos, 5) == 0x02E48:
            pos += 5
            nlen = rn(nibs, pos, 2)
            pos += 2
            chars = []
            for _ in range(nlen):
                chars.append(chr(rn(nibs, pos, 2)))
                pos += 2
            shlib_names.append("".join(chars))
        shlib_names.reverse()

        def load_libdata(buf: bytearray, start_pos: int, load_addr: int) -> tuple[int, int]:
            """Load DOEXT0 LIBDATA object at load_addr, apply relocs, return (code_base, after_rlist)."""
            assert rn(buf, start_pos, 5) == 0x02B88, f"Expected DOEXT0 at {start_pos}"
            obj_len = rn(buf, start_pos + 5, 5)
            body_end = start_pos + 5 + obj_len
            chunk = buf[start_pos:body_end]
            self.mem[load_addr : load_addr + len(chunk)] = chunk

            magic_addr = load_addr + 10
            assert self.read_nibs(magic_addr, 5) == 0x47430, "Bad GCC0 magic"
            rdl_len_addr = magic_addr + 5
            rdl_len = self.read_nibs(rdl_len_addr, 5)
            code_base = rdl_len_addr + rdl_len

            last_reloc_addr = rdl_len_addr + 5
            last_reloc = self.read_nibs(last_reloc_addr, 5)
            delta = (code_base - last_reloc) & MASK20
            self.write_nibs(last_reloc_addr, code_base, 5)

            p = last_reloc_addr + 5
            while True:
                rel_off = self.read_nibs(p, 5)
                p += 5
                if rel_off == 0:
                    break
                slot = (code_base + rel_off) & MASK20
                cur = self.read_nibs(slot, 5)
                self.write_nibs(slot, (cur + delta) & MASK20, 5)

            return code_base, p

        # Load executable at 0x20000
        code_bases: list[int] = []
        exe_base, p = load_libdata(nibs, pos, 0x20000)
        code_bases.append(exe_base)

        # Advance past base-address storage array (terminated by 00000)
        p += 5  # entry 0
        while self.read_nibs(p, 5) != 0:
            p += 5
        p += 5  # skip terminator 00000

        # Load shared libraries at 0x40000, 0x50000, ...
        next_addr = 0x40000
        for name in shlib_names:
            sl_path = shlib_dir / name
            assert sl_path.exists(), f"Shared library not found: {sl_path}"
            sl_raw = sl_path.read_bytes()
            sl_nibs = bytes_to_nibbles(sl_raw)
            sl_pos = 16
            assert rn(sl_nibs, sl_pos, 5) == 0x02D9D
            sl_pos += 5
            sl_base, _ = load_libdata(sl_nibs, sl_pos, next_addr)
            code_bases.append(sl_base)
            next_addr = (next_addr + len(sl_nibs) + 0x1FFF) & ~0xFFF

        # Resolve executable code-imports (cilist)
        while True:
            code_num = self.read_nibs(p, 2)
            p += 2
            if code_num == 0:
                break
            lib_idx = (code_num - 1) // 5
            lib_off = self.read_nibs(p, 5)
            p += 5
            code_off = self.read_nibs(p, 5)
            p += 5
            target_addr = (code_bases[lib_idx] + lib_off) & MASK20
            self.write_nibs((code_bases[0] + code_off) & MASK20, target_addr, 5)

        # Resolve shared-library imports (rl)
        for lib_idx in range(1, len(code_bases)):
            sl_base = code_bases[lib_idx]
            imp_ptr = sl_base  # GCCLDD walks backwards from code_base by 5 nibbles
            while True:
                code_num = self.read_nibs(p, 2)
                p += 2
                if code_num == 0:
                    break
                tgt_idx = (code_num - 1) // 5
                tgt_off = self.read_nibs(p, 5)
                p += 5
                imp_ptr -= 5
                dst_off = self.read_nibs(imp_ptr, 5)
                target_addr = (code_bases[tgt_idx] + tgt_off) & MASK20
                self.write_nibs((sl_base + dst_off) & MASK20, target_addr, 5)

        self.pc = exe_base
        return exe_base

    def run(self, max_steps: int = 500_000) -> int:
        while not self.halted:
            if self.steps >= max_steps:
                raise RuntimeError(
                    f"SaturnCPU exceeded {max_steps} steps at PC=0x{self.pc:05X} "
                    f"(A=0x{self.regs[0]:016X} C=0x{self.regs[2]:016X} P={self.p})"
                )
            self.step()
        assert self.exit_code is not None, "CPU halted without calling _exit"
        return self.exit_code
