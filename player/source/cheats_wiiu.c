/* Our64 player: GameShark codes on the console (see cheats_wiiu.h). */
#include <gctypes.h>
#include <whb/sdcard.h>
#include <coreinit/time.h>
#include "main/rom.h"
#include "r4300/r4300.h"
#include "gc_memory/memory.h"

#include "cheats_wiiu.h"
#include "cheats_ui.h"
#include "cheatsearch.h"
#include "cheatstate.h"
#include "gameopt.h"
#include "input.h"
#include "pause_wiiu.h"
#include "player.h"
#include "prompt.h"
#include "report.h"
#include "saves.h"
#include "ui.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

extern const char our64_cheatdb[];                 /* cheatdb_wiiu.c, NUL-terminated */
extern const char our64_owncheats[];               /* cheatdb_wiiu.c: our64cheat.txt, NUL-terminated */
extern int our64_ram_4mb;                          /* Not64's dma.c: the game runs without the Expansion Pak */
void invalidate_func(unsigned int addr);           /* Not64's r4300/ppc/Wrappers.c */

#define CODES_FILE_MAX (1u << 20) /* a player's file past 1 MB is not read */
#define RAM_FULL 0x800000u        /* RDRAM with the Expansion Pak */
_Static_assert(sizeof(rdram) == RAM_FULL, "Not64's memory.h: player/Makefile builds it with USE_EXPANSION");

static cheat_list g_list;
static cheat_state *g_state;
static int g_state_cap;
static char g_file[256];                           /* the ROM file name the list is for */
static uint32_t g_crc1, g_crc2;
static unsigned char g_country;
static char g_dir[300], g_path[600];               /* <root>/cheats/, its file */
static int g_any_on, g_button_on;                  /* a cheat is on; a button cheat is on */
static int g_gs_last;                              /* the GameShark button was held at the last VI */
static int g_run;                                  /* codes run this game (not in the sweep) */
static int g_vis;                                  /* VIs since a fresh start, up to CHEATS_WIIU_DELAY */
static int g_state_read;                           /* config/cheats.txt read, or found missing */
static int g_state_bad;                            /* it is there but could not be read: no save until a read works */
static csearch g_search;                           /* Find a code's search, for the game's session (the pages, below) */
static int g_game;                                 /* the list is the running game's (cheats_wiiu_game_start to _game_end) */
static int g_restore;                              /* the widescreen cheat's restore codes run at the next VI */

/* ---- files ---- */

static const char *root(void) { return report_sd_root(); }

/* read_text's why when it returns NULL. */
enum { READ_OK, READ_MISSING, READ_FAILED, READ_TOO_BIG, READ_NO_MEMORY };
static const char *const g_read_why[] = { "", "missing", "can't be read (the card)", "over 1 MB", "out of memory" };

/* The whole file, NUL-terminated, or NULL with *why saying why. */
static char *read_text(const char *path, unsigned max, int *why)
{
	*why = READ_OK;
	FILE *f = fopen(path, "rb");
	if (!f) {
		struct stat st;
		*why = stat(path, &st) ? READ_MISSING : READ_FAILED; /* there but not opened: unreadable, never written over */
		return NULL;
	}
	char *text = NULL;
	long size = -1;
	if (!fseek(f, 0, SEEK_END))
		size = ftell(f);
	if (size < 0 || fseek(f, 0, SEEK_SET))
		*why = READ_FAILED;
	else if ((unsigned long)size > max)
		*why = READ_TOO_BIG;
	else if (!(text = malloc((size_t)size + 1)))
		*why = READ_NO_MEMORY;
	else if (fread(text, 1, (size_t)size, f) != (size_t)size) {
		free(text);
		text = NULL;
		*why = READ_FAILED;
	} else
		text[size] = 0;
	fclose(f);
	return text;
}

/* Once, and again at each load while a read failed. A missing file is an
 * empty one, written at the first change; one there that can't be read
 * leaves every cheat Off (the widescreen cheat still follows the game's
 * Shape) and refuses every save (cheats_wiiu_save_state -1),
 * so the other games' lines are never written over with nothing. */
static void state_read(void)
{
	if ((g_state_read && !g_state_bad) || !root())
		return;
	char path[320];
	snprintf(path, sizeof(path), "%s/config/cheats.txt", root());
	/* Worst case ~70 KB (512 entries of up to 112 bytes and 512 file names). */
	int why;
	char *text = read_text(path, CODES_FILE_MAX, &why);
	if (text || why == READ_MISSING) {
		if (g_state_bad)
			report_line("CHEATS: config/cheats.txt read this time: saving again");
		g_state_bad = 0;
		cheatstate_parse(text ? text : "");
	} else {
		if (!g_state_bad)
			report_line("CHEATS: config/cheats.txt %s: every cheat Off, and no change is saved until it reads", g_read_why[why]);
		g_state_bad = 1;
		if (!g_state_read)
			cheatstate_parse("");
	}
	g_state_read = 1;
	free(text);
}

