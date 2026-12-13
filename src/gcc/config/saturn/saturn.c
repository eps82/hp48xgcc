/* $Id: saturn.c,v 1.1.1.10 1995/07/11 22:17:31 alex Exp $ */

/* Subroutines for insn-output.c for GNU compiler.  Saturn version.
   This port, done by Alex T. Ramos <ramos@engr.latech.edu> in 1994,
   is the first 4-bit port of GNU CC.

   Copyright (C) 1987, 1992 Free Software Foundation, Inc

This file is part of GNU CC.

GNU CC is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 1, or (at your option)
any later version.

GNU CC is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with GNU CC; see the file COPYING.  If not, write to
the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.  */

#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "rtl.h"
#include "regs.h"
#include "hard-reg-set.h"
#include "insn-flags.h"
#include "output.h"
#include "real.h"
#include "flags.h"

/* Under BSDi, the standard assert() is broken */
#define ASSERT(CONDITION) if(!(CONDITION)) abort();

/* RCS identification info */
	char *saturn_md_version = "";
	char *saturn_c_version  =
		"$Id: saturn.c,v 1.1.1.10 1995/07/11 22:17:31 alex Exp $";

/* Internal gcc variables */

	extern char *reg_names[];
	extern int   optimize;


/* Exported global variables */

	int parm_alloc_order[N_REG_PARMS] = PARM_ALLOC_ORDER;

	rtx cmp_op0 = 0, cmp_op1 = 0, cmp_insn = 0;

extern int simplejump_p ();
extern int *insn_addresses;
extern int asm_noperands ();
char *mode_fieldspec ();

/* Compute conservative upper-bound length in Saturn nibbles for INSN.
   Guaranteed >= actual emitted nibbles so shorten_branches() distances
   never underestimate true branch offsets.  */
int
saturn_insn_length (insn, default_len)
     rtx insn;
     int default_len;
{
    enum rtx_code code;
    rtx pat;

    if (!insn)
	return 0;
    code = GET_CODE (insn);
    if (code == NOTE || code == BARRIER || code == CODE_LABEL)
	return 0;

    pat = PATTERN (insn);
    if (GET_CODE (pat) == ADDR_VEC || GET_CODE (pat) == ADDR_DIFF_VEC)
	return default_len;
    if (GET_CODE (pat) == USE || GET_CODE (pat) == CLOBBER)
	return 0;
    if (GET_CODE (pat) == ASM_INPUT) {
	const char *s = XSTR (pat, 0);
	int count = 1;
	while (s && *s) {
	    if (*s == '\n' || *s == ';')
		count++;
	    s++;
	}
	return count * 26;
    }
    if (asm_noperands (pat) >= 0)
	return default_len * 2; /* default_len = asm_insn_count * 16 -> 32 nibs/insn */

    if (code == CALL_INSN)
	return 12;

    if (code == JUMP_INSN) {
	if (simplejump_p (insn))
	    return 8;
	if (GET_CODE (pat) == SET
	    && SET_DEST (pat) == pc_rtx
	    && GET_CODE (SET_SRC (pat)) == IF_THEN_ELSE) {
	    enum rtx_code ccode = GET_CODE (XEXP (SET_SRC (pat), 0));
	    rtx prev = prev_nonnote_insn (insn);

	    if (prev && GET_CODE (prev) == INSN
		&& GET_CODE (PATTERN (prev)) == PARALLEL)
		return 10; /* float compare branch */

	    if (ccode == EQ || ccode == NE
		|| ccode == GEU || ccode == GTU
		|| ccode == LEU || ccode == LTU) {
		if (prev && GET_CODE (prev) == INSN
		    && GET_CODE (PATTERN (prev)) == SET
		    && SET_DEST (PATTERN (prev)) == cc0_rtx) {
		    rtx csrc = SET_SRC (PATTERN (prev));
		    rtx op0 = (GET_CODE (csrc) == COMPARE) ? XEXP (csrc, 0) : csrc;
		    if (mode_fieldspec (op0) != 0)
			return 12;
		}
		return 18;
	    }

	    /* Signed compare branch */
	    if (prev && GET_CODE (prev) == INSN
		&& GET_CODE (PATTERN (prev)) == SET
		&& SET_DEST (PATTERN (prev)) == cc0_rtx) {
		rtx csrc = SET_SRC (PATTERN (prev));
		if (GET_CODE (csrc) != COMPARE
		    && REG_P (csrc)
		    && (REGNO (csrc) == REG_A || REGNO (csrc) == REG_C)
		    && GET_MODE_BITSIZE (GET_MODE (csrc)) <= 16)
		    return 26;
	    }
	    return 56;
	}
	return 4; /* indirect_jump / tablejump */
    }

    if (code == INSN) {
	if (GET_CODE (pat) == CONST_INT)
	    return 0; /* nop */
	if (GET_CODE (pat) == PARALLEL) {
	    if (XVECLEN (pat, 0) > 0
		&& GET_CODE (XVECEXP (pat, 0, 0)) == SET
		&& SET_DEST (XVECEXP (pat, 0, 0)) == cc0_rtx)
		return 8; /* cmpdf / cmptf */
	    return 26;
	}
	if (GET_CODE (pat) == SET) {
	    rtx dest = SET_DEST (pat);
	    rtx src  = SET_SRC (pat);
	    enum rtx_code scode = GET_CODE (src);
	    enum machine_mode dmode = GET_MODE (dest);

	    if (dest == cc0_rtx)
		return 0; /* integer tst/cmp emits nothing */

	    if (scode == ASHIFT || scode == LSHIFTRT || scode == ASHIFTRT) {
		rtx cnt = XEXP (src, 1);
		if (GET_CODE (cnt) == CONST_INT) {
		    int n = (int) INTVAL (cnt);
		    int shifts;
		    if (n <= 0)
			return 0;
		    shifts = (n % 4) + (n / 4);
		    if (scode == ASHIFTRT)
			return 36 + 8 * shifts;
		    return 6 + 4 * shifts;
		}
		return 8; /* libcall shift */
	    }

	    if (scode == PLUS && dmode == PDImode
		&& GET_CODE (XEXP (src, 1)) == CONST_INT) {
		int c = abs ((int) INTVAL (XEXP (src, 1)));
		if (c == 0)
		    return 0;
		if (c <= 112)
		    return ((c + 15) / 16) * 6;
		return 28;
	    }

	    if (scode == PLUS || scode == MINUS)
		return 6;

	    if (scode == SIGN_EXTEND)
		return (GET_MODE (XEXP (src, 0)) == PDImode) ? 4 : 10;

	    if (scode == ZERO_EXTEND)
		return 12;

	    if (scode == NEG && dmode == DFmode)
		return 8;

	    if (CONSTANT_P (src)) {
		if (src == const0_rtx
		    && REG_P (dest)
		    && REGNO (dest) >= REG_A && REGNO (dest) <= REG_D)
		    return 4;
		if (dmode == TImode || dmode == DFmode || dmode == TFmode)
		    return 26;
		if (dmode == DImode)
		    return 18;
		if (dmode == PDImode || dmode == SImode)
		    return 14;
		return 12;
	    }

	    if (dmode == QImode)
		return 10;
	    if (dmode == SImode && GET_CODE (dest) == MEM)
		return 10;
	    if (dmode == PDImode && REG_P (src) && REGNO (src) <= REG_D1)
		return 8;
	    if ((REG_P (dest) && REGNO (dest) >= REG_R0 && REGNO (dest) <= REG_R4)
		|| (REG_P (src) && REGNO (src) >= REG_R0 && REGNO (src) <= REG_R4))
		return 6;

	    return 4;
	}
    }

    return 26;
}

static int
saturn_label_distance (insn, label)
     rtx insn;
     rtx label;
{
    if (!insn_addresses || !insn || !label)
	return 100000;
    if (GET_CODE (label) == LABEL_REF)
	label = XEXP (label, 0);
    if (GET_CODE (label) != CODE_LABEL)
	return 100000;
    return insn_addresses[INSN_UID (label)] - insn_addresses[INSN_UID (insn)];
}

static char *
saturn_rel_jump_op (insn, label)
     rtx insn;
     rtx label;
{
    int dist = saturn_label_distance (insn, label);
    if (dist >= -1900 && dist <= 1900)
	return "bra.3";
    if (dist >= -30000 && dist <= 30000)
	return "bra.4";
    return "jmp";
}

char *
saturn_output_jump (insn, label)
     rtx insn;
     rtx label;
{
    static char buf[32];
    sprintf (buf, "%s %%0", saturn_rel_jump_op (insn, label));
    return buf;
}

/* Return 1 if hard register REG (at least GET_MODE_SIZE (GET_MODE (REG))
   nibbles wide) is provably dead starting at START along straight-line
   execution.  Conservative: returns 0 whenever uncertain.  */
static int
saturn_reg_dead_at (start, reg)
     rtx start;
     rtx reg;
{
    int regno = REGNO (reg);
    int need_size = GET_MODE_SIZE (GET_MODE (reg));
    int steps = 0;
    rtx insn = start;

    while (insn && steps < 12) {
	enum rtx_code code = GET_CODE (insn);
	if (code == NOTE || code == CODE_LABEL) {
	    insn = NEXT_INSN (insn);
	    continue;
	}
	if (code == BARRIER || code == CALL_INSN)
	    return 0;
	if (code == JUMP_INSN) {
	    if (simplejump_p (insn) && JUMP_LABEL (insn) && steps < 6) {
		insn = NEXT_INSN (JUMP_LABEL (insn));
		steps++;
		continue;
	    }
	    return 0;
	}
	if (code == INSN) {
	    rtx pat = PATTERN (insn);
	    if (GET_CODE (pat) == USE) {
		if (reg_overlap_mentioned_p (reg, pat))
		    return 0;
		insn = NEXT_INSN (insn);
		steps++;
		continue;
	    }
	    if (GET_CODE (pat) == CLOBBER) {
		rtx dest = XEXP (pat, 0);
		if (GET_CODE (dest) == REG
		    && REGNO (dest) == regno
		    && GET_MODE_SIZE (GET_MODE (dest)) >= need_size)
		    return 1;
		insn = NEXT_INSN (insn);
		steps++;
		continue;
	    }
	    if (GET_CODE (pat) == SET) {
		rtx dest = SET_DEST (pat);
		rtx src  = SET_SRC (pat);
		if (GET_CODE (src) == ASM_OPERANDS)
		    return 0;
		if (reg_overlap_mentioned_p (reg, src))
		    return 0;
		if (GET_CODE (dest) == REG) {
		    if (REGNO (dest) == regno) {
			if (GET_MODE_SIZE (GET_MODE (dest)) >= need_size)
			    return 1;
			return 0;
		    }
		    insn = NEXT_INSN (insn);
		    steps++;
		    continue;
		}
		if (reg_overlap_mentioned_p (reg, dest))
		    return 0;
		insn = NEXT_INSN (insn);
		steps++;
		continue;
	    }
	    return 0;
	}
	return 0;
    }
    /* Reached end of function: only FUNCTION_RETURN_REGNUM (C), D1, and R1
       can be live at function exit.  */
    if (insn == 0
	&& regno != FUNCTION_RETURN_REGNUM
	&& regno != FRAME_POINTER_REGNUM
	&& regno != STACK_POINTER_REGNUM)
	return 1;
    return 0;
}

