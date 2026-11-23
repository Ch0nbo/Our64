/* Our64 player: Mario Kart 64's split-screen frame pace. Each race frame
 * runs the game's logic gTickSpeed times (the mk64 decompilation's
 * race_logic_loop, src/main.c): 2 in 1P and 2P, 3 in 2P on DK's Jungle
 * Parkway, 2 or 3 in 3P (3 on Bowser's Castle, Moo Moo Farm, Skyscraper and
 * DK's Jungle Parkway), 3 in 4P (2 on Block Fort, Double Deck and Big Donut,
 * 4 on DK's Jungle Parkway). On the N64 the RDP takes that many VIs to draw
 * such a frame; the game itself waits for only two (display_and_vsync). With
 * Our64's graphics core done well within a VI, 4P ran 30 frames a second of 3
 * ticks each: the race at 1.5 times its speed (Zach on the console,
 * 2026-11-22). plugins.c holds such a frame's graphics task, decoded, in
 * flight until gTickSpeed VIs have passed since the last one's end: the game
 * then waits for its RDP as on the N64 (its audio tasks yield the held task,
 * as there).
 *
 * The addresses, per build, read from each retail ROM's code: race_logic_loop's
 * 1P loop reads gTickSpeed (lui + lw), game_state_handler reads gGamestate
 * (lui + lw). Both reads are checked in the game's memory before a hold, so a
 * hack whose code moved (Mario Kart 64 Amped Up's loop counts another word)
 * gets none. Pokemon Kart 64 (v1.2) has USA's code there. Plain C, header
 * only: tests/test_mk64_pace.c checks it. */
#pragma once
#include <stdint.h>

typedef struct {
	const char *build;
	uint32_t loop_lui, loop_lw;   /* race_logic_loop: the 1P loop's read of gTickSpeed */
	uint32_t state_lui, state_lw; /* game_state_handler: its read of gGamestate */
	uint32_t tick, state;         /* gTickSpeed, gGamestate */
} mk64_build;

static const mk64_build k_mk64_builds[] = {
	{ "USA", 0x80001518, 0x80001524, 0x80001ECC, 0x80001ED0, 0x80150114, 0x800DC50C },
	{ "Europe", 0x800014F8, 0x80001504, 0x80001EAC, 0x80001EB0, 0x80150254, 0x800DC59C },
	{ "Europe Rev 1", 0x800014F8, 0x80001504, 0x80001EAC, 0x80001EB0, 0x80150174, 0x800DC52C },
	{ "Japan", 0x800014F8, 0x80001504, 0x80001EAC, 0x80001EB0, 0x8014DB04, 0x800DCDDC },
	{ "Japan Rev 1", 0x800014F8, 0x80001504, 0x80001EAC, 0x80001EB0, 0x8014C8EC, 0x800DBD1C },
};
enum { MK64_BUILDS = sizeof(k_mk64_builds) / sizeof(k_mk64_builds[0]) };
enum { MK64_RACING = 4 }; /* gGamestate in a race (defines.h RACING) */

/* Reads the game's memory: a 32-bit word at a KSEG0 address. */
typedef uint32_t (*mk64_read32)(uint32_t addr, void *ctx);

/* 1 when the words at lui_at and lw_at are "lui rX, hi(addr)" and "lw rY, lo(addr)(rX)". */
static inline int mk64_reads(mk64_read32 rd, void *ctx, uint32_t lui_at, uint32_t lw_at, uint32_t addr)
{
	const uint32_t lui = rd(lui_at, ctx), lw = rd(lw_at, ctx);
	return lui >> 26 == 0x0F && (lui & 0xFFFF) == ((addr + 0x8000) >> 16) && lw >> 26 == 0x23 &&
	       (lw & 0xFFFF) == (addr & 0xFFFF) && ((lw >> 21) & 31) == ((lui >> 16) & 31);
}

/* The build whose code is in memory, -1 for none. */
static inline int mk64_find(mk64_read32 rd, void *ctx)
{
	for (int i = 0; i < MK64_BUILDS; i++) {
		const mk64_build *b = &k_mk64_builds[i];
		if (mk64_reads(rd, ctx, b->loop_lui, b->loop_lw, b->tick) &&
		    mk64_reads(rd, ctx, b->state_lui, b->state_lw, b->state))
			return i;
	}
	return -1;
}

/* VIs the frame being sent to the RSP takes on the N64: gTickSpeed in a race
 * when it is 3 or 4; 0 (no hold) otherwise. 2 is the game's own pace (it
 * waits for two VIs), and any other value is not a tick count. */
static inline unsigned mk64_frame_vis(mk64_read32 rd, void *ctx, int build)
{
	if (build < 0 || build >= MK64_BUILDS)
		return 0;
	const mk64_build *b = &k_mk64_builds[build];
	if (rd(b->state, ctx) != MK64_RACING)
		return 0;
	const uint32_t tick = rd(b->tick, ctx);
	return tick == 3 || tick == 4 ? tick : 0;
}

/* 1 while a task of a frame that takes `vis` VIs waits: fewer than that since the last task ended. */
static inline int mk64_held(unsigned vis, unsigned now_vi, unsigned last_end_vi)
{
	return vis && now_vi - last_end_vi < vis;
}
