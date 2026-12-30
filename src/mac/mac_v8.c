// The V8's VIA1, its pseudo-VIA ("VIA2"), the Ariel palette chip and the
// picture (mac.h): what they do is from MAME's v8.cpp, pseudovia.cpp and
// ariel.cpp (R. Belmont, Patrick Mackinlay; BSD-3-Clause), the code ours.

#include <string.h>

#include "mac_internal.h"

// ---- VIA1, a 6522 at 783.36 kHz

enum {
	VIA_B, VIA_A, VIA_DDRB, VIA_DDRA, VIA_T1CL, VIA_T1CH, VIA_T1LL, VIA_T1LH, VIA_T2CL, VIA_T2CH, VIA_SR, VIA_ACR,
	VIA_PCR, VIA_IFR, VIA_IER, VIA_A_NH
};
#define IRQ_CA2 0x01u
#define IRQ_CA1 0x02u // 60.15 Hz
#define IRQ_SR 0x04u
#define IRQ_T2 0x20u
#define IRQ_T1 0x40u
#define PB_XCVR 0x08u // Egret's session, in
#define PB_VIA_FULL 0x10u
#define PA_HEAD 0x20u
#define PB_SYS_SESSION 0x20u
#define ACR_T1_AGAIN 0x40u
#define ACR_SR_OUT 0x10u
#define TICK_NS 1277u // rounded up

static struct {
	uint8_t b, a, ddrb, ddra, sr, acr, pcr, ifr, ier;
	uint16_t t1_latch;
	uint8_t t2_latch;
	uint64_t t1_at, t2_at; // the ticks they reach 0
	bool t1_armed, t2_armed;
} via;
static runner_event_t t1_event, t2_event, tick_event, vbl_event;

static uint64_t ticks(void) {
	return mac_now() / 100u * 78336u / 1000000u;
}

static void via_update(void) {
	mac_irq(MAC_IRQ_VIA1, via.ifr & via.ier & 0x7fu);
}

static void via_raise(uint8_t irq) {
	via.ifr |= irq;
	via_update();
}

static void via_clear(uint8_t irq) {
	via.ifr &= (uint8_t)~irq;
	via_update();
}

static void t1_done(void) {
	if (!via.t1_armed) {
		return;
	}
	if (via.acr & ACR_T1_AGAIN) {
		via.t1_at += via.t1_latch + 2u;
		const uint64_t now = ticks();
		if (via.t1_at <= now) {
			via.t1_at = now + 1u; // those missed are dropped
		}
		mac_after(&t1_event, (uint32_t)(via.t1_at - now) * TICK_NS);
	} else {
		via.t1_armed = false;
	}
	via_raise(IRQ_T1);
}

static void t2_done(void) {
	if (via.t2_armed) {
		via.t2_armed = false;
		via_raise(IRQ_T2);
	}
}

static void tick(void) {
	via_raise(IRQ_CA1);
}

static uint16_t counter(uint64_t at) {
	return (uint16_t)(at - ticks() - 1u); // counts on through 0 to FFFF
}

uint8_t mac_via_read(unsigned reg) {
	switch (reg) {
	case VIA_B:
		return (uint8_t)((via.b & via.ddrb) | ((mac_egret_xcvr() ? PB_XCVR : 0) & ~via.ddrb));
	case VIA_A:
		via_clear(IRQ_CA1 | IRQ_CA2);
		// fall through
	case VIA_A_NH:
		return (uint8_t)((via.a & via.ddra) | (0xd5u & ~via.ddra)); // an LC, and no diagnostic plug
	case VIA_DDRB:
		return via.ddrb;
	case VIA_DDRA:
		return via.ddra;
	case VIA_T1CL:
		via_clear(IRQ_T1);
		return (uint8_t)counter(via.t1_at);
	case VIA_T1CH:
		return (uint8_t)(counter(via.t1_at) >> 8);
	case VIA_T1LL:
		return (uint8_t)via.t1_latch;
	case VIA_T1LH:
		return (uint8_t)(via.t1_latch >> 8);
	case VIA_T2CL:
		via_clear(IRQ_T2);
		return (uint8_t)counter(via.t2_at);
	case VIA_T2CH:
		return (uint8_t)(counter(via.t2_at) >> 8);
	case VIA_SR: {
		const uint8_t v = via.sr;
		via_clear(IRQ_SR);
		return v;
	}
	case VIA_ACR:
		return via.acr;
	case VIA_PCR:
		return via.pcr;
	case VIA_IFR:
		return (uint8_t)(via.ifr | (via.ifr & via.ier & 0x7fu ? 0x80u : 0));
	default:
		return via.ier | 0x80u;
	}
}

