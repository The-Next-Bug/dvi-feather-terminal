// QEMU's firmware configuration device (bd adn.2), ports 510h (selector,
// 16 bits) and 511h (data, a byte at a time): what SeaBIOS built for QEMU
// asks the machine. It is how SeaBIOS takes its VGA BIOS (the file
// vgaroms/vgabios.bin, run from C0000h); the option ROMs at other
// addresses (genroms/, bd adn.9) will come this way too. No DMA: the ID
// says so. Entries not listed read as zeros, which SeaBIOS takes as none.

#include <string.h>

#include "pc_internal.h"

#define KEY_SIGNATURE 0x00
#define KEY_ID 0x01
#define KEY_FILE_DIR 0x19
#define KEY_FILE_FIRST 0x20
#define FILES 1
#define FILE_NAME 56
#define DIR_SIZE (4 + FILES * (8 + FILE_NAME))

static struct {
	const uint8_t *data; // the selected entry
	uint32_t size, pos;
	uint8_t dir[DIR_SIZE];
	const uint8_t *vgabios;
	uint32_t vgabios_size;
} cfg;

static void be32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

void pc_fwcfg_init(const uint8_t *vgabios, uint32_t vgabios_size) {
	memset(&cfg, 0, sizeof cfg);
	cfg.vgabios = vgabios;
	cfg.vgabios_size = vgabios ? vgabios_size : 0;
	// The file directory: a count, then {size, select, reserved, name}.
	unsigned n = cfg.vgabios_size ? 1 : 0;
	be32(cfg.dir, n);
	if (n) {
		uint8_t *f = cfg.dir + 4;
		be32(f, cfg.vgabios_size);
		f[4] = KEY_FILE_FIRST >> 8;
		f[5] = KEY_FILE_FIRST & 0xff;
		strcpy((char *)f + 8, "vgaroms/vgabios.bin");
	}
}

void pc_fwcfg_select(uint16_t key) {
	static const uint8_t signature[4] = {'Q', 'E', 'M', 'U'};
	static const uint8_t id[4] = {1, 0, 0, 0}; // the traditional interface, no DMA
	cfg.pos = 0;
	cfg.data = NULL;
	cfg.size = 0;
	switch (key) {
	case KEY_SIGNATURE:
		cfg.data = signature;
		cfg.size = sizeof signature;
		break;
	case KEY_ID:
		cfg.data = id;
		cfg.size = sizeof id;
		break;
	case KEY_FILE_DIR:
		cfg.data = cfg.dir;
		cfg.size = sizeof cfg.dir;
		break;
	case KEY_FILE_FIRST:
		cfg.data = cfg.vgabios;
		cfg.size = cfg.vgabios_size;
		break;
	default:
		break;
	}
}

uint8_t pc_fwcfg_read(void) {
	return cfg.pos < cfg.size ? cfg.data[cfg.pos++] : 0;
}
