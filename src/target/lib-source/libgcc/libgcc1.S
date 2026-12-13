/* Copyright (C) 1994 Alex Ramos, modernized for 64-bit/HP48/HP49G hp48xgcc
This file is part of the HP48 C Library.

The HP48 C Library is free software; you can redistribute it and/or
modify it under the terms of the GNU Library General Public License
as published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version.

The HP48 C Library is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
Library General Public License for more details. */

/*
 * Pure-Saturn integer runtime helpers (no HP48-specific ROM dependencies such
 * as HXSDIV, so the same code works on HP48SX/GX, HP49G, and bare Saturn CPUs).
 *
 * Conventions:
 *  - Standard GCC libcall ABI: arg1 in B, arg2 in R0, return value in C.
 *    Must preserve D1 (frame pointer) and R1 (stack pointer), and exit with
 *    P = 7 and HEX mode active.
 *  - Inline extend helpers: input in C (width 0..P), output in A, preserves C,
 *    exits with P = 7.
 *  - Inline variable shift helpers: value in A, count in C.B, output in A,
 *    preserves C (via hardware RSTK) and all other registers, exits with P = 7.
 */

	xdef ___extendti
	xdef ___extenddi
	xdef ___extendsi
	xdef ___extendsidi2

	xdef ___ashldi2
	xdef ___lshrdi2
	xdef ___ashrdi2
	xdef ___ashlti2
	xdef ___lshrti2
	xdef ___ashrti2

	xdef ___xorhi3
	xdef ___xorsi3
	xdef ___xordi3
	xdef ___xorti3

	xdef ___mulsi3
	xdef ___mulpdi3
	xdef ___muldi3
	xdef ___multi3

	xdef ___udivsi3
	xdef ___umodsi3
	xdef ___divsi3
	xdef ___modsi3
	xdef ___udivdi3
	xdef ___umoddi3
	xdef ___divdi3
	xdef ___moddi3
	xdef ___udivti3
	xdef ___umodti3
	xdef ___divti3
	xdef ___modti3

; ============================================================================
; Sign-extension helpers
; ============================================================================

___extendti
	; Sign-extend C.WP (nibbles 0..P) -> A.W (64-bit), preserve C, exit P=7
	clr.w	a
	move.wp	c,a		; A[0..P] = C[0..P], upper nibbles 0
	add.p	c,c		; Carry = MSB of nibble P
	move.p	a,c		; restore C[P] (does not affect Carry)
	bcc	.pos
	not.w	a		; flip all 16 nibbles
	not.wp	a		; restore nibbles 0..P, leaving P+1..15 = F
.pos
	move.1	#7,p
	rtn

___extendsidi2
	move.1	#3,p
___extenddi
	; Sign-extend C.WP (nibbles 0..P) -> A.WP (32-bit, P=7), preserve C
	clr.w	a
	move.wp	c,a		; A[0..P] = C[0..P]
	add.p	c,c		; Carry = MSB of nibble P
	move.p	a,c		; restore C[P]
	bcc	.pos
	not.wp	a		; flip 0..P
	move.1	#7,p
	not.wp	a		; restore 0..P and set P+1..7 = F
	rtn
.pos
	move.1	#7,p
	rtn

___extendsi
	; Sign-extend C.WP (nibbles 0..P) -> A[0..3] (16-bit), preserve C, exit P=7
	clr.w	a
	move.wp	c,a
	add.p	c,c
	move.p	a,c
	bcc	.pos
	not.wp	a
	move.1	#3,p
	not.wp	a
.pos
	move.1	#7,p
	rtn

; ============================================================================
; Variable-count shift helpers (A = value, C.B = bit count -> A, preserves C)
; ============================================================================

___ashldi2
	; 32-bit left shift A.WP by C.B bits
	beq.b	c,0,.done
	push			; save C.A on hardware RSTK
.loop
	lsl.wp	#1,a
	dec.b	c
	bne.b	c,0,.loop
	pop			; restore C.A
.done
	rtn

___lshrdi2
	; 32-bit logical right shift A.WP by C.B bits
	beq.b	c,0,.done
	push
.loop
	lsr.wp	#1,a
	dec.b	c
	bne.b	c,0,.loop
	pop
.done
	rtn

___ashrdi2
	; 32-bit arithmetic right shift A.WP by C.B bits
	; Uses exact 2s-complement identity: ashr(x,n) = ~lshr(~x,n) for x < 0
	beq.b	c,0,.done
	push
	add.p	a,a		; P=7: Carry = bit 31 of A
	bcc	.pos
	lsr.p	#1,a		; nibble 7 = orig_nib7 & 7
	not.wp	a		; A = ~orig_A with bit 31 forced to 1
	sub.p	#8,a		; clear bit 31 -> A = ~orig_A
