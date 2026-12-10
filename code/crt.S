	.text
	.globl _start
	.type _start,%function
_start:
	mov x0, sp
	adrp x1, __fp_structors
	add  x1, x1, :lo12:__fp_structors
	b    __fp_start_c
	.section .note.GNU-stack,"",%progbits
