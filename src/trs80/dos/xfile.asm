; What XCOPY and XBACKUP share (bd k3o.39): one file from a disk to the card or
; a stick, or back, its line ends turned round where that is safe.
;
; A file is text only if each of its bytes is a printable character, a tab or a
; form feed, or a line's end, and all of those are of one kind: CR on the
; TRS-80, CR LF or LF on the card. All of it is read for that first. Anything
; else, and what has a program's or a disk's extension, is copied as it is.
;
SBYCRD	EQU	0		; SKIND: where the source is: the card
SBYFCB	EQU	1		; A file open in FCB1
SBYDIR	EQU	2		; A directory's entry, ENT, sector by sector
;
; Copy the source to the file DSPEC tells. Z: done; NZ: it could not be made,
; and that was said. Any other error ends the program, nothing half made left
;
COPY	XOR	A
	LD	(TEXT),A
	CALL	REWIND
	LD	A,(BIN)
	OR	A
	CALL	Z,LOOK
	CALL	CREATE
	RET	NZ
	LD	A,1
	LD	(MAKING),A
	LD	HL,0
	LD	(OCNT),HL
	LD	(TOTAL),HL
COPY1	CALL	SREAD
	LD	BC,(ICNT)
	LD	A,B
	OR	C
	JR	Z,COPYED
	LD	HL,IBUF
	LD	A,(TEXT)
	OR	A
	JR	NZ,COPYT
	LD	DE,OBUF		; As it is
	LD	(OCNT),BC
	LDIR
	CALL	FLUSH
	JR	COPY1
COPYT	DEC	A
	JR	NZ,COPYU
COPYT1	LD	A,(HL)		; To the card: LF after each CR
	CALL	OUTPUT
	CP	CR
	LD	A,LF
	CALL	Z,OUTPUT
	INC	HL
	DEC	BC
	LD	A,B
	OR	C
	JR	NZ,COPYT1
	JR	COPY1
COPYU	LD	A,(HL)		; From it: no CR, and LF is CR
	CP	CR
	JR	Z,COPYU2
	CP	LF
	JR	NZ,COPYU1
	LD	A,CR
COPYU1	CALL	OUTPUT
COPYU2	INC	HL
	DEC	BC
	LD	A,B
	OR	C
	JR	NZ,COPYU
	JR	COPY1
COPYED	LD	A,(TEXT)	; What is left in the buffer
	OR	A
	JR	Z,COPYE1
	LD	HL,(OCNT)
	LD	A,H
	OR	L
	CALL	NZ,FLUSH
COPYE1	CALL	CLOSE
	XOR	A
	LD	(MAKING),A
	LD	A,(SKIND)
	CP	SBYCRD
	LD	A,XCLOSE
	CALL	Z,XDO
	XOR	A
	RET
;
; A into the output. Registers kept
;
OUTPUT	PUSH	AF
	PUSH	BC
	PUSH	DE
	PUSH	HL
	LD	DE,(OCNT)
	LD	HL,OBUF
	ADD	HL,DE
	LD	(HL),A
	INC	DE
	LD	(OCNT),DE
	LD	A,D
	OR	A
	JR	Z,OUTP1
	CALL	FLUSH
	LD	HL,0
	LD	(OCNT),HL
OUTP1	POP	HL
	POP	DE
	POP	BC
	POP	AF
	RET
;
; The OCNT (1 to 256) bytes of OBUF written
;
FLUSH	LD	A,(OCNT)
	LD	(LAST),A
	LD	A,1
	LD	(TOTAL),A
	LD	A,(DSPEC+SDRIVE)
	RLCA
	JR	NC,FLUSHD
	LD	A,XWRITE
	CALL	XDO
	JP	C,CRDERR
	LD	A,(OCNT)
	OUT	(SIZE2),A
	LD	B,A
	LD	C,DATA2
	LD	HL,OBUF
	OTIR
	CALL	XWAIT
	JP	C,CRDERR
	RET
FLUSHD	LD	DE,FCB2
	LD	HL,OBUF
	CALL	DOS
	DB	75
	DW	4439H
	RET	Z
	JP	DSKERR
;
; The output closed, its length right to the byte
;
CLOSE	LD	A,(DSPEC+SDRIVE)
	RLCA
	JR	NC,CLOSED
	LD	A,XCLOSE
	CALL	XDO
	JP	C,CRDERR
	RET
