// letni-pc's machine (pc.h, bd adn.2): Tiny386's CPU and devices wired to
// ours, the I/O ports dispatched, the memory map, resets, and the runner.

#include "pc.h"

#include <string.h>

#include "i386.h"
#include "i8042.h"
#include "i8254.h"
#include "i8259.h"
#include "ide.h"
#include "pc_internal.h"
#include "runner.h"

#define SLICE 1024u          // instructions between looks at the devices
#define POLL_NS 1000000u     // the devices at least this often (timer, keyboard, CMOS)
#define REFRESH_NS 15085u    // port 61h's refresh bit toggles (15 us)

static const pc_config_t *config;
static CPUI386 *cpu;
static PicState2 *pic;
static PITState *pit;
static KBDState *kbc;
static PS2KbdState *kbd;
static PS2MouseState *mouse;
static IDEIFState *ide;

static runner_t runner;
static runner_event_t poll_event;
static uint8_t port61, port92, post;
static bool reset_requested;
static uint64_t instructions; // those run before the current runner slice

// ---- time and interrupts, for the devices

uint8_t *config_vram(void) {
	return config->vram;
}

uint8_t *config_fonts(void) {
	return config->fonts;
}

uint32_t config_vram_size(void) {
	return config->vram_size;
}

uint64_t pc_time_ns(void) {
	return runner_time(&runner, 0);
}

// Tiny386's devices' clock (us) and its CPU's time stamp counter (ns).
uint32_t get_uticks(void);
uint32_t get_uticks(void) {
	return (uint32_t)(pc_time_ns() / 1000u);
}

uint64_t cpui386_nticks(void) {
	return pc_time_ns();
}

void pc_set_irq(int irq, int level) {
	i8259_set_irq(pic, irq, level);
}

static void set_irq(void *opaque, int irq, int level) {
	(void)opaque;
	i8259_set_irq(pic, irq, level);
}

static void raise_cpu_irq(void *opaque, PicState2 *s) {
	(void)opaque;
	(void)s;
	cpui386_raise_irq(cpu);
}

static int read_irq(void *opaque) {
	(void)opaque;
	return i8259_read_irq(pic);
}

void pc_request_reset(void) {
	reset_requested = true;
}

// The CPU cannot go on (a triple fault: SeaBIOS's last way to reboot);
// a PC resets.
void cpui386_shutdown(CPUI386 *c, int code) {
	(void)c;
	(void)code;
	pc_request_reset();
}

static void kbc_reset(void *opaque) {
	(void)opaque;
	pc_request_reset();
}

// ---- I/O ports

static uint8_t port61_read(void) {
	unsigned refresh = (unsigned)(pc_time_ns() / REFRESH_NS) & 1u;
	return (uint8_t)((port61 & 0x0f) | refresh << 4 | (pit_get_out(pit, 2) ? 0x20 : 0));
}

static u8 io_read8(void *opaque, int port) {
	(void)opaque;
	if (port >= 0x3b0 && port <= 0x3df) {
		return pc_vga_read((unsigned)port);
	}
	if (port >= 0x1f0 && port <= 0x1f7) {
		return (u8)ide_ioport_read(ide, (uint32_t)port - 0x1f0);
	}
	switch (port) {
	case 0x20:
	case 0x21:
	case 0xa0:
	case 0xa1:
		return (u8)i8259_ioport_read(pic, (uint32_t)port);
	case 0x40:
	case 0x41:
	case 0x42:
	case 0x43:
		return (u8)i8254_ioport_read(pit, (uint32_t)port);
	case 0x60:
		return (u8)kbd_read_data(kbc, (uint32_t)port);
	case 0x64:
		return (u8)kbd_read_status(kbc, (uint32_t)port);
	case 0x61:
		return port61_read();
	case 0x70:
	case 0x71:
		return pc_cmos_read((unsigned)port);
	case 0x80:
		return post;
	case 0x92:
		return port92;
	case 0x3f6:
		return (u8)ide_status_read(ide);
	case 0x511:
		return pc_fwcfg_read();
	default:
		return pc_isa_read((unsigned)port); // FFh where nothing is (PCI's configuration ports too: no PCI)
	}
}

