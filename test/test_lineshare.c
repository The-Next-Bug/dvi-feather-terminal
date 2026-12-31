// The RS-232 port and the printer on one modem (lineshare.h, bd k3o.29),
// against a fake Zimodem, as its source has it: a connection's stream, left by
// +++ with its guard times (the pluses go to the other end too) and entered
// again by ATO, the packets of its command mode (none with F3), +++ there
// hanging up, and a print job, ended by S61, whose connection is another.

#include <stdio.h>
#include <string.h>

#include "lineshare.h"
#include "test.h"

enum { M_CMD, M_PRINT, M_STREAM };

static struct {
	int mode;
	bool connected, answers_o_connect;
	char e, q, v, f;
	uint64_t now, last_in;
	unsigned pluses;
	char line[128];
	size_t line_len;
	unsigned s61;
	const char *refuse;
	char printed[4096];
	size_t printed_len;
	unsigned jobs;
	char remote[1024]; // what the other end got
	size_t remote_len;
	char tcp[8192];    // what it sent, not yet handed out
	size_t tcp_in, tcp_out;
	char out[1024];    // the serial line to us
	size_t out_len, out_pos;
	unsigned taken;
	char commands[512];
} m;

static bool out_room(size_t n) {
	return m.out_len + n <= sizeof m.out;
}

static void say(const char *s, size_t n) {
	if (out_room(n)) {
		memcpy(m.out + m.out_len, s, n);
		m.out_len += n;
	}
}

static void respond(const char *words, const char *number) {
	if (m.q == '0') {
		say("\r\n", 2);
		const char *s = m.v == '0' ? number : words;
		say(s, strlen(s));
		say("\r\n", 2);
	}
}

static void command(void) {
	m.line[m.line_len] = '\0';
	m.line_len = 0;
	if (strncmp(m.line, "AT", 2) != 0) {
		return;
	}
	strncat(m.commands, m.line, sizeof m.commands - strlen(m.commands) - 2);
	strcat(m.commands, "|");
	const char *a = m.line + 2;
	while (*a) {
		const char c = *a++;
		char v = '0';
		if (c != '+' && *a >= '0' && *a <= '9') {
			v = *a++;
		}
		if (c == 'E') {
			m.e = v;
		} else if (c == 'Q') {
			m.q = v;
		} else if (c == 'V') {
			m.v = v;
		} else if (c == 'F') {
			m.f = v;
		} else if (c == 'H') {
			m.connected = false;
		} else if (c == 'I') {
			char t[80];
			snprintf(t, sizeof t, "ATB921600E%cQ%cV%cX1F%cR1&D0S0=1\r\n", m.e, m.q, m.v, m.f);
			say(t, strlen(t));
		} else if (c == 'S') {
			unsigned n = (unsigned)(v - '0');
			while (*a >= '0' && *a <= '9') {
				n = n * 10 + (unsigned)(*a++ - '0');
			}
			unsigned value = 0;
			if (*a == '=') {
				++a;
				while (*a >= '0' && *a <= '9') {
					value = value * 10 + (unsigned)(*a++ - '0');
				}
			}
			if (n == 61) {
				m.s61 = value;
			}
		} else if (c == '+' && strncmp(a, "PRINT", 5) == 0) {
			if (m.refuse && strstr(a, m.refuse)) {
				respond("ERROR", "4");
			} else {
				m.mode = M_PRINT;
			}
			return;
		} else if (c == 'O') {
			if (!m.connected) {
				respond("ERROR", "4");
				return;
			}
			m.mode = M_STREAM;
			if (m.answers_o_connect) {
				respond("CONNECT 1", "28");
				return;
			}
		} else {
			respond("ERROR", "4");
			return;
		}
	}
	respond("OK", "0");
}

static size_t io_room(void) {
	return m.taken < 64 ? 64 - m.taken : 0;
}

static void io_put(uint8_t c) {
	++m.taken;
	const uint64_t gap = m.now - m.last_in;
	m.last_in = m.now;
	if (c == '+') {
		m.pluses = m.pluses ? (gap <= 900000 ? m.pluses + 1 : 1) : gap > 900000;
	} else {
		m.pluses = 0;
	}
	if (m.mode == M_STREAM) {
		m.remote[m.remote_len++] = (char)c;
	} else if (m.mode == M_PRINT) {
		m.printed[m.printed_len++] = (char)c;
	} else {
		if (m.e == '1') {
			say((char[]){(char)c}, 1);
		}
		if (c == '\r') {
			command();
		} else if (m.line_len < sizeof m.line - 1) {
			m.line[m.line_len++] = (char)c;
		}
	}
}

