/* A game's frame floor (player/source/frame_pace.h): how new pictures are
 * told from interlaced fields, the tasks a frame counted from a window, and
 * the pace a floor gives games that send one task a frame or several, with
 * plugins.c's hold (pace_held) run as there. */
#include "frame_pace.h"
#include <stdio.h>
#include <string.h>

static int g_failed, g_run;
#define CHECK(x) do { if (!(x)) { g_failed++; printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)
#define RUN(fn) do { g_run++; int before = g_failed; fn(); if (g_failed == before) printf("  ok   %s\n", #fn); } while (0)

enum { STATUS_16 = 0x3012, STATUS_16_INTERLACED = 0x3052, STATUS_32_INTERLACED = 0x3053 };

/* A game as the N64 runs it: each frame sends `tasks` graphics tasks one
 * after the other (each as soon as the last one's interrupt comes), then asks
 * for a swap, which lands at the next VI, and waits for a retrace before its
 * next frame. The retrace message waits in its queue (one deep) while the
 * game waits for its RDP, as libultra's do: after a held frame the game finds
 * one there and starts at once. `buffers`: 2 double-buffered, 1 one buffer;
 * `interlaced`: each VI shows the other field, a line along. The VI polls
 * the graphics core `polls` times. Returns the frames the game finished in
 * `vis` VIs after a second to settle. */
/* per_task: one task a frame taken whatever the count (a hold on each task). */
typedef struct { unsigned floor, tasks, buffers, interlaced, polls, vis, per_task; } game;

static unsigned play(const game *g, frame_floor *f)
{
	floor_start(f, g->floor);
	unsigned vi = 0, last_end = 0, in_flight = 0, vis_held = 0, done_in_frame = 0;
	unsigned frames = 0, counted_from = 0, retrace = 0, need_retrace = 0, swap_asked = 0, buffer = 0;
	const uint32_t width = 320, base[2] = {0x2D4000, 0x36A000};
	for (unsigned v = 0; v < 60 + g->vis; v++) {
		vi++;
		if (v == 60)
			counted_from = frames;
		if (swap_asked && g->buffers == 2)
			buffer ^= 1;
		swap_asked = 0;
		retrace = 1;
		const uint32_t field = g->interlaced ? (vi & 1) + 1 : 1;
		const uint32_t status = g->interlaced ? STATUS_16_INTERLACED : STATUS_16;
		floor_vi(f, base[buffer] + field * width * 2, width, status);
		if (g->per_task)
			f->per_frame = 1;
		for (unsigned p = 0; p < g->polls; p++) {
			if (in_flight && !pace_held(vis_held, vi, last_end)) {
				in_flight = 0;
				last_end = vi;
				if (++done_in_frame == g->tasks) {
					done_in_frame = 0;
					frames++;
					swap_asked = 1;
					need_retrace = 1;
				}
			}
			if (in_flight)
				continue;
			if (need_retrace) {
				if (!retrace)
					continue;
				retrace = 0;
				need_retrace = 0;
			}
			vis_held = floor_task(f);
			in_flight = 1;
		}
	}
	return frames - counted_from;
}

static void fields_of_one_picture_are_one_buffer(void)
{
	CHECK(floor_same_buffer(0x500, 0x500, 640, STATUS_16));
	CHECK(!floor_same_buffer(0x500, 0xA00, 640, STATUS_16));           /* not interlaced: another buffer */
	CHECK(floor_same_buffer(0x500, 0xA00, 640, STATUS_16_INTERLACED)); /* Batman's 640x480 fields */
	CHECK(floor_same_buffer(0xA00, 0x500, 640, STATUS_16_INTERLACED));
	CHECK(!floor_same_buffer(0x2D4500, 0x36AA00, 640, STATUS_16_INTERLACED));
	CHECK(floor_same_buffer(0x1000, 0x1A00, 640, STATUS_32_INTERLACED)); /* 32-bit: 4 bytes a pixel */
	CHECK(!floor_same_buffer(0x1000, 0x1500, 640, STATUS_32_INTERLACED));
}

static void no_floor_no_hold(void)
{
	frame_floor f;
	floor_start(&f, 0);
	for (int i = 0; i < 100; i++) {
		CHECK(floor_task(&f) == 0);
		CHECK(floor_vi(&f, (uint32_t)i * 0x1000, 320, STATUS_16) == 0);
	}
	CHECK(f.tasks == 0 && f.held == 0);
	/* No floor: the game's own retrace waits pace it, a frame a VI. */
	const game g = {0, 1, 2, 0, 8, 600, 0};
	CHECK(play(&g, &f) == 600);
	floor_start(&f, 9);
	CHECK(f.n == FLOOR_MAX_VIS);
}

