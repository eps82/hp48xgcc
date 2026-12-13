/*
 *  Saturn CPU disassembler interface (originally from x48 by Eddie C. Dost, GPLv2).
 *  Modernized for 64-bit C17/C++17 hosts.
 */

#ifndef HP48XGCC_BINUTILS_DISASM_H
#define HP48XGCC_BINUTILS_DISASM_H

#ifdef __cplusplus
extern "C" {
#endif

#define HP_MNEMONICS    0
#define CLASS_MNEMONICS 1

extern int disassembler_mode;
extern char *mode_name[];

extern unsigned int  read_nibble(unsigned long addr);
extern unsigned long disassemble(unsigned long addr, char *out);

#ifdef __cplusplus
}
#endif

#endif /* HP48XGCC_BINUTILS_DISASM_H */
