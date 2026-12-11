;	AY.INC: shared by AYTEST, AYPLAY and AYTRACK (INCLUDE is relative to
;	the working directory: build.sh assembles from here): the AY-3-8910
;	on RC2014's ports D8H/D0H and the millisecond tick on ports 68/69
;	(src/machine/machine.h, the guide's reference/ports.md).
;	AYTEST looks for the chip on more than one port map: it defines AYPORTS
;	before the INCLUDE and brings its own PROBE, AYW and AYR.

TICKL	EQU	68		;the millisecond tick: low (latches the high)
TICKH	EQU	69

	IFNDEF	AYPORTS
AYSEL	EQU	0D8H		;the chip's ports
AYDAT	EQU	0D0H

;	Z if it is there: register 1 keeps 4 bits, register 2 all 8.
PROBE:	LD	A,1
	LD	E,0FFH
	CALL	AYW
	LD	A,1
	CALL	AYR
	CP	0FH
	RET	NZ
	LD	A,2
	LD	E,5AH
	CALL	AYW
	LD	A,2
	CALL	AYR
	CP	5AH
	RET

;	Register A = E. Keeps AF, BC, DE, HL.
AYW:	OUT	(AYSEL),A
	PUSH	AF
	LD	A,E
	OUT	(AYDAT),A
	POP	AF
	RET

;	A = register A. Keeps BC, DE, HL.
AYR:	OUT	(AYSEL),A
	IN	A,(AYDAT)
	RET
	ENDIF

;	Everything off: periods and volumes 0 (registers 0 to 13, the last
;	the envelope's shape), the mixer (7) all off. Changes A, B, E.
QUIET:	LD	B,0
Q1:	LD	A,B
	LD	E,0
	CALL	AYW
	INC	B
	LD	A,B
	CP	14
	JR	C,Q1
	LD	A,7
	LD	E,3FH
	JP	AYW

;	HL = the millisecond tick.
TICK:	IN	A,(TICKL)
	LD	L,A
	IN	A,(TICKH)
	LD	H,A
	RET

;	Z if the tick moves within 4 x 65536 reads.
TICKOK:	CALL	TICK
	LD	(TKT0),HL
	LD	B,4
TK0:	LD	DE,0
TK1:	PUSH	DE
	CALL	TICK
	LD	DE,(TKT0)
	OR	A
	SBC	HL,DE
	POP	DE
	JR	NZ,TK2		;it moved
	DEC	DE
	LD	A,D
	OR	E
	JR	NZ,TK1
	DJNZ	TK0
	OR	1		;never moved: NZ
	RET
TK2:	XOR	A
	RET

TKT0:	DW	0		;the tick at TICKOK's start
