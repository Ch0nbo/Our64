/* Our64 player: N64 games with Not64's CPU core and GLideN64 on the GX2
 * backend. Each launch asks how the player is playing (TV only, TV + GamePad,
 * GamePad only); the controller that answers is player 1. Then Our ROMs
 * (library_wiiu.c, the games in sd:/wiiu/our64/roms) until a game is chosen;
 * games load and unload in one session (play_game). HOME opens the pause menu
 * (pause_wiiu.c), whose Exit goes back to Our ROMs; a power press closes the
 * game the same way. In-game saves load from and go
 * to sd:/wiiu/our64/saves (saves_wiiu.c); save states and the autosave to
 * sd:/wiiu/our64/states (states_wiiu.c).
 * Audio goes out through AX and sets the pace while the game sends it;
 * otherwise the game runs paced to the VI rate.
 *
 * One emulation thread on the codegen core (core 1) runs the CPU; generated
 * code may only run there. GLideN64 decodes graphics tasks and presents on
 * the graphics core (core 0), which owns GX2 (video.cpp). The hang watchdog
 * runs on core 2. */
#include <gctypes.h>
#include "main/rom.h"
#include "r4300/r4300.h"
#include "r4300/ppc/Wrappers.h"
#include "r4300/macros.h"
#include "r4300/interupt.h"
#include "gc_memory/memory.h"
#include "gc_memory/tlb.h"
#include "gc_memory/pif.h"
#include "main/ROM-Cache.h"

#include "bench.h"
#include "our64_jit.h"
#include "version.h"
#include "report.h"
#include "romzip.h"
#include "capture.h"
#include "player.h"
#include "frame_pace.h"
#include "speed.h"
#include "gameopt.h"
#include "writer.h"
#include "states.h"
#include "saves.h"
#include "input.h"
#include "theme.h"
#include "prompt.h"
#include "ui.h"
#include "pause_wiiu.h"
#include "gamedb.h"
#include "fixes.h"
#include "cheats_wiiu.h"
#include "tpak_wiiu.h"
#include "usbfs_wiiu.h"
#include "update_wiiu.h"

#include <malloc.h>
#include <gx2/event.h>
#include <coreinit/codegen.h>
#include <coreinit/context.h>
#include <coreinit/exception.h>
#include <coreinit/core.h>
#include <coreinit/debug.h>
#include <coreinit/energysaver.h>
#include <coreinit/foreground.h>
#include <coreinit/mcp.h>
#include <coreinit/semaphore.h>
#include <coreinit/systeminfo.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <sysapp/launch.h>
#include <sysapp/switch.h>
#include <vpad/input.h>
#include <whb/log_cafe.h>
#include <whb/log_udp.h>
#include <proc_ui/procui.h>
#include <whb/proc.h>

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define STATS_EVERY_S 10
#define GRAPHICS_CORE 0

/* ---- storage the Not64 core expects from its platform layer ---- */

char our64_mem2[OUR64_MEM2_SIZE] __attribute__((aligned(64)));
char *our64_sda_base;
char txtbuffer[1024];
bench_counters g_bench; /* the Not64 profiling hooks below fill it */

extern unsigned long dynacore;
extern long long int reg_cop1_fgr_64[32];
extern unsigned int nextLRU;
extern int noCheckInterrupt;
extern const float two16;
extern double our64_cvt_tmp;
extern const double our64_cvt_magic;
void tlb_mem2_init(void);
void format_mempacks(void);
int  rom_read(fileBrowser_file *file);
void cpu_init(void);
void cpu_deinit(void);
void go(void);
int  init_memory(void);
void free_memory(void);
void our64_dynarec_unlink(void);

void DEBUG_print(char *string, int pos) { (void)string; (void)pos; }
void DEBUG_stats(int id, char *info, unsigned int type, unsigned int adj) { (void)id; (void)info; (void)type; (void)adj; }
void InitTimer(void) {}
void new_frame(void) {}

/* ---- profiling sections (Not64's PROFILE hooks) ---- */

/* Timer ticks, not microseconds: the dispatcher enters and leaves a section
 * hundreds of thousands of times a second, and converting each reading took a
 * 64-bit division. Only the sections the log shows are timed: the dispatcher's
 * (TRAMP, FUNCS, INTERP, TLB, FP, IDLE) cost Battle for Naboo 8% of the CPU
 * core in the timer reads and the 64-bit to double conversion (profile-cpu,
 * 2026-10-26). */
static OSTime g_section_start[16];
static double g_us_per_tick;

static inline int section_shown(int s)
{
	return s == GFX_SECTION || s == AUDIO_SECTION || s == COMPILER_SECTION || s == SCREEN_SECTION;
}

void start_section(int s)
{
	if (!section_shown(s))
		return;
	g_bench.section_calls[s]++;
	g_section_start[s] = OSGetSystemTime();
}

void end_section(int s)
{
	if (!section_shown(s))
		return;
	if (g_us_per_tick == 0) g_us_per_tick = 1e6 / OSTimerClockSpeed;
	g_bench.section_us[s] += (double)(uint32_t)(OSGetSystemTime() - g_section_start[s]) * g_us_per_tick;
}

void refresh_stat(void) {}

/* ---- the GamePad as N64 controller 1 ---- */

static volatile int g_quit;   /* leaving the game: QUIT_HOME (Wii U Menu), QUIT_SYSTEM or QUIT_ROMS */
static volatile int g_closing; /* the system asked us to save and close (power button) */
static uint32_t g_quit_vi;    /* when */
enum { QUIT_HOME = 1, QUIT_SYSTEM, QUIT_ROMS };
const char *player_rom_file(void);
static int g_restart_game; /* This Game's Settings changed the running game's resolution: it starts again at once */
static int g_restarted;    /* this start is that restart: the game does not open paused */
void player_restart_request(void) { g_restart_game = 1; }

/* This Game's Settings > Fixes (fixes.h): the header this game's fixes are looked up
 * by, its own or its base game's (picked, or found by Auto). Before
 * init_memory: GLideN64 reads its name at RomOpen, Not64 its EEPROM size at
 * the PIF's first answer. */
extern char our64_fix_name[21];                                       /* GLideN64's RSP.cpp */
extern int not64_eeprom16k_of(unsigned short cart_id, unsigned char country); /* Not64's rom_gc.c */
static void fixes_for(const char *file)
{
	_Static_assert(sizeof(ROM_HEADER) == 64, "the ROM header's 64 bytes, as in the ROM");
	fixes_start((const unsigned char *)&ROM_HEADER, gameopt_fixes(file));
	const fixes_header *h = fixes_now();
	our64_fix_name[0] = 0;
	if (h->how == FIXES_NONE_PICKED)
		report_line("FIXES: its own header (This Game's Settings > Fixes: None)");
	if (h->game < 0)
		return;
	snprintf(our64_fix_name, sizeof(our64_fix_name), "%.20s", h->name);
	ROM_SETTINGS.isEEPROM16k = not64_eeprom16k_of(h->cart_id, h->country);
	char why[64];
	if (h->how == FIXES_PICKED)
		snprintf(why, sizeof(why), "This Game's Settings > Fixes");
	else if (h->how == FIXES_KNOWN_HACK)
		snprintf(why, sizeof(why), "a hack of it by name, game code %s; Fixes: Auto", h->own_code);
	else
		snprintf(why, sizeof(why), "game code %s; Fixes: Auto", h->own_code);
	report_line("FIXES: as %s (%s): \"%.20s\" %08X-%08X%s", fixes_at(h->game)->title, why, h->name, (unsigned)h->crc1,
	            (unsigned)h->crc2, h->crc1 == h->own_crc1 && h->crc2 == h->own_crc2 ? " (its own, mupen64plus.ini lists it)" : "");
}
static int g_mode_before_game = -1; /* Settings' screen mode while a game with its own runs; -1 outside a game */
static char g_rom[512]; /* the ROM folder (up to 300) + '/' + a file name (up to 127): fileBrowser_file.name holds it */
static int g_capture_left;  /* graphics tasks still to save (GamePad minus starts 120) */

#define CAPTURE_TASKS 120

int player_capturing(void) { return g_capture_left != 0; }

void player_capture_start(void)
{
#ifdef OUR64_RELEASE
	return; /* the public build has no graphics capture */
#endif
	if (!g_capture_left)
		g_capture_left = CAPTURE_TASKS;
}

/* Captures are kept to the newest CAPTURES_KEPT: a nearly full card made
 * every SD write slow (2026-10-21, 6.3 GB of old captures). frames/captures.txt
 * lists the groups in the order they were taken, so no file dates are read. */
#define CAPTURES_KEPT 4
static void captures_prune(const char *root, const char *group)
{
	char list[300], path[400];
	snprintf(list, sizeof(list), "%s/frames/captures.txt", root);
	static char groups[64][96];
	int n = 0;
	FILE *f = fopen(list, "r");
	if (f) {
		while (n < 64 && fgets(groups[n], sizeof(groups[n]), f)) {
			groups[n][strcspn(groups[n], "\r\n")] = 0;
			if (groups[n][0])
				n++;
		}
		fclose(f);
	}
	if (n < 64)
		snprintf(groups[n++], sizeof(groups[0]), "%s", group);
	int drop = n > CAPTURES_KEPT ? n - CAPTURES_KEPT : 0;
	if (drop) {
		snprintf(path, sizeof(path), "%s/frames", root);
		DIR *d = opendir(path);
		struct dirent *e;
		while (d && (e = readdir(d)))
			for (int i = 0; i < drop; i++) {
				size_t len = strlen(groups[i]);
				if (!strncmp(e->d_name, groups[i], len) && e->d_name[len] == '-') {
					snprintf(path, sizeof(path), "%s/frames/%s", root, e->d_name);
					remove(path);
					break;
				}
			}
		if (d)
			closedir(d);
		report_line("CAPTURE: %d older capture%s deleted (the newest %d are kept)", drop, drop == 1 ? "" : "s",
		            CAPTURES_KEPT);
	}
	if ((f = fopen(list, "w"))) {
		for (int i = drop; i < n; i++)
			fprintf(f, "%s\n", groups[i]);
		fclose(f);
	}
}

void player_capture_task(uint32_t task)
{
	if (!g_capture_left)
		return;
	if (g_capture_left == CAPTURE_TASKS) {
		capture_begin(report_sd_root(), strrchr(g_rom, '/') + 1);
		capture_group(g_bench.vis);
		{
			char name[80], group[96], *dot; /* as capture_begin and capture_group name the files */
			snprintf(name, sizeof(name), "%s", strrchr(g_rom, '/') + 1);
			if ((dot = strrchr(name, '.')))
				*dot = 0;
			snprintf(group, sizeof(group), "%s-v%u", name, (unsigned)g_bench.vis);
			captures_prune(report_sd_root(), group);
		}
		report_line("Capturing %d graphics tasks from VI %u (task %u)", CAPTURE_TASKS, g_bench.vis, task);
		report_save();
	}
	g_capture_left--;
	if (capture_frame(g_bench.vis, task))
		report_line("Capture of task %u failed", task);
	if (!g_capture_left) {
		report_line("Capture done at task %u", task);
		report_save();
	}
}

/* Stops once the last resume point is captured (new_vi). CPU core only. */
static char g_title[64];  /* the game, for people */
static volatile int g_in_game; /* go() is running */

static void show_closing(void)
{
	ui_view v;
	memset(&v, 0, sizeof(v));
	v.screen = UI_CLOSING;
	snprintf(v.title, sizeof(v.title), "%s", g_title);
	ui_show(&v);
}

static void quit(int why)
{
	g_quit = why;
	g_quit_vi = g_bench.vis;
	states_exit();
	if (g_in_game)
		show_closing(); /* the game freezes behind it while the last resume point and saves go out */
}

static volatile int g_write_failures;
void player_write_failed(void) { g_write_failures++; }
int player_write_failures(void) { return g_write_failures; }

static volatile int g_paused;      /* a menu or a missing controller holds the game: no VIs */
static volatile int g_running;     /* go() is running: HOME pauses (else it leaves) */
static int g_pause_wanted;         /* HOME was pressed: the pause menu opens at the next VI */
static int g_exit_warned;          /* the menu showed failed writes and the player left anyway */

int player_closing(void) { return g_closing; }

static int g_relaunch; /* Settings > Update put a new app in place: start it as this one closes */
void player_relaunch(void) { g_relaunch = 1; }
static unsigned g_holds; /* menus and controller waits so far: a 10 s window with one is not the game's speed */
void player_paused(int on) { g_paused = on; g_holds += on != 0; } /* for the watchdog: no VIs while a menu is up */

void player_left(int where, int warned)
{
	g_quit = where == LEAVE_SYSTEM ? QUIT_SYSTEM : where == LEAVE_ROMS ? QUIT_ROMS : QUIT_HOME;
	g_quit_vi = g_bench.vis;
	g_exit_warned = warned;
}

/* A game started from its autosave opens paused: the pause menu comes up
 * once the first frames are on screen, so the frozen frame is the game's. */
static uint32_t g_pause_at_vi;

/* The TV clock, every NTSC game on a 59.94 Hz TV (2026-11-06): one VI per TV
 * vsync (new_vi), audio follows instead of pacing, every VI is shown for one
 * vsync. With the old pacing (audio or a 60.000 Hz timer) the frame test
 * counted 49-514 frames a minute held a wrong number of vsyncs in Conker,
 * both Banjos, GoldenEye and Mario 64; with the TV clock 0-17
 * (2026-11-05). sd:/wiiu/our64/old-pacing turns it off,
 * for comparing. */
static int g_tv_clock;
static int g_tv_cadence;       /* a PAL game on a 59.94 Hz TV: every fifth VI two vsyncs */

/* ---- frame test (2026-11-05): the folder sd:/wiiu/our64/frametest exists.
 * Each NTSC game's run measures the pacing it plays with (the TV clock, or
 * the old pacing with sd:/wiiu/our64/old-pacing), numbered on from the runs
 * already saved there for it, so the order of games, closing the app or a
 * crash cannot overwrite one. A run settles for
 * FT_SETTLE_VIS VIs (loading, a resume), measures FT_MEASURE_VIS, and writes
 * its own files as it goes: <game id>-run<N>-<tv|old>.txt every 10 s
 * (COMPLETE at the end) and .bin, the flip record, at the end. Notices say
 * which run it is and when it is saved; none show while it measures (a
 * notice changes how pictures are copied). Nothing waits on the PC, FTP or
 * the player log. ---- */
static int is_pal(void);
static void frame_check_line(const char *prefix, const video_stats_t *a, const video_stats_t *b, double max_us,
                             char *out, unsigned size);
#define FT_SETTLE_VIS 600
#define FT_MEASURE_VIS 3600
static int g_ft_on, g_ft_fix, g_ft_run, g_ft_state; /* state: 0 settling, 1 measuring, 2 saved */
static unsigned g_ft_vi0, g_ft_under0;
static char g_ft_base[400], g_ft_name[24], g_ft_l1[96], g_ft_l2[96];
static video_stats_t g_ft_from;

static void ft_notice(const char *line1, const char *line2)
{
	ui_notice(UI_KEY_DEV, NOTICE_INFO, 8, line1, line2);
	report_line("FRAME TEST: %s %s", line1, line2);
}

/* At a game's start: is this a frame test run, and which way? */
static int ft_begin(void)
{
	g_ft_on = 0;
	video_gpu_profile(0);
	const char *root = report_sd_root();
	if (!root || (is_pal() && !g_tv_clock))
		return 0;
	char dir[256], id[64], path[512];
	snprintf(dir, sizeof(dir), "%s/frametest", root);
	DIR *d = opendir(dir);
	if (!d)
		return 0;
	saves_game_id(id, sizeof(id), ROM_HEADER.Name, ROM_HEADER.CRC1);
	char prefix[80];
	snprintf(prefix, sizeof(prefix), "%s-run", id);
	int runs = 0, complete = 0;
	struct dirent *e;
	while ((e = readdir(d))) {
		const size_t n = strlen(e->d_name);
		if (strncmp(e->d_name, prefix, strlen(prefix)) || n < 4 || strcmp(e->d_name + n - 4, ".txt"))
			continue;
		const int r = atoi(e->d_name + strlen(prefix));
		if (r > runs)
			runs = r;
		snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
		FILE *f = fopen(path, "r");
		char line[600];
		while (f && fgets(line, sizeof(line), f))
			if (!strncmp(line, "COMPLETE", 8)) {
				complete++;
				break;
			}
		if (f)
			fclose(f);
	}
	closedir(d);
	snprintf(g_ft_name, sizeof(g_ft_name), "%.20s", (const char *)ROM_HEADER.Name);
	for (int k = (int)strlen(g_ft_name) - 1; k >= 0 && g_ft_name[k] == ' '; k--)
		g_ft_name[k] = 0;
	g_ft_on = 1;
	g_ft_fix = g_tv_clock;
	g_ft_run = runs + 1;
	g_ft_state = 0;
	g_ft_vi0 = g_bench.vis;
	snprintf(g_ft_base, sizeof(g_ft_base), "%s/%s-run%d-%s%s", dir, id, g_ft_run, g_ft_fix ? "tv" : "old",
	         video_res_height() == 720 ? "-720" : "");
	/* shown 2 s into play (ft_tick): a game resumed from its autosave opens paused */
	snprintf(g_ft_l1, sizeof(g_ft_l1), "Frame test: %s run %d%s", g_ft_name, g_ft_run, g_ft_fix ? "" : ", old pacing");
	snprintf(g_ft_l2, sizeof(g_ft_l2), "%d saved before. Play until Saved shows", complete);
	report_line("FRAME TEST: %s %s", g_ft_l1, g_ft_l2);
	return 1;
}

/* The run's text file, rewritten whole each time. 0 when it could not be written. */
static int ft_write(int done)
{
	char path[420], fc[600], gpu[1600] = "";
	video_stats_t v;
	video_stats(&v);
	frame_check_line("", &g_ft_from, &v, 0, fc, sizeof(fc));
	if (done) { /* the run's GPU profile: read once, at the end (it waits for the graphics core) */
		video_gpu_profile_report(gpu, sizeof(gpu) - 2); /* room for the newline: a cut line ran into COMPLETE */
		video_gpu_profile(0);
		report_line("FRAME TEST: %s", gpu);
		strncat(gpu, "\n", sizeof(gpu) - strlen(gpu) - 1);
	}
	snprintf(path, sizeof(path), "%s.txt", g_ft_base);
	FILE *f = fopen(path, "w");
	if (!f)
		return 0;
	const unsigned measured = g_bench.vis - g_ft_vi0 - FT_SETTLE_VIS;
	double am, a95, a99, amost;
	const unsigned polls = input_age_stats(&am, &a95, &a99, &amost);
	char age[200];
	snprintf(age, sizeof(age), "input age at the game's polls: median %.2f ms, 95%% %.2f, 99%% %.2f, most %.2f (%u polls)\n",
	         am, a95, a99, amost, polls);
	int ok = fprintf(f, "game %s\nrun %d\npacing %s\ndrawn at %d lines\nmeasured %u VIs of %u\naudio underruns %u\n%s\n%s%s%s", g_ft_name,
	                 g_ft_run, g_ft_fix ? "TV clock" : "old", video_res_height(), measured, FT_MEASURE_VIS,
	                 audio_underruns() - g_ft_under0, fc, age, gpu, done ? "COMPLETE\n" : "") > 0;
	ok = fclose(f) == 0 && ok;
	return ok;
}

/* Each VI: settle, measure, save. */
static void ft_tick(void)
{
	if (!g_ft_on || g_ft_state == 2)
		return;
	const unsigned n = g_bench.vis - g_ft_vi0;
	if (g_ft_state == 0 && n == 120)
		ui_notice(UI_KEY_DEV, NOTICE_INFO, 7, g_ft_l1, g_ft_l2);
	if (g_ft_state == 0 && n >= FT_SETTLE_VIS) {
		ui_notice_clear(UI_KEY_DEV);
		video_stats(&g_ft_from);
		g_ft_under0 = audio_underruns();
		video_pace_start();
		video_gpu_profile(1);
		input_age_reset();
		g_ft_state = 1;
		if (!ft_write(0))
			ft_notice("Frame test: could not write", "to sd:/wiiu/our64/frametest");
		return;
	}
	if (g_ft_state != 1 || (n - FT_SETTLE_VIS) % 600)
		return;
	const int done = n - FT_SETTLE_VIS >= FT_MEASURE_VIS;
	int ok = ft_write(done);
	if (!done)
		return;
	char path[420], l1[96];
	snprintf(path, sizeof(path), "%s.bin", g_ft_base);
	ok = video_pace_write_to(path) && ok;
	g_ft_state = 2;
	snprintf(l1, sizeof(l1), "Frame test: %s run %d%s", g_ft_name, g_ft_run, g_ft_fix ? "" : " (old pacing)");
	if (ok)
		ft_notice(l1, "Saved. Exit any way you like");
	else
		ft_notice(l1, "NOT SAVED: see player-log.txt");
}

/* The flip record, if one runs, as pace-<game id>.bin (video.cpp). */
static void pace_write(void)
{
	char id[64];
	saves_game_id(id, sizeof(id), ROM_HEADER.Name, ROM_HEADER.CRC1);
	if (g_tv_clock)
		strncat(id, "-tv", sizeof(id) - strlen(id) - 1);
	video_pace_write(id);
}

/* Controllers once per VI (input_wiiu.c): HOME on any of them pauses. */
static void pad_read(void)
{
	input_read();
	if (input_take_flipq()) {
		const int on = video_flipq_toggle();
		ui_notice(UI_KEY_DEV, NOTICE_INFO, 3, on ? "GPU flip queue: on" : "GPU flip queue: off", "");
	}
	if (input_take_capture()) {
		if (video_frame_dump_on())
			video_frame_dump_start();
		else
			player_capture_start();
	}
	if (input_take_home() && !g_quit) {
		if (g_running)
			g_pause_wanted = 1;
		else
			quit(QUIT_HOME);
	}
}

/* A port's controller is gone: the game waits, frozen, until it comes back or
 * another controller presses a button to take the port. No VIs pass, so no
 * resume point records a game nobody controls. */