static void tasks_a_frame_come_from_the_window(void)
{
	frame_floor f;
	floor_start(&f, 2);
	CHECK(f.per_frame == 1); /* one until a window is counted */
	/* 60 VIs, a swap each, three tasks each */
	for (unsigned v = 0; v <= FLOOR_WINDOW; v++) {
		for (int t = 0; t < 3; t++)
			floor_task(&f);
		floor_vi(&f, v & 1 ? 0x2D4280 : 0x36A280, 320, STATUS_16);
	}
	CHECK(f.per_frame == 3);
	CHECK(f.last_swaps == FLOOR_WINDOW);
	/* Then 60 VIs with no swap (one buffer, or a still picture): back to one. */
	for (unsigned v = 0; v < FLOOR_WINDOW; v++) {
		floor_task(&f);
		floor_vi(&f, 0x2D4280, 320, STATUS_16);
	}
	CHECK(f.per_frame == 1);
}

static void one_held_in_each_frames_worth(void)
{
	frame_floor f;
	floor_start(&f, 2);
	f.per_frame = 3;
	unsigned held = 0;
	for (int i = 0; i < 300; i++)
		held += floor_task(&f) == 2;
	CHECK(held == 100);
	f.per_frame = 1;
	held = 0;
	for (int i = 0; i < 300; i++)
		held += floor_task(&f) == 2;
	CHECK(held == 300);
	/* A window that rounds: 31 tasks to 30 swaps (one posted before its
	 * swap landed in the next window) is one task a frame. */
	floor_start(&f, 2);
	for (unsigned v = 0; v <= FLOOR_WINDOW; v++) {
		if (v % 2 == 0 || v == 1)
			floor_task(&f);
		floor_vi(&f, v / 2 % 2 ? 0x2D4280 : 0x36A280, 320, STATUS_16);
	}
	CHECK(f.last_tasks == 31 && f.last_swaps == 30);
	CHECK(f.per_frame == 1);
}

/* Batman: one task a frame, two buffers: 30 frames a second at floor 2. */
static void one_task_a_frame_halves(void)
{
	frame_floor f;
	const game batman = {2, 1, 2, 0, 8, 600, 0};
	CHECK(play(&batman, &f) == 300);
	CHECK(f.per_frame == 1);
	const game three = {3, 1, 2, 0, 8, 600, 0};
	CHECK(play(&three, &f) == 200);
}

/* A frame is a frame: two or three tasks a frame keep 30 frames a second at
 * floor 2, where a hold on each task would give 15 or 10. */
static void several_tasks_a_frame_held_once(void)
{
	frame_floor f;
	const game two = {2, 2, 2, 0, 8, 600, 0};
	const unsigned a = play(&two, &f);
	CHECK(a >= 298 && a <= 300);
	CHECK(f.per_frame == 2);
	const game three = {2, 3, 2, 0, 8, 600, 0};
	const unsigned b = play(&three, &f);
	CHECK(b >= 298 && b <= 300);
	/* A hold on each task: two tasks a frame halve again, 15 a second. */
	const game per_task = {2, 2, 2, 0, 8, 600, 1};
	CHECK(play(&per_task, &f) == 150);
}

/* One buffer (no swap ever) and an interlaced one: each task is a frame. */
static void no_swaps_one_task_a_frame(void)
{
	frame_floor f;
	const game single = {2, 1, 1, 0, 8, 600, 0};
	CHECK(play(&single, &f) == 300);
	CHECK(f.per_frame == 1);
	const game fields = {2, 1, 1, 1, 8, 600, 0};
	CHECK(play(&fields, &f) == 300);
	CHECK(f.per_frame == 1);
	CHECK(f.last_swaps == 0);
}

int main(void)
{
	RUN(fields_of_one_picture_are_one_buffer);
	RUN(no_floor_no_hold);
	RUN(tasks_a_frame_come_from_the_window);
	RUN(one_held_in_each_frames_worth);
	RUN(one_task_a_frame_halves);
	RUN(several_tasks_a_frame_held_once);
	RUN(no_swaps_one_task_a_frame);
	printf("%d of %d failed\n", g_failed, g_run);
	return g_failed != 0;
}
