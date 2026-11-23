/* Mario Kart 64's split-screen frame pace (player/source/mk64_pace.h): the
 * build found by its code, the VIs a frame holds for, and the pace a hold
 * gives a game that posts its next task as soon as the last one ends. */
#include "mk64_pace.h"
#include <stdio.h>
#include <string.h>

static int g_failed, g_run;
#define CHECK(x) do { if (!(x)) { g_failed++; printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)
#define RUN(fn) do { g_run++; int before = g_failed; fn(); if (g_failed == before) printf("  ok   %s\n", #fn); } while (0)

/* The game's memory: 8 MB of words at KSEG0. */
static uint32_t g_mem[0x800000 / 4];
static uint32_t rd(uint32_t a, void *ctx) { (void)ctx; return g_mem[(a & 0x7FFFFC) / 4]; }
static void wr(uint32_t a, uint32_t w) { g_mem[(a & 0x7FFFFC) / 4] = w; }

static uint32_t lui(int rt, uint32_t addr) { return 0x0Fu << 26 | (uint32_t)rt << 16 | ((addr + 0x8000) >> 16); }
static uint32_t lw(int rt, int base, uint32_t addr) { return 0x23u << 26 | (uint32_t)base << 21 | (uint32_t)rt << 16 | (addr & 0xFFFF); }

/* The build's two reads, as its compiler wrote them (r11 for gTickSpeed, r14 for gGamestate). */
static void put_build(int i)
{
	memset(g_mem, 0, sizeof(g_mem));
	const mk64_build *b = &k_mk64_builds[i];
	wr(b->loop_lui, lui(11, b->tick));
	wr(b->loop_lw, lw(11, 11, b->tick));
	wr(b->state_lui, lui(14, b->state));
	wr(b->state_lw, lw(14, 14, b->state));
}

static void each_build_is_found_by_its_code(void)
{
	for (int i = 0; i < MK64_BUILDS; i++) {
		put_build(i);
		CHECK(mk64_find(rd, NULL) == i);
	}
}

static void other_code_is_no_build(void)
{
	memset(g_mem, 0, sizeof(g_mem));
	CHECK(mk64_find(rd, NULL) == -1);
	/* Amped Up: the same loop, its count read from 0x80150214 */
	put_build(0);
	wr(k_mk64_builds[0].loop_lw, lw(11, 11, 0x80150214));
	CHECK(mk64_find(rd, NULL) == -1);
	/* the lw on another register than the lui's */
	put_build(0);
	wr(k_mk64_builds[0].loop_lw, lw(11, 12, k_mk64_builds[0].tick));
	CHECK(mk64_find(rd, NULL) == -1);
	/* gGamestate's read moved */
	put_build(0);
	wr(k_mk64_builds[0].state_lw, lw(14, 14, k_mk64_builds[0].state + 4));
	CHECK(mk64_find(rd, NULL) == -1);
}

/* Japan's gTickSpeed (0x8014DB04) has a low half with its sign bit set: the lui's half is one up. */
static void a_negative_low_half_is_read_right(void)
{
	CHECK(lui(11, 0x8014DB04) == (0x0Fu << 26 | 11u << 16 | 0x8015));
	put_build(3);
	CHECK(mk64_find(rd, NULL) == 3);
}

static void only_3_and_4_in_a_race_hold(void)
{
	put_build(0);
	const mk64_build *b = &k_mk64_builds[0];
	wr(b->state, MK64_RACING);
	const struct { uint32_t tick; unsigned vis; } t[] = { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 3, 3 }, { 4, 4 }, { 5, 0 }, { 0xFFFFFFFF, 0 } };
	for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
		wr(b->tick, t[i].tick);
		CHECK(mk64_frame_vis(rd, NULL, 0) == t[i].vis);
	}
	/* gTickSpeed keeps its last race's value in the menus */
	wr(b->tick, 3);
	const uint32_t not_racing[] = { 0, 1, 2, 3, 5, 9, 0xFFFF };
	for (unsigned i = 0; i < sizeof(not_racing) / sizeof(not_racing[0]); i++) {
		wr(b->state, not_racing[i]);
		CHECK(mk64_frame_vis(rd, NULL, 0) == 0);
	}
	wr(b->state, MK64_RACING);
	CHECK(mk64_frame_vis(rd, NULL, -1) == 0);
	CHECK(mk64_frame_vis(rd, NULL, MK64_BUILDS) == 0);
}

/* The game's loop: it posts a frame's task when the last one ends, its
 * decoder done within the VI; a task is checked every 1/32 VI. Returns the
 * VIs between the last two ends. */
static unsigned pace(unsigned vis)
{
	unsigned last_end = 0, before = 0, ends = 0;
	for (unsigned poll = 1; poll < 32 * 60 && ends < 10; poll++) {
		const unsigned vi = poll / 32;
		if (!mk64_held(vis, vi, last_end)) {
			before = last_end;
			last_end = vi;
			ends++;
		}
	}
	return last_end - before;
}

static void frames_take_their_vis(void)
{
	CHECK(pace(3) == 3); /* 4P: 20 frames a second */
	CHECK(pace(4) == 4); /* 4P on DK's Jungle Parkway: 15 */
	CHECK(pace(0) == 0); /* no hold: every poll ends a task, the game's own VI waits pace it */
}

static void the_vi_count_wraps(void)
{
	CHECK(mk64_held(3, 1, 0xFFFFFFFF));  /* 2 VIs after the end */
	CHECK(!mk64_held(3, 2, 0xFFFFFFFF)); /* 3 */
	CHECK(!mk64_held(0, 0, 0));
}

int main(void)
{
	RUN(each_build_is_found_by_its_code);
	RUN(other_code_is_no_build);
	RUN(a_negative_low_half_is_read_right);
	RUN(only_3_and_4_in_a_race_hold);
	RUN(frames_take_their_vis);
	RUN(the_vi_count_wraps);
	printf("%d of %d failed\n", g_failed, g_run);
	return g_failed != 0;
}