static OSTime g_next_vi;    /* when the next VI is due (defined again below) */
static void wait_for_controller(void)
{
	int port = input_waiting_port();
	report_line("INPUT: paused at VI %u until port %d has a controller again", g_bench.vis, port + 1);
	report_save();
	g_paused = 1;
	g_holds++;
	OSTime t0 = OSGetSystemTime();
	ui_view v;
	memset(&v, 0, sizeof(v));
	v.screen = UI_PAUSED;
	while (input_waiting_port() >= 0 && !g_quit && !g_pause_wanted) {
		ui_show(&v); /* the frozen game, dimmed, with the notice saying what to do */
		player_menu_wait();
		pad_read();
		if (g_closing && !g_quit)
			quit(QUIT_SYSTEM);
	}
	g_paused = 0;
	if (!g_quit && !g_pause_wanted) /* HOME: the pause menu takes over the frozen frame */
		ui_resume();
	g_next_vi = OSGetSystemTime(); /* the VI schedule starts again from now */
	report_line("INPUT: %s after %.1f s", g_quit ? "leaving" : g_pause_wanted ? "pause menu" : "resumed",
	            OSTicksToMicroseconds(OSGetSystemTime() - t0) / 1e6);
}

/* ---- each VI: input, pacing to the VI rate, statistics ---- */

static OSTime g_next_vi;    /* when the next VI is due */
static OSTime g_vi_period;
static uint32_t g_tv_vi_k; /* TV clock: the vsync the current VI is due at */
extern int video_tv_vsync(uint32_t *count, OSTime *t); /* video.cpp */
extern int video_tv_slip(void);
extern unsigned video_tv_lead_dropped(void);
static double g_stats_from_us;
static double g_vi_wait_us;
/* TV clock pacing in the last 10 s (the stats line "TV clock pacing"): sleeps to the VI's vsync, waits for
 * the TV (none since VIs are dropped instead, video_update_screen), schedule moves when behind or ahead, slips, VIs due 2+ vsyncs on, the oldest vsync seen */
static struct { double sched_us, vs_age_max_us; unsigned behind, ahead, slips, far, n, dropped0; } g_tvp;
static unsigned long g_threads_at; /* sd:/wiiu/our64/threads.txt: the game's __osActiveQueue, in hex */
static int g_interpreter;          /* sd:/wiiu/our64/interpreter exists: pure interpreter, no recompiler */
static int g_sync_gfx;             /* the CPU waits for each graphics task: this game needs it, or the switch */
static int g_sync_switch;          /* sd:/wiiu/our64/sync-gfx exists: every game waits */
static int g_sync_before;          /* sd:/wiiu/our64/sync-before exists: the graphics core is idle before each task is posted, as during a capture */
static int g_probe_overlap;        /* sd:/wiiu/our64/probe-overlap exists: no wait and no RDRAM writes by the decoder (read_test_switches) */
static int g_capture_at_start;     /* sd:/wiiu/our64/capture-at-start exists: a capture as each game starts or resets */
static int g_tlb_links_switch;     /* sd:/wiiu/our64/tlb-links exists: every game links its TLB code */
static int g_count_switch;         /* sd:/wiiu/our64/count-per-op holds 1-4: every game's counter factor */
static int g_floor_switch;         /* sd:/wiiu/our64/frame-floor holds 1-6: every game's frame floor in VIs (frame_pace.h) */
/* sd:/wiiu/our64/task-test holds up to 8 numbers: each game start takes the next (round robin) as its
 * graphics task cap in emulated ms, 0 none, -1 the CPU waits for every task (issue 28 test) */
static int g_task_test[8], g_task_test_n, g_task_test_run;
static int g_build_shaders;        /* sd:/wiiu/our64/build-shaders exists: build every game's shaders, then stop */
/* sd:/wiiu/our64/sweep exists: play every game for g_sweep_s seconds with nobody at the controls, then stop */
static int g_sweep_s;
static void build_note(const char *file, const char *mode, const char *line); /* below: a line into sd:/wiiu/our64/<file> */
static int g_edges_switch; /* sd:/wiiu/our64/edges: the picture's black edges measured in normal play too (edges-results.txt) */
static char g_game_fc[640];  /* the last game's pacing and frame check, for its sweep line */
static double g_sweep_t0_us, g_sweep_low;  /* when the game started playing; its lowest 10 s VI/s (no menu in them) */
static uint32_t g_sweep_vis0, g_sweep_tasks0, g_sweep_under0, g_sweep_yields0, g_sweep_links0;

int player_sync_gfx(void) { return g_sync_gfx; }
int player_sync_before(void) { return g_sync_before; }

/* The last VI had no idle time: the game is behind real time. */
static int g_vi_late;

/* How far emulated time is ahead of real time: the last VI's real time plus
 * the part of a VI period the CPU has run since, minus now. A game behind
 * is never ahead: the schedule restarts from each late VI, so early in a VI
 * it looked ahead, and the CPU waited on graphics tasks it could have run
 * past (Gauntlet Legends: 5-30% of each second, at 40-58 VIs a second). */
double player_ahead_us(void)
{
	unsigned long delay = vi_register.vi_delay;
	if (!delay || g_vi_late)
		return 0;
	long elapsed = (long)(Count - (next_vi - delay));
	if (elapsed < 0)
		elapsed = 0;
	OSTime target = g_next_vi + (OSTime)((double)elapsed / delay * (double)g_vi_period);
	OSTime now = OSGetSystemTime();
	return target > now ? (double)OSTicksToMicroseconds(target - now) : 0;
}

static int g_writer_ok; /* the SD writer thread runs: saves and autosaves work */
static void save_log(void) { report_save(); }

#ifndef OUR64_RELEASE
/* Dev build: how much memory is left to take, each 10 s (stats) and in the
 * black box. wut's newlib heap (malloc, and MEMAllocFromDefaultHeap, so every
 * GX2 surface) grows by sbrk inside one block that took all of MEM2's free
 * space at start; the limit is that block's size. What MEM2's own heap still
 * has and MEM1's are what system code that allocates there directly finds. */
#include <coreinit/memheap.h>
#include <coreinit/memexpheap.h>
#include <coreinit/memfrmheap.h>
extern char *__malloc_sbrk_base;                 /* newlib: the first sbrk */
extern unsigned long __malloc_max_sbrked_mem;    /* newlib: the most ever taken by sbrk */
extern struct mallinfo __malloc_current_mallinfo; /* newlib: .arena is kept current, without the lock */
extern volatile unsigned our64_gx2_surf_made, our64_gx2_surf_failed, our64_gx2_surf_last_fail_bytes;
extern volatile unsigned long long our64_gx2_surf_bytes;
static uint32_t g_sbrk_limit; /* bytes; 0 until found */
static volatile unsigned g_bb_inuse_kb, g_bb_free_kb, g_bb_mem2_kb, g_bb_mem1_kb; /* the last 10 s stats' readings */

static void find_sbrk_block(void *block, MEMHeapHandle heap, void *ctx)
{
	(void)ctx;
	const uintptr_t b = (uintptr_t)block, base = (uintptr_t)__malloc_sbrk_base;
	const uint32_t size = MEMGetSizeForMBlockExpHeap(block);
	if (base >= b && base < b + size)
		g_sbrk_limit = size - (uint32_t)(base - b);
}

static void memory_headroom(unsigned inuse, unsigned arena, unsigned fordblks)
{
	const MEMHeapHandle mem2 = MEMGetBaseHeapHandle(MEM_BASE_HEAP_MEM2), mem1 = MEMGetBaseHeapHandle(MEM_BASE_HEAP_MEM1);
	if (!g_sbrk_limit && __malloc_sbrk_base != (char *)-1 && mem2)
		MEMVisitAllocatedForExpHeap(mem2, find_sbrk_block, NULL);
	const unsigned mem2_free = mem2 ? MEMGetTotalFreeSizeForExpHeap(mem2) / 1024 : 0;
	const unsigned mem2_big = mem2 ? MEMGetAllocatableSizeForExpHeapEx(mem2, 4) / 1024 : 0;
	const unsigned mem1_free = mem1 ? MEMGetAllocatableSizeForFrmHeapEx(mem1, 4) / 1024 : 0;
	g_bb_inuse_kb = inuse / 1024;
	g_bb_free_kb = fordblks / 1024;
	g_bb_mem2_kb = mem2_free;
	g_bb_mem1_kb = mem1_free;
	const unsigned limit_kb = g_sbrk_limit / 1024, arena_kb = arena / 1024;
	report_line("  memory left: heap limit %u KB, taken %u KB (most %u KB), %u KB left to take and %u KB free inside; "
	            "MEM2 heap %u KB free (largest %u KB); MEM1 %u KB; GX2 surfaces made %u (%u MB), %u found no memory (last %u bytes)",
	            limit_kb, arena_kb, (unsigned)(__malloc_max_sbrked_mem / 1024), limit_kb > arena_kb ? limit_kb - arena_kb : 0,
	            fordblks / 1024, mem2_free, mem2_big, mem1_free, our64_gx2_surf_made,
	            (unsigned)(our64_gx2_surf_bytes >> 20), our64_gx2_surf_failed, our64_gx2_surf_last_fail_bytes);
}
#endif

/* The frame check between two readings (video.cpp g_vi_marks): did the TV
 * show every emulated VI for one vsync, as the N64 would? */
static video_stats_t g_fc_window, g_fc_game; /* at the last stats line; at the game's start */
static double g_fc_game_max_us;
static void frame_check_line(const char *prefix, const video_stats_t *a, const video_stats_t *b, double max_us,
                             char *out, unsigned size)
{
	unsigned lat_n = b->latency_n - a->latency_n;
	unsigned pend_n = b->tv_pending_n - a->tv_pending_n;
	char tv[224] = "";
	if (g_tv_clock)
		snprintf(tv, sizeof(tv), "; TV clock: swaps waiting %.2f a present, %u extra vsyncs (delay back), %u waits, "
		         "%u VIs dropped for the TV (total)",
		         pend_n ? (double)(b->tv_pending_sum - a->tv_pending_sum) / pend_n : 0.0, b->tv_trimmed - a->tv_trimmed,
		         b->tv_waited - a->tv_waited, video_tv_lead_dropped());
	snprintf(out, size, "%sframe check: %u N64 VIs (%u game frames), %u TV vsyncs, %u flips; TV skipped %u VIs, repeated %u; "
	            "game frames never shown %u, held wrong %u of %u (short %u, long %u); VIs not presented %u; "
	            "VI to TV %.1f ms (most %.1f)%s",
	            prefix, b->vis_marked - a->vis_marked, b->game_frames - a->game_frames, b->tv_vsyncs - a->tv_vsyncs,
	            b->fc_flips - a->fc_flips, b->fc_skipped - a->fc_skipped, b->fc_repeated - a->fc_repeated,
	            b->fc_never - a->fc_never, (b->frames_short - a->frames_short) + (b->frames_long - a->frames_long),
	            b->frames_new - a->frames_new, b->frames_short - a->frames_short, b->frames_long - a->frames_long,
	            b->vis_unpresented - a->vis_unpresented,
	            lat_n ? (b->latency_us - a->latency_us) / lat_n / 1e3 : 0.0, max_us / 1e3, tv);
	report_line("%s", out);
}

/* Where the time went, per second of the last STATS_EVERY_S seconds. What
 * is left after the listed parts is the CPU core running game code. Saved to
 * SD each time, so a session that ends badly still has its log. */
static void stats(double t)
{
	static uint32_t vis, gfx_calls, underruns, links, yields;
	static double sect[16], audio_wait, link_us, gfx_wait, task_us, screen_us, cpu_wait, gpu_wait, wait_part[4];
	static unsigned shown, late, dropped, trimmed, taken, fnew, fshort, flong;
	static double queue_wait;
	extern unsigned our64_gx2_links;
	extern double our64_gx2_link_us;
	double s = (t - g_stats_from_us) / 1e6, ms = 1e-3 / s;
	double d[16];
	for (int i = 0; i < 16; i++) {
		d[i] = g_bench.section_us[i] - sect[i];
		sect[i] = g_bench.section_us[i];
	}
	video_stats_t v;
	video_stats(&v);
	double pacing = audio_wait_us() - audio_wait + g_vi_wait_us;
	double compile = our64_gx2_link_us - link_us;
	double event_wait = gfx_event_wait_us() - gfx_wait;
	static unsigned holds;
	if (g_holds == holds && (g_bench.vis - vis) / s < g_sweep_low)
		g_sweep_low = (g_bench.vis - vis) / s;
	holds = g_holds;
	report_line("%.0f s: %.1f VI/s, %.1f frames/s, %u audio underruns, %u graphics yields", t / 1e6,
	            (g_bench.vis - vis) / s, (gfx_tasks_posted() - gfx_calls) / s,
	            audio_underruns() - underruns, (unsigned)(gfx_yields() - yields));
	/* Graphics core: decoding tasks, VIs (presenting), idle. CPU core: posting
	 * graphics work, waiting for it, audio tasks, JIT, pacing, and the rest:
	 * game code. Times are ms per second. */
	/* The color copy to RDRAM (GLideN64 ColorBufferToRDRAM.cpp) is part of
	 * tasks or screen, whichever asked for it. */
	extern volatile unsigned long long our64_color_copy_ticks;
	extern volatile unsigned our64_color_copies;
	static unsigned long long copy_ticks;
	static unsigned copies;
	const unsigned long long copy_now = our64_color_copy_ticks;
	const unsigned copies_now = our64_color_copies;
	report_line("  graphics core: tasks %.0f (worst %.0f, %u shaders compiled in %.0f), screen %.0f, idle %.0f; "
	            "GPU wait %.0f; frames shown %u (late %u), replaced unshown %u, trimmed %u; "
	            "game frames %u (held short %u, long %u); queue wait %.1f ms a VI; "
	            "color copies %u in %.0f",
	            (v.task_us - task_us) * ms, v.worst_task_us / 1e3, our64_gx2_links - links, compile / 1e3,
	            (v.screen_us - screen_us) * ms, 1e3 - (v.task_us - task_us + v.screen_us - screen_us) * ms,
	            (v.gpu_wait_us - gpu_wait) * ms, v.frames_shown - shown, v.frames_late - late,
	            v.frames_dropped - dropped, v.frames_trimmed - trimmed,
	            v.frames_new - fnew, v.frames_short - fshort, v.frames_long - flong,
	            v.vis_taken != taken ? (v.queue_wait_us - queue_wait) / 1e3 / (v.vis_taken - taken) : 0.0,
	            copies_now - copies, OSTicksToMicroseconds(copy_now - copy_ticks) * ms);
	copy_ticks = copy_now;
	copies = copies_now;
	char fc[600];
	frame_check_line("  ", &g_fc_window, &v, v.latency_max_us, fc, sizeof(fc));
	if (v.latency_max_us > g_fc_game_max_us)
		g_fc_game_max_us = v.latency_max_us;
	g_fc_window = v;
	double posting = d[GFX_SECTION] + d[SCREEN_SECTION] + event_wait;
	report_line("  CPU core: graphics %.0f (tasks %.0f, VIs %.0f, waiting %.0f: ring full %.0f, calls %.0f, a task while ahead %.0f, "
	            "a task needed %.0f), audio tasks %.0f, JIT %.0f, pacing %.0f, game %.0f",
	            posting * ms, d[GFX_SECTION] * ms, d[SCREEN_SECTION] * ms, (v.cpu_wait_us - cpu_wait) * ms,
	            (v.cpu_wait_part_us[0] - wait_part[0]) * ms, (v.cpu_wait_part_us[1] - wait_part[1]) * ms,
	            (v.cpu_wait_part_us[2] - wait_part[2]) * ms, (v.cpu_wait_part_us[3] - wait_part[3]) * ms,
	            d[AUDIO_SECTION] * ms, d[COMPILER_SECTION] * ms,
	            pacing * ms, 1e3 - (posting + d[AUDIO_SECTION] + d[COMPILER_SECTION] + pacing) * ms);
	{
		static double task_ms;
		static uint32_t task_n;
		double tms, tmax;
		uint32_t tn;
		gfx_task_times(&tms, &tmax, &tn);
		static uint32_t capped;
		uint32_t cap_now = gfx_tasks_capped();
		if (tn != task_n)
			report_line("  graphics tasks in emulated time: %u, %.1f ms each, longest %.1f ms; %.0f of 1000 emulated ms; %u waited for at the cap",
			            tn - task_n, (tms - task_ms) / (tn - task_n), tmax, (tms - task_ms) / (s * 1e3) * 1e3, cap_now - capped);
		capped = cap_now;
		task_ms = tms;
		task_n = tn;
	}
	extern volatile unsigned long long our64_alloc_ticks[3];
	extern volatile unsigned our64_alloc_calls[3];
	static unsigned long long alloc_ticks[3];
	static unsigned alloc_calls[3];
	double alloc_ms[3];
	unsigned calls[3];
	for (int c = 0; c < 3; c++) {
		unsigned long long ticks = our64_alloc_ticks[c];
		unsigned n = our64_alloc_calls[c];
		alloc_ms[c] = OSTicksToMicroseconds(ticks - alloc_ticks[c]) / 1e3;
		calls[c] = n - alloc_calls[c];
		alloc_ticks[c] = ticks;
		alloc_calls[c] = n;
	}
	report_line("  malloc and free: core 0 %.0f ms (%u calls), core 1 %.0f ms (%u), core 2 %.0f ms (%u)",
	            alloc_ms[0], calls[0], alloc_ms[1], calls[1], alloc_ms[2], calls[2]);
	/* What an hour of play fills (Harvest Moon 64 and Bomberman 64 lagged after
	 * about an hour, 2026-11-10): the heap, and the JIT area's code, its block
	 * table and free pieces, and how often a full area made room. */
	{
		extern unsigned our64_heap_allocs, our64_heap_failures, our64_jit_releases, our64_jit_released, our64_lru_resets;
		extern unsigned our64_jit_cache_bytes(void), our64_jit_cache_funcs(void);
		extern void our64_code_heap_stats(unsigned *live, unsigned *slots, unsigned *free_kb, unsigned *pieces);
		static unsigned allocs0, releases0, released0;
		unsigned live, slots, free_kb, pieces;
		our64_code_heap_stats(&live, &slots, &free_kb, &pieces);
		extern unsigned our64_tex_cache_count, our64_tex_cache_kb; /* GLideN64's Textures.cpp */
		struct mallinfo mi = mallinfo();
		report_line("  memory: heap %u KB in use of %u KB; texture cache %u textures, %u KB; generated code %u KB in %u funcs (%u blocks, table %u slots), "
		            "%u blocks made (%u failed), %u KB free in %u pieces; full, made room %u times (%u funcs out); LRU resets %u",
		            (unsigned)(mi.uordblks / 1024), (unsigned)(mi.arena / 1024), our64_tex_cache_count, our64_tex_cache_kb,
		            our64_jit_cache_bytes() / 1024,
		            our64_jit_cache_funcs(), live, slots, our64_heap_allocs - allocs0, our64_heap_failures, free_kb, pieces,
		            our64_jit_releases - releases0, our64_jit_released - released0, our64_lru_resets);
#ifndef OUR64_RELEASE
		memory_headroom((unsigned)mi.uordblks, (unsigned)mi.arena, (unsigned)mi.fordblks);
#endif
		allocs0 = our64_heap_allocs;
		releases0 = our64_jit_releases;
		released0 = our64_jit_released;
	}
	static unsigned pushed0, dropped0;
	unsigned pushed, lost, rate;
	int playing;
	audio_debug(&pushed, &lost, &rate, &playing);
	char resume[160];
	states_stats(resume, sizeof(resume));
	static unsigned dips0;
	int lowest_pm, highest_pm;
	unsigned dips;
	audio_smoothing(&lowest_pm, &highest_pm, &dips);
	report_line("  audio: %.0f frames/s pushed (%.0f dropped) at %u Hz, voices %s, played at %.1f-%.1f%%, %u dips; %s",
	            (pushed - pushed0) / s, (lost - dropped0) / s, rate, playing ? "playing" : "stopped",
	            100 + lowest_pm / 10.0, 100 + highest_pm / 10.0, dips - dips0, resume);
	dips0 = dips;
	pushed0 = pushed;
	dropped0 = lost;
	char state[256];
	player_core_state(state, sizeof(state));
	report_line("  %s", state);
	if (g_threads_at)
		player_thread_dump(g_threads_at);
	/* On the SD writer's thread: the whole log is rewritten each time, and on
	 * the CPU core that stopped the game for 0.1-2.4 s every 10 s on a slow
	 * card (Zach, 2026-10-21: odd stalls in Mario Golf at odd times). */
	if (g_writer_ok)
		writer_post(WRITER_LOG, save_log);
	else
		report_save();
	vis = g_bench.vis;
	gfx_calls = gfx_tasks_posted();
	underruns = audio_underruns();
	yields = gfx_yields();
	links = our64_gx2_links;
	link_us = our64_gx2_link_us;
	audio_wait = audio_wait_us();
	gfx_wait = gfx_event_wait_us();
	task_us = v.task_us;
	screen_us = v.screen_us;
	gpu_wait = v.gpu_wait_us;
	shown = v.frames_shown;
	dropped = v.frames_dropped;
	trimmed = v.frames_trimmed;
	fnew = v.frames_new;
	fshort = v.frames_short;
	flong = v.frames_long;
	taken = v.vis_taken;
	queue_wait = v.queue_wait_us;
	late = v.frames_late;
	cpu_wait = v.cpu_wait_us;
	for (int i = 0; i < 4; i++)
		wait_part[i] = v.cpu_wait_part_us[i];
	if (g_tv_clock)
		report_line("  TV clock pacing: %u VIs, sleeping to the vsync %.0f, %u dropped for the TV; schedule moved "
		            "%u behind, %u ahead; %u slips; %u due 2+ vsyncs on; oldest vsync %.1f ms",
		            g_tvp.n, g_tvp.sched_us * ms, video_tv_lead_dropped() - g_tvp.dropped0, g_tvp.behind, g_tvp.ahead,
		            g_tvp.slips, g_tvp.far, g_tvp.vs_age_max_us / 1e3);
	memset(&g_tvp, 0, sizeof(g_tvp));
	g_tvp.dropped0 = video_tv_lead_dropped();
	g_vi_wait_us = 0;
	g_stats_from_us = t;
}

unsigned player_vis(void) { return g_bench.vis; }

