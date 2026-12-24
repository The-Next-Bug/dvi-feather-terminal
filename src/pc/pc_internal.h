#ifndef PC_INTERNAL_H
#define PC_INTERNAL_H

// What pc.c and its devices (pc_*.c) share.

#include <stdbool.h>
#include <stdint.h>

#include "pc.h"

// The machine's time (the runner's), ns and us; pc.c.
uint64_t pc_time_ns(void);
// An interrupt line to the 8259s (level), and a reset of the whole machine
// asked for by the guest, done between slices; pc.c.
void pc_set_irq(int irq, int level);
void pc_request_reset(void);

// CMOS and its clock (pc_cmos.c): ports 70h-71h.
// floppies: whether there are floppy drives; boot_a: from A: first.
void pc_cmos_init(uint32_t ram_size, uint32_t (*wall_secs)(void), bool floppies, bool boot_a);
void pc_cmos_set(unsigned addr, uint8_t value);
uint8_t pc_cmos_read(unsigned port);
void pc_cmos_write(unsigned port, uint8_t value);
void pc_cmos_poll(void); // its periodic interrupt

// QEMU's firmware configuration (pc_fwcfg.c): ports 510h-511h.
void pc_fwcfg_init(const uint8_t *vgabios, uint32_t vgabios_size);
void pc_fwcfg_select(uint16_t key);
uint8_t pc_fwcfg_read(void);

// The configuration's video memory (pc.c).
uint8_t *config_vram(void);
uint8_t *config_fonts(void);
uint32_t config_vram_size(void);

// VGA (pc_vga.c, around lib/tiny386/vga.c): its ports (3B0h-3DFh), the
// video window, the status register's retraces (pc_vga_step, often).
void pc_vga_reset(void);
uint8_t pc_vga_read(unsigned port);
void pc_vga_write(unsigned port, uint8_t value);
uint8_t pc_vga_mem_read(uint32_t addr);
void pc_vga_mem_write(uint32_t addr, uint8_t value);
void pc_vga_mem_write16(uint32_t addr, uint16_t value);
void pc_vga_mem_write32(uint32_t addr, uint32_t value);
void pc_vga_step(void);
void pc_vga_update(void); // the picture from the registers, between slices

// The keyboard (pc_keys.c): a USB HID usage as the scan code (set 1) the
// keyboard controller takes, 0xE0xx for the extended ones; 0: none.
unsigned pc_key_code(uint8_t usage);

// The DMA controllers and the cards (pc_isa.c), at the ports pc.c has not:
// a read of one with nothing there is FFh. Init is their reset.
void pc_isa_init(const pc_config_t *config);
uint8_t pc_isa_read(unsigned port);
void pc_isa_write(unsigned port, uint8_t value);
void pc_isa_poll(void);

struct I8257State;

// The speaker (pc_speaker.c): after a write to the timer or port 61h, and
// its changes up to t.
struct PITState;
void pc_speaker_reset(struct PITState *pit);
void pc_speaker_timer(void);
void pc_speaker_port61(uint8_t value);
void pc_speaker_advance(uint64_t t);

// The FM chip's ports (pc_opl.c): an even one is its index, an odd one its
// data; its volume, of 256.
void pc_opl_init(void);
uint8_t pc_opl_read(void);
void pc_opl_write(unsigned port, uint8_t value);
void pc_opl_gain(uint16_t left, uint16_t right);

// The Sound Blaster 16's DSP and mixer (pc_sb16.c), ports 224h-22Fh.
void pc_sb16_init(struct I8257State *dma8, struct I8257State *dma16);
uint8_t pc_sb16_read(unsigned port);
void pc_sb16_write(unsigned port, uint8_t value);
void pc_sb16_poll(void);
// Its MIDI port, 330h and 331h.
uint8_t pc_mpu_read(unsigned port);
void pc_mpu_write(unsigned port, uint8_t value);

// The sound's levels (pc_sound.c) from the machine's time t (ns) on: the
// speaker's (0, 1 or 2 halves) and the sound card's (int16_t's range); and
// that all is in up to t.
void pc_sound_speaker(uint64_t t, unsigned halves);
void pc_sound_voice(uint64_t t, int left, int right);
void pc_sound_advance(uint64_t t);

// The floppy controller (pc_fdc.c): ports 3F0h-3F5h and 3F7h, its two
// drives (drives.h's numbers, -1 none), its data by dma's channel 2; and
// whether drive u has a disk.
void pc_fdc_init(const int drive[PC_FLOPPIES], struct I8257State *dma);
uint8_t pc_fdc_read(unsigned port);
void pc_fdc_write(unsigned port, uint8_t value);
void pc_fdc_poll(void);
bool pc_fdc_disk(unsigned u);

#ifdef DVT_TESTING
// A port, as the guest reaches it.
uint8_t pc_in(int port);
void pc_out(int port, uint8_t value);
#endif

// The IDE drives as block devices (pc_disk.c).
struct BlockDevice;
struct BlockDevice *pc_disk(unsigned n, int drive); // NULL: no image there

#endif
