// The harness's command (harness.h; scripts/harness.sh builds and runs it):
// harness SCRIPT [OUTDIR [FILES]]: run SCRIPT, its pictures to OUTDIR (the
// current directory if not given), its files from FILES (the machine's own).
#include <stdlib.h>

#include "harness.h"

static char *read_file(const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	size_t n = 0, room = 4096;
	char *text = malloc(room + 1);
	for (size_t got; text && (got = fread(text + n, 1, room - n, f)) > 0;) {
		n += got;
		if (n == room) {
			room *= 2;
			char *more = realloc(text, room + 1);
			if (!more) {
				free(text);
			}
			text = more;
		}
	}
	fclose(f);
	if (text) {
		text[n] = '\0';
	}
	return text;
}

int main(int argc, char **argv) {
	if (argc < 2 || argc > 4) {
		fprintf(stderr, "usage: %s SCRIPT [OUTDIR [FILES]]\n", argv[0]);
		return 2;
	}
	char *script = read_file(argv[1]);
	if (!script) {
		perror(argv[1]);
		return 2;
	}
	bool ok = harness_run(script, &(harness_options_t){.name = argv[1], .out = argc > 2 ? argv[2] : ".",
		.files = argc > 3 ? argv[3] : NULL, .print = stdout});
	free(script);
	if (!ok) {
		fprintf(stderr, "%s\n", harness_error());
		harness_print(stderr);
	}
	return ok ? 0 : 1;
}