.nloop
	lsr.wp	#1,a
	dec.b	c
	bne.b	c,0,.nloop
	not.wp	a		; invert back -> sign-extended result
	pop
	rtn
.pos
	lsr.p	#1,a		; restore A.WP exactly
.ploop
	lsr.wp	#1,a
	dec.b	c
	bne.b	c,0,.ploop
	pop
.done
	rtn

___ashlti2
	; 64-bit left shift A.W by C.B bits
	beq.b	c,0,.done
	push
.loop
	lsl.w	#1,a
	dec.b	c
	bne.b	c,0,.loop
	pop
.done
	rtn

___lshrti2
	; 64-bit logical right shift A.W by C.B bits
	beq.b	c,0,.done
	push
.loop
	lsr.w	#1,a
	dec.b	c
	bne.b	c,0,.loop
	pop
.done
	rtn

___ashrti2
	; 64-bit arithmetic right shift A.W by C.B bits
	beq.b	c,0,.done
	push
	move.1	#15,p
	add.p	a,a		; Carry = bit 63 of A
	bcc	.pos
	lsr.p	#1,a
	not.w	a
	sub.p	#8,a
.nloop
	lsr.w	#1,a
	dec.b	c
	bne.b	c,0,.nloop
	not.w	a
	move.1	#7,p
	pop
	rtn
.pos
	lsr.p	#1,a
.ploop
	lsr.w	#1,a
	dec.b	c
	bne.b	c,0,.ploop
	move.1	#7,p
	pop
.done
	rtn

; ============================================================================
; Bitwise XOR helpers: C = B ^ R0 = (B | R0) & ~(B & R0)
; ============================================================================

___xorhi3
	move.w	r0,a
	move.b	a,c
	and.b	b,a
	not.b	a
	or.b	b,c
	and.b	a,c
	rtn

___xorsi3
	move.w	r0,a
	move.a	a,c
	and.a	b,a
	not.a	a
	or.a	b,c
	and.a	a,c
	rtn

___xordi3
	move.w	r0,a
	move.wp	a,c
	and.wp	b,a
	not.wp	a
	or.wp	b,c
	and.wp	a,c
	rtn

___xorti3
	move.w	r0,a
	move.w	a,c
	and.w	b,a
	not.w	a
	or.w	b,c
	and.w	a,c
	rtn

; ============================================================================
; Multiplication helpers: C = B * R0
; ============================================================================

___mulsi3
	; 16-bit (SI, P=3) C = B * R0
	move.1	#3,p
	move.wp	r0,a
	clr.wp	c
.t0
	clr.1	#2,hst
	lsr.wp	#1,a
	beq	#2,hst,.t1
	add.wp	b,c
.t1
	add.wp	b,b
	bne.wp	a,0,.t0
	move.1	#7,p
	rtncc

___mulpdi3
	; 20-bit (PDI, .a) C = B * R0
	move.a	r0,a
	clr.a	c
.t0
	clr.1	#2,hst
	lsr.a	#1,a
	beq	#2,hst,.t1
	add.a	b,c
.t1
	add.a	b,b
	bne.a	a,0,.t0
	rtncc

___muldi3
	; 32-bit (DI, P=7 .wp) C = B * R0
	move.wp	r0,a
	clr.wp	c
.t0
	clr.1	#2,hst
	lsr.wp	#1,a
	beq	#2,hst,.t1
	add.wp	b,c
.t1
	add.wp	b,b
	bne.wp	a,0,.t0
	rtncc

___multi3
	; 64-bit (TI, .w) C = B * R0
	move.w	r0,a
	clr.w	c
.t0
	clr.1	#2,hst
	lsr.w	#1,a
	beq	#2,hst,.t1
	add.w	b,c
.t1
	add.w	b,b
	bne.w	a,0,.t0
	rtncc

; ============================================================================
; Pure-Saturn 64-bit division and modulo cores
; ============================================================================

__udivmod64
	; Unsigned 64-bit restoring binary division:
	;   IN:  A.W = dividend, C.W = divisor
	;   OUT: A.W = quotient, B.W = remainder
	;   Clobbers: A, B, C, D, R2, P
	bne.w	c,0,.nonzero
	clr.w	a
	clr.w	b
	rtn
.nonzero
	move.w	c,r2		; save divisor
	move.1	#0,p
	move.2	#$40,c.p	; 64 bits
	move.b	c,d		; D.B = loop counter
	move.w	r2,c		; restore divisor
	clr.w	b		; B.W = remainder = 0
.loop
	add.w	a,a		; shift next dividend bit into Carry, 0 into LSB
	bcc	.bit0
	add.w	b,b		; remainder <<= 1 (cannot overflow: B <= 2^63-1)
	inc.w	b		; remainder |= 1
	bra	.cmp
.bit0
	add.w	b,b		; remainder <<= 1
