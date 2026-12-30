#ifndef MAC_H
#define MAC_H

// A Macintosh LC (bd isx): a 68020 (Musashi) at 15.6672 MHz, the V8 (memory,
// VIAs, video, sound), Egret (the ADB keyboard and mouse, the clock, the
// parameter RAM), a 5380 with seven SCSI targets. Portable; one machine, no
// malloc. The LC's 512 KB ROM is Apple's and the user's to provide.
//
// What the hardware does is from MAME's maclc.cpp, v8.cpp, pseudovia.cpp,
// ariel.cpp, asc.cpp (R. Belmont and others), macscsi.cpp (AJR), BSD-3-Clause;
// the code is ours.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hidkeys.h"

#define MAC_ROM_SIZE 0x80000u
#define MAC_VRAM_SIZE 0x80000u
#define MAC_PRAM_SIZE 256u
#define MAC_SCSI_IDS 7u // 0 to 6: the Mac is 7
#define MAC_KHZ 15667u  // the LC's CPU

// The monitor on the video connector, by its sense lines.
typedef enum {
	MAC_MONITOR_12 = 2, // 512x384
	MAC_MONITOR_13 = 6, // 640x480
} mac_monitor_t;

// A disk on the SCSI bus. Blocks: 512 bytes, a CD's 2048.
typedef struct mac_disk {
	bool (*read)(const struct mac_disk *d, uint32_t block, unsigned count, uint8_t *buf);
	// NULL: write protected.
	bool (*write)(const struct mac_disk *d, uint32_t block, unsigned count, const uint8_t *buf);
	uint32_t blocks; // 0: a CD drive without a disc
	bool cd;
	int drive; // the caller's
} mac_disk_t;

// What is on the modem port. From inside mac_run.
typedef struct {
	bool (*get)(uint8_t *c); // the next byte that came, false: none
	bool (*put)(uint8_t c);  // false: no room now
	bool (*carrier)(void);   // DCD (the Mac's GPi); NULL: always there
	void (*dtr)(bool on);    // may be NULL; as the next
	void (*line)(unsigned baud, unsigned data_bits, char parity, unsigned stop_bits); // as a program sets it
} mac_serial_t;

// LocalTalk on the printer port: whole LLAP frames (to, from, type, data),
// without their check bytes. The RTS and CTS around each are the port's own: they
// never leave it. From inside mac_run.
#define MAC_LLAP_MAX 603
typedef struct {
	void (*send)(const uint8_t *frame, unsigned n);
	unsigned (*get)(uint8_t *frame); // the next that came, at most MAC_LLAP_MAX bytes; 0: none
} mac_localtalk_t;

typedef struct {
	uint8_t *ram;      // cleared by mac_init
	uint32_t ram_size; // 2, 4, 6 or 10 MB
	const uint8_t *rom; // MAC_ROM_SIZE
	uint8_t *vram;     // MAC_VRAM_SIZE
	uint8_t *pram;     // MAC_PRAM_SIZE, kept by the caller over power-offs
	mac_monitor_t monitor;
	uint32_t khz;      // the CPU's speed, 0: as fast as it goes
	uint64_t (*clock_us)(void);
	uint32_t (*wall_secs)(void); // the wall clock (datetime.h's seconds)
	const mac_disk_t *scsi[MAC_SCSI_IDS]; // NULL: no such target
	const mac_disk_t *floppy; // 800, 1600 or 2880 blocks (400 KB, 800 KB, 1.4 MB); NULL or 0: no disk
	const mac_serial_t *serial; // NULL: nothing plugged in
	const mac_localtalk_t *localtalk; // the same
} mac_config_t;

// Power on. config stays in use.
void mac_init(const mac_config_t *config);
// The reset button's.
void mac_reset(void);
// Run what is due, for at most about max_us.
void mac_run(uint32_t max_us);

// Another disc is in the CD drive at this SCSI ID, or none: its mac_disk_t has
// changed. Any other disk only changes before mac_init or mac_reset.
void mac_disc_changed(unsigned id);
// Whether the Mac has put the disc out: until the next change, or until it
// resets the bus, at its start: the disc is in the drive again then.
bool mac_disc_ejected(unsigned id);
// Whether the Mac has locked the drive: it is using the disc, and would not
// notice another in its place.
bool mac_disc_locked(unsigned id);

// Another disk is in the floppy drive, or none. Whether the Mac has put it out:
// until the next change, or power-on.
void mac_floppy_changed(void);
bool mac_floppy_ejected(void);

void mac_key(const key_event_t *ev);
// The mouse moved by dx, dy (right and down); its button.
void mac_mouse(int dx, int dy, bool button);

uint64_t mac_instructions(void);
uint64_t mac_instructions_now(void); // from the config's clock, inside mac_run too
bool mac_halted(void); // a double bus error: only a reset helps

// The picture: MAC_VRAM's lines of `stride` bytes, the leftmost pixel in the
// high bits, bpp 1, 2, 4, 8, or 16 (x555). A pixel of n bits has the color
// colors[v << (8 - n) | 0xff >> n] (Ariel's way).
typedef struct {
	unsigned w, h, stride, bpp;
	const uint32_t *colors; // 256, 00rrggbb
	uint32_t changed;       // counts what changed here (not the pixels)
} mac_picture_t;
const mac_picture_t *mac_picture(void);

// Where its sound goes (speaker.h, speaker_init done; before mac_init), NULL:
// nowhere.
struct speaker;
void mac_set_sound(struct speaker *s);

#endif