/* How long audio_push waited per VI, smoothed over about 16 VIs. */
static double g_audio_wait_per_vi;

double player_idle_left_us(void)
{
	if (audio_paces())
		return g_audio_wait_per_vi;
	OSTime due = g_next_vi + g_vi_period, now = OSGetSystemTime(); /* what new_vi will sleep until */
	return due > now ? (double)OSTicksToMicroseconds(due - now) : 0;
}

/* The speed display (Settings > Picture): speed.h's number, fed each VI.
 * The dev build logs each reading with its parts, the game's frames and how
 * often a graphics task was still decoding when a VI came (gfx_late:
 * plugins.c), to set beside what the player saw (Zach, 2026-11-12: "still
 * doesn't seem to be fully accurate for detecting slowdowns"). */
static int g_speed_on;
static speed_meter g_speed = { .shown = -1 };
static int is_pal(void);

const char *player_rom_file(void)
{
	const char *slash = strrchr(g_rom, '/');
	return slash ? slash + 1 : g_rom;
}

void player_speed_display(int on)
{
	g_speed_on = on;
	speed_restart(&g_speed);
	ui_speed(-1); /* the next game's first number is its own */
}

static void speed_tick(void)
{
	if (!g_speed_on)
		return;
	unsigned frames, wrong, skipped;
	video_hold_counts(&frames, &wrong, &skipped);
	if (!speed_vi(&g_speed, report_now_us(), g_bench.vis, frames, wrong, skipped, g_holds, is_pal() ? 50.0 : 59.94))
		return;
	ui_speed(g_speed.shown);
#ifndef OUR64_RELEASE
	static unsigned flight0, late0, game0;
	unsigned flight, late;
	gfx_late(&flight, &late);
	const unsigned game = video_game_frames();
	report_line("SPEED: %d%% shown; this second %.0f%%: %u VIs (%.1f%%), %u of %u game frames on the TV held wrong, "
	            "%u VIs the TV skipped; the game made %u frames; a graphics task in flight at %u VIs, over a whole VI at %u",
	            g_speed.shown, g_speed.raw, g_speed.vis, g_speed.speed, g_speed.wrong, g_speed.frames, g_speed.skipped,
	            game - game0, flight - flight0, late - late0);
	flight0 = flight;
	late0 = late;
	game0 = game;
#endif
}

void new_vi(void)
{
	g_bench.vis++;
	speed_tick();
	timeline_note('V', vi_register.vi_origin, vi_register.vi_width, vi_register.vi_status, vi_register.vi_delay);
	if (g_ai_stream)
		ai_stream_tick();
	gfx_watch_vi(g_bench.vis);
	pad_read();
	cheats_wiiu_vi(); /* GameShark codes that are on, with the button as read just now */
	if (g_closing && !g_quit)
		quit(QUIT_SYSTEM);
	if (g_sweep_s && !g_quit && report_now_us() - g_sweep_t0_us >= g_sweep_s * 1e6)
		quit(QUIT_ROMS); /* the sweep's time for this game is up */
	if (g_pause_at_vi && g_bench.vis >= g_pause_at_vi) {
		g_pause_at_vi = 0;
		g_pause_wanted = 1;
	}
	if (!g_quit && !g_pause_wanted && input_waiting_port() >= 0)
		wait_for_controller();
	/* HOME: the menu opens at the next instruction boundary, with the game captured there. */
	if (g_pause_wanted && !g_quit) {
		g_pause_wanted = 0;
		report_line("PAUSE: HOME at VI %u", g_bench.vis);
		timeline_write(); /* a frozen game is left with HOME, and the power button loses it */
		pace_write();
		states_pause();
	}
	/* Leaving: once the last resume point is captured, or after a second without the moment for it. */
	if (g_quit && (states_exit_done() || g_bench.vis - g_quit_vi >= 60))
		stop = 1;

	/* While the game sends audio, audio_push waits for room and so sets the
	 * pace. Otherwise wait until the VI is due; a frame that ran late moves
	 * the schedule instead of rushing to catch up. Either wait is idle time
	 * a resume point capture can use. */
	static double audio_waited;
	double idle_us = audio_wait_us() - audio_waited;
	audio_waited += idle_us;
	g_audio_wait_per_vi += (idle_us - g_audio_wait_per_vi) / 16;
	OSTime now = OSGetSystemTime();
	uint32_t vs_count;
	OSTime vs_t;
	if (g_tv_clock && video_tv_vsync(&vs_count, &vs_t)) {
		/* The vsync now, counted on from the last one known; this VI is due at
		 * the next of its own. Behind by more than two: the schedule moves (the
		 * game runs slower, the TV keeps pictures longer; nothing is skipped). */
		const uint32_t k_now = vs_count + (uint32_t)(now > vs_t ? (now - vs_t) / g_vi_period : 0);
		g_tv_vi_k += video_last_vi_hold(); /* the VI just run is due this many vsyncs: 2 for a PAL game's every fifth */
		const int slip = video_tv_slip();
		g_tv_vi_k += slip; /* the TV's queue is deep: one vsync more, unseen */
		g_tvp.n++;
		g_tvp.slips += slip;
		if (now > vs_t && OSTicksToMicroseconds(now - vs_t) > g_tvp.vs_age_max_us)
			g_tvp.vs_age_max_us = OSTicksToMicroseconds(now - vs_t);
		/* Behind by up to two vsyncs the CPU core catches up (kTvLeadMax in
		 * video.cpp bounds the delay that adds); more, and the schedule moves. Moving it
		 * after one vsync starved audio where Conker is CPU-bound: 10 underruns
		 * a minute instead of 1 (2026-11-05). */
		if ((int32_t)(k_now - g_tv_vi_k) > 2 || (int32_t)(g_tv_vi_k - k_now) > 4) {
			g_tvp.behind += (int32_t)(k_now - g_tv_vi_k) > 2;
			g_tvp.ahead += (int32_t)(g_tv_vi_k - k_now) > 4;
			g_tv_vi_k = k_now;
		}
		g_tvp.far += (int32_t)(g_tv_vi_k - k_now) >= 2;
		g_next_vi = vs_t + (OSTime)(int32_t)(g_tv_vi_k - vs_count) * g_vi_period;
		if (g_next_vi > now) {
			OSSleepTicks(g_next_vi - now);
			g_tvp.sched_us += OSTicksToMicroseconds(g_next_vi - now);
			g_vi_wait_us += OSTicksToMicroseconds(g_next_vi - now);
			idle_us += OSTicksToMicroseconds(g_next_vi - now);
		}
	} else if (audio_paces()) {
		/* Audio sets the pace only while it blocks: a game sending a trickle
		 * (Perfect Dark and Conker loading, 2,000 frames/s of 22,000) never
		 * fills the queue, and VIs ran at 250-320/s. A VI clock 1.25 times
		 * real time caps it, leaving audio the room it needs: never more than
		 * 2 VIs ahead. Once the ring is full the clock keeps real time:
		 * Chameleon Twist makes its audio per game frame, not per VI, and at
		 * 1.25 times its frames took 2.5 VIs instead of 2, so it sent less per
		 * VI, the ring never filled and the VIs stayed at 75/s (2026-10-29). */
		g_next_vi += audio_ring_full() ? g_vi_period : g_vi_period * 4 / 5;
		if (now + 2 * g_vi_period < g_next_vi) {
			OSTime wait = g_next_vi - 2 * g_vi_period - now;
			OSSleepTicks(wait);
			g_vi_wait_us += OSTicksToMicroseconds(wait);
			idle_us += OSTicksToMicroseconds(wait);
		} else if (now > g_next_vi)
			g_next_vi = now;
	} else if ((g_next_vi += g_vi_period) > now) {
		OSSleepTicks(g_next_vi - now);
		g_vi_wait_us += OSTicksToMicroseconds(g_next_vi - now);
		idle_us += OSTicksToMicroseconds(g_next_vi - now);
	} else if (now - g_next_vi > 4 * g_vi_period)
		g_next_vi = now;
	g_vi_late = idle_us < 1000;
	/* The controllers again after the wait, so the frame the game runs next
	 * gets input from now, not from before the sleep: Smash slept ~6.7 ms a
	 * VI between the read above (HOME, pauses) and its next frame (400 ms a
	 * second, 2026-11-06). */
	if (idle_us >= 1000)
		input_read();

	double t = report_now_us();
	saves_poll(t);
	states_vi(t, idle_us);
	if (t - g_stats_from_us >= STATS_EVERY_S * 1e6)
		stats(t);
	ft_tick();
}

/* ---- hang watchdog: on core 2, so it still runs when the emulation thread
 * is stuck. Without a VI for 10 s it saves the log with where things stand. ---- */

static volatile int g_watch_on;
static int g_abort_saves;  /* test switch abort-saves (dev build: the heartbeat stops a resume point job past 5 s) */
static char g_crash_text[900];      /* the crash report (crash_report, below) */
static volatile OSTime g_crash_t;   /* when crash_after began: the watchdog shows the crash if it gets stuck */
static OSThread g_watch_thread __attribute__((aligned(16)));
static uint8_t g_watch_stack[64 * 1024] __attribute__((aligned(16)));
extern volatile long long our64_gx2_compile_start; /* gx2_GL.cpp: non-zero while CafeGLSL compiles */
extern volatile const char *our64_at_file;            /* GLideN64's our64_at.h: the last mark passed */
extern volatile int our64_at_line;
extern volatile unsigned our64_vi_w, our64_vi_h;
extern volatile const char *our64_at_files[8];      /* the last 8 marks, and saveBuffer's arguments */
extern volatile int our64_at_lines[8];
extern volatile unsigned our64_at_n;
extern volatile unsigned our64_at_arg[2];
extern volatile int our64_gpu_wait_line;            /* the GPU wait under way (its line), 0 none */
extern volatile unsigned our64_gx2_compile_vs_bytes, our64_gx2_compile_ps_bytes;

static OSThread *g_emu_thread;          /* the emulation thread, for the heartbeat's backtrace */
static uintptr_t g_emu_stack_lo, g_emu_stack_hi;

/* Where a thread is: pc, lr and the return addresses on its stack (audio_backtrace too). */
void thread_stack(const char *name, OSThread *t, uintptr_t stack_lo, uintptr_t stack_hi, char *out, unsigned size)
{
	/* Never suspended: suspending the CPU thread while it waited on the C
	 * library's handle lock left this thread stuck for good (2026-11-10). A
	 * waiting or ready (preempted) thread's registers are saved in its
	 * context, so they are read as they are; a running one's are not. */
	int n = snprintf(out, size, "%s:", name);
	const OSThreadState st = t->state;
	if (st & OS_THREAD_STATE_RUNNING) { /* on another core now: its registers are not saved */
		snprintf(out + n, size - n, " running (state %u)", (unsigned)st);
		return;
	}
	n += snprintf(out + n, size - n, " %s", st & OS_THREAD_STATE_READY ? "ready" : "waiting");
	const OSContext *c = &t->context;
	n += snprintf(out + n, size - n, " pc %08X lr %08X stack", (unsigned)c->srr0, (unsigned)c->lr);
	uintptr_t frame = c->gpr[1];
	for (int depth = 0; depth < 24 && frame >= stack_lo && frame + 8 <= stack_hi && n < (int)size; depth++) {
		const uintptr_t up = *(const uint32_t *)frame; /* the back chain */
		if (up <= frame || up + 8 > stack_hi)
			break;
		n += snprintf(out + n, size - n, " %08X", (unsigned)*(const uint32_t *)(up + 4));
		frame = up;
	}
}

#ifndef OUR64_RELEASE
/* Every thread in the process (Our64's, the system's, Aroma plugins'), each
 * second: the CPU time each used since the last call. During a stall, the
 * ones that used any are logged. An SD writer job compressing on core 2 crawled
 * and audio tasks there waited 13-45 ms to start while none of Our64's threads
 * on core 2 used the time (Harvest Moon 64, 2026-11-10): this names what did. */
#define CENSUS_MAX 128
static struct { OSThread *t; uint64_t ns, wakes; } g_census[CENSUS_MAX];
static unsigned g_census_n;

static void thread_census(int log)
{
	OSThread *t = OSGetCurrentThread();
	OSThreadLink link;
	for (int guard = 0; guard < 512; guard++) { /* to the head of the active list */
		OSGetActiveThreadLink(t, &link);
		if (!link.prev)
			break;
		t = link.prev;
	}
	uint64_t total = 0;
	unsigned walked = 0;
	for (int guard = 0; t && guard < CENSUS_MAX; guard++) {
		const uint64_t ns = t->coreTimeConsumedNs, wakes = t->wakeCount;
		walked++;
		if (log == 2) { /* once, to check the walk: every thread with its raw counters */
			const char *name = OSGetThreadName(t);
			report_line("  census: %s: %llu ns, %llu wakes, priority %d, cores %X, state %u", name ? name : "?",
			            (unsigned long long)ns, (unsigned long long)wakes, (int)t->priority, (unsigned)(t->attr & 7),
			            (unsigned)t->state);
		}
		unsigned k = 0;
		while (k < g_census_n && g_census[k].t != t)
			k++;
		if (k == g_census_n && g_census_n < CENSUS_MAX) {
			g_census[g_census_n].t = t;
			g_census[g_census_n].ns = ns;
			g_census[g_census_n++].wakes = wakes;
		} else if (k < g_census_n) {
			const uint64_t d = ns - g_census[k].ns, dw = wakes - g_census[k].wakes;
			g_census[k].ns = ns;
			g_census[k].wakes = wakes;
			total += d;
			/* coreTimeConsumedNs stays 0 on the console; wakes are counted */
			/* coreTimeConsumedNs reads 0, and a read racing its update gave 274 ms then
			 * 2^64 - 273 ms for ftpiiu (2026-11-10): wakes only */
			(void)d;
			if (log && dw >= 20) {
				const char *name = OSGetThreadName(t);
				report_line("  thread %s: %llu wakes in the last second; priority %d, cores %X, state %u",
				            name ? name : "?", (unsigned long long)dw, (int)t->priority, (unsigned)(t->attr & 7),
				            (unsigned)t->state);
			}
			/* A thread on core 2 that wants to run and ranks above the SD writer
			 * (internal 88; the audio thread is 82): where it is. During a stall
			 * a 2.6 ms loop at internal 64 ran at full speed, so what holds the
			 * writer and audio back ranks between them (2026-11-10). */
			if (log && t != OSGetCurrentThread() && (t->attr & 4) && (t->state & OS_THREAD_STATE_READY) &&
			    t->priority < 88) {
				char where[512];
				const char *name = OSGetThreadName(t);
				thread_stack(name ? name : "?", t, (uintptr_t)t->stackEnd, (uintptr_t)t->stackStart, where, sizeof(where));
				report_line("  ready above the writer on core 2: %s (priority %d)", where, (int)t->priority);
			}
		}
		OSGetActiveThreadLink(t, &link);
		t = link.next;
	}
	(void)total;
	if (log)
		report_line("  threads: %u found", walked);
}

/* Spin probes: a priority 0 thread on each core times the same fixed loop
 * once a second. Only interrupts and the kernel outrank it, so a probe that
 * takes longer than usual says they took that core's time. */
static volatile uint32_t g_probe_us[3];
static uint32_t g_hb_us; /* how long the last heartbeat took (core 2, above every app thread): slower means interrupts or the system took core 2 */
static OSThread g_probe_thread[3] __attribute__((aligned(16)));
static uint8_t g_probe_stack[3][16 * 1024] __attribute__((aligned(16)));

static int probe(int core, const char **argv)
{
	(void)argv;
	for (;;) { /* for the whole run: started once, never joined */
		OSSleepTicks(OSSecondsToTicks(1));
		const OSTime t0 = OSGetSystemTime();
		for (volatile uint32_t i = 0; i < 400000; i++)
			;
		g_probe_us[core] = (uint32_t)OSTicksToMicroseconds(OSGetSystemTime() - t0);
	}
	return 0;
}

static void probes_start(void)
{
	static int started;
	if (started++)
		return;
	{ /* no-probes: none, to see whether the probes' wake-ups each second keep the stall away (2026-11-10) */
		char path[256];
		struct stat st;
		const char *root = report_sd_root();
		snprintf(path, sizeof(path), "%s/no-probes", root ? root : "");
		if (root && !stat(path, &st)) {
			report_line("TEST: no spin probes (no-probes)");
			return;
		}
	}
	for (int c = 0; c < 3; c++)
		if (OSCreateThread(&g_probe_thread[c], probe, c, NULL, g_probe_stack[c] + sizeof(g_probe_stack[c]),
		                   sizeof(g_probe_stack[c]), 0, (OSThreadAttributes)(1u << c))) {
			OSSetThreadName(&g_probe_thread[c], "Our64 probe");
			OSResumeThread(&g_probe_thread[c]);
		}
}

/* Each second of play, one line over UDP and into the log: which part keeps
 * going and which stops. Harvest Moon 64 slowed for 10 s and then everything
 * stopped, the watchdog and the FTP server too, with nothing logged
 * (2026-11-10). Below 40 VIs in a second, where the CPU and audio threads are. */
static volatile unsigned g_hb_count;   /* heartbeats finished (black box) */
static volatile OSTime g_hb_start_t, g_hb_end_t; /* when the last one began and ended */
extern volatile OSThread *our64_ml_owner; /* alloc_stats.c: malloc's lock, its holder and since when */
extern volatile unsigned our64_ml_core, our64_ml_lr;
extern volatile OSTime our64_ml_since;
/* How long another thread has held malloc's lock (0: nobody, or this thread). */
static unsigned malloc_lock_held_ms(void)
{
	const OSTime since = our64_ml_since;
	if (!since || our64_ml_owner == (volatile OSThread *)OSGetCurrentThread())
		return 0;
	return (unsigned)OSTicksToMilliseconds(OSGetSystemTime() - since);
}

static void heartbeat(void)
{
	static uint32_t vis;
	static unsigned slow_traces;
	extern double audio_task_running_s(void);
	extern void audio_backtrace(char *out, unsigned size);
	const uint32_t v = g_bench.vis;
	const int dv = (int)(v - vis);
	vis = v;
	if (!g_running)
		return;
	unsigned cmd;
	const double busy = video_busy_s(&cmd);
	extern volatile unsigned our64_hle_oob, our64_hle_oob_addr, our64_hle_bad_lists, our64_hle_abi_v; /* rsp_hle */
	report_line("HB %.0f s: VI %u (+%d)%s; audio task %.1f ms; writer slot %d for %.0f ms; slowest log send %.1f ms; "
	            "graphics core on one command %.2f s; spin us core 0 %u, 1 %u, 2 %u; sends by core %.1f/%.1f/%.1f ms, "
	            "last heartbeat took %.1f ms; "
	            "audio past RAM %u (last 0x%X), bad lists %u, ABI %08X",
	            report_now_us() / 1e6, (unsigned)v, dv, g_paused ? " paused" : "", audio_task_running_s() * 1e3,
	            writer_job_slot(), writer_job_ms(), report_send_max_us() / 1e3, busy, (unsigned)g_probe_us[0],
	            (unsigned)g_probe_us[1], (unsigned)g_probe_us[2], report_send_core_max_us(0) / 1e3,
	            report_send_core_max_us(1) / 1e3, report_send_core_max_us(2) / 1e3, g_hb_us / 1e3, our64_hle_oob, our64_hle_oob_addr,
	            our64_hle_bad_lists, our64_hle_abi_v);
	/* A resume point job past 5 s is told once, not stopped: stopping one on core 2
	 * did not bring the core back (2026-11-10), and on core 0 a heavy game's
	 * normal job takes 1-1.5 s (Banjo-Tooie). The test switch abort-saves stops it
	 * at 5 s instead. */
	static int long_told;
	if (writer_job_slot() == WRITER_RESUME && writer_job_ms() > 5000) {
		if (!long_told++) {
			report_line("SAFETY: a resume point job has run %.0f ms (normal under 1.5 s)%s", writer_job_ms(),
			            g_abort_saves ? ": aborting it" : "");
			if (g_abort_saves)
				statefile_abort = 1;
		}
	} else
		long_told = 0;
	static unsigned census_logs, beats;
	const int stalled = writer_job_ms() > 2000 || (!g_paused && dv < 40);
	if (writer_job_ms() > 2000) {
		/* Only in a stall, so nothing changes before one: the fixed loop the spin
		 * probes time (2.6 ms on a free core), here on core 2 above every app
		 * thread. Longer means the system or interrupts took core 2's time. */
		const OSTime t0 = OSGetSystemTime();
		for (volatile uint32_t i = 0; i < 400000; i++)
			;
		report_line("  core 2 spin in a stall: %u us (2.6 ms on a free core)",
		            (unsigned)OSTicksToMicroseconds(OSGetSystemTime() - t0));
	}
	thread_census(++beats == 20 ? 2 : stalled && census_logs < 30);
	census_logs += stalled;
	if (writer_job_ms() > 2000 && slow_traces < 40) { /* an SD job that does not end: where the writer waits */
		extern void writer_backtrace(char *out, unsigned size);
		char where[512];
		writer_backtrace(where, sizeof(where));
		report_line("  %s", where);
	}
	if (!g_paused && dv < 40 && slow_traces < 40) {
		slow_traces++;
		char where[512];
		if (g_emu_thread) {
			thread_stack("CPU thread", g_emu_thread, g_emu_stack_lo, g_emu_stack_hi, where, sizeof(where));
			report_line("  %s (code at %08X)", where, (unsigned)(uintptr_t)&heartbeat);
		}
		audio_backtrace(where, sizeof(where));
		report_line("  %s", where);
	}
	/* One graphics command for over a second while the game runs on at full
	 * speed: the picture stops, no second is slow, so nothing above logs it.
	 * OoTMM, 2026-11-25: 7.6 s on one command at about 6110 s, cause unknown.
	 * Where the graphics core is, each second it stays (40 a launch). */
	static unsigned stuck_traces;
	if (busy >= 1.0 && stuck_traces < 40) {
		stuck_traces++;
		extern void video_backtrace(char *out, unsigned size);
		char where[512];
		video_backtrace(where, sizeof(where));
		report_line("  STUCK: graphics core %.1f s on one command (type %u), passed %s:%d last; %s", busy, cmd,
		            (const char *)our64_at_file, our64_at_line, where);
	}
	/* A slow second's lines go to the card at once: the log is saved every
	 * 10 s by the SD writer, and a game that stuttered to a stop left nothing
	 * of its last seconds, nor a watchdog line in the 2 minutes after (Harvest
	 * Moon 64, 2026-11-14). Saved before the heap is read (mallinfo takes
	 * malloc's lock, which a stuck thread may hold) and again after. */
	/* The watchdog must never wait here: its 5 s check that shows a crash's
	 * text comes after this, and a save that waits on another thread's save
	 * (the save lock) or on malloc's lock (fopen, mallinfo) stopped it for good,
	 * with nothing more on the card (the freezes of 2026-11-19 and 11-22 fit
	 * that). So these saves are skipped while either is held, and say so. They
	 * go to the SD writer on core 0, not from here on core 2: SD jobs on core 2
	 * froze the console about once in 540 (Harvest Moon 64, 2026-11-10), and
	 * the second in which the pause menu closes is often a slow one, so a
	 * resume from HOME often made one (OoTMM froze within 10 s of a resume,
	 * 2026-11-22; whether that second was slow is not in its log).
	 * The black box (blackbox.c) covers a writer that is stuck. */
	static unsigned slow_saves;
	if (!g_paused && dv < 40 && slow_saves < 300) {
		slow_saves++;
		char state[256];
		player_core_state(state, sizeof(state));
		report_line("  SLOW: graphics core passed %s:%d last (command type %u); %s", (const char *)our64_at_file,
		            our64_at_line, cmd, state);
		const unsigned ml = malloc_lock_held_ms();
		uint32_t save_core = 0;
		const uint32_t save_ms = report_save_busy_ms(&save_core);
		if (ml > 200 || save_ms > 200) {
			report_line("  SLOW: not saved: malloc's lock held %u ms (core %u, called from %08X), a log save under way %u ms (core %u)",
			            ml, ml ? our64_ml_core : 0, ml ? our64_ml_lr : 0, (unsigned)save_ms, (unsigned)save_core);
		} else {
			struct mallinfo mi = mallinfo();
			report_line("  SLOW: heap %u KB in use of %u KB taken from the system, %u KB free in it",
			            (unsigned)(mi.uordblks / 1024), (unsigned)(mi.arena / 1024), (unsigned)(mi.fordblks / 1024));
			if (g_writer_ok)
				writer_post(WRITER_LOG, save_log);
			else
				report_try_save();
		}
	}
}

