/* Our64 player: the Code Generator's memory search. See cheatsearch.h. */
#include "cheatsearch.h"
#include <stdlib.h>
#include <string.h>

/* The PC test builds with its own allocator (tests/Makefile): one that fails
 * when asked to and counts what is held. */
#ifdef CSEARCH_MALLOC
void *CSEARCH_MALLOC(size_t n);
void CSEARCH_FREE(void *p);
#else
#define CSEARCH_MALLOC malloc
#define CSEARCH_FREE free
#endif

int csearch_init(csearch *s, uint32_t size)
{
	memset(s, 0, sizeof *s);
	if (size < 8 || (size & (size - 1)) || size > CSEARCH_MAX_SIZE)
		return -1;
	s->last = CSEARCH_MALLOC(size);
	s->prev_last = s->last ? CSEARCH_MALLOC(size) : NULL;
	s->map = s->prev_last ? CSEARCH_MALLOC(size / 8) : NULL;
	s->prev_map = s->map ? CSEARCH_MALLOC(size / 8) : NULL;
	if (!s->prev_map) {
		csearch_free(s);
		return -1;
	}
	s->size = size;
	return 0;
}

void csearch_free(csearch *s)
{
	CSEARCH_FREE(s->last);
	CSEARCH_FREE(s->prev_last);
	CSEARCH_FREE(s->map);
	CSEARCH_FREE(s->prev_map);
	memset(s, 0, sizeof *s);
}

static uint32_t limit(int wide)
{
	return wide ? 0xFFFFu : 0xFFu;
}

void csearch_start(csearch *s, const uint8_t *mem, int wide, int known, uint32_t value)
{
	if (!s->last)
		return;
	uint32_t n = s->size / 8;
	s->wide = !!wide;
	s->known = !!known;
	s->started = 1;
	s->can_undo = 0;
	s->nset = 0;
	s->prev_count = 0;
	memset(s->map, wide ? 0x55 : 0xFF, n);
	if (!known) {
		memcpy(s->last, mem, s->size);
		s->count = wide ? s->size / 2 : s->size;
		return;
	}
	/* a known value: a CS_NOW step from the full map (it copies mem into last) */
	csearch_step(s, mem, CS_NOW, value);
	s->can_undo = 0;
}

/* Bits set in each byte value. */
static const uint8_t pop8[256] = {
#define B2(n) n, n + 1, n + 1, n + 2
#define B4(n) B2(n), B2(n + 1), B2(n + 1), B2(n + 2)
#define B6(n) B4(n), B4(n + 1), B4(n + 1), B4(n + 2)
	B6(0), B6(1), B6(1), B6(2)
#undef B2
#undef B4
#undef B6
};

/* The new map from prev_map, comparing mem with prev_last (a whole copy, so
 * every byte of a block can be read) at each block of 8 addresses with one
 * still matching. A = the value now, B = the value at the last step (unused
 * by CS_NOW: the compiler drops its load there). Every address in the block
 * is compared without a branch, then the result masked with the old map. */
#define NARROW(COND) \
	for (uint32_t i = 0; i < n; i++) { \
		uint32_t m = pm[i], r = 0; \
		if (m) { \
			const uint8_t *a8 = mem + i * 8, *b8 = old + i * 8; \
			for (uint32_t k = 0; k < 8; k++) { \
				uint32_t A = a8[k], B = b8[k]; \
				(void)B; \
				r |= (uint32_t)(COND) << k; \
			} \
			r &= m; \
			cnt += pop8[r]; \
		} \
		nm[i] = (uint8_t)r; \
	}
#define WIDE(COND) \
	for (uint32_t i = 0; i < n; i++) { \
		uint32_t m = pm[i], r = 0; \
		if (m) { \
			const uint8_t *a8 = mem + i * 8, *b8 = old + i * 8; \
			for (uint32_t k = 0; k < 8; k += 2) { \
				uint32_t A = (uint32_t)a8[k] << 8 | a8[k + 1]; \
				uint32_t B = (uint32_t)b8[k] << 8 | b8[k + 1]; \
				(void)B; \
				r |= (uint32_t)(COND) << k; \
			} \
			r &= m; \
			cnt += pop8[r]; \
		} \
		nm[i] = (uint8_t)r; \
	}
