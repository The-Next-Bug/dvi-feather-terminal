// See pc_fat12.h. The numbers are DOS's for each size (Microsoft's FAT
// specification); the boot code is ours.

#include "pc_fat12.h"

#include <string.h>

#include "dvt_macros.h"

typedef struct {
	uint16_t sectors; // of the disk
	uint8_t cluster, fat, media; // sectors a cluster and a FAT, the media byte
	uint8_t root;     // directory entries / 16
} layout_t;

static const layout_t layouts[] = {
	{720, 2, 2, 0xfd, 7},   // 360 KB
	{1440, 2, 3, 0xf9, 7},  // 720 KB
	{2400, 1, 7, 0xf9, 14}, // 1.2 MB
	{2880, 1, 9, 0xf0, 14}, // 1.44 MB
};

// At 7C3Eh: prints the text that follows it (7C59h), waits for a key, starts again.
static const uint8_t boot[] = {
	0x31, 0xc0,       // xor ax, ax
	0x8e, 0xd8,       // mov ds, ax
	0xbe, 0x59, 0x7c, // mov si, text
	0xac,             // next: lodsb
	0x84, 0xc0,       // test al, al
	0x74, 0x09,       // jz key
	0xb4, 0x0e,       // mov ah, 0Eh
	0xbb, 0x07, 0x00, // mov bx, 7
	0xcd, 0x10,       // int 10h
	0xeb, 0xf2,       // jmp next
	0x31, 0xc0,       // key: xor ax, ax
	0xcd, 0x16,       // int 16h
	0xcd, 0x19,       // int 19h
};
static const char text[] = "\r\nNot a system disk. Take it out of A: in set-up, then press a key.\r\n";

static void put16(uint8_t *p, uint16_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

void pc_fat12_fresh(const drives_geometry_t *g, uint32_t lba, uint8_t *buf) {
	const layout_t *l = NULL;
	for (unsigned i = 0; i < COUNT(layouts); ++i) {
		if (g->size == layouts[i].sectors * 512u) {
			l = &layouts[i];
		}
	}
	if (!l) {
		return;
	}
	if (lba == 1 || lba == 1u + l->fat) { // the two FATs
		buf[0] = l->media;
		buf[1] = buf[2] = 0xff;
		return;
	}
	if (lba) {
		return;
	}
	memcpy(buf, "\xeb\x3c\x90MSDOS5.0", 11);
	put16(buf + 11, 512);
	buf[13] = l->cluster;
	put16(buf + 14, 1); // the boot sector
	buf[16] = 2;        // FATs
	put16(buf + 17, (uint16_t)(l->root * 16));
	put16(buf + 19, l->sectors);
	buf[21] = l->media;
	put16(buf + 22, l->fat);
	put16(buf + 24, g->sectors);
	put16(buf + 26, g->sides);
	buf[38] = 0x29; // a serial number and names follow
	memcpy(buf + 39, "PC\x12\x24NO NAME    FAT12   ", 23);
	memcpy(buf + 62, boot, sizeof boot);
	memcpy(buf + 62 + sizeof boot, text, sizeof text);
	buf[510] = 0x55;
	buf[511] = 0xaa;
}