static bool io_get(uint8_t *c) {
	if (m.out_pos == m.out_len) {
		m.out_pos = m.out_len = 0;
		return false;
	}
	*c = (uint8_t)m.out[m.out_pos++];
	return true;
}

static bool io_carrier(void) {
	return m.connected || m.mode == M_PRINT;
}

static void modem_tick(void) {
	if (m.pluses == 3 && m.now - m.last_in > 900000) {
		m.pluses = 0;
		if (m.mode == M_CMD) {
			m.connected = false; // Zimodem hangs up
			m.line_len = 0;
		} else {
			m.mode = M_CMD;
			respond("OK", "0");
		}
	}
	if (m.mode == M_PRINT && m.now - m.last_in >= (uint64_t)m.s61 * 1000000u) {
		m.mode = M_CMD;
		++m.jobs;
		respond("OK", "0");
	}
	size_t left = m.tcp_in - m.tcp_out;
	if (m.mode == M_STREAM) {
		while (left-- && out_room(1)) {
			say(m.tcp + m.tcp_out++, 1);
		}
	} else if (m.mode == M_CMD && m.f != '3' && m.connected && left && out_room(200)) {
		const size_t n = left < 127 ? left : 127;
		char head[32];
		snprintf(head, sizeof head, "[ 1 %u 77 ]\r\n", (unsigned)n);
		say(head, strlen(head));
		say(m.tcp + m.tcp_out, n);
		m.tcp_out += n;
	}
}

static const printjob_io_t io = {.room = io_room, .put = io_put, .get = io_get, .carrier = io_carrier};
static const printjob_io_t io_bare = {.room = io_room, .put = io_put, .get = io_get};

// ---- driving it

static char got[8192]; // what the machine's port got
static size_t got_len;
static bool reads;     // the machine reads its port

static void port_text(const char *s) {
	memcpy(m.tcp + m.tcp_in, s, strlen(s));
	m.tcp_in += strlen(s);
}

static void run(unsigned ms) {
	for (unsigned i = 0; i < ms; ++i) {
		m.now += 1000;
		m.taken = 0;
		lineshare_poll(m.now);
		uint8_t c;
		while (reads && got_len < sizeof got - 1 && lineshare_get(&c)) {
			got[got_len++] = (char)c;
			got[got_len] = '\0';
		}
		modem_tick();
	}
}

static void configure(bool port) {
	printjob_config_t cfg = {.kind = PRINTJOB_IPP, .text = true, .idle_s = 3, .target = "h:631/p"};
	lineshare_configure(&cfg, port);
}

static void setup(const printjob_io_t *modem, bool connected) {
	memset(&m, 0, sizeof m);
	m.e = m.v = '1';
	m.q = m.f = '0';
	m.now = 10000000;
	m.connected = connected;
	m.mode = connected ? M_STREAM : M_CMD;
	got_len = 0;
	got[0] = '\0';
	reads = true;
	lineshare_init(modem);
	configure(true);
}

static bool print(const char *text) {
	for (; *text; ++text) {
		for (unsigned waited = 0; !lineshare_ready(); run(1)) {
			if (++waited > 30000) {
				return false;
			}
		}
		lineshare_print((uint8_t)*text, m.now);
	}
	return true;
}

static void port_send(const char *text) {
	for (; *text; ++text) {
		for (unsigned waited = 0; !lineshare_put((uint8_t)*text) && waited < 30000; ++waited) {
			run(1);
		}
	}
}

static bool printed(const char *want) {
	return m.printed_len == strlen(want) && memcmp(m.printed, want, m.printed_len) == 0;
}

static bool remote(const char *want) {
	return m.remote_len == strlen(want) && memcmp(m.remote, want, m.remote_len) == 0;
}

static void settings_back(void) {
	CHECK_EQ(m.e, '1');
	CHECK_EQ(m.q, '0');
	CHECK_EQ(m.v, '1');
	CHECK_EQ(m.f, '0');
}

static const char JOB[] = "A line to print\r\nand one more\r\n";

// The port alone: nothing of ours on the line.
static void test_port(void) {
	setup(&io, true);
	port_send("dir\r");
	port_text("OK\r\n[ 1 2 3 ]\r\nfiles");
	run(5000);
	CHECK(remote("dir\r"));
	CHECK(strcmp(got, "OK\r\n[ 1 2 3 ]\r\nfiles") == 0);
	CHECK(m.commands[0] == '\0');
}