/* Output movpdi, omitting the restoring move.a after exg.a when the source
   pointer register (D0) is dead.  */
char *
saturn_output_movpdi (insn, operands, which)
     rtx insn;
     rtx operands[2];
     int which;
{
    switch (which) {
    case 0:
    case 1:
    case 2:
    case 3:
	return "move.a %1,%0";
    case 4:
	return "move.a #%A1,%0";
    case 5:
	return "move.ao #%A1,%0";
    case 6:
	if (REG_P (operands[1])
	    && REGNO (operands[1]) != FRAME_POINTER_REGNUM
	    && (find_regno_note (insn, REG_DEAD, REGNO (operands[1])) != 0
		|| saturn_reg_dead_at (NEXT_INSN (insn), operands[1])))
	    return "exg.a %1,%0";
	return "exg.a %1,%0\n\tmove.a %0,%1";
    case 7:
	return "move.1 #0,p\n\tmove.ao #%A1,%0\n\tmove.1 #7,p";
    default:
	abort ();
    }
}

/* Exported functions */

int
branch_target(x)
     rtx x;
{
    return 1;
}

int
arithmetic_register(x)
     rtx x;
{
    if(REG_P(x) && REGNO(x)>=REG_A && REGNO(x)<=REG_D)
	return 1;
    else
	return 0;
}

/* Return true if OP is a CONST_INT equal to 1.
   This is an acceptable operand for inc or dec instructions.  */
int
immediate_one_operand (op, mode)
  rtx op;
  enum machine_mode mode;
{
  return (GET_CODE (op) == CONST_INT
	  && abs (INTVAL (op)) == 1);
}

/* Return true if OP is a CONST_INT, with OP <= 16.
   This is an acceptable operand for constant add instructions.  */
int
immediate_nib_p1_operand (op, mode)
  rtx op;
  enum machine_mode mode;
{
  return (GET_CODE (op) == CONST_INT
	  && INTVAL (op) != 0
	  && abs (INTVAL (op)) <= 16);
}

/* Return true if OP is a register or a Saturn add/sub immediate (-16..16, != 0). */
int
saturn_add_operand (op, mode)
  rtx op;
  enum machine_mode mode;
{
  if (register_operand (op, mode))
    return 1;
  if (GET_CODE (op) == CONST_INT)
    {
      HOST_WIDE_INT v = INTVAL (op);
      return (v != 0 && v >= -16 && v <= 16);
    }
  return 0;
}

/* Format add/inc/dec/sub for register + (register or -16..16 immediate). */
char *
saturn_output_add (operands, fs)
  rtx operands[3];
  char *fs;
{
  static char buf[64];
  if (GET_CODE (operands[2]) == CONST_INT)
    {
      HOST_WIDE_INT v = INTVAL (operands[2]);
      if (v == 1)
        sprintf (buf, "inc.%s %%0", fs);
      else if (v == -1)
        sprintf (buf, "dec.%s %%0", fs);
      else if (v > 0)
        sprintf (buf, "add.%s #%%2,%%0", fs);
      else
        sprintf (buf, "sub.%s #%%n2,%%0", fs);
      return buf;
    }
  sprintf (buf, "add.%s %%2,%%0", fs);
  return buf;
}

int
function_arg_regno_p(regno)
     int regno;
{
    int i;
    
    for (i=0; i<N_REG_PARMS; ++i) {
	if (regno == parm_alloc_order[i])
	    return 1;
    }
    return 0;
}

char *
mode_fieldspec(x)
     rtx x;
{
  switch (GET_MODE (x))
   {
      case QImode:
	return 0;
      case HImode: 
	return "b";
      case SImode:
	return 0;
      case PDImode:
	return "a";
      case DImode:
	return "wp";
      case TImode:
	return "w";
      default:
	abort();
    }
}

char *
reg_p_for_mode(x)
     rtx x;
{
  switch (GET_MODE (x))
   {
      case QImode:
        return "0";
      case HImode:
        return "1";
      case SImode:
        return "3";
      case PDImode:
        return "4";
      case DImode:
        return "7";
      case TImode:
        return "15";
      default:
        abort();
    }
}

char *
mode_spec (x)
     rtx x;
{
  switch (GET_MODE (x))
   {
      case QImode:
        return "qi";
      case HImode:
        return "hi";
      case SImode:
        return "si";
      case PDImode:
        return "pdi";
      case DImode:
        return "di";
      case TImode:
        return "ti";
      default:
        abort();
    }
}

void
output_lib_cmp (insn, x, y)
  rtx insn, x, y;
{
  rtx compare = next_cc0_user (insn);
  enum rtx_code code = GET_CODE (XEXP (XEXP (PATTERN (compare), 1), 0));
  enum machine_mode mode = GET_MODE (x);
  char *libcall;
  rtx l[1];

  switch (mode)
    {
      case DFmode:
        switch (code)
	  {
	    case EQ:
	      libcall = "__eqdf2";
	      break;

	    case NE:
	      libcall = "__nedf2";
	      break;

	    case GE:
	      libcall = "__gedf2";
	      break;

	    case GT:
	      libcall = "__gtdf2";
	      break;

	    case LE:
	      libcall = "__ledf2";
	      break;

	    case LT:
	      libcall = "__ltdf2";
	      break;

	    default:
	      abort ();
	  }
	break;

      default:
	abort ();
    }

  l[0] = gen_rtx (SYMBOL_REF, Pmode, libcall);
  assemble_external_libcall (l[0]);
  output_asm_insn ("jsr %0", l);
}

