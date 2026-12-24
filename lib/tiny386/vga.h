#ifndef VGA_H
#define VGA_H

/*
 * letni-pc (bd adn.5): Tiny386's vga.h for the half of vga.c we keep (see
 * there): the state is public, as src/pc's composers read its registers
 * and planes, and vga_init takes it rather than allocating it.
 */

#include <stdbool.h>
#include <stdint.h>

typedef struct VGAState {
    uint32_t retrace_time;
    int retrace_phase;
    int framed; /* letni-pc: vga_frame began this retrace */

    /* the four planes, interleaved: address a's byte of plane p at
       vga_ram[a * 4 + p] (chain 4: a CPU address straight in) */
    uint8_t *vga_ram;
    int vga_ram_size;
#ifdef VGA_MIRROR
    uint8_t *mirror; /* letni-pc, a trial: the same bytes elsewhere, written with vga_ram and read for the latches */
#endif

    uint8_t sr_index;
    uint8_t sr[8];
    uint8_t gr_index;
    uint8_t gr[16];
    uint8_t ar_index;
    uint8_t ar[21];
    int ar_flip_flop;
    uint8_t cr_index;
    uint8_t cr[256]; /* CRT registers */
    uint8_t msr; /* Misc Output Register */
    uint8_t dac_mask; /* PEL mask, 3C6h */
    uint8_t fcr; /* Feature Control Register */
    uint8_t st00; /* status 0 */
    uint8_t st01; /* status 1 */
    uint8_t dac_state;
    uint8_t dac_sub_index;
    uint8_t dac_read_index;
    uint8_t dac_write_index;
    uint8_t dac_8bit;
    uint8_t dac_cache[3]; /* used when writing */
    uint8_t palette[768];
    int32_t bank_offset;

    uint32_t latch;

    /* letni-pc: the planes written since a reader cleared it, bit p for
       plane p (upstream's, commented out there): the fonts in plane 2 */
    uint8_t plane_updated;
} VGAState;

/* vga_ram (vga_ram_size bytes, a multiple of 4) is the planes' memory;
   the registers start as the VGA BIOS's mode 3 leaves them. */
#ifdef VGA_MIRROR
extern uint8_t *vga_mirror; /* vga_init's; set it before */
/* What was read there against vga_ram, which it must equal: words that were
   right when read again, and words that stayed wrong; the last one. */
typedef struct {
    uint32_t passing, lasting, addr, got, want;
} VGAMirrorBad;
extern VGAMirrorBad vga_mirror_bad;
#endif
void vga_init(VGAState *s, uint8_t *vga_ram, int vga_ram_size);

/* The retrace bits of status register 1 (3DAh), by get_uticks: 1 at the
   start of a vertical retrace. */
/* letni-pc: an image has ended on the screen: the retrace begins now, and by the
   clock again only when these stop coming. */
void vga_frame(VGAState *s);
int vga_step(VGAState *s);

void vga_ioport_write(VGAState *s, uint32_t addr, uint32_t val);
uint32_t vga_ioport_read(VGAState *s, uint32_t addr);

/* addr: the CPU's, A0000h-BFFFFh (only its low 17 bits count) */
void vga_mem_write(VGAState *s, uint32_t addr, uint8_t val);
uint8_t vga_mem_read(VGAState *s, uint32_t addr);
void vga_mem_write16(VGAState *s, uint32_t addr, uint16_t val);
void vga_mem_write32(VGAState *s, uint32_t addr, uint32_t val);
bool vga_mem_write_string(VGAState *s, uint32_t addr, uint8_t *buf, int len);

#endif /* VGA_H */