/* The black box's record (blackbox.c), once a second on core 0: only reads,
 * integers, no lock taken and no allocation, so it is written whatever else
 * waits. "-" for a field that does not apply. */
static unsigned ms_since(OSTime t) { return t ? (unsigned)OSTicksToMilliseconds(OSGetSystemTime() - t) : 0; }
static int thread_brief(char *out, unsigned size, const char *what, const OSThread *t)
{
	if (!t)
		return snprintf(out, size, " | %s -", what);
	const OSThreadState st = t->state;
	if (st & OS_THREAD_STATE_RUNNING)
		return snprintf(out, size, " | %s running", what);
	return snprintf(out, size, " | %s %s pc %08X lr %08X", what, st & OS_THREAD_STATE_READY ? "ready" : "waiting",
	                (unsigned)t->context.srr0, (unsigned)t->context.lr);
}
void player_blackbox_line(char *out, unsigned size, unsigned seq)
{
	extern double audio_task_running_s(void);
	extern unsigned our64_tex_cache_count, our64_tex_cache_kb;
	extern unsigned our64_jit_cache_bytes(void);
	int n = snprintf(out, size, "BB %u at %u ms: VI %u%s%s", seq, (unsigned)OSTicksToMilliseconds(OSGetSystemTime()),
	                 (unsigned)g_bench.vis, g_paused ? " paused" : "", g_running ? "" : " no game");
	/* the heartbeat (watchdog thread, core 2): how many, since the last ended, and one under way */
	const OSTime hs = g_hb_start_t, he = g_hb_end_t;
	n += snprintf(out + n, size - n, " | HB %u, %u ms ago%s", g_hb_count, ms_since(he), hs > he ? ", one under way" : "");
	if (hs > he && ms_since(hs) > 1500)
		n += snprintf(out + n, size - n, " for %u ms", ms_since(hs));
	if (n < (int)size)
		n += thread_brief(out + n, size - n, "watchdog", &g_watch_thread);
	if (n < (int)size)
		n += thread_brief(out + n, size - n, "CPU", g_emu_thread);
	unsigned cmd = 0;
	const double busy = video_busy_s(&cmd);
	const char *f = (const char *)our64_at_file, *b = f ? strrchr(f, '/') : NULL;
	if (n < (int)size)
		n += snprintf(out + n, size - n, " | graphics core %u ms in a command (type %u), at %s:%d; GPU submitted %llu done %llu",
		              (unsigned)(busy * 1e3), cmd, b ? b + 1 : (f ? f : "-"), our64_at_line,
		              (unsigned long long)GX2GetLastSubmittedTimeStamp(), (unsigned long long)GX2GetRetiredTimeStamp());
	uint32_t save_core = 0;
	const uint32_t save_ms = report_save_busy_ms(&save_core);
	const OSTime ml = our64_ml_since;
	const OSThread *owner = (const OSThread *)our64_ml_owner;
	const char *oname = ml && owner ? OSGetThreadName((OSThread *)owner) : NULL;
	if (n < (int)size)
		n += snprintf(out + n, size - n, " | audio task %u ms; writer slot %d for %u ms; log save %u ms (core %u)",
		              (unsigned)(audio_task_running_s() * 1e3), writer_job_slot(), (unsigned)writer_job_ms(),
		              (unsigned)save_ms, (unsigned)save_core);
	if (n < (int)size)
		n += snprintf(out + n, size - n, " | malloc lock %u ms, core %u, %s, from %08X", ms_since(ml),
		              ml ? our64_ml_core : 0, ml ? (oname ? oname : "?") : "-", ml ? our64_ml_lr : 0);
	const unsigned limit_kb = g_sbrk_limit / 1024, arena_kb = (unsigned)(__malloc_current_mallinfo.arena / 1024);
	if (n < (int)size)
		n += snprintf(out + n, size - n, " | heap taken %u KB of %u KB (in use %u KB, free inside %u KB at the last stats); "
		              "MEM2 %u KB, MEM1 %u KB; textures %u, %u KB; GX2 surfaces %u, %u failed; code %u KB",
		              arena_kb, limit_kb, g_bb_inuse_kb, g_bb_free_kb, g_bb_mem2_kb, g_bb_mem1_kb, our64_tex_cache_count,
		              our64_tex_cache_kb, our64_gx2_surf_made, our64_gx2_surf_failed, our64_jit_cache_bytes() / 1024);
	if (n < (int)size)
		n += snprintf(out + n, size - n, " | spin us %u %u %u", (unsigned)g_probe_us[0], (unsigned)g_probe_us[1],
		              (unsigned)g_probe_us[2]);
	/* a crash whose report is under way (crash_after): its first line, in case nothing else reaches the card */
	if (g_crash_t && n < (int)size) {
		const char *nl = strchr(g_crash_text, '\n');
		const int len = nl ? (int)(nl - g_crash_text) : (int)strlen(g_crash_text);
		snprintf(out + n, size - n, " | crash %u ms ago: %.*s", ms_since(g_crash_t), len < 300 ? len : 300, g_crash_text);
	}
}
#endif

/* GLideN64's call when it ends one of Rayman 2's graphics tasks at 2 s, on
 * the graphics core; the watchdog logs it. A developer build first writes
 * the memory the list was read from, once a run. */
static volatile unsigned g_tasks_cut, g_tasks_cut_told, g_task_cut_cmds;
static const char *g_task_cut_dump = "";
void our64_task_cut(unsigned cmds)
{
#ifndef OUR64_RELEASE
	static int dumped;
	if (!dumped) {
		dumped = 1;
		extern int our64_dl_dump(const char *path); /* GLideN64 RSP.cpp */
		g_task_cut_dump = our64_dl_dump("/vol/external01/" OUR64_ROOT "/dl-dump.bin") ?
			"; writing sd:/wiiu/our64/dl-dump.bin failed" : "; its memory is in sd:/wiiu/our64/dl-dump.bin";
	}
#endif
	g_task_cut_cmds = cmds;
	g_tasks_cut++;
}

static int watchdog(int argc, const char **argv)
{
	(void)argc; (void)argv;
	uint32_t last_vis = 0;
	int quiet_s = 0;
	unsigned tick = 0;
	while (g_watch_on) {
		OSSleepTicks(OSSecondsToTicks(1));
		/* Rayman 2's tasks ended at 2 s (GLideN64 RSP.cpp, issue 43) */
		if (g_tasks_cut != g_tasks_cut_told) {
			g_tasks_cut_told = g_tasks_cut;
			report_line("RAYMAN 2: a graphics task ran past its limit (%u commands), ended there so the game goes on; %u this run%s",
			            g_task_cut_cmds, g_tasks_cut, g_task_cut_dump);
			report_save();
		}
#ifndef OUR64_RELEASE
		/* The crash check below, first too: the heartbeat logs and saves, and
		 * a crash's report may hold what those wait on (see heartbeat). */
		if (g_crash_t && OSGetSystemTime() - g_crash_t > OSSecondsToTicks(5))
			OSFatal(g_crash_text);
		{
			const OSTime hb_t0 = OSGetSystemTime();
			g_hb_start_t = hb_t0;
			heartbeat();
			g_hb_end_t = OSGetSystemTime();
			g_hb_count++;
			g_hb_us = (uint32_t)OSTicksToMicroseconds(g_hb_end_t - hb_t0);
		}
#endif
		if (++tick % 5)
			continue; /* the checks below every 5 s */
		/* A crash whose report has not reached OSFatal in 5 s waits on a lock the
		 * crashed thread held (malloc's, the log's): the screen froze on the game
		 * with a tone and nothing logged (Harvest Moon 64, 2026-11-10). Shown
		 * from here, its text is on the screen at least. */
		if (g_crash_t && OSGetSystemTime() - g_crash_t > OSSecondsToTicks(5))
			OSFatal(g_crash_text);
		/* An audio task that never ends holds core 2 (see audio_task_running_s):
		 * every line goes out (UDP too) before the save, which may wait on the
		 * writer stuck behind it on core 2. */
		extern double audio_task_running_s(void);
		extern void audio_backtrace(char *out, unsigned size);
		const double au = audio_task_running_s();
		if (au >= 5 && (int)au % 10 < 5) {
			report_line("WATCHDOG: the audio task on core 2 has run for %.0f s (VI %u)", au, (unsigned)g_bench.vis);
			if (au < 10) {
				char where[512];
				audio_backtrace(where, sizeof(where));
				report_line("  %s (code at %08X)", where, (unsigned)(uintptr_t)&watchdog);
			}
			report_save();
		}
		uint32_t v = g_bench.vis;
		/* only while a game runs: menus, a missing controller and loading (a resume point took 7.5 s) are not hangs */
		quiet_s = v == last_vis && g_running && !g_paused ? quiet_s + 5 : 0;
		last_vis = v;
		/* The CPU core runs on while the graphics core is stuck, so this is a check of its own. */
		unsigned cmd;
		double busy = video_busy_s(&cmd);
		if (busy >= 10 && (int)busy % 10 < 5) {
			report_line("WATCHDOG: graphics core in one command (type %u: 0 call, 1 task, 2 VI) for %.0f s%s", cmd,
			            busy, our64_gx2_compile_start ? ", compiling a shader" : "");
			/* GLideN64's last mark, the VI size and the heap: safe to read, so first */
			struct mallinfo mi = mallinfo();
			report_line("  graphics core passed %s:%d last; VI %ux%u; heap %u KB in use of %u KB taken from the system",
			            (const char *)our64_at_file, our64_at_line, our64_vi_w, our64_vi_h, (unsigned)(mi.uordblks / 1024),
			            (unsigned)(mi.arena / 1024));
			/* Rayman 2 (issue 43): the stack read below hung this thread, so
			 * first the marks before the last, the GPU wait under way and
			 * whether the GPU still finishes work. */
			{
				char trail[400];
				int tn = 0;
				const unsigned at = our64_at_n;
				for (unsigned k = at >= 8 ? at - 8 : 0; k < at && tn < (int)sizeof(trail) - 1; k++) {
					const char *f = (const char *)our64_at_files[k & 7];
					const char *b = f ? strrchr(f, '/') : NULL;
					tn += snprintf(trail + tn, sizeof(trail) - tn, " %s:%d", b ? b + 1 : (f ? f : "?"), our64_at_lines[k & 7]);
				}
				trail[sizeof(trail) - 1] = 0;
				report_line("  marks, oldest first:%s", tn ? trail : " none");
				report_line("  saveBuffer last: address %06X width %u format %u size %u cfb %u; GPU wait: %s%d",
				            our64_at_arg[0] & 0xFFFFFF, our64_at_arg[1] >> 16, (our64_at_arg[1] >> 8) & 0xFF,
				            (our64_at_arg[1] >> 1) & 0x7F, our64_at_arg[1] & 1,
				            our64_gpu_wait_line ? "under way at the last mark, line " : "none ", our64_gpu_wait_line);
				const unsigned long long sub = GX2GetLastSubmittedTimeStamp(), ret = GX2GetRetiredTimeStamp();
				report_line("  GPU: submitted %llu, finished %llu (%llu behind)", sub, ret, sub - ret);
				extern void our64_dl_state(char *out, unsigned size); /* GLideN64 RSP.cpp */
				char dl[300];
				our64_dl_state(dl, sizeof(dl));
				report_line("  %s", dl);
				report_save();
#ifndef OUR64_RELEASE
				/* once a run: the memory the stuck list is read from (8 MB) */
				static int dl_dumped;
				if (!dl_dumped) {
					dl_dumped = 1;
					extern int our64_dl_dump(const char *path); /* GLideN64 RSP.cpp */
					const OSTime t0 = OSGetSystemTime();
					const int r = our64_dl_dump("/vol/external01/" OUR64_ROOT "/dl-dump.bin");
					report_line("  memory written to sd:/wiiu/our64/dl-dump.bin: %d in %u ms", r,
					            (unsigned)OSTicksToMilliseconds(OSGetSystemTime() - t0));
					report_save();
				}
#endif
			}
			if (busy < 15) { /* then its stack, once: stopping it can hang this thread too */
				report_line("  reading the graphics core's stack next (no more lines: that read hung)");
				report_save();
				char where[512];
				video_backtrace(where, sizeof(where));
				report_line("  %s (code at %08X)", where, (unsigned)(uintptr_t)&watchdog);
				report_save();
			}
		}
		if (quiet_s < 10 || quiet_s % 10)
			continue;
		long long c = our64_gx2_compile_start;
		char state[256];
		player_core_state(state, sizeof(state));
		if (c)
			report_line("WATCHDOG: no VI for %d s, in a shader compile for %.1f s (vertex %u bytes, pixel %u bytes)",
			            quiet_s, (double)OSTicksToMicroseconds(OSGetSystemTime() - (OSTime)c) / 1e6,
			            our64_gx2_compile_vs_bytes, our64_gx2_compile_ps_bytes);
		else
			report_line("WATCHDOG: no VI for %d s, not compiling a shader", quiet_s);
		report_line("  %s", state);
		report_save();
	}
	return 0;
}

static void watchdog_start(void)
{
	g_watch_on = 1;
#ifndef OUR64_RELEASE
	probes_start();
#endif
	/* Priority 0, above every thread of ours: at 20 an audio task stuck at 18 on
	 * core 2 kept it from ever running (Harvest Moon 64, 2026-11-10). It sleeps
	 * a second at a time. */
	if (OSCreateThread(&g_watch_thread, watchdog, 0, NULL, g_watch_stack + sizeof(g_watch_stack),
	                   sizeof(g_watch_stack), 0, OS_THREAD_ATTRIB_AFFINITY_CPU2))
		OSResumeThread(&g_watch_thread);
}

static void watchdog_stop(void)
{
	g_watch_on = 0;
	int ret;
	OSJoinThread(&g_watch_thread, &ret);
}

/* ---- small data base for generated code ---- */

static int sda_setup(void)
{
	struct { const void *p; unsigned n; } v[] = {
		{ reg, sizeof(long long) * 34 }, { reg_cop0, 4 * 32 },
		{ reg_cop1_simple, 4 * 32 }, { reg_cop1_double, 4 * 32 },
		{ reg_cop1_fgr_64, 8 * 32 }, { &llbit, 4 }, { &local_rs32, 4 },
		{ &FCR31, 4 }, { &last_addr, 4 }, { &next_interupt, 4 },
		{ &nextLRU, 4 }, { &noCheckInterrupt, 4 }, { &two16, 4 },
		{ &our64_cvt_tmp, 8 }, { &our64_cvt_magic, 8 },
	};
	uintptr_t first = ~(uintptr_t)0, end = 0;
	for (unsigned i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
		uintptr_t a = (uintptr_t)v[i].p;
		if (a < first) first = a;
		if (a + v[i].n > end) end = a + v[i].n;
	}
	if (end - first > 0xFFF0)
		return -1;
	our64_sda_base = (char *)first + 0x8000;
	return 0;
}

/* ---- crash report: saved to SD before Cafe OS stops the app ---- */

static const char *where(uint32_t a)
{
	uint32_t base = (uint32_t)our64_jit_heap_start() - 64 * 1024;
	if (a >= base && a < base + our64_jit_heap_size() + 64 * 1024) return "generated code";
	if (a >= 0x02000000 && a < 0x10000000) return "app code";
	return "elsewhere";
}

/* A crash. The exception callback runs for every core, where taking a lock
 * or touching the SD card can wait forever (the console froze with nothing
 * logged, 2026-10-17): it only notes what happened, then sends the thread
 * on, on a stack of its own, to crash_after, which logs it in the open and
 * shows it with OSFatal. */
static volatile int g_crashing;
static uint8_t g_crash_stack[64 * 1024] __attribute__((aligned(16)));

static void crash_after(void)
{
	g_crash_t = OSGetSystemTime();
	report_line("%s", g_crash_text);
	extern void gfx_notes_report(const char *prefix, unsigned n);
	gfx_notes_report("CRASH: ", 16); /* the last RSP tasks and interrupts before it */
	report_save();
	OSFatal(g_crash_text);
}

static BOOL crash_report(const char *what, OSContext *c)
{
	if (__sync_lock_test_and_set(&g_crashing, 1))
		return FALSE; /* a crash while handling one: the system's own handling */
	snprintf(g_crash_text, sizeof(g_crash_text),
	         "CRASH: %s at 0x%08X (%s), lr 0x%08X (%s), dar 0x%08X, dsisr 0x%08X\n"
	         "CRASH: r1 0x%08X r3 0x%08X r4 0x%08X r13 0x%08X; N64 PC 0x%08X; this code is at 0x%08X\n"
	         "CRASH: thread %s on core %u",
	         what, (unsigned)c->srr0, where(c->srr0), (unsigned)c->lr, where(c->lr), (unsigned)c->dar,
	         (unsigned)c->dsisr, (unsigned)c->gpr[1], (unsigned)c->gpr[3], (unsigned)c->gpr[4], (unsigned)c->gpr[13],
	         (unsigned)interp_addr, (unsigned)(uintptr_t)&crash_report,
	         OSGetThreadName(OSGetCurrentThread()) ? OSGetThreadName(OSGetCurrentThread()) : "?", OSGetCoreId());
	/* The calls that led here: the stack's back chain, return addresses only. */
	int n = (int)strlen(g_crash_text);
	n += snprintf(g_crash_text + n, sizeof(g_crash_text) - n, "\nCRASH: stack");
	uint32_t sp = c->gpr[1];
	for (int depth = 0; depth < 20 && n < (int)sizeof(g_crash_text) - 10; depth++) {
		if (sp < 0x10000000 || sp >= 0x50000000 || (sp & 7))
			break;
		uint32_t up = *(const uint32_t *)(uintptr_t)sp;
		if (up <= sp || up - sp > 0x100000)
			break;
		n += snprintf(g_crash_text + n, sizeof(g_crash_text) - n, " %08X", *(const uint32_t *)(uintptr_t)(up + 4));
		sp = up;
	}
	c->srr0 = (uint32_t)(uintptr_t)&crash_after;
	c->gpr[1] = (uint32_t)(uintptr_t)(g_crash_stack + sizeof(g_crash_stack) - 64);
	return TRUE;
}

static BOOL on_dsi(OSContext *c)     { return crash_report("DSI (bad data access)", c); }
static BOOL on_isi(OSContext *c)     { return crash_report("ISI (bad code address)", c); }
static BOOL on_program(OSContext *c) { return crash_report("program exception (illegal or trap instruction)", c); }
static BOOL on_align(OSContext *c)   { return crash_report("alignment exception", c); }

static void crash_handlers_install(void)
{
	OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_DSI, on_dsi);
	OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_ISI, on_isi);
	OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_PROGRAM, on_program);
	OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_ALIGNMENT, on_align);
}

/* ---- the ROM ---- */


/* Switches on the SD card for testing: sd:/wiiu/our64/threads.txt,
 * interpreter, sync-gfx, no-jr-cache, capture-at-start, tlb-links, count-per-op, frame-floor. */
