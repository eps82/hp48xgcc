
;; simple test program

	xdef	main
main
	move.a	(d1),c
	move.a	c,d1
	add.a	#5,d1
	move.a 	(d1),c

	rtn
