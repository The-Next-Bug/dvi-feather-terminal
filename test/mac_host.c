#include "mac_host.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "speaker.h"

#define RAM_MAX (10u << 20)
#define BLOCK 512u
#define HASH 65536u

uint8_t mac_host_ram[RAM_MAX], mac_host_rom[MAC_ROM_SIZE], mac_host_vram[MAC_VRAM_SIZE], mac_host_pram[MAC_PRAM_SIZE];
mac_config_t mac_host;

typedef struct written {
	struct written *next;
	uint32_t block;
	uint8_t data[BLOCK];
} written_t;

static struct {
	mac_disk_t disk;
	FILE *f; // NULL: a blank one
	written_t *written[HASH];
} disks[MAC_SCSI_IDS];
static uint64_t now_us; // at the LC's speed; free running, up to when to run
static unsigned mips;
static uint64_t idle_us; // waited, free running
static bool pressed;

static uint64_t clock_us(void) {
	return mips ? mac_instructions_now() / mips + idle_us : now_us;
}

static uint32_t wall_secs(void) {
	return 1546125600u; // 28 December 2026, 23:20
}

// ---- disks

static written_t *find(int drive, uint32_t block) {
	written_t *w = disks[drive].written[block % HASH];
	while (w && w->block != block) {
		w = w->next;
	}
	return w;
}

static bool disk_read(const mac_disk_t *d, uint32_t block, unsigned count, uint8_t *buf) {
	const unsigned size = d->cd ? 2048 : BLOCK;
	FILE *f = disks[d->drive].f;
	memset(buf, 0, (size_t)count * size);
	if (f && (fseeko(f, (off_t)block * size, SEEK_SET) || fread(buf, size, count, f) != count)) {
		return false;
	}
	for (unsigned i = 0; i < count && !d->cd; ++i) {
		const written_t *w = find(d->drive, block + i);
		if (w) {
			memcpy(buf + (size_t)i * BLOCK, w->data, BLOCK);
		}
	}
	return true;
}

static bool disk_write(const mac_disk_t *d, uint32_t block, unsigned count, const uint8_t *buf) {
	for (unsigned i = 0; i < count; ++i) {
		written_t *w = find(d->drive, block + i);
		if (!w) {
			w = malloc(sizeof *w);
			if (!w) {
				return false;
			}
			w->block = block + i;
			w->next = disks[d->drive].written[w->block % HASH];
			disks[d->drive].written[w->block % HASH] = w;
		}
		memcpy(w->data, buf + (size_t)i * BLOCK, BLOCK);
	}
	return true;
}

static void empty(unsigned id) {
	if (disks[id].f) {
		fclose(disks[id].f);
	}
	for (unsigned i = 0; i < HASH; ++i) {
		written_t *w = disks[id].written[i];
		while (w) {
			written_t *next = w->next;
			free(w);
			w = next;
		}
	}
	memset(&disks[id], 0, sizeof disks[id]);
	mac_host.scsi[id] = NULL;
}

void mac_host_blank(unsigned id, uint32_t blocks) {
	empty(id);
	disks[id].disk = (mac_disk_t){.read = disk_read, .write = disk_write, .blocks = blocks, .drive = (int)id};
	mac_host.scsi[id] = &disks[id].disk;
}

bool mac_host_disk(unsigned id, const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f || fseeko(f, 0, SEEK_END)) {
		return false;
	}
	const off_t size = ftello(f);
	const size_t n = strlen(path);
	const bool cd = n > 4 && !strcmp(path + n - 4, ".iso");
	mac_host_blank(id, (uint32_t)(size / (cd ? 2048 : BLOCK)));
	disks[id].f = f;
	disks[id].disk.cd = cd;
	if (cd) {
		disks[id].disk.write = NULL;
	}
	return true;
}