static void read_test_switches(const char *root)
{
	char path[256];
	struct stat st;
	snprintf(path, sizeof(path), "%s/threads.txt", root);
	FILE *f = fopen(path, "r");
	if (f) {
		if (fscanf(f, "%lx", &g_threads_at) != 1) g_threads_at = 0;
		fclose(f);
	}
	snprintf(path, sizeof(path), "%s/interpreter", root);
	g_interpreter = !stat(path, &st);
	snprintf(path, sizeof(path), "%s/timeline", root);
	g_timeline_on = !stat(path, &st);
	snprintf(path, sizeof(path), "%s/audio-dump", root);
	g_audio_dump_on = !stat(path, &st);
	snprintf(path, sizeof(path), "%s/sync-gfx", root);
	g_sync_switch = !stat(path, &st);
	snprintf(path, sizeof(path), "%s/sync-before", root);
	g_sync_before = !stat(path, &st);
	/* task-limit-ms: Rayman 2's graphics tasks end at this many ms, not
	 * 2000, so the end path runs in normal play (issue 43). */
	snprintf(path, sizeof(path), "%s/task-limit-ms", root);
	f = fopen(path, "r");
	if (f) {
		unsigned ms = 0;
		if (fscanf(f, "%u", &ms) == 1 && ms) {
			extern void our64_set_task_limit_ms(unsigned ms); /* GLideN64 RSP.cpp */
			our64_set_task_limit_ms(ms);
			report_line("TEST: Rayman 2's graphics tasks end at %u ms (task-limit-ms)", ms);
		}
		fclose(f);
	}
	if (g_sync_before)
		report_line("TEST: the graphics core is idle before each graphics task is posted (sync-before)");
	/* probe-overlap: Perfect Dark runs without the CPU waiting for each
	 * graphics task, and GLideN64 writes nothing into RDRAM (the color and
	 * depth copies, the software depth, fills, the depth-line copy). If the
	 * intro survives, the no-wait crash is a late RDRAM write; if not, the
	 * yield protocol is the suspect (2026-10-29). */
	snprintf(path, sizeof(path), "%s/probe-overlap", root);
	g_probe_overlap = !stat(path, &st);
	if (g_probe_overlap) {
		extern int our64_rdram_writes; /* GLideN64's FrameBuffer.cpp */
		our64_rdram_writes = 0;
		report_line("TEST: no CPU wait for graphics tasks and no decoder writes into RDRAM (probe-overlap)");
	}
	{
		extern int our64_tlb_links; /* Not64's Recomp-Cache-Heap.c */
		snprintf(path, sizeof(path), "%s/tlb-links", root);
		g_tlb_links_switch = !stat(path, &st);
	}
	snprintf(path, sizeof(path), "%s/capture-at-start", root);
	g_capture_at_start = !stat(path, &st);
	snprintf(path, sizeof(path), "%s/edges", root);
	g_edges_switch = !stat(path, &st);
	if (g_edges_switch)
		report_line("TEST: the picture's black edges are measured in each game (edges)");
	snprintf(path, sizeof(path), "%s/abort-saves", root);
	g_abort_saves = !stat(path, &st);
	/* write-whole: a state written in one fwrite, as before slices (2026-11-10): does
	 * the one 800 KB write bring the stall back? */
	snprintf(path, sizeof(path), "%s/write-whole", root);
	if (!stat(path, &st)) {
		statefile_store_slice = 0x7FFFFFFF;
		report_line("TEST: states written in one fwrite (write-whole)");
	}
	/* resume-every: a resume point every N seconds instead of 60, so the SD
	 * takes in a few minutes the writes a long session makes (Harvest Moon 64
	 * froze with one resume point write that never ended, 2026-11-10). */
	snprintf(path, sizeof(path), "%s/resume-every", root);
	if ((f = fopen(path, "r"))) {
		double s_every = 0;
		if (fscanf(f, "%lf", &s_every) == 1 && s_every >= 1 && s_every <= 600) {
			resume_every_us = s_every * 1e6;
			report_line("TEST: a resume point every %.0f s (resume-every)", s_every);
		}
		fclose(f);
	}
	snprintf(path, sizeof(path), "%s/no-jr-cache", root);
	jr_cache_on = stat(path, &st) != 0;
	snprintf(path, sizeof(path), "%s/build-shaders", root);
	g_build_shaders = !stat(path, &st);
	snprintf(path, sizeof(path), "%s/sweep", root);
	g_sweep_s = 0;
	if ((f = fopen(path, "r"))) { /* the seconds each game plays, 30 when the file is empty */
		if (fscanf(f, "%d", &g_sweep_s) != 1 || g_sweep_s < 5 || g_sweep_s > 600)
			g_sweep_s = 30;
		fclose(f);
	}
	snprintf(path, sizeof(path), "%s/task-test", root);
	g_task_test_n = 0;
	if ((f = fopen(path, "r"))) {
		while (g_task_test_n < 8 && fscanf(f, "%d", &g_task_test[g_task_test_n]) == 1)
			g_task_test_n++;
		fclose(f);
	}
	snprintf(path, sizeof(path), "%s/count-per-op", root);
	g_count_switch = 0;
	if ((f = fopen(path, "r"))) {
		if (fscanf(f, "%d", &g_count_switch) != 1 || g_count_switch < 1 || g_count_switch > 4)
			g_count_switch = 0;
		fclose(f);
	}
	snprintf(path, sizeof(path), "%s/frame-floor", root);
	g_floor_switch = 0;
	if ((f = fopen(path, "r"))) {
		if (fscanf(f, "%d", &g_floor_switch) != 1 || g_floor_switch < 1 || g_floor_switch > FLOOR_MAX_VIS)
			g_floor_switch = 0;
		fclose(f);
		if (!g_floor_switch)
			report_line("PACE: sd:/wiiu/our64/frame-floor holds no number from 1 to %d: no floor from it", FLOOR_MAX_VIS);
	}
}

static int is_pal(void)
{
	switch (ROM_HEADER.Country_code) {
	case 'D': case 'F': case 'I': case 'P': case 'S': case 'U': case 'X': case 'Y':
		return 1;
	}
	return 0;
}

int player_is_pal(void) { return is_pal(); }

static int g_us_console; /* US region: 12-hour clock, month first */

int player_us(void) { return g_us_console; }
const char *player_title(void) { return g_title; }

/* The N64 as at power on, as Not64's own Restart Game does. The in-game save
 * memory is not touched: the saves stay. */
void player_reset_machine(void)
{
	cpuprof_restart(); /* the samples so far point at code cpu_deinit frees */
	cpu_deinit();
	free_memory();
	init_memory();
	tlb_mem2_init();
	cpu_init();
	our64_dynarec_unlink();
}

static int us_console(void)
{
	int us = 0, h = MCP_Open();
	if (h >= 0) {
		static MCPSysProdSettings p __attribute__((aligned(0x40)));
		if (MCP_GetSysProdSettings(h, &p) == 0)
			us = p.product_area == MCP_REGION_USA;
		MCP_Close(h);
	}
	return us;
}

#define BIT(s) (1u << (s))

/* Asks how the player is playing, until a controller answers (it becomes
 * player 1). Returns the mode, or -1 when HOME or the system ends it. */
static int run_prompt(our_settings *s, int damaged, const char *line)
{
	ui_view v;
	memset(&v, 0, sizeof(v));
	v.screen = UI_PROMPT;
	snprintf(v.title, sizeof(v.title), "Our ROMs");
	if (damaged)
		snprintf(v.warning, sizeof(v.warning), "Settings file damaged: your choice here replaces it.");
	snprintf(v.line, sizeof(v.line), "%s", line);
	input_menu m;
	input_read();
	input_menu_state(&m);
	prompt_init(&v.prompt, s->mode, m.type[0] >= 0);
	report_line("PROMPT: %s; last choice %s, GamePad %s", v.line, s->mode >= 0 ? mode_name(s->mode) : "none",
	            m.type[0] >= 0 ? "on" : "off");
	int touching = 0, touch_card = -1, chosen = -1, by = -1;
	g_paused = 1; /* for the watchdog: no VIs while the prompt waits */
	while (chosen < 0) {
		player_menu_wait();
		input_read();
		input_menu_state(&m);
		if (g_closing || (input_take_home() && player_ask_exit())) {
			g_paused = 0;
			return -1;
		}
		prompt_set_gamepad(&v.prompt, m.type[0] >= 0);
		for (int id = 0; id < 5 && chosen < 0; id++) {
			uint32_t p = m.pressed[id];
			if (p & (BIT(SRC_LEFT) | BIT(SRC_LSTICK_LEFT)))
				prompt_event(&v.prompt, PROMPT_LEFT, -1);
			if (p & (BIT(SRC_RIGHT) | BIT(SRC_LSTICK_RIGHT)))
				prompt_event(&v.prompt, PROMPT_RIGHT, -1);
			/* A, or 2 on a Wii Remote held sideways */
			if (p & (BIT(SRC_A) | (m.type[id] == INPUT_WIIMOTE ? BIT(SRC_2) : 0)))
				if ((chosen = prompt_event(&v.prompt, PROMPT_ACCEPT, -1)) >= 0)
					by = id;
		}
		if (chosen < 0 && m.touch && !touching) {
			touching = 1;
			touch_card = prompt_card_at(m.touch_x, m.touch_y);
			prompt_event(&v.prompt, PROMPT_TOUCH_DOWN, touch_card);
		} else if (chosen < 0 && m.touch) {
			touch_card = prompt_card_at(m.touch_x, m.touch_y);
		} else if (chosen < 0 && touching) {
			touching = 0;
			if ((chosen = prompt_event(&v.prompt, PROMPT_TOUCH_UP, touch_card)) >= 0)
				by = 0;
		}
		v.glyphs = m.last_id >= 0 ? m.type[m.last_id] : -1;
		if (chosen < 0)
			ui_show(&v);
	}
	g_paused = 0;
	report_line("PROMPT: %s chosen with controller %d (0 is the GamePad)", mode_name(chosen), by);
	if (chosen != s->mode || damaged) {
		s->mode = chosen;
		setup_start(report_sd_root(), s);
		if (setup_save_settings())
			report_line("PROMPT: settings not written");
	}
	input_claim(by);
	return chosen;
}

/* A whole screen of words: an error, with what to do and its code (docs/errors.md). */
static void show_message(const char *headline, const char *body, const char *code, int failure, const char *legend)
{
	ui_view v;
	memset(&v, 0, sizeof(v));
	v.screen = UI_MESSAGE;
	snprintf(v.headline, sizeof(v.headline), "%s", headline);
	snprintf(v.body, sizeof(v.body), "%s", body);
	snprintf(v.code, sizeof(v.code), "%s", code);
	snprintf(v.legend, sizeof(v.legend), "%s", legend);
	v.failure = failure;
	if (code[0])
		report_line("ERROR %s: %s", code, headline);
	ui_show(&v);
}

#define LEGEND_HOME " Wii U Menu"

/* ---- the running marker: a crash leaves it, so the next start can say so ---- */

static void running_mark(const char *file)
{
	char path[300];
	snprintf(path, sizeof(path), "%s/config/running", report_sd_root());
	if (!file) {
		remove(path);
		return;
	}
	FILE *f = fopen(path, "w");
	if (f) {
		fprintf(f, "%s\n", file);
		fclose(f);
	}
}

/* The game that was running when Our64 last stopped without closing, or "". */
static void running_left(char *out, unsigned size)
{
	char path[300];
	out[0] = 0;
	snprintf(path, sizeof(path), "%s/config/running", report_sd_root());
	FILE *f = fopen(path, "r");
	if (!f)
		return;
	if (fgets(out, (int)size, f))
		out[strcspn(out, "\r\n")] = 0;
	fclose(f);
	remove(path);
}

/* ---- loading ---- */

#define LOADING_MIN_S 2.0 /* cat2.jpg is always seen (Zach, 2026-10-16) */
static ui_view g_load;
static OSTime g_load_t0;
static int g_home_while_loading;

static void load_poll(void);

static void loading(const char *step, float progress)
{
	g_load.screen = UI_LOADING;
	snprintf(g_load.title, sizeof(g_load.title), "%s", g_title);
	snprintf(g_load.loading.step, sizeof(g_load.loading.step), "%s", step);
	g_load.loading.progress = progress;
	g_load.legend[0] = 0; /* nothing to press while it loads (HOME still pauses once ready) */
	ui_show(&g_load);
	load_poll();
}

/* One bar for the whole load, its words saying the step (Zach, 2026-10-17):
 * the SD card once a session (sd_ready) to 0.25, reading the ROM from there
 * to 0.6 by bytes read, the autosave to 0.7, GLideN64's saved shaders the
 * rest (ui_gfx_loading_progress). At most every tenth of a second. */
static float g_read_from = 0.02f;
extern void (*romcache_progress)(unsigned done, unsigned total);
static void reading_progress(unsigned done, unsigned total)
{
	static OSTime last;
	OSTime now = OSGetSystemTime();
	if (done < total && now - last < OSMillisecondsToTicks(100))
		return;
	last = now;
	loading("Reading the game", g_read_from + (0.6f - g_read_from) * (float)done / (float)total);
}

/* The first write in a session that needs more SD space than it freed took
 * 20 s (a resume point growing from 557 to 1102 KB; the same file's later
 * growth, 0.3 s), and every SD access waited behind it, the game's included.
 * Counting the free space first did not help (24 s, then the write still took
 * 20). So the first load of a session pays it here, in the bar: a new 2 MB
 * file is written and deleted, and the space it frees serves later writes. */
static int g_sd_ready;
static void sd_ready(void)
{
	if (g_sd_ready) {
		g_read_from = 0.02f;
		return;
	}
	g_sd_ready = 1;
	loading("Preparing the SD card", 0.02f);
	char path[320];
	snprintf(path, sizeof(path), "%s/sd-ready-%08x.tmp", report_sd_root(), (unsigned)OSGetSystemTime());
	static unsigned char block[64 * 1024];
	OSTime t0 = OSGetSystemTime();
	FILE *f = fopen(path, "wb");
	int ok = f != NULL;
	for (int i = 0; ok && i < 32; i++)
		ok = fwrite(block, 1, sizeof(block), f) == sizeof(block);
	if (f)
		ok &= fclose(f) == 0;
	double ms = OSTicksToMicroseconds(OSGetSystemTime() - t0) / 1e3;
	remove(path);
	report_line("SD: 2 MB written and deleted in %.0f ms%s (first load this session)", ms, ok ? "" : ", NOT all written");
	g_read_from = 0.25f;
	loading("Reading the game", g_read_from);
}

/* HOME during the load is kept and pauses the game once it is ready. No B
 * back to Our ROMs: the load can only stop between its steps, and a back that
 * came seconds later read as a broken promise (Zach, 2026-10-20). */
static void load_poll(void)
{
	input_read();
	if (input_take_home() && !g_home_while_loading) {
		g_home_while_loading = 1;
		snprintf(g_load.loading.step, sizeof(g_load.loading.step), "Pausing once ready");
		ui_show(&g_load);
	}
}

/* The system asked Our64 to close (power button) while it loads. */
static int loading_cancelled(void)
{
	load_poll();
	return g_closing;
}

/* ---- a zipped ROM (romzip.h) ----
 * Read on core 0, 1 MB at a time into three slots, while this thread unpacks
 * each slot straight into the ROM's buffer (design 2026-12-10: the card and
 * the unzip run at once, so a zip that barely packs loads about as fast as
 * the .z64). The buffer goes to the ROM cache (romcache_give). */
extern void romcache_give(void *buf); /* bench/source/romcache.c */
#define ZIP_SLOTS 3
#define ZIP_SLOT (1024 * 1024)
static OSThread g_zip_thread __attribute__((aligned(16)));
static uint8_t g_zip_stack[32 * 1024] __attribute__((aligned(16)));
static OSSemaphore g_zip_free, g_zip_full;
static uint8_t *g_zip_slot[ZIP_SLOTS];
static uint32_t g_zip_len[ZIP_SLOTS]; /* 0: the read failed */
static FILE *g_zip_file;
static romzip_entry g_zip_entry;
static volatile int g_zip_stop;
static OSTime g_zip_card_waited; /* the reader waiting for a free slot */

static int zip_reader(int argc, const char **argv)
{
	(void)argc; (void)argv;
	uint32_t at = 0;
	int ok = !fseek(g_zip_file, (long)g_zip_entry.data_at, SEEK_SET);
	for (int k = 0; at < g_zip_entry.packed; k = (k + 1) % ZIP_SLOTS) {
		const OSTime w = OSGetSystemTime();
		OSWaitSemaphore(&g_zip_free);
		g_zip_card_waited += OSGetSystemTime() - w;
		if (g_zip_stop)
			break; /* the unzip stopped: no more slots are read */
		const uint32_t n = g_zip_entry.packed - at < ZIP_SLOT ? g_zip_entry.packed - at : ZIP_SLOT;
		ok = ok && fread(g_zip_slot[k], 1, n, g_zip_file) == n;
		g_zip_len[k] = ok ? n : 0;
		at += n;
		OSSignalSemaphore(&g_zip_full);
		if (!ok)
			break;
	}
	return 0;
}

/* path, a .zip, unpacked into a buffer the ROM cache takes at the next
 * rom_read; *size its unpacked size. ROMZIP_OK, or why not (nothing given
 * then). progress: the loading bar follows it. */
static int zip_into_cache(const char *path, unsigned *size, int progress)
{
	const OSTime t0 = OSGetSystemTime();
	uint32_t zip_size = 0;
	int r = romzip_open(path, &g_zip_entry, NULL, &zip_size);
	if (!r)
		r = romzip_check(&g_zip_entry);
	if (!r && g_zip_entry.size <= 0x1000)
		r = ROMZIP_DAMAGED; /* no game is this small: OUR-0104, as the same file unzipped */
	if (r)
		return r;
	/* The ROM cache still holds the last game's ROM (ROMCache_load frees it
	 * only when it reads the next): freed first, or a large ROM and then a
	 * large zip need both at once (B3313's 96 MB after a 64 MB game: 163 MB).
	 * No game runs here, and ROMCache_load after this frees NULL. */
	ROMCache_deinit();
	uint8_t *rom = memalign(64, (g_zip_entry.size + 3) & ~3u);
	if (!rom)
		report_line("LOAD: no memory for the zip's ROM, %.1f MB", g_zip_entry.size / 1048576.0);
	int slots = 0;
	for (; rom && slots < ZIP_SLOTS && (g_zip_slot[slots] = memalign(64, ZIP_SLOT)); slots++)
		;
	if (rom && slots < ZIP_SLOTS)
		report_line("LOAD: no memory for the zip's read slots, %d MB", ZIP_SLOTS * ZIP_SLOT / (1024 * 1024));
	g_zip_file = rom && slots == ZIP_SLOTS ? fopen(path, "rb") : NULL;
	romzip_unpack u;
	memset(&u, 0, sizeof(u));
	r = g_zip_file ? romzip_unpack_begin(&u, &g_zip_entry, rom, 1) : ROMZIP_READ;
	OSTime unzip_waited = 0;
	g_zip_card_waited = 0;
	if (!r) {
		OSInitSemaphore(&g_zip_free, ZIP_SLOTS);
		OSInitSemaphore(&g_zip_full, 0);
		g_zip_stop = 0;
		if (!OSCreateThread(&g_zip_thread, zip_reader, 0, NULL, g_zip_stack + sizeof(g_zip_stack), sizeof(g_zip_stack), 20,
		                    OS_THREAD_ATTRIB_AFFINITY_CPU0))
			r = ROMZIP_READ;
		if (r)
			romzip_unpack_end(&u);
	} else if (g_zip_file) {
		romzip_unpack_end(&u); /* begin failed: end releases what it kept */
	}
	if (!r) {
		OSSetThreadName(&g_zip_thread, "Our64 zip read");
		OSResumeThread(&g_zip_thread);
		uint32_t taken = 0;
		for (int k = 0; !r && taken < g_zip_entry.packed; k = (k + 1) % ZIP_SLOTS) {
			const OSTime w = OSGetSystemTime();
			OSWaitSemaphore(&g_zip_full);
			unzip_waited += OSGetSystemTime() - w;
			if (!g_zip_len[k]) {
				r = ROMZIP_READ; /* the reader stopped after this slot */
				break;
			}
			r = romzip_unpack_feed(&u, g_zip_slot[k], g_zip_len[k]);
			taken += g_zip_len[k];
			OSSignalSemaphore(&g_zip_free);
			if (progress)
				reading_progress(u.out, g_zip_entry.size);
		}
		g_zip_stop = 1;
		OSSignalSemaphore(&g_zip_free); /* a reader waiting for a slot sees the stop */
		int ret;
		OSJoinThread(&g_zip_thread, &ret);
		const int end = romzip_unpack_end(&u);
		if (!r)
			r = end;
	}
	if (g_zip_file)
		fclose(g_zip_file);
	g_zip_file = NULL;
	for (int k = 0; k < slots; k++)
		free(g_zip_slot[k]);
	report_line("LOAD: ROM from zip, %.1f MB packed, %.1f MB unpacked, in %.0f ms; unzip waited %.0f ms for the card, "
	            "the card waited %.0f ms for unzip, %.0f ms into the load%s",
	            g_zip_entry.packed / 1048576.0, g_zip_entry.size / 1048576.0,
	            OSTicksToMicroseconds(OSGetSystemTime() - t0) / 1e3, OSTicksToMicroseconds(unzip_waited) / 1e3,
	            OSTicksToMicroseconds(g_zip_card_waited) / 1e3, OSTicksToMicroseconds(OSGetSystemTime() - g_load_t0) / 1e3,
	            r ? ": FAILED" : "");
	if (r) {
		free(rom);
		return r;
	}
	romcache_give(rom);
	*size = g_zip_entry.size;
	return ROMZIP_OK;
}

/* The autosave cannot be used: say why and wait for A (start fresh) or B (back). */
static int autosave_unusable(int launch, time_t when)
{
	char t[48] = "";
	if (when)
		ui_when(t, sizeof(t), time(NULL), when, g_us_console);
	const char *why = launch == LAUNCH_OTHER_VERSION ? "it was made by another Our64 version"
	                : launch == LAUNCH_OTHER_GAME ? "it belongs to another game" : "the file is damaged";
	snprintf(g_load.loading.stopped, sizeof(g_load.loading.stopped),
	         "The autosave%s%s can't be used: %s. It stays on the SD card. OUR-0301", t[0] ? " from " : "", t, why);
	ui_show(&g_load);
	input_menu m;
	input_take_home();
	for (;;) {
		player_menu_wait();
		input_read();
		input_menu_state(&m);
		if (g_closing)
			return 0;
		for (int id = 0; id < INPUT_CONTROLLERS; id++) {
			if (m.type[id] < 0)
				continue;
			const int wm = m.type[id] == INPUT_WIIMOTE;
			if (m.pressed[id] & (BIT(SRC_B) | (wm ? BIT(SRC_1) : 0)))
				return 0;
			if (m.pressed[id] & (BIT(SRC_A) | (wm ? BIT(SRC_2) : 0))) {
				g_load.loading.stopped[0] = 0;
				return 1;
			}
		}
	}
}

/* ---- one game: from its ROM to its teardown ---- */

