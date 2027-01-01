; HD/DCT: the hard disks for LDOS 5.3 on a Model III and LS-DOS 6.3, through
; FreHD's ports (bd k3o.20.3; src/trs80/trs80_hard.h, trs80_frehd.h).
;
;	HD/DCT [command]	from the DOS's prompt, or as its AUTO command:
;		with a hard disk image mounted, hard disks 0 to 3 become
;		drives 4 to 7, those not in use; then the command is done.
;		Without an image it loads nothing and takes no memory.
;	SYSTEM (DRIVE=n,DRIVER="HD")	one of them as drive n: hard disk
;		0 as drives 0 and 4, 1 as 1 and 5, and so on.
;
; How big a disk is, the driver looks up when the DOS checks the drive, so an
; image can be changed while the system runs. A disk has 32 sectors a track,
; at most 8 heads; the DOS has the first 203 cylinders of more.
;
; What its installation, its relocation and the functions of a driver do
; follows xtrs's xtrshard.z80 (Copyright (c) 1998-2008, Timothy P. Mann,
; MIT-style license: docs/licenses/xtrs.txt); the disks' side is ours.
; For tools/mras.py.
;
CR	EQU	13
;
; LDOS's addresses, LS-DOS's service numbers
DSPLY3	EQU	4467H
CMNDI3	EQU	4299H
EXIT3	EQU	402DH
DCT3	EQU	4700H
HIGH3	EQU	4411H
CFLAG3	EQU	4758H
MODOUT3	EQU	4210H
@DSPLY	EQU	10
@CMNDI	EQU	24
@GTDCT	EQU	81
@GTDCB	EQU	82
@HIGH$	EQU	100
@FLAGS	EQU	101
;
	ORG	6000H
;
START	LD	(DCT),DE
	LD	(CMDLIN),HL
	LD	A,(000AH)	; Which system?
	CP	40H
	JR	NZ,MODEL4
	LD	A,(0125H)
	CP	'I'
	LD	HL,-1
	RET	NZ		; Model I: no
	LD	HL,MODOUT3	; The ports on, as FreHD needs it
	SET	4,(HL)
	LD	A,(HL)
	OUT	(0ECH),A
	LD	A,(CFLAG3)
	JR	WHICH
MODEL4	LD	A,1
	LD	(SIX),A
	LD	A,@FLAGS
	RST	40
	SET	4,(IY+12)
	LD	A,(IY+12)
	OUT	(0ECH),A
	LD	A,(IY+2)
WHICH	AND	8		; From SYSTEM?
	JR	NZ,SYSTEM
;
;	A command
;
	CALL	IMAGES
	JR	Z,CHAIN		; None: nothing to do
	LD	C,4
NEXT	PUSH	BC
	CALL	GETDCT
	LD	A,(IY+0)
	CP	0C3H		; In use already?
	JR	Z,TAKEN
	LD	A,C
	AND	3
	CALL	GIVE
	LD	A,1
	LD	(DONE),A
TAKEN	POP	BC
	INC	C
	LD	A,C
	CP	8
	JR	NZ,NEXT
	LD	A,(DONE)
	OR	A
	LD	HL,HELLO
	CALL	NZ,SHOW
CHAIN	LD	HL,(CMDLIN)	; The command after ours
SPACES	LD	A,(HL)
	INC	HL
	CP	' '
	JR	Z,SPACES
	JR	C,NOCMD
	DEC	HL
	LD	DE,LINE
	LD	BC,80
	LDIR
	LD	HL,LINE
	LD	A,(SIX)
	OR	A
	JP	Z,CMNDI3
	LD	A,@CMNDI
	RST	40
NOCMD	LD	HL,0
	LD	A,(SIX)
	OR	A
	JP	Z,EXIT3
	RET
;
;	From SYSTEM (DRIVE=,DRIVER=): the drive's table is at DCT
;
SYSTEM	LD	HL,(DCT)
	LD	A,H
	OR	L
	LD	HL,NODRV
	JR	Z,FAIL
	CALL	THERE
	LD	HL,NOHD
	JR	NZ,FAIL
	LD	C,0		; Which drive is it?
	CALL	GETDCT
	PUSH	IY
	POP	DE
	LD	HL,(DCT)
	PUSH	HL
	POP	IY
	OR	A
	SBC	HL,DE
	LD	A,L
	LD	C,-1
TENS	INC	C
	SUB	10
	JR	NC,TENS
	LD	A,C
	AND	3
	CALL	GIVE
	LD	HL,0
	RET
FAIL	CALL	SHOW
	LD	HL,-1
	RET