bool mac_host_save(unsigned id, const char *path) {
	FILE *f = fopen(path, "wbx");
	uint8_t block[BLOCK];
	bool ok = f != NULL;
	for (uint32_t i = 0; ok && i < disks[id].disk.blocks; ++i) {
		ok = disk_read(&disks[id].disk, i, 1, block) && fwrite(block, BLOCK, 1, f) == 1;
	}
	return (!f || !fclose(f)) && ok;
}

// ---- the sound

#define BLOCK_FRAMES 256u // 8 ms, as the audio engine's

static speaker_t speaker;
static uint64_t heard_us; // when the next block is due
static int loudest;
static FILE *wav;
static uint32_t wav_frames;

static bool wav_header(void) {
	const uint32_t rate = 1000000000u / SPEAKER_SAMPLE_NS, bytes = 2u * wav_frames;
	const uint32_t h[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 1u << 16 | 1u, rate, 2u * rate,
		16u << 16 | 2u, 0x61746164, bytes}; // on a little-endian host
	return !fseek(wav, 0, SEEK_SET) && fwrite(h, sizeof h, 1, wav) == 1;
}

bool mac_host_wav(const char *path) {
	bool ok = true;
	if (wav) {
		ok = wav_header();
		ok = !fclose(wav) && ok;
		wav = NULL;
	}
	if (path) {
		wav = fopen(path, "wb");
		wav_frames = 0;
		ok = wav && wav_header() && ok;
	}
	return ok;
}

int mac_host_loudest(void) {
	const int v = loudest;
	loudest = 0;
	return v;
}

static void hear(void) {
	for (; heard_us <= now_us; heard_us += BLOCK_FRAMES * SPEAKER_SAMPLE_NS / 1000u) {
		int32_t block[BLOCK_FRAMES];
		speaker_render(&speaker, block, BLOCK_FRAMES);
		for (unsigned f = 0; f < BLOCK_FRAMES; ++f) {
			const int32_t v = block[f] > 32767 ? 32767 : block[f] < -32768 ? -32768 : block[f];
			loudest = abs(v) > loudest ? abs(v) : loudest;
			const int16_t sample = (int16_t)v;
			wav_frames += wav ? (uint32_t)fwrite(&sample, 2, 1, wav) : 0;
		}
	}
}

// ---- the machine

void mac_host_defaults(void) {
	for (unsigned id = 0; id < MAC_SCSI_IDS; ++id) {
		empty(id);
	}
	memset(mac_host_pram, 0, sizeof mac_host_pram);
	now_us = idle_us = 0;
	mips = 0;
	pressed = false;
	speaker_init(&speaker);
	mac_set_sound(&speaker);
	heard_us = 0;
	loudest = 0;
	mac_host = (mac_config_t){
		.ram = mac_host_ram,
		.ram_size = 4u << 20,
		.rom = mac_host_rom,
		.vram = mac_host_vram,
		.pram = mac_host_pram,
		.monitor = MAC_MONITOR_13,
		.khz = MAC_KHZ,
		.clock_us = clock_us,
		.wall_secs = wall_secs,
	};
}

void mac_host_free_running(unsigned n) {
	mips = n;
	mac_host.khz = n ? 0 : MAC_KHZ;
}

bool mac_host_load_rom(const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f) {
		return false;
	}
	const bool ok = fread(mac_host_rom, 1, MAC_ROM_SIZE, f) == MAC_ROM_SIZE;
	fclose(f);
	return ok;
}

uint64_t mac_host_us(void) {
	return now_us;
}

void mac_host_run(uint32_t ms) {
	while (ms--) {
		now_us += 1000;
		while (mips && clock_us() < now_us) {
			const uint64_t before = mac_instructions();
			mac_run((uint32_t)(now_us - clock_us()));
			idle_us += mac_instructions() == before; // STOPped
		}
		if (!mips) {
			mac_run(1000000);
		}
		hear();
	}
}

// ---- the picture

