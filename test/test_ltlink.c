// LocalTalk's link to the WiFi modem (src/modem/ltlink.c, bd isx.19) against a
// fake Zimodem: one with the mode, one without, one that says nothing.

#include <stdio.h>
#include <string.h>

#include "ltlink.h"
#include "test.h"

static uint8_t to_modem[16384], from_modem[16384];
static size_t to_n, from_n, from_at, room;
static bool dtr, in_mode, has_mode, awake;
static char command[64];

static void says(const char *text) {
	memcpy(from_modem + from_n, text, strlen(text));
	from_n += strlen(text);
}

static size_t line_read(uint8_t *buf, size_t max) {
	size_t n = from_n - from_at;
	n = n < max ? n : max;
	memcpy(buf, from_modem + from_at, n);
	from_at += n;
	return n;
}

static size_t line_room(void) {
	return room;
}

static void line_write(const uint8_t *data, size_t n) {
	CHECK(n <= room);
	for (size_t i = 0; i < n && awake; ++i) {
		if (in_mode) {
			to_modem[to_n++] = data[i];
			if (to_n >= 3 && memcmp(to_modem + to_n - 3, "\xc0\0\xc0", 3) == 0) {
				in_mode = false;
			}
		} else if (data[i] != '\r') {
			const size_t at = strlen(command);
			command[at] = data[i] ? (char)data[i] : '?';
			command[at + 1] = '\0';
		} else {
			says(command); // its echo
			in_mode = has_mode && strcmp(command, "AT+LOCALTALK") == 0;
			says(in_mode ? "\r\nOK\r\n" : "\r\nERROR\r\n");
			command[0] = '\0';
			to_n = 0;
		}
	}
}

static void line_dtr(bool on) {
	dtr = on;
	in_mode = in_mode && on;
}

static const ltlink_io_t io = {line_read, line_room, line_write, line_dtr};
static uint32_t clock_ms;

static void run(uint32_t ms) {
	for (uint32_t i = 0; i < ms; ++i) {
		ltlink_poll(++clock_ms);
	}
}

static void modem(bool with_mode, bool answers) {
	to_n = from_n = from_at = 0;
	room = 256;
	command[0] = '\0';
	has_mode = with_mode;
	awake = answers;
	in_mode = false;
	ltlink_start(&io, clock_ms);
}

static void test_frames(void) {
	modem(true, true);
	in_mode = true; // from before our reset
	CHECK(!dtr);
	CHECK_EQ(ltlink_state(), LTLINK_STARTING);
	static const uint8_t frame[] = {9, 5, 1, 0xc0, 0xdb, 0};
	ltlink_send(frame, sizeof frame); // lost
	run(LTLINK_HANGUP_MS + LTLINK_QUIET_MS + 10);
	CHECK(dtr && in_mode);
	CHECK_EQ(ltlink_state(), LTLINK_ON);
	CHECK_EQ(to_n, 0);

	ltlink_send(frame, sizeof frame);
	static const uint8_t wire[] = {0xc0, 9, 5, 1, 0xdb, 0xdc, 0xdb, 0xdd, 0, 0xc0};
	CHECK(to_n == sizeof wire && memcmp(to_modem, wire, sizeof wire) == 0);

	uint8_t got[LTLINK_FRAME_MAX];
	CHECK_EQ(ltlink_get(got), 0);
	memcpy(from_modem + from_n, wire, sizeof wire);
	from_n += sizeof wire;
	memcpy(from_modem + from_n, "\xc0\1\2\xc0\5\5\x81\xc0", 8); // one too short, one more
	from_n += 8;
	run(1);
	CHECK(ltlink_get(got) == sizeof frame && memcmp(got, frame, sizeof frame) == 0);
	CHECK(ltlink_get(got) == 3 && got[2] == 0x81);
	CHECK_EQ(ltlink_get(got), 0);

	// The longest ones wait on the line when nobody takes them; one too long is
	// dropped.
	from_n = from_at = 0;
	for (unsigned f = 0; f < 16; ++f) {
		from_modem[from_n++] = 0xc0;
		memset(from_modem + from_n, (int)f, f == 4 ? LTLINK_FRAME_MAX + 1 : LTLINK_FRAME_MAX);
		from_n += f == 4 ? LTLINK_FRAME_MAX + 1 : LTLINK_FRAME_MAX;
		from_modem[from_n++] = 0xc0;
	}
	run(5);
	CHECK(from_at < from_n);
	for (unsigned f = 0; f < 16; ++f) {
		if (f != 4) {
			CHECK_EQ(ltlink_get(got), LTLINK_FRAME_MAX);
			CHECK(got[0] == f && got[LTLINK_FRAME_MAX - 1] == f);
		}
		run(1);
	}
	CHECK_EQ(ltlink_get(got), 0);

	// The line takes little: whole frames wait, and what does not fit is lost.
	to_n = 0;
	room = 0;
	for (unsigned f = 0; f < 16; ++f) {
		memset(got, (int)f + 1, sizeof got);
		ltlink_send(got, sizeof got);
	}
	CHECK_EQ(to_n, 0);
	room = 7;
	run(2000);
	const size_t each = LTLINK_FRAME_MAX + 2;
	CHECK(to_n && to_n % each == 0 && to_n < 16 * each);
	CHECK(to_modem[1] == 1 && to_modem[to_n - 2] == to_n / each);

	room = 256;
	ltlink_stop();
	CHECK(!in_mode && dtr);
	CHECK_EQ(ltlink_state(), LTLINK_OFF);
}

static void test_damaged(void) {
	modem(true, true);
	run(LTLINK_HANGUP_MS + LTLINK_QUIET_MS + 10);
	CHECK_EQ(ltlink_state(), LTLINK_ON);
	static const uint8_t wire[] = {0xc0, 9, 5, 1, 0, 6, 1, 2, 3, 4, 0xc0, // DDP, 6 bytes long: good
		0xc0, 9, 5, 0x81, 0xc0,       // LLAP's own has no length
		0xc0, 9, 5, 1, 0, 6, 1, 3, 4, 0xc0, // a byte lost
		0xc0, 9, 5, 2, 0, 0xc0};
	memcpy(from_modem + from_n, wire, sizeof wire);
	from_n += sizeof wire;
	run(1);
	CHECK_EQ(ltlink_damaged(), 2);
	uint8_t got[LTLINK_FRAME_MAX];
	CHECK_EQ(ltlink_get(got), 9);
	ltlink_stop();
	modem(true, true);
	CHECK_EQ(ltlink_damaged(), 0);
	ltlink_stop();
}

static void test_refused(void) {
	modem(false, true);
	run(1000);
	CHECK_EQ(ltlink_state(), LTLINK_REFUSED);
	has_mode = true; // the network is there now
	run(LTLINK_RETRY_MS + 1000);
	CHECK_EQ(ltlink_state(), LTLINK_ON);
	modem(true, false);
	run(LTLINK_REPLY_MS + 1000);
	CHECK_EQ(ltlink_state(), LTLINK_SILENT);
	awake = true;
	run(LTLINK_RETRY_MS + 1000);
	CHECK_EQ(ltlink_state(), LTLINK_ON);
	ltlink_stop();
}

int main(void) {
	RUN(test_frames);
	RUN(test_damaged);
	RUN(test_refused);
	return tests_done();
}
