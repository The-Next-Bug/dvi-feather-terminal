; WORMS [(N=number,L=length,D=ms,F,T)]: worms wander about the screen, after
; BSD worms(6) (bd k3o.39.6). N: 1 to 40 worms (3), L: 2 to 255 long (16), D: the
; milliseconds between steps (40; 0: as fast as it goes), F: a field of dots
; for them to eat, T: they leave a trail. Any key ends it. For both systems:
; see xlib.asm.
;
; Like BSD worms, every worm starts at the bottom left corner and on each step
; turns 45 degrees left, goes on or turns 45 degrees right at random, keeping to
; the screen; a place is cleared when the last worm on it leaves. This is a new
; program following the behavior of BSD worms (Eric S. Raymond and others, BSD
; license), not a translation of its code; src/machine/cpm/worms.asm is the
; CP/M one.
;
MAXW	EQU	40
NONE	EQU	0FFH		; The x of a segment that is nowhere yet
;
	ORG	5200H
START	CALL	SETUP0
	CALL	OPTION
	LD	A,(NWORMS)
	DEC	A
	CP	MAXW
	JP	NC,USAGE
	LD	A,(LENGTH)
	CP	2
	JP	C,USAGE
	LD	BC,24<8+80	; The screen
	LD	A,(SIX)
	OR	A
	JR	NZ,SIZED
	LD	BC,16<8+64
SIZED	LD	A,B
	LD	(ROWS),A
	LD	A,C
	LD	(COLS),A
;
;	A count of the worms on each place, then each worm's segments
;
	LD	HL,FREE
	LD	DE,ROWTAB
ROW1	EX	DE,HL
	LD	(HL),E
	INC	HL
	LD	(HL),D
	INC	HL
	EX	DE,HL
	PUSH	BC
	LD	B,0
	ADD	HL,BC
	POP	BC
	DJNZ	ROW1
	LD	(SEGS),HL
	LD	DE,(LENGTH)	; x and y of each
	LD	D,0
	EX	DE,HL
	ADD	HL,HL
	EX	DE,HL
	LD	A,(NWORMS)
	LD	B,A
	LD	IX,WSEGS
WORM1	LD	(IX+0),L
	LD	(IX+1),H
	INC	IX
	INC	IX
	ADD	HL,DE
	DJNZ	WORM1
	EX	DE,HL		; DE: their end
	LD	HL,FREE
	LD	BC,(SEGS)
	XOR	A
	CALL	FILL
	LD	B,D
	LD	C,E
	LD	A,NONE
	CALL	FILL
	LD	HL,WORIEN	; All up and to the right, the head segment 0
	LD	BC,WSEGS
	XOR	A
	CALL	FILL
	CALL	CALIB
	LD	HL,SCLEAR
	CALL	PUTS
	LD	A,(FIELD)
	OR	A
	CALL	NZ,DOTS
;
MAIN	XOR	A
MAIN1	LD	(WORM),A
	CALL	MOVE
	LD	A,(WORM)
	AND	3
	CALL	Z,ANYKEY
	LD	A,(NWORMS)
	LD	B,A
	LD	A,(WORM)
	INC	A
	CP	B
	JR	C,MAIN1
	LD	DE,(WAITS)
WAIT1	LD	A,D
	OR	E
	JR	Z,MAIN
	LD	A,E
	AND	15
	CALL	Z,ANYKEY
	CALL	UNIT
	DEC	DE
	JR	WAIT1
;
;	A key ends it. Looked for often: LDOS sees one only while it is down.
;	DE kept
;
ANYKEY	PUSH	DE
	CALL	DOS
	DB	8
	DW	002BH
	POP	DE
	OR	A
	RET	Z
	CALL	BREAK		; If it was that: seen
	LD	HL,SEND
	CALL	PUTS
	JP	DONE
;
;	A from HL to before BC
;
FILL	LD	(HL),A
	INC	HL
	PUSH	HL
	OR	A
	SBC	HL,BC
	POP	HL
	JR	NZ,FILL
	RET
;
DOTS	LD	A,(ROWS)
	LD	B,A
DOTS1	DEC	B
	LD	A,(COLS)
	LD	C,A
DOTS2	DEC	C
	LD	A,'.'
	CALL	POKE
	LD	A,C
	OR	A
	JR	NZ,DOTS2
	LD	A,B
	OR	A
	JR	NZ,DOTS1
	RET
;
;	Character A to column C of row B. BC kept
;
POKE	PUSH	BC
	LD	E,A
	LD	A,(SIX)
	OR	A
	JR	Z,POKE3
	LD	H,B		; @VDCTL
	LD	L,C
	LD	C,E
	LD	B,2
	LD	A,15
	RST	40
	POP	BC
	RET
