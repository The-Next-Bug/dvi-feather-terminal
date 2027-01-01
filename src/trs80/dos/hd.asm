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
; The ports
WPROT	EQU	0C0H
DATA2	EQU	0C2H
CMD2	EQU	0C4H
DATA	EQU	0C8H
ERRREG	EQU	0C9H
SECREG	EQU	0CBH
CYLLO	EQU	0CCH
CYLHI	EQU	0CDH
SDH	EQU	0CEH
STATUS	EQU	0CFH
;
INFO	EQU	0CH		; FreHD: the disks, 19 bytes each
HEADER	EQU	0EH		; FreHD: an image's header
INFOLEN	EQU	19
MAXCYL	EQU	203
MAXCY3	EQU	202		; LDOS's FORMAT locks out all of a disk of 203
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
	JR	MOVE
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
	JR	MOVE
HIGH53	LD	A,MAXCY3
	LD	(LIMIT1+1),A
	LD	(MANY+1),A
	LD	HL,(HIGH3)
	LD	(NEWEND),HL
	LD	DE,LENGTH
	OR	A
	SBC	HL,DE
	LD	(HIGH3),HL
;
;	Its addresses moved with it
;
MOVE	LD	HL,(NEWEND)
	LD	DE,DRVEND-1
	OR	A
	SBC	HL,DE
	LD	B,H
	LD	C,L
	LD	IX,RELTAB
RELOC	LD	L,(IX+0)
	LD	H,(IX+1)
	LD	A,H
	OR	L
	JR	Z,MOVED
	LD	E,(HL)
	INC	HL
	LD	D,(HL)
	EX	DE,HL
	ADD	HL,BC
	EX	DE,HL
	LD	(HL),D
	DEC	HL
	LD	(HL),E
	INC	IX
	INC	IX
	JR	RELOC
MOVED	LD	DE,(NEWEND)
	LD	HL,DRVEND-1
	LD	BC,LENGTH
	LDDR
	EX	DE,HL
	INC	HL
	RET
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
NEWEND	DW	0
RELTAB	DW	RX1,RX2,RX3,RX4,RX5,RX6,RX7,RX8,RX9,RX10,RX11,RX12,RX13,RX14,0
;
;	The driver. B: what to do, D: cylinder, E: sector on it, HL: buffer,
;	IY: the drive's table, C: the drive
;
ENTRY	JR	BEGIN
	DW	DRVEND-1	; A module's header
RX1	EQU	$-2
MODNAM	DB	5,'FREHD'
NAMEND	EQU	$
	DW	0,0
RESTOR	DB	0		; The last seek or reset: 4, a restore
;
BEGIN	PUSH	HL
	PUSH	DE
	PUSH	BC
	CALL	DRIVER
RX2	EQU	$-2
	POP	BC
	POP	DE
	POP	HL
	RET
;
DRIVER	LD	A,B
	CP	7
	JP	Z,RESEL
RX11	EQU	$-2
	JR	C,SEEKS
	CP	12
	JR	Z,FORMAT
	CP	9
	JR	Z,ACCESS
	CP	10
	JR	Z,ACCESS
	CP	13
	JR	Z,ACCESS
	CP	14
	JR	Z,ACCESS
	LD	A,32		; "Illegal drive number": not for hard disks
	OR	A
	RET
FORMAT	CALL	SELECT		; Its size, also of a blank one
RX8	EQU	$-2
	LD	(IY+9),0FFH	; No directory on it now
GOOD	XOR	A
	RET
;
;	A blank image is as a floppy disk that is not formatted: the DOS, which
;	asks for the drive before it uses it, is told that there is none. But
;	FORMAT, which restores it first, that it is there
;
RESEL	LD	HL,RESTOR
RX12	EQU	$-2
	LD	A,(HL)
	LD	(HL),B		; Not any more
	PUSH	AF
	CALL	SELECT
RX13	EQU	$-2
	POP	HL
	RET	Z
	CP	9
	JR	NZ,ABSENT
	LD	A,H
	SUB	4
	RET	Z
ABSENT	LD	A,8		; "Device not available"
	OR	A
	RET
SEEKS	LD	A,B
	LD	(RESTOR),A
RX14	EQU	$-2
	JR	GOOD
;
;	Sector E of cylinder D: where the controller has it
;
ACCESS	LD	A,D		; Not (IY+6): LDOS's is one less on LS-DOS's disk
	CP	MAXCYL
	LD	A,5		; "Data record not found"
	JR	NC,FAILED
	LD	A,(IY+4)
	AND	3
	RLCA
	RLCA
	RLCA
	LD	C,A
	LD	A,E
	RLCA
	RLCA
	RLCA
	AND	7
	OR	C
	OUT	(SDH),A
	LD	A,E
	AND	1FH
	OUT	(SECREG),A
	LD	A,D
	OUT	(CYLLO),A
	XOR	A
	OUT	(CYLHI),A
	BIT	2,B
	JR	NZ,WRITE
	BIT	0,B
	JR	Z,VERIFY
	LD	A,20H
	CALL	DO