char *
cmp_jmp (insn, op, label, reversed)
     rtx insn;
     rtx op;
     rtx label;
     int reversed;
{
    enum cmp_type                 {  gt,   eq,   ge,   lt,   ne,   le  };
    enum cmp_type cmp_rev[]     = {  le,   ne,   lt,   ge,   eq,   gt  };
    static char *cmp_str[] 	= { "gt", "eq", "ge", "lt", "ne", "le" };

    static char 		temp[384];
    enum rtx_code 		code 		= GET_CODE (op);
    enum machine_mode 		mode   		= GET_MODE (XEXP (op, 0));
    static int 			jid 		= 0;
    int 			type, is_signed;
    int 			dist		= saturn_label_distance (insn, label);
    int 			is_short	= (dist >= -100 && dist <= 115);
    char 			*br_op		= saturn_rel_jump_op (insn, label);
    rtx 			x[3];

    *temp = '\0';

    if (GET_MODE_CLASS (GET_MODE (cmp_op0)) == MODE_FLOAT) {

	if (is_short) {
	    sprintf (temp, "bc%s %%0", reversed ? "c" : "s");
	} else {
	    sprintf (temp, "bc%s\t.J%d\n\t%s %%0\n.J%d",
		     reversed ? "s" : "c", jid, br_op, jid);
	    jid++;
	}
	goto done;
    }

    switch(code) {
    case GT:        type = gt; is_signed = 1; break;
    case LT:        type = lt; is_signed = 1; break;
    case GE:	    type = ge; is_signed = 1; break;
    case LE:	    type = le; is_signed = 1; break;
    case GEU:       type = ge; is_signed = 0; break;
    case GTU:       type = gt; is_signed = 0; break;
    case LEU:       type = le; is_signed = 0; break;
    case LTU:       type = lt; is_signed = 0; break;
	/* Sign doesn't matter in equality test, so treat as unsigned. */
    case EQ:        type = eq; is_signed = 0; break;
    case NE:        type = ne; is_signed = 0; break;
    default:  	    abort();
    }

    if(!is_signed) {
	char *fs = mode_fieldspec (cmp_op0);

	if (fs) {
	    if (is_short) {
		sprintf (temp, "b%s.%s %%1,%%2,%%0",
			 reversed ? cmp_str[cmp_rev[type]] : cmp_str[type],
			 fs);
	    } else {
		sprintf (temp, "b%s.%s %%1,%%2,.J%d\n\t%s %%0\n.J%d",
			 reversed ? cmp_str[type] : cmp_str[cmp_rev[type]],
			 fs, jid, br_op, jid);
		jid++;
	    }
	}
	else {
	    fs = reg_p_for_mode (cmp_op0);
	    sprintf (temp, "move.1 #%s,p\n\t"
			   "b%s.wp %%1,%%2,.J%d\n\t"
			   "move.1 #7,p\n\t"
			   "%s %%0\n"
			   ".J%d\n\t"
			   "move.1 #7,p",
		     fs, reversed ? cmp_str[type] : cmp_str[cmp_rev[type]],
		     jid, br_op, jid);
	    jid++;
	}

	goto done;
    }
    
    /* Signed comparison */

    if(!cmp_op1) {	/* against zero */
	enum machine_mode op_mode = GET_MODE (cmp_op0);
	int msn = GET_MODE_SIZE (op_mode) - 1;
	int bitsize = GET_MODE_BITSIZE (op_mode);

	if (reversed) {
	    reversed = 0;
	    type = cmp_rev[type];
	}

	/* Opt #5: Use single-instruction ?ABIT/?CBIT (bbs/bbc) for 4/8/16-bit
	   signed comparisons against zero when operand is in A or C.
	   Non-destructive: no P change for lt/ge (or HI gt/le), no restore! */
	if (bitsize <= 16
	    && REG_P (cmp_op0)
	    && (REGNO (cmp_op0) == REG_A || REGNO (cmp_op0) == REG_C)) {
	    int sign_bit = bitsize - 1;
	    char *fs = mode_fieldspec (cmp_op0);

	    if (type == lt) {
		if (is_short) {
		    sprintf (temp, "bbs #%d,%%1,%%0", sign_bit);
		} else {
		    int lose = jid++;
		    sprintf (temp, "bbc #%d,%%1,.J%d\n\t%s %%0\n.J%d",
			     sign_bit, lose, br_op, lose);
		}
	    }
	    else if (type == ge) {
		if (is_short) {
		    sprintf (temp, "bbc #%d,%%1,%%0", sign_bit);
		} else {
		    int lose = jid++;
		    sprintf (temp, "bbs #%d,%%1,.J%d\n\t%s %%0\n.J%d",
			     sign_bit, lose, br_op, lose);
		}
	    }
	    else if (type == gt) {
		int lose = jid++;
		if (fs) {
		    if (is_short) {
			sprintf (temp, "beq.%s %%1,0,.J%d\n\t"
				       "bbc #%d,%%1,%%0\n.J%d",
				 fs, lose, sign_bit, lose);
		    } else {
			sprintf (temp, "beq.%s %%1,0,.J%d\n\t"
				       "bbs #%d,%%1,.J%d\n\t"
				       "%s %%0\n.J%d",
				 fs, lose, sign_bit, lose, br_op, lose);
		    }
		} else {
		    int lose1 = jid++;
		    sprintf (temp, "bbs #%d,%%1,.J%d\n\t"
				   "move.1 #%d,p\n\t"
				   "beq.wp %%1,0,.J%d\n\t"
				   "move.1 #7,p\n\t"
				   "%s %%0\n"
				   ".J%d\n\t"
				   "move.1 #7,p\n"
				   ".J%d",
			     sign_bit, lose1, msn, lose, br_op, lose, lose1);
		}
	    }
	    else { /* type == le */
		if (fs && is_short) {
		    sprintf (temp, "bbs #%d,%%1,%%0\n\tbeq.%s %%1,0,%%0",
			     sign_bit, fs);
		} else if (fs) {
		    int win = jid++;
		    int lose = jid++;
		    sprintf (temp, "bbs #%d,%%1,.J%d\n\t"
				   "bne.%s %%1,0,.J%d\n"
				   ".J%d\n\t"
				   "%s %%0\n"
				   ".J%d",
			     sign_bit, win, fs, lose, win, br_op, lose);
		} else {
		    int win = jid++;
		    int lose = jid++;
		    sprintf (temp, "bbs #%d,%%1,.J%d\n\t"
				   "move.1 #%d,p\n\t"
				   "bne.wp %%1,0,.J%d\n\t"
				   "move.1 #7,p\n"
				   ".J%d\n\t"
				   "%s %%0\n"
				   ".J%d\n\t"
				   "move.1 #7,p",
			     sign_bit, win, msn, lose, win, br_op, lose);
		}
	    }
	    goto done;
	}

	{
	    int lose  = jid++;
	    int lose1 = jid++;
	    int win0  = jid++;
	    int carry_wins = (type == lt || type == le);
	    int note_dead0 = (cmp_insn && REG_P (cmp_op0)
			      && find_regno_note (cmp_insn, REG_DEAD, REGNO (cmp_op0)) != 0);
	    int dead0_taken = note_dead0
			      || (REG_P (cmp_op0) && saturn_reg_dead_at (label, cmp_op0));
	    int dead0_fall  = note_dead0
			      || (REG_P (cmp_op0) && saturn_reg_dead_at (NEXT_INSN (insn), cmp_op0));

	    static char *restore_clean = "\tlsr.p #1,%1\n";
	    static char *restore_full  = "\tnot.p %1\n\tlsr.p #1,%1\n\tnot.p %1\n";

	    /* Direct short branch when P==7, reg dead on taken path, and pure lt/ge */
	    if (is_short && msn == 7 && dead0_taken
		&& (type == lt || type == ge)) {
		sprintf (temp, "add.p %%1,%%1\n\tbc%c %%0",
			 carry_wins ? 's' : 'c');
		if (!dead0_fall) {
		    strcat (temp, "\n");
		    strcat (temp, carry_wins ? restore_clean : restore_full);
		    temp[strlen (temp) - 1] = '\0';
		}
		goto done;
	    }

	    if (msn != 7)
		sprintf (temp, "move.1 #%d,p\n\t", msn);

	    if (type == gt) {
		sprintf (temp + strlen (temp), "beq.wp %%1,0,.J%d\n\t", lose1);
	    }
	    else if (type == le) {
		sprintf (temp + strlen (temp), "beq.wp %%1,0,.J%d\n\t", win0);
	    }

	    sprintf (temp + strlen (temp), "add.p %%1,%%1\n\tbc%c .J%d\n",
		     carry_wins ? 'c' : 's', lose);

	    if (!dead0_taken) {
		strcat (temp, carry_wins ? restore_full : restore_clean);
	    }

	    if (type == le)
		sprintf (temp + strlen (temp), ".J%d\n", win0);

	    if (msn != 7)
		strcat (temp, "\tmove.1 #7,p\n");

	    sprintf (temp + strlen (temp), "\t%s %%0\n.J%d", br_op, lose);

	    if (!dead0_fall) {
		strcat (temp, "\n");
		strcat (temp, carry_wins ? restore_clean : restore_full);
		/* strip trailing newline so label/P-restore appends cleanly */
		temp[strlen (temp) - 1] = '\0';
	    }

	    if (type == gt)
		sprintf (temp + strlen (temp), "\n.J%d", lose1);

	    if (msn != 7)
		strcat (temp, "\n\tmove.1 #7,p");
	}
    }
    else {			/* sign-compare 2 registers */
	int   lose = jid++;
	int   msn = GET_MODE_SIZE (GET_MODE (cmp_op0)) - 1;
	int   note_dead0 = (cmp_insn && REG_P (cmp_op0)
			    && find_regno_note (cmp_insn, REG_DEAD, REGNO (cmp_op0)) != 0);
	int   note_dead1 = (cmp_insn && REG_P (cmp_op1)
			    && find_regno_note (cmp_insn, REG_DEAD, REGNO (cmp_op1)) != 0);
	int   dead0_taken = note_dead0
			    || (REG_P (cmp_op0) && saturn_reg_dead_at (label, cmp_op0));
	int   dead0_fall  = note_dead0
			    || (REG_P (cmp_op0) && saturn_reg_dead_at (NEXT_INSN (insn), cmp_op0));
	int   dead1_taken = note_dead1
			    || (REG_P (cmp_op1) && saturn_reg_dead_at (label, cmp_op1));
	int   dead1_fall  = note_dead1
			    || (REG_P (cmp_op1) && saturn_reg_dead_at (NEXT_INSN (insn), cmp_op1));

	/* Direct short branch when P==7 and both regs dead on taken path */
	if (is_short && msn == 7 && dead0_taken && dead1_taken) {
	    char *dir_op = reversed ? cmp_str[cmp_rev[type]] : cmp_str[type];
	    sprintf (temp, "add.p #8,%%1\n\t"
			   "add.p #8,%%2\n\t"
			   "b%s.wp %%1,%%2,%%0",
		     dir_op);
	    if (!dead0_fall)
		strcat (temp, "\n\tsub.p #8,%1");
	    if (!dead1_fall)
		strcat (temp, "\n\tsub.p #8,%2");
	    goto done;
	}

	/* here, reversed is not */
	char* operator = reversed ? cmp_str[type] : cmp_str[cmp_rev[type]];

	if(msn != 7)
	    sprintf(temp,		"move.1 #%d,p\n\t", msn);

	sprintf(temp+strlen(temp),	"add.p #8,%%1\n\t"
		                        "add.p #8,%%2\n\t"
		                        "b%s.wp %%1,%%2,.J%d\n",
		operator, lose);

	if (!dead0_taken)
	    strcat (temp, "\tsub.p #8,%1\n");
	if (!dead1_taken)
	    strcat (temp, "\tsub.p #8,%2\n");
	if (msn != 7)
	    strcat (temp, "\tmove.1 #7,p\n");

	sprintf(temp+strlen(temp),	"\t%s %%0\n.J%d", br_op, lose);

	if (!dead0_fall)
	    strcat (temp, "\n\tsub.p #8,%1");
	if (!dead1_fall)
	    strcat (temp, "\n\tsub.p #8,%2");
	if (msn != 7)
	    strcat (temp, "\n\tmove.1 #7,p");
    }
	    
 done:
    cmp_insn = 0;
    x[0]=label;
    x[1]=cmp_op0;
    x[2]=cmp_op1 ? cmp_op1 : const0_rtx;
    output_asm_insn (temp, x);

    return "";
}


char	*saturn_add_unroll = "112";	/* -munroll-adds-above-112 (7x 7c = 49c vs ~56c long add) */

char *

expand_inline_add_const (reg, cons)
     rtx reg;
     int cons;
{
    char 	template[256];
    int		unroll;

    if (1 != sscanf (saturn_add_unroll, "%d", &unroll)) {
	fatal ("-munroll-adds-above-XXX requires an integer argument");
    }

    if (abs(cons) > unroll) {
	sprintf (template, "push\n\tmove.1 #0,p\n\tmove.5 #$%x,c\n\t"
			   "exg.a a,%%0\n\tadd.a c,a\n\texg.a a,%%0\n\t"
			   "move.1 #7,p\n\tpop", cons & 0xfffff);
	output_asm_insn (template, &reg);
	return "";
    }
    if (cons>16) {
        expand_inline_add_const (reg,16);
        expand_inline_add_const (reg,cons-16);
        return "";
    }
    else
    if (cons < -16) {
        expand_inline_add_const (reg,-16);
        expand_inline_add_const (reg,cons+16);
        return "";
    }
    else
    if (cons == 0) {
        return "";
    }

    sprintf (template, "%s.a #%d,%%0", cons>0 ? "add" : "sub", abs(cons));
    output_asm_insn (template, &reg);
    return "";
}

char *
expand_inline_add (reg, add)
  rtx reg, add;
{
  char template [256];
  rtx  op[2];

  switch (GET_CODE (add))
    {
      case CONST:
	expand_inline_add (reg, XEXP (add, 0));
	break;
      case CONST_INT:
	expand_inline_add_const (reg, INTVAL (add));
	break;
      case LABEL_REF:
      case SYMBOL_REF:
	sprintf (template, "push\n\tmove.1 #0,p\n\tmove.ao #%%1,c\n\t"
			   "exg.a a,%%0\n\tadd.a c,a\n\texg.a a,%%0\n\t"
			   "move.1 #7,p\n\tpop");
	op[0] = reg;
	op[1] = add;
	output_asm_insn (template, op);
	break;
      case PLUS:
	expand_inline_add (reg, XEXP (add, 0));
	expand_inline_add (reg, XEXP (add, 1));
	break;
      default:
	abort ();
    }
  return "";
}

