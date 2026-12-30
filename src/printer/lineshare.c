// A Zimodem's line for the RS-232 port and the printer (lineshare.h, bd
// k3o.29).

#include "lineshare.h"

#include <stdio.h>
#include <string.h>

#define ESC_EARLIEST_US 850000u  // Zimodem answers +++ after 900 ms of silence
#define ASK_US 1000000u          // ATI5's answer
#define RESUME_US 2000000u       // ATO's

typedef enum {
	FREE,     // the port's
	GUARD,    // a job waits; a connection is open: silence before +++
	ESCAPED,  // +++ sent: the stream's last bytes, then OK
	ASK,      // ATI5: the settings to put back
	JOB,      // the job's
	RESUME,   // the settings, and ATO
} state_t;

static struct {
	const printjob_io_t *io;
	printjob_t job;
	bool port;        // the port has the line too
	state_t state;
	uint64_t since_us;
	bool connected;   // a connection to go back to
	bool wanted;      // first holds the job's first byte
	uint8_t first;
	bool lost;        // it is gone
	char echo, quiet, verbose, flow; // the modem's E, Q, V and F, a digit each
	// lineshare_configure's, for when the modem is back from a job.
	bool waiting, next_port;
	printjob_config_t next;
	// The command being sent.
	char cmd[20];
	uint8_t cmd_len, cmd_pos;
	// The answer's line so far.
	char line[64];
	uint8_t line_len;
	// The stream's end: what may be the start of the modem's OK.
	char held[8];
	uint8_t held_len;
	// A packet's header, and its bytes still to come.
	char header[24];
	uint8_t header_len; // 0: not in one
	bool header_end;    // ] seen: up to the line's end
	uint16_t packet_left;
	// Bytes for the port that came while it did not have the line.
	uint8_t rx[512];
	uint16_t rx_in, rx_out;
} s;

// ---- bytes for the port

static bool rx_empty(void) {
	return s.rx_in == s.rx_out;
}

static unsigned rx_room(void) {
	return (unsigned)(sizeof s.rx - 1 - (s.rx_in + sizeof s.rx - s.rx_out) % sizeof s.rx);
}

static void rx_put(uint8_t c) {
	if (rx_room() > 0) {
		s.rx[s.rx_in] = c;
		s.rx_in = (uint16_t)((s.rx_in + 1) % sizeof s.rx);
	}
}

static void rx_text(const char *text) {
	while (*text) {
		rx_put((uint8_t)*text++);
	}
}

// ---- the modem's command mode

// The second of the three numbers in "[ 1 45 123 ]"; -1: not a header. (No
// sscanf: the C library's brings malloc into the firmware.)
static int header_bytes(const char *p) {
	unsigned value[3] = {0, 0, 0}, n = 0;
	for (; *p; ++p) {
		if (*p >= '0' && *p <= '9') {
			if (n == 0 || p[-1] == ' ') {
				if (++n > 3) {
					return -1;
				}
			}
			value[n - 1] = value[n - 1] * 10 + (unsigned)(*p - '0');
			if (value[n - 1] > UINT16_MAX) {
				return -1;
			}
		}
	}
	return n == 3 ? (int)value[1] : -1;
}

// A packet's header, a character of it: "[ 1 45 123 ]", CR LF; the 45 bytes
// after it are the port's.
static void header_put(char c) {
	if (s.header_end) {
		if (c == '\r') {
			return;
		}
		s.header_len = 0;
		s.header_end = false;
		const int bytes = c == '\n' ? header_bytes(s.header) : -1;
		if (bytes > 0) {
			s.packet_left = (uint16_t)bytes;
		}
		return;
	}
	if (s.header_len == sizeof s.header - 1 || !strchr("[ 0123456789]", c) || !c) {
		s.header_len = 0; // not one
		return;
	}
	s.header[s.header_len++] = c;
	s.header[s.header_len] = '\0';
	s.header_end = c == ']';
}

// A byte of the modem's answers, the packets among them put aside. While the
// port has no room for them the modem waits.
static bool answer_get(uint8_t *c) {
	while (!s.connected || rx_room() > 0) {
		if (!s.io->get(c)) {
			return false;
		}
		if (!s.connected) {
			return true;
		}
		if (s.packet_left) {
			--s.packet_left;
			rx_put(*c);
		} else if (s.header_len) {
			header_put((char)*c);
		} else if (*c == '[') {
			header_put('[');
		} else {
			return true;
		}
	}
	return false;
}

// The next whole line of an answer in s.line, without its end; empty ones
// and the echo of the commands left out.
static bool answer_line(void) {
	uint8_t c;
	while (answer_get(&c)) {
		if (c == '\r' || c == '\n') {
			s.line[s.line_len] = '\0';
			const bool some = s.line_len > 0;
			s.line_len = 0;
			if (some) {
				return true;
			}
		} else if (c && s.line_len < sizeof s.line - 1) {
			s.line[s.line_len++] = (char)c;
		}
	}
	return false;
}