int cheats_wiiu_save_state(void)
{
	if (!root() || g_state_bad)
		return -1; /* a file that could not be read is never written over */
	char path[320];
	snprintf(path, sizeof(path), "%s/config/cheats.txt", root());
	const int n = cheatstate_text(NULL, 0);
	char *text = malloc((size_t)n + 1);
	int r = -1;
	if (text) {
		cheatstate_text(text, (unsigned)n + 1);
		r = savefile_write(path, text, (unsigned)n);
	}
	free(text);
	if (r)
		report_line("CHEATS: config/cheats.txt NOT written");
	return r;
}

static char g_dir_shown[300];                      /* g_dir as people read it: "sd:/wiiu/our64/cheats/" */

static void paths_for(const char *file)
{
	snprintf(g_dir, sizeof(g_dir), "%s/cheats/", root() ? root() : "");
	snprintf(g_path, sizeof(g_path), "%s%s.txt", g_dir, file);
	if (!root())
		g_dir[0] = g_path[0] = 0;
	/* the same folder, its mount ("fs:/vol/external01") read as sd: */
	const char *mount = root() ? WHBGetSdCardMountPath() : NULL;
	const size_t m = mount ? strlen(mount) : 0;
	if (m && !strncmp(g_dir, mount, m))
		snprintf(g_dir_shown, sizeof(g_dir_shown), "sd:%s", g_dir + m);
	else if (root())
		snprintf(g_dir_shown, sizeof(g_dir_shown), "%s", g_dir);
	else /* no card: where report.c would mount the root */
		snprintf(g_dir_shown, sizeof(g_dir_shown), "sd:/%s/cheats/", OUR64_ROOT);
}

/* The names in cheats/, read once at the first rename and kept by our own
 * writes and renames after, so a library scan's renames (every zip that takes
 * a ROM's place) touch the card only for a file that is there. Matched
 * ignoring case, as FAT and cheatstate_renamed do. */
static char **g_names;
static int g_nnames, g_names_cap, g_names_read;

static int names_find(const char *name)
{
	for (int i = 0; i < g_nnames; i++)
		if (!strcasecmp(g_names[i], name))
			return i;
	return -1;
}

static void names_add(const char *name)
{
	if (names_find(name) >= 0)
		return;
	if (g_nnames == g_names_cap) {
		const int cap = g_names_cap ? g_names_cap * 2 : 32;
		char **n = realloc(g_names, (size_t)cap * sizeof(*n));
		if (!n) {
			report_line("CHEATS: out of memory listing cheats/%s: a rename of it won't move it", name);
			return;
		}
		g_names = n;
		g_names_cap = cap;
	}
	if ((g_names[g_nnames] = strdup(name)))
		g_nnames++;
	else
		report_line("CHEATS: out of memory listing cheats/%s: a rename of it won't move it", name);
}

static void names_read(void)
{
	if (g_names_read || !root())
		return;
	g_names_read = 1;
	char dir[300];
	snprintf(dir, sizeof(dir), "%s/cheats", root());
	DIR *d = opendir(dir);
	struct stat st;
	if (!d && !stat(dir, &st)) /* there but not opened: renames won't move its files this session */
		report_line("CHEATS: cheats/ can't be read: codes files won't follow renamed ROMs this session");
	struct dirent *e;
	while (d && (e = readdir(d)))
		if (e->d_name[0] != '.')
			names_add(e->d_name);
	if (d)
		closedir(d);
}

static int codes_write(const char *text)
{
	if (!g_path[0])
		return -1;
	char dir[300];
	snprintf(dir, sizeof(dir), "%s/cheats", root());
	mkdir(dir, 0777); /* first write: the folder is made; there already, nothing */
	const int r = savefile_write(g_path, text, (unsigned)strlen(text));
	report_line("CHEATS: cheats/%s.txt %s", g_file, r ? "NOT written" : "written");
	if (!r && g_names_read) {
		char name[300];
		snprintf(name, sizeof(name), "%s.txt", g_file);
		names_add(name);
	}
	return r;
}

/* ---- the list ---- */

static int count_on(void)
{
	int on = 0;
	for (int i = 0; i < g_list.n; i++)
		on += g_state[i].on != 0;
	return on;
}

static void flags(void)
{
	g_any_on = g_button_on = 0;
	for (int i = 0; i < g_list.n; i++)
		if (g_state[i].on && !g_list.c[i].bad_line) {
			g_any_on = 1;
			g_button_on |= g_list.c[i].button;
		}
}

/* The widescreen cheat (cheats_wide) is on exactly when the game's Shape is
 * GAMEOPT_SHAPE_CHEAT: its config/cheats.txt entry (the first build wrote
 * one) is never read, and never written. */
static void wide_from_shape(void)
{
	const int w = cheats_wide(&g_list);
	if (w >= 0) {
		g_state[w].on = gameopt_picture(g_file, GAMEOPT_SHAPE) == GAMEOPT_SHAPE_CHEAT;
		g_state[w].var = 0;
	}
}