enum { PLAY_ROMS, PLAY_EXIT, PLAY_BACK };

void player_menu_wait(void)
{
	static OSTime last;
	const OSTime frame = OSNanosecondsToTicks(16666667);
	OSTime now = OSGetSystemTime();
	if (last && now - last < frame)
		OSSleepTicks(frame - (now - last));
	last = OSGetSystemTime();
}

/* The Paks the game in play can use (gamedb.h), -1 between games. */
static int g_game_paks = -1;

static int play_game(int index)
{
	const library_game *lg = library_get(index);
	/* its file name for the end: Settings can list another ROM folder during the game (library_rescan) */
	char played[sizeof(lg->file)];
	memcpy(played, lg->file, sizeof(played));
	library_path(index, g_rom, sizeof(g_rom));
	snprintf(g_title, sizeof(g_title), "%s", lg->title);
	struct stat st;
	unsigned size = stat(g_rom, &st) ? 0 : (unsigned)st.st_size;
	memset(&g_load, 0, sizeof(g_load));
	{ /* the game's cover beside the portrait while it loads (Zach, 2026-10-20) */
		extern const roms_view *library_view(void);
		g_load.roms = library_view();
		g_load.loading.game = index;
	}
	g_load_t0 = OSGetSystemTime();
	g_home_while_loading = 0;
	g_quit = 0;
	g_exit_warned = 0;
	g_pause_wanted = 0;
	g_pause_at_vi = 0;
	loading("Reading the game", 0.02f);
	report_line("Loading %s", lg->file);
	/* This Game's Settings > Picture > Resolution, else Settings > Picture > Resolution: 720p only where the player chose it */
	video_set_lines(gameopt_draw_lines(lg->file, setup_settings()->resolution));
	report_save();

	/* Remembered as the last game and the newest recent one, and marked running until it ends. */
	our_settings s = *setup_settings();
	if (!g_sweep_s) { /* the sweep leaves Recent and the last game alone */
		settings_played(&s, lg->file);
		setup_start(report_sd_root(), &s);
		setup_save_settings();
	}

	static fileBrowser_file f;
	memset(&f, 0, sizeof(f));
	snprintf(f.name, sizeof(f.name), "%s", g_rom);
	f.size = size;
	format_mempacks();
	tlb_mem2_init();
	sd_ready();
	romcache_progress = reading_progress;
	OSTime read_t0 = OSGetSystemTime();
	const int zipped = romzip_is_zip_name(g_rom);
	const int zip_r = zipped ? zip_into_cache(g_rom, &size, 1) : ROMZIP_OK;
	f.size = size;
	int unread = zip_r || size <= 0x1000 || rom_read(&f);
	romcache_progress = NULL;
	if (!unread && !zipped) {
		double read_ms = OSTicksToMicroseconds(OSGetSystemTime() - read_t0) / 1e3;
		report_line("LOAD: ROM, %.1f MB, read in %.0f ms (%.1f MB/s), %.0f ms into the load", size / 1048576.0, read_ms,
		            read_ms > 0 ? size / 1048576.0 / (read_ms / 1e3) : 0.0,
		            OSTicksToMicroseconds(OSGetSystemTime() - g_load_t0) / 1e3);
	}
	if (unread) {
		report_line("Cannot read %s%s%s", g_rom, zip_r ? ": " : "", zip_r ? romzip_reason(zip_r) : "");
		library_mark_failed(index, zip_r); /* Our ROMs shows it red with why: a header read can't tell (a zip damaged mid-game) */
		if (g_sweep_s)
			return PLAY_BACK; /* nobody to press B: the sweep notes it */
		char body[320];
		if (romzip_cant_open(zip_r)) {
			snprintf(body, sizeof(body), "Our64 could not open %s: %s. Zip it again with normal settings, or unzip it "
			         "on a computer.", lg->file, romzip_reason(zip_r));
			show_message("CAN'T OPEN THE ZIP", body, "OUR-0107", 1, " Back to Our ROMs");
		} else {
			if (library_on_usb())
				snprintf(body, sizeof(body), "Our64 could not read %s. The file may be damaged, or the USB drive could not "
				         "be read: check that the USB drive is plugged in firmly, or copy the file again from a computer.",
				         lg->file);
			else
				snprintf(body, sizeof(body), "Our64 could not read %s. The file may be damaged, or the SD card could not be "
				         "read: put the card back in firmly, or copy the file again from a computer.", lg->file);
			show_message("CAN'T READ THE GAME", body, "OUR-0104", 1, " Back to Our ROMs");
		}
		for (;;) {
			player_menu_wait();
			input_menu m;
			input_read();
			input_menu_state(&m);
			int back = g_closing;
			for (int id = 0; id < INPUT_CONTROLLERS; id++)
				back |= m.type[id] >= 0 && (m.pressed[id] & (BIT(SRC_B) | BIT(SRC_A) | BIT(SRC_1) | BIT(SRC_2)));
			if (back)
				return PLAY_BACK;
		}
	}
	fixes_for(lg->file);
	const fixes_header *fix = fixes_now();
	const char *fixname = fix->name;
	cheats_wiiu_game_start(!g_sweep_s); /* GameShark codes: by the ROM's own header, as the bundled list keys them; none in the sweep */
	init_memory();
	player_plugins_init();
	input_game_start(); /* after the plugins: their init has only port 1 present */
	running_mark(lg->file);
	/* The game's counter factor (mupen64plus's CountPerOp): the recompiler
	 * builds it into each block, so it is set before the first one. */
	int cpo = gamedb_count_per_op(fix->crc1, fix->crc2);
	/* Gauntlet Legends: mupen64plus.ini's factor 1 doubles the CPU's work per
	 * VI, and the Wii U fell to 44 VIs a second with choppy audio (2026-10-20). */
	if (!strncmp(fixname, "GAUNTLET LEGENDS", 16))
		cpo = 2;
	/* Star Wars Episode I Racer: with factor 2 its own pod was missing for up
	 * to 10 frames after a switch to the chase camera (a load the game spreads
	 * over frames, short of CPU time per VI); with 1 it shows at once, at 60 VIs
	 * a second (2026-10-22). */
	if (!strncmp(fixname, "STAR WARS EP1 RACER", 19))
		cpo = 1;
	/* Conker's Bad Fur Day: not in mupen64plus.ini, so 2, and in play it drew
	 * 25.4 frames a second, 70% of them held 2 VIs and 27% 3. ares, timed
	 * closer to the hardware, drew 28.1 at the same spot (88% and 11%);
	 * factor 1 drew 27.4 (86.5% and 9%), at 60 VIs a second (2026-11-02). */
	if (!strncmp(fixname, "CONKER BFD", 10))
		cpo = 1;
	/* V-Rally Edition 99: at factor 2 its menus wrote audio every other VI in
	 * places (11,000 frames a second of 21,617), and the VIs ran on at 65-77 a
	 * second with the sound breaking up (GitHub issue 17); at factor 1 those
	 * stretches lack at most 3,600 frames a second and the underruns fell from
	 * up to 15 to 0-3 in 10 s, at 60 VIs a second (2026-11-02). */
	if (!strncmp(fixname, "V-RALLY", 7))
		cpo = 1;
	/* Banjo-Tooie: at factor 2 it drew 24-28 graphics tasks a second in play,
	 * at factor 1 29-30, at 60 VIs a second, and it played clearly smoother
	 * (Zach on the console, 2026-11-02). Japan's is "BANJO KAZOOIE 2". */
	if (!strncmp(fixname, "BANJO TOOIE", 11) ||
	    !strncmp(fixname, "BANJO KAZOOIE 2", 15))
		cpo = 1;
	/* Nightmare Creatures: at factor 2 it drew 569 game frames in 3,241 VIs
	 * (about 10.5 a second) at 60 VIs a second and played with heavy lag; with
	 * factor 1 (the count-per-op switch) it played smoothly (Vinicius on the
	 * console, 2026-11-12; 1.2.0 still lags). */
	if (!strncmp(fixname, "NIGHTMARE CREATURES", 19))
		cpo = 1;
	/* Duck Dodgers: mupen64plus.ini's factor 1 runs it too fast; the speech
	 * of the opening conversation overlapped at factor 1 and still at 2, and
	 * stopped overlapping at factor 2 with a frame floor of 2 (below; Zach on
	 * the console, 2026-11-22). */
	if (!strncmp(fixname, "LT DUCK DODGERS", 15))
		cpo = 2;
	/* Castlevania and Legacy of Darkness ("CASTLEVANIA2") swap code overlays
	 * at 0x0F000000 that begin with the same instructions: the recompiler
	 * checks whole functions there (Wrappers.c), or the main thread runs an old
	 * overlay's code and dies at the start of play (GitHub issue 15). Japan's
	 * are "DRACULA MOKUSHIROKU" and "DRACULA MOKUSHIROKU2". */
	{
		extern int our64_full_code_check;
		our64_full_code_check = !strncmp(fixname, "CASTLEVANIA", 11) ||
		                        !strncmp(fixname, "DRACULA MOKUSHIROKU", 19);
	}
	/* The OoT + MM randomizer zeroes Count with interrupts off to switch games
	 * (Happy Mask Shop), then polls AI_STATUS: an event due at that write
	 * must stay due (Not64's interupt.c; GitHub issue 53). */
	{
		extern int our64_count_write_due;
		our64_count_write_due = !strncmp((const char *)ROM_HEADER.Name, "OOT+MM COMBO", 12); /* the ROM's own name: whatever Fixes picks */
	}
	if (g_count_switch)
		cpo = g_count_switch;
	count_per_op = cpo ? cpo : 2;
	if (cpo)
		report_line("TIMING: counter factor %d (%s; Not64's own is 2)", cpo, g_count_switch ? "the count-per-op switch" : "mupen64plus.ini");
	/* Perfect Dark once stopped after the Expansion Pak screen while its
	 * graphics tasks ran beside the CPU, and waited for each task until
	 * 2026-10-30: the stop was its DP unfreeze at a retrace starting the task
	 * in flight again (__wrap_doRspCycles). It now overlaps like every other
	 * game (full speed, Zach on the console, 2026-10-30); the sync-gfx switch
	 * brings the wait back. */
	g_sync_gfx = g_sync_switch;
	/* Rayman 2 stops when a graphics task stays in flight while it runs on:
	 * its own crash 0.3 s into a task held 1.5 s (issue 43, console logs
	 * 2026-11-15). It waited for each task until 2026-11-18, which cost the
	 * Hall of Doors its speed: the CPU spent 34-57% of each second waiting
	 * on the decoder, 53-57 VIs a second with 20-57 audio underruns per 10 s;
	 * and two lists still looped (cut at 2 s) with that wait on. A cap (see
	 * DK64's below) stops the game just the same while a long task runs, and
	 * lets the usual 10-15 ms ones run beside the CPU. */
	const int rayman2 = !strncmp(fixname, "Rayman 2", 8);
	/* DK64: its graphics tasks took up to 33 ms of emulated time here, waiting
	 * on the decoder, against 16-23 ms on the N64 (ares, DK Rap); the rap's
	 * frames went to 3 VIs and it fell behind its music: 20-26 game frames a
	 * second where ares holds 30 (issue 28). With the CPU waiting for a task
	 * still in flight at 16 ms it held 30, at 59.9 VIs a second (console,
	 * 2026-11-15). Every region is "DONKEY KONG 64". 24 ms, not 16: at 16
	 * Cranky's dialogue held nearly every task at the cap and fell to 52-58
	 * VIs a second with 6-31 audio underruns per 10 s; at 24, 59.3 and 1;
	 * with no cap the game fell to 22 frames a second (console, 2026-11-18).
	 * The N64 ends the rap's tasks at 16-23 ms (ares). */
	gfx_set_task_cap_ms(!strncmp(fixname, "DONKEY KONG 64", 14) || rayman2 ? 24 : 0);
	if (g_task_test_n) {
		int mode = g_task_test[g_task_test_run % g_task_test_n];
		char l1[48], l2[64];
		snprintf(l1, sizeof(l1), "Test run %d", g_task_test_run + 1);
		if (mode < 0)
			snprintf(l2, sizeof(l2), "CPU waits for every graphics task");
		else if (mode == 0)
			snprintf(l2, sizeof(l2), "No graphics task cap");
		else
			snprintf(l2, sizeof(l2), "Graphics task cap %d ms", mode);
		if (mode < 0)
			g_sync_gfx = 1;
		else
			gfx_set_task_cap_ms(mode);
		g_task_test_run++;
		ui_notice(UI_KEY_DEV, NOTICE_INFO, 8, l1, l2);
		report_line("TASK TEST: %s: %s", l1, l2);
	}
	/* Known before the first task is decoded: a state saved with signal 0
	 * set (ZSortBOSS's "carry on") made the first task after a resume look
	 * like a yield request, and Stunt Racer waited for it forever. */
	video_set_signal_ucode(!strncmp(fixname, "Stunt Racer 64", 14) ||
	                       !strncasecmp(fixname, "World Driver Champ", 18));
	/* The same studio's audio driver plays one ring with the AI and mixes
	 * just ahead of the DMA (plugins.c ai_stream_tick). */
	/* mupen64plus.ini's DisableExtraMem: these games get 4 MB (Not64's dma.c). */
	{
		extern int our64_ram_4mb;
		static const uint32_t ram_4mb[][2] = {
			{ 0xE616B5BC, 0xC9658B88 }, { 0xD692CC5E, 0xEC58D072 }, { 0x69458B9E, 0xFC95F936 }, /* Iggy's Reckin' Balls U, E, J */
		};
		our64_ram_4mb = 0;
		for (unsigned i = 0; i < sizeof(ram_4mb) / sizeof(ram_4mb[0]); i++)
			our64_ram_4mb |= fix->crc1 == ram_4mb[i][0] && fix->crc2 == ram_4mb[i][1];
		if (our64_ram_4mb)
			report_line("MEMORY: 4 MB, no Expansion Pak (mupen64plus.ini DisableExtraMem)");
	}
	/* Bomberman 64: The Second Attack! lost the stick's left and right about
	 * 10 minutes in, every time, at Not64's SI DMA time (0x900 Count ticks,
	 * Project64 too); ares's issue 941 closed with the hardware's times
	 * (si_timing.h), 9% of a VI for its controller read (GitHub issue 38). */
	{
		static const uint32_t si_hw[][2] = {
			{ 0x237E73B4, 0xD63B6B37 }, { 0xE73C7C4F, 0xAF93B838 }, /* The Second Attack! U, Baku Bomberman 2 J */
		};
		int hw = 0;
		for (unsigned i = 0; i < sizeof(si_hw) / sizeof(si_hw[0]); i++)
			hw |= fix->crc1 == si_hw[i][0] && fix->crc2 == si_hw[i][1];
		player_si_timing(hw);
		if (hw)
			report_line("SI: the hardware's DMA times (ares's PIF timing), not Not64's 0x900");
	}
	/* Mario Kart 64: 3-4 player races (and a few 2P/3P courses) take
	 * gTickSpeed VIs a frame on the N64, its RDP's time (mk64_pace.h). Every
	 * region is "MARIOKART64"; plugins.c checks the build's code first. */
	player_mk64_pace(!strncmp(fixname, "MARIOKART64", 11));
	/* Batman Beyond: Return of the Joker (Europe: Batman of the Future) drew
	 * a frame in two VIs on the N64, menus too: 30 frames a second. Every
	 * emulator runs it at 60, double speed (tasvideos.org/10288S caps it at
	 * 30, "closer to how the game would behave on console"). The frame-floor
	 * switch sets every game's floor while it is on the card. */
	{
		/* Duck Dodgers (USA, "LT DUCK DODGERS"): 2 as well, with factor 2
		 * (above): its opening conversation's speech overlapped without it
		 * (Zach on the console, 2026-11-22). */
		const unsigned game_floor = !strncmp(fixname, "BATMAN BEYOND RETURN", 20) ||
		                               !strncmp(fixname, "BATMAN OF THE FUTURE", 20) ||
		                               !strncmp(fixname, "LT DUCK DODGERS", 15)
		                           ? 2
		                           /* Knife Edge - Nose Gunner ("KNIFE EDGE", every region): 3. At 2 the
		                            * speed was right but play was choppy and uneven; at 3 it plays much
		                            * better (Zach on the console, 2026-11-22). Every emulator runs it as
		                            * if fast-forwarded. */
		                           : !strncmp(fixname, "KNIFE EDGE", 10) ? 3
		                           : 0;
		if (g_floor_switch)
			player_frame_floor((unsigned)g_floor_switch, "the frame-floor switch");
		else
			player_frame_floor(game_floor, "this game's: the N64's RDP took that long");
	}
	/* Pokemon Stadium (not 2: "POKEMON STADIUM 2") hands the AI each buffer and
	 * goes on mixing into it while it plays: taken whole, every one of 2267
	 * buffers had changed after it was taken and each buffer's edge jumped
	 * ~4300 against ~500 inside, constant static (audio-dump, Europe Rev 1,
	 * GitHub issue 48, 2026-11-15; LLE audio did not help). */
	g_ai_stream = !strncmp(fixname, "Stunt Racer 64", 14) ||
	              !strncasecmp(fixname, "World Driver Champ", 18) ||
	              !strncmp(fixname, "POKEMON STADIUM ", 16);
	/* Gauntlet Legends runs its code at TLB addresses: 41-56 VIs a second
	 * with choppy audio without links there, a steady 60 with them, resumes
	 * included (2026-10-20). Conker crashed on resume with them, so only
	 * Gauntlet has them. */
	{
		extern int our64_tlb_links; /* Not64's Recomp-Cache-Heap.c */
		/* Factor 5's Indiana Jones and Battle for Naboo run their code from TLB
		 * addresses too: unlinked, Indy ran at 34 VI/s, linked at 60 (Zach,
		 * 2026-10-26). Perfect Dark: 46-52 VI/s unlinked (a third of the CPU
		 * core's emulation in the dispatcher), 59-60 linked, resume included
		 * (2026-10-27). Japan's Perfect Dark names itself in capitals.
		 * Conker and GoldenEye: unlinked, the dispatcher took about a third
		 * of Conker's busy CPU core and 45% of GoldenEye's (7% linked); linked,
		 * Conker played 15 minutes over three runs with a resume, no missed
		 * timer and its best frame test (2026-11-06). Conker's crash with
		 * links on 2026-10-20 was GLideN64's mip tile bug (be7206d).
		 * Armorines (Turok 2's engine, code at 0x0024xxxx-0x0029xxxx): unlinked
		 * its busy seconds took 600-920 ms of game emulation, 36-57 VI/s and
		 * 87-180 audio underruns in 2 min; linked 135-700 ms, 59.2-59.9 VI/s,
		 * 4 underruns, "works well" (Zach, 2026-11-25).
		 * South Park (the same engine, GitHub issue 55): unlinked, its busiest
		 * 40 s took 96-99% of the CPU core, 57-59.5 VI/s and 37 underruns;
		 * linked at most 49%, 59.7-59.9 VI/s and none (2026-12-22). */
		our64_tlb_links = g_tlb_links_switch || !strncmp(fixname, "GAUNTLET LEGENDS", 16) ||
		                  !strncmp(fixname, "CONKER BFD", 10) ||
		                  !strncmp(fixname, "GOLDENEYE", 9) ||
		                  !strncmp(fixname, "Indiana Jones", 13) ||
		                  !strncmp(fixname, "Battle for Naboo", 16) ||
		                  !strncasecmp(fixname, "Perfect Dark", 12) ||
		                  !strncmp(fixname, "Armorines", 9) ||
		                  /* not South Park Rally or Chef's Luv Shack: other engines */
		                  (!strncasecmp(fixname, "South Park", 10) && strspn(fixname + 10, " ") == strlen(fixname + 10));
		if (our64_tlb_links)
			report_line("CPU: code at TLB addresses is linked; a TLB write cuts the links into its pages (tlb-links)");
		{ /* Page-edge code (Not64's genEdgeGuard and linked pad, 2026-11-11): on with
		   * tlb-links; the dev build's test switch edge-off turns it off for an A/B run. */
			extern int our64_edge_off;
			extern unsigned int our64_edge_branches, our64_edge_pads;
			extern unsigned int our64_edge_retries, our64_edge_retries_left, our64_edge_recompile;
			our64_edge_off = 0;
			our64_edge_branches = our64_edge_pads = 0;
			extern unsigned int our64_edge_pending_calls, our64_edge_slow_calls;
			our64_edge_retries = our64_edge_recompile = 0;
			our64_edge_pending_calls = our64_edge_slow_calls = 0;
			our64_edge_retries_left = 256;
#ifndef OUR64_RELEASE
			char path[256];
			struct stat st;
			const char *root = report_sd_root();
			if (root) {
				snprintf(path, sizeof(path), "%s/edge-off", root);
				our64_edge_off = !stat(path, &st);
			}
			if (our64_edge_off)
				report_line("TEST: branches on a page's last word stay interpreted, pages end unlinked (edge-off)");
#endif
		}
	}
	int paks[4];
	g_game_paks = gamedb_paks(fix->crc1, fix->crc2);
	for (int p = 0; p < 4; p++)
		paks[p] = gamedb_pak_for(g_game_paks);
	player_set_paks(paks);
	/* Turok: Rage Wars, every version: the code asking for a Rumble Pak picks
	 * the Pak, a Controller Pak for its saves (pak_choose_by_caller, issue 33). */
	static const uint32_t rage_wars[][2] = {
		{0xADB9498B, 0xDAF28F55}, /* USA */
		{0x2388984C, 0xDA7B3CC5}, /* USA (Rev 1) */
		{0x1EA26214, 0xE790900F}, /* Europe */
		{0xB6BE20A5, 0xFACAF66D}, /* Europe (En,Fr,It) */
	};
	for (unsigned i = 0; i < sizeof(rage_wars) / sizeof(rage_wars[0]); i++)
		if (fix->crc1 == rage_wars[i][0] && fix->crc2 == rage_wars[i][1]) {
			player_pak_by_caller(0x00400000);
			report_line("PAK: Turok: Rage Wars: the code asking for a Rumble Pak picks the Pak");
		}
	/* Armorines, every version (Turok 2's engine, as Rage Wars): it asks only
	 * whether a Rumble Pak is in (0xFE at 0x8000) and looks for its Controller
	 * Pak only when the answer is no: with a Rumble Pak at startup it asked for
	 * a Controller Pak, with a Controller Pak kept in it never rumbled (Zach,
	 * 2026-11-25). So, as Rage Wars: the code asking picks the Pak, its main
	 * code (below 0x00400000) a Rumble Pak, the rest a Controller Pak; a
	 * Controller Pak until the first probe. The line is Rage Wars' and still
	 * unchecked for Armorines: each probe's caller is logged. */
	static const uint32_t armorines[][2] = {
		{0x1FB5D932, 0x3BA9481B}, /* USA */
		{0x3CC77150, 0x21CDB987}, /* Europe */
		{0xC0F6DB17, 0x80E0D532}, /* Germany */
	};
	for (unsigned i = 0; i < sizeof(armorines) / sizeof(armorines[0]); i++)
		if (fix->crc1 == armorines[i][0] && fix->crc2 == armorines[i][1]) {
			for (int p = 0; p < 4; p++)
				player_set_pak(p, PAK_CONTROLLER);
			player_pak_by_caller(0x00400000);
			report_line("PAK: Armorines: the code asking for a Rumble Pak picks the Pak");
		}
	if ((g_game_paks & GAMEDB_RUMBLE) && !strncmp(fixname, "Chameleon Twist ", 16))
		player_pak_rumble_only(); /* not Chameleon Twist 2 */
	/* Resident Evil 2's motor pulses end before a controller read sees them
	 * (GitHub issue 64, input_wiiu.c). Every Western version by its header
	 * name, Biohazard 2 by its checksums. */
	{
		int held = !strncmp(fixname, "Resident Evil II", 16) || (fix->crc1 == 0x7EAE2488 && fix->crc2 == 0x9D40A35A);
		input_rumble_short_pulses(held);
		if (held)
			report_line("INPUT: each rumble pulse is held (Resident Evil 2's are too short to read)");
	}
	/* A Transfer Pak game: a Game Boy game's save from RetroArch, a Virtual
	 * Console inject or OurGB, when there is one, goes in port 1's Transfer
	 * Pak (tpak_wiiu.c). */
	if ((g_game_paks & GAMEDB_TRANSFER) && !g_sweep_s) { /* the sweep never touches the Game Boy saves */
		loading("Finding the Game Boy game", 0.6f);
		tpak_wiiu_start(report_sd_root(), (const unsigned char *)fix->name, fix->crc1);
	}
	int cpu_up = 0, video_up = 0, launch = LAUNCH_FIRST;
	time_t when = 0;
	/* The sweep starts each game fresh with saves of its own (sd:/wiiu/our64/sweep-data): the
	 * player's saves and autosaves are never read or written by it. */
	char sweep_root[256];
	snprintf(sweep_root, sizeof(sweep_root), "%s/sweep-data", report_sd_root());
	if (g_sweep_s)
		mkdir(sweep_root, 0777);
	if (g_writer_ok && !saves_start(g_sweep_s ? sweep_root : report_sd_root()) && !g_interpreter && !g_sweep_s) {
		states_start(report_sd_root(), 0); /* the interpreter test mode never loads one either */
		launch = states_launch(&when);
	}
	{
		char id[64];
		saves_game_id(id, sizeof(id), ROM_HEADER.Name, ROM_HEADER.CRC1);
		input_start(report_sd_root(), id);
	}
	int result = PLAY_BACK;
	if (loading_cancelled())
		goto teardown;
	if (launch == LAUNCH_OTHER_VERSION || launch == LAUNCH_OTHER_GAME || launch == LAUNCH_DAMAGED) {
		if (!autosave_unusable(launch, when))
			goto teardown;
		states_set_aside(); /* kept, renamed, so the fresh game's autosaves cannot replace it */
	}
	if (launch == LAUNCH_RESUME)
		loading("Loading the autosave", 0.6f);
	cpu_init();
	cpu_up = 1;
	if (loading_cancelled())
		goto teardown;
	loading("Preparing graphics", 0.7f);
	{ /* the game's own picture settings (This Game's Settings > Picture) win over Settings > Picture; -1: none set */
		const char *file = player_rom_file();
		/* Shape: its widescreen cheat is 16:9 when it runs, else Default (a list without one, the sweep) */
		const int mode = gameopt_picture(file, GAMEOPT_MODE), shape = gameopt_shape_drawn(file, cheats_wiiu_wide_runs()),
		          speed = gameopt_picture(file, GAMEOPT_SPEED), filter = gameopt_picture(file, GAMEOPT_FILTER);
		video_set_picture((shape >= 0 ? shape : s.picture) == PICTURE_WIDE);
		video_set_shader(filter >= 0 ? filter : s.shader);
		ui_speed(-1);
		player_speed_display(speed >= 0 ? speed : s.speed);
		g_mode_before_game = ui_mode();
		if (mode >= 0 && mode != g_mode_before_game) {
			ui_set_mode(mode);
			report_line("OPTIONS: this game's screen mode: %s", mode_name(mode));
		}
	}
	if (video_start()) {
		report_line("Graphics did not start.");
		goto teardown;
	}
	video_up = 1;
	video_stats(&g_fc_game); /* the frame check counts this game from here */
	g_fc_window = g_fc_game;
	g_fc_game_max_us = 0;
	loading("Ready", 1.0f);
	while (OSTicksToMicroseconds(OSGetSystemTime() - g_load_t0) < LOADING_MIN_S * 1e6) {
		if (loading_cancelled())
			goto teardown;
		player_menu_wait();
	}
	if (loading_cancelled())
		goto teardown;
	report_line("Playing %s (%s, %s)%s%s", lg->file, ROM_HEADER.Name, is_pal() ? "PAL" : "NTSC",
	            g_interpreter ? " on the pure interpreter" : "",
	            g_sync_gfx ? ", the CPU waiting for each graphics task" : "");
	report_line("LOAD: %.0f ms from the choice to play (the bar stays up at least %.0f s)",
	            OSTicksToMicroseconds(OSGetSystemTime() - g_load_t0) / 1e3, LOADING_MIN_S);
	report_save();

	g_vi_period = OSSecondsToTicks(1) / (is_pal() ? 50 : 60);
	g_next_vi = OSGetSystemTime();
	{ /* the TV clock: NTSC games on a 59.94 Hz TV (a PAL game's 50 VIs, or a 50 Hz TV, cannot follow it) */
		char path[256];
		struct stat st;
		snprintf(path, sizeof(path), "%s/old-pacing", report_sd_root() ? report_sd_root() : "");
		const int old = report_sd_root() && !stat(path, &st);
		/* Racer kept the old pacing (5ef8a2e) while the CPU core waited for the
		 * TV: 55-58 VI/s and choppy sound. VIs are now dropped instead
		 * (video_update_screen), so it is on the TV clock again, to be checked. */
		/* PAL games too (2026-11-06):
		 * on a 59.94 Hz TV every fifth VI stays two vsyncs (5 VIs in 6 vsyncs,
		 * 49.95 VI/s, 0.06% fast against a PAL N64's 49.92); on a 50 Hz TV
		 * (576i) one VI a vsync. An NTSC game on a 50 Hz TV keeps the old pacing. */
		const int tv60 = video_tv_is_60hz();
		g_tv_clock = !old && (is_pal() || tv60);
		g_tv_cadence = g_tv_clock && is_pal() && tv60;
		video_set_pal_cadence(g_tv_cadence);
		ft_begin();
		if (g_tv_clock) {
			g_vi_period = OSNanosecondsToTicks(video_tv_period_ns()); /* the TV's 59.94 or 50 Hz */
			uint32_t c;
			OSTime t;
			g_tv_vi_k = video_tv_vsync(&c, &t) ? c : 0;
			report_line("VIDEO: the TV's vsync is the VI clock, audio follows%s",
			            g_tv_cadence ? " (a PAL game on a 59.94 Hz TV: every fifth VI two vsyncs)" : is_pal() ? " (a PAL game on a 50 Hz TV)" : "");
		} else
			report_line("VIDEO: the old pacing (%s)", old ? "old-pacing" : "an NTSC game on a 50 Hz TV");
		video_set_tv_clock(g_tv_clock);
		video_set_frame_check(!is_pal() || g_tv_clock);
		audio_set_unpaced(g_tv_clock);
	}
	g_stats_from_us = report_now_us();
	g_sweep_t0_us = g_stats_from_us;
	if (g_sweep_s || g_edges_switch) { /* the picture's black edges, for the sweep line or edges-results.txt (#36) */
		extern void video_edges_start(void);
		video_edges_start();
	}
	g_sweep_low = 1e9;
	g_sweep_vis0 = g_bench.vis;
	g_sweep_tasks0 = gfx_tasks_posted();
	g_sweep_under0 = audio_underruns();
	g_sweep_yields0 = gfx_yields();
	{
		extern unsigned our64_gx2_links;
		g_sweep_links0 = our64_gx2_links;
	}
	dynacore = g_interpreter ? 2 : 1;
	stop = 0;
	/* From its autosave, a game opens paused, Resume selected; HOME during loading pauses it too. */
	/* Not after a restart for a new resolution (This Game's Settings): the player was playing. */
	if ((launch == LAUNCH_RESUME && !g_restarted) || g_home_while_loading)
		g_pause_at_vi = g_bench.vis + 4;
	g_restarted = 0;
	input_withhold();
	ui_resume();
	g_in_game = 1;
	g_running = 1;
	input_set_notices(1);
	cpuprof_start(report_sd_root(), &g_paused);
	if (g_capture_at_start) /* the first graphics tasks, e.g. a game that goes black at once */
		player_capture_start();
	cheats_wiiu_started(launch != LAUNCH_RESUME); /* GameShark boot codes at the first VI of a fresh start, never a resume */
	/* go() stops for a load or a reset chosen in the pause menu, and runs again. */
	for (;;) {
		go();
		int action = states_take_action();
		if (action == ACTION_NONE || g_quit)
			break;
		OSTime t0 = OSGetSystemTime();
		gfx_reset();
		input_rumble_reset();
		if (action == ACTION_LOAD) {
			/* With code at TLB addresses linked (tlb-links), code compiled in this
			 * session outlives a load: links skip the dispatcher's check, and
			 * that check compares only a function's first words. Armorines and
			 * GoldenEye froze on a load from the pause menu, or froze the whole
			 * console (2026-11-27). Such a load starts from a machine just reset,
			 * as a launch's resume point does, which loads fine. */
			extern int our64_tlb_links; /* Not64's Recomp-Cache-Heap.c */
			if (our64_tlb_links)
				player_reset_machine();
			const int loaded = states_load_now() == 0;
			our64_dynarec_unlink();
			/* GameShark: a load, no boot codes and every code from the first VI;
			 * a load that failed after the reset above is a fresh start */
			cheats_wiiu_started(!loaded && our64_tlb_links);
		} else {
			player_reset_machine();
			cheats_wiiu_started(1); /* Reset game: GameShark boot codes again at the first VI */
			states_after_reset();
			if (g_capture_at_start) { /* a fresh one: the start's may never have filled */
				if (g_capture_left)
					report_line("Capture stopped at the reset, %d graphics tasks short", g_capture_left);
				g_capture_left = 0;
				player_capture_start();
			}
		}
		cheats_wiiu_load_or_reset();
		report_line("PAUSE: %s done in %.0f ms; the game runs on", action == ACTION_LOAD ? "load" : "reset",
		            OSTicksToMicroseconds(OSGetSystemTime() - t0) / 1e3);
		g_paused = 0;
		g_next_vi = OSGetSystemTime();
		ui_resume();
	}
	g_running = 0;
	input_set_notices(0);
	cheats_wiiu_game_end(); /* Find a code's search goes with the game */
	result = g_quit == QUIT_ROMS ? PLAY_ROMS : PLAY_EXIT;
	report_line("Stopped after %u VIs (%s).", g_bench.vis, result == PLAY_ROMS ? "to Our ROMs" : "leaving");
	if (g_edges_switch && !g_sweep_s) { /* the hands-on pass's line: the sweep's own goes on its sweep line */
		extern void video_edges_line(char *out, unsigned size);
		char edges[400], line[600];
		video_edges_line(edges, sizeof(edges));
		snprintf(line, sizeof(line), "%s: %.0f s | %s", played, (report_now_us() - g_sweep_t0_us) / 1e6, edges);
		build_note("edges-results.txt", "a", line);
		report_line("EDGES: %s", line);
	}
	{ /* the one line a public build keeps per game: which ROM and how it ran */
		char low[48] = "", id[64];
		if (g_sweep_low < 1e9)
			snprintf(low, sizeof(low), ", slowest 10 s %.1f VI/s of %d", g_sweep_low, is_pal() ? 50 : 60);
		saves_game_id(id, sizeof(id), ROM_HEADER.Name, ROM_HEADER.CRC1);
		report_line("GAME: %s (%s): %.0f min%s, %u audio underruns", played, id,
		            (report_now_us() - g_sweep_t0_us) / 60e6, low, audio_underruns() - g_sweep_under0);
		{
			extern unsigned int our64_edge_branches, our64_edge_pads, our64_edge_retries, our64_edge_pending_calls,
				our64_edge_slow_calls;
			if (our64_edge_branches || our64_edge_pads)
				report_line("CPU: %u branches on a page's last word compiled (%u functions compiled again for one), %u linked page ends; "
				            "interpreted passes: %u with the next page unmapped at compile time, %u with the guard failing",
				            our64_edge_branches, our64_edge_retries, our64_edge_pads, our64_edge_pending_calls,
				            our64_edge_slow_calls);
		}
	}
	{
		video_stats_t v;
		video_stats(&v);
		if (v.latency_max_us > g_fc_game_max_us)
			g_fc_game_max_us = v.latency_max_us;
		char fc[600];
		frame_check_line("GAME: ", &g_fc_game, &v, g_fc_game_max_us, fc, sizeof(fc));
		snprintf(g_game_fc, sizeof(g_game_fc), "%s; %s", g_tv_clock ? "TV clock" : "old pacing", fc + 6);
		/* every game's line kept in sd:/wiiu/our64/frame-check.txt (the log keeps two launches) */
		char path[256], id[64];
		saves_game_id(id, sizeof(id), ROM_HEADER.Name, ROM_HEADER.CRC1);
		snprintf(path, sizeof(path), "%s/frame-check.txt", report_sd_root() ? report_sd_root() : "");
		FILE *f = report_sd_root() ? fopen(path, "a") : NULL;
		if (f) {
			fprintf(f, "%s%s, %.1f min: %s\n", id, g_tv_clock ? " (tv-clock)" : "",
			        (report_now_us() - g_sweep_t0_us) / 60e6, fc + 6);
			fclose(f);
		}
	}
	timeline_write();
	audio_dump_write();
	pace_write();
teardown:
	if (g_mode_before_game >= 0) { /* a game's own screen mode ends with it */
		if (ui_mode() != g_mode_before_game)
			ui_set_mode(g_mode_before_game);
		g_mode_before_game = -1;
	}
	ui_speed(-1);
	if (g_capture_left) { /* a capture belongs to one game: the next one's tasks would join its files */
		report_line("Capture stopped with the game, %d graphics tasks short", g_capture_left);
		g_capture_left = 0;
	}
	g_game_paks = -1;
	tpak_wiiu_stop(); /* a Game Boy save the game changed goes back where it came from */
	input_rumble_reset();
	if (video_up) {
		gfx_reset(); /* nothing in flight carries over to the next game */
		video_stop();
	}
	saves_stop();
	states_stop();
	{ /* the run's CPU profile, named for the game and the VI clock */
		char id[64], name[80];
		saves_game_id(id, sizeof(id), ROM_HEADER.Name, ROM_HEADER.CRC1);
		snprintf(name, sizeof(name), "%s%s", id, g_tv_clock ? "-tv" : "");
		cpuprof_save(name);
	}
	if (cpu_up)
		cpu_deinit();
	free_memory();
	g_in_game = 0;
	input_start(report_sd_root(), NULL); /* Our ROMs edits the all-games buttons, never the last game's profile */
	running_mark(NULL);
	report_save();
	return result == PLAY_BACK && g_closing ? PLAY_EXIT : result;
}

