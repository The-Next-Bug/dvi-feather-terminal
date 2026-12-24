// The CMOS RAM and its clock (bd adn.2), ports 70h-71h: what SeaBIOS and
// DOS read there (the memory size, the disks, the date and time) and the
// periodic interrupt (IRQ 8). The clock is the platform's (wall_secs),
// plus what the guest set it ahead or back by; it runs in BCD, 24 hours
// (register B 02h), and an update is never in progress. Not kept between
// switch-ons yet. Our own; Tiny386's misc.c read for what it sets.

#include <string.h>

#include "datetime.h"
#include "pc_internal.h"

#define REG_A 0x0a
#define REG_B 0x0b
#define REG_C 0x0c
#define REG_D 0x0d
#define REG_B_SET 0x80
#define REG_B_PIE 0x40
#define REG_C_IRQF 0x80
#define REG_C_PF 0x40
#define CENTURY 0x32

static struct {
	uint8_t data[128];
	uint8_t index;
	uint32_t (*wall_secs)(void);
	int64_t offset;      // the guest's clock less the platform's, seconds
	uint64_t next_ns;    // the periodic interrupt's next
} cmos;

static uint8_t bcd(unsigned n) {
	return (uint8_t)((n / 10) << 4 | n % 10);
}

static unsigned from_bcd(uint8_t b) {
	return (b >> 4) * 10u + (b & 15u);
}

static uint32_t wall(void) {
	return cmos.wall_secs ? cmos.wall_secs() : DATETIME_DEFAULT_DAYS * 86400u;
}

// The time registers from the clock.
static void read_clock(void) {
	datetime_t t;
	datetime_from_secs((uint32_t)((int64_t)wall() + cmos.offset), &t);
	cmos.data[0] = bcd(t.sec);
	cmos.data[2] = bcd(t.min);
	cmos.data[4] = bcd(t.hour);
	cmos.data[6] = bcd(t.wday + 1u);
	cmos.data[7] = bcd(t.mday);
	cmos.data[8] = bcd(t.month);
	cmos.data[9] = bcd(t.year % 100u);
	cmos.data[CENTURY] = bcd(t.year / 100u);
}

// The clock from the time registers the guest wrote.
static void set_clock(void) {
	datetime_t t = {
		.year = (uint16_t)(from_bcd(cmos.data[CENTURY]) * 100 + from_bcd(cmos.data[9])),
		.month = (uint8_t)from_bcd(cmos.data[8]),
		.mday = (uint8_t)from_bcd(cmos.data[7]),
		.hour = (uint8_t)from_bcd(cmos.data[4]),
		.min = (uint8_t)from_bcd(cmos.data[2]),
		.sec = (uint8_t)from_bcd(cmos.data[0]),
	};
	uint32_t secs;
	if (datetime_to_secs(&t, &secs)) {
		cmos.offset = (int64_t)secs - (int64_t)wall();
	}
}

void pc_cmos_init(uint32_t ram_size, uint32_t (*wall_secs)(void), bool floppies, bool boot_a) {
	memset(&cmos, 0, sizeof cmos);
	cmos.wall_secs = wall_secs;
	cmos.data[REG_A] = 0x26; // 32 kHz time base, 1024 Hz periodic rate
	cmos.data[REG_B] = 0x02; // 24 hours, BCD
	cmos.data[REG_D] = 0x80; // the battery is good
	cmos.data[0x10] = floppies ? 0x44 : 0; // A: and B:, 1.44 MB both
	cmos.data[0x14] = floppies ? 0x41 : 0; // equipment: EGA or VGA, no coprocessor, two floppies
	cmos.data[0x15] = 0x80;  // 640 KB base memory
	cmos.data[0x16] = 0x02;
	uint32_t ext = (ram_size - PC_RAM_MIN) >> 10; // KB above 1 MB
	if (ext > 0xffff) {
		ext = 0xffff;
	}
	cmos.data[0x17] = cmos.data[0x30] = (uint8_t)ext;
	cmos.data[0x18] = cmos.data[0x31] = (uint8_t)(ext >> 8);
	if (ram_size > 0x1000000u) { // above 16 MB, in 64 KB
		uint32_t high = (ram_size - 0x1000000u) >> 16;
		cmos.data[0x34] = (uint8_t)high;
		cmos.data[0x35] = (uint8_t)(high >> 8);
	}
	cmos.data[0x5f] = 0; // SeaBIOS: CPUs less one
	cmos.data[0x3d] = boot_a ? 0x21 : 0x02; // SeaBIOS: the first floppy, then the first hard disk
	cmos.data[0x38] = 0x01; // and do not check the floppy's boot signature
	read_clock();
}

void pc_cmos_set(unsigned addr, uint8_t value) {
	cmos.data[addr & 127] = value;
}

uint8_t pc_cmos_read(unsigned port) {
	if (!(port & 1)) {
		return 0xff;
	}
	unsigned i = cmos.index;
	if (i < 10 || i == CENTURY) {
		if (!(cmos.data[REG_B] & REG_B_SET)) {
			read_clock();
		}
	} else if (i == REG_C) {
		uint8_t c = cmos.data[REG_C];
		cmos.data[REG_C] = 0;
		pc_set_irq(8, 0);
		return c;
	}
	return cmos.data[i];
}

void pc_cmos_write(unsigned port, uint8_t value) {
	if (!(port & 1)) {
		cmos.index = value & 127; // bit 7: NMI off
		return;
	}
	unsigned i = cmos.index;
	if (i == REG_C || i == REG_D) {
		return; // read-only
	}
	if (i < 10 || i == CENTURY) {
		read_clock();
		cmos.data[i] = value;
		if (!(cmos.data[REG_B] & REG_B_SET)) {
			set_clock();
		}
		return;
	}
	if (i == REG_A) {
		cmos.data[i] = value & 0x7f; // UIP is read-only
		return;
	}
	if (i == REG_B) {
		bool was_set = cmos.data[REG_B] & REG_B_SET;
		cmos.data[i] = (uint8_t)((value & ~0x06) | 0x02); // BCD and 24 hours only
		if (was_set && !(value & REG_B_SET)) {
			set_clock();
		}
		cmos.next_ns = pc_time_ns();
		return;
	}
	cmos.data[i] = value;
}

void pc_cmos_poll(void) {
	if (!(cmos.data[REG_B] & REG_B_PIE)) {
		return;
	}
	unsigned rate = cmos.data[REG_A] & 15u;
	if (!rate) {
		return;
	}
	if (rate < 3) {
		rate += 7;
	}
	uint64_t period = 1000000000ull * (1u << (rate - 1)) / 32768u;
	uint64_t now = pc_time_ns();
	if (now < cmos.next_ns) {
		return;
	}
	cmos.next_ns = now - (now - cmos.next_ns) % period + period; // those missed are dropped
	cmos.data[REG_C] |= REG_C_IRQF | REG_C_PF;
	pc_set_irq(8, 1);
}
