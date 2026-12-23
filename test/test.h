#ifndef TEST_H
#define TEST_H

// Minimal test harness: CHECK records a failure and carries on; tests_done()
// reports and returns the process exit code. TEST_ONLY (environment), a
// comma-separated list, runs only the tests whose names contain one of its
// words (TEST_ONLY=mpm ./test_machine), or, a word starting with '=', the
// one so named (TEST_ONLY==test_install). TEST_LIST=1 prints the names
// instead of running them. TEST_SHARD=I/N runs every Nth test from the Ith
// (from 1), for ctest to run a slow program's tests in parallel (SPLIT_
// in test/CMakeLists.txt). Every test sets up what it needs: it passes
// alone (test/test_alone.sh runs each so, bd 55t).

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int test_failures;

#define CHECK(cond) do { \
	if (!(cond)) { \
		fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
		++test_failures; \
	} \
} while (0)

#define CHECK_EQ(a, b) do { \
	long long a_ = (long long)(a), b_ = (long long)(b); \
	if (a_ != b_) { \
		fprintf(stderr, "%s:%d: CHECK_EQ failed: %s == %s (%lld != %lld)\n", \
			__FILE__, __LINE__, #a, #b, a_, b_); \
		++test_failures; \
	} \
} while (0)

static inline bool test_wanted(const char *name) {
	const char *only = getenv("TEST_ONLY");
	if (!only || !*only) {
		return true;
	}
	for (const char *w = only; *w;) {
		size_t n = strcspn(w, ",");
		if (*w == '=') {
			if (n - 1 == strlen(name) && strncmp(name, w + 1, n - 1) == 0) {
				return true;
			}
		} else {
			for (const char *p = name; n && *p; ++p) {
				if (strncmp(p, w, n) == 0) {
					return true;
				}
			}
		}
		w += n + (w[n] == ',');
	}
	return false;
}

static inline bool test_harness_list(const char *name) {
	const char *list = getenv("TEST_LIST");
	if (list && *list && strcmp(list, "0") != 0) {
		printf("test: %s\n", name);
		return true;
	}
	return false;
}

// Is the program's next test in TEST_SHARD's part?
static inline bool test_in_shard(void) {
	static unsigned next;
	const unsigned at = next++;
	const char *shard = getenv("TEST_SHARD");
	unsigned i, n;
	if (!shard || !*shard) {
		return true;
	}
	if (sscanf(shard, "%u/%u", &i, &n) != 2 || !i || i > n) {
		fprintf(stderr, "TEST_SHARD=%s: not I/N\n", shard);
		exit(2);
	}
	return at % n == i - 1;
}

#define RUN(test) do { \
	if (!test_harness_list(#test) && test_in_shard() && test_wanted(#test)) { \
		int before_ = test_failures; \
		test(); \
		printf("%s %s\n", test_failures == before_ ? "ok  " : "FAIL", #test); \
	} \
} while (0)

static inline int tests_done(void) {
	if (test_failures) {
		fprintf(stderr, "%d check(s) failed\n", test_failures);
	}
	return test_failures ? 1 : 0;
}

#endif