/* It is off and has restore codes: a restore puts the game's own back. */
static int wide_restores(void)
{
	const int w = cheats_wide(&g_list);
	return w >= 0 && !g_state[w].on && g_list.c[w].nrcodes > 0;
}

static int state_fit(void)
{
	if (g_list.n <= g_state_cap)
		return 0;
	cheat_state *s = realloc(g_state, (size_t)g_list.n * sizeof(*s));
	if (!s)
		return -1;
	g_state = s;
	g_state_cap = g_list.n;
	return 0;
}

/* The game's lists (file, CRCs and country kept for a reload) into a new
 * g_list, and the on/off from config/cheats.txt. The old list is freed, or
 * handed to *old. -1 when memory or the player's file ran short (logged:
 * what was read is listed), else 0. */
static int load(cheat_list *old)
{
	state_read();
	cheat_list l;
	memset(&l, 0, sizeof(l));
	int r = 0;
	if (cheats_db_game(&l, our64_cheatdb, g_crc1, g_crc2, g_country) < 0) {
		report_line("CHEATS: out of memory reading the bundled list (%d kept)", l.n);
		r = -1;
	}
	/* Our64's own list (third_party/mupencheat/our64cheat.txt): after the bundled list's, before the player's */
	if (cheats_db_game(&l, our64_owncheats, g_crc1, g_crc2, g_country) < 0) {
		report_line("CHEATS: out of memory reading Our64's own list (%d kept)", l.n);
		r = -1;
	}
	if (g_path[0]) {
		int why;
		char *text = read_text(g_path, CODES_FILE_MAX, &why);
		if (text && cheats_user_parse(&l, text) < 0) {
			report_line("CHEATS: out of memory listing the codes of cheats/%s.txt", g_file);
			r = -1;
		} else if (!text && why == READ_NO_MEMORY) {
			report_line("CHEATS: out of memory reading cheats/%s.txt", g_file);
			r = -1;
		} else if (!text && why != READ_MISSING) {
			report_line("CHEATS: cheats/%s.txt %s", g_file, g_read_why[why]);
			r = -1;
		}
		free(text);
	}
	if (old)
		*old = g_list;
	else
		cheats_free(&g_list);
	g_list = l;
	if (state_fit()) {
		report_line("CHEATS: out of memory: %d cheats not listed", g_list.n);
		cheats_free(&g_list);
		r = -1;
	}
	if (g_list.n) {
		cheatstate_get(g_file, &g_list, g_state);
		wide_from_shape();
	}
	flags();
	return r;
}

int cheats_wiiu_load(const char *file, uint32_t crc1, uint32_t crc2, unsigned char country)
{
	snprintf(g_file, sizeof(g_file), "%s", file ? file : "");
	g_crc1 = crc1;
	g_crc2 = crc2;
	g_country = country;
	paths_for(g_file);
	g_game = g_restore = 0; /* another list: no game of it runs until cheats_wiiu_game_start says so */
	load(NULL);
	return g_list.n;
}

void cheats_wiiu_game_start(int run)
{
	cheats_wiiu_load(player_rom_file(), ROM_HEADER.CRC1, ROM_HEADER.CRC2, ROM_HEADER.Country_code);
	cheats_wiiu_game_end(); /* no search left from a game before */
	g_game = 1;
	g_gs_last = 0;
	g_run = run;
	g_vis = CHEATS_WIIU_DELAY;
	report_line("CHEATS: %d listed, %d on (%08X-%08X-C:%02X)%s", g_list.n, count_on(), (unsigned)g_crc1, (unsigned)g_crc2,
	            (unsigned)g_country, run ? "" : " (the sweep: none run)");
}

void cheats_wiiu_started(int fresh)
{
	g_vis = fresh ? 0 : CHEATS_WIIU_DELAY;
	/* A resume or a load may bring back RAM the widescreen cheat changed (a
	 * state saved with it on): off, its restore runs once at the next VI.
	 * Its writes are guarded by the cheat's own values, so where the game's
	 * are already in RAM nothing is written. A fresh start keeps one asked
	 * for before it (Off, then Reset game before any VI): as harmless. */
	if (!fresh && wide_restores())
		g_restore = 1;
}

void cheats_wiiu_load_or_reset(void)
{
	if (g_search.started) /* the manifest: pauses, loads and resets keep the search */
		report_line("CHEATS: search kept across a load/reset");
}

const cheat_list *cheats_wiiu_list(void) { return &g_list; }
const cheat_state *cheats_wiiu_state(void) { return g_list.n ? g_state : NULL; }

void cheats_wiiu_counts(int *listed, int *on)
{
	if (listed)
		*listed = g_list.n;
	if (on)
		*on = count_on();
}

const char *cheats_wiiu_codes_dir_shown(void) { return g_dir_shown; }

int cheats_wiiu_wide(void) { return cheats_wide(&g_list); }

int cheats_wiiu_wide_runs(void) { return g_game && g_run && cheats_wide(&g_list) >= 0; }

