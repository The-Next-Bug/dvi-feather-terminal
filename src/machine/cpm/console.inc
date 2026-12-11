;	CONSOLE.INC: console output shared by our CP/M tools (INCLUDE is
;	relative to the working directory: build.sh assembles from here).
;	Before the INCLUDE the program defines
;	  CONFN		the BDOS function PUTC goes through: 6, direct console
;			I/O, for a program that reads its keys with 6 too (CP/M
;			2.2's console output, 2, takes a key typed meanwhile into
;			a buffer of its own, which 6 never sees, so a key that
;			came while a line was going out was lost); or 2, with the
;			BDOS's ^S pause and ^C, for one that leaves keys to it.
;	  CONDEC	(any value) to get PUTDEC, A in decimal.
;	HWINFO has its own PUTC and CRLF (-- More -- after a page full).

;	A to the console; keeps AF, BC, DE, HL.
PUTC:	PUSH	AF
	PUSH	BC
	PUSH	DE
	PUSH	HL
	LD	E,A
	LD	C,CONFN
	CALL	BDOS
	POP	HL
	POP	DE
	POP	BC
	POP	AF
	RET

;	Text HL (to its 0) to the console; HL ends on the 0. Keeps BC, DE.
PUTS:	LD	A,(HL)
	OR	A
	RET	Z
	CALL	PUTC
	INC	HL
	JR	PUTS

CRLF:	LD	A,0DH
	CALL	PUTC
	LD	A,0AH
	JP	PUTC

	IFDEF	CONDEC
;	A in decimal (0-255, no leading zeros); keeps BC, DE, HL.
PUTDEC:	PUSH	BC
	PUSH	HL
	LD	L,0		;L: a digit printed
	LD	B,100
	CALL	PUTD1
	LD	B,10
	CALL	PUTD1
	ADD	A,'0'
	CALL	PUTC
	POP	HL
	POP	BC
	RET
PUTD1:	LD	H,'0'
PUTD2:	SUB	B
	JR	C,PUTD3
	INC	H
	JR	PUTD2
PUTD3:	ADD	A,B
	LD	C,A
	LD	A,H
	CP	'0'
	JR	NZ,PUTD4
	INC	L
	DEC	L
	JR	Z,PUTD5		;a leading zero
PUTD4:	CALL	PUTC
	LD	L,1
PUTD5:	LD	A,C
	RET
	ENDIF
