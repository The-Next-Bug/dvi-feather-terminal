; The XDROM Diagnostic image (14 KB: the Gen 2's ROM A + B + the
; Diagnostic as ROM C)
;
; XDROMDIAG.ROM - byte for byte to reference/xdromdiag-full.rom. It
; boots straight into the Diagnostic: the stock ROM A entries (reset
; 0000H-0004H -> 3015H, NMI 0066H -> 3039H) deliver the CPU to the
; Diagnostic's cold start, no patching needed
;
; The bytes come from the disassembly on trs-80.com, the TRS-80 Revived
; Site - Ira Goldklang's archive, fetched 2026-12-18:
;   https://www.trs-80.com/sub-disassem-rom-m134.htm
;   https://www.trs-80.com/sub-disassem-rom-xdrom.htm
; Original code: Tandy and Microsoft (the Model 4 Standard Gen 1 and Gen 2
; ROMs); Frank Durda, M.A.D. Software (XDROM and XROM v3.33 of 15 May 1990;
; the XDROM Diagnostic 1.1, (c) 1989 M.A.D. Software, version 1(1) of 1
; April 1989). No license comes with these bytes; they are abandoned vintage
; software, included as public knowledge and removed on request. See
; docs/THIRD-PARTY.md and src/trs80/roms/reference/NOTICE.txt.
;
; Derivation: emitted mechanically from the reference rows in
; src/trs80/roms/reference/ (rows-*.txt, the site's disassembly trimmed to
; address + bytes + disassembly text); it assembles byte for byte to the
; reference image named below. The byte-exact test is the gate.
	INCLUDE	rom-a-gen2.asm
	INCLUDE	rom-b.asm
	INCLUDE	xdrom-diag.asm
	END