CLOSED	LD	HL,(FCB2+10)	; The sectors written are all there is
	LD	(FCB2+12),HL
	LD	A,(LAST)
	LD	(FCB2+8),A
	LD	DE,FCB2
	CALL	DOS
	DB	60
	DW	4428H
	RET	Z
	JP	DSKERR
;
; Make the file of DSPEC. NZ: it cannot be, and why was said
;
CREATE	XOR	A
	LD	(LAST),A
	LD	A,(DSPEC+SDRIVE)
	RLCA
	JR	NC,CREATD
	RRCA
	LD	C,A
	LD	B,FMNEW
	LD	HL,DSPEC+SPC
	LD	A,XOPEN
	CALL	XPATH
	JR	C,CREATX
	XOR	A
	RET
CREATX	CP	6		; Not for this name, or not at all?
	JR	Z,CREATY
	CP	7
	JP	NZ,CRDERR
CREATY	CALL	NEWLN
	CALL	XERROR
	OR	1
	RET
CREATN	LD	HL,MSPEC
	CALL	NEWLN
	CALL	PUTS
	OR	1
	RET
CREATD	CALL	REMOV2		; An empty one would keep the old one's
	LD	IX,DSPEC	; length, and a shorter one its room
	LD	DE,FCB2
	CALL	DOSSPC
	JR	NZ,CREATN
	LD	HL,OBUF
	LD	DE,FCB2
	LD	B,0
	CALL	DOS
	DB	58
	DW	4420H
	RET	Z
	CP	42		; Of other records before
	RET	Z
	CALL	NEWLN
	CALL	DOSERR
	OR	1
	RET
;
; The file of DSPEC on the disk removed, if there is one and it may be
;
REMOV2	CALL	THERED
	RET	NZ
	LD	A,(FCB2+6)	; And the new one goes where it was
	AND	7
	LD	(DSPEC+SDRIVE),A
	LD	DE,FCB2
	CALL	DOS
	DB	57
	DW	442CH
	RET
;
; Z: DSPEC's file is on the disk; it is open in FCB2 then
;
THERED	LD	IX,DSPEC
	LD	DE,FCB2
	CALL	DOSSPC
	RET	NZ
	LD	HL,OBUF
	LD	DE,FCB2
	LD	B,0
	CALL	DOS
	DB	59
	DW	4424H
	RET	Z
	CP	42
	RET
;
; The spec at IX as the DOS reads it, into the FCB at DE. NZ: it cannot be
;
DOSSPC	LD	(DOSN),DE
	PUSH	IX
	POP	HL
	LD	BC,SNAME
	ADD	HL,BC
	LD	DE,TXT
	LD	B,8
	CALL	PCN1
	LD	A,(HL)
	CP	' '
	JR	Z,DSP1
	LD	A,'/'
	LD	(DE),A
	INC	DE
	LD	B,3
	CALL	PCN1
DSP1	LD	A,(IX+SPASS)
	CP	' '
	JR	Z,DSP2
	LD	A,'.'
	LD	(DE),A
	INC	DE
	PUSH	IX
	POP	HL
	LD	BC,SPASS
	ADD	HL,BC
	LD	B,8
	CALL	PCN1
DSP2	LD	A,(IX+SDRIVE)
	CP	NODRV
	JR	Z,DSP3
	LD	C,A
	LD	A,':'
	LD	(DE),A
	INC	DE
	LD	A,C
	ADD	A,'0'
	LD	(DE),A
	INC	DE
DSP3	LD	A,CR
	LD	(DE),A
	LD	HL,TXT
	LD	DE,(DOSN)
	CALL	DOS
	DB	78
	DW	441CH
	RET
;
; ---- the source
;
; Its next 256 bytes into IBUF, ICNT of them; 0 at the end
;
SREAD	CALL	BREAK
	JR	NZ,BROKEN
	LD	A,(SKIND)
	CP	SBYCRD
	JR	Z,SREADC
	LD	HL,(RLEFT)
	LD	A,H
	OR	L
	JR	Z,SREADN
	DEC	HL
	LD	(RLEFT),HL
	LD	A,(SKIND)
	CP	SBYFCB
	JR	NZ,SREAD1
	LD	DE,FCB1
	LD	HL,IBUF
	CALL	DOS
	DB	67
	DW	4436H
	JR	SREAD2