void
saturn_print_operand_address (file, addr)
     FILE *file;
     register rtx addr;
{
    switch (GET_CODE(addr)) {
    case REG:
	fprintf (file, "(%s)", reg_names[REGNO (addr)]);
	break;
    case SYMBOL_REF:
	assemble_name (file, XSTR(addr,0));
	break;
    case PLUS:
	warning ("compiling without optimization not supported");
	fprintf (file, "(%s+%ld)", reg_names[REGNO (XEXP(addr,0))],
		                  (long) INTVAL (XEXP (addr,1)));
	break;
    default:
	abort();
    }
}


/* Print an instruction operand X on file FILE.
   CODE is the code from the %-spec that requested printing this operand;
   if `%z3' was used to print operand 3, then CODE is 'z'.  */

void 
saturn_print_operand (file, x, code)
     FILE *file;
     rtx   x;
     char  code;
{

    if(code == 'm') {
	/*
         * print out the next available asm mode for the machine mode
	 * of this operand. This is for instructions that don't care
	 * about bits outside the used width.
         */
	if(GET_MODE(x) == SImode)
	    fputs("a", file);
	else
	    fputs(mode_fieldspec(x), file);
    }
    else
    switch (GET_CODE (x))
    {
    case REG:
	fprintf (file, "%s", reg_names[REGNO (x)]);
	break;
    case MEM:
	output_address (XEXP (x, 0));
	break;
    case LABEL_REF:
	saturn_print_operand (file, XEXP (x, 0), code);
	break;
    case CONST:
	saturn_print_operand (file, XEXP (x, 0), code);
	break;
      case CONST_INT:
	switch(code) {
	case 'P':
	    if(CONSTANT_P(x))
		fputc('#', file);
	    fprintf (file, "%lld", (long long) INTVAL(x));
	    break;
	case 'n':
	    fprintf (file, "%lld", (long long) (-INTVAL(x)));
	    break;
	case 'W':
	    fprintf (file, "$%016llx", (unsigned long long) INTVAL(x));
	    break;
	case 'L':
	    fprintf (file, "$%lx00000000", (unsigned long)(INTVAL(x) & 0xFFFFFFFFU));
	    break;
	case 'A':
	    fprintf (file, "$%05lx", (unsigned long)(INTVAL(x) & 0xfffff));
	    break;
	case 'B':
	    fprintf (file, "$%08lx", (unsigned long)(INTVAL(x) & 0xffffffffUL));
	    break;
	case 'C':
	    fprintf (file, "$%04lx", (unsigned long)(INTVAL(x) & 0xffff));
	    break;
	case 'D':
	    fprintf (file, "$%02lx", (unsigned long)(INTVAL(x) & 0xff));
	    break;
	default:
	    fprintf (file, "%lld", (long long) INTVAL(x));
	    break;
	}
	break;
    case SYMBOL_REF:
	assemble_name (file, XSTR(x,0));
	break;
    case CODE_LABEL: 
        {
	  char label[32];
	  ASM_GENERATE_INTERNAL_LABEL (label, "L", CODE_LABEL_NUMBER(x));
	  assemble_name (file, label);
        }
	break;
      case PLUS:
	saturn_print_operand (file, XEXP (x, 0), code);
	fprintf (file, "+");
	saturn_print_operand (file, XEXP (x, 1), code);
	break;
    default:
	abort();
    }
}

void
saturn_output_addr_const (file, x, size)
     FILE *file;
     rtx   x;
     int   size;
{
  char buf[256];

restart:
  switch (GET_CODE (x))
    {
      case SYMBOL_REF:
	assemble_name (file, XSTR (x, 0));
	break;

      case LABEL_REF:
	ASM_GENERATE_INTERNAL_LABEL (buf, "L", CODE_LABEL_NUMBER (XEXP (x, 0)));
	assemble_name (file, buf);
	break;

      case CODE_LABEL:
	ASM_GENERATE_INTERNAL_LABEL (buf, "L", CODE_LABEL_NUMBER (x));
	assemble_name (file, buf);
	break;

      case CONST_INT:
	switch (GET_MODE (x))
	  {
	    case VOIDmode:
	      switch (size)
		{
		  case 1:
		    goto size_for_qi;
		  case 2:
		    goto size_for_hi;
		  case 4:
		    goto size_for_si;
		  case 5:
		    goto size_for_pdi;
		  case 8:
		    goto size_for_di;
		  case 16:
		    goto size_for_ti_int;
		  default:
	            output_operand_lossage ("unknown size const_int operand");
		    break;
		}
	      break;
	    size_for_qi:
	    case QImode:
	      if (INTVAL (x) < 0 || INTVAL (x) > 0xf)
	        fprintf (file, "$%x", (unsigned int)(INTVAL (x) & 0xf));
	      else
	        fprintf (file, "%lu", (unsigned long)(INTVAL (x) & 0xf));
	      break;
	    size_for_hi:
	    case HImode:
	      if (INTVAL (x) < 0 || INTVAL (x) > 0xff)
	        fprintf (file, "$%x", (unsigned int)(INTVAL (x) & 0xff));
	      else
	        fprintf (file, "%lu", (unsigned long)(INTVAL (x) & 0xff));
	      break;
	    size_for_si:
	    case SImode:
	      if (INTVAL (x) < 0 || INTVAL (x) > 0xffff)
	        fprintf (file, "$%x", (unsigned int)(INTVAL (x) & 0xffff));
	      else
	        fprintf (file, "%lu", (unsigned long)(INTVAL (x) & 0xffff));
	      break;
	    size_for_pdi:
	    case PDImode:
	      if (INTVAL (x) < 0 || INTVAL (x) > 0xfffff)
	        fprintf (file, "$%x", (unsigned int)(INTVAL (x) & 0xfffff));
	      else
	        fprintf (file, "%lu", (unsigned long)(INTVAL (x) & 0xfffff));
	      break;
	    size_for_di:
	    case DImode:
	      if (INTVAL (x) < 0 || INTVAL (x) > 0x7fffffffLL)
	        fprintf (file, "$%08lx", (unsigned long)(INTVAL (x) & 0xffffffffUL));
	      else
	        fprintf (file, "%lu", (unsigned long)(INTVAL (x) & 0xffffffffUL));
	      break;

	    size_for_ti_int:
	    case TImode:
	      fprintf (file, "$%016llx", (unsigned long long) INTVAL (x));
	      break;

	    default:
	      output_operand_lossage ("unknown mode in const_int operand");
	      break;

	  }
	break;

      case CONST:
	saturn_output_addr_const (file, XEXP (x, 0), size);
	break;

      case CONST_DOUBLE:
	if (GET_MODE (x) == VOIDmode)
	  {
#if HOST_BITS_PER_WIDE_INT == 64
	    fprintf (file, "$%016llx", (unsigned long long) CONST_DOUBLE_LOW (x));
#else
	    if (CONST_DOUBLE_HIGH (x))
	      fprintf (file, "$%08lx%08lx",
		       (unsigned long) (CONST_DOUBLE_HIGH (x) & 0xffffffffUL),
		       (unsigned long) (CONST_DOUBLE_LOW (x) & 0xffffffffUL));
	    else if (CONST_DOUBLE_LOW (x) < 0)
	      fprintf (file, "$%08lx",
		       (unsigned long) (CONST_DOUBLE_LOW (x) & 0xffffffffUL));
	    else
	      fprintf (file, "%ld", (long) CONST_DOUBLE_LOW (x));
#endif
	  }
	else
	  output_operand_lossage ("floating constant misused");
	break;

      case PLUS:
	if (GET_CODE (XEXP (x, 0)) == CONST_INT)
	  {
	    saturn_output_addr_const (file, XEXP (x, 1), size);
	    if (INTVAL (XEXP (x, 0)) >= 0)
	      fprintf (file, "+");
	    saturn_output_addr_const (file, XEXP (x, 0), size);
	  }
	else
	  {
	    saturn_output_addr_const (file, XEXP (x, 0), size);
	    if (INTVAL (XEXP (x, 1)) >= 0)
	      fprintf (file, "+");
	    saturn_output_addr_const (file, XEXP (x, 1), size);
	  }
	break;

      case MINUS:
	x = simplify_subtraction (x);
	if (GET_CODE (x) != MINUS)
	  goto restart;

	saturn_output_addr_const (file, XEXP (x, 0), size);
	fprintf (file, "-");
	if (GET_CODE (XEXP (x, 1)) == CONST_INT
	    && INTVAL (XEXP (x, 1)) < 0)
	  {
	    fprintf (file, ASM_OPEN_PAREN);
	    saturn_output_addr_const (file, XEXP (x, 1), size);
	    fprintf (file, ASM_CLOSE_PAREN);
	  }
	else
	  saturn_output_addr_const (file, XEXP (x, 1), size);
	break;

      case ZERO_EXTEND:
      case SIGN_EXTEND:
	saturn_output_addr_const (file, XEXP (x, 0), size);
	break;

      default:
	output_operand_lossage ("invalid operand expression");
	break;
    }
}


enum reg_class
secondary_reload_class (class, mode, x)
     enum reg_class class;
     enum machine_mode mode;
     rtx  x;
{
    ASSERT(!REG_P(x) || REGNO(x)>=0);
    ASSERT(class>=0 && class<LIM_REG_CLASSES);
    ASSERT(class != NO_REGS);

    switch (GET_CODE(x)) {
    case REG:
    case SUBREG:
	switch (REGNO(x)) {
	/* only D and pseudos require C; all others can be moved through A */
	case REG_C:
	    return NO_REGS;
	case REG_A:
	    /* need REG_C if this class might contain REG_D */
	    return 
		TEST_HARD_REG_BIT(reg_class_contents[class], REG_D) ?
		CREG : NO_REGS;
	case REG_D0: case REG_D1: 
	case REG_B:  case REG_R0:
	case REG_R1: case REG_R2:
	case REG_R3: case REG_R4:
	    /* for these regs, CLASS is more important */
	    break;
	case REG_D:
	case REG_HS:
	default: /* pseudos fall here */
	    return class==CREG ? NO_REGS : CREG;
	}
	break;
    case SYMBOL_REF:
    case LABEL_REF:
    case CONST:
    case CONST_INT: {
	switch (class) {
	case AREG: case CREG: case ACREG:
#	if 0
	    /* this did not work too well. */
	    if ( abs(INTVAL (x)) <= 0xFFFFF) {
		return DnREG;
	    }
#	endif
	case DnREG: case PTR_REGS:
	    return NO_REGS;
	case DREG: case GENERAL_REGS:
	    return CREG;
	case RnREG: case BREG: case T_REGS:
	    return ACREG;
	default:
	    abort();
	}
    }
    case MEM:
	break;
    default:
	/* unexpected X value */
	abort ();
    }
    switch (class) {
    case GENERAL_REGS:
    case DREG:
	return CREG;
    case AREG: case CREG: case ACREG:
	return NO_REGS;
    case PTR_REGS:
    case DnREG:
    case RnREG:
    case BREG: case T_REGS:
	return ACREG;
    default:
	abort();
    }
}