static void send(const char *text, uint64_t now_us) {
	s.cmd_len = (uint8_t)snprintf(s.cmd, sizeof s.cmd, "%s", text);
	s.cmd_pos = 0;
	s.line_len = 0;
	s.since_us = now_us;
}

static void enter(state_t state, uint64_t now_us) {
	s.state = state;
	s.since_us = now_us;
}

// ---- the job

// Its side of the line: only while it has it.
static size_t job_room(void) {
	return s.state == JOB ? s.io->room() : 0;
}

static void job_put(uint8_t c) {
	s.io->put(c);
}

static bool job_get(uint8_t *c) {
	return s.state == JOB && answer_get(c);
}

static bool job_drained(void) {
	return !s.io->drained || s.io->drained();
}

// The DCD says that the job's connection is open only when there is no other.
static bool job_carrier(void) {
	return s.io->carrier && !s.connected && s.io->carrier();
}

static const printjob_io_t job_io = {.room = job_room, .put = job_put, .get = job_get, .drained = job_drained,
	.carrier = job_carrier};

static void job_start(uint64_t now_us) {
	enter(JOB, now_us);
	s.job.before[0] = '\0';
	if (s.connected) {
		snprintf(s.job.before, sizeof s.job.before, "F%c", s.flow);
	}
	if (s.wanted) {
		s.wanted = false;
		printjob_put(&s.job, s.first, now_us);
	}
}

void lineshare_init(const printjob_io_t *modem) {
	memset(&s, 0, sizeof s);
	s.io = modem;
	s.state = JOB; // nobody's port yet
	printjob_init(&s.job, &job_io);
}

// ATI5's line: "ATB921600E1Q0V1X1F0R1...".
static bool settings_found(void) {
	const char *at = strstr(s.line, "ATB");
	if (!at) {
		return false;
	}
	at += 3;
	const char letters[] = "EQVXF";
	char *const digits[] = {&s.echo, &s.quiet, &s.verbose, NULL, &s.flow};
	for (unsigned i = 0; letters[i]; ++i) {
		while (*at >= '0' && *at <= '9') { // the one before's
			++at;
		}
		if (at[0] != letters[i] || at[1] < '0' || at[1] > '9') {
			return false;
		}
		if (digits[i]) {
			*digits[i] = at[1];
		}
		++at;
	}
	return true;
}

static void settings_ask(uint64_t now_us) {
	s.echo = '1'; // Hayes's, should it not say
	s.quiet = '0';
	s.verbose = '1';
	s.flow = '0';
	// With a connection open, F3 (packets only when asked for) keeps what the
	// other end sends in the modem, or it would come between the answers; the
	// flow control the job needs is put back in its own line.
	send(s.connected ? "ATI5F3\r" : "ATI5\r", now_us);
	enter(ASK, now_us);
}

static void resume(uint64_t now_us) {
	char text[sizeof s.cmd];
	if (s.connected) {
		snprintf(text, sizeof text, "ATE%cQ%cV%cF%cO\r", s.echo, s.quiet, s.verbose, s.flow);
	} else {
		snprintf(text, sizeof text, "ATE%cQ%cV%c\r", s.echo, s.quiet, s.verbose);
	}
	s.lost = false;
	send(text, now_us);
	enter(RESUME, now_us);
}

static void configure(const printjob_config_t *cfg, bool port) {
	printjob_configure(&s.job, cfg);
	s.wanted = s.connected = false;
	s.port = port;
	s.state = port ? FREE : JOB;
}

// A job under way ends first, and the modem goes back to its connection: a
// command sent now would be printed.
void lineshare_configure(const printjob_config_t *cfg, bool port) {
	if (s.port && s.state != FREE && s.state != GUARD) {
		s.next = *cfg;
		s.next_port = port;
		s.waiting = true;
		printjob_end(&s.job);
	} else {
		configure(cfg, port);
	}
}

static void free_line(uint64_t now_us) {
	enter(FREE, now_us);
	if (s.lost) {
		s.lost = false;
		rx_text(s.verbose == '0' ? "3\r\n" : "\r\nNO CARRIER\r\n");
	}
	if (s.waiting) {
		s.waiting = false;
		configure(&s.next, s.next_port);
	}
}

// The stream after +++: the port's, but for the modem's OK at its end.
// Returns true once that came.
static bool escaped(uint64_t waited) {
	static const char *const oks[] = {"\r\nOK\r\n", "OK\r\n"};
	uint8_t c;
	while (rx_room() > sizeof s.held && s.io->get(&c)) {
		s.held[s.held_len++] = (char)c;
		while (s.held_len) {
			bool start = false;
			for (unsigned i = 0; i < 2 && waited >= ESC_EARLIEST_US; ++i) {
				const size_t n = strlen(oks[i]);
				if (s.held_len <= n && memcmp(s.held, oks[i], s.held_len) == 0) {
					start = true;
					if (s.held_len == n) {
						s.held_len = 0;
						return true;
					}
				}
			}
			if (start) {
				break;
			}
			rx_put((uint8_t)s.held[0]);
			memmove(s.held, s.held + 1, --s.held_len);
		}
	}
	return false;
}