static void io_write8(void *opaque, int port, u8 value) {
	(void)opaque;
	if (port >= 0x3b0 && port <= 0x3df) {
		pc_vga_write((unsigned)port, value);
		return;
	}
	if (port >= 0x1f0 && port <= 0x1f7) {
		ide_ioport_write(ide, (uint32_t)port - 0x1f0, value);
		return;
	}
	switch (port) {
	case 0x20:
	case 0x21:
	case 0xa0:
	case 0xa1:
		i8259_ioport_write(pic, (uint32_t)port, value);
		break;
	case 0x40:
	case 0x41:
	case 0x42:
	case 0x43:
		i8254_ioport_write(pit, (uint32_t)port, value);
		if (port >= 0x42) {
			pc_speaker_timer();
		}
		break;
	case 0x60:
		kbd_write_data(kbc, (uint32_t)port, value);
		break;
	case 0x64:
		kbd_write_command(kbc, (uint32_t)port, value);
		break;
	case 0x61:
		port61 = value;
		pc_speaker_port61(value);
		pit_set_gate(pit, 2, value & 1);
		break;
	case 0x70:
	case 0x71:
		pc_cmos_write((unsigned)port, value);
		break;
	case 0x80:
		post = value;
		break;
	case 0x92: // bit 0: a fast reset; bit 1, the A20 gate, is always on
		if (value & 1 & ~port92) {
			pc_request_reset();
		}
		port92 = value & 0x03;
		break;
	case 0x3f6:
		ide_cmd_write(ide, value);
		break;
	case 0x402:
		if (config->debug_out) {
			config->debug_out(value);
		}
		break;
	case 0x510:
		pc_fwcfg_select(value);
		break;
	case 0xcf9:
		if (value & 0x04) {
			pc_request_reset();
		}
		break;
	default:
		pc_isa_write((unsigned)port, value);
		break;
	}
}

#ifdef DVT_TESTING
uint8_t pc_in(int port) {
	return io_read8(NULL, port);
}

void pc_out(int port, uint8_t value) {
	io_write8(NULL, port, value);
}
#endif

static u16 io_read16(void *opaque, int port) {
	if (port == 0x1f0) {
		return (u16)ide_data_readw(ide);
	}
	return (u16)(io_read8(opaque, port) | io_read8(opaque, port + 1) << 8);
}

static void io_write16(void *opaque, int port, u16 value) {
	if (port == 0x1f0) {
		ide_data_writew(ide, value);
		return;
	}
	if (port == 0x510) {
		pc_fwcfg_select(value);
		return;
	}
	io_write8(opaque, port, (u8)value);
	io_write8(opaque, port + 1, (u8)(value >> 8));
}

static u32 io_read32(void *opaque, int port) {
	if (port == 0x1f0) {
		return ide_data_readl(ide);
	}
	return io_read16(opaque, port) | (u32)io_read16(opaque, port + 2) << 16;
}

static void io_write32(void *opaque, int port, u32 value) {
	if (port == 0x1f0) {
		ide_data_writel(ide, value);
		return;
	}
	io_write16(opaque, port, (u16)value);
	io_write16(opaque, port + 2, (u16)(value >> 16));
}

// REP INS and OUTS to the disk's data port, a sector at a time.
static int io_read_string(void *opaque, int port, uint8_t *buf, int size, int count) {
	(void)opaque;
	return port == 0x1f0 ? ide_data_read_string(ide, buf, size, count) : 0;
}

static int io_write_string(void *opaque, int port, uint8_t *buf, int size, int count) {
	(void)opaque;
	return port == 0x1f0 ? ide_data_write_string(ide, buf, size, count) : 0;
}

// ---- memory the CPU does not reach directly: the video window
// (A0000h-BFFFFh) and the top of 4 GB (nothing there)

static u8 iomem_read8(void *opaque, uword addr) {
	(void)opaque;
	return addr < 0xc0000 ? pc_vga_mem_read(addr) : 0xff;
}

static void iomem_write8(void *opaque, uword addr, u8 value) {
	(void)opaque;
	if (addr < 0xc0000) {
		pc_vga_mem_write(addr, value);
	}
}

static u16 iomem_read16(void *opaque, uword addr) {
	return (u16)(iomem_read8(opaque, addr) | iomem_read8(opaque, addr + 1) << 8);
}

static void iomem_write16(void *opaque, uword addr, u16 value) {
	if (addr < 0xbffff) {
		pc_vga_mem_write16(addr, value);
		return;
	}
	iomem_write8(opaque, addr, (u8)value);
	iomem_write8(opaque, addr + 1, (u8)(value >> 8));
}

static u32 iomem_read32(void *opaque, uword addr) {
	return iomem_read16(opaque, addr) | (u32)iomem_read16(opaque, addr + 2) << 16;
}

static void iomem_write32(void *opaque, uword addr, u32 value) {
	if (addr < 0xbfffd) {
		pc_vga_mem_write32(addr, value);
		return;
	}
	iomem_write16(opaque, addr, (u16)value);
	iomem_write16(opaque, addr + 2, (u16)(value >> 16));
}

// ---- running

static void poll(void) {
	pc_vga_step();
	i8254_update_irq(pit);
	kbd_step(kbc);
	pc_cmos_poll();
	pc_isa_poll();
}

static void poll_fn(void) {
	poll();
}

static uint8_t cmos_set(void *cmos, int addr, uint8_t value) {
	(void)cmos;
	pc_cmos_set((unsigned)addr, value);
	return value;
}

