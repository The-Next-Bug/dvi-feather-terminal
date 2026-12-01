#ifndef DIALWATCH_H
#define DIALWATCH_H

// How a dial from the Telnet panel ended (bd xir.17.12.9): the Zimodem's
// result line after ATD/ATDS, read from the modem's bytes until the call
// is up. CONNECT: up; NO CARRIER, ERROR, NO DIALTONE, BUSY, NO ANSWER (or
// their numbers, ATV0): failed. Only until then: a host's text in the call
// is never taken for a result. Lines starting "AT" (the modem echoing a
// command) are ignored, and the first `skip` results are the answers to
// commands sent before the dial (AT&S"41=..." for SSH). Portable, cold.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DIALWATCH_LINE_MAX 20 // longer lines are not results

typedef enum {
	DIALWATCH_PENDING,   // no result yet
	DIALWATCH_CONNECTED, // CONNECT
	DIALWATCH_FAILED,    // NO CARRIER, NO ANSWER, BUSY, ...
} dialwatch_state_t;

typedef struct {
	dialwatch_state_t state;
	unsigned skip; // results still to pass over
	char line[DIALWATCH_LINE_MAX + 1];
	size_t len;
	bool overlong; // the line is past line[]: not a result
	const char *result; // the failing result's text ("NO ANSWER"), else NULL
} dialwatch_t;

void dialwatch_init(dialwatch_t *w, unsigned skip);

// The modem's bytes; the state after them. Once not PENDING it stays.
dialwatch_state_t dialwatch_feed(dialwatch_t *w, const uint8_t *data, size_t len);

#endif