;
;	Hard disk A as the drive whose table IY has
;
GIVE	LD	(UNIT),A
	PUSH	IY
	CALL	LOADED		; HL: the driver, put in memory if it is not
	POP	IY
	LD	(IY+0),0C3H
	LD	(IY+1),L
	LD	(IY+2),H
	LD	(IY+3),0CH	; Hard, fixed
	LD	A,(UNIT)
	OR	10H		; No index pulses
	LD	(IY+4),A
	LD	(IY+5),0
	LD	(IY+6),MAXCYL-1	; Until there is an image
	LD	(IY+7),7FH
	LD	(IY+8),0EFH
	LD	(IY+9),0FFH
	LD	B,7		; Look at its disk
	JP	(HL)
;
;	The driver's address in HL: a drive's that has it, or after loading it
;
LOADED	LD	C,0
LOOK	PUSH	BC
	CALL	GETDCT
	POP	BC
	LD	A,(IY+0)
	CP	0C3H
	JR	NZ,NOTIT
	LD	L,(IY+1)
	LD	H,(IY+2)
	PUSH	HL
	INC	HL
	INC	HL
	INC	HL
	INC	HL
	LD	DE,MODNAM
	LD	B,NAMEND-MODNAM
SAME	LD	A,(DE)
	CP	(HL)
	INC	DE
	INC	HL
	JR	NZ,OTHER
	DJNZ	SAME
	POP	HL
	RET
OTHER	POP	HL
NOTIT	INC	C
	LD	A,C
	CP	8
	JR	NZ,LOOK
;
	LD	A,(SIX)
	OR	A
	JR	Z,HIGH53
;
;	LS-DOS: where its low memory drivers go, if it fits
;
	LD	DE,494BH	; *KI
	LD	A,@GTDCB
	RST	40
	JR	NZ,HIGH63
	DEC	HL
	LD	D,(HL)
	DEC	HL
	LD	E,(HL)
	PUSH	HL
	LD	HL,LENGTH
	ADD	HL,DE
	LD	D,H
	LD	E,L
	LD	BC,1301H
	OR	A
	SBC	HL,BC
	POP	HL
	JR	NC,HIGH63
	LD	(HL),E
	INC	HL
	LD	(HL),D
	DEC	DE
	LD	(NEWEND),DE
	JP	MOVE
HIGH63	LD	HL,0		; Else below HIGH$
	LD	B,L
	LD	A,@HIGH$
	RST	40
	LD	(NEWEND),HL
	LD	DE,LENGTH
	OR	A
	SBC	HL,DE
	LD	B,0
	LD	A,@HIGH$
	RST	40
	JP	MOVE
HIGH53	LD	A,MAXCY3
	LD	(LIMIT1+1),A
	LD	(MANY+1),A
	LD	HL,(HIGH3)
	LD	(NEWEND),HL
	LD	DE,LENGTH
	OR	A
	SBC	HL,DE
	LD	(HIGH3),HL
	JP	MOVE
;
;	IY: the table of drive C
;
GETDCT	LD	A,(SIX)
	OR	A
	JR	Z,GET53
	PUSH	BC
	LD	A,@GTDCT
	RST	40
	POP	BC
	RET
GET53	LD	A,C
	ADD	A,A
	LD	E,A
	ADD	A,A
	ADD	A,A
	ADD	A,E		; 10 bytes each
	LD	E,A
	LD	D,0
	LD	IY,DCT3
	ADD	IY,DE
	RET
;
;	NZ: an image is mounted
;
IMAGES	CALL	THERE
	JR	NZ,NONE
	LD	BC,4<8+0	; B: disks, C: what is there
IMAGE1	IN	A,(DATA2)
	OR	C
	LD	C,A
	LD	E,INFOLEN-1
IMAGE2	IN	A,(DATA2)
	DEC	E
	JR	NZ,IMAGE2
	DJNZ	IMAGE1
	LD	A,C
	OR	A
	RET
NONE	XOR	A
	RET
;
;	Z: there is a FreHD, which will say what disks it has
;
THERE	LD	A,INFO
	OUT	(CMD2),A
	LD	B,0		; Nothing there: FFh, busy for ever
THERE1	IN	A,(STATUS)
	RLCA
	JR	NC,THERE2
	DJNZ	THERE1
	OR	1
	RET
THERE2	AND	2		; An error?
	RET
;
SHOW	LD	A,(SIX)
	OR	A
	JP	Z,DSPLY3
	LD	A,@DSPLY
	RST	40
	RET
;
HELLO	DB	'Hard disks: drives 4 to 7',CR
NODRV	DB	'DRIVE= must be specified',CR
NOHD	DB	'No hard disk controller',CR
SIX	DB	0		; LS-DOS
DONE	DB	0
UNIT	DB	0
DCT	DW	0
CMDLIN	DW	0
*GET HDDRV
LINE	EQU	$
;
	END	START
