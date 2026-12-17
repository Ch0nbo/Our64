/* Our64 player: the Code Generator's memory search (2026-12-16, cheats plan
 * Task 6). Finds the RAM address that holds a value the player can see (lives,
 * health, time) by narrowing the list of addresses step by step while the game
 * is paused. On the console `mem` is Not64's RDRAM (N64 byte order, so a
 * 16-bit value is two big-endian bytes) and `size` is 0x800000 or 0x400000.
 *
 * A search (one per game session):
 * - csearch_init allocates last, prev_last (size bytes each), map and
 *   prev_map (size/8 each): about 18 MB for 8 MB of RAM (D13). size 0, below
 *   8, not a power of two or above 0x800000 returns -1; any allocation that
 *   fails frees what it got and returns -1 with nothing kept ("Not enough
 *   memory to search"). csearch_free is safe on a zeroed or freed struct.
 *   csearch_init on a struct that holds a search leaks it: csearch_free
 *   first.
 * - csearch_start begins again: 8-bit (wide 0) or 16-bit (wide 1, even
 *   addresses only); known 1 keeps the addresses whose value now equals
 *   `value`, known 0 keeps them all (count = size, or size/2 wide). It clears
 *   Undo and the Set it now records.
 * - csearch_step narrows the list: CS_NOW keeps addresses whose value now
 *   equals `value`; CS_UP keeps now > was; CS_DOWN now < was; CS_CHANGED
 *   now != was; CS_SAME now == was. "was" is the value at the last step (or
 *   start), or the value Set it now wrote (D19). `value` is used only by
 *   CS_NOW. 8-bit compares one byte; wide compares the big-endian 16-bit value
 *   at the even address. A value over the size's limit (csearch_limit)
 *   matches nothing; any other `how` does nothing at all. A step first swaps
 *   last/map with prev_last/prev_map (no copy), then writes the new map in
 *   one pass and copies mem into last: two passes over size bytes at most.
 *   It clears the Set it now records.
 * - csearch_undo goes back one step: last, map and count from prev_*, then
 *   nothing more to undo (1 done, 0 nothing to undo). What Set it now wrote
 *   stays, in memory and in the value the next step compares with, and so do
 *   its records ("99 (was 3)"): only a step or a start clears them.
 * - csearch_list gives the addresses still matching, lowest first, at most
 *   max, with the value now and "was": the value at the last step, or for an
 *   address Set it now wrote, the value before the set ("99 (was 3)", D19).
 *   now and was may be NULL.
 * - csearch_set (Set it now) writes `value` into mem (8-bit: its low byte;
 *   wide: big-endian at the even address; an odd address in a wide search, or
 *   one past the end, is ignored), records {addr, value before} in set[] (an
 *   address set again keeps its first "before"; past 50 addresses no record is
 *   kept) and puts `value` into last (and into prev_last while Undo is
 *   possible), so the next step compares with it, Undo or not.
 * - csearch_hint says which no-match message to show when count is 0 (D17):
 *   a known 8-bit value: CSH_LARGE (the game may keep it in 16 bits); a known
 *   16-bit value: CSH_UNKNOWN (try an unknown-value search); a search that
 *   started unknown: CSH_START_OVER.
 * Before csearch_start, step, undo, list and set do nothing (list returns 0). */
#ifndef OUR64_CHEATSEARCH_H
#define OUR64_CHEATSEARCH_H

#include <stdint.h>

#define CSEARCH_MAX_SIZE 0x800000u
#define CSEARCH_SETS 50

enum { CS_NOW, CS_UP, CS_DOWN, CS_CHANGED, CS_SAME };
enum { CSH_LARGE, CSH_UNKNOWN, CSH_START_OVER };      /* which no-match message (D17) */

typedef struct {
	uint32_t size; int wide, known, started, can_undo;
	uint8_t *last, *prev_last;        /* memory at the last step, and at the one before (Undo) */
	uint8_t *map, *prev_map;          /* a bit per byte address still matching: bit addr&7 of map[addr>>3] */
	uint32_t count, prev_count;
	struct { uint32_t addr, was; } set[CSEARCH_SETS]; int nset; /* Set it now: the value before each set, shown as "(was N)" */
} csearch;

int  csearch_init(csearch *s, uint32_t size);          /* 0, or -1: no memory (nothing kept) */
void csearch_free(csearch *s);
void csearch_start(csearch *s, const uint8_t *mem, int wide, int known, uint32_t value);
void csearch_step(csearch *s, const uint8_t *mem, int how, uint32_t value);
int  csearch_undo(csearch *s);                         /* 1 done, 0 nothing to undo (one step back only) */
int  csearch_list(const csearch *s, const uint8_t *mem, uint32_t *addr, uint32_t *now, uint32_t *was, int max); /* by address, lowest first */
void csearch_set(csearch *s, uint8_t *mem, uint32_t addr, uint32_t value); /* writes; the next step compares with value */
int  csearch_hint(const csearch *s);                   /* CSH_ when count is 0 */
uint32_t csearch_limit(const csearch *s);              /* 255 or 65535 */
/* 1: every place still matches: a search started without a value, with no
 * step since (or Undo back to the start). Find a code says so in place of
 * the count (find_search.every, cheats_ui.h); 0 before csearch_start. */
int  csearch_every(const csearch *s);

#endif