/* ---- the shader builder (sd:/wiiu/our64/build-shaders) ----
 *
 * For the public download's pre-built shaders (docs/plans/2026-10-27-
 * prebuilt-shaders.md). Every ROM is opened the way play_game opens it, up to
 * GLideN64's RomOpen, whose preload makes the game's combiners from its keys
 * (shaders/games/<game>.keys) in the game's own setup: its header, GLideN64's
 * per-game hacks and ini entries, Our64's per-game shader choices. The keys
 * missing from the shader cache compile on GLideN64's worker; the game closes
 * once they are done. A second open must then find every key in the cache:
 * it writes the game's complete pack, and its "not in the cache" count is the
 * check (0). No game runs. Progress survives a crash the way tlb-count's does:
 * shader-build-done lists the ROMs done, shader-build-current the one open. */

/* GLideN64's last preload (gx2_ContextImpl.cpp Our64Preload), and its worker's queue (gx2_GL.cpp). */
typedef struct { unsigned keys, loaded, from_pack, from_files, missing, ms; } shader_preload;
extern shader_preload our64_gx2_preload;
extern unsigned our64_gx2_jobs_pending(void);
extern unsigned our64_gx2_links;

static void build_note(const char *file, const char *mode, const char *line)
{
	char p[256];
	snprintf(p, sizeof(p), "%s/%s", report_sd_root(), file);
	FILE *f = fopen(p, mode);
	if (f) {
		fprintf(f, "%s\n", line);
		fclose(f);
	}
}

static int build_listed(const char *file, const char *name)
{
	char p[256], line[160];
	snprintf(p, sizeof(p), "%s/%s", report_sd_root(), file);
	FILE *f = fopen(p, "r");
	if (!f)
		return 0;
	int found = 0;
	while (!found && fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		found = !strcmp(line, name);
	}
	fclose(f);
	return found;
}

/* One ROM: read once, opened twice. 0 when it opened. */
static int build_rom_shaders(int index, char *line, unsigned size_line)
{
	const library_game *lg = library_get(index);
	library_path(index, g_rom, sizeof(g_rom));
	struct stat st;
	unsigned size = stat(g_rom, &st) ? 0 : (unsigned)st.st_size;
	static fileBrowser_file f;
	memset(&f, 0, sizeof(f));
	snprintf(f.name, sizeof(f.name), "%s", g_rom);
	f.size = size;
	format_mempacks();
	tlb_mem2_init();
	if (romzip_is_zip_name(g_rom) && zip_into_cache(g_rom, &size, 0)) {
		snprintf(line, size_line, "%s: could not open the zip", lg->file);
		return -1;
	}
	f.size = size;
	if (size <= 0x1000 || rom_read(&f)) {
		snprintf(line, size_line, "%s: could not read the ROM", lg->file);
		return -1;
	}
	fixes_for(lg->file); /* the shader choices play makes */
	init_memory();
	player_plugins_init();
	char name[24];
	snprintf(name, sizeof(name), "%.20s", (const char *)ROM_HEADER.Name);
	for (int k = (int)strlen(name) - 1; k >= 0 && name[k] == ' '; k--)
		name[k] = 0;
	const unsigned links0 = our64_gx2_links;
	const OSTime t0 = OSGetSystemTime();
	if (video_start()) {
		snprintf(line, size_line, "%s (%s): graphics did not start", lg->file, name);
		free_memory();
		return -1;
	}
	const shader_preload first = our64_gx2_preload;
	while (our64_gx2_jobs_pending() && !g_closing)
		OSSleepTicks(OSMillisecondsToTicks(50));
	const unsigned compiled = our64_gx2_links - links0;
	const double first_s = OSTicksToMicroseconds(OSGetSystemTime() - t0) / 1e6;
	gfx_reset();
	video_stop();
	shader_preload second = first;
	if (first.keys && !g_closing) {
		if (!video_start()) {
			second = our64_gx2_preload;
			gfx_reset();
			video_stop();
		} else {
			second.missing = first.keys;
		}
	}
	free_memory();
	if (!first.keys)
		snprintf(line, size_line, "%s (%s): no keys", lg->file, name);
	else
		snprintf(line, size_line, "%s (%s): %u keys; first open %.1f s, %u compiled; second open %u ms: %u from the pack, "
		         "%u from single files, %u not in the cache%s", lg->file, name, first.keys, first_s, compiled, second.ms,
		         second.from_pack, second.from_files, second.missing, second.missing ? "  CHECK" : "");
	return 0;
}

static void build_shaders(void)
{
	const int n = library_count();
	char path[256];
	struct stat st;
	snprintf(path, sizeof(path), "%s/shader-build-done", report_sd_root());
	const int resume = !stat(path, &st);
	if (!resume)
		build_note("shader-build-results.txt", "w", "Our64 shader build: each game opened twice; the second open must find every key in the cache.");
	/* A ROM that was open when Our64 stopped (a crash) is skipped. */
	{
		char p[256], cur[160] = "";
		snprintf(p, sizeof(p), "%s/shader-build-current", report_sd_root());
		FILE *f = fopen(p, "r");
		if (f) {
			if (fgets(cur, sizeof(cur), f))
				cur[strcspn(cur, "\r\n")] = 0;
			fclose(f);
		}
		if (cur[0] && !build_listed("shader-build-done", cur)) {
			char line[256];
			snprintf(line, sizeof(line), "%s: Our64 stopped while it was open, skipped", cur);
			build_note("shader-build-results.txt", "a", line);
			build_note("shader-build-done", "a", cur);
			report_line("SHADERS: %s", line);
		}
	}
	report_line("SHADERS: building every game's shaders (build-shaders)%s", resume ? ", going on" : "");
	player_paused(1); /* no VIs here: not a hang */
	unsigned done = 0, checks = 0;
	for (int i = 0; i < n && !g_closing; i++) {
		const library_game *lg = library_get(i);
		if (build_listed("shader-build-done", lg->file))
			continue;
		input_read();
		if (input_take_home())
			break;
		char body[200];
		snprintf(body, sizeof(body), "%d of %d: %s. HOME stops; starting Our64 again goes on.", i + 1, n, lg->title);
		show_message("BUILDING SHADERS", body, "", 0, LEGEND_HOME);
		build_note("shader-build-current", "w", lg->file);
		char line[320];
		build_rom_shaders(i, line, sizeof(line));
		build_note("shader-build-results.txt", "a", line);
		build_note("shader-build-done", "a", lg->file);
		build_note("shader-build-current", "w", "");
		report_line("SHADERS: %s", line);
		report_save();
		done++;
		checks += strstr(line, "  CHECK") != NULL;
	}
	int finished = 1;
	for (int i = 0; i < n && finished; i++)
		finished = build_listed("shader-build-done", library_get(i)->file);
	if (finished)
		build_note("shader-build-results.txt", "a", "Done. Press HOME");
	player_paused(0);
	char body[200];
	snprintf(body, sizeof(body), finished ? "Every game's shaders are built (%u this time, %u to check). Remove "
	         "build-shaders from the SD card to play." : "Stopped after %u games (%u to check). Start Our64 again to go on.",
	         done, checks);
	show_message(finished ? "SHADERS BUILT" : "SHADER BUILD STOPPED", body, "", 0, LEGEND_HOME);
	while (!g_closing) {
		player_menu_wait();
		input_read();
		if (input_take_home())
			break;
	}
}

