#ifndef LTLINK_H
#define LTLINK_H

// LocalTalk over the WiFi modem (bd isx.19): puts Zimodem (lib/zimodem) into its
// LocalTalk mode, AT+LOCALTALK, and carries whole LLAP frames to and from it as
// SLIP frames (RFC 1055); the modem has them on the network as LToUDP. Portable C,
// host-tested against a fake modem (test_ltlink); the line is the caller's.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LTLINK_FRAME_MAX 603 // to, from, type and data, without the check bytes
#define LTLINK_HANGUP_MS 300 // DTR off, for whatever the modem is doing
#define LTLINK_QUIET_MS 300  // for what it says to that
#define LTLINK_REPLY_MS 3000
#define LTLINK_RETRY_MS 5000 // it said no, or nothing

typedef struct {
	size_t (*read)(uint8_t *buf, size_t max);
	size_t (*room)(void); // to write
	void (*write)(const uint8_t *data, size_t n);
	void (*dtr)(bool on); // NULL: the line has none
} ltlink_io_t;

typedef enum {
	LTLINK_OFF,
	LTLINK_STARTING,
	LTLINK_ON,
	LTLINK_REFUSED, // no WiFi network, or a Zimodem without the mode; asked again
	LTLINK_SILENT,  // no answer; asked again
} ltlink_state_t;

// While on, the line is the link's alone.
void ltlink_start(const ltlink_io_t *io, uint32_t now_ms);
// The modem takes commands again.
void ltlink_stop(void);
ltlink_state_t ltlink_state(void);
// Often: with the bytes that came, and those that wait to go.
void ltlink_poll(uint32_t now_ms);
// Lost when the link is not on or has no room, as on a cable.
void ltlink_send(const uint8_t *frame, size_t n);
// The next frame that came, at most LTLINK_FRAME_MAX bytes; 0: none.
size_t ltlink_get(uint8_t *frame);
// Frames that came damaged since ltlink_start: bytes were lost on the line. SLIP
// has no check, but AppleTalk's packets have their length in them. They are
// handed on if they can be: the Mac drops them.
unsigned ltlink_damaged(void);

#endif
