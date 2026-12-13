
	; Relocator and Dynamic Linker for gcc-compiled HP49G/HP50g programs
	; Should be stored in { HOME } as "GCCLDD49"
	;
	; Assemble with: class -exe -o GCCLDD49 GCCLDD49.s
	;
	; Based on GCCLDD by Lutz Vieweg (1994, public domain);
	; ported to verified HP49G supported ROM entries from kasm entry49.a.

DOCOL		equ	$02d9d
CK1NOLASTWD	equ	$26297
SEMI		equ	$0312b
CKandDISPATCH1	equ	$26328
DOBINT		equ	$02911
DOCODE		equ	$02dcc
GARBAGE		equ	$05F42

save_regs	equ	$0679b
restore_regs	equ	$067d2
GPErrjmpC	equ	$266db

	textr	"HPHP49-C"

	dcr.5	DOCOL

	dcr.5	CK1NOLASTWD

	dcr.5	DOCOL
	dcr.5	CKandDISPATCH1

	dcr.5	DOBINT
	dcr.5	$000AF

	; the following action is taken only when type == LibraryData

	dcr.5	DOCOL
	dcr.5	GARBAGE

	dcr.5	DOCODE
code_start
	dcr.5	code_end-code_start

	; GLOBAL REGISTERS:
	; r2  used by reloc
	; r3  pointer to the reference-table

	jsr		save_regs

	bsr		drop		; drop the executable object, d1 points to the next stack-level
	sub.a		#5,d1		; adjust d1 to point to the level that was just dropped

	move.a	(d1),c		; adr. of executable lib-data object
	bsr		reloc		; resolve the relocations
				; d0 points now to the start of the reference-table
	move.a	r2,c		; recall the last-relocation-address storage pointer
	move.a	c,d1
	move.a	(d1),c		; recall the last-relocation-address
	move.a	c,(d0)		; and store it as the first entry of the reference-table

	exg.a		d0,c		; store the pointer to the reference-table
	move.a	c,r3		; in r3 for later use.
	exg.a		c,d0		; and continue to use it...
.2
	add.a		#5,d0		; advance pointer to the next reference-table entry
	move.a	(d0),c		; get this entry
	beq.a		c,0,.1		; if it's == 0, no further shared libraries are to be linked

	; look for the next shared-lib on the stack
	exg.a		d0,c		; save the current reference-table pointer
	move.a	c,r0		; in r0, we need it after the relocation...

	bsr		drop		; drop the shared library from the stack,
	sub.a		#5,d1		; and adjust d1 to point to the just dropped stack-level
	move.a	(d1),c		; get the address of the shared-library object
	bsr		reloc		; check it for validity, and relocate it.

	move.a	r2,c		; recall the last-relocation-address storage pointer
	move.a	c,d1
	move.a	r0,c		; recall the current reference-table pointer...
	move.a	c,d0
	move.a	(d1),c		; ..where we have to store the base-address of the
	move.a	c,(d0)		; just relocated shared library

	bra		.2		; ok, proceed with the next shared library (if there is one)

.1
	; all shared libs are now relocated, and their base-address is stored
	; in the reference-table (which is pointed to by r3)
	; we may now parse the code-import table

	add.a		#5,d0		; adjust d0 to point to the first entry of the code-import table

	move.a	r3,c		; get the start-address of the reference-table
	move.a	c,r0		; remember it for later use (see .3 below)
	move.a	c,b		; copy the reference-table pointer to b for easy access
	sub.a		#1,b		; subtract 1 because offsets are 1-based (0 terminates)
	move.a	c,d1		; get the first entry, which is the code-start-address
	move.a	(d1),c
	move.a	c,d		; copy it to register d for easy access
.4
	clr.a		c
	move.b	(d0),c		; get the code-number from the code-import table
	add.a		#2,d0
	beq.b		c,0,.3		; if 0, no more code-imports

	add.a		b,c		; add code-number offset to ref-table
	move.a	c,d1
	move.a	(d1),c		; start-address of the library-binary
	move.a	(d0),a		; offset into the library
	add.a		#5,d0
	add.a		c,a		; effective address inside lib-binary

	move.a	(d0),c		; offset into the code-binary
	add.a		#5,d0
	add.a		d,c		; effective address in code-binary
	move.a	c,d1
	move.a	a,(d1)		; apply the import

	bra		.4

.3
	; all code-imports are now done, proceed with shared-library imports
.6
	move.a	r0,c
	add.a		#5,c
	move.a	c,r0
	move.a	c,d1
	move.a	(d1),c
	beq.a		c,0,.5
	move.a	c,d
	move.a	c,r1
.7
	clr.a		c
	move.b	(d0),c
	add.a		#2,d0
	beq.b		c,0,.6

	add.a		b,c
	move.a	c,d1
	move.a	(d1),c
	move.a	(d0),a
	add.a		#5,d0
	add.a		c,a

	move.a	r1,c
	sub.a		#5,c
	move.a	c,r1
	move.a	c,d1
	move.a	(d1),c
	add.a		d,c

	move.a	c,d1
	move.a	a,(d1)

	bra		.7

.5
	; all imports resolved; jump into relocated program code
	move.a	r3,a
	jmp		(a)

drop
	jsr		restore_regs
	add.a		#5,d1
	inc.a		d
	jmp		save_regs

exit
	jsr		restore_regs
	move.a	#$203,c
	jmp		GPErrjmpC

exit2
	jsr		restore_regs
	move.a	#$00a,c
	jmp		GPErrjmpC

reloc		; IN:  c = address of library-data object
		; OUT: d0 = first address after relocation table
		;      r2 = points to storage of last-relocation-address
	move.a	c,d0
	add.a		#10,d0		; skip type & length of libdata object

	move.a	(d0),a		; magic-word
	move.a	#$47430,c
	beq.a		a,c,.c1
	pop
	bra		exit
.c1
	add.a		#5,d0		; length of rdl-data
	move.a	(d0),a
	exg.a		d0,c
	add.a		c,a		; address where code begins
	exg.a		c,d0
	move.a	a,b

	add.a		#5,d0		; "last relocation adr" storage
	exg.a		d0,c
	move.a	c,d0
	move.a	c,r2
	move.a	(d0),a
	subr.a	b,a		; delta = newadr - lastadr

	bne.a		a,0,.2
.3
	add.a		#5,d0
	move.a	(d0),c
	bne.a		c,0,.3
	bra		.1

.2
	move.a	b,c
	move.a	c,(d0)		; store new last-relocation-address
	move.a	(d0),c		; verify RAM writable (fails in Flash/ROM)
	bne.a		c,b,exit2
	add.a		#5,d0
	move.a	(d0),c
	beq.a		c,0,.1
.4
	add.a		b,c
	move.a	c,d1
	move.a	(d1),c
	add.a		a,c
	move.a	c,(d1)

	add.a		#5,d0
	move.a	(d0),c
	bne.a		c,0,.4

.1
	add.a		#5,d0
	rtn

code_end
	dcr.5	SEMI
	dcr.5	SEMI

	dcr.5	SEMI