/* ---- the sweep (sd:/wiiu/our64/sweep) ----
 *
 * Every game in Our ROMs plays for g_sweep_s seconds (the file's number, 30
 * when it is empty) with nobody at the controls, each from a fresh start with
 * saves of its own (sweep-data), and sweep-results.txt gets a line per game:
 * speed, its lowest 10 s, graphics tasks, underruns, yields, shaders compiled,
 * and CHECK where something needs a look. Progress survives a crash or a hang
 * the way the shader builder's does: sweep-done lists the games done,
 * sweep-current the one playing; starting Our64 again notes that game as
 * stopped and goes on. The console's auto power-down is off meanwhile. */
static void sweep(void)
{
	g_game_fc[0] = 0;
	char path[256];
	struct stat st;
	snprintf(path, sizeof(path), "%s/sweep-done", report_sd_root());
	const int resume = !stat(path, &st);
	if (!resume) {
		char head[160];
		snprintf(head, sizeof(head), "Our64 sweep: each game %d s from a fresh start, nobody at the controls.", g_sweep_s);
		build_note("sweep-results.txt", "w", head);
	}
	{ /* a game that was playing when Our64 stopped: a crash, a hang or a power-off */
		char p[256], cur[160] = "";
		snprintf(p, sizeof(p), "%s/sweep-current", report_sd_root());
		FILE *f = fopen(p, "r");
		if (f) {
			if (fgets(cur, sizeof(cur), f))
				cur[strcspn(cur, "\r\n")] = 0;
			fclose(f);
		}
		if (cur[0] && !build_listed("sweep-done", cur)) {
			char line[256];
			snprintf(line, sizeof(line), "%s: Our64 stopped while it played (crash, hang or power-off)  CHECK", cur);
			build_note("sweep-results.txt", "a", line);
			build_note("sweep-done", "a", cur);
			report_line("SWEEP: %s", line);
		}
	}
	report_line("SWEEP: every game for %d s%s", g_sweep_s, resume ? ", going on" : "");
	IMDisableAPD();
	unsigned done = 0, checks = 0;
	/* the count each time: Settings can list another ROM folder during a game (library_rescan) */
	for (int i = 0; i < library_count() && !g_closing; i++) {
		const library_game *lg = library_get(i);
		if (!lg || build_listed("sweep-done", lg->file))
			continue;
		char file[sizeof(lg->file)]; /* lg can be another game's after play_game */
		memcpy(file, lg->file, sizeof(file));
		input_read();
		if (input_take_home())
			break;
		build_note("sweep-current", "w", file);
		report_restart(); /* each game's lines reach the card: the 256 KB buffer held only 24 games */
		g_sweep_t0_us = 0;
		g_game_fc[0] = 0; /* before the game: play_game fills it (cleared after, every line lost it) */
		const int r = play_game(i);
		char line[1500];
		if (!g_sweep_t0_us) {
			snprintf(line, sizeof(line), "%s: did not start (could not read it, or graphics did not start)  CHECK", file);
		} else {
			extern unsigned our64_gx2_links;
			const double s = (report_now_us() - g_sweep_t0_us) / 1e6;
			const double vis = (g_bench.vis - g_sweep_vis0) / s, tasks = (gfx_tasks_posted() - g_sweep_tasks0) / s;
			const unsigned under = audio_underruns() - g_sweep_under0, yields = gfx_yields() - g_sweep_yields0;
			const double full = is_pal() ? 50 : 60;
			/* The slowest 10 s, not the average: a first-time shader build pauses the game about 3 s. One or
			 * two underruns at boot are normal (90 of 217 games had one). */
			const int check = (g_sweep_low < 1e9 ? g_sweep_low < full - 5 || g_sweep_low > full + 3 : vis < full - 2) ||
			                  tasks < 1 || under > 2;
			char low[32] = "";
			if (g_sweep_low < 1e9)
				snprintf(low, sizeof(low), " (lowest 10 s %.1f)", g_sweep_low);
			snprintf(line, sizeof(line), "%s (%.20s): %.0f s, %.1f VI/s%s, %.1f graphics tasks/s, %u underruns, %u yields, "
			         "%u shaders compiled%s", file, (const char *)ROM_HEADER.Name, s, vis, low, tasks, under, yields,
			         our64_gx2_links - g_sweep_links0, check ? "  CHECK" : "");
			if (g_game_fc[0]) /* the pacing and frame check: games that do worse on the TV clock than the old pacing */
				snprintf(line + strlen(line), sizeof(line) - strlen(line), " | %s", g_game_fc);
			{
				extern void video_edges_line(char *out, unsigned size);
				char edges[400];
				video_edges_line(edges, sizeof(edges));
				snprintf(line + strlen(line), sizeof(line) - strlen(line), " | %s", edges);
			}
			checks += check;
		}
		build_note("sweep-results.txt", "a", line);
		build_note("sweep-done", "a", file);
		build_note("sweep-current", "w", "");
		report_line("SWEEP: %s", line);
		report_save();
		done++;
		if (r == PLAY_EXIT)
			break; /* HOME or the power button while it played */
		g_quit = 0;
	}
	IMEnableAPD();
	int finished = 1;
	for (int i = 0; i < library_count() && finished; i++)
		finished = build_listed("sweep-done", library_get(i)->file);
	if (finished)
		build_note("sweep-results.txt", "a", "Done.");
	char body[200];
	snprintf(body, sizeof(body), finished ? "Every game has played (%u this time, %u to check). Remove sweep from the "
	         "SD card to play." : "Stopped after %u games (%u to check). Start Our64 again to go on.", done, checks);
	show_message(finished ? "SWEEP DONE" : "SWEEP STOPPED", body, "", 0, LEGEND_HOME);
	while (!g_closing) {
		player_menu_wait();
		input_read();
		if (input_take_home())
			break;
	}
}

/* ---- emulation thread on the codegen core ---- */

static int emu_thread(int argc, const char **argv)
{
	(void)argc; (void)argv;
	/* Generated code reads core state through r13; nothing else in this app uses it. */
	__asm__ volatile("mr 13,%0" : : "r"(our64_sda_base));

	const char *root = report_sd_root();
	g_writer_ok = !writer_start();
	if (!g_writer_ok)
		report_line("SAVE FAILED: no SD writer thread, so saves and autosaves are off this session.");
	char dir[300];
	snprintf(dir, sizeof(dir), "%s/config", root);
	mkdir(dir, 0777);
	snprintf(dir, sizeof(dir), "%s/config/settings.cfg", root);
	our_settings s;
	int damaged = settings_read(dir, &s) == SETTINGS_DAMAGED;
	theme_use(s.theme); /* before the first screen */
	theme_use_layout(s.layout);
	setup_start(root, &s);
	input_start(root, NULL);
	if (!strncmp(s.rom_folder, "usb:", 4))
		usbfs_start(); /* the ROM folder is on a USB drive */
	library_scan(root);
	s = *setup_settings(); /* a zip that replaced the last game's ROM took its name (library_scan) */
	int game = library_index_of(s.last_game);
	if (game >= 0)
		library_refresh(game);
	char crashed[160];
	running_left(crashed, sizeof(crashed));
	if (g_build_shaders) {
		build_shaders();
		g_quit = g_closing ? QUIT_SYSTEM : QUIT_HOME;
		writer_stop();
		return 0;
	}

	/* The line under the prompt's cards: only a crash or an empty card (the legend already says what A does). */
	char line[256] = "", notice[160] = "";
	if (crashed[0]) {
		snprintf(line, sizeof(line), "Our64 stopped unexpectedly last time. Your autosave is safe.");
		report_line("CRASH: Our64 stopped while %s was running", crashed);
	} else if (library_count() == 0) { /* the folder not found: Our ROMs' headline, in a sentence */
		snprintf(line, sizeof(line), "A: Our ROMs. %s", library_missing() ? "No ROMs found." : "No games yet.");
	}
	if (s.last_game[0] && game < 0) {
		char title[64];
		ui_game_title(title, sizeof(title), s.last_game);
		snprintf(notice, sizeof(notice), "%.60s is no longer in the ROM folder. Its saves are kept: copy it back to play on.",
		         title);
	}
	/* Test switch sd:/wiiu/our64/autostart: a ROM file name in Our ROMs.
	 * That game plays at once, without the prompt or Our ROMs, and Our64
	 * closes after it (Cemu runs with nobody at the controls). */
	int autostart = -1;
	{
		char path[256], file[128] = "";
		snprintf(path, sizeof(path), "%s/autostart", root);
		FILE *f = fopen(path, "r");
		if (f) {
			if (fgets(file, sizeof(file), f))
				file[strcspn(file, "\r\n")] = 0;
			fclose(f);
			autostart = library_index_of(file);
			report_line("AUTOSTART: %s%s", file, autostart < 0 ? " is not in Our ROMs" : "");
		}
	}
	/* The updater: where Our64 runs from, and the start-up check (not on the test runs above). */
	update_startup(autostart < 0 && !g_sweep_s);
	int mode = autostart >= 0 || g_sweep_s ? (s.mode >= 0 ? s.mode : 0) : run_prompt(&s, damaged, line);
	if (mode < 0) {
		report_line("PROMPT: left without playing");
		g_quit = g_closing ? QUIT_SYSTEM : QUIT_HOME;
		writer_stop();
		return 0;
	}
	ui_set_mode(mode);
	input_set_joining(1);
	if (autostart >= 0) {
		play_game(autostart);
		writer_stop();
		return 0;
	}
	if (g_sweep_s) {
		sweep();
		g_quit = g_closing ? QUIT_SYSTEM : QUIT_HOME;
		writer_stop();
		return 0;
	}
	if (game < 0)
		game = 0;
	for (;;) {
		int r = library_run(&game, notice);
		notice[0] = 0;
		if (r != LIB_PLAY) {
			g_quit = r == LIB_SYSTEM ? QUIT_SYSTEM : QUIT_HOME;
			break;
		}
		char file[sizeof(library_get(game)->file)];
		snprintf(file, sizeof(file), "%s", library_get(game)->file);
		/* Again when This Game's Settings asked for a restart (a new resolution: the game
		 * left as for Our ROMs, its resume point written, and starts from it). */
		do {
			g_restarted = g_restart_game;
			g_restart_game = 0;
			r = play_game(game);
			game = library_index_of(file); /* Settings may have listed another ROM folder meanwhile: -1 when it lacks the game */
			if (game >= 0)
				library_refresh(game);
		} while (r != PLAY_EXIT && g_restart_game && game >= 0);
		g_restart_game = g_restarted = 0;
		if (r == PLAY_EXIT)
			break;
		g_quit = 0; /* back on Our ROMs: main reads system messages again (power press) */
	}
	writer_stop();
	return 0;
}

static OSThread g_thread __attribute__((aligned(16)));
static uint8_t g_stack[8 * 1024 * 1024] __attribute__((aligned(16)));
static int g_playing; /* g_thread was started */

/* The system calls this before it closes Our64 after SYSLaunchMenu and
 * closes nothing until it returns. A power press does not come here: it
 * arrives as a foreground release during play (main). Either way, a running
 * game stops the way HOME stops it: last resume point, in-game saves, all
 * on the SD before Our64 lets go. */
static uint32_t save_request(void *arg)
{
	(void)arg;
	OSTime t0 = OSGetSystemTime();
	int was_playing = g_playing && !OSIsThreadTerminated(&g_thread);
	if (was_playing) {
		g_closing = 1;
		while (!OSIsThreadTerminated(&g_thread) && OSTicksToMilliseconds(OSGetSystemTime() - t0) < 10000)
			OSSleepTicks(OSMillisecondsToTicks(5));
	}
	report_line("SYSTEM: asked to close%s; ready after %.0f ms%s", was_playing ? " during play" : "",
	            OSTicksToMicroseconds(OSGetSystemTime() - t0) / 1e3,
	            g_playing && !OSIsThreadTerminated(&g_thread) ? " (the game did not stop in 10 s)" : "");
	report_save();
	OSSavesDone_ReadyToRelease();
	return 0;
}

int main(int argc, char **argv)
{
	(void)argc; (void)argv;
	/* HOME is Our64's own button (it leaves through a last resume point), so
	 * the system HOME menu stays off; this must come before ProcUI starts. */
	OSEnableHomeButtonMenu(FALSE);
	WHBProcInit();
	ProcUISetSaveCallback(save_request, NULL);
	WHBLogCafeInit();
	WHBLogUdpInit();
	int sound = !audio_start(); /* also ends the launch jingle */
	input_init();
	g_us_console = us_console();

	report_line("Our64 " OUR64_VERSION " (" __DATE__ " " __TIME__ ")");
	if (!sound)
		report_line("No sound: AX did not start.");
	const char *root = report_sd_root();
#ifdef OUR64_RELEASE
	if (root) /* the earlier starts stay above this one's lines, about the last 10-20 games */
		report_continue(48 * 1024);
#else
	if (root) { /* the last 10 runs' logs stay: player-log-prev.txt (the run before), then -prev2 to -prev9 (Zach,
	           * 2026-11-22: a console test batch is many launches, the logs are read after it) */
		char from[256], to[256];
		snprintf(to, sizeof(to), "%s/player-log-prev9.txt", root);
		remove(to);
		for (int n = 8; n >= 1; n--) {
			if (n == 1)
				snprintf(from, sizeof(from), "%s/player-log-prev.txt", root);
			else
				snprintf(from, sizeof(from), "%s/player-log-prev%d.txt", root, n);
			snprintf(to, sizeof(to), "%s/player-log-prev%d.txt", root, n + 1);
			rename(from, to);
		}
		snprintf(from, sizeof(from), "%s/player-log.txt", root);
		snprintf(to, sizeof(to), "%s/player-log-prev.txt", root);
		rename(from, to);
	}
#endif
	crash_handlers_install();
#ifndef OUR64_RELEASE
	{
		extern void blackbox_start(const char *root);
		blackbox_start(root);
	}
#endif
	uint32_t core = OSGetCodegenCore();
	/* Cemu gives code generation core 0: graphics then go to core 2, so Our64's screens can be checked there. */
	unsigned gfx_core = core == GRAPHICS_CORE ? 2 : GRAPHICS_CORE;
	int gfx = !video_thread_start(gfx_core);
	if (!gfx) {
		report_line("Graphics did not start (GX2 on core %u, codegen core %u).", gfx_core, core);
	} else if (our64_jit_init()) {
		report_line("No JIT area: launch from the Wii U Menu under Aroma.");
		show_message("START OUR64 FROM THE WII U MENU", "Our64 needs Aroma to run its games. Start it from its "
		             "icon on the Wii U Menu with Aroma running, not from another launcher.", "OUR-0103", 1, LEGEND_HOME);
	} else if (sda_setup()) {
		report_line("Core variables too far apart for r13 addressing: build problem.");
		show_message("THIS BUILD IS BROKEN", "This copy of Our64 was built wrong and cannot run games. "
		             "Install a release build.", "OUR-0901", 1, LEGEND_HOME);
	} else if (!root) {
		report_line("No SD card.");
		show_message("NO SD CARD", "Our64 keeps its games and saves on the SD card. Put the card back in, "
		             "then start Our64 again.", "OUR-0102", 1, LEGEND_HOME);
	} else if ((read_test_switches(root), 1) && OSCreateThread(&g_thread, emu_thread, 0, NULL, g_stack + sizeof(g_stack), sizeof(g_stack), 16,
	                          (OSThreadAttributes)(1u << core))) {
		g_playing = 1;
		OSSetThreadName(&g_thread, "Our64 CPU");
		OSResumeThread(&g_thread);
		g_emu_thread = &g_thread;
		g_emu_stack_lo = (uintptr_t)g_stack;
		g_emu_stack_hi = (uintptr_t)g_stack + sizeof(g_stack);
		watchdog_start();
		/* System messages during play. A power press arrives as a foreground
		 * release: the game stops and saves first, then Our64 lets go of the
		 * screen. The system waits for that answer. */
		OSTime asked = 0;
		ProcUIStatus told_to = PROCUI_STATUS_IN_FOREGROUND;
		while (!OSIsThreadTerminated(&g_thread)) {
			if (!g_quit && !g_closing) {
				ProcUIStatus st = ProcUIProcessMessages(TRUE);
				if (st == PROCUI_STATUS_RELEASE_FOREGROUND || st == PROCUI_STATUS_EXITING) {
					report_line("SYSTEM: told to %s during play (power button?)", st == PROCUI_STATUS_EXITING ? "exit" : "give up the screen");
					asked = OSGetSystemTime();
					told_to = st;
					g_closing = 1;
				}
			}
			OSSleepTicks(OSMillisecondsToTicks(20));
		}
		int ret;
		OSJoinThread(&g_thread, &ret);
		if (asked)
			report_line("SYSTEM: game stopped and saved %.0f ms after the system asked", OSTicksToMicroseconds(OSGetSystemTime() - asked) / 1e3);
		watchdog_stop();
		/* The answer WHBProcIsRunning gives when it reads the message itself. This
		 * loop read it, so WHBProcIsRunning below never sees it: without the answer
		 * the system waited for good and a power press during play hung the
		 * console after the save (1.1.1 too; Zach, 2026-11-11). */
		if (told_to == PROCUI_STATUS_RELEASE_FOREGROUND) {
			ui_restore_screens();
			ProcUIDrawDoneRelease();
			report_line("SYSTEM: screen given up after the save");
		} else if (told_to == PROCUI_STATUS_EXITING) {
			WHBProcStopRunning();
		}
	}
	if (updater_job()) { /* a check still looking as Our64 closes */
		updater_stop();
		updater_finish();
	}
	usbfs_stop(); /* every thread that read a USB file is done */
#ifndef OUR64_RELEASE
	{
		extern void blackbox_stop(void);
		blackbox_stop();
	}
#endif
	audio_stop();
	report_save();

	/* Back to the Wii U Menu on HOME. Dark red: stopped by an error, see
	 * sd:/wiiu/our64/player-log.txt; the system takes the screen back
	 * between these frames. They are drawn on the graphics core, which owns
	 * GX2; WHBGfx's foreground callbacks run there too. */
	/* A write that failed this session: HOME waits on a screen saying so
	 * (a power press cannot wait; its log has it). */
	pause_autosave safe;
	states_autosave(&safe);
	int told = g_quit != QUIT_HOME || g_exit_warned || !(safe.autosave_failed || safe.ingame_failed);
	if (!told) {
		report_line("Closing after %d failed SD writes: telling the player first", g_write_failures);
		show_message("COULDN'T SAVE", "Our64 could not write to the SD card: it may be full, locked or removed. "
		             "Progress since the last good save is not on the card. Free up space on a computer, "
		             "then play again.", "OUR-0201", 1, "\uE044 Close anyway");
		input_take_home();
	}
	int leaving = 0;
	while (WHBProcIsRunning()) {
		if (!told) {
			input_read();
			told = input_take_home();
		}
		if (told && !leaving && g_quit == QUIT_HOME) {
			leaving = 1;
			ui_restore_screens();
			if (!g_relaunch || updater_launch()) /* an update is in place: the new app, not the menu */
				SYSLaunchMenu();
		}
		if (!g_quit) {
			pad_read();
			if (g_quit) continue;
		}
		if (gfx && ProcUIInForeground())
			ui_redraw();
		OSSleepTicks(OSMillisecondsToTicks(16)); /* not player_menu_wait: that paces the CPU core's menus */
	}
	ui_restore_screens();
	video_thread_stop();
	WHBLogUdpDeinit();
	WHBLogCafeDeinit();
	WHBProcShutdown();
	return 0;
}

/* ---- failure reporting: report and stop here ---- */

static void __attribute__((noreturn)) halt(void)
{
	report_save();
	for (;;)
		OSSleepTicks(OSSecondsToTicks(1));
}

void abort(void)
{
	report_line("FAILED: abort() called from %p, N64 PC 0x%08X", __builtin_return_address(0), (unsigned)interp_addr);
	halt();
}

void __assert_func(const char *file, int line, const char *func, const char *expr)
{
	report_line("FAILED: assert \"%s\" in %s (%s:%d), N64 PC 0x%08X", expr, func, file, line, (unsigned)interp_addr);
	halt();
}

/* Diagnostic builds (OUR64_DIV_CHECK): a DIV/DIVU where the recompiler's
 * PowerPC sequence would give a different result than the interpreter. */
void our64_div_mismatch(unsigned pc, int is_unsigned, unsigned rs, unsigned rt,
                        unsigned lo_interp, unsigned hi_interp, unsigned lo_ppc, unsigned hi_ppc)
{
	static unsigned count;
	if (++count <= 64)
		report_line("DIV%s at 0x%08X: 0x%08X / 0x%08X: interpreter lo 0x%08X hi 0x%08X, PowerPC lo 0x%08X hi 0x%08X",
		            is_unsigned ? "U" : "", pc, rs, rt, lo_interp, hi_interp, lo_ppc, hi_ppc);
	else if (count == 65)
		report_line("DIV: more mismatches not logged");
}

void our64_bad_mem_call(unsigned addr, unsigned value, int count, int type, unsigned pc, int delay)
{
	report_line("FAILED: memory helper got addr 0x%08X reg %u count %d type %d pc 0x%08X delay %d",
	            addr, value, count, type, pc, delay);
}