/* ---- running ---- */

static uint32_t ram_size(void)
{
	return our64_ram_4mb ? RAM_FULL / 2 : RAM_FULL;
}

/* A byte a code changed may hold compiled code: as dma.c after a PI DMA. */
static void changed(uint32_t phys, void *ctx)
{
	(void)ctx;
	invalidate_func(0x80000000u | phys);
	invalidate_func(0xA0000000u | phys);
}

void cheats_wiiu_vi(void)
{
	if (!g_run)
		return;
	const int gs = input_gs_held_any();
	if (gs && !g_gs_last && !g_button_on) {
		report_line("CHEATS: GameShark button pressed, no button codes on");
		ui_notice(UI_KEY_CHEATS, NOTICE_INFO, 3, "GameShark button: no button codes are on", "");
	}
	g_gs_last = gs;
	/* The byte a restore changes may hold compiled code too. */
	const cheat_mem m = { rdramb, ram_size(), interpcore ? NULL : changed, NULL };
	if (g_restore) {
		g_restore = 0;
		const int w = cheats_wide(&g_list);
		if (w >= 0 && !g_state[w].on && g_list.c[w].nrcodes > 0) {
			const int written = cheats_restore(&g_list, w, &m);
			report_line("CHEATS: restore run (%d codes, %d written)", g_list.c[w].nrcodes, written);
		}
	}
	/* mupen64plus's gs_apply_cheats: the first VI boot codes, VIs 2-60 none */
	const int when = g_vis == 0 ? CHEATS_BOOT : g_vis < CHEATS_WIIU_DELAY ? -1 : CHEATS_VI;
	if (g_vis < CHEATS_WIIU_DELAY)
		g_vis++;
	if (!g_any_on || when < 0)
		return;
	/* The boot code may have been compiled by the first VI: thrown away too. */
	cheats_run(&g_list, g_state, &m, when, when == CHEATS_VI ? gs : 0);
}

/* ---- changes from the Cheats page ---- */

static int entry_var(const cheat *c, int on, int var) { return on && c->nvars ? var : -1; }

int cheats_wiiu_shape(const char *file, int to, int resumes)
{
	const int w = cheats_wide(&g_list);
	if (w < 0)
		return -2;
	if (!file || strcmp(file, g_file)) {
		report_line("CHEATS: Shape of %s not set: the list held is %s's", file ? file : "(none)", g_file);
		return -1;
	}
	const int shape = gameopt_picture(g_file, GAMEOPT_SHAPE), kept = gameopt_shape_kept(g_file);
	int next_kept = kept;
	const int next = gameopt_shape_next(shape, &next_kept, to);
	if (gameopt_set_picture(g_file, GAMEOPT_SHAPE, next) || gameopt_set_shape_kept(g_file, next_kept) ||
	    setup_save_game_options()) {
		gameopt_set_picture(g_file, GAMEOPT_SHAPE, shape);
		gameopt_set_shape_kept(g_file, kept);
		report_line("CHEATS: config/game-options.txt NOT written: Shape and widescreen unchanged");
		return -1;
	}
	const int was = g_state[w].on, on = next == GAMEOPT_SHAPE_CHEAT;
	g_state[w].on = on;
	g_state[w].var = 0;
	flags();
	if (on != was)
		report_line("CHEATS: widescreen %s (shape %d)", on ? "on" : "off", next);
	if (on)
		g_restore = 0;
	else if (was && g_game && g_list.c[w].nrcodes > 0)
		g_restore = 1; /* the game's own code and values back at the next VI */
	if (g_game) {
		const int own = gameopt_shape_drawn(g_file, g_run); /* the sweep (no codes run): Default */
		video_set_picture((own >= 0 ? own : setup_settings()->picture) == PICTURE_WIDE);
	}
	return cheats_wide_off_reset(was, on, g_list.c[w].nrcodes, g_game, resumes);
}

int cheats_wiiu_set(int i, int on, int var)
{
	if (i < 0 || i >= g_list.n)
		return -2;
	const cheat *c = &g_list.c[i];
	if (i == cheats_wide(&g_list)) /* its on/off is the game's Shape, never config/cheats.txt's */
		return cheats_wiiu_shape(g_file, on ? GAMEOPT_SHAPE_CHEAT : GAMEOPT_SHAPE_KEPT, 0) < 0 ? -1 : 0; /* the page's own line says Reset game */
	const int was_on = g_state[i].on, was_var = g_state[i].var;
	on = on != 0;
	const int refused = cheatstate_set(g_file, c->name, on, entry_var(c, on, var));
	if (refused == -1) /* the table is full, or the ROM file name can't be a line's name */
		return -2;
	if (refused) { /* a name the file can't hold: cheats.c and cheats_user_append never make one */
		report_line("CHEATS: \"%s\" can't be written to config/cheats.txt (a name it can't hold)", c->name);
		return -1;
	}
	if (cheats_wiiu_save_state()) {
		cheatstate_set(g_file, c->name, was_on, entry_var(c, was_on, was_var));
		return -1;
	}
	g_state[i].on = on;
	g_state[i].var = var;
	flags();
	if (c->nvars && on)
		report_line("CHEATS: %d listed, %d on (\"%s\" on, variant %d)", g_list.n, count_on(), c->name, var);
	else
		report_line("CHEATS: %d listed, %d on (\"%s\" %s)", g_list.n, count_on(), c->name, on ? "on" : "off");
	return 0;
}