enum reg_class
preferred_reload_class (x,class)
     rtx		x;
     enum reg_class 	class;
{
    return class;
}

#define MAGIC 10  /* make sure we notice here when new classes are added */

static	int	class_move_cost[N_REG_CLASSES-1][N_REG_CLASSES-1] = {
    	/*  a  b  c  d  q  D  R  -  hs D  t  g  X */
/* a */  {  2, 2, 2, 4, 4, 2, 2, 4, 9, 2, 2, 4, 4 },
/* b */  {  2, 2, 2, 4, 4, 4, 4, 4, 9, 4, 2, 4, 4 }, 
/* c */  {  2, 2, 2, 2, 2, 2, 2, 2, 9, 2, 2, 2, 2 },
/* d */  {  4, 4, 2, 2, 4, 4, 4, 4, 9, 4, 4, 4, 4 },
/* q */  {  4, 4, 2, 4, 4, 4, 4, 4, 9, 4, 4, 4, 4 },
/* D */  {  2, 4, 2, 4, 4, 4, 4, 4, 9, 4, 4, 4, 4 },
/* R */  {  2, 4, 2, 4, 4, 4, 4, 4, 9, 4, 4, 4, 4 },
/* - */  {  4, 4, 2, 4, 4, 4, 4, 2, 4, 4, 4, 4, 4 },
/* - */  {  9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9 },
/* D */  {  2, 4, 2, 4, 4, 4, 4, 4, 9, 4, 4, 4, 4 },
/* t */  {  2, 2, 2, 4, 4, 4, 4, 4, 9, 4, 4, 4, 4 },
/* g */  {  4, 4, 2, 4, 4, 4, 4, 4, 9, 4, 4, 4, 4 },
/* X */  {  4, 4, 2, 4, 4, 4, 4, 4, 9, 4, 4, 4, MAGIC }
};


int	register_move_cost(from, to) 
     int from, to;
{
    ASSERT(class_move_cost[ALL_REGS-1][ALL_REGS-1] == MAGIC);

    if (from==0 || to==0) {
	return 8;	/* this case occurs; meaning unknown */
    }
    return class_move_cost[from-1][to-1];
}


	         

static int saturn_omitted_prologue = 0;

static int
saturn_func_mentions_reg (regno)
     int regno;
{
    rtx insn;
    rtx reg = gen_rtx (REG, Pmode, regno);

    for (insn = get_insns (); insn; insn = NEXT_INSN (insn)) {
	if (GET_RTX_CLASS (GET_CODE (insn)) == 'i'
	    && reg_mentioned_p (reg, PATTERN (insn)))
	    return 1;
    }
    return 0;
}

static int
saturn_can_omit_prologue (local_storage_size)
     int local_storage_size;
{
    extern int current_function_args_size;
    extern int current_function_varargs;
    extern int current_function_stdarg;
    extern int leaf_function_p ();

    return (optimize
	    && local_storage_size == 0
	    && leaf_function_p ()
	    && current_function_args_size == 0
	    && !current_function_varargs
	    && !current_function_stdarg
	    && !saturn_func_mentions_reg (FRAME_POINTER_REGNUM)
	    && !saturn_func_mentions_reg (STACK_POINTER_REGNUM));
}

void
function_prologue(file, local_storage_size)       
     FILE *file;
     int local_storage_size;
{
    int	i;
	
    fprintf (file, "\t;; regs used: ");
    for (i=0; i<FIRST_PSEUDO_REGISTER; ++i) {
	if (regs_ever_live[i]) {
	    fprintf (file, " %s", reg_names[i]);
	}
    }
    saturn_omitted_prologue = saturn_can_omit_prologue (local_storage_size);
    if (saturn_omitted_prologue) {
	fputs (" (leaf: no prologue)\n", file);
    } else {
	fputs ("\n", file);
    }
    if (write_symbols != NO_DEBUG && current_function_name != NULL) {
	fprintf (file, "\t.func\t_%s,%d,%d\n",
		 current_function_name,
		 local_storage_size + 10,
		 saturn_omitted_prologue ? 1 : 0);
    }
    if (saturn_omitted_prologue) {
	return;
    }
    fprintf (file, "\tmove.a #%d,d0\n", local_storage_size + 10);
    fputs ("\tjsr ___prologue\n", file);
}

void
function_epilogue(file, local_storage_size)
     FILE *file;
     int local_storage_size;
{
    if (saturn_omitted_prologue)
	fputs ("\trtn\n", file);
    else
	fputs ("\tjmp ___epilogue\n", file);
    if (write_symbols != NO_DEBUG)
	fputs ("\t.endfunc\n", file);
}


rtx
find_add_insn(rtx insn, rtx stop)
{
    while (insn && insn!=stop) {
	if (GET_CODE(insn)==INSN &&
	    GET_CODE(PATTERN(insn))==SET &&
	    REG_P(SET_DEST(PATTERN(insn))) &&
	    REGNO(SET_DEST(PATTERN(insn)))==FRAME_POINTER_REGNUM &&
	    GET_CODE(SET_SRC(PATTERN(insn)))==PLUS) {
	    return insn;
	}
	insn = NEXT_INSN(insn);
    }
    return NULL;
}

rtx
find_float_cmp_insn (rtx insn, rtx stop)
{
  rtvec rtv;
  rtx comp;
 
  while (insn && insn != stop)
    {
      if (GET_CODE (insn) == INSN &&
          GET_CODE (PATTERN (insn)) == PARALLEL &&
          (rtv = XVEC (PATTERN (insn), 0)) &&
          GET_CODE (RTVEC_ELT (rtv, 0)) == SET &&
          (comp = XEXP (RTVEC_ELT (rtv, 0), 1)) &&
          GET_CODE (comp) == COMPARE &&
          GET_CODE (XEXP (comp, 0)) == REG &&
          GET_MODE_CLASS (GET_MODE (XEXP (comp, 0))) == MODE_FLOAT)
        {
          return insn;
        }
      insn = NEXT_INSN (insn);
    }
  return NULL;
}

int
frame_pointer_used_between_p (insn, stop)
     rtx insn, stop;
{
    if (reg_used_between_p(frame_pointer_rtx,insn,stop)) {
	return 1;
    }
    if (find_float_cmp_insn (insn, stop)) {
	return 1;
    }
    while ( (insn = NEXT_INSN(insn)) && insn != stop) {
	if (GET_CODE (insn) == CALL_INSN
	    || GET_CODE (insn) == JUMP_INSN
	    || GET_CODE (insn) == BARRIER
	    || GET_CODE (insn) == CODE_LABEL)
	    return 1;
    }
    return 0;
}

void
optimize_adjacent_addition()
{
    int		bb;
    rtx		insn;

    extern	int n_basic_blocks;
    extern	rtx *basic_block_head, *basic_block_end;

    for (bb=0; bb<n_basic_blocks; ++bb) {	
	insn = basic_block_head[bb];
	while (insn = find_add_insn(insn, basic_block_end[bb])) {
	    rtx second = find_add_insn(NEXT_INSN(insn), basic_block_end[bb]);
	    if (second && !frame_pointer_used_between_p(insn, second)) {
		XEXP(SET_SRC(PATTERN(insn)),1) = gen_rtx 
		    (CONST_INT,
		     VOIDmode,
		     INTVAL(XEXP(SET_SRC(PATTERN(insn)),1))
		     + INTVAL(XEXP(SET_SRC(PATTERN(second)),1)));
		delete_insn(second);
	    }
	    insn = NEXT_INSN(insn);
	}
    }
}

void
fake_indexed_addressing(insn)
     rtx insn;
{
    int	 xop;
    rtx	 subreg, trunc, mem, sub;
    rtx  base_reg, index, set[2];

    do {
        if (GET_CODE (insn) != INSN || GET_CODE (PATTERN (insn)) != SET) 
	    continue;

	for (xop=0;
	     xop<=1 && GET_CODE (mem = XEXP (PATTERN(insn), xop)) != MEM;
	     ++xop) {
	    /* empty loop */
	}

        if (xop<2 && GET_CODE (XEXP (mem,0)) == PLUS)
	{
	    base_reg = XEXP (XEXP (mem, 0), 0);
	    index    = XEXP (XEXP (mem, 0), 1);
	
	    emit_insn_before (gen_addpdi3 (base_reg, base_reg, index), insn);
	    index	= gen_rtx (CONST_INT, VOIDmode, -INTVAL(index));
	    emit_insn_after  (gen_addpdi3 (base_reg, base_reg, index), insn);

	    set[xop]  = gen_rtx (MEM, GET_MODE(mem), base_reg);
	    set[!xop] = XEXP (PATTERN(insn), !xop);

	    emit_insn_after (gen_rtx (SET, VOIDmode, set[0], set[1]), insn);
	    delete_insn (insn);
	}
	else {			/* xop == 2 (no MEM found) */

	    trunc = subreg = XEXP (PATTERN(insn), 1);

	    if (GET_CODE (subreg) == SUBREG
		&& GET_CODE (mem = XEXP (subreg, 0)) == MEM
		&& GET_CODE (XEXP (mem,0)) == PLUS)

	    {
		base_reg = XEXP (XEXP (mem, 0), 0);
		index    = XEXP (XEXP (mem, 0), 1);
	
		emit_insn_before (gen_addpdi3 (base_reg, base_reg, index), 
				  insn);
		index	= gen_rtx (CONST_INT, VOIDmode, -INTVAL(index));
		emit_insn_after  (gen_addpdi3 (base_reg, base_reg, index),
				  insn);

		sub = gen_rtx (MEM, GET_MODE(mem), base_reg);

		set[0] = XEXP (PATTERN (insn), 0);
		set[1] = gen_rtx (SUBREG, GET_MODE(subreg), sub, XINT (subreg,
								       1));

		emit_insn_after (gen_rtx (SET, VOIDmode, set[0], set[1]),
				 insn);
		delete_insn (insn);
	    }
	    else
	    if (GET_CODE (trunc) == TRUNCATE
		&& GET_MODE (trunc) == PDImode
		&& GET_CODE (mem = XEXP (trunc, 0)) == MEM
		&& GET_CODE (XEXP (mem,0)) == PLUS) 
	    {
		base_reg = XEXP (XEXP (mem, 0), 0);
		index    = XEXP (XEXP (mem, 0), 1);
	
		emit_insn_before (gen_addpdi3 (base_reg, base_reg, index),
				  insn);
		index	= gen_rtx (CONST_INT, VOIDmode, -INTVAL(index));
		emit_insn_after  (gen_addpdi3 (base_reg, base_reg, index),
				  insn);

		sub = gen_rtx (MEM, GET_MODE(mem), base_reg);

		set[0] = XEXP (PATTERN (insn), 0);
		set[1] = gen_rtx (TRUNCATE, GET_MODE(trunc), sub);

		emit_insn_after (gen_rtx (SET, VOIDmode, set[0], set[1]),
				 insn);
		delete_insn (insn);
	    }
	}
    } 
    while(insn = NEXT_INSN(insn));

    if (optimize) {
	optimize_adjacent_addition();
    }
}


