// The Macintosh on the host (mac_host.h), told what to do by its arguments:
//   mac_run ROM [disk ID FILE | blank ID MB | ram MB | small | free MIPS | start]
//     [run SECONDS | shot FILE.ppm | to X Y | click | double | down | up |
//      type TEXT | command KEY | save ID FILE | wav FILE.wav]...
// `wav` records the sound from there on. Files of disks are only read; `save` writes a new one with what the Mac
// wrote. The Mac starts at the first word that needs it, or `start`.

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mac_host.h"

static int fail(const char *what) {
	fprintf(stderr, "mac_run: %s: %s\n", what, strerror(errno));
	return 1;
}

static void click(void) {
	mac_host_button(true);
	mac_host_button(false);
}

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: mac_run ROM WORDS...\n");
		return 2;
	}
	mac_host_defaults();
	if (!mac_host_load_rom(argv[1])) {
		return fail(argv[1]);
	}
	bool started = false;
	for (int i = 2; i < argc; ++i) {
		const char *w = argv[i];
		const char *a = i + 1 < argc ? argv[i + 1] : "";
		const char *b = i + 2 < argc ? argv[i + 2] : "";
		const unsigned id = (unsigned)atoi(a) % MAC_SCSI_IDS;
		if (!started) {
			if (!strcmp(w, "disk")) {
				if (!mac_host_disk(id, b)) {
					return fail(b);
				}
				i += 2;
				continue;
			}
			if (!strcmp(w, "blank")) {
				mac_host_blank(id, (uint32_t)atoi(b) * 2048u);
				i += 2;
				continue;
			}
			if (!strcmp(w, "ram")) {
				mac_host.ram_size = (uint32_t)atoi(a) << 20;
				++i;
				continue;
			}
			if (!strcmp(w, "free")) {
				mac_host_free_running((unsigned)atoi(a));
				++i;
				continue;
			}
			if (!strcmp(w, "small")) {
				mac_host.monitor = MAC_MONITOR_12;
				continue;
			}
			started = true;
			mac_init(&mac_host);
		}
		if (!strcmp(w, "start")) {
			continue;
		}
		if (!strcmp(w, "run")) {
			mac_host_run((uint32_t)(atof(a) * 1000));
			++i;
		} else if (!strcmp(w, "shot")) {
			if (!mac_host_ppm(a)) {
				return fail(a);
			}
			++i;
		} else if (!strcmp(w, "to")) {
			if (!mac_host_mouse_to(atoi(a), atoi(b))) {
				fprintf(stderr, "mac_run: the mouse does not get to %s,%s\n", a, b);
			}
			i += 2;
		} else if (!strcmp(w, "click")) {
			click();
		} else if (!strcmp(w, "double")) {
			click();
			click();
		} else if (!strcmp(w, "down") || !strcmp(w, "up")) {
			mac_host_button(*w == 'd');
		} else if (!strcmp(w, "type")) {
			mac_host_type(a);
			++i;
		} else if (!strcmp(w, "command")) {
			mac_host_key(0xe3, true);
			mac_host_type(a);
			mac_host_key(0xe3, false);
			++i;
		} else if (!strcmp(w, "wav")) {
			if (!mac_host_wav(a)) {
				return fail(a);
			}
			++i;
		} else if (!strcmp(w, "save")) {
			if (!mac_host_save(id, b)) {
				return fail(b);
			}
			i += 2;
		} else {
			fprintf(stderr, "mac_run: what is %s?\n", w);
			return 2;
		}
	}
	if (!mac_host_wav(NULL)) {
		return fail("the WAV");
	}
	fprintf(stderr, "%u ms, %llu instructions%s\n", (unsigned)(mac_host_us() / 1000),
		(unsigned long long)mac_instructions(), mac_halted() ? ", halted" : "");
	return 0;
}