// Every device as at switch-on, the BIOS copied in again, the CPU at its
// reset vector; the RAM stays.
static void machine_reset(void) {
	reset_requested = false;
	uint32_t size = config->bios_size > PC_BIOS_MAX ? PC_BIOS_MAX : config->bios_size;
	if (config->bios) {
		memcpy(config->ram + PC_RAM_MIN - size, config->bios + config->bios_size - size, size);
	}
	pic = i8259_init(raise_cpu_irq, NULL);
	pit = i8254_init(0, NULL, set_irq);
	kbc = i8042_init(&kbd, &mouse, 1, 12, NULL, set_irq, NULL, kbc_reset);
	ide_reset_all();
	ide = ide_allocate(14, NULL, set_irq);
	for (unsigned d = 0; d < PC_IDE_DRIVES; ++d) {
		ide_attach_bs(ide, (int)d, pc_disk(d, config->ide[d]));
	}
	pc_isa_init(config);
	pc_cmos_init(config->ram_size, config->wall_secs, config->floppy[0] >= 0,
		config->boot_floppy && pc_fdc_disk(0));
	ide_fill_cmos(ide, NULL, cmos_set);
	pc_fwcfg_init(config->vgabios, config->vgabios_size);
	pc_vga_reset();
	port61 = port92 = post = 0;
	pc_speaker_reset(pit);
	cpui386_reset(cpu);
}

static runner_cpu_state_t run(uint32_t cycles, uint32_t *done) {
	poll();
	uint32_t n = 0;
	while (n < cycles && !cpui386_waiting(cpu)) {
		uint32_t step = cycles - n < SLICE ? cycles - n : SLICE;
		long before = cpui386_get_cycle(cpu);
		cpui386_step(cpu, (int)step);
		long ran = cpui386_get_cycle(cpu) - before;
		n += ran > 0 ? (uint32_t)ran : 1u; // an interrupt or exception taken counts as one
		if (reset_requested) {
			machine_reset();
		}
		poll();
		if (runner_yield(&runner)) {
			break;
		}
	}
	*done = n;
	instructions += n;
	return n ? RUNNER_CPU_RAN : RUNNER_CPU_WAITING;
}

static runner_cpu_t runner_cpu = {.run = run};

void pc_init(const pc_config_t *c) {
	config = c;
	memset(c->ram, 0, c->ram_size);
	static CPU_CB *cb;
	cpu = cpui386_new(c->cpu_gen ? c->cpu_gen : 3, (char *)c->ram, c->ram_size, &cb);
	cb->pic = NULL;
	cb->pic_read_irq = read_irq;
	cb->io = NULL;
	cb->io_read8 = io_read8;
	cb->io_write8 = io_write8;
	cb->io_read16 = io_read16;
	cb->io_write16 = io_write16;
	cb->io_read32 = io_read32;
	cb->io_write32 = io_write32;
	cb->io_read_string = io_read_string;
	cb->io_write_string = io_write_string;
	cb->iomem = NULL;
	cb->iomem_read8 = iomem_read8;
	cb->iomem_write8 = iomem_write8;
	cb->iomem_read16 = iomem_read16;
	cb->iomem_write16 = iomem_write16;
	cb->iomem_read32 = iomem_read32;
	cb->iomem_write32 = iomem_write32;
	cb->iomem_write_string = NULL;
	runner_cpu.clock_us = c->clock_us;
	runner_init(&runner, &runner_cpu);
	memset(&poll_event, 0, sizeof poll_event);
	poll_event.fn = poll_fn;
	runner_at(&runner, &poll_event, POLL_NS, POLL_NS);
	instructions = 0;
	machine_reset();
}

void pc_reset(void) {
	machine_reset();
}

void pc_run(uint32_t max_us) {
	runner_run(&runner, max_us);
	pc_sound_advance(pc_time_ns());
	if (reset_requested) {
		machine_reset();
	}
	pc_vga_update();
}

void pc_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	unsigned code = pc_key_code(ev->usage);
	if (code) {
		ps2_put_keycode(kbd, ev->down, (int)code);
	}
}

static int mouse_eighths = 8;
static int mouse_rest_x, mouse_rest_y; // eighths not yet sent

void pc_mouse_speed(unsigned eighths) {
	mouse_eighths = (int)eighths;
	mouse_rest_x = mouse_rest_y = 0;
}

static int mouse_scaled(int delta, int *rest) {
	const int all = delta * mouse_eighths + *rest;
	*rest = all % 8;
	return all / 8;
}

void pc_mouse(void *ctx, const mouse_event_t *ev) {
	(void)ctx;
	const int dx = mouse_scaled(ev->dx, &mouse_rest_x), dy = mouse_scaled(ev->dy, &mouse_rest_y);
	// The buttons' bits are PS/2's too: left, right, middle, and the two an
	// IntelliMouse Explorer has. Its wheel is positive toward the user.
	ps2_mouse_event(mouse, dx, dy, -ev->wheel, ev->buttons & 0x1f);
}

uint8_t pc_post_code(void) {
	return post;
}

uint64_t pc_instructions(void) {
	return instructions;
}

bool pc_halted(void) {
	return cpui386_waiting(cpu);
}