char *
output_shift_insn (operands, type, sense)
     rtx operands[3];
     char type, sense;
{
    int 	n;
    char 	tem[200];
    char	libcall[20];
    rtx		l;
    char	*fs = mode_fieldspec (operands[0]);
    char	*p = 0;

    if (!fs)
      {
	p = reg_p_for_mode (operands[0]);
	fs = "wp";
      }
    if (GET_CODE (operands[2]) == CONST_INT)
      {	
	n = INTVAL (operands[2]);
	if (n <= 0)
	  return "";
	if (type == 'a' && sense == 'r')
	  {
	    /* True arithmetic right shift using identity: ashr(x,n) = ~lshr(~x,n) for x < 0. */
	    static int ashr_lbl_id = 0;
	    int lid = ++ashr_lbl_id;
	    int rem;
	    const char *top_p = p;

	    if (!top_p && GET_MODE (operands[0]) == TImode)
	      top_p = "15";

	    if (top_p)
	      {
		sprintf (tem, "move.1 #%s,p", top_p);
		output_asm_insn (tem, operands);
	      }
	    output_asm_insn ("add.p %0,%0", operands);
	    sprintf (tem, "bcc @LashrP%d", lid);
	    output_asm_insn (tem, operands);
	    output_asm_insn ("lsr.p #1,%0", operands);
	    sprintf (tem, "not.%s %%0", fs);
	    output_asm_insn (tem, operands);
	    output_asm_insn ("sub.p #8,%0", operands);
	    rem = n;
	    while (rem % 4)
	      {
		rem--;
		sprintf (tem, "lsr.%s #1,%%0", fs);
		output_asm_insn (tem, operands);
	      }
	    while (rem)
	      {
		rem -= 4;
		sprintf (tem, "lsr.%s #4,%%0", fs);
		output_asm_insn (tem, operands);
	      }
	    sprintf (tem, "not.%s %%0", fs);
	    output_asm_insn (tem, operands);
	    sprintf (tem, "bra @LashrE%d", lid);
	    output_asm_insn (tem, operands);
	    fprintf (asm_out_file, "@LashrP%d\n", lid);
	    output_asm_insn ("lsr.p #1,%0", operands);
	    rem = n;
	    while (rem % 4)
	      {
		rem--;
		sprintf (tem, "lsr.%s #1,%%0", fs);
		output_asm_insn (tem, operands);
	      }
	    while (rem)
	      {
		rem -= 4;
		sprintf (tem, "lsr.%s #4,%%0", fs);
		output_asm_insn (tem, operands);
	      }
	    fprintf (asm_out_file, "@LashrE%d\n", lid);
	    if (top_p)
	      output_asm_insn ("move.1 #7,p", operands);
	    return "";
	  }
	if (p)
	  {
	    sprintf (tem, "move.1 #%s,p", p);
	    output_asm_insn (tem, operands);
	  }
	while (n % 4)
	  {
	    n--;
	    sprintf (tem, "ls%c.%s #1,%%0", sense, fs);
	    output_asm_insn (tem, operands);
	  }
	while (n)
	  {
	    n -= 4;
	    sprintf (tem, "ls%c.%s #4,%%0", sense, fs);
	    output_asm_insn (tem, operands);
	  }
	if (p)
	  {
	    sprintf (tem, "move.1 #7,p");
	    output_asm_insn (tem, operands);
	  }
      }
    else
     {
	sprintf (libcall, "__%csh%c%s2", type, sense, mode_spec (operands[0]));
	l = gen_rtx (SYMBOL_REF, Pmode, libcall);
	assemble_external_libcall (l);
	sprintf (tem, "jsr %%1 ; %s-shift '%%0' for '%%2' bits",
		 (sense == 'r') ? "right" : "left");
	operands[1] = l;
	output_asm_insn (tem, operands);
     }
    return "";
}

/*
 * Floating point emulation for the HP48.
 */

#include "tree.h"

#define DOMAIN		1
#define SING		2
#define OVERFLOW	3
#define UNDERFLOW	4
#define TLOSS		5
#define PLOSS		6
#define INVALID		7

#define NMSGS		8

static char *errmsg[NMSGS] =
{
  "unknown",
  "domain",
  "singularity",
  "overflow",
  "underflow",
  "total loss of precision",
  "partial loss of precision",
  "invalid operation"
};

int merror = 0;
extern int merror;

struct saturn_ereal {
  char               sign;
  unsigned long long mhi;
  unsigned long long mlo;
  char               esign;
  unsigned short     exp;
};

void
saturn_real_error (name, code)
  char *name;
  int code;
{
  char errstr[80];

  /* Display string passed by calling function, which is supposed to be
     the name of the function in which the error occurred.

     Display error message defined by the code argument. */

  if ((code < 0) || (code >= NMSGS))
    code = 0;
  sprintf (errstr, " %s %s error", name, errmsg[code]);
  if (extra_warnings)
    warning (errstr);
  merror = code + 1;
}

void
saturn_real_clear (r)
  REAL_VALUE_TYPE *r;
{
  r->sign = 1;
  r->mant = 0;
  r->esign = 1;
  r->exp = 0;
}

void
saturn_real_copy (src, dst)
  REAL_VALUE_TYPE *src;
  REAL_VALUE_TYPE *dst;
{
  memcpy ((char *)dst, (char *)src, sizeof (REAL_VALUE_TYPE));
}

REAL_VALUE_TYPE
saturn_real_normalize (e, mode)
  struct saturn_ereal e;
  enum machine_mode mode;
{
  REAL_VALUE_TYPE x;
  unsigned long long t;
  long exp;
  long max_exp;

  if (e.mhi == 0 && e.mlo == 0)
    {
      exp = 0;
      goto pack;
    }

  exp = e.esign * e.exp;

  while (e.mhi < 100000000000000ULL)
    {
      /* scale left */
      t = e.mlo / 1000000000000000ULL;
      e.mlo = e.mlo % 1000000000000000ULL;
      e.mlo *= 10;
      e.mhi *= 10;
      e.mhi += t;
      exp -= 1;
    }

  do
    {
      while (e.mhi >= 1000000000000000ULL)
        {
          /* scale right */
          e.mlo /= 10;
          t = e.mhi % 10;
          e.mlo += t * 1000000000000000ULL;
          e.mhi /= 10;
          exp += 1;
        }

      switch (mode)
        {
          case SFmode:
          case DFmode:
            t = e.mhi % 1000;
	    t /= 100;
            if (t >= 5)
              e.mhi += 1000;
	    e.mhi -= e.mhi % 1000;
	    break;
          default:
            t = e.mlo / 1000000000000000ULL;
            if (t >= 5)
              e.mhi += 1;
	    break;
        }
    }
  while (e.mhi >= 1000000000000000ULL);

  switch (mode)
    {
      case SFmode:
      case DFmode:
	max_exp = 499;
	break;
      default:
	max_exp = 49999;
	break;
    }

  if (abs (exp) > max_exp)
    {
      if (exp < 0)
	{
          saturn_real_error ("real_normalize", UNDERFLOW);
	  e.mhi = 100000000000000ULL;
	  exp = -max_exp;
	}
      else
	{
          saturn_real_error ("real_normalize", OVERFLOW);
	  switch (mode)
	    {
	      case SFmode:
	      case DFmode:
		e.mhi = 999999999999000ULL;
		break;
	      default:
		e.mhi = 999999999999999ULL;
		break;
	    }
	  exp = max_exp;
	}
    }

pack:
  x.sign = e.sign;
  x.mant = e.mhi;
  if (exp < 0)
    {
      x.esign = -1;
      x.exp = -exp;
    }
  else
    {
      x.esign = 1;
      x.exp = exp;
    }
  return x;
}

REAL_VALUE_TYPE
saturn_real_add (d1, d2)
  REAL_VALUE_TYPE d1;
  REAL_VALUE_TYPE d2;
{
  struct saturn_ereal e;
  REAL_VALUE_TYPE tmp;
  unsigned long long f;
  int i, c, t;
  int sign, shift;
  long e1, e2;

  e1 = d1.esign * d1.exp;
  e2 = d2.esign * d2.exp;
  if (e1 < e2)
    {
      saturn_real_copy (&d1, &tmp);
      saturn_real_copy (&d2, &d1);
      saturn_real_copy (&tmp, &d2);
    }
  e.exp = d1.exp;
  e.esign = d1.esign;

  shift = e.exp - d2.exp;

  if (shift > 17)
    {
      e.sign = d1.sign;
      e.mhi = d1.mant;
      e.mlo = 0;
    }
  else
    {
      /* perform addition */

      sign = 0;
      if (d1.sign != d2.sign)
	sign = 1;

      e.sign = d1.sign;

      f = 1;
      for (i = shift + 1; i < 16; i++)
        f *= 10;

      c = 0;
      e.mlo = 0;
      for (i = 0; i < shift; i++)
	{
	  if (sign)
	    t = c - (d2.mant % 10);
	  else
	    t = c + (d2.mant % 10);
	  c = t / 10;
	  t = t % 10;
          e.mlo += t * f;
	  d2.mant /= 10;
	  f *= 10;
	}

      f = 1;
      e.mhi = 0;
      for (i = 0; i < 15; i++)
	{
	  t = d1.mant % 10;
	  if (sign)
	    t += c - (d2.mant % 10);
	  else
	    t += c + (d2.mant % 10);
	  c = t / 10;
	  t = t % 10;
	  e.mhi += t * f;
	  d1.mant /= 10;
	  d2.mant /= 10;
          f *= 10;
	}

      if (c != 0)
	{
	  c = c % 10;
	  if (sign)
	    e.sign = -e.sign;
	  e.mhi += c * f;
	}
    }
  
  /* normalize */
  return saturn_real_normalize (e, VOIDmode);
}