#define EACH(LOOP) \
	switch (how) { \
	case CS_NOW:     LOOP(A == value) break; \
	case CS_UP:      LOOP(A > B) break; \
	case CS_DOWN:    LOOP(A < B) break; \
	case CS_CHANGED: LOOP(A != B) break; \
	case CS_SAME:    LOOP(A == B) break; \
	}

void csearch_step(csearch *s, const uint8_t *mem, int how, uint32_t value)
{
	if (!s->started || how < CS_NOW || how > CS_SAME)
		return;
	uint8_t *t;
	t = s->last; s->last = s->prev_last; s->prev_last = t;
	t = s->map; s->map = s->prev_map; s->prev_map = t;
	s->prev_count = s->count;
	s->can_undo = 1;
	s->nset = 0;

	const uint8_t *pm = s->prev_map, *old = s->prev_last;
	uint8_t *nm = s->map;
	uint32_t n = s->size / 8, cnt = 0;
	if (how == CS_NOW && value > limit(s->wide))
		memset(nm, 0, n);
	else if (s->wide)
		EACH(WIDE)
	else
		EACH(NARROW)
	s->count = cnt;
	memcpy(s->last, mem, s->size);
}

int csearch_undo(csearch *s)
{
	if (!s->started || !s->can_undo)
		return 0;
	uint8_t *t;
	t = s->last; s->last = s->prev_last; s->prev_last = t;
	t = s->map; s->map = s->prev_map; s->prev_map = t;
	s->count = s->prev_count;
	s->can_undo = 0;
	return 1;
}

static uint32_t read_at(const csearch *s, const uint8_t *p, uint32_t addr)
{
	return s->wide ? (uint32_t)p[addr] << 8 | p[addr + 1] : p[addr];
}

int csearch_list(const csearch *s, const uint8_t *mem, uint32_t *addr, uint32_t *now, uint32_t *was, int max)
{
	if (!s->started || max <= 0)
		return 0;
	int got = 0;
	uint32_t n = s->size / 8;
	for (uint32_t i = 0; i < n && got < max; i++) {
		uint32_t m = s->map[i];
		for (uint32_t k = 0; m && got < max; k++, m >>= 1) {
			if (!(m & 1))
				continue;
			uint32_t a = i * 8 + k, w = read_at(s, s->last, a);
			for (int j = 0; j < s->nset; j++)
				if (s->set[j].addr == a)
					w = s->set[j].was;
			addr[got] = a;
			if (now)
				now[got] = read_at(s, mem, a);
			if (was)
				was[got] = w;
			got++;
		}
	}
	return got;
}

void csearch_set(csearch *s, uint8_t *mem, uint32_t addr, uint32_t value)
{
	if (!s->started || addr >= s->size || (s->wide && (addr & 1)))
		return;
	uint32_t before = read_at(s, mem, addr);
	/* into last, and into prev_last while Undo can bring it back: the
	 * next step compares with value either way */
	uint8_t hi = (uint8_t)(value >> 8), lo = (uint8_t)value;
	if (s->wide) {
		mem[addr] = s->last[addr] = hi;
		mem[addr + 1] = s->last[addr + 1] = lo;
		if (s->can_undo) {
			s->prev_last[addr] = hi;
			s->prev_last[addr + 1] = lo;
		}
	} else {
		mem[addr] = s->last[addr] = lo;
		if (s->can_undo)
			s->prev_last[addr] = lo;
	}
	for (int j = 0; j < s->nset; j++)
		if (s->set[j].addr == addr)
			return;
	if (s->nset < CSEARCH_SETS) {
		s->set[s->nset].addr = addr;
		s->set[s->nset].was = before;
		s->nset++;
	}
}

int csearch_hint(const csearch *s)
{
	if (!s->known)
		return CSH_START_OVER;
	return s->wide ? CSH_UNKNOWN : CSH_LARGE;
}

uint32_t csearch_limit(const csearch *s)
{
	return limit(s->wide);
}

int csearch_every(const csearch *s)
{
	return s->started && !s->known && !s->can_undo && s->count == (s->wide ? s->size / 2 : s->size);
}