void lineshare_poll(uint64_t now_us) {
	while (s.cmd_pos < s.cmd_len && s.io->room() > 0) {
		s.io->put((uint8_t)s.cmd[s.cmd_pos++]);
		s.since_us = now_us; // the state's time from the command's end
	}
	const bool sent = s.cmd_pos == s.cmd_len && (!s.io->drained || s.io->drained());
	if (s.connected && (s.state == ASK || s.state == RESUME) && rx_room() == 0) {
		s.since_us = now_us; // the answer waits behind bytes the machine does not take
	}
	const uint64_t waited = now_us - s.since_us;
	switch (s.state) {
	case FREE:
		break;
	case GUARD:
		if (!sent) {
			s.since_us = now_us;
		} else if (!s.io->carrier()) {
			s.connected = false; // it ended meanwhile: command mode
			settings_ask(now_us);
		} else if (waited >= PRINTJOB_GUARD_US) {
			send("+++", now_us);
			s.held_len = 0;
			enter(ESCAPED, now_us);
		}
		break;
	case ESCAPED:
		if (sent && (escaped(waited) || waited >= PRINTJOB_GUARD_US)) { // quiet (ATQ1): no OK
			for (unsigned i = 0; i < s.held_len; ++i) {
				rx_put((uint8_t)s.held[i]);
			}
			s.held_len = s.header_len = 0;
			s.header_end = false;
			s.packet_left = 0;
			settings_ask(now_us);
		}
		break;
	case ASK:
		while (s.state == ASK && answer_line()) {
			if (settings_found()) {
				job_start(now_us);
			}
		}
		if (s.state == ASK && waited >= ASK_US) {
			if (s.connected) { // still in the stream: leave it alone
				s.wanted = false;
				printjob_refuse(&s.job, PRINTJOB_ERR_NO_MODEM, now_us);
				free_line(now_us);
			} else {
				job_start(now_us); // it has a way of its own to wake the modem
			}
		}
		break;
	case JOB:
		if (s.port && (s.job.state == PRINTJOB_IDLE || s.job.state == PRINTJOB_FAILED)) {
			resume(now_us);
		}
		break;
	case RESUME:
		if (s.cmd_pos < s.cmd_len) {
			break;
		}
		if (s.quiet == '1') { // it will not say
			free_line(now_us);
			break;
		}
		while (s.state == RESUME && answer_line()) {
			if (strncmp(s.line, "AT", 2) == 0) {
				continue; // an echo
			}
			if (strncmp(s.line, "NO CARRIER", 10) == 0) {
				s.lost = s.connected; // and ERROR to ATO next
				continue;
			}
			if (strcmp(s.line, "ERROR") == 0 || strcmp(s.line, "4") == 0) {
				s.lost = s.connected;
			}
			// OK or CONNECT: the stream begins after the line's end, whose
			// LF lineshare_get leaves out.
			s.line[0] = '\r';
			free_line(now_us);
		}
		if (s.state == RESUME && waited >= RESUME_US) {
			free_line(now_us);
		}
		break;
	}
	printjob_poll(&s.job, now_us);
}

bool lineshare_get(uint8_t *c) {
	if (!s.port) {
		return false;
	}
	if (!rx_empty()) {
		*c = s.rx[s.rx_out];
		s.rx_out = (uint16_t)((s.rx_out + 1) % sizeof s.rx);
		return true;
	}
	if ((s.state != FREE && s.state != GUARD) || !s.io->get(c)) {
		return false;
	}
	const bool line_end = s.line[0] == '\r' && *c == '\n'; // of the answer to ATO
	s.line[0] = '\0';
	return !line_end || s.io->get(c);
}

bool lineshare_put(uint8_t c) {
	if (!s.port || s.state != FREE || s.io->room() == 0) {
		return false;
	}
	s.io->put(c);
	return true;
}

bool lineshare_ready(void) {
	if (!s.port || s.state == JOB || s.job.state == PRINTJOB_FAILED) {
		return printjob_ready(&s.job);
	}
	return s.state == FREE && !s.wanted;
}

void lineshare_print(uint8_t c, uint64_t now_us) {
	if (!s.port || s.state != FREE || s.job.state == PRINTJOB_FAILED || s.job.cfg.kind == PRINTJOB_OFF) {
		printjob_put(&s.job, c, now_us);
		return;
	}
	s.first = c;
	s.wanted = true;
	s.connected = s.io->carrier && s.io->carrier();
	if (s.connected) {
		enter(GUARD, now_us);
	} else {
		settings_ask(now_us);
	}
}

const printjob_t *lineshare_job(void) {
	return &s.job;
}

bool lineshare_paused(void) {
	return s.port && s.connected && s.state != FREE;
}
