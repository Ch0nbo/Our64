/* Dev build only: the black box, sd:/wiiu/our64/blackbox.txt. Two whole-app
 * freezes in long sessions left nothing after the last 10 s log save, not even
 * a heartbeat (OoTMM 2026-11-22, Rogue Squadron 2026-11-19): every way a line
 * reaches the card (the SD writer's save, the watchdog's save on a slow
 * second) goes through report.c's save lock, newlib's FILE code and malloc's
 * lock, and UDP never reached the PC. This thread uses none of them: once a
 * second, on core 0, it formats one record with integers only (no %f: newlib's
 * float printing allocates) into a static buffer and writes it with the
 * system's own file calls (its own FS client, a file opened at start, a fixed
 * place in the file), then flushes it to the card. The record's text comes
 * from main.c (player_blackbox_line). 16 slots of 1 KB, slot = record % 16;
 * the newest has the highest number. The run before keeps its file as
 * blackbox-prev.txt, so the record of a freeze survives the next launch. */
#ifndef OUR64_RELEASE
#include <coreinit/filesystem.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>

#include <stdio.h>
#include <string.h>

#include "report.h"

#define BB_SLOT 1024
#define BB_SLOTS 16

extern void player_blackbox_line(char *out, unsigned size, unsigned seq); /* main.c */

static FSClient g_client __attribute__((aligned(64)));
static FSCmdBlock g_cmd __attribute__((aligned(64)));
static FSFileHandle g_file;
static uint8_t g_rec[BB_SLOT] __attribute__((aligned(64))); /* FS wants 64-byte aligned buffers */
static OSThread g_thread __attribute__((aligned(16)));
static uint8_t g_stack[32 * 1024] __attribute__((aligned(16)));
static volatile int g_on;
static volatile unsigned g_seq;

static int bb_thread(int argc, const char **argv)
{
	(void)argc; (void)argv;
	while (g_on) {
		const unsigned seq = ++g_seq;
		char *t = (char *)g_rec;
		player_blackbox_line(t, BB_SLOT - 1, seq);
		size_t n = strlen(t);
		memset(t + n, ' ', BB_SLOT - 1 - n); /* the slot's last record is overwritten whole */
		t[BB_SLOT - 1] = '\n';
		const uint32_t pos = (seq % BB_SLOTS) * BB_SLOT;
		if (FSWriteFileWithPos(&g_client, &g_cmd, g_rec, 1, BB_SLOT, pos, g_file, 0, FS_ERROR_FLAG_ALL) < 0 ||
		    FSFlushFile(&g_client, &g_cmd, g_file, FS_ERROR_FLAG_ALL) < 0) {
			report_line("BLACKBOX: a write failed at record %u: stopped", seq);
			break;
		}
		OSSleepTicks(OSSecondsToTicks(1));
	}
	return 0;
}

/* Once, before the game threads start. root is report_sd_root(): the mounted
 * card's wiiu/our64 folder (newlib's path), whose system path is
 * /vol/external01/wiiu/our64. */
void blackbox_start(const char *root)
{
	if (!root || g_on)
		return;
	char from[256], to[256];
	snprintf(from, sizeof(from), "%s/blackbox.txt", root);
	snprintf(to, sizeof(to), "%s/blackbox-prev.txt", root);
	remove(to);
	rename(from, to);
	FSInit();
	if (FSAddClient(&g_client, FS_ERROR_FLAG_ALL) < 0) {
		report_line("BLACKBOX: no FS client");
		return;
	}
	FSInitCmdBlock(&g_cmd);
	if (FSOpenFile(&g_client, &g_cmd, "/vol/external01/" OUR64_ROOT "/blackbox.txt", "w", &g_file, FS_ERROR_FLAG_ALL) < 0) {
		report_line("BLACKBOX: could not open sd:/wiiu/our64/blackbox.txt");
		FSDelClient(&g_client, FS_ERROR_FLAG_ALL);
		return;
	}
	/* All 16 slots written once, blank, so no later write lands past the end. */
	memset(g_rec, ' ', BB_SLOT);
	g_rec[BB_SLOT - 1] = '\n';
	for (uint32_t k = 0; k < BB_SLOTS; k++)
		if (FSWriteFileWithPos(&g_client, &g_cmd, g_rec, 1, BB_SLOT, k * BB_SLOT, g_file, 0, FS_ERROR_FLAG_ALL) < 0) {
			report_line("BLACKBOX: could not write sd:/wiiu/our64/blackbox.txt");
			FSCloseFile(&g_client, &g_cmd, g_file, FS_ERROR_FLAG_ALL);
			FSDelClient(&g_client, FS_ERROR_FLAG_ALL);
			return;
		}
	FSFlushFile(&g_client, &g_cmd, g_file, FS_ERROR_FLAG_ALL);
	g_on = 1;
	/* Core 0, priority 0: the SD writer ran 15,556 saves on core 0 without a
	 * stall (2026-11-11), and a core 2 that stops dispatching (Harvest Moon 64,
	 * 2026-11-10) must not take the black box with it. */
	if (!OSCreateThread(&g_thread, bb_thread, 0, NULL, g_stack + sizeof(g_stack), sizeof(g_stack), 0,
	                    OS_THREAD_ATTRIB_AFFINITY_CPU0)) {
		g_on = 0;
		report_line("BLACKBOX: no thread");
		return;
	}
	OSSetThreadName(&g_thread, "Our64 black box");
	OSResumeThread(&g_thread);
	report_line("BLACKBOX: one record a second to sd:/wiiu/our64/blackbox.txt (the run before: blackbox-prev.txt)");
}

void blackbox_stop(void)
{
	if (!g_on)
		return;
	g_on = 0;
	int ret;
	OSJoinThread(&g_thread, &ret);
	FSCloseFile(&g_client, &g_cmd, g_file, FS_ERROR_FLAG_ALL);
	FSDelClient(&g_client, FS_ERROR_FLAG_ALL);
}
#endif
