
	; THIS FILE HAS TO BE THE FIRST FILE THAT IS LINKED:
	; clld crt0.o <your object-files> 

	; currently, not much is implemented here,
	; this may change in the future

restore_regs	equ	$067d2

		xref	_main         ; main() starts there

	; the execution starts here, we are called by the dynamic
        ; linker program via "jmp" after it has relocated us and
	; resolved the references to shared libraries.
	; So we need to perform a "clean RPL-return" afterwards.

here

		jsr	restore_regs		; recall original register contents
		jsr	_main					; call the main() function,
      								; make sure main() returns with RTN

		jsr	restore_regs		; recall original register contents
		move.a	(d0),a
		add.a	#5,d0
		jmp	(a)