POKE3	LD	L,B		; 3C00H + row * 64 + column
	LD	H,0
	ADD	HL,HL
	ADD	HL,HL
	ADD	HL,HL
	ADD	HL,HL
	ADD	HL,HL
	ADD	HL,HL
	LD	A,C
	ADD	A,L
	LD	L,A
	LD	A,H
	ADD	A,3CH
	LD	H,A
	LD	(HL),E
	POP	BC
	RET
;
;	---- the time ----
;
;	WAITS: the units of D milliseconds, by the units from one second of the
;	DOS's clock to the next. A clock that stands still: some guess
;
CALIB	CALL	SECOND
	LD	(RSEED),A
	LD	A,R
	OR	1
	LD	(RSEED+1),A
	LD	A,(DELMS)
	OR	A
	RET	Z
	LD	BC,8000H
CALIB1	PUSH	BC
	CALL	SECOND
	POP	BC
	LD	HL,RSEED
	CP	(HL)
	JR	NZ,CALIB2
	DEC	BC
	LD	A,B
	OR	C
	JR	NZ,CALIB1
	LD	HL,1200
	JR	CALIB4
CALIB2	LD	(LAST),A
	LD	HL,0
CALIB3	CALL	UNIT
	CALL	UNIT
	CALL	UNIT
	CALL	UNIT
	LD	DE,4
	ADD	HL,DE
	JR	C,CALIB5
	PUSH	HL
	CALL	SECOND
	POP	HL
	LD	DE,LAST
	EX	DE,HL
	CP	(HL)
	EX	DE,HL
	JR	Z,CALIB3
	JR	CALIB4
CALIB5	LD	HL,0FFFFH
CALIB4	EX	DE,HL		; A, H, L: that * D, and by 1024
	LD	A,(DELMS)
	LD	B,8
	LD	C,A
	XOR	A
	LD	HL,0
TIMES1	ADD	HL,HL
	ADC	A,A
	RL	C
	JR	NC,TIMES2
	ADD	HL,DE
	ADC	A,0
TIMES2	DJNZ	TIMES1
	LD	L,H
	LD	H,A
	SRL	H
	RR	L
	SRL	H
	RR	L
	INC	HL		; 1 at least
	LD	(WAITS),HL
	RET
