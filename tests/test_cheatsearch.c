/* cheatsearch.c: the Code Generator's memory search, on a 4 KB buffer. */
#include "cheatsearch.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* cheatsearch.c's CSEARCH_MALLOC and CSEARCH_FREE (tests/Makefile): call
 * fail_at fails; live counts what is still held. */
static int calls, fail_at, live;
void *test_malloc(size_t n);
void test_free(void *p);
void *test_malloc(size_t n)
{
	if (fail_at && ++calls == fail_at)
		return NULL;
	void *p = malloc(n);
	if (p)
		live++;
	return p;
}
void test_free(void *p)
{
	if (p)
		live--;
	free(p);
}

#define SIZE 4096u
static uint8_t mem[SIZE];

/* values 0x80..0xBF everywhere: no 3, 77, 98 or 99, and no 0x1234 */
static void fill(void)
{
	for (uint32_t i = 0; i < SIZE; i++)
		mem[i] = (uint8_t)(0x80 | (i & 0x3F));
}

static int has(const csearch *s, uint32_t a)
{
	return (s->map[a >> 3] >> (a & 7)) & 1;
}

int main(void)
{
	csearch s, z;
	uint32_t addr[128], now[128], was[128];

	/* init: an impossible size returns -1 and keeps nothing */
	const uint32_t bad[] = { 0, 3000, 4, 0x1000000, 0x800001, 0xFFFFFFFFu };
	for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
		memset(&s, 0x5A, sizeof s);
		assert(csearch_init(&s, bad[i]) == -1);
		assert(!s.last && !s.prev_last && !s.map && !s.prev_map && live == 0);
	}
	/* each of the four allocations failing in turn: -1, nothing held */
	for (fail_at = 1; fail_at <= 4; fail_at++) {
		calls = 0;
		assert(csearch_init(&s, SIZE) == -1);
		assert(!s.last && !s.prev_last && !s.map && !s.prev_map && live == 0);
	}
	fail_at = 0;
	assert(csearch_init(&s, 0x800000) == 0 && live == 4);
	csearch_free(&s);
	assert(live == 0 && !s.last && !s.map);
	csearch_free(&s); /* twice: safe */
	memset(&z, 0, sizeof z);
	csearch_free(&z); /* zeroed: safe */
	assert(live == 0);

	assert(csearch_init(&s, SIZE) == 0 && s.size == SIZE);

	/* before csearch_start: nothing happens */
	fill();
	csearch_step(&s, mem, CS_SAME, 0);
	assert(!s.started && s.count == 0);
	assert(csearch_undo(&s) == 0);
	assert(csearch_list(&s, mem, addr, now, was, 50) == 0);
	csearch_set(&s, mem, 5, 99);
	assert(mem[5] == 0x85 && s.nset == 0);

	/* a known start finds exactly the planted bytes */
	fill();
	mem[5] = 77; mem[100] = 77; mem[4000] = 77; mem[SIZE - 1] = 77;
	csearch_start(&s, mem, 0, 1, 77);
	assert(s.started && s.count == 4 && !s.can_undo);
	assert(csearch_list(&s, mem, addr, now, was, 50) == 4);
	assert(addr[0] == 5 && addr[1] == 100 && addr[2] == 4000 && addr[3] == SIZE - 1);
	mem[SIZE - 1] = 76; /* the last byte steps too */
	csearch_step(&s, mem, CS_DOWN, 0);
	assert(s.count == 1 && has(&s, SIZE - 1));
	assert(now[0] == 77 && was[0] == 77);
	/* a value over 255 in an 8-bit search matches nothing */
	csearch_start(&s, mem, 0, 1, 77 + 256);
	assert(s.count == 0);

	/* unknown start matches everything */
	fill();
	csearch_start(&s, mem, 0, 0, 0);
	assert(s.count == SIZE);
	for (uint32_t a = 0; a < SIZE; a++)
		assert(has(&s, a));

	/* changed / up / down / same / now filter as named */
	mem[10]++; mem[20]--; mem[30] += 2;
	csearch_step(&s, mem, CS_CHANGED, 0);
	assert(s.count == 3 && has(&s, 10) && has(&s, 20) && has(&s, 30) && s.can_undo);
	uint8_t saved_map[SIZE / 8];
	memcpy(saved_map, s.map, sizeof saved_map);
	mem[10]++; mem[20]++; /* 30 stays */
	csearch_step(&s, mem, CS_UP, 0);
	assert(s.count == 2 && has(&s, 10) && has(&s, 20) && !has(&s, 30));
	/* undo restores count and map once; a second undo returns 0 */
	assert(csearch_undo(&s) == 1);
	assert(s.count == 3 && !memcmp(s.map, saved_map, sizeof saved_map) && !s.can_undo);
	assert(csearch_undo(&s) == 0 && s.count == 3);
	/* the step again from the restored state, with last as it was */
	csearch_step(&s, mem, CS_SAME, 0);
	assert(s.count == 1 && has(&s, 30));
	assert(csearch_undo(&s) == 1 && s.count == 3);
	mem[10] -= 5;
	csearch_step(&s, mem, CS_DOWN, 0);
	assert(s.count == 1 && has(&s, 10));
	assert(csearch_list(&s, mem, addr, now, was, 50) == 1);
	assert(addr[0] == 10 && now[0] == 0x87 && was[0] == 0x87); /* was: memory at this step */
	mem[10] = 0x86; /* the game runs on: "134 (was 135)" */
	assert(csearch_list(&s, mem, addr, now, was, 50) == 1 && now[0] == 0x86 && was[0] == 0x87);
	mem[10] = 0x87;
	assert(csearch_undo(&s) == 1);
	csearch_step(&s, mem, CS_NOW, mem[30]);
	assert(s.count == 1 && has(&s, 30));

	/* an unknown step does nothing: no swap, no undo, records kept */
	fill();
	mem[5] = 77;
	csearch_start(&s, mem, 0, 1, 77);
	csearch_set(&s, mem, 5, 78);
	memcpy(saved_map, s.map, sizeof saved_map);
	const uint8_t *keep_last = s.last;
	csearch_step(&s, mem, 5, 0);
	csearch_step(&s, mem, -1, 0);
	assert(s.count == 1 && !s.can_undo && s.nset == 1 && s.last == keep_last);
	assert(!memcmp(s.map, saved_map, sizeof saved_map));

	/* same on an unknown start keeps everything that did not change */
	fill();
	csearch_start(&s, mem, 0, 0, 0);
	mem[7] = 1; mem[8] = 2;
	csearch_step(&s, mem, CS_SAME, 0);
	assert(s.count == SIZE - 2 && !has(&s, 7) && !has(&s, 8) && has(&s, 9));
	csearch_step(&s, mem, CS_UP, 0);
	assert(s.count == 0);

	/* wide: even addresses only, big-endian values */
	fill();
	csearch_start(&s, mem, 1, 0, 0);
	assert(s.count == SIZE / 2);
	for (uint32_t a = 0; a < SIZE; a++)
		assert(has(&s, a) == !(a & 1));
	assert(csearch_list(&s, mem, addr, now, was, 3) == 3);
	assert(addr[0] == 0 && addr[1] == 2 && addr[2] == 4 && now[1] == 0x8283);
	mem[0x100] = 0x12; mem[0x101] = 0x34;  /* even: found */
	mem[0x201] = 0x12; mem[0x202] = 0x34;  /* odd: not */
	mem[0x300] = 0x34; mem[0x301] = 0x12;  /* little-endian: not */
	mem[SIZE - 2] = 0x12; mem[SIZE - 1] = 0x34;  /* the last even address: found */
	csearch_start(&s, mem, 1, 1, 0x1234);
	assert(s.count == 2 && has(&s, 0x100) && has(&s, SIZE - 2));
	assert(csearch_list(&s, mem, addr, now, was, 50) == 2 && addr[1] == SIZE - 2 && now[1] == 0x1234);
	mem[SIZE - 1] = 0x33;
	csearch_step(&s, mem, CS_DOWN, 0);
	assert(s.count == 1 && has(&s, SIZE - 2));
	mem[SIZE - 2] = 0x80; mem[SIZE - 1] = 0xBF;
	csearch_start(&s, mem, 1, 1, 0x1234);
	assert(s.count == 1 && has(&s, 0x100));
	mem[0x101] = 0x35;
	csearch_step(&s, mem, CS_UP, 0);
	assert(s.count == 1);
	assert(csearch_list(&s, mem, addr, now, was, 50) == 1);
	assert(addr[0] == 0x100 && now[0] == 0x1235 && was[0] == 0x1235);
	assert(csearch_undo(&s) == 1);
	assert(csearch_list(&s, mem, addr, now, was, 50) == 1 && now[0] == 0x1235 && was[0] == 0x1234);
	/* a wide step sees a change in either byte */
	csearch_start(&s, mem, 1, 0, 0);
	mem[0x101] = 0x36; mem[0x400] = 0x7F;
	csearch_step(&s, mem, CS_CHANGED, 0);
	assert(s.count == 2 && has(&s, 0x100) && has(&s, 0x400));
	csearch_step(&s, mem, CS_SAME, 0);
	assert(s.count == 2);

	/* list: sorted, capped at max */
	fill();
	csearch_start(&s, mem, 0, 0, 0);
	assert(csearch_list(&s, mem, addr, now, was, 50) == 50);
	for (int i = 0; i < 50; i++)
		assert(addr[i] == (uint32_t)i && now[i] == mem[i] && was[i] == mem[i]);
	assert(csearch_list(&s, mem, addr, NULL, NULL, 5) == 5 && addr[4] == 4);
	assert(csearch_list(&s, mem, addr, now, was, 0) == 0);
	mem[3000] = 1; mem[17] = 1; mem[2] = 1;
	csearch_step(&s, mem, CS_CHANGED, 0);
	assert(csearch_list(&s, mem, addr, now, was, 2) == 2 && addr[0] == 2 && addr[1] == 17);
	assert(csearch_list(&s, mem, addr, now, was, 50) == 3 && addr[2] == 3000);

	/* Set it now: 3 -> 99 shows "99 (was 3)"; memory 98 then CS_DOWN keeps it
	 * (compared with 99, not 3) */
	fill();
	mem[0x40] = 3;
	csearch_start(&s, mem, 0, 1, 3);
	assert(s.count == 1);
	csearch_set(&s, mem, 0x40, 99);
	assert(mem[0x40] == 99 && s.nset == 1);
	assert(csearch_list(&s, mem, addr, now, was, 50) == 1);
	assert(addr[0] == 0x40 && now[0] == 99 && was[0] == 3);
	mem[0x40] = 98;
	csearch_step(&s, mem, CS_DOWN, 0);
	assert(s.count == 1 && has(&s, 0x40) && s.nset == 0);
	assert(csearch_list(&s, mem, addr, now, was, 50) == 1 && now[0] == 98 && was[0] == 98);
	/* compared with 99, not 3: CS_UP drops it */
	assert(csearch_undo(&s) == 1);
	csearch_step(&s, mem, CS_UP, 0);
	assert(s.count == 0);
	/* set again keeps the first "before"; 8-bit writes the low byte */
	csearch_start(&s, mem, 0, 1, 98);
	csearch_set(&s, mem, 0x40, 50);
	csearch_set(&s, mem, 0x40, 0x1FF);
	assert(mem[0x40] == 0xFF && s.nset == 1 && s.set[0].was == 98);
	assert(csearch_list(&s, mem, addr, now, was, 50) == 1 && now[0] == 0xFF && was[0] == 98);
	/* Set it now, then Undo: the record stays ("99 (was 3)") and the next
	 * step still compares with 99 */
	fill();
	mem[0x40] = 5;
	csearch_start(&s, mem, 0, 0, 0);
	mem[0x40] = 3;
	csearch_step(&s, mem, CS_DOWN, 0);
	assert(s.count == 1 && has(&s, 0x40));
	csearch_set(&s, mem, 0x40, 99);
	assert(csearch_undo(&s) == 1 && s.nset == 1 && mem[0x40] == 99);
	assert(s.count == SIZE && csearch_list(&s, mem, addr, now, was, 0x41) == 0x41);
	assert(addr[0x40] == 0x40 && now[0x40] == 99 && was[0x40] == 3 && was[0x3F] == mem[0x3F]);
	mem[0x40] = 98;
	csearch_step(&s, mem, CS_DOWN, 0);
	assert(s.count == 1 && has(&s, 0x40) && s.nset == 0);
	/* wide too: both bytes */
	fill();
	csearch_start(&s, mem, 1, 0, 0);
	mem[0x81] = 0x70;
	csearch_step(&s, mem, CS_CHANGED, 0);
	csearch_set(&s, mem, 0x80, 0x1234);
	assert(csearch_undo(&s) == 1);
	mem[0x81] = 0x33;
	csearch_step(&s, mem, CS_DOWN, 0);
	assert(s.count == 1 && has(&s, 0x80));
	/* a set after Undo (nothing to undo) writes last only */
	csearch_set(&s, mem, 0x80, 0x1000);
	assert(csearch_undo(&s) == 1 && csearch_undo(&s) == 0);
	csearch_set(&s, mem, 0x80, 0x2000);
	csearch_step(&s, mem, CS_UP, 0);
	assert(s.count == 0);
	/* past 50 addresses: written, not recorded; start clears the records */
	fill();
	csearch_start(&s, mem, 0, 0, 0);
	for (uint32_t a = 0; a < 51; a++)
		csearch_set(&s, mem, a, 7);
	assert(s.nset == 50 && mem[50] == 7 && s.set[49].addr == 49);
	csearch_set(&s, mem, SIZE, 7);  /* past the end: ignored */
	assert(s.nset == 50);
	csearch_start(&s, mem, 0, 0, 0);
	assert(s.nset == 0);
	/* wide: big-endian at the even address; an odd one ignored */
	fill();
	csearch_start(&s, mem, 1, 0, 0);
	csearch_set(&s, mem, 0x80, 0x1234);
	assert(mem[0x80] == 0x12 && mem[0x81] == 0x34 && s.nset == 1 && s.set[0].was == 0x8081);
	csearch_set(&s, mem, 0x83, 0x5678);
	assert(mem[0x83] == 0x83 && mem[0x84] == 0x84 && s.nset == 1);
	csearch_set(&s, mem, SIZE - 1, 1);
	assert(mem[SIZE - 1] == 0xBF && s.nset == 1);
	csearch_step(&s, mem, CS_SAME, 0);
	assert(s.count == SIZE / 2); /* the next step compares with 0x1234 */

	/* every place matches: an unknown start until a step; back after Undo to the start */
	fill();
	memset(&z, 0, sizeof z);
	assert(!csearch_every(&z)); /* no search */
	csearch_start(&s, mem, 0, 0, 0);
	assert(csearch_every(&s));
	csearch_start(&s, mem, 1, 0, 0);
	assert(csearch_every(&s) && s.count == SIZE / 2);
	csearch_step(&s, mem, CS_SAME, 0); /* removes nothing, but a step was taken */
	assert(s.count == SIZE / 2 && !csearch_every(&s));
	assert(csearch_undo(&s) == 1 && csearch_every(&s));
	mem[2]++;
	csearch_step(&s, mem, CS_SAME, 0);
	csearch_step(&s, mem, CS_SAME, 0);
	assert(csearch_undo(&s) == 1 && s.count < SIZE / 2 && !csearch_every(&s));
	csearch_start(&s, mem, 0, 1, mem[0]); /* a known start */
	assert(!csearch_every(&s));

	/* hints and limits */
	fill();
	csearch_start(&s, mem, 0, 1, 200);
	assert(s.count == 0 && csearch_hint(&s) == CSH_LARGE && csearch_limit(&s) == 255);
	csearch_start(&s, mem, 1, 1, 60000);
	assert(s.count == 0 && csearch_hint(&s) == CSH_UNKNOWN && csearch_limit(&s) == 65535);
	csearch_start(&s, mem, 0, 0, 0);
	mem[1]++;
	csearch_step(&s, mem, CS_SAME, 0);
	csearch_step(&s, mem, CS_CHANGED, 0);
	assert(s.count == 0 && csearch_hint(&s) == CSH_START_OVER);
	csearch_start(&s, mem, 1, 0, 0);
	csearch_step(&s, mem, CS_NOW, 0x10000);
	assert(s.count == 0 && csearch_hint(&s) == CSH_START_OVER);

	csearch_free(&s);
	assert(live == 0);
	printf("test_cheatsearch: 0 failed\n");
	return 0;
}