int cheats_wiiu_append(const char *name, const char *code_line, int *row)
{
	if (row)
		*row = -1;
	if (!g_path[0])
		return -1;
	int why;
	char *text = read_text(g_path, CODES_FILE_MAX, &why);
	if (!text && why != READ_MISSING) {
		report_line("CHEATS: cheats/%s.txt %s: no code added", g_file, g_read_why[why]);
		return -1;
	}
	const size_t size = (text ? strlen(text) : 0) + strlen(name ? name : "") + strlen(code_line ? code_line : "") + 4;
	char *out = malloc(size);
	int r = out ? cheats_user_append(text, name, code_line, out, (unsigned)size) : -1;
	if (!out)
		report_line("CHEATS: out of memory adding a code to cheats/%s.txt", g_file);
	else if (r == -2)
		report_line("CHEATS: code refused: name or code line can't be read back");
	else if (!r)
		r = codes_write(out) ? -1 : 0;
	free(text);
	free(out);
	if (r)
		return r;
	/* Written: a short reload is logged and returns 1 (the code is in the file). */
	const int short_list = load(NULL) != 0;
	if (short_list)
		report_line("CHEATS: cheats/%s.txt written, but not all of it listed again", g_file);
	report_line("CHEATS: %d listed, %d on (\"%s\" added)", g_list.n, count_on(), g_list.n ? g_list.c[g_list.n - 1].name : "");
	if (row)
		*row = g_list.n - 1;
	return short_list;
}

int cheats_wiiu_delete(int i)
{
	if (i < 0 || i >= g_list.n || !g_list.c[i].mine || !g_path[0])
		return -2;
	int first = i;
	while (first > 0 && g_list.c[first - 1].mine)
		first--;
	int why;
	char *text = read_text(g_path, CODES_FILE_MAX, &why);
	if (!text) {
		report_line("CHEATS: cheats/%s.txt %s: nothing deleted", g_file, g_read_why[why]);
		return -1;
	}
	const size_t len = strlen(text);
	char *out = malloc(len + 1);
	cheat_state *was = malloc((size_t)g_list.n * sizeof(*was)); /* on/off before, for cheatstate_deleted */
	int r = out && was ? cheats_user_delete(text, i - first, out, (unsigned)len + 1) : -1;
	if (!out || !was)
		report_line("CHEATS: out of memory deleting from cheats/%s.txt", g_file);
	else if (r == -2)
		report_line("CHEATS: cheat %d is not in cheats/%s.txt", i - first, g_file);
	else if (!r)
		r = codes_write(out) ? -1 : 0;
	free(text);
	free(out);
	if (r) {
		free(was);
		return r;
	}
	memcpy(was, g_state, (size_t)g_list.n * sizeof(*was));
	char deleted_name[sizeof(g_list.c[0].name)];
	memcpy(deleted_name, g_list.c[i].name, sizeof(deleted_name));
	cheat_list before;
	if (load(&before))
		report_line("CHEATS: cheats/%s.txt written, but not all of it listed again", g_file);
	const int moved = cheatstate_deleted(g_file, &before, was, i, &g_list);
	cheats_free(&before);
	free(was);
	if (g_list.n) {
		cheatstate_get(g_file, &g_list, g_state);
		wide_from_shape();
	}
	flags();
	report_line("CHEATS: %d listed, %d on (\"%s\" deleted)", g_list.n, count_on(), deleted_name);
	/* With a config/cheats.txt that could not be read (g_state_bad) the moves
	 * stay in memory only and the save is refused (1); once a later load
	 * reads the file, its lines win, and a cheat whose shown name changed
	 * reads Off (its old entry is under the old name). */
	return moved && cheats_wiiu_save_state() ? 1 : 0;
}

/* ---- the ROM renamed ---- */

int cheats_wiiu_renamed(const char *from, const char *to)
{
	if (!root() || !from || !to)
		return 0;
	state_read();
	names_read();
	const int moved = cheatstate_renamed(from, to);
	char a[300], b[300];
	snprintf(a, sizeof(a), "%s.txt", from);
	snprintf(b, sizeof(b), "%s.txt", to);
	const int i = names_find(a);
	if (i >= 0) {
		const int j = names_find(b);
		char pa[600], pb[600];
		snprintf(pa, sizeof(pa), "%s/cheats/%s", root(), g_names[i]);
		snprintf(pb, sizeof(pb), "%s/cheats/%s", root(), b);
		if (j >= 0 && j != i) /* another file of that name; one differing only in case is this one */
			report_line("CHEATS: cheats/%s kept: cheats/%s is already there", g_names[i], g_names[j]);
		else if (rename(pa, pb))
			report_line("CHEATS: cheats/%s NOT renamed to %s", g_names[i], b);
		else {
			report_line("CHEATS: cheats/%s renamed to %s", g_names[i], b);
			char *n = strdup(b);
			if (n) {
				free(g_names[i]);
				g_names[i] = n;
			}
		}
	}
	if (!strcasecmp(g_file, from)) /* the list held is that game's: it keeps its file */
		cheats_wiiu_load(to, g_crc1, g_crc2, g_country);
	return moved;
}