;	A: the last digit of the time's seconds
SECOND	LD	HL,CLOCK
	CALL	DOS
	DB	19
	DW	3036H		; (The ROM's)
	LD	A,(CLOCK+7)
	RET
UNIT	LD	B,0
UNIT1	DJNZ	UNIT1
	RET
;
;	A 16-bit xorshift (John Metcalf's), in HL and A = L
;
RAND	LD	HL,(RSEED)
	LD	A,H
	RRA
	LD	A,L
	RRA
	XOR	H
	LD	H,A
	LD	A,L
	RRA
	LD	A,H
	RRA
	XOR	L
	LD	L,A
	XOR	H
	LD	H,A
	LD	(RSEED),HL
	LD	A,L
	RET
;
;	---- the worms ----
;
;	Worm WORM one step on: its tail's place cleared if no other worm is on
;	it, its head's next one chosen and drawn
;
MOVE	CALL	HEAD
	LD	C,(HL)
	CALL	SEGADR
	LD	A,(HL)
	CP	NONE
	JR	NZ,MOVE1
	LD	(HL),0		; The first: at the bottom left
	INC	HL
	LD	A,(ROWS)
	DEC	A
	LD	(HL),A
	DEC	HL
	PUSH	HL
	LD	C,0
	LD	B,A
	CALL	REFADR
	INC	(HL)
	CALL	DRAW
	POP	HL
MOVE1	LD	A,(HL)
	LD	(HX),A
	INC	HL
	LD	A,(HL)
	LD	(HY),A
	CALL	HEAD		; The next segment is the tail
	LD	C,(HL)
	INC	C
	LD	A,(LENGTH)
	CP	C
	JR	NZ,MOVE2
	LD	C,0
MOVE2	LD	(HL),C
	CALL	SEGADR
	PUSH	HL
	LD	A,(HL)
	CP	NONE
	JR	Z,MOVE3
	LD	C,A
	INC	HL
	LD	B,(HL)
	CALL	REFADR
	DEC	(HL)
	JR	NZ,MOVE3
	LD	A,(TRAIL)
	OR	A
	LD	A,' '
	JR	Z,MOVE2A
	LD	A,'.'
MOVE2A	CALL	POKE
MOVE3	CALL	TURN
	POP	HL
	LD	(HL),C
	INC	HL
	LD	(HL),B
	CALL	REFADR
	INC	(HL)
;	Its glyph at column C of row B
DRAW	LD	A,(WORM)
	AND	7
	LD	E,A
	LD	D,0
	LD	HL,GLYPHS
	ADD	HL,DE
	LD	A,(HL)
	JP	POKE
;	HL: where its head segment's number is
HEAD	LD	HL,WHEAD
HEAD1	LD	DE,(WORM)
	LD	D,0
	ADD	HL,DE
	RET
;	HL: its segment C
SEGADR	LD	HL,WSEGS
	CALL	HEAD1
	ADD	HL,DE
	LD	A,(HL)
	INC	HL
	LD	H,(HL)
	LD	L,A
	LD	B,0
	ADD	HL,BC
	ADD	HL,BC
	RET
;	HL: the count of worms at column C of row B
REFADR	LD	L,B
	LD	H,0
	ADD	HL,HL
	LD	DE,ROWTAB
	ADD	HL,DE
	LD	A,(HL)
	INC	HL
	LD	H,(HL)
	LD	L,A
	LD	E,C
	LD	D,0
	ADD	HL,DE
	RET
;
;	B, C: where its head goes: left, ahead or right at random, of those
;	that stay on the screen; in a corner any that does
;
TURN	LD	HL,WORIEN
	CALL	HEAD1
	PUSH	HL
	LD	A,(HL)
	DEC	A
	LD	IX,CANDS
	LD	BC,3		; B: how many found
	CALL	ONES
	LD	A,B
	OR	A
	JR	NZ,TURN1
	LD	C,8
	CALL	ONES
TURN1	PUSH	BC
	CALL	RAND
	POP	BC
TURN2	SUB	B
	JR	NC,TURN2
	ADD	A,B
	LD	E,A
	LD	D,0
	LD	HL,CANDS
	ADD	HL,DE
	LD	A,(HL)
	POP	HL
	LD	(HL),A
	JR	GOES
;	The headings of the C from A on that stay on the screen, to IX, B more
ONES	AND	7
	PUSH	BC
	PUSH	AF
	CALL	GOES
	LD	A,(COLS)	; -1 is 255: off it too
	DEC	A
	CP	C
	JR	C,ONES1
	LD	A,(ROWS)
	DEC	A
	CP	B
ONES1	JR	C,ONES2
	POP	AF
	POP	BC
	LD	(IX+0),A
	INC	IX
	INC	B
	JR	ONES3
ONES2	POP	AF
	POP	BC
ONES3	INC	A
	DEC	C
	JR	NZ,ONES
	RET
;	B, C: the row and the column heading A goes to
GOES	LD	E,A
	LD	D,0
	LD	HL,DX
	ADD	HL,DE
	LD	A,(HX)
	ADD	A,(HL)
	LD	C,A
	LD	HL,DY
	ADD	HL,DE
	LD	A,(HY)
	ADD	A,(HL)
	LD	B,A
	RET
;
;	Headings: 0 up and right, on clockwise to 7 up
;
DX	DB	1,1,1,0,-1,-1,-1,0
DY	DB	-1,0,1,1,1,0,-1,-1
GLYPHS	DB	0BFH,'O*#@',99H,'%$'
SCLEAR	DB	15,28,31,ETX	; No cursor, home, clear
SEND	DB	28,31,14,ETX
MUSAGE	DB	'WORMS [(N=1 to 40,L=2 to 255,D=milliseconds,F,T)]',CR
OPTS	DB	'NUMBER',0
	DW	NWORMS
	DB	'LENGTH',0
	DW	LENGTH
	DB	'DELAY',0
	DW	DELMS
	DB	'FIELD',0
	DW	FIELD
	DB	'TRAIL',0
	DW	TRAIL
	DB	0
NWORMS	DB	3
LENGTH	DB	16
DELMS	DB	40
FIELD	DB	0
TRAIL	DB	0
WAITS	DW	0
*GET XLIB
ROWS	EQU	$
COLS	EQU	ROWS+1
WORM	EQU	COLS+1		; (Read as a word)
HX	EQU	WORM+2
HY	EQU	HX+1
LAST	EQU	HY+1
RSEED	EQU	LAST+1
SEGS	EQU	RSEED+2
CLOCK	EQU	SEGS+2
CANDS	EQU	CLOCK+9
WORIEN	EQU	CANDS+8		; Each worm's heading,
WHEAD	EQU	WORIEN+MAXW	; its head's segment,
WSEGS	EQU	WHEAD+MAXW	; and where its segments are
ROWTAB	EQU	WSEGS+MAXW+MAXW
XVARS	EQU	ROWTAB+48
*GET XVARS
FREE	EQU	XEND		; At most 1920 and 20400 bytes: room for all
	END	START