// A job while a connection is open: it goes on after it, nothing lost or
// added but the +++, the modem's settings as they were.
static void job_connected(void) {
	port_send("before");
	run(10);
	port_text("one ");
	CHECK(print("A line"));
	port_text("two ");
	CHECK(print(" to print\r\nand one more\r\n"));
	port_text("three ");
	CHECK(lineshare_paused());
	CHECK(!lineshare_put('x'));
	run(8000);
	CHECK(!lineshare_paused());
	CHECK_EQ(m.mode, M_STREAM);
	CHECK(m.connected);
	port_text("four");
	port_send("after");
	run(100);
	CHECK(printed(JOB));
	CHECK_EQ(m.jobs, 1);
	CHECK(remote("before+++after"));
	CHECK_EQ(lineshare_job()->error, PRINTJOB_ERR_NONE);
}

static void test_connected(void) {
	setup(&io, true);
	job_connected();
	CHECK(strcmp(got, "one two three four") == 0);
	settings_back();
	setup(&io, true);
	m.answers_o_connect = true; // with S0=0
	job_connected();
	CHECK(strcmp(got, "one two three four") == 0);
	setup(&io, true);
	m.q = '1'; // the program's own settings
	m.e = '0';
	job_connected();
	CHECK(strcmp(got, "one two three four") == 0);
	CHECK_EQ(m.q, '1');
	CHECK_EQ(m.e, '0');
	setup(&io, true);
	m.v = '0';
	job_connected();
	CHECK_EQ(m.v, '0');
	CHECK(strstr(got, "three four") != NULL);
}

// The other end sends all the time, and the machine reads late.
static void test_busy_stream(void) {
	static char sent[6001];
	for (size_t i = 0; i < sizeof sent - 1; ++i) {
		sent[i] = (char)('a' + i * 7 % 26);
	}
	setup(&io, true);
	port_text(sent);
	reads = false;
	CHECK(print("x"));
	run(2000);
	reads = true;
	CHECK(print("y\r\n"));
	run(12000);
	CHECK(printed("xy\r\n"));
	CHECK_EQ(got_len, sizeof sent - 1);
	CHECK(memcmp(got, sent, sizeof sent - 1) == 0);
	CHECK_EQ(m.mode, M_STREAM);
}

// No connection: the job alone, the settings put back, no +++.
static void test_not_connected(void) {
	setup(&io, false);
	CHECK(print(JOB));
	run(8000);
	CHECK(printed(JOB));
	settings_back();
	CHECK_EQ(m.pluses, 0);
	CHECK(strchr(m.commands, 'O') == NULL && strchr(m.commands, 'H') == NULL);
	CHECK_EQ(got_len, 0);
	port_send("ATI5\r"); // the machine's own again
	run(10);
	CHECK(strstr(got, "ATB921600E1Q0V1") != NULL);
}

// The printer cannot be reached: the connection goes on at once, the job's
// bytes are dropped.
static void test_refused(void) {
	setup(&io, true);
	m.refuse = "h:631";
	CHECK(print(JOB));
	run(3000);
	CHECK_EQ(lineshare_job()->error, PRINTJOB_ERR_REFUSED);
	CHECK_EQ(m.mode, M_STREAM);
	CHECK(print("more"));
	port_text("on");
	run(6000);
	CHECK(strcmp(got, "on") == 0);
	CHECK_EQ(m.printed_len, 0);
	CHECK_EQ(lineshare_job()->failed, 1);
}

// The other end hangs up while a job prints: said once, as the modem would.
static void test_lost(void) {
	setup(&io, true);
	CHECK(print(JOB));
	m.connected = false;
	run(8000);
	CHECK(printed(JOB));
	CHECK(strcmp(got, "\r\nNO CARRIER\r\n") == 0);
	CHECK_EQ(m.mode, M_CMD);
	settings_back();
	CHECK(!lineshare_paused());
}

// Set-up closes during a job: the job ends as it is, then the connection
// goes on; the new settings hold after that.
static void test_configured_meanwhile(void) {
	setup(&io, true);
	CHECK(print(JOB));
	configure(true);
	run(8000);
	CHECK(printed(JOB));
	CHECK_EQ(m.mode, M_STREAM);
	configure(false); // the printer's alone
	port_text("x");
	run(10);
	CHECK_EQ(got_len, 0);
	CHECK(!lineshare_put('x'));
}

// Without the DCD the job wakes the modem as it does alone, which ends the
// connection.
static void test_no_carrier_wire(void) {
	setup(&io_bare, true);
	CHECK(print(JOB));
	run(12000);
	CHECK(printed(JOB));
	CHECK(!m.connected);
}

int main(void) {
	RUN(test_port);
	RUN(test_connected);
	RUN(test_busy_stream);
	RUN(test_not_connected);
	RUN(test_refused);
	RUN(test_lost);
	RUN(test_configured_meanwhile);
	RUN(test_no_carrier_wire);
	return tests_done();
}