/* ---- the pages ----
 * One loop for the Cheats page and Find a code, as setup_wiiu.c's pages:
 * read the controllers, update cheats_ui.c's model, show a frame. The page
 * logic says what to do (CUA_, FUA_); the work is done here, and reported
 * back (cheats_ui_done, find_ui_status, find_ui_done). */

static cheats_view g_cv;
static int g_find_size, g_find_used = -1;          /* its Size and the row last used, for the session */
static find_match g_found[FIND_MATCHES_MAX];
static find_search g_fs;
static char g_row_file[256];                       /* the Cheats page's row last used, for this game */
static int g_row = -1;

void cheats_wiiu_game_end(void)
{
	g_game = g_restore = 0;
	if (g_search.last)
		report_line("CHEATS: the search ends with the game");
	csearch_free(&g_search);
	memset(&g_search, 0, sizeof(g_search));
	g_find_size = 0;
	g_find_used = -1;
}

/* The search as the page shows it; its matches listed now (the game may have
 * changed them), once per action, never per frame. */
static const find_search *search_now(void)
{
	static uint32_t addr[FIND_MATCHES_MAX], now[FIND_MATCHES_MAX], was[FIND_MATCHES_MAX];
	const csearch *s = &g_search;
	memset(&g_fs, 0, sizeof(g_fs));
	if (!s->started)
		return &g_fs;
	g_fs.started = 1;
	g_fs.wide = s->wide;
	g_fs.known = s->known;
	g_fs.can_undo = s->can_undo;
	g_fs.every = csearch_every(s);
	g_fs.count = s->count;
	g_fs.hint = s->count ? 0 : csearch_hint(s);
	if (s->count >= 1 && s->count <= FIND_MATCHES_MAX) {
		const int n = csearch_list(s, rdramb, addr, now, was, FIND_MATCHES_MAX);
		for (int i = 0; i < n; i++)
			g_found[i] = (find_match){ addr[i], now[i], was[i] };
		g_fs.nmatch = n;
		g_fs.match = g_found;
	}
	return &g_fs;
}

static void page_show(void)
{
	ui_view v;
	memset(&v, 0, sizeof(v));
	v.screen = UI_CHEATS;
	v.cheats = &g_cv;
	ui_show(&v);
}

static int page_hit(int x, int y)
{
	return g_cv.page == CHEATS_PAGE_FIND ? find_ui_hit(&g_cv.find, x, y) : cheats_ui_hit(&g_cv.cheats, x, y);
}

/* Save code lands on Cheats with the new code selected and On: the second A
 * of a quick double press must not turn it Off at once. No other Our64 page
 * has this (its pages never land on a row A toggles), so: A and taps do
 * nothing until A is up on every controller and A_GUARD_MS have passed since
 * the landing. "Until released" alone would not do: the second press of a
 * double press comes after the first is released. */
#define A_GUARD_MS 300
static int g_a_guard;
static OSTime g_a_guard_t0;

static void a_guard_start(void)
{
	g_a_guard = 1;
	g_a_guard_t0 = OSGetSystemTime();
}

/* After the frame is read: while A is guarded, its OK presses are dropped and
 * a touch hits nothing, so the tap it makes never acts. */
static void a_guard_frame(frame_input *f, int *target)
{
	if (!g_a_guard)
		return;
	int held = 0;
	for (int id = 0; id < INPUT_CONTROLLERS; id++)
		if (f->m.type[id] >= 0)
			held |= (f->m.held[id] & pause_ok_bits(f->m.type[id])) != 0;
	if (!held && OSTicksToMilliseconds(OSGetSystemTime() - g_a_guard_t0) >= A_GUARD_MS) {
		g_a_guard = 0;
		return;
	}
	int n = 0;
	for (int i = 0; i < f->n; i++) {
		if (f->events[i] == PEV_OK)
			continue;
		f->events[n] = f->events[i];
		f->targets[n++] = f->events[i] == PEV_TOUCH_DOWN || f->events[i] == PEV_TOUCH_UP ? -1 : f->targets[i];
	}
	f->n = n;
	*target = -1;
}

/* What a page's action asks of the loop. */
enum { PAGE_STAY = -1, PAGE_BACK = CHEATS_RUN_BACK, PAGE_HOME = CHEATS_RUN_HOME, PAGE_RESUME = CHEATS_RUN_RESUME };