uint32_t mac_host_pixel(unsigned x, unsigned y) {
	const mac_picture_t *p = mac_picture();
	const uint8_t *line = mac_host_vram + (size_t)y * p->stride;
	if (p->bpp == 16) {
		const unsigned v = (unsigned)line[2 * x] << 8 | line[2 * x + 1];
		return (v >> 10 & 31u) << 19 | (v >> 5 & 31u) << 11 | (v & 31u) << 3;
	}
	const unsigned bit = x * p->bpp;
	const unsigned v = line[bit / 8] >> (8 - p->bpp - bit % 8) & ((1u << p->bpp) - 1u);
	return p->colors[v << (8 - p->bpp) | 0xffu >> p->bpp];
}

bool mac_host_ppm(const char *path) {
	const mac_picture_t *p = mac_picture();
	FILE *f = fopen(path, "wb");
	if (!f) {
		return false;
	}
	fprintf(f, "P6\n%u %u\n255\n", p->w, p->h);
	for (unsigned y = 0; y < p->h; ++y) {
		for (unsigned x = 0; x < p->w; ++x) {
			const uint32_t c = mac_host_pixel(x, y);
			fputc((int)(c >> 16), f);
			fputc((int)(c >> 8 & 255u), f);
			fputc((int)(c & 255u), f);
		}
	}
	return !fclose(f);
}

// ---- the keyboard and the mouse

void mac_host_key(uint8_t usage, bool down) {
	const key_event_t ev = {.usage = usage, .down = down};
	mac_key(&ev);
	mac_host_run(60);
}

void mac_host_type(const char *text) {
	static const char plain[] = "\n\x1b\b\t -=[]\\#;'`,./";
	static const char shifted[] = "\n\x1b\b\t _+{}|~:\"~<>?";
	static const char digits[] = "1234567890", signs[] = "!@#$%^&*()";
	for (; *text; ++text) {
		const char c = *text;
		const char *at;
		unsigned usage = 0;
		bool shift = false;
		if (c >= 'a' && c <= 'z') {
			usage = 4u + (unsigned)(c - 'a');
		} else if (c >= 'A' && c <= 'Z') {
			usage = 4u + (unsigned)(c - 'A');
			shift = true;
		} else if ((at = strchr(digits, c))) {
			usage = 0x1eu + (unsigned)(at - digits);
		} else if ((at = strchr(plain, c))) {
			usage = 0x28u + (unsigned)(at - plain);
		} else if ((at = strchr(signs, c))) {
			usage = 0x1eu + (unsigned)(at - signs);
			shift = true;
		} else if ((at = strchr(shifted, c))) {
			usage = 0x28u + (unsigned)(at - shifted);
			shift = true;
		} else {
			continue;
		}
		if (shift) {
			mac_host_key(0xe1, true);
		}
		mac_host_key((uint8_t)usage, true);
		mac_host_key((uint8_t)usage, false);
		if (shift) {
			mac_host_key(0xe1, false);
		}
	}
}

// A word of the Mac's low memory. With 4 MB, that is the SIMMs'.
static int low(unsigned at) {
	const uint8_t *p = mac_host_ram + (mac_host.ram_size > (2u << 20) ? 2u << 20 : 0) + at;
	return (int16_t)(p[0] << 8 | p[1]);
}

bool mac_host_mouse_to(int x, int y) {
	for (unsigned i = 0; i < 400; ++i) {
		const int dx = x - low(0x82a), dy = y - low(0x828); // MTemp: h, v
		if (!dx && !dy) {
			return true;
		}
		// Slowly: Mac OS moves the pointer further for a fast mouse.
		mac_mouse(dx > 3 ? 3 : dx < -3 ? -3 : dx, dy > 3 ? 3 : dy < -3 ? -3 : dy, pressed);
		mac_host_run(30);
	}
	return false;
}

void mac_host_button(bool down) {
	pressed = down;
	mac_mouse(0, 0, down);
	mac_host_run(100);
}