REAL_VALUE_TYPE
saturn_real_sub (d1, d2)
  REAL_VALUE_TYPE d1;
  REAL_VALUE_TYPE d2;
{
  d2 = saturn_real_negate (d2);
  return saturn_real_add (d1, d2);
}

REAL_VALUE_TYPE
saturn_real_mul (d1, d2)
  REAL_VALUE_TYPE d1;
  REAL_VALUE_TYPE d2;
{
  struct saturn_ereal e;
  long exp;
  unsigned long h1, l1;
  unsigned long h2, l2;
  unsigned long long t1, t2;

  exp = d1.esign * d1.exp + d2.esign * d2.exp + 2;
  if (exp < 0)
    {
      e.esign = -1;
      e.exp = -exp;
    }
  else
    {
      e.esign = 1;
      e.exp = exp;
    }

  e.sign = d1.sign * d2.sign;

  h1 = (unsigned long)(d1.mant / 100000000ULL);
  l1 = (unsigned long)(d1.mant % 100000000ULL);
  h2 = (unsigned long)(d2.mant / 100000000ULL);
  l2 = (unsigned long)(d2.mant % 100000000ULL);

  e.mhi = (unsigned long long)h1 * (unsigned long long)h2;
  e.mlo = (unsigned long long)l1 * (unsigned long long)l2;

  t1 = (unsigned long long)l1 * (unsigned long long)h2;
  e.mhi += t1 / 100000000ULL;
  e.mlo += (t1 % 100000000ULL) * 100000000ULL;
  if (e.mlo > 10000000000000000ULL)
    {
      e.mhi += e.mlo / 10000000000000000ULL;
      e.mlo = e.mlo % 10000000000000000ULL;
    }

  t2 = (unsigned long long)h1 * (unsigned long long)l2;
  e.mhi += t2 / 100000000ULL;
  e.mlo += (t2 % 100000000ULL) * 100000000ULL;
  if (e.mlo > 10000000000000000ULL)
    {
      e.mhi += e.mlo / 10000000000000000ULL;
      e.mlo = e.mlo % 10000000000000000ULL;
    }

  return saturn_real_normalize (e, VOIDmode);
}

REAL_VALUE_TYPE
saturn_real_div (d1, d2)
  REAL_VALUE_TYPE d1;
  REAL_VALUE_TYPE d2;
{
  struct saturn_ereal e;
  int i, t;
  long exp;

  e.sign = d1.sign * d2.sign;

  if (d1.mant == 0)
    {
      saturn_real_error ("real_div", SING);
      e.mhi = 999999999999999ULL;
      e.mlo = 0;
      e.esign = 1;
      e.exp = 49999;
      return saturn_real_normalize (e, VOIDmode);
    }

  exp = d1.esign * d1.exp - d2.esign * d2.exp + 14;
  if (exp < 0)
    {
      e.esign = -1;
      e.exp = -exp;
    }
  else
    {
      e.esign = 1;
      e.exp = exp;
    }

  e.mhi = d1.mant / d2.mant;
  d1.mant -= e.mhi * d2.mant;

  e.mlo = 0;
  for (i = 0; i < 16; i++)
    {
      e.mlo *= 10;
      d1.mant *= 10;
      t = d1.mant / d2.mant;
      e.mlo += t;
      d1.mant -= t * d2.mant;
    }

  return saturn_real_normalize (e, VOIDmode);
}

REAL_VALUE_TYPE
saturn_real_from_ulong (unsigned HOST_WIDE_INT l)
{
  REAL_VALUE_TYPE x;
  int i;
  unsigned char data[15];

  for (i = 0; i < 15; i++)
    data[i] = 0;

  for (i = 0; i < 15; i++)
    {
      data[i] = l % 10;
      l /= 10;
      if (l == 0)
        break;
    }

  x.sign = 1;
  x.esign = 1;
  x.exp = i;

  x.mant = 0;
  for (i = x.exp; i >= 0; i--)
    {
      x.mant *= 10;
      x.mant += data[i];
    }
  for (i = x.exp + 1; i < 15; i++)
    x.mant *= 10;

  return x;
}

static void
saturn_u2_add (alo, ahi, blo, bhi, rlo, rhi)
  unsigned HOST_WIDE_INT alo, ahi, blo, bhi;
  unsigned HOST_WIDE_INT *rlo, *rhi;
{
  unsigned HOST_WIDE_INT lo = alo + blo;
  unsigned HOST_WIDE_INT carry = (lo < alo) ? 1 : 0;
  *rlo = lo;
  *rhi = ahi + bhi + carry;
}

void
saturn_real_to_int (lo, hi, x)
  HOST_WIDE_INT *lo;
  HOST_WIDE_INT *hi;
  REAL_VALUE_TYPE x;
{
  unsigned HOST_WIDE_INT ulo = 0, uhi = 0;
  unsigned char digits[15];
  unsigned long long m = x.mant;
  int i, e;

  if (m == 0 || x.esign < 0)
    {
      *lo = 0;
      *hi = 0;
      return;
    }

  for (i = 14; i >= 0; i--)
    {
      digits[i] = (unsigned char)(m % 10);
      m /= 10;
    }

  e = (int)x.exp;
  if (e > 38)
    e = 38;

  for (i = 0; i <= e; i++)
    {
      unsigned HOST_WIDE_INT x2lo, x2hi, x4lo, x4hi, x8lo, x8hi, x10lo, x10hi;
      unsigned HOST_WIDE_INT d = (i < 15) ? (unsigned HOST_WIDE_INT)digits[i] : 0;
      saturn_u2_add (ulo, uhi, ulo, uhi, &x2lo, &x2hi);
      saturn_u2_add (x2lo, x2hi, x2lo, x2hi, &x4lo, &x4hi);
      saturn_u2_add (x4lo, x4hi, x4lo, x4hi, &x8lo, &x8hi);
      saturn_u2_add (x8lo, x8hi, x2lo, x2hi, &x10lo, &x10hi);
      saturn_u2_add (x10lo, x10hi, d, 0, &ulo, &uhi);
    }

  if (x.sign < 0)
    {
      ulo = ~ulo + 1;
      uhi = ~uhi + (ulo == 0 ? 1 : 0);
    }

  *lo = (HOST_WIDE_INT)ulo;
  *hi = (HOST_WIDE_INT)uhi;
}

HOST_WIDE_INT
saturn_real_fix (x)
  REAL_VALUE_TYPE x;
{
  HOST_WIDE_INT lo, hi;
  saturn_real_to_int (&lo, &hi, x);
  return lo;
}

unsigned HOST_WIDE_INT
saturn_real_unsigned_fix (x)
  REAL_VALUE_TYPE x;
{
  HOST_WIDE_INT lo, hi;
  if (x.sign < 0)
    return 0;
  saturn_real_to_int (&lo, &hi, x);
  return (unsigned HOST_WIDE_INT)lo;
}

REAL_VALUE_TYPE
saturn_real_rndzint (x)
  REAL_VALUE_TYPE x;
{
  unsigned long long scale = 1;
  int drop;

  if (x.mant == 0 || x.esign < 0)
    {
      saturn_real_clear (&x);
      return x;
    }
  if (x.exp >= 14)
    return x;

  drop = 14 - (int)x.exp;
  while (drop-- > 0)
    scale *= 10;
  x.mant = (x.mant / scale) * scale;
  if (x.mant == 0)
    saturn_real_clear (&x);
  return x;
}

void
saturn_real_from_int (x, lo, hi)
  REAL_VALUE_TYPE *x;
  HOST_WIDE_INT lo;
  HOST_WIDE_INT hi;
{
  REAL_VALUE_TYPE one, df, dg;
  int sign;

  saturn_real_clear (&one);
  one.mant = 100000000000000ULL;
  sign = 0;
  if (hi < 0)
    {
      sign = 1;
      hi = ~hi;
      if (lo)
	lo = -lo;
      else
	hi += 1;
    }
  df = saturn_real_ldexp (one, HOST_BITS_PER_WIDE_INT);
  dg = saturn_real_from_ulong ((unsigned HOST_WIDE_INT)hi);
  dg = saturn_real_mul (dg, df);
  df = saturn_real_from_ulong ((unsigned HOST_WIDE_INT)lo);
  dg = saturn_real_add (dg, df);
  if (sign)
    dg = saturn_real_negate (dg);
  saturn_real_copy (&dg, x);
}

void
saturn_real_from_uint (x, lo, hi)
  REAL_VALUE_TYPE *x;
  unsigned HOST_WIDE_INT lo;
  unsigned HOST_WIDE_INT hi;
{
  REAL_VALUE_TYPE one, df, dg;

  saturn_real_clear (&one);
  one.mant = 100000000000000ULL;
  df = saturn_real_ldexp (one, HOST_BITS_PER_WIDE_INT);
  dg = saturn_real_from_ulong (hi);
  dg = saturn_real_mul (dg, df);
  df = saturn_real_from_ulong (lo);
  dg = saturn_real_add (dg, df);
  saturn_real_copy (&dg, x);
}

static REAL_VALUE_TYPE
saturn_real_from_bcd64 (bits)
  unsigned long long bits;
{
  REAL_VALUE_TYPE r;
  int i, e;
  unsigned long long mant = 0;

  saturn_real_clear (&r);
  r.sign = (((bits >> 60) & 0xF) >= 8) ? -1 : 1;

  for (i = 14; i >= 3; i--)
    {
      unsigned int d = (unsigned int)((bits >> (i * 4)) & 0xF);
      if (d > 9)
	d = 9;
      mant = mant * 10 + d;
    }
  mant *= 1000ULL; /* scale 12-digit BCD mantissa to 15-digit internal representation */
  if (mant == 0)
    {
      saturn_real_clear (&r);
      return r;
    }

  e = (int)((bits >> 8) & 0xF) * 100
    + (int)((bits >> 4) & 0xF) * 10
    + (int)(bits & 0xF);
  if (e >= 500)
    {
      r.esign = -1;
      r.exp = (unsigned short)(1000 - e);
    }
  else
    {
      r.esign = 1;
      r.exp = (unsigned short)e;
    }
  r.mant = mant;
  return r;
}

static unsigned long long
saturn_real_to_bcd64 (r)
  REAL_VALUE_TYPE r;
{
  unsigned long long bits = 0;
  unsigned long long m;
  unsigned char digits[12];
  long e;
  int i;

  if (r.mant == 0)
    return 0ULL;

  bits |= ((r.sign < 0) ? 9ULL : 0ULL) << 60;
  m = r.mant / 1000ULL;
  for (i = 11; i >= 0; i--)
    {
      digits[i] = (unsigned char)(m % 10);
      m /= 10;
    }
  for (i = 0; i < 12; i++)
    bits |= ((unsigned long long)digits[i]) << ((14 - i) * 4);

  e = (long)r.exp;
  if (r.esign < 0)
    e = 1000 - e;
  if (e < 0)
    e = 0;
  if (e > 999)
    e = 999;
  bits |= ((unsigned long long)((e / 100) % 10)) << 8;
  bits |= ((unsigned long long)((e / 10) % 10)) << 4;
  bits |= ((unsigned long long)(e % 10));
  return bits;
}