/* The Wii U keyboard for a value or a name (FUA_TYPE), again on a refused
 * text with the page's line saying why (R11), until OK, Cancel or B. */
static int find_keyboard(find_ui *f)
{
	int a = FUA_TYPE;
	while (a == FUA_TYPE) {
		char initial[CHEATS_NAME_MAX], typed[256];
		find_ui_prefill(f, initial, sizeof(initial));
		page_show(); /* behind the keyboard: the page, with a refusal's line */
		const int k = keyboard_ask(initial, typed, sizeof(typed));
		const int home = input_take_home(); /* HOME closed the keyboard: kept for the page */
		input_withhold(); /* the press that closed the keyboard is not a press on the page */
		if (home)
			input_post_home();
		if (k < 0) { /* as Rename: the line says so */
			report_line("CHEATS: the keyboard could not be shown");
			find_ui_keyboard_failed(f);
			return FUA_NONE;
		}
		a = find_ui_typed(f, k > 0 ? typed : NULL);
		if (a == FUA_TYPE && home) /* refused, but HOME is waiting: the keyboard closes */
			a = find_ui_typed(f, NULL);
	}
	return a;
}

/* Set it now: the value into the game's RAM as the N64 sees it (1 byte, or 2
 * big-endian, csearch_set), and compiled code there thrown away, as a code's
 * write. A wide search's two bytes sit at an even address, in one word, so
 * one invalidate covers both. */
static void find_set(uint32_t addr, uint32_t value)
{
	const int sets = g_search.started && addr < g_search.size && !(g_search.wide && (addr & 1)); /* csearch_set's test */
	csearch_set(&g_search, rdramb, addr, value);
	if (!sets)
		return;
	if (!interpcore)
		changed(addr, NULL);
	report_line("CHEATS: set %08X to %u", (unsigned)(0x80000000u | addr), (unsigned)value);
}

static int find_do(int a);

/* Save code: the code at the end of the player's file, turned on, and the
 * Cheats page on it ("Added to your codes", R79); a failed write keeps the
 * page and its values with the OUR-0207 line (R84). */
static int find_save(void)
{
	find_ui *f = &g_cv.find;
	cheats_ui *c = &g_cv.cheats;
	int row = -1;
	const int r = cheats_wiiu_append(f->act.name, f->act.line, &row);
	if (r == -1) {
		find_ui_done(f, CUF_CODES);
		return PAGE_STAY;
	}
	find_ui_done(f, CUF_OK);
	if (r == -2) /* refused by the file's rules: the keyboard again on the name, as a refused name typed */
		return find_do(find_ui_name_refused(f));
	g_cv.page = CHEATS_PAGE_LIST; /* its count and GameShark line: cheats_ui_status at the next frame */
	a_guard_start();
	if (r == 0 && row >= 0) {
		const int on = cheats_wiiu_set(row, 1, 0);
		cheats_ui_added(c, cheats_wiiu_list(), cheats_wiiu_state(), row);
		if (on) /* written, but not turned on: the red line says why */
			cheats_ui_done(c, on == -1 ? CUF_CONFIG : CUF_FULL);
	} else { /* written, but the list was not read again whole (logged): Find a new code... stays selected */
		cheats_ui_refresh(c, cheats_wiiu_list(), cheats_wiiu_state(), cheats_wiiu_list()->n);
	}
	return PAGE_STAY;
}

/* Find a code's, Matches' and Make a code's actions (cheats_ui.h). */
static int find_do(int a)
{
	find_ui *f = &g_cv.find;
	int r = PAGE_STAY;
	if (a == FUA_TYPE)
		a = find_keyboard(f);
	switch (a) {
	case FUA_START:
		csearch_free(&g_search); /* none is held before a start: Start over and the game's end free it */
		if (csearch_init(&g_search, ram_size())) {
			report_line("CHEATS: not enough memory to search (%u KB of RAM)", (unsigned)(ram_size() >> 10));
			find_ui_done(f, CUF_MEMORY); /* the page stays as before a search */
			break;
		}
		csearch_start(&g_search, rdramb, f->act.wide, f->act.known, f->act.value);
		report_line("CHEATS: search started (%s numbers, %s): %u matches", f->act.wide ? "Large" : "Small",
		            f->act.known ? "a known value" : "an unknown value", (unsigned)g_search.count);
		find_ui_status(f, search_now());
		break;
	case FUA_STEP:
		csearch_step(&g_search, rdramb, f->act.how, f->act.value);
		find_ui_status(f, search_now());
		break;
	case FUA_UNDO:
		csearch_undo(&g_search);
		find_ui_status(f, search_now());
		break;
	case FUA_START_OVER:
		csearch_free(&g_search);
		memset(&g_search, 0, sizeof(g_search));
		report_line("CHEATS: search started over");
		find_ui_status(f, search_now());
		break;
	case FUA_MATCHES: find_ui_status(f, search_now()); break;
	case FUA_SET:
		find_set(f->act.addr, f->act.value);
		find_ui_status(f, search_now());
		break;
	case FUA_SAVE: r = find_save(); break;
	case FUA_BACK: /* Cheats on Find a new code..., its count shown (cheats_ui_status each frame) */
		g_cv.page = CHEATS_PAGE_LIST;
		break;
	case FUA_HOME: r = PAGE_HOME; break;
	case FUA_RESUME: r = PAGE_RESUME; break;
	}
	g_find_size = f->size; /* kept for the session (R59, R66) */
	g_find_used = f->used;
	return r;
}