SREAD1	CALL	SECTOR
SREAD2	JP	NZ,DSKERR
	LD	HL,(RLEFT)
	LD	A,H
	OR	L
	LD	HL,256
	JR	NZ,SREADN
	LD	A,(EOFB)	; The last one's bytes, 0: all
	OR	A
	JR	Z,SREADN
	LD	L,A
	LD	H,0
SREADN	LD	(ICNT),HL
	RET
SREADC	XOR	A		; 256 of them
	OUT	(SIZE2),A
	LD	A,XREAD
	CALL	XDO
	JP	C,CRDERR
	LD	HL,0
	LD	A,(XSTAT)
	AND	8
	JR	Z,SREADN
	IN	A,(SIZE2)
	LD	B,A
	LD	L,A
	OR	A
	JR	NZ,SREADB
	INC	H
SREADB	LD	(ICNT),HL
	LD	C,DATA2
	LD	HL,IBUF
	INIR
	RET
;
BROKEN	CALL	UNDO
	JP	STOP
CRDERR	PUSH	AF
	CALL	UNDO
	POP	AF
	CALL	NEWLN
	CALL	XERROR
	JP	ABORT
DSKERR	PUSH	AF
	CALL	UNDO
	POP	AF
	CALL	NEWLN
	CALL	DOSERR
	JP	ABORT
;
; What was only half made is removed
;
UNDO	LD	A,(MAKING)
	OR	A
	RET	Z
	LD	A,(DSPEC+SDRIVE)
	RLCA
	JR	NC,UNDOD
	LD	A,XCLOSE
	CALL	XDO
	LD	A,(DSPEC+SDRIVE)
	LD	C,A
	LD	B,0
	LD	HL,DSPEC+SPC
	LD	A,XERASE
	JP	XPATH
UNDOD	LD	DE,FCB2
	CALL	DOS
	DB	57
	DW	442CH
	RET
;
; The source from its start again
;
REWIND	LD	HL,(RTOT)
	LD	(RLEFT),HL
	LD	HL,ENT+22
	LD	(XP),HL
	LD	HL,0
	LD	(XLEFT),HL
	LD	A,(SKIND)
	CP	SBYDIR
	RET	Z
	CP	SBYFCB
	JR	Z,REWD
	LD	A,XSEEK
	CALL	XDO
	JP	C,CRDERR
	LD	A,4
	OUT	(SIZE2),A
	LD	B,A
	XOR	A
REWC	OUT	(DATA2),A
	DJNZ	REWC
	CALL	XWAIT
	JP	C,CRDERR
	RET
REWD	LD	DE,FCB1
	CALL	DOS
	DB	68
	DW	443FH
	JP	NZ,DSKERR
	RET
;
; The next sector of ENT's file into IBUF, by its extents. NZ: an error, in A
;
SECTOR	LD	HL,(XLEFT)
	LD	A,H
	OR	L
	JR	NZ,SECT3
SECT0	LD	HL,(XP)		; The next extent
	LD	A,(HL)
	INC	HL
	LD	C,(HL)
	INC	HL
	LD	(XP),HL
	CP	0FFH
	JR	Z,SECTBD
	CP	0FEH		; The rest is in another entry, C
	JR	Z,SECTFX
	LD	(XCYL),A
	LD	A,C
	RLCA
	RLCA
	RLCA
	AND	7
	PUSH	BC
	CALL	GRANS		; Its first sector
	LD	A,L
	LD	(XSEC),A
	POP	BC
	LD	A,C
	AND	31
	INC	A
	CALL	GRANS
SECT3	DEC	HL
	LD	(XLEFT),HL
	LD	DE,(XSEC)	; E: the sector, D: the cylinder
	LD	A,(SDRV)
	LD	C,A
	LD	HL,IBUF
	CALL	DOS
	DB	49
	DW	4777H
	RET	NZ
	LD	HL,XSEC
	INC	(HL)
	LD	A,(SPCYL)	; 0 for 256
	CP	(HL)
	JR	NZ,SECT4
	LD	(HL),0
	INC	HL
	INC	(HL)
SECT4	XOR	A
	RET
SECTBD	LD	A,16H		; No such record
	OR	A
	RET
