/* Time spent in malloc and free, per core (the Makefile links with
 * --wrap=malloc and friends). Shader compiles allocate a lot, and newlib's
 * malloc has one lock for all cores, so this shows when they wait for it. */
#include <stddef.h>
#include <coreinit/core.h>
#include <coreinit/time.h>

volatile unsigned long long our64_alloc_ticks[3];
volatile unsigned our64_alloc_calls[3];

void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *ptr, size_t size);
void __real_free(void *ptr);

static inline void count(OSTime start)
{
	unsigned core = OSGetCoreId();
	if (core < 3) {
		our64_alloc_ticks[core] += (unsigned long long)(OSGetSystemTime() - start);
		our64_alloc_calls[core]++;
	}
}

void *__wrap_malloc(size_t size)
{
	OSTime t = OSGetSystemTime();
	void *p = __real_malloc(size);
	count(t);
	return p;
}

void *__wrap_calloc(size_t count_, size_t size)
{
	OSTime t = OSGetSystemTime();
	void *p = __real_calloc(count_, size);
	count(t);
	return p;
}

void *__wrap_realloc(void *ptr, size_t size)
{
	OSTime t = OSGetSystemTime();
	void *p = __real_realloc(ptr, size);
	count(t);
	return p;
}

void __wrap_free(void *ptr)
{
	OSTime t = OSGetSystemTime();
	__real_free(ptr);
	count(t);
}

#ifndef OUR64_RELEASE
/* Dev build only (the Makefile wraps __malloc_lock and __malloc_unlock when
 * RELEASE is not 1): who holds newlib's malloc lock and since when, for the
 * black box (blackbox.c). Every malloc, free, memalign (MEMAllocFromDefaultHeap,
 * so every GX2 surface), mallinfo and fopen takes this one lock; a thread that
 * stops inside it stops every thread that allocates, the watchdog's saves too.
 * The lock is recursive: the fields are set on the first take and cleared on
 * the last release, by the holder only, so a reader sees a holder or none. */
#include <coreinit/thread.h>
struct _reent;
void __real___malloc_lock(struct _reent *r);
void __real___malloc_unlock(struct _reent *r);

volatile OSThread *our64_ml_owner;
volatile unsigned our64_ml_core, our64_ml_lr, our64_ml_depth;
volatile OSTime our64_ml_since; /* 0: nobody holds it */

void __wrap___malloc_lock(struct _reent *r)
{
	__real___malloc_lock(r);
	if (our64_ml_depth++ == 0) {
		our64_ml_owner = OSGetCurrentThread();
		our64_ml_core = OSGetCoreId();
		/* the caller of malloc (or memalign, free, ...): level 0 is newlib's own */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wframe-address"
		our64_ml_lr = (unsigned)(uintptr_t)__builtin_return_address(1); /* PPC: read off the back chain, which every frame has */
#pragma GCC diagnostic pop
		our64_ml_since = OSGetSystemTime();
	}
}

void __wrap___malloc_unlock(struct _reent *r)
{
	if (our64_ml_depth && --our64_ml_depth == 0)
		our64_ml_since = 0;
	__real___malloc_unlock(r);
}
#endif
