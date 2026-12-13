/*
 * Symbolic ROM entry addresses for HP49G / HP49G+ / HP50g (Saturn).
 * Every address below is verified directly against kasm/kasm/share/entry49.a
 * and kasm/doc/hp49g_hp48gii_listing.txt (supported entries only).
 */
#ifndef _HP48XGCC_ROM_HP49_H
#define _HP48XGCC_ROM_HP49_H

#ifdef C_STYLE_HEX
#define HEX(n) 0x##n
#else
#define HEX(n) $##n
#endif

#define PUSHhxsLoop	HEX(0596d)	/* push A.P onto stack; goto RPL */
#define DOCOL		HEX(02d9d)	/* begin composite object ("::") */
#define DOHSTR		HEX(02a4e)	/* PROLOG of hex string */
#define DOCSTR		HEX(02a2c)	/* PROLOG of ascii string */
#define DOBINT		HEX(02911)	/* PROLOG of binary int */
#define DOCODE		HEX(02dcc)	/* PROLOG of code object */
#define SEMI		HEX(0312b)	/* end composite object (";") */
#define CK1NOLASTWD	HEX(26297)	/* HP49G supported entry */
#define CKandDISPATCH1	HEX(26328)	/* HP49G CK&DISPATCH1 */
#define save_regs	HEX(0679b)	/* SAVPTR */
#define restore_regs	HEX(067d2)	/* GETPTR */
#define d0_row1		HEX(2677C)	/* HP49G D0->Row1 */
#define d0_sft1		HEX(26783)	/* HP49G D0->Sft1 */
#define DispOff		HEX(26798)	/* HP49G DispOff */
#define DispOn		HEX(2679F)	/* HP49G DispOn */
#define LINECOUNTg_49	HEX(8069A)	/* HP49G LINECOUNTg ghost byte in RAM */
#define addrLINECNTg	HEX(26CE6)	/* HP49G addrLINECNTg entry */
#define setmemerr	HEX(04FB6)	/* HP49G setmemerr */
#define Errjmp		HEX(05023)	/* HP49G Errjmp */
#define GPErrjmpC	HEX(266DB)	/* HP49G GPErrjmpC */

/*
 * Floating point functions (supported HP49G ML entries in fixed bank):
 * Note: transcendental functions (sin, cos, exp, log, ...) are implemented
 * portably in libm_hp49.c using ADDF/MULTF/DIVF/SQRTF rather than HP48-only
 * unsupported bank-0 jump-table addresses.
 */
#define SPLITA		HEX(31131)	/* HP49G SPLITA */
#define SPLITAC		HEX(31187)	/* HP49G SPLTAC */
#define TST15		HEX(3125D)	/* HP49G TST15 */
#define PACK		HEX(2F4A2)	/* HP49G PACK */
#define PACKSB		HEX(2F47D)	/* HP49G PACKSB */

#define ADDF		HEX(315BB)	/* HP49G ADDF */
#define MULTF		HEX(316FD)	/* HP49G MULTF */
#define DIVF		HEX(31756)	/* HP49G DIVF */
#define SQRTF		HEX(317EE)	/* HP49G SQRF */

/*
 * Memory- and object-related:
 */
#define CREATETEMP	HEX(06AD8)	/* HP49G CREATETEMP */
#define MAKESTR		HEX(05B79)	/* HP49G MAKE$ */

#endif /* _HP48XGCC_ROM_HP49_H */
