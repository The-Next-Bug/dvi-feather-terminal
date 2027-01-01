; The sector the machine's ROM starts when there is no floppy disk in drive 0
; but a system on the hard disk (bd k3o.20.5; trs80_frehd.h). It fetches the
; loader, hdboot.asm, and runs wherever it is put: the ROM has it at 4300h,
; one patched for FreHD at 5000h. For tools/mras.py and boot_gen.py.
;
BOOTP	EQU	0C5H		; Written: what is wanted
READP	EQU	0C4H		; FEh, then that
PAGES	EQU	8		; boot_gen.py makes the loader as long
;
	ORG	4300H
START	DI
	LD	A,10H		; The ports on
	OUT	(0ECH),A
	LD	A,80H		; The loader
	OUT	(BOOTP),A
	IN	A,(READP)
	LD	HL,7000H
	LD	BC,READP
	LD	E,PAGES
NEXT	INIR
	DEC	E
	JR	NZ,NEXT
	JP	7000H
	END	START