SECTFX	LD	A,C		; Entry C: a row of 32 and its sector
	AND	31
	ADD	A,2
	LD	E,A
	LD	A,C
	AND	0E0H
	PUSH	AF
	LD	HL,DBUF2
	CALL	DIRSEC
	POP	BC
	RET	NZ
	LD	L,B
	LD	H,0
	LD	DE,DBUF2+22
	ADD	HL,DE
	LD	(XP),HL
	JR	SECT0
; HL: A granules' sectors
GRANS	LD	B,A
	LD	HL,0
	OR	A
	RET	Z
	LD	A,(SPGRAN)
	LD	E,A
	LD	D,0
GRAN1	ADD	HL,DE
	DJNZ	GRAN1
	RET
;
; Sector E of drive SDRV's directory to HL. Z: read; else an error, in A
;
DIRSEC	PUSH	HL
	PUSH	DE
	CALL	DCT
	POP	DE
	LD	D,(IY+9)
	LD	A,(SDRV)
	LD	C,A
	POP	HL
	CALL	DOS
	DB	85
	DW	4B45H
	RET
; IY: drive SDRV's table
DCT	LD	A,(SDRV)
	LD	C,A
	LD	A,(SIX)
	OR	A
	JR	Z,DCT3
	LD	A,81
	RST	40
	RET
DCT3	LD	A,C		; 10 bytes each from 4700H
	ADD	A,A
	LD	E,A
	ADD	A,A
	ADD	A,A
	ADD	A,E
	LD	E,A
	LD	D,0
	LD	IY,4700H
	ADD	IY,DE
	RET
;
; ---- is it text?
;
LOOK	LD	HL,ASIS		; Not with such an extension
LOOK1	LD	A,(HL)
	OR	A
	JR	Z,LOOK3
	LD	DE,SNAM11+8
	LD	BC,3<8+0
LOOK2	LD	A,(DE)
	CP	(HL)
	JR	Z,LOOK2A
	INC	C
LOOK2A	INC	HL
	INC	DE
	DJNZ	LOOK2
	LD	A,C
	OR	A
	RET	Z
	JR	LOOK1
LOOK3	LD	DE,0		; D: kinds of line end seen, E: after a CR
LOOK4	PUSH	DE
	CALL	SREAD
	POP	DE
	LD	BC,(ICNT)
	LD	A,B
	OR	C
	JR	Z,LOOKED
	LD	HL,IBUF
LOOK5	LD	A,(HL)
	BIT	0,E
	JR	Z,LOOK6
	LD	E,0
	CP	LF
	JR	NZ,LOOKCR
	SET	2,D		; CR LF
	JR	LOOK8
LOOKCR	SET	0,D		; CR alone
LOOK6	CP	CR
	JR	NZ,LOOK7
	LD	E,1
	JR	LOOK8
LOOK7	CP	LF
	JR	NZ,LOOK7A
	SET	1,D		; LF alone
	JR	LOOK8
LOOK7A	CP	TAB
	JR	Z,LOOK8
	CP	FF
	JR	Z,LOOK8
	CP	' '
	JP	C,REWIND	; No text
	CP	7FH
	JP	NC,REWIND
LOOK8	INC	HL
	DEC	BC
	LD	A,B
	OR	C
	JR	NZ,LOOK5
	JR	LOOK4
LOOKED	LD	A,E
	OR	D		; A CR at its end: bit 0
	LD	D,A
	LD	A,(SKIND)
	CP	SBYCRD
	LD	A,D
	JR	Z,LOOKC
	CP	1
	JR	NZ,LOOKX
	LD	(TEXT),A	; 1: to the card
	JR	LOOKX
LOOKC	CP	4
	JR	Z,LOOKC1
	CP	2
	JR	NZ,LOOKX
LOOKC1	LD	A,2		; 2: from it
	LD	(TEXT),A
LOOKX	JP	REWIND
;
; What was done to it, and the line's end
;
SAYHOW	LD	A,(TEXT)
	OR	A
	JP	Z,NEWLN
	LD	HL,MTEXT
	JP	PUTS
;
MTEXT	DB	'  (text)',CR
ASIS	DB	'CMDDCTDVRFLTSYSCIMIIIOV1OV2OV3OV4LIBRELOBJCOMEXEBINROM'
	DB	'DMKDSKHDVIMGZIPARCLBRLZHGIFJPGPNG',0
BIN	DB	0
MAKING	DB	0