static void lines(void) {
	const uint8_t b = via.b & via.ddrb;
	mac_egret_lines(b & PB_SYS_SESSION, b & PB_VIA_FULL);
}

void mac_via_write(unsigned reg, uint8_t v) {
	switch (reg) {
	case VIA_B:
		via.b = v;
		lines();
		break;
	case VIA_A:
		via_clear(IRQ_CA1 | IRQ_CA2);
		// fall through
	case VIA_A_NH:
		via.a = v;
		mac_swim_head(v & PA_HEAD);
		break;
	case VIA_DDRB:
		via.ddrb = v;
		lines();
		break;
	case VIA_DDRA:
		via.ddra = v;
		break;
	case VIA_T1CL:
	case VIA_T1LL:
		via.t1_latch = (uint16_t)((via.t1_latch & 0xff00u) | v);
		break;
	case VIA_T1LH:
		via.t1_latch = (uint16_t)((via.t1_latch & 0xffu) | v << 8);
		via_clear(IRQ_T1);
		break;
	case VIA_T1CH:
		via.t1_latch = (uint16_t)((via.t1_latch & 0xffu) | v << 8);
		via_clear(IRQ_T1);
		via.t1_at = ticks() + via.t1_latch + 1u;
		via.t1_armed = true;
		mac_after(&t1_event, (via.t1_latch + 2u) * TICK_NS);
		break;
	case VIA_T2CL:
		via.t2_latch = v;
		break;
	case VIA_T2CH: {
		const unsigned n = (unsigned)v << 8 | via.t2_latch;
		via_clear(IRQ_T2);
		via.t2_at = ticks() + n + 1u;
		via.t2_armed = true;
		mac_after(&t2_event, (n + 2u) * TICK_NS);
		break;
	}
	case VIA_SR:
		via.sr = v;
		via_clear(IRQ_SR);
		mac_egret_written();
		break;
	case VIA_ACR:
		via.acr = v;
		break;
	case VIA_PCR:
		via.pcr = v;
		break;
	case VIA_IFR:
		via_clear(v & 0x7fu);
		break;
	default:
		via.ier = v & 0x80u ? via.ier | (v & 0x7fu) : (uint8_t)(via.ier & ~v);
		via_update();
		break;
	}
}

bool mac_via_shifts_out(void) {
	return via.acr & ACR_SR_OUT;
}

uint8_t mac_via_shift_out(void) {
	const uint8_t v = via.sr;
	via_raise(IRQ_SR);
	return v;
}

void mac_via_shift_in(uint8_t v) {
	via.sr = v;
	via_raise(IRQ_SR);
}

// ---- the pseudo-VIA

enum { V2_B = 0, V2_CONFIG = 1, V2_SLOTS = 2, V2_IFR = 3, V2_VIDEO = 0x10, V2_SLOT_IER = 0x12, V2_IER = 0x13 };
#define SLOT_VBL 0x40u // low while it asks
#define V2_IRQ_DRQ 0x01u
#define V2_IRQ_SLOT 0x02u
#define V2_IRQ_SCSI 0x08u
#define V2_IRQ_SOUND 0x10u

static uint8_t via2[0x20];

static void via2_update(void) {
	const bool slot = ~via2[V2_SLOTS] & via2[V2_SLOT_IER] & 0x78u;
	via2[V2_IFR] = (uint8_t)((via2[V2_IFR] & ~(V2_IRQ_SLOT | 0x80u)) | (slot ? V2_IRQ_SLOT : 0));
	const bool on = via2[V2_IFR] & via2[V2_IER] & 0x1bu;
	via2[V2_IFR] |= on ? 0x80u : 0;
	mac_irq(MAC_IRQ_VIA2, on);
}

static void via2_line(uint8_t irq, bool on) {
	via2[V2_IFR] = on ? via2[V2_IFR] | irq : (uint8_t)(via2[V2_IFR] & ~irq);
	via2_update();
}

void mac_sound_irq(bool on) {
	via2_line(V2_IRQ_SOUND, on);
}

void mac_scsi_irq(bool irq, bool drq) {
	via2_line(V2_IRQ_SCSI, irq);
	via2_line(V2_IRQ_DRQ, drq);
}