/* The Cheats page's and its picker's and confirm's actions (cheats_ui.h). */
static int cheats_do(int a)
{
	cheats_ui *c = &g_cv.cheats;
	switch (a) {
	case CUA_BACK: return PAGE_BACK;
	case CUA_HOME: return PAGE_HOME;
	case CUA_TOGGLE:
	case CUA_VARIANT: {
		/* saved first; the game's own flag follows only then (cheats_wiiu_set) */
		const int r = cheats_wiiu_set(c->act.cheat, c->act.on, c->act.var);
		cheats_ui_done(c, r == 0 ? CUF_OK : r == -1 ? CUF_CONFIG : CUF_FULL);
		break;
	}
	case CUA_DELETE: {
		const int i = c->act.cheat;
		const int r = cheats_wiiu_delete(i);
		if (r == -1) { /* nothing deleted: the row stays with OUR-0207 */
			cheats_ui_done(c, CUF_CODES);
			break;
		}
		cheats_ui_done(c, CUF_OK);
		if (r == -2) /* not the player's: the page never offers it */
			break;
		cheats_ui_refresh(c, cheats_wiiu_list(), cheats_wiiu_state(), i);
		if (r == 1) /* the codes went, config/cheats.txt was not written */
			cheats_ui_done(c, CUF_CONFIG);
		break;
	}
	case CUA_FIND: {
		const find_ui_from from = { cheats_wiiu_list(), g_find_size, g_find_used, search_now() };
		find_ui_open(&g_cv.find, &from);
		g_cv.page = CHEATS_PAGE_FIND;
		break;
	}
	}
	return PAGE_STAY;
}

int cheats_run_page(const char *file, const char *title, int glyphs, int paused, int resumes)
{
	cheats_ui *c = &g_cv.cheats;
	memset(&g_cv, 0, sizeof(g_cv));
	snprintf(g_cv.game, sizeof(g_cv.game), "%s", title ? title : "");
	g_cv.glyphs = glyphs;
	g_cv.page = CHEATS_PAGE_LIST;
	if (!file)
		file = "";
	if (strcmp(g_row_file, file)) { /* the row last used is this game's */
		snprintf(g_row_file, sizeof(g_row_file), "%s", file);
		g_row = -1;
	}
	g_a_guard = 0;
	const cheats_ui_from from = { cheats_wiiu_list(), cheats_wiiu_state(), file, cheats_wiiu_codes_dir_shown(), paused,
	                              paused && g_search.started, g_search.count, input_gs_set_any(), resumes, g_row };
	cheats_ui_open(c, &from);
	report_line("CHEATS: page opened %s, %d listed", paused ? "in the game" : "from Our ROMs", cheats_wiiu_list()->n);
	input_take_home();
	int touching = 0, target = -1, result = PAGE_STAY;
	while (result == PAGE_STAY) {
		cheats_ui_status(c, input_gs_set_any(), g_search.started, g_search.count);
		g_cv.count_dim = g_cv.page == CHEATS_PAGE_FIND && find_ui_blink(&g_cv.find);
		page_show();
		frame_input in;
		read_frame_with(&in, pause_events, page_hit, &touching, &target, &g_cv.glyphs);
		a_guard_frame(&in, &target);
		if (player_closing()) {
			result = PAGE_HOME;
			break;
		}
		for (int i = 0; i < in.n && result == PAGE_STAY; i++) {
			const int page = g_cv.page;
			int a, r;
			if (page == CHEATS_PAGE_FIND) {
				a = find_ui_event(&g_cv.find, in.events[i], in.targets[i]);
				r = find_do(a);
			} else {
				a = cheats_ui_event(c, in.events[i], in.targets[i]);
				r = cheats_do(a);
			}
			/* HOME: "Exit to the Wii U Menu?" over the page, from Our ROMs and in a
			 * game alike, so Cancel keeps the page as it was (Make a code's values too) */
			if (r == PAGE_HOME && !player_ask_exit())
				r = PAGE_STAY;
			result = r;
			if (a != 0 || g_cv.page != page) /* acted (CUA_NONE and FUA_NONE are 0), or another page: the rest of this frame is not its */
				i = in.n;
		}
	}
	g_row = c->row;
	report_line("CHEATS: page closed (%s)", result == PAGE_BACK ? "back" : result == PAGE_RESUME ? "resume" : "HOME");
	input_withhold();
	return result;
}