.cmp
	blt.w	b,c,.next	; if remainder < divisor, quotient bit stays 0
	sub.w	c,b		; remainder -= divisor
	inc.w	a		; set quotient bit 0 (was 0 from add.w a,a)
.next
	dec.b	d
	bne.b	d,0,.loop
	rtn

__sdivmod64
	; Signed 64-bit truncating division/modulo:
	;   IN:  A.W = signed dividend, C.W = signed divisor
	;   OUT: A.W = signed quotient, B.W = signed remainder (sign of dividend)
	;   Clobbers: A, B, C, D, R2, R3, R4, P
	move.w	c,r2		; R2 = divisor
	clr.w	c
	move.w	c,r3		; R3 = quotient sign (bit 0)
	move.w	c,r4		; R4 = dividend sign (bit 0)

	move.1	#15,p
	move.p	a,c		; test bit 63 of dividend A
	add.p	c,c
	bcc	.a_pos
	neg.w	a		; A = |dividend|
	clr.w	c
	inc.b	c
	move.w	c,r3		; R3 = 1
	move.w	c,r4		; R4 = 1
.a_pos
	move.w	r2,c		; C = divisor
	move.p	c,b		; test bit 63 of divisor C
	add.p	b,b
	bcc	.c_pos
	neg.w	c		; C = |divisor|
	move.w	c,r2
	move.w	r3,c
	inc.b	c		; toggle bit 0 of R3
	move.w	c,r3
	move.w	r2,c
.c_pos
	bsr	__udivmod64	; A = |q|, B = |r|
	move.w	r3,c
	clr.1	#2,hst
	lsr.b	#1,c		; HST.SB = bit 0 of R3
	beq	#2,hst,.q_pos
	neg.w	a
.q_pos
	move.w	r4,c
	clr.1	#2,hst
	lsr.b	#1,c		; HST.SB = bit 0 of R4
	beq	#2,hst,.r_pos
	neg.w	b
.r_pos
	rtn

; --- 16-bit (SI) division and modulo ---

___udivsi3
	move.1	#3,p
	clr.w	a
	move.wp	b,a
	clr.w	c
	move.wp	r0,c
	bsr	__udivmod64
	move.w	a,c
	move.1	#7,p
	rtn

___umodsi3
	move.1	#3,p
	clr.w	a
	move.wp	b,a
	clr.w	c
	move.wp	r0,c
	bsr	__udivmod64
	move.w	b,c
	move.1	#7,p
	rtn

___divsi3
	move.1	#3,p
	move.w	b,c
	bsr	___extendti
	move.w	a,r2
	move.1	#3,p
	move.w	r0,c
	bsr	___extendti
	move.w	a,c
	move.w	r2,a
	bsr	__sdivmod64
	move.w	a,c
	move.1	#7,p
	rtn

___modsi3
	move.1	#3,p
	move.w	b,c
	bsr	___extendti
	move.w	a,r2
	move.1	#3,p
	move.w	r0,c
	bsr	___extendti
	move.w	a,c
	move.w	r2,a
	bsr	__sdivmod64
	move.w	b,c
	move.1	#7,p
	rtn

; --- 32-bit (DI) division and modulo ---

___udivdi3
	move.1	#7,p
	clr.w	a
	move.wp	b,a
	clr.w	c
	move.wp	r0,c
	bsr	__udivmod64
	move.w	a,c
	move.1	#7,p
	rtn

___umoddi3
	move.1	#7,p
	clr.w	a
	move.wp	b,a
	clr.w	c
	move.wp	r0,c
	bsr	__udivmod64
	move.w	b,c
	move.1	#7,p
	rtn

___divdi3
	move.1	#7,p
	move.w	b,c
	bsr	___extendti
	move.w	a,r2
	move.w	r0,c
	bsr	___extendti
	move.w	a,c
	move.w	r2,a
	bsr	__sdivmod64
	move.w	a,c
	move.1	#7,p
	rtn

___moddi3
	move.1	#7,p
	move.w	b,c
	bsr	___extendti
	move.w	a,r2
	move.w	r0,c
	bsr	___extendti
	move.w	a,c
	move.w	r2,a
	bsr	__sdivmod64
	move.w	b,c
	move.1	#7,p
	rtn

; --- 64-bit (TI) division and modulo ---

___udivti3
	move.w	b,a
	move.w	r0,c
	bsr	__udivmod64
	move.w	a,c
	move.1	#7,p
	rtn

___umodti3
	move.w	b,a
	move.w	r0,c
	bsr	__udivmod64
	move.w	b,c
	move.1	#7,p
	rtn

___divti3
	move.w	b,a
	move.w	r0,c
	bsr	__sdivmod64
	move.w	a,c
	move.1	#7,p
	rtn

___modti3
	move.w	b,a
	move.w	r0,c
	bsr	__sdivmod64
	move.w	b,c
	move.1	#7,p
	rtn
