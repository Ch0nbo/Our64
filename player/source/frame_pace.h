/* Our64 player: a game's frame pace, the time its frames take on the N64's
 * RSP and RDP. Our64's graphics core draws a frame well within a VI, so a
 * game whose frames took the N64's RDP two VIs or more, and that waits for
 * its RDP rather than for a VI count of its own, runs too fast: Batman
 * Beyond: Return of the Joker at 60 frames a second where the N64 drew 30
 * (every emulator runs it at double speed; tasvideos.org/10288S caps it at 30
 * "closer to how the game would behave on console" and notes the menus are
 * too fast as well).
 *
 * plugins.c holds a graphics task's end (its interrupts), decoded, until its
 * VIs have passed since the last task ended (pace_held); audio tasks yield
 * the held task as on the N64. Mario Kart 64's split screen (mk64_pace.h)
 * holds each task for gTickSpeed VIs. The frame floor here holds a frame's
 * work for N VIs: one task a frame, so a game that sends several tasks a
 * frame is held once a frame, not once a task.
 *
 * A frame is a new picture at the VI: the VI origin moves to another buffer
 * (the two fields of an interlaced picture are one buffer, a line apart).
 * The swap a game asks for after its task lands only at the next retrace, so
 * its next task can end before it does; which tasks go with which swap is
 * not known when a task ends. What is known is how many tasks the game sends
 * a swap: counted each FLOOR_WINDOW VIs and rounded to whole tasks (a task
 * posted in one window whose swap lands in the next must not count as a
 * frame's part), one task is held in each that many. Batman sends one (600 tasks and 600 new origins in 10 s on the
 * console, 2026-11-22), so each of its tasks is held. A game that never
 * swaps (one buffer) counts one task a frame. Tasks resumed after a yield
 * keep their slot and are not counted again; ZSortBOSS pieces and restarts
 * of a spinning task are resumes (plugins.c gfx_task), not new tasks.
 *
 * Plain C, header only: tests/test_frame_pace.c checks it. */
#pragma once
#include <stdint.h>
#include <string.h>

/* 1 while a task that holds for `vis` VIs waits: fewer than that since the last task ended. */
static inline int pace_held(unsigned vis, unsigned now_vi, unsigned last_end_vi)
{
	return vis && now_vi - last_end_vi < vis;
}

enum {
	FLOOR_WINDOW = 60,     /* VIs counted for each tasks-a-frame reading */
	FLOOR_MIN_SWAPS = 6,   /* fewer swaps in a window: one task a frame */
	FLOOR_MAX_TASKS = 8,   /* the most tasks a frame counted */
	FLOOR_MAX_VIS = 6,     /* the highest floor taken */
};

typedef struct {
	unsigned n;                  /* VIs a frame takes at least; 0: off */
	uint32_t origin;             /* the VI origin at the last VI */
	unsigned vis, swaps, tasks;  /* this window's VIs, new pictures and tasks */
	unsigned last_tasks, last_swaps; /* the last window's */
	unsigned per_frame;          /* tasks a frame, from the last window */
	unsigned acc;                /* tasks since the last one held */
	uint32_t held;               /* tasks given a hold, ever */
} frame_floor;

static inline void floor_start(frame_floor *f, unsigned n)
{
	memset(f, 0, sizeof(*f));
	f->n = n > FLOOR_MAX_VIS ? FLOOR_MAX_VIS : n;
	f->per_frame = 1;
}

/* 1 when VI origins a and b show the same buffer: equal, or an interlaced
 * picture's two fields (VI_STATUS serrate), a line apart. */
static inline int floor_same_buffer(uint32_t a, uint32_t b, uint32_t width, uint32_t status)
{
	if (a == b)
		return 1;
	if (!(status & 0x40))
		return 0;
	const uint32_t line = width * ((status & 3) == 3 ? 4 : 2);
	return a - b == line || b - a == line;
}

/* Each VI, with the VI registers: counts new pictures, and each FLOOR_WINDOW
 * VIs sets the tasks a frame from the window's tasks and swaps. Returns 1
 * when that reading changed. */
static inline int floor_vi(frame_floor *f, uint32_t origin, uint32_t width, uint32_t status)
{
	if (!f->n)
		return 0;
	origin &= 0xFFFFFF;
	if (!f->vis)
		f->tasks = 0; /* the first window starts here */
	else if (!floor_same_buffer(origin, f->origin, width, status))
		f->swaps++;
	f->origin = origin;
	if (++f->vis <= FLOOR_WINDOW) /* the first VI only takes the origin */
		return 0;
	unsigned pf = 1;
	if (f->swaps >= FLOOR_MIN_SWAPS) {
		pf = (f->tasks + f->swaps / 2) / f->swaps;
		if (pf < 1)
			pf = 1;
		if (pf > FLOOR_MAX_TASKS)
			pf = FLOOR_MAX_TASKS;
	}
	const int changed = pf != f->per_frame;
	f->per_frame = pf;
	f->vis = 1;
	f->last_tasks = f->tasks;
	f->last_swaps = f->swaps;
	f->swaps = f->tasks = 0;
	return changed;
}

/* A graphics task posted from the top: the VIs it holds for, n for one task
 * in each frame's worth, 0 for the rest. */
static inline unsigned floor_task(frame_floor *f)
{
	if (!f->n)
		return 0;
	f->tasks++;
	if (++f->acc < f->per_frame)
		return 0;
	f->acc = 0;
	f->held++;
	return f->n;
}