RX3	EQU	$-2
	RET	NZ
	LD	BC,DATA
	INIR
	JR	ISDIR
VERIFY	LD	A,40H
	CALL	DO
RX4	EQU	$-2
	RET	NZ
ISDIR	LD	A,D		; The directory's sectors are told so; never on
	OR	A		; cylinder 0, which a blank disk's table has
	RET	Z
	SUB	(IY+9)
	JR	NZ,GOOD
	LD	A,6
	OR	A
	RET
;
WRITE	BIT	7,(IY+3)	; SYSTEM (WP)
	JR	NZ,PROTEC
	LD	A,30H
	CALL	DO
RX5	EQU	$-2
	JR	NZ,FAILW
	LD	BC,DATA
	OTIR
	CALL	WAIT
RX6	EQU	$-2
	RET	Z
	LD	C,A
	IN	A,(WPROT)	; Why not?
	AND	2
	LD	A,C
	JR	Z,FAILW
PROTEC	LD	A,15
	OR	A
	RET
FAILED	BIT	2,B
	JR	NZ,FAILW
	OR	A
	RET
FAILW	ADD	A,8		; The same for a write
	RET
;
;	Command A done: Z, or the DOS's error for it
;
DO	OUT	(STATUS),A
WAIT	IN	A,(STATUS)
	CP	0FFH		; Nothing there
	JR	Z,GONE
	RLCA
	JR	C,WAIT
	AND	2
	RET	Z
	IN	A,(ERRREG)
	AND	10H
	LD	A,4		; "Parity error"
	JR	Z,NOTHIN
	INC	A		; "Data record not found"
NOTHIN	OR	A
	RET
GONE	LD	A,8		; "Device not available"
	OR	A
	RET
;
;	Is its image there, and what is it like? The DOS asks before it uses a
;	drive, so the table is as the image now mounted each time: FORMAT puts
;	an older one back, and LDOS takes the cylinders from the disk,
;	formatted or not. Z: A has bit 6, write protected; else 9 for a
;	blank one
;
SELECT	LD	A,INFO
	OUT	(CMD2),A
	CALL	WAIT
RX7	EQU	$-2
	JR	NZ,AWAY
	LD	A,(IY+4)
	AND	3
	LD	B,A
	INC	B
	JR	SKIP3
SKIP1	LD	C,INFOLEN
SKIP2	IN	A,(DATA2)
	DEC	C
	JR	NZ,SKIP2
SKIP3	DJNZ	SKIP1
	IN	A,(DATA2)
	OR	A
	JR	NZ,IMAGE
AWAY	LD	A,8		; "Device not available"
	OR	A
	RET
IMAGE	IN	A,(DATA2)	; Protected?
	LD	H,A
	IN	A,(DATA2)	; Cylinders, high and low
	LD	B,A
	IN	A,(DATA2)
	INC	B
	DEC	B
	JR	NZ,MANY
LIMIT1	CP	MAXCYL
	JR	C,FEW
MANY	LD	A,MAXCYL
FEW	DEC	A
	LD	(IY+6),A
	IN	A,(DATA2)	; Heads, 1 to 8
	DEC	A
	CP	8
	JR	NC,AWAY
	RRCA
	RRCA
	RRCA
	OR	1FH
	LD	(IY+7),A
	IN	A,(DATA2)	; Sectors a track
	CP	32
	JR	NZ,AWAY
	LD	A,(IY+4)	; Granules on a cylinder, in its header
	AND	3
	RLCA
	RLCA
	RLCA
	OUT	(SDH),A
	LD	A,HEADER
	OUT	(CMD2),A
	CALL	WAIT
RX9	EQU	$-2
	JR	NZ,AWAY
	LD	B,31
GRANS	IN	A,(DATA2)
	DJNZ	GRANS
	DEC	A
	CP	8
	JR	C,GRANS1
	LD	A,7
GRANS1	LD	C,A
	INC	A
	LD	E,A
	LD	A,(IY+7)	; Sectors on a cylinder, 0: 256
	INC	A
DIVIDE	INC	B
	SUB	E
	JR	NZ,DIVIDE
	LD	A,C
	RRCA
	RRCA
	RRCA
	DEC	B
	OR	B
	LD	(IY+8),A
	LD	(IY+9),0FFH	; The directory's cylinder, from its boot sector
	XOR	A
	OUT	(SECREG),A
	OUT	(CYLLO),A
	OUT	(CYLHI),A
	LD	A,20H
	CALL	DO
RX10	EQU	$-2
	JR	NZ,AWAY1
	IN	A,(DATA)
	IN	A,(DATA)
	IN	A,(DATA)
	OR	A
	JR	Z,AWAY1		; Blank
	CP	(IY+6)
	JR	NC,AWAY1
	LD	(IY+9),A
	LD	A,H
	OR	A
	JR	Z,READY
	LD	A,40H
READY	CP	A
	RET
AWAY1	LD	A,9
	OR	A
	RET
DRVEND	EQU	$
LENGTH	EQU	$-ENTRY
LINE	EQU	$
;
	END	START
