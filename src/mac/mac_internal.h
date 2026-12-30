#ifndef MAC_INTERNAL_H
#define MAC_INTERNAL_H

// Between the machine's parts (mac.h).

#include "mac.h"
#include "runner.h"

#define NS_MS 1000000u

extern const mac_config_t *mac_config;
extern runner_t mac_runner;

// ---- mac.c
uint64_t mac_now(void); // the machine's time, ns, from inside an instruction too
// Call e->fn after ns from now, whatever runs now.
void mac_after(runner_event_t *e, uint32_t ns);
// The interrupts asked for: MAC_IRQ_ bits.
#define MAC_IRQ_VIA1 1u // level 1
#define MAC_IRQ_VIA2 2u // level 2
#define MAC_IRQ_SCC 4u  // level 4
void mac_irq(unsigned bit, bool on);
void mac_map_ram(uint8_t config);
void mac_set_24bit(bool on);

// ---- mac_v8.c: VIA1, the pseudo-VIA, the palette, the picture
void mac_v8_init(void);
void mac_v8_reset(void);
uint8_t mac_via_read(unsigned reg);
void mac_via_write(unsigned reg, uint8_t v);
uint8_t mac_via2_read(unsigned at);
void mac_via2_write(unsigned at, uint8_t v);
uint8_t mac_ariel_read(unsigned reg);
void mac_ariel_write(unsigned reg, uint8_t v);
void mac_sound_irq(bool on);
void mac_scsi_irq(bool irq, bool drq);
// Egret's end of VIA1's shift register: its byte out, and a byte in; either
// is the end of the shift.
bool mac_via_shifts_out(void); // the Mac sends
uint8_t mac_via_shift_out(void);
void mac_via_shift_in(uint8_t v);

// ---- mac_egret.c
void mac_egret_init(void);
void mac_egret_reset(void);
bool mac_egret_xcvr(void); // XCVR_SESSION, VIA1's PB3
void mac_egret_lines(bool sys_session, bool via_full); // PB5, PB4
void mac_egret_written(void); // the Mac wrote the shift register

// ---- mac_scsi.c
void mac_scsi_reset(void);
uint8_t mac_scsi_read(unsigned reg);
void mac_scsi_write(unsigned reg, uint8_t v);
uint8_t mac_scsi_dma_read(void);
void mac_scsi_dma_write(uint8_t v);

// ---- mac_asc.c
void mac_asc_init(void);
void mac_asc_reset(void);
void mac_asc_advance(void); // after a run: the sound up to the machine's time
uint8_t mac_asc_read(unsigned at);
void mac_asc_write(unsigned at, uint8_t v);

// ---- mac_scc.c
void mac_scc_init(void);
void mac_scc_reset(void);
uint8_t mac_scc_read(bool data, bool channel_a);
void mac_scc_write(bool data, bool channel_a, uint8_t v);

// ---- mac_swim.c
void mac_swim_reset(void);
uint8_t mac_swim_read(unsigned reg);
void mac_swim_write(unsigned reg, uint8_t v);
void mac_swim_head(bool upper); // VIA1's PA5: the head, and the drive's fourth line

// For finding out what the ROM does: host builds with MAC_TRACE.
#if MAC_TRACE
#include <stdio.h>
#define TRACE(...) fprintf(stderr, __VA_ARGS__)
#else
#define TRACE(...) ((void)0)
#endif

#endif