static void vbl(void) {
	via2[V2_SLOTS] &= (uint8_t)~SLOT_VBL;
	via2_update();
}

uint8_t mac_via2_read(unsigned at) {
	at &= 0x13u;
	switch (at) {
	case V2_B:
		return 0;
	case V2_CONFIG:
		return via2[V2_CONFIG] | 0x04u;
	case V2_VIDEO:
		return (uint8_t)((via2[V2_VIDEO] & ~0x38u) | (unsigned)mac_config->monitor << 3);
	case V2_SLOT_IER:
	case V2_IER:
		return via2[at] & 0x7fu;
	default:
		return via2[at];
	}
}

static mac_picture_t picture;

static void set_picture(void) {
	picture.w = mac_config->monitor == MAC_MONITOR_12 ? 512 : 640;
	picture.h = mac_config->monitor == MAC_MONITOR_12 ? 384 : 480;
	const unsigned depth = via2[V2_VIDEO] & 7u;
	picture.bpp = 1u << (depth > 4 ? 0 : depth);
	picture.stride = picture.bpp == 16 ? picture.w * 2u : 1024u;
	++picture.changed;
}

void mac_via2_write(unsigned at, uint8_t v) {
	if (at >> 9 == 1) {
		return; // port A: nothing
	}
	at &= 0x1fu;
	switch (at) {
	case V2_B:
		via2[V2_B] = v;
		mac_set_24bit(!(v & 0x08u));
		break;
	case V2_CONFIG:
		via2[V2_CONFIG] = v;
		mac_map_ram(v);
		break;
	case V2_SLOTS:
		via2[V2_SLOTS] |= v & SLOT_VBL;
		via2_update();
		break;
	case V2_IFR: // but the sound's, which stays while the chip asks
		via2[V2_IFR] &= (uint8_t)~(v & 0x6fu);
		via2_update();
		break;
	case V2_VIDEO:
		via2[V2_VIDEO] = v;
		set_picture();
		break;
	case V2_SLOT_IER:
	case V2_IER:
		via2[at] = v & 0x80u ? via2[at] | (v & 0x7fu) : (uint8_t)(via2[at] & ~v);
		via2_update();
		break;
	default:
		break;
	}
}

// ---- Ariel

static uint32_t colors[256];
static struct {
	uint8_t address, part, control;
} ariel;

uint8_t mac_ariel_read(unsigned reg) {
	switch (reg) {
	case 0:
		ariel.part = 0;
		return ariel.address;
	case 1: {
		const uint8_t v = (uint8_t)(colors[ariel.address] >> (16u - 8u * ariel.part));
		if (++ariel.part == 3) {
			ariel.part = 0;
			++ariel.address;
		}
		return v;
	}
	default:
		return ariel.control;
	}
}

void mac_ariel_write(unsigned reg, uint8_t v) {
	switch (reg) {
	case 0:
		ariel.part = 0;
		ariel.address = v;
		break;
	case 1: {
		const unsigned shift = 16u - 8u * ariel.part;
		colors[ariel.address] = (colors[ariel.address] & ~(0xffu << shift)) | (uint32_t)v << shift;
		if (++ariel.part == 3) {
			ariel.part = 0;
			++ariel.address;
			++picture.changed;
		}
		break;
	}
	default:
		ariel.control = v;
		break;
	}
}

const mac_picture_t *mac_picture(void) {
	return &picture;
}

// ----

void mac_v8_init(void) {
	memset(&t1_event, 0, sizeof t1_event);
	memset(&t2_event, 0, sizeof t2_event);
	memset(&tick_event, 0, sizeof tick_event);
	memset(&vbl_event, 0, sizeof vbl_event);
	t1_event.fn = t1_done;
	t2_event.fn = t2_done;
	tick_event.fn = tick;
	vbl_event.fn = vbl;
	runner_at(&mac_runner, &tick_event, 16625104u, 16625104u); // 60.15 Hz
	runner_at(&mac_runner, &vbl_event, 15000000u, mac_config->monitor == MAC_MONITOR_12 ? 16626000u : 15000000u);
	memset(colors, 0, sizeof colors);
	picture.colors = colors;
}

void mac_v8_reset(void) {
	memset(&via, 0, sizeof via);
	memset(via2, 0, sizeof via2);
	via2[V2_SLOTS] = 0x7f;
	memset(&ariel, 0, sizeof ariel);
	set_picture();
}
