
;; less simple test program

	xref 	__divti3

	xdef	main

main
	move.a	(d1),c
	move.a	c,d1
	add.a	#5,d1
	move.a 	(d1),c

	lsl.w #4,c
	lsl.w #4,c
	lsl.w #4,c
	lsl.w #4,c
	lsl.w #4,c
	lsl.w #4,c
	lsr.w #4,c
	lsr.w #4,c
	lsr.w #4,c
	lsr.w #4,c
	lsr.w #4,c
	lsr.w #4,c
	lsr.w #4,c
	lsr.w #4,c
	lsr.w #4,c
	lsr.w #4,c
	lsr.w #4,c

	move.1	#0,p
	move.16 #5,a
	sub.w	a,c

	move.w	c,b
	move.16 #2,a
	move.w	a,r0
	jsr	__divti3

	rtn

