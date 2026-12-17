/* Our64 player: GameShark codes on the console (see cheats_wiiu.h). */
#include <gctypes.h>
#include "main/rom.h"
#include "r4300/r4300.h"
#include "gc_memory/memory.h"

#include "cheats_wiiu.h"
#include "cheatstate.h"
#include "pause_wiiu.h"
#include "player.h"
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
 * leaves every cheat Off and refuses every save (cheats_wiiu_save_state -1),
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

static void paths_for(const char *file)
{
	snprintf(g_dir, sizeof(g_dir), "%s/cheats/", root() ? root() : "");
	snprintf(g_path, sizeof(g_path), "%s%s.txt", g_dir, file);
	if (!root())
		g_dir[0] = g_path[0] = 0;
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
	/* Our64's own list (cheats plan Task 16) goes here, before the player's. */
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
	if (g_list.n)
		cheatstate_get(g_file, &g_list, g_state);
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
	load(NULL);
	return g_list.n;
}

void cheats_wiiu_game_start(int run)
{
	cheats_wiiu_load(player_rom_file(), ROM_HEADER.CRC1, ROM_HEADER.CRC2, ROM_HEADER.Country_code);
	g_gs_last = 0;
	g_run = run;
	g_vis = CHEATS_WIIU_DELAY;
	report_line("CHEATS: %d listed, %d on (%08X-%08X-C:%02X)%s", g_list.n, count_on(), (unsigned)g_crc1, (unsigned)g_crc2,
	            (unsigned)g_country, run ? "" : " (the sweep: none run)");
}

void cheats_wiiu_started(int fresh)
{
	g_vis = fresh ? 0 : CHEATS_WIIU_DELAY;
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

const char *cheats_wiiu_codes_dir(void) { return g_dir; }
const char *cheats_wiiu_codes_path(void) { return g_path; }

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
	/* mupen64plus's gs_apply_cheats: the first VI boot codes, VIs 2-60 none */
	const int when = g_vis == 0 ? CHEATS_BOOT : g_vis < CHEATS_WIIU_DELAY ? -1 : CHEATS_VI;
	if (g_vis < CHEATS_WIIU_DELAY)
		g_vis++;
	if (!g_any_on || when < 0)
		return;
	/* The boot code may have been compiled by the first VI: thrown away too. */
	const cheat_mem m = { rdramb, ram_size(), interpcore ? NULL : changed, NULL };
	cheats_run(&g_list, g_state, &m, when, when == CHEATS_VI ? gs : 0);
}

/* ---- changes from the Cheats page ---- */

static int entry_var(const cheat *c, int on, int var) { return on && c->nvars ? var : -1; }

int cheats_wiiu_set(int i, int on, int var)
{
	if (i < 0 || i >= g_list.n)
		return -2;
	const cheat *c = &g_list.c[i];
	const int was_on = g_state[i].on, was_var = g_state[i].var;
	on = on != 0;
	if (cheatstate_set(g_file, c->name, on, entry_var(c, on, var)))
		return -2;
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
	if (g_list.n)
		cheatstate_get(g_file, &g_list, g_state);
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