REAL_VALUE_TYPE
saturn_real_from_float (f)
  HOST_WIDE_INT f;
{
  return saturn_real_from_bcd64 ((unsigned long long)(unsigned HOST_WIDE_INT)f);
}

REAL_VALUE_TYPE
saturn_real_from_double (d)
  HOST_WIDE_INT *d;
{
  unsigned long long lo = (unsigned long long)(unsigned long)(d[0] & 0xFFFFFFFFUL);
  unsigned long long hi = (unsigned long long)(unsigned long)(d[1] & 0xFFFFFFFFUL);
  return saturn_real_from_bcd64 (lo | (hi << 32));
}

long
saturn_real_to_float (r)
  REAL_VALUE_TYPE r;
{
  return (long)(saturn_real_to_bcd64 (r) & 0xFFFFFFFFUL);
}

void
saturn_real_to_double (REAL_VALUE_TYPE r, long *d)
{
  unsigned long long bits = saturn_real_to_bcd64 (r);
  d[0] = (long)(bits & 0xFFFFFFFFUL);
  d[1] = (long)((bits >> 32) & 0xFFFFFFFFUL);
}

REAL_VALUE_TYPE
saturn_real_negate (x)
  REAL_VALUE_TYPE x;
{
  x.sign = -x.sign;
  return x;
}

REAL_VALUE_TYPE
saturn_real_truncate (mode, x)
  enum machine_mode mode;
  REAL_VALUE_TYPE x;
{
  struct saturn_ereal e;

  switch (mode)
    {
      case SFmode:
      case DFmode:
	e.sign = x.sign;
	e.mhi = x.mant;
	e.mlo = 0;
	e.esign = x.esign;
	e.exp = x.exp;
	return saturn_real_normalize (e, mode);
      default:
	return x;
    }
}

REAL_VALUE_TYPE
saturn_real_ldexp (x, n)
  REAL_VALUE_TYPE x;
  int n;
{
  REAL_VALUE_TYPE factor, p2;
  int neg = 0;

  if (x.mant == 0 || n == 0)
    return x;

  if (n < 0)
    {
      neg = 1;
      n = -n;
    }

  saturn_real_clear (&factor);
  factor.mant = 100000000000000ULL;
  saturn_real_clear (&p2);
  p2.mant = 200000000000000ULL;

  while (n > 0)
    {
      if (n & 1)
	factor = saturn_real_mul (factor, p2);
      n >>= 1;
      if (n > 0)
	p2 = saturn_real_mul (p2, p2);
    }

  return neg ? saturn_real_div (x, factor) : saturn_real_mul (x, factor);
}

int
saturn_real_cmp (x, y)
  REAL_VALUE_TYPE x;
  REAL_VALUE_TYPE y;
{
  int i;
  int msign;

  if (x.sign != y.sign)
    {
      if (x.mant != 0 || y.mant != 0)
        return x.sign;

      return 0;
    }

  /* Same sign. */
  if (x.sign > 0)
    msign = 1;
  else
    msign = -1;

  /* Compare the exponents. */
  if (x.esign > y.esign)
    return msign;
  else if (x.esign < y.esign)
    return -msign;
  else if (x.exp > y.exp)
    return msign;
  else if (x.exp < y.exp)
    return -msign;

  /* Compare the mantissa. */
  if (x.mant > y.mant)
    return msign;
  else if (x.mant < y.mant)
    return -msign;

  return 0;
}

#define INVALID_EXP	(-7)
#define chrtoi(c)	((int)((c) & 0x7f) - (int)'0')

REAL_VALUE_TYPE
saturn_real_atof (ss, mode)
  char *ss;
  enum machine_mode mode;
{
  REAL_VALUE_TYPE	 r;
  struct saturn_ereal	 er;
  long			 exp_exp = 0;
  long			 neg_exp;
  long			 e;
  int			 imp_exp = INVALID_EXP;
  int			 sign = 1;
  int			 exp_sign = 1;
  int			 lz_exp = 0;
  int			 ptr;
  int			 mptr = 0;
  int			 exparse = 0;
  int			 nonzero = 0;
  int			 i;
  char			*s;
  unsigned char		 mantissa[31];

  for (i = 0; i < 31; i++)
    mantissa[i] = 0;

  s = ss;
  while (*s == ' ')		/* skip leading spaces */
    ++s;

  ptr = -1;
  while (s[++ptr])
    {
      switch (s[ptr])
	{
	  case 'E':
	  case 'e':
	    if (exparse)
	      goto error;
	    exparse = 1;
	    if (imp_exp == INVALID_EXP)
	      imp_exp = ptr - 1;
	    break;

	  case '1':
	  case '2':
	  case '3':
	  case '4':
	  case '5':
	  case '6':
	  case '7':
	  case '8':
	  case '9':
	    nonzero = 1;
	  case '0':
	    if (exparse)
	      exp_exp = exp_exp * 10 + chrtoi (s[ptr]);
	    else if (s[ptr] != '0' || nonzero)
	      {
		if (mptr < 31)
		  mantissa[mptr++] = chrtoi (s[ptr]);
		else if (imp_exp == INVALID_EXP)
		  imp_exp = ptr - 1;
	      }
	    else
	      --lz_exp;
	    break;

	  case '-':
	    if (exparse)
	      exp_sign = -1;
	    else
	      {
		sign *= -1;
		++s;
		--ptr;
	      }
	    break;

	  case '+':
	    ++s;
	    --ptr;
	    break;

	  case '.':
	    imp_exp = ptr - 1;
	    break;

	  default:
	  error:
	    saturn_real_error ("real_atof", DOMAIN);
	    saturn_real_clear (&r);
	    return r;
	}
    }

  if (imp_exp == INVALID_EXP)
    imp_exp = ptr - 1;

  er.sign = sign;

  e = imp_exp + exp_sign * exp_exp + lz_exp;
  if (e < 0)
    { 
      er.esign = -1;
      er.exp = -e;
    }
  else
    {
      er.esign = 1;
      er.exp = e;
    }

  er.mhi = 0;
  for (i = 0; i < 15; i++)
    {
      er.mhi *= 10;
      er.mhi += mantissa[i];
    }
  er.mlo = 0;
  for (i = 0; i < 16; i++)
    {
      er.mlo *= 10;
      er.mlo += mantissa[15 + i];
    }

  return saturn_real_normalize (er, mode);
}

extern void print_real PROTO ((REAL_VALUE_TYPE));

void
print_real (r)
  REAL_VALUE_TYPE r;
{
  char *s, buf[100];
  int i;
  unsigned char data[15];

  s = buf;
  if (r.sign < 0)
    *s++ = '-';
  for (i = 0; i < 15; i++)
    {
      data[14 - i] = r.mant % 10;
      r.mant /= 10;
    }
  *s++ = data[0] + '0';
  *s++ = '.';
  for (i = 1; i < 15; i++)
    *s++ = data[i] + '0';
  *s++ = 'E';
  if (r.esign < 0)
    *s++ = '-';
  for (i = 0; i < 5; i++)
    {
      data[i] = r.exp % 10;
      r.exp /= 10;
    }
  for (i = 4; i >= 0; i--)
    *s++ = data[i] + '0';
  *s = '\0';
  fprintf (stderr, "%s\n", buf);
}

void
saturn_real_to_decimal (r, s)
  REAL_VALUE_TYPE r;
  char *s;
{
  int i;
  unsigned char data[15];

  if (r.sign < 0)
    *s++ = '-';
  for (i = 0; i < 15; i++)
    {
      data[14 - i] = r.mant % 10;
      r.mant /= 10;
    }
  *s++ = data[0] + '0';
  *s++ = '.';
  for (i = 1; i < 15; i++)
    *s++ = data[i] + '0';
  s--;
  while (*s == '0')
    s--;
  if (*s != '.')
    s++;
  if (r.exp > 0)
    {
      *s++ = 'E';
      if (r.esign < 0)
        *s++ = '-';
      for (i = 0; i < 5; i++)
        {
          data[i] = r.exp % 10;
          r.exp /= 10;
          if (r.exp == 0)
            break;
        }
      for ( ; i >= 0; i--)
        *s++ = data[i] + '0';
    }
  *s = '\0';
}

void
saturn_real_arith (value, icode, d1, d2)
  REAL_VALUE_TYPE *value;
  int icode;
  REAL_VALUE_TYPE *d1;
  REAL_VALUE_TYPE *d2;
{
  int code = (enum tree_code) icode;
  switch (code)
    {
      case PLUS_EXPR:	/* d1 + d2 */
	*value = saturn_real_add (*d1, *d2);
	break;
      case MINUS_EXPR:	/* d1 - d2 */
	*value = saturn_real_sub (*d1, *d2);
	break;
      case MULT_EXPR:	/* d1 * d2 */
	*value = saturn_real_mul (*d1, *d2);
	break;
      case RDIV_EXPR:	/* d1 / d2 */
	*value = saturn_real_div (*d1, *d2);
	break;
      case MIN_EXPR:	/* min (d1, d2) */
	if (saturn_real_cmp (*d1, *d2) < 0)
	  saturn_real_copy (d1, value);
	else
	  saturn_real_copy (d2, value);
	break;
      case MAX_EXPR:	/* max (d1, d2) */
	if (saturn_real_cmp (*d1, *d2) > 0)
	  saturn_real_copy (d1, value);
	else
	  saturn_real_copy (d2, value);
	break;
      default:
	saturn_real_clear (value);
	break;
    }
}

int
saturn_significand_size (mode)
  enum machine_mode mode;
{
  switch (mode)
    {
      case SFmode:
      case DFmode:
	return 39;

      case TFmode:
	return 49;

      default:
        abort ();
    }
}


void saturn_output_ascii(file, string, len)
     FILE *file;
     char *string;
     int   len;
{
    size_t n = len;
    char  *p = string;

    fputs("\ttextr \"", file);

    while(n--) {
	unsigned char uc = (unsigned char)*p;
	if(isprint(uc) && uc!='\\' && uc!='"')
	    fputc(uc, file);
	else
	    fprintf(file, "\\%03o", (unsigned int)uc);
	++p;
    }

    fputs("\"\n", file);
}
