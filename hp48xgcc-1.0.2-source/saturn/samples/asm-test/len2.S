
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

	rtn

