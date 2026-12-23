/* PC tests for cheats_ui.c: the Cheats page and its panel's choices
 * (ux/flows/cheats screens cheats and variant; build rules R22-R46 in
 * docs/ux/requirements/2026-12-16-cheats.md). */
#include "cheats_ui.h"
#include "input.h"

#include <stdio.h>
#include <string.h>

static int g_failed, g_run;

#define CHECK(cond) do { if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_failed++; return; } } while (0)
#define RUN(fn) do { g_run++; int before = g_failed; fn(); if (g_failed == before) printf("  ok   %s\n", #fn); } while (0)

enum { LIVES, LAPS, JUMP, STARS, MINE, TYPO, NCHEATS };
#define EXTRA_MAX 16
static cheat g_c[NCHEATS + EXTRA_MAX];
static cheat_variant g_v[CHEATS_VARIANTS_MAX + 10];
static cheat_list g_l;
static cheat_state g_s[NCHEATS + EXTRA_MAX];
static cheats_ui g_u;
static cheats_ui_from g_f;

static void add(const char *name, const char *note, int nvars, int mine, int bad, int button, int boot)
{
	cheat *c = &g_c[g_l.n++];
	memset(c, 0, sizeof(*c));
	snprintf(c->name, sizeof(c->name), "%s", name);
	snprintf(c->note, sizeof(c->note), "%s", note);
	c->var0 = g_l.nvars;
	c->nvars = nvars;
	g_l.nvars += nvars;
	c->mine = mine;
	c->bad_line = bad;
	c->button = button;
	c->boot = boot;
}

/* The list: 0 Infinite Lives (a note), 1 Laps Of Race (3 variants), 2 Moon
 * Jump (a button code), 3 Start With All Stars (a game-start code), 4 the
 * player's Moon Jump (2), 5 the player's Typo Code (line 3 unreadable). */
static void list(void)
{
	memset(&g_l, 0, sizeof(g_l));
	g_l.c = g_c;
	g_l.cap = (int)(sizeof(g_c) / sizeof(g_c[0]));
	g_l.vars = g_v;
	g_l.vcap = (int)(sizeof(g_v) / sizeof(g_v[0]));
	snprintf(g_v[0].name, sizeof(g_v[0].name), "1 Lap");
	snprintf(g_v[1].name, sizeof(g_v[1].name), "2 Laps");
	snprintf(g_v[2].name, sizeof(g_v[2].name), "5 Laps");
	add("Infinite Lives", "Lives stay at 9", 0, 0, 0, 0, 0);
	add("Laps Of Race", "", 3, 0, 0, 0, 0);
	add("Moon Jump", "", 0, 0, 0, 1, 0);
	add("Start With All Stars", "", 0, 0, 0, 0, 1);
	add("Moon Jump (2)", "", 0, 1, 0, 0, 0);
	add("Typo Code", "", 0, 1, 3, 0, 0);
	memset(g_s, 0, sizeof(g_s));
}

/* Opened in a game (paused) or from Our ROMs, on row. */
static void open_at(int paused, int row)
{
	list();
	memset(&g_f, 0, sizeof(g_f));
	g_f.list = &g_l;
	g_f.state = g_s;
	g_f.file = "Mario Kart 64 (USA).z64";
	g_f.paused = paused;
	g_f.gs_set = 1;
	g_f.row = row;
	cheats_ui_open(&g_u, &g_f);
}

static int ev(int e) { return cheats_ui_event(&g_u, e, -1); }

/* Opened on row with n more plain cheats after the six ("Extra 1"...). */
static void open_long(int paused, int row, int n)
{
	list();
	for (int i = 0; i < n && i < EXTRA_MAX; i++) {
		char name[24];
		snprintf(name, sizeof name, "Extra %d", i + 1);
		add(name, "", 0, 0, 0, 0, 0);
	}
	memset(&g_f, 0, sizeof(g_f));
	g_f.list = &g_l;
	g_f.state = g_s;
	g_f.file = "Mario Kart 64 (USA).z64";
	g_f.paused = paused;
	g_f.gs_set = 1;
	g_f.row = row;
	cheats_ui_open(&g_u, &g_f);
}

static int tap(int target)
{
	cheats_ui_event(&g_u, PEV_TOUCH_DOWN, target);
	return cheats_ui_event(&g_u, PEV_TOUCH_UP, target);
}

static int line(char *out, int *wrap)
{
	return cheats_ui_line(&g_u, out, CHEATS_LINE_MAX, wrap);
}

/* The caller's side of a write: the array changes when it worked. */
static void apply(int fail)
{
	if (!fail) {
		g_s[g_u.act.cheat].on = g_u.act.on;
		g_s[g_u.act.cheat].var = g_u.act.var;
	}
	cheats_ui_done(&g_u, fail);
}

static int select_to(int row)
{
	for (int i = 0; i < 20 && g_u.row != row; i++)
		ev(PEV_DOWN);
	return g_u.row == row;
}
#define select_row(row) CHECK(select_to(row))

static void rows_are_the_cheats(void)
{
	char name[CHEATS_NAME_MAX];
	for (int paused = 0; paused < 2; paused++) { /* the same from Our ROMs and in a game */
		open_at(paused, -1);
		CHECK(cheats_ui_rows(&g_u) == NCHEATS);
		for (int i = 0; i < NCHEATS; i++) {
			cheats_ui_row(&g_u, i, name, sizeof name, NULL, 0, NULL, 0);
			CHECK(!strcmp(name, g_c[i].name));
		}
	}
}

static void the_value_is_on_off_or_the_variant(void)
{
	char value[CHEATS_VALUE_MAX];
	open_at(1, -1);
	cheats_ui_row(&g_u, LIVES, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Off"));
	g_s[LIVES].on = 1;
	cheats_ui_row(&g_u, LIVES, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "On"));
	g_s[LAPS].var = 2;
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Off"));
	g_s[LAPS].on = 1;
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "5 Laps"));
	/* a code that can't be read never runs: Off whatever is held */
	g_s[TYPO].on = 1;
	cheats_ui_row(&g_u, TYPO, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Off"));
}

/* R26: the tag apart from the name, so drawing cuts the name and never the tag. */
static void tags_come_apart_from_the_name(void)
{
	char name[CHEATS_NAME_MAX], tag[CHEATS_TAG_MAX];
	open_at(1, -1);
	cheats_ui_row(&g_u, JUMP, name, sizeof name, tag, sizeof tag, NULL, 0);
	CHECK(!strcmp(name, "Moon Jump") && !strcmp(tag, "(GameShark button)"));
	cheats_ui_row(&g_u, STARS, name, sizeof name, tag, sizeof tag, NULL, 0);
	CHECK(!strcmp(name, "Start With All Stars") && !strcmp(tag, "(at game start)"));
	cheats_ui_row(&g_u, LIVES, name, sizeof name, tag, sizeof tag, NULL, 0);
	CHECK(!tag[0]);
	/* a long name stays whole here: the cut is the drawing's, before the tag */
	snprintf(g_c[JUMP].name, sizeof(g_c[JUMP].name), "%s", "A Very Long Cheat Name That Runs On And On Past The Row");
	cheats_ui_row(&g_u, JUMP, name, sizeof name, tag, sizeof tag, NULL, 0);
	CHECK(!strcmp(name, g_c[JUMP].name) && !strcmp(tag, "(GameShark button)"));
}

/* R23: A toggles, the row stays, the value is the caller's state. */
static void a_toggles_a_plain_cheat(void)
{
	char value[CHEATS_VALUE_MAX];
	open_at(1, LIVES);
	CHECK(ev(PEV_OK) == CUA_TOGGLE && g_u.act.cheat == LIVES && g_u.act.on == 1);
	apply(CUF_OK);
	cheats_ui_row(&g_u, LIVES, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(g_u.row == LIVES && g_u.screen == CUS_LIST && !strcmp(value, "On"));
	CHECK(ev(PEV_OK) == CUA_TOGGLE && g_u.act.cheat == LIVES && g_u.act.on == 0);
	apply(CUF_OK);
	cheats_ui_row(&g_u, LIVES, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(g_u.row == LIVES && !strcmp(value, "Off"));
	/* a player's plain cheat toggles too */
	select_row(MINE);
	CHECK(ev(PEV_OK) == CUA_TOGGLE && g_u.act.cheat == MINE && g_u.act.on == 1);
}

/* R38, R39 and the manifest's states: a failed write keeps the cheat and shows the red line. */
static void a_failed_save_keeps_the_cheat_and_shows_the_red_line(void)
{
	char out[CHEATS_LINE_MAX], value[CHEATS_VALUE_MAX];
	open_at(1, LIVES);
	CHECK(ev(PEV_OK) == CUA_TOGGLE);
	apply(CUF_CONFIG);
	cheats_ui_row(&g_u, LIVES, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Off"));
	CHECK(line(out, NULL) == CUL_RED && !strcmp(out, "Couldn't save to the SD card (full, locked or removed?). OUR-0203"));
	/* it goes when the selection moves */
	ev(PEV_DOWN);
	CHECK(line(out, NULL) != CUL_RED);
	ev(PEV_UP);
	CHECK(line(out, NULL) == CUL_NONE); /* its note is the panel's */
	/* and at the next A */
	ev(PEV_OK);
	apply(CUF_FULL);
	CHECK(line(out, NULL) == CUL_RED && !strcmp(out, "Too many cheats on: turn some off in other games"));
	CHECK(ev(PEV_OK) == CUA_TOGGLE);
	CHECK(line(out, NULL) != CUL_RED);
	apply(CUF_OK);
	/* the player's file: OUR-0207, after a Delete that could not be written */
	select_row(MINE);
	ev(PEV_DELETE);
	ev(PEV_RIGHT);
	CHECK(ev(PEV_OK) == CUA_DELETE);
	cheats_ui_done(&g_u, CUF_CODES);
	CHECK(g_u.row == MINE && cheats_ui_rows(&g_u) == NCHEATS);
	CHECK(line(out, NULL) == CUL_RED && !strcmp(out, "Couldn't save to the SD card (full, locked or removed?). OUR-0207"));
	/* a variant that could not be saved: back on the list, the cheat as it was, red */
	select_row(LAPS);
	ev(PEV_OK);
	CHECK(g_u.screen == CUS_VARIANT);
	ev(PEV_OK); /* the first variant, selected for a cheat never set */
	CHECK(g_u.screen == CUS_LIST && g_u.row == LAPS);
	apply(CUF_CONFIG);
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Off") && line(out, NULL) == CUL_RED);
}

static void a_on_a_cheat_with_variants_opens_the_picker(void)
{
	open_at(1, LAPS);
	CHECK(ev(PEV_OK) == CUA_NONE && g_u.screen == CUS_VARIANT && g_u.pick.cheat == LAPS);
	CHECK(ev(PEV_BACK) == CUA_NONE && g_u.screen == CUS_LIST && g_u.row == LAPS);
	/* HOME on the picker acts as on the list, the picker closed with nothing changed */
	ev(PEV_OK);
	CHECK(ev(PEV_HOME) == CUA_HOME && g_u.screen == CUS_LIST && g_u.row == LAPS && !g_s[LAPS].on);
}

/* R33, cheats D5: a cheat with a bad line can't be turned on; its line stays. */
static void a_on_a_bad_line_does_nothing(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, TYPO);
	CHECK(line(out, NULL) == CUL_BAD_LINE && !strcmp(out, "Can't read line 3 of your file"));
	int refused = g_u.refused;
	CHECK(ev(PEV_OK) == CUA_NONE && g_u.refused == refused + 1);
	CHECK(g_u.screen == CUS_LIST && g_u.row == TYPO && !g_s[TYPO].on);
	CHECK(line(out, NULL) == CUL_BAD_LINE);
	/* a tap on it is A: nothing either */
	CHECK(tap(TYPO) == CUA_NONE && g_u.screen == CUS_LIST);
}

/* R10, R36: Y asks on a player's cheat, Cancel focused, Delete right; Y elsewhere nothing. */
static void y_asks_before_deleting_a_players_cheat(void)
{
	char q[CHEATS_ASK_MAX];
	open_at(1, MINE);
	CHECK(ev(PEV_DELETE) == CUA_NONE && g_u.screen == CUS_ASK && g_u.focus == 0);
	cheats_ui_ask(&g_u, q, sizeof q);
	CHECK(!strcmp(q, "Delete Moon Jump (2)?") && !strcmp(CHEATS_DELETE_BUTTON, "Delete"));
	CHECK(ev(PEV_OK) == CUA_NONE && g_u.screen == CUS_LIST && g_u.row == MINE); /* a reflex A cancels */
	ev(PEV_DELETE);
	CHECK(ev(PEV_BACK) == CUA_NONE && g_u.screen == CUS_LIST); /* B cancels */
	ev(PEV_DELETE);
	ev(PEV_RIGHT);
	CHECK(g_u.focus == 1);
	CHECK(ev(PEV_OK) == CUA_DELETE && g_u.act.cheat == MINE && g_u.screen == CUS_LIST);
	/* touch: the confirm's buttons are pause_button_rect's */
	ev(PEV_DELETE);
	int r[4];
	pause_button_rect(1, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == 1);
	/* R4: the first tap on Delete only selects it; a tap on the selected button acts */
	g_u.act.cheat = -1;
	CHECK(tap(1) == CUA_NONE && g_u.screen == CUS_ASK && g_u.focus == 1 && g_u.act.cheat == -1);
	CHECK(tap(1) == CUA_DELETE && g_u.act.cheat == MINE && g_u.screen == CUS_LIST);
	/* a tap on the focused Cancel cancels; down on one button, up on the other: nothing */
	ev(PEV_DELETE);
	CHECK(tap(0) == CUA_NONE && g_u.screen == CUS_LIST);
	ev(PEV_DELETE);
	cheats_ui_event(&g_u, PEV_TOUCH_DOWN, 1);
	CHECK(cheats_ui_event(&g_u, PEV_TOUCH_UP, 0) == CUA_NONE && g_u.screen == CUS_ASK && g_u.focus == 0);
	/* HOME on the confirm: closed, CUA_HOME */
	CHECK(ev(PEV_HOME) == CUA_HOME && g_u.screen == CUS_LIST);
	/* Y on a bundled cheat, the player's two aside: nothing */
	for (int row = 0; row < NCHEATS; row++) {
		open_at(1, row);
		const int r2 = ev(PEV_DELETE);
		if (row == MINE || row == TYPO)
			CHECK(g_u.screen == CUS_ASK);
		else
			CHECK(r2 == CUA_NONE && g_u.screen == CUS_LIST);
	}
}

/* R37: after Delete the row after it is selected. */
static void after_delete_the_row_after_is_selected(void)
{
	char name[CHEATS_NAME_MAX];
	open_at(1, MINE);
	ev(PEV_DELETE);
	ev(PEV_RIGHT);
	CHECK(ev(PEV_OK) == CUA_DELETE);
	/* the caller removes the cheat and reads the list again */
	g_c[MINE] = g_c[TYPO];
	g_s[MINE] = g_s[TYPO];
	g_l.n = NCHEATS - 1;
	cheats_ui_done(&g_u, CUF_OK);
	cheats_ui_refresh(&g_u, &g_l, g_s, g_u.act.cheat);
	cheats_ui_row(&g_u, g_u.row, name, sizeof name, NULL, 0, NULL, 0);
	CHECK(g_u.row == MINE && !strcmp(name, "Typo Code") && cheats_ui_rows(&g_u) == NCHEATS - 1);
	/* the last cheat from Our ROMs: the one before it is the last row now */
	open_at(0, TYPO);
	ev(PEV_DELETE);
	ev(PEV_RIGHT);
	CHECK(ev(PEV_OK) == CUA_DELETE && g_u.act.cheat == TYPO);
	g_l.n = NCHEATS - 1;
	cheats_ui_refresh(&g_u, &g_l, g_s, g_u.act.cheat);
	CHECK(g_u.row == MINE);
	/* the only one */
	g_l.n = 0;
	cheats_ui_refresh(&g_u, &g_l, g_s, 0);
	CHECK(g_u.row == 0 && cheats_ui_rows(&g_u) == 0);
}

/* R29: up on the first row goes to the last, down on the last to the first. */
static void up_and_down_wrap(void)
{
	for (int paused = 0; paused < 2; paused++) {
		open_at(paused, -1);
		CHECK(g_u.row == 0);
		ev(PEV_UP);
		CHECK(g_u.row == NCHEATS - 1);
		ev(PEV_DOWN);
		CHECK(g_u.row == 0);
	}
	/* an empty list from Our ROMs: no rows, nothing moves */
	open_at(0, -1);
	g_l.n = 0;
	cheats_ui_refresh(&g_u, &g_l, g_s, 0);
	ev(PEV_UP);
	ev(PEV_DOWN);
	CHECK(g_u.row == 0 && ev(PEV_OK) == CUA_NONE);
}

/* R13: the selected row is in view after every move, the wrap included. */
static void the_list_scrolls_with_the_selection(void)
{
	open_long(1, -1, 4); /* 10 rows, 7 in view */
	for (int i = 0; i < 2 * (NCHEATS + 4); i++) {
		CHECK(g_u.row >= g_u.top && g_u.row < g_u.top + CHEATS_SHOWN);
		ev(PEV_DOWN);
	}
	for (int i = 0; i < 2 * (NCHEATS + 4); i++) {
		ev(PEV_UP);
		CHECK(g_u.row >= g_u.top && g_u.row < g_u.top + CHEATS_SHOWN);
	}
	/* opened on a row far down, it is in view */
	open_long(1, NCHEATS + 3, 4);
	CHECK(g_u.row >= g_u.top && g_u.row < g_u.top + CHEATS_SHOWN && g_u.top + CHEATS_SHOWN <= cheats_ui_rows(&g_u));
}

/* R28, cheats D8: the row last used, else the first. */
static void it_opens_on_the_row_last_used(void)
{
	open_at(1, -1);
	CHECK(g_u.row == 0);
	open_at(1, STARS);
	CHECK(g_u.row == STARS);
	open_at(1, 99); /* a list that got shorter */
	CHECK(g_u.row == 0);
}

/* R31: the first that applies; one line, never two. */
static void the_line_takes_the_first_that_applies(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, LIVES);
	CHECK(line(out, NULL) == CUL_NONE && !*out); /* the note is the panel's, never the line */
	/* What it changed stays */
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_STAYS && !strcmp(out, "What it changed stays until the game changes it back, or Reset game"));
	/* red beats it */
	ev(PEV_OK);
	apply(CUF_CONFIG);
	CHECK(line(out, NULL) == CUL_RED);
	/* a button code without a GameShark button beats the path on the last row */
	open_at(0, -1);
	g_c[TYPO].bad_line = 0;
	g_c[TYPO].button = 1;
	snprintf(g_c[TYPO].note, sizeof(g_c[TYPO].note), "A note");
	cheats_ui_status(&g_u, 0);
	select_row(TYPO);
	CHECK(line(out, NULL) == CUL_SET_GS);
	/* Can't read line beats Set a GameShark button */
	g_c[TYPO].bad_line = 7;
	CHECK(line(out, NULL) == CUL_BAD_LINE && !strcmp(out, "Can't read line 7 of your file"));
	/* the red line beats Can't read line */
	g_c[TYPO].bad_line = 0;
	ev(PEV_OK);
	apply(CUF_CONFIG);
	CHECK(line(out, NULL) == CUL_RED);
	g_c[TYPO].bad_line = 7;
	CHECK(line(out, NULL) == CUL_RED);
	/* the path on the last row, a note or not */
	open_at(0, TYPO);
	g_c[TYPO].bad_line = 0;
	snprintf(g_c[TYPO].note, sizeof(g_c[TYPO].note), "A note");
	CHECK(line(out, NULL) == CUL_PATH);
	g_c[TYPO].note[0] = 0;
	CHECK(line(out, NULL) == CUL_PATH);
	/* nothing on a row that is not the last */
	open_at(1, LAPS);
	CHECK(line(out, NULL) == CUL_NONE && !out[0]);
}

/* R32: a button code with no GameShark button set, On or Off. */
static void a_button_code_asks_for_a_gameshark_button(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, JUMP);
	CHECK(line(out, NULL) == CUL_NONE); /* gs_set */
	cheats_ui_status(&g_u, 0);
	CHECK(line(out, NULL) == CUL_SET_GS && !strcmp(out, "Set a GameShark button: Settings > Controllers > Edit buttons"));
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(g_s[JUMP].on && line(out, NULL) == CUL_SET_GS);
	/* other rows: none */
	ev(PEV_UP);
	CHECK(line(out, NULL) != CUL_SET_GS);
	/* turned off mid-game: Set a GameShark button still wins over What it changed stays */
	ev(PEV_DOWN);
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(!g_s[JUMP].on && line(out, NULL) == CUL_SET_GS);
}

/* R30: a game-start code turned on mid-game, or from Our ROMs for a game that will resume. */
static void a_game_start_code_takes_effect_after_reset(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, STARS);
	CHECK(line(out, NULL) == CUL_NONE);
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_RESET && !strcmp(out, "Takes effect after Reset game"));
	ev(PEV_DOWN); /* goes when the selection moves */
	ev(PEV_UP);
	CHECK(line(out, NULL) == CUL_NONE);
	/* from Our ROMs, the game resuming */
	open_at(0, STARS);
	g_u.resumes = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_RESET);
	/* from Our ROMs, a fresh start: the code runs at it, no line */
	open_at(0, STARS);
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_NONE);
	/* a plain code turned on mid-game: no line */
	open_at(1, MINE);
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_NONE);
}

/* R30, R45: turned off mid-game says what stays; not from Our ROMs, not for a cheat that was off. */
static void turned_off_mid_game_says_what_stays(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, LIVES);
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_STAYS);
	ev(PEV_OK); /* on again: the line goes */
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_NONE);
	ev(PEV_OK);
	apply(CUF_OK);
	ev(PEV_DOWN); /* goes when the selection moves */
	ev(PEV_UP);
	CHECK(line(out, NULL) == CUL_NONE);
	/* from Our ROMs nothing runs: no line */
	open_at(0, LIVES);
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_NONE);
	/* the picker's Off for an On cheat */
	open_at(1, LAPS);
	g_s[LAPS].on = 1;
	g_s[LAPS].var = 1;
	ev(PEV_OK);
	while (g_u.pick.row > 0)
		ev(PEV_UP);
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.on == 0 && g_u.act.var == 1 && g_u.screen == CUS_LIST);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_STAYS && g_u.row == LAPS);
}

/* The widescreen cheat (wide) turned off mid-game: with restore codes its
 * values go back at the next VI (no line); without, "Takes effect after
 * Reset game". From Our ROMs nothing runs: no line. */
static void the_widescreen_cheat_off_mid_game(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, LIVES);
	g_c[LIVES].wide = 1;
	g_c[LIVES].nrcodes = 2;
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(!g_s[LIVES].on && line(out, NULL) == CUL_NONE);
	ev(PEV_OK); /* on mid-game: its codes run at the next VI */
	apply(CUF_OK);
	CHECK(g_s[LIVES].on && line(out, NULL) == CUL_NONE);
	open_at(1, LIVES);
	g_c[LIVES].wide = 1;
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_RESET && !strcmp(out, "Takes effect after Reset game"));
	open_at(0, LIVES);
	g_c[LIVES].wide = 1;
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_NONE);
	/* from Our ROMs for a game that will resume: its autosave holds the patched code */
	open_at(0, LIVES);
	g_u.resumes = 1;
	g_c[LIVES].wide = 1;
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(!g_s[LIVES].on && line(out, NULL) == CUL_RESET);
	open_at(0, LIVES); /* with restore codes the resume runs them: no line */
	g_u.resumes = 1;
	g_c[LIVES].wide = 1;
	g_c[LIVES].nrcodes = 2;
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_NONE);
	open_at(0, LIVES); /* a plain cheat turned off from Our ROMs, resuming: no line, as before */
	g_u.resumes = 1;
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_NONE);
}

/* The widescreen cheat turned from on to off: only Reset game undoes it when
 * it has no restore codes and the game runs or will resume. */
static void the_widescreen_cheat_off_needs_reset_without_restore_codes(void)
{
	CHECK(cheats_wide_off_reset(1, 0, 0, 1, 0) && cheats_wide_off_reset(1, 0, 0, 0, 1) && cheats_wide_off_reset(1, 0, 0, 1, 1));
	CHECK(!cheats_wide_off_reset(1, 0, 0, 0, 0)); /* from Our ROMs, a fresh start */
	CHECK(!cheats_wide_off_reset(1, 0, 3, 1, 0) && !cheats_wide_off_reset(1, 0, 3, 0, 1)); /* restore codes */
	CHECK(!cheats_wide_off_reset(0, 0, 0, 1, 1) && !cheats_wide_off_reset(1, 1, 0, 1, 1) && !cheats_wide_off_reset(0, 1, 0, 1, 1));
}

/* R34, R35, cheats D3 D4: the path on the last row, a place to wrap before it. */
static void the_last_row_says_where_your_codes_go(void)
{
	char out[CHEATS_LINE_MAX];
	int wrap = -1;
	open_at(1, TYPO);
	g_c[TYPO].bad_line = 0;
	CHECK(line(out, &wrap) == CUL_PATH);
	CHECK(!strcmp(out, "Your codes: sd:/wiiu/our64/cheats/Mario Kart 64 (USA).z64.txt"));
	CHECK(wrap == (int)strlen("Your codes: ") && !strncmp(out + wrap, "sd:/", 4));
	/* from Our ROMs, on the last cheat */
	open_at(0, TYPO);
	g_c[TYPO].bad_line = 0;
	CHECK(line(out, &wrap) == CUL_PATH && wrap == (int)strlen("Your codes: "));
	ev(PEV_UP);
	CHECK(line(out, &wrap) == CUL_NONE && wrap == 0);
	/* a standalone app's own folder */
	list();
	g_f.codes_dir = "sd:/wiiu/our64-apps/mk64/cheats/";
	g_f.row = NCHEATS - 1;
	g_c[TYPO].bad_line = 0;
	cheats_ui_open(&g_u, &g_f);
	CHECK(line(out, NULL) == CUL_PATH && !strcmp(out, "Your codes: sd:/wiiu/our64-apps/mk64/cheats/Mario Kart 64 (USA).z64.txt"));
	/* a long ROM name: the whole file name, never cut */
	static char longname[256];
	memset(longname, 'x', 200);
	memcpy(longname + 200, ".z64", 5);
	g_f.file = longname;
	g_f.codes_dir = NULL;
	cheats_ui_open(&g_u, &g_f);
	CHECK(line(out, &wrap) == CUL_PATH && strstr(out, longname));
	CHECK(!strcmp(out + strlen(out) - 8, ".z64.txt"));
	/* the longest: the longer lead, a full folder, a 255-byte file name, all whole */
	static char dir[192], file[256];
	memset(dir, 'd', sizeof dir - 2);
	dir[sizeof dir - 2] = '/';
	memset(file, 'f', sizeof file - 1);
	g_f.file = file;
	g_f.codes_dir = dir;
	cheats_ui_open(&g_u, &g_f);
	g_l.n = 0;
	cheats_ui_refresh(&g_u, &g_l, g_s, 0);
	CHECK(line(out, &wrap) == CUL_EMPTY && strlen(out) == strlen("No cheats for this game. Your codes: ") + 191 + 255 + 4);
	CHECK(!strcmp(out + strlen(out) - 4, ".txt"));
}

static void an_empty_list_says_where_your_codes_go(void)
{
	char out[CHEATS_LINE_MAX];
	for (int paused = 0; paused < 2; paused++) {
		int wrap = -1;
		open_at(paused, -1);
		g_l.n = 0;
		cheats_ui_refresh(&g_u, &g_l, g_s, 0);
		CHECK(cheats_ui_rows(&g_u) == 0 && g_u.row == 0);
		CHECK(line(out, &wrap) == CUL_EMPTY);
		CHECK(!strcmp(out, "No cheats for this game. Your codes: sd:/wiiu/our64/cheats/Mario Kart 64 (USA).z64.txt"));
		CHECK(!strncmp(out + wrap, "sd:/", 4));
		CHECK(ev(PEV_OK) == CUA_NONE && ev(PEV_BACK) == CUA_BACK);
	}
}

/* R22, R8: one warning line under the headline. */
static void the_warning_line(void)
{
	CHECK(!strcmp(cheats_ui_warning(), "Warning: Cheats can crash the game or corrupt its saves"));
}

static const char *ok_label(void)
{
	pause_key k[8];
	int n = cheats_ui_legend(&g_u, INPUT_PRO, k, 8);
	for (int i = 0; i < n; i++)
		if (k[i].glyph == GLYPH_A)
			return k[i].label;
	return NULL;
}

static int has_key(int type, int glyph, const char *label)
{
	pause_key k[8];
	int n = cheats_ui_legend(&g_u, type, k, 8);
	for (int i = 0; i < n; i++)
		if (k[i].glyph == glyph && (!label || !strcmp(k[i].label, label)))
			return 1;
	return 0;
}

/* R36, R2: (A) names what A does; (Y) Delete only on a player's cheat; no (A) where A does nothing. */
static void the_legend_names_what_a_does(void)
{
	open_at(1, LIVES);
	CHECK(ok_label() && !strcmp(ok_label(), "Turn on"));
	g_s[LIVES].on = 1;
	CHECK(!strcmp(ok_label(), "Turn off"));
	CHECK(has_key(INPUT_PRO, GLYPH_B, "Back") && !has_key(INPUT_PRO, GLYPH_DPAD, NULL));
	CHECK(!has_key(INPUT_PRO, GLYPH_Y, NULL));
	select_row(LAPS);
	CHECK(!strcmp(ok_label(), "OK")); /* Our64's (A) OK (setup.c) */
	CHECK(!has_key(INPUT_PRO, GLYPH_Y, NULL));
	select_row(MINE);
	CHECK(!strcmp(ok_label(), "Turn on") && has_key(INPUT_PRO, GLYPH_Y, "Delete"));
	CHECK(has_key(INPUT_WIIMOTE, GLYPH_MINUS, "Delete") && has_key(INPUT_WIIMOTE, GLYPH_2, "Turn on"));
	CHECK(has_key(INPUT_WIIMOTE, GLYPH_1, "Back"));
	select_row(TYPO); /* a bad line: A does nothing, so no (A); Y still deletes it */
	CHECK(!ok_label() && has_key(INPUT_PRO, GLYPH_Y, "Delete"));
	/* B left of A */
	select_row(LIVES);
	pause_key k[8];
	int n = cheats_ui_legend(&g_u, INPUT_PRO, k, 8), b = -1, a = -1;
	for (int i = 0; i < n; i++) {
		if (k[i].glyph == GLYPH_B)
			b = i;
		if (k[i].glyph == GLYPH_A)
			a = i;
	}
	CHECK(b >= 0 && a > b);
	/* an empty list from Our ROMs: no (A) */
	open_at(0, -1);
	g_l.n = 0;
	cheats_ui_refresh(&g_u, &g_l, g_s, 0);
	CHECK(!ok_label() && has_key(INPUT_PRO, GLYPH_B, "Back"));
	/* the confirm: Cancel, OK */
	open_at(1, MINE);
	ev(PEV_DELETE);
	CHECK(has_key(INPUT_PRO, GLYPH_B, "Cancel") && !strcmp(ok_label(), "OK"));
	CHECK(has_key(INPUT_PRO, GLYPH_HOME, "Wii U Menu")); /* HOME acts there, as in pause's confirm */
	/* the panel: OK, Back to the list */
	open_at(1, LAPS);
	ev(PEV_OK);
	CHECK(!strcmp(ok_label(), "OK") && !has_key(INPUT_PRO, GLYPH_DPAD, NULL) && has_key(INPUT_PRO, GLYPH_B, "Back to the list") && !has_key(INPUT_PRO, GLYPH_Y, NULL));
}

/* R43, R46: Off first; the filled ring on what is in use; selection on the
 * variant in use, or the saved one for an Off cheat, else the first. */
static void the_picker_lists_off_then_the_variants(void)
{
	open_at(1, LAPS);
	ev(PEV_OK);
	const variant_ui *v = &g_u.pick;
	CHECK(v->count == 4 && !strcmp(variant_name(v, 0), "Off") && !strcmp(variant_name(v, 3), "5 Laps"));
	CHECK(variant_ring(v, 0) && !variant_ring(v, 1) && !variant_ring(v, 2) && !variant_ring(v, 3));
	CHECK(v->row == 1); /* never chosen: the first variant (R46) */
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.cheat == LAPS && g_u.act.on == 1 && g_u.act.var == 0);
	apply(CUF_OK);
	/* On with 2 Laps: the ring and the selection on it */
	g_s[LAPS].var = 1;
	ev(PEV_OK);
	CHECK(v->row == 2 && variant_ring(v, 2) && !variant_ring(v, 0));
	/* the same one again: back, nothing changed */
	CHECK(ev(PEV_OK) == CUA_NONE && g_u.screen == CUS_LIST);
	/* Off with a saved variant: ring on Off, selection on the saved one */
	g_s[LAPS].on = 0;
	g_s[LAPS].var = 2;
	ev(PEV_OK);
	CHECK(v->row == 3 && variant_ring(v, 0) && !variant_ring(v, 3));
	/* a saved variant out of range: the first */
	ev(PEV_BACK);
	g_s[LAPS].var = 9;
	ev(PEV_OK);
	CHECK(v->row == 1);
	/* no wrap, as choice_ui */
	ev(PEV_UP);
	ev(PEV_UP);
	CHECK(v->row == 0);
	ev(PEV_DOWN);
	ev(PEV_DOWN);
	ev(PEV_DOWN);
	ev(PEV_DOWN);
	CHECK(v->row == 3);
}

/* R45, the manifest: A on Off for an Off cheat changes nothing and shows no line. */
static void off_for_an_off_cheat_changes_nothing(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, LAPS);
	ev(PEV_OK);
	ev(PEV_UP);
	CHECK(g_u.pick.row == 0);
	CHECK(ev(PEV_OK) == CUA_NONE && g_u.screen == CUS_LIST && g_u.row == LAPS);
	CHECK(line(out, NULL) == CUL_NONE && !g_s[LAPS].on);
	/* B: back, nothing changed */
	ev(PEV_OK);
	ev(PEV_DOWN);
	CHECK(ev(PEV_BACK) == CUA_NONE && g_u.screen == CUS_LIST && g_u.row == LAPS && !g_s[LAPS].on);
}

/* 140 variants and Off: its own list, not choice_ui's 32. */
static void the_picker_holds_140_variants(void)
{
	open_at(1, LAPS);
	g_c[LAPS].var0 = 0;
	g_c[LAPS].nvars = CHEATS_VARIANTS_MAX + 5;
	for (int i = 0; i < CHEATS_VARIANTS_MAX + 5; i++)
		snprintf(g_v[i].name, sizeof(g_v[i].name), "Level %d", i + 1);
	g_s[LAPS].on = 1;
	g_s[LAPS].var = 129;
	ev(PEV_OK);
	const variant_ui *v = &g_u.pick;
	CHECK(v->count == CHEATS_VARIANTS_MAX + 1 && !strcmp(variant_name(v, CHEATS_VARIANTS_MAX), "Level 140"));
	CHECK(v->row == 130 && variant_ring(v, 130) && v->row >= v->top && v->row < v->top + CHEATS_SHOWN);
	for (int i = 0; i < 200; i++) {
		ev(PEV_DOWN);
		CHECK(v->row >= v->top && v->row < v->top + CHEATS_SHOWN);
	}
	CHECK(v->row == CHEATS_VARIANTS_MAX);
	for (int i = 0; i < 200; i++) {
		ev(PEV_UP);
		CHECK(g_u.screen == CUS_VARIANT && v->row >= v->top && v->row < v->top + CHEATS_SHOWN);
	}
	CHECK(v->row == 0 && v->top == 0);
	for (int i = 0; i < CHEATS_VARIANTS_MAX; i++)
		ev(PEV_DOWN);
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.var == CHEATS_VARIANTS_MAX - 1);
	/* a saved variant past what the picker shows (a stale config/ entry): its name in the list, no ring */
	char value[CHEATS_VALUE_MAX];
	g_s[LAPS].var = CHEATS_VARIANTS_MAX + 2;
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Level 143"));
	ev(PEV_OK);
	for (int i = 0; i < v->count; i++)
		CHECK(!variant_ring(v, i));
	/* variant_name of a cheat that is not in the list: "" */
	variant_ui bad = *v;
	bad.cheat = NCHEATS + 3;
	CHECK(!strcmp(variant_name(&bad, 1), ""));
	bad.cheat = -1;
	CHECK(!strcmp(variant_name(&bad, 1), ""));
}

/* Laps Of Race's variants replaced by names (after the three laps' in g_v). */
static void give_choices(int cheat, int n, const char *const *names)
{
	g_c[cheat].var0 = 3;
	g_c[cheat].nvars = n;
	for (int i = 0; i < n; i++)
		snprintf(g_v[3 + i].name, sizeof(g_v[3 + i].name), "%s", names[i]);
}

/* mupencheat.txt's own "Off" choices: the picker has its Off row, so a choice
 * named Off is left out (unless it is the only one), and one left named On
 * makes a plain cheat (MK64 "Have Bonus Mode and All Gold Cups", 0000:"Off",00FF:"On"). */
static void a_choice_named_off_is_left_out(void)
{
	int map[CHEATS_VARIANTS_MAX];
	open_at(1, LAPS);
	/* Laps: no Off, every choice in list order */
	CHECK(cheats_ui_choices(&g_l, LAPS, map, CHEATS_VARIANTS_MAX) == 3 && map[0] == 0 && map[1] == 1 && map[2] == 2);
	CHECK(cheats_ui_choices(&g_l, LAPS, NULL, CHEATS_VARIANTS_MAX) == 3 && cheats_ui_plain_var(&g_l, LAPS) == -1);
	/* no variants, or no such cheat: none */
	CHECK(cheats_ui_choices(&g_l, LIVES, map, CHEATS_VARIANTS_MAX) == 0 && cheats_ui_plain_var(&g_l, LIVES) == -1);
	CHECK(cheats_ui_choices(&g_l, NCHEATS, map, CHEATS_VARIANTS_MAX) == 0 && cheats_ui_choices(&g_l, -1, NULL, 5) == 0);
	/* Bonus Mode's shape */
	static const char *const bonus[] = { "Off", "On" };
	give_choices(LAPS, 2, bonus);
	CHECK(cheats_ui_choices(&g_l, LAPS, map, CHEATS_VARIANTS_MAX) == 1 && map[0] == 1);
	CHECK(cheats_ui_plain_var(&g_l, LAPS) == 1);
	/* any case, spaces at either end */
	static const char *const spaced[] = { "off ", " OFF", "Slow", "  on " };
	give_choices(LAPS, 4, spaced);
	CHECK(cheats_ui_choices(&g_l, LAPS, map, CHEATS_VARIANTS_MAX) == 2 && map[0] == 2 && map[1] == 3);
	CHECK(cheats_ui_plain_var(&g_l, LAPS) == -1); /* two choices: a picker */
	static const char *const on_spaced[] = { "OFF", " oN " };
	give_choices(LAPS, 2, on_spaced);
	CHECK(cheats_ui_plain_var(&g_l, LAPS) == 1);
	/* "Offset" is not Off */
	static const char *const offset[] = { "Offset", "On" };
	give_choices(LAPS, 2, offset);
	CHECK(cheats_ui_choices(&g_l, LAPS, map, CHEATS_VARIANTS_MAX) == 2 && cheats_ui_plain_var(&g_l, LAPS) == -1);
	/* one choice named something else than On: a picker of one */
	static const char *const fast[] = { "Off", "Fast" };
	give_choices(LAPS, 2, fast);
	CHECK(cheats_ui_choices(&g_l, LAPS, map, CHEATS_VARIANTS_MAX) == 1 && map[0] == 1 && cheats_ui_plain_var(&g_l, LAPS) == -1);
	/* a cheat whose only choice is Off keeps it */
	static const char *const only_off[] = { "Off" };
	give_choices(LAPS, 1, only_off);
	CHECK(cheats_ui_choices(&g_l, LAPS, map, CHEATS_VARIANTS_MAX) == 1 && map[0] == 0 && cheats_ui_plain_var(&g_l, LAPS) == -1);
	/* max caps the count */
	give_choices(LAPS, 4, spaced);
	CHECK(cheats_ui_choices(&g_l, LAPS, map, 1) == 1 && map[0] == 2);
}

/* A plain-"On" cheat switches On/Off with A, with CUA_VARIANT on its On choice; it reads On. */
static void a_plain_on_cheat_switches_with_a(void)
{
	char value[CHEATS_VALUE_MAX];
	static const char *const bonus[] = { "Off", "On" };
	open_at(1, LAPS);
	give_choices(LAPS, 2, bonus);
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Off") && !strcmp(ok_label(), "Turn on"));
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.screen == CUS_LIST && g_u.act.cheat == LAPS && g_u.act.on == 1 && g_u.act.var == 1);
	apply(CUF_OK);
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "On") && !strcmp(ok_label(), "Turn off"));
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.screen == CUS_LIST && g_u.act.on == 0 && g_u.act.var == 1);
	apply(CUF_OK);
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Off"));
	/* a tap on it is A too */
	CHECK(tap(LAPS) == CUA_VARIANT && g_u.act.on == 1 && g_u.screen == CUS_LIST);
	apply(CUF_OK);
	/* its "On" choice named " on " reads On all the same */
	static const char *const lower[] = { "OFF ", " on " };
	give_choices(LAPS, 2, lower);
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "On"));
	/* saved on with its dropped Off (the first build's picker allowed it): not On, and A turns it On */
	give_choices(LAPS, 2, bonus);
	g_s[LAPS].on = 1;
	g_s[LAPS].var = 0;
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(strcmp(value, "On") && !strcmp(value, "Off") && !strcmp(ok_label(), "Turn on"));
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.on == 1 && g_u.act.var == 1);
	apply(CUF_OK);
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "On") && !strcmp(ok_label(), "Turn off"));
	/* saved on with a var past its variants (writes nothing): Off, and A turns it On */
	g_s[LAPS].var = 7;
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Off") && !strcmp(ok_label(), "Turn on"));
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.on == 1 && g_u.act.var == 1);
	/* saved on its dropped Off named "OFF ": reads Off, never the raw name */
	give_choices(LAPS, 2, lower);
	g_s[LAPS].on = 1;
	g_s[LAPS].var = 0;
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Off"));
}

/* The picker's rows are Off then the choices shown: never Off twice. */
static void the_picker_never_shows_off_twice(void)
{
	char value[CHEATS_VALUE_MAX];
	static const char *const speeds[] = { "Off", "Slow", "Fast" };
	open_at(1, LAPS);
	give_choices(LAPS, 3, speeds);
	CHECK(ev(PEV_OK) == CUA_NONE && g_u.screen == CUS_VARIANT);
	const variant_ui *v = &g_u.pick;
	CHECK(v->count == 3 && !strcmp(variant_name(v, 0), "Off") && !strcmp(variant_name(v, 1), "Slow") &&
	      !strcmp(variant_name(v, 2), "Fast") && !strcmp(variant_name(v, 3), ""));
	CHECK(v->row == 1 && variant_ring(v, 0));
	/* the action's var is the variant's own index */
	ev(PEV_DOWN);
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.on == 1 && g_u.act.var == 2);
	apply(CUF_OK);
	ev(PEV_OK);
	CHECK(v->row == 2 && variant_ring(v, 2) && !variant_ring(v, 1));
	CHECK(ev(PEV_OK) == CUA_NONE); /* the one in use */
	/* a saved var on the dropped Off: its name in the list, no ring, the first choice selected */
	g_s[LAPS].var = 0;
	cheats_ui_row(&g_u, LAPS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "Off"));
	ev(PEV_OK);
	for (int i = 0; i < v->count; i++)
		CHECK(!variant_ring(v, i));
	CHECK(v->row == 1);
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.on == 1 && g_u.act.var == 1);
	apply(CUF_OK);
	/* Off from the picker keeps the saved var */
	ev(PEV_OK);
	ev(PEV_UP);
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.on == 0 && g_u.act.var == 1);
	/* Off in the middle: rows Off, Slow, Fast are variants 0 and 2 */
	static const char *const middle[] = { "Slow", "Off", "Fast" };
	give_choices(LAPS, 3, middle);
	g_s[LAPS].on = 1;
	g_s[LAPS].var = 2;
	ev(PEV_OK);
	CHECK(g_u.screen == CUS_VARIANT && v->count == 3 && v->map[0] == 0 && v->map[1] == 2);
	CHECK(!strcmp(variant_name(v, 0), "Off") && !strcmp(variant_name(v, 1), "Slow") && !strcmp(variant_name(v, 2), "Fast"));
	CHECK(v->row == 2 && variant_ring(v, 2) && !variant_ring(v, 1) && !variant_ring(v, 0));
	CHECK(ev(PEV_OK) == CUA_NONE); /* Fast, in use */
	ev(PEV_OK);
	ev(PEV_UP);
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.on == 1 && g_u.act.var == 0); /* Slow */
	g_s[LAPS].on = 0; /* Off with Fast saved: selection on Fast, A gives var 2 */
	ev(PEV_OK);
	CHECK(v->row == 2 && variant_ring(v, 0));
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.on == 1 && g_u.act.var == 2);
	/* 140 choices with none named Off: 140 kept */
	int map[CHEATS_VARIANTS_MAX];
	g_c[LAPS].var0 = 0;
	g_c[LAPS].nvars = CHEATS_VARIANTS_MAX;
	for (int i = 0; i < CHEATS_VARIANTS_MAX; i++)
		snprintf(g_v[i].name, sizeof(g_v[i].name), "Level %d", i + 1);
	CHECK(cheats_ui_choices(&g_l, LAPS, map, CHEATS_VARIANTS_MAX) == CHEATS_VARIANTS_MAX && map[CHEATS_VARIANTS_MAX - 1] == CHEATS_VARIANTS_MAX - 1);
	/* 141 with an Off first: the 140 others, all in the picker */
	g_c[LAPS].nvars = CHEATS_VARIANTS_MAX + 1;
	snprintf(g_v[0].name, sizeof(g_v[0].name), "Off");
	snprintf(g_v[CHEATS_VARIANTS_MAX].name, sizeof(g_v[0].name), "Level 141");
	CHECK(cheats_ui_choices(&g_l, LAPS, map, CHEATS_VARIANTS_MAX) == CHEATS_VARIANTS_MAX && map[0] == 1);
	g_s[LAPS].on = 0;
	ev(PEV_OK);
	CHECK(g_u.screen == CUS_VARIANT && v->count == CHEATS_VARIANTS_MAX + 1 && !strcmp(variant_name(v, CHEATS_VARIANTS_MAX), "Level 141"));
}

/* Rows at their drawn size (44 px, layout B); a tap selects, a tap on the selected row is A. */
static void a_tap_selects_and_a_second_tap_acts(void)
{
	int r[4];
	for (int i = 0; i < CHEATS_SHOWN; i++) {
		cheats_ui_row_rect(i, r);
		CHECK(r[3] >= 40 && r[1] + r[3] <= 412); /* above the legend's bar */
		if (i) {
			int p[4];
			cheats_ui_row_rect(i - 1, p);
			CHECK(p[1] + p[3] <= r[1]);
		}
	}
	open_at(1, -1);
	cheats_ui_row_rect(2, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == 2);
	CHECK(cheats_ui_hit(&g_u, 0, 0) == -1);
	CHECK(tap(2) == CUA_NONE && g_u.row == JUMP);
	CHECK(tap(2) == CUA_TOGGLE && g_u.act.cheat == JUMP);
	apply(CUF_OK);
	/* down and up on different rows: nothing */
	cheats_ui_event(&g_u, PEV_TOUCH_DOWN, 1);
	CHECK(cheats_ui_event(&g_u, PEV_TOUCH_UP, 0) == CUA_NONE && g_u.row == JUMP);
	/* scrolled: the shown-th row is top + shown */
	open_long(1, 12, 10);
	CHECK(g_u.top > 0);
	cheats_ui_row_rect(0, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == g_u.top);
	/* the panel's choices: a tap sets one at once */
	open_at(1, LAPS);
	ev(PEV_OK);
	cheats_ui_choice_rect(3, 4, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == CHEATS_HIT_CHOICE + 3);
	CHECK(tap(CHEATS_HIT_CHOICE + 3) == CUA_VARIANT && g_u.act.var == 2 && g_u.screen == CUS_LIST);
	CHECK(ev(PEV_BACK) == CUA_BACK && ev(PEV_HOME) == CUA_HOME);
}

/* R31: whatever the state, one line, no line break in it. */
static void never_two_lines(void)
{
	char out[CHEATS_LINE_MAX];
	for (int paused = 0; paused < 2; paused++)
		for (int gs = 0; gs < 2; gs++)
			for (int fail = 0; fail < 4; fail++)
				for (int row = 0; row < NCHEATS; row++) {
					open_at(paused, row);
					cheats_ui_status(&g_u, gs);
					g_u.resumes = 1;
					for (int i = 0; i < NCHEATS; i++)
						snprintf(g_c[i].note, sizeof(g_c[i].note), "Note %d", i);
					g_s[row].on = 1;
					const int a = ev(PEV_OK);
					if (g_u.screen == CUS_VARIANT)
						ev(PEV_OK);
					if (a == CUA_TOGGLE || g_u.act_kind)
						apply(fail);
					const int k = line(out, NULL);
					CHECK(!strchr(out, '\n') && (k == CUL_NONE) == !out[0]);
					CHECK((k == CUL_RED) == (fail != CUF_OK && a != CUA_NONE));
				}
}

/* A touch begun on one screen is not a tap on the next (probe: finger down on
 * a row, A, B, lift reopened the picker). */
static void a_touch_does_not_cross_screens(void)
{
	open_at(1, LAPS);
	cheats_ui_event(&g_u, PEV_TOUCH_DOWN, LAPS);
	ev(PEV_OK);
	CHECK(g_u.screen == CUS_VARIANT);
	ev(PEV_BACK);
	CHECK(cheats_ui_event(&g_u, PEV_TOUCH_UP, LAPS) == CUA_NONE && g_u.screen == CUS_LIST);
	/* down on a choice in the panel, B, up on it from the list: nothing */
	ev(PEV_OK);
	cheats_ui_event(&g_u, PEV_TOUCH_DOWN, CHEATS_HIT_CHOICE + 1);
	ev(PEV_BACK);
	CHECK(cheats_ui_event(&g_u, PEV_TOUCH_UP, CHEATS_HIT_CHOICE + 1) == CUA_NONE && g_u.row == LAPS && g_u.screen == CUS_LIST && !g_s[LAPS].on);
	/* down on a choice from the list, A into the panel, up on it: nothing */
	cheats_ui_event(&g_u, PEV_TOUCH_DOWN, CHEATS_HIT_CHOICE + 1);
	ev(PEV_OK);
	CHECK(cheats_ui_event(&g_u, PEV_TOUCH_UP, CHEATS_HIT_CHOICE + 1) == CUA_NONE && g_u.screen == CUS_VARIANT && !g_s[LAPS].on);
	/* down on the confirm's Delete, B, Y, up on it: still asking, Cancel focused */
	open_at(1, MINE);
	ev(PEV_DELETE);
	ev(PEV_RIGHT);
	cheats_ui_event(&g_u, PEV_TOUCH_DOWN, 1);
	ev(PEV_BACK);
	ev(PEV_DELETE);
	CHECK(cheats_ui_event(&g_u, PEV_TOUCH_UP, 1) == CUA_NONE && g_u.screen == CUS_ASK && g_u.focus == 0);
}

/* A refresh keeps the list where it was, scrolled only as far as the selection needs. */
static void a_refresh_keeps_the_list_where_it_was(void)
{
	open_long(1, -1, 10);
	select_row(9);
	CHECK(g_u.top == 3);
	cheats_ui_refresh(&g_u, &g_l, g_s, 9);
	CHECK(g_u.row == 9 && g_u.top == 3);
	g_l.n = 2; /* shorter: top clamped */
	cheats_ui_refresh(&g_u, &g_l, g_s, 1);
	CHECK(g_u.row == 1 && g_u.top == 0);
}

/* cheats_ui_status: what the caller learns while the page is up. */
static void the_status_follows_the_caller(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, JUMP);
	cheats_ui_status(&g_u, 0);
	CHECK(line(out, NULL) == CUL_SET_GS);
	cheats_ui_status(&g_u, 1);
	CHECK(line(out, NULL) == CUL_NONE);
}

/* ==== layout B: the list at the left, the panel at the right ==== */

/* Rows 44 px, 4 px apart, 7 from y 80 at x 40, 450 wide, ending at the
 * legend's bar (412); the panel x 516-814, y 80-412; its choices 40 px, 6 px
 * apart, x 532, 266 wide, the last ending at y 398. */
static void rows_and_panel_rects(void)
{
	int r[4], p[4];
	CHECK(CHEATS_SHOWN == 7 && CHEATS_CHOICES_SHOWN == 4);
	for (int i = 0; i < CHEATS_SHOWN; i++) {
		cheats_ui_row_rect(i, r);
		CHECK(r[0] == 40 && r[1] == 80 + 48 * i && r[2] == 450 && r[3] == 44);
	}
	cheats_ui_row_rect(CHEATS_SHOWN - 1, r);
	CHECK(r[1] + r[3] == 412);
	cheats_ui_panel_rect(p);
	CHECK(p[0] == 516 && p[1] == 80 && p[2] == 298 && p[3] == 332);
	int b[4];
	cheats_ui_scrollbar_rect(b);
	CHECK(b[0] == 498 && b[1] == 80 && b[2] == 6 && b[3] == 332); /* y 80-412 */
	CHECK(r[0] + r[2] < b[0] && b[0] + b[2] < p[0]); /* between the list and the panel */
	for (int n = 1; n <= CHEATS_CHOICES_SHOWN; n++)
		for (int i = 0; i < n; i++) {
			cheats_ui_choice_rect(i, n, r);
			CHECK(r[0] == 532 && r[2] == 266 && r[3] == 40);
			CHECK(r[1] + r[3] == 398 - 46 * (n - 1 - i)); /* bottom-aligned */
			CHECK(r[0] >= p[0] && r[0] + r[2] <= p[0] + p[2] && r[1] >= p[1]);
		}
}

/* 7 rows in view: a list of 7 does not scroll; a longer one keeps the selection in view. */
static void seven_rows_shown_and_scroll(void)
{
	open_long(1, -1, 1); /* 7 cheats */
	for (int i = 0; i < NCHEATS + 1; i++) {
		CHECK(g_u.top == 0);
		ev(PEV_DOWN);
	}
	open_long(1, -1, 11); /* 17 rows */
	CHECK(cheats_ui_rows(&g_u) == 17);
	for (int i = 0; i < 6; i++)
		ev(PEV_DOWN);
	CHECK(g_u.row == 6 && g_u.top == 0);
	ev(PEV_DOWN);
	CHECK(g_u.row == 7 && g_u.top == 1);
	ev(PEV_UP);
	ev(PEV_UP);
	CHECK(g_u.row == 5 && g_u.top == 1);
	ev(PEV_DOWN);
	ev(PEV_DOWN);
	int r[4];
	cheats_ui_row_rect(6, r); /* the 7th shown row is top + 6 */
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == g_u.top + 6);
	/* opened far down: in view, near the middle */
	open_long(1, 12, 11);
	CHECK(g_u.row == 12 && g_u.top <= 12 && 12 < g_u.top + CHEATS_SHOWN && g_u.top + CHEATS_SHOWN <= 17);
}

/* A, or D-pad right, on a cheat with choices puts the selection in the panel's
 * choices, on the saved one, else the first; on other rows right does nothing. */
static void a_and_right_enter_the_panel_on_the_saved_choice(void)
{
	open_at(1, LAPS);
	const variant_ui *v = &g_u.pick;
	CHECK(g_u.screen == CUS_LIST && v->cheat == LAPS && v->count == 4); /* shown before A */
	CHECK(ev(PEV_RIGHT) == CUA_NONE && g_u.screen == CUS_VARIANT && v->row == 1 && g_u.row == LAPS);
	ev(PEV_BACK);
	g_s[LAPS].var = 2; /* Off with 5 Laps saved */
	CHECK(ev(PEV_OK) == CUA_NONE && g_u.screen == CUS_VARIANT && v->row == 3 && variant_ring(v, 0));
	ev(PEV_LEFT);
	g_s[LAPS].on = 1;
	g_s[LAPS].var = 1;
	CHECK(ev(PEV_RIGHT) == CUA_NONE && g_u.screen == CUS_VARIANT && v->row == 2 && variant_ring(v, 2));
	/* right on a plain cheat and a bad line: nothing */
	for (int row = 0; row < NCHEATS; row++) {
		if (row == LAPS)
			continue;
		open_at(1, row);
		CHECK(ev(PEV_RIGHT) == CUA_NONE && g_u.screen == CUS_LIST && g_u.row == row && g_u.act_kind == CUA_NONE);
		CHECK(g_u.pick.count == 0); /* no choices in the panel */
	}
	/* a plain-"On" cheat: A switches it, no panel */
	static const char *const bonus[] = { "Off", "On" };
	open_at(1, LAPS);
	give_choices(LAPS, 2, bonus);
	cheats_ui_refresh(&g_u, &g_l, g_s, LAPS);
	CHECK(g_u.pick.count == 0 && ev(PEV_RIGHT) == CUA_NONE && g_u.screen == CUS_LIST);
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.screen == CUS_LIST);
}

/* A sets the focused choice and goes back to the list on the same row; B and
 * left go back with nothing changed; up/down do not wrap. */
static void the_panel_sets_or_goes_back(void)
{
	open_at(1, LAPS);
	const variant_ui *v = &g_u.pick;
	ev(PEV_OK);
	ev(PEV_DOWN);
	CHECK(v->row == 2);
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.cheat == LAPS && g_u.act.on == 1 && g_u.act.var == 1);
	CHECK(g_u.screen == CUS_LIST && g_u.row == LAPS);
	apply(CUF_OK);
	CHECK(variant_ring(v, 2) && !variant_ring(v, 0)); /* the panel's ring follows the caller's state */
	/* B and left: back, nothing changed, the panel on the saved choice again */
	ev(PEV_OK);
	ev(PEV_DOWN);
	CHECK(ev(PEV_BACK) == CUA_NONE && g_u.screen == CUS_LIST && g_u.row == LAPS && g_s[LAPS].var == 1 && v->row == 2);
	ev(PEV_OK);
	ev(PEV_UP);
	CHECK(ev(PEV_LEFT) == CUA_NONE && g_u.screen == CUS_LIST && g_u.row == LAPS && v->row == 2);
	/* no wrap */
	ev(PEV_OK);
	for (int i = 0; i < 6; i++)
		ev(PEV_UP);
	CHECK(v->row == 0 && v->top == 0 && g_u.screen == CUS_VARIANT);
	for (int i = 0; i < 6; i++)
		ev(PEV_DOWN);
	CHECK(v->row == 3 && g_u.screen == CUS_VARIANT);
	/* Y, right: nothing in the panel */
	CHECK(ev(PEV_DELETE) == CUA_NONE && ev(PEV_RIGHT) == CUA_NONE && g_u.screen == CUS_VARIANT && v->row == 3);
	/* Off for an On cheat */
	for (int i = 0; i < 6; i++)
		ev(PEV_UP);
	CHECK(ev(PEV_OK) == CUA_VARIANT && g_u.act.on == 0 && g_u.act.var == 1 && g_u.screen == CUS_LIST);
}

/* 140 choices: 4 in view, the focused one always among them. */
static void the_panels_choices_scroll(void)
{
	open_at(1, LAPS);
	g_c[LAPS].var0 = 0;
	g_c[LAPS].nvars = CHEATS_VARIANTS_MAX;
	for (int i = 0; i < CHEATS_VARIANTS_MAX; i++)
		snprintf(g_v[i].name, sizeof(g_v[i].name), "Level %d", i + 1);
	g_s[LAPS].var = 99;
	cheats_ui_refresh(&g_u, &g_l, g_s, LAPS);
	const variant_ui *v = &g_u.pick;
	/* on the list: the saved choice in view */
	CHECK(v->count == CHEATS_VARIANTS_MAX + 1 && v->top <= 100 && 100 < v->top + CHEATS_CHOICES_SHOWN);
	ev(PEV_OK);
	CHECK(v->row == 100);
	for (int i = 0; i < 160; i++) {
		ev(PEV_DOWN);
		CHECK(v->row >= v->top && v->row < v->top + CHEATS_CHOICES_SHOWN && v->top + CHEATS_CHOICES_SHOWN <= v->count);
	}
	CHECK(v->row == CHEATS_VARIANTS_MAX);
	int r[4];
	cheats_ui_choice_rect(CHEATS_CHOICES_SHOWN - 1, CHEATS_CHOICES_SHOWN, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == CHEATS_HIT_CHOICE + CHEATS_VARIANTS_MAX);
	for (int i = 0; i < 160; i++) {
		ev(PEV_UP);
		CHECK(v->row >= v->top && v->row < v->top + CHEATS_CHOICES_SHOWN);
	}
	CHECK(v->row == 0 && v->top == 0);
	/* a write that failed: the panel back on the saved one, its ring in view */
	g_s[LAPS].on = 1;
	g_s[LAPS].var = 99;
	cheats_ui_refresh(&g_u, &g_l, g_s, LAPS);
	ev(PEV_OK);
	for (int i = 0; i < 40; i++)
		ev(PEV_DOWN);
	CHECK(v->row == CHEATS_VARIANTS_MAX && ev(PEV_OK) == CUA_VARIANT);
	apply(CUF_CONFIG);
	CHECK(g_u.screen == CUS_LIST && v->row == 100 && variant_ring(v, 100) && v->top <= 100 && 100 < v->top + CHEATS_CHOICES_SHOWN);
	/* one that worked: on the new one */
	ev(PEV_OK);
	ev(PEV_DOWN);
	CHECK(ev(PEV_OK) == CUA_VARIANT);
	apply(CUF_OK);
	CHECK(v->row == 101 && variant_ring(v, 101) && v->top <= 101 && 101 < v->top + CHEATS_CHOICES_SHOWN);
}

/* The list read again while the selection is in the choices: back on the
 * list; a cheat that lost its choices, or a row past the list, has none. */
static void a_refresh_in_the_choices_goes_back_to_the_list(void)
{
	open_at(0, LAPS);
	ev(PEV_OK);
	CHECK(g_u.screen == CUS_VARIANT && g_u.pick.count == 4);
	/* the list shrinks below the row: the last row, LIVES, a plain cheat, selected */
	g_l.n = 1;
	cheats_ui_refresh(&g_u, &g_l, g_s, LAPS);
	CHECK(g_u.screen == CUS_LIST && g_u.row == LIVES && g_u.pick.count == 0);
	CHECK(tap(CHEATS_HIT_CHOICE + 1) == CUA_NONE && g_u.act_kind == CUA_NONE && g_u.screen == CUS_LIST);
	/* the cheat loses its choices (now a plain cheat) while they are focused */
	open_at(1, LAPS);
	ev(PEV_OK);
	CHECK(g_u.screen == CUS_VARIANT);
	g_c[LAPS].nvars = 0;
	cheats_ui_refresh(&g_u, &g_l, g_s, LAPS);
	CHECK(g_u.screen == CUS_LIST && g_u.row == LAPS && g_u.pick.count == 0);
	int r[4];
	cheats_ui_choice_rect(CHEATS_CHOICES_SHOWN - 1, CHEATS_CHOICES_SHOWN, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == -1);
	CHECK(tap(CHEATS_HIT_CHOICE + 1) == CUA_NONE && g_u.act_kind == CUA_NONE && !g_s[LAPS].on);
	CHECK(ev(PEV_OK) == CUA_TOGGLE); /* A toggles it now */
}

/* Touch: the list's rows, and the selected cheat's choices in the panel. A tap
 * on a choice sets it at once, the selection staying on the list's row. */
static void a_tap_on_a_choice_sets_it(void)
{
	int r[4];
	open_at(1, LAPS);
	/* 4 rows (Off and 3 laps), all shown, bottom-aligned */
	for (int k = 0; k < 4; k++) {
		cheats_ui_choice_rect(k, 4, r);
		CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == CHEATS_HIT_CHOICE + k);
	}
	cheats_ui_panel_rect(r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == -1); /* the panel's text is no target */
	/* from the list: set at once */
	CHECK(tap(CHEATS_HIT_CHOICE + 3) == CUA_VARIANT && g_u.act.cheat == LAPS && g_u.act.on == 1 && g_u.act.var == 2);
	CHECK(g_u.screen == CUS_LIST && g_u.row == LAPS);
	apply(CUF_OK);
	CHECK(variant_ring(&g_u.pick, 3));
	CHECK(tap(CHEATS_HIT_CHOICE + 3) == CUA_NONE); /* the one in use */
	CHECK(tap(CHEATS_HIT_CHOICE + 0) == CUA_VARIANT && g_u.act.on == 0 && g_u.act.var == 2);
	apply(CUF_OK);
	/* from the panel: set, back to the list */
	ev(PEV_OK);
	CHECK(g_u.screen == CUS_VARIANT);
	CHECK(tap(CHEATS_HIT_CHOICE + 1) == CUA_VARIANT && g_u.act.var == 0 && g_u.screen == CUS_LIST && g_u.row == LAPS);
	apply(CUF_OK);
	/* down on one choice, up on another: nothing */
	cheats_ui_event(&g_u, PEV_TOUCH_DOWN, CHEATS_HIT_CHOICE + 1);
	CHECK(cheats_ui_event(&g_u, PEV_TOUCH_UP, CHEATS_HIT_CHOICE + 2) == CUA_NONE && g_s[LAPS].var == 0);
	/* in the panel, a tap on a list row goes back to the list and selects it, nothing set */
	ev(PEV_OK);
	CHECK(tap(LIVES) == CUA_NONE && g_u.screen == CUS_LIST && g_u.row == LIVES && !g_s[LIVES].on);
	/* a plain cheat selected: no choices to hit */
	CHECK(g_u.pick.count == 0);
	cheats_ui_choice_rect(0, 1, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == -1);
	CHECK(tap(CHEATS_HIT_CHOICE + 0) == CUA_NONE && !g_s[LIVES].on);
	/* a choice past the cheat's: nothing */
	open_at(1, LAPS);
	CHECK(tap(CHEATS_HIT_CHOICE + 4) == CUA_NONE && !g_s[LAPS].on);
	/* 3 choices: bottom-aligned, the top slot empty */
	static const char *const speeds[] = { "Off", "Slow", "Fast" };
	give_choices(LAPS, 3, speeds);
	cheats_ui_refresh(&g_u, &g_l, g_s, LAPS);
	cheats_ui_choice_rect(0, 3, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == CHEATS_HIT_CHOICE);
	cheats_ui_choice_rect(0, 4, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == -1);
}

static int has_dpad(int type)
{
	pause_key k[8];
	int n = cheats_ui_legend(&g_u, type, k, 8);
	for (int i = 0; i < n; i++)
		if (k[i].glyph == GLYPH_DPAD)
			return 1;
	return 0;
}

/* Wii U Menu, Back, (Y Delete), A; in the panel Back to the list and OK; no D-pad entry in any state. */
static void the_legend_per_state_has_no_dpad(void)
{
	static const int types[] = { INPUT_GAMEPAD, INPUT_PRO, INPUT_WIIMOTE, INPUT_NUNCHUK, INPUT_CLASSIC };
	for (unsigned t = 0; t < sizeof types / sizeof types[0]; t++) {
		for (int row = 0; row < NCHEATS; row++) {
			open_at(1, row);
			CHECK(!has_dpad(types[t]) && has_key(types[t], GLYPH_HOME, "Wii U Menu"));
			ev(PEV_OK);
			CHECK(!has_dpad(types[t]));
			open_at(1, row);
			ev(PEV_DELETE); /* the confirm, on the player's cheats */
			CHECK(!has_dpad(types[t]));
		}
	}
	open_at(1, LAPS);
	ev(PEV_OK);
	pause_key k[8];
	int n = cheats_ui_legend(&g_u, INPUT_PRO, k, 8);
	CHECK(n == 3 && k[0].glyph == GLYPH_HOME && !strcmp(k[0].label, "Wii U Menu"));
	CHECK(k[1].glyph == GLYPH_B && !strcmp(k[1].label, "Back to the list") && k[2].glyph == GLYPH_A && !strcmp(k[2].label, "OK"));
	n = cheats_ui_legend(&g_u, INPUT_WIIMOTE, k, 8);
	CHECK(n == 3 && k[1].glyph == GLYPH_1 && k[2].glyph == GLYPH_2);
	open_at(1, MINE);
	n = cheats_ui_legend(&g_u, INPUT_PRO, k, 8);
	CHECK(n == 4 && k[0].glyph == GLYPH_HOME && k[1].glyph == GLYPH_B && !strcmp(k[1].label, "Back"));
	CHECK(k[2].glyph == GLYPH_Y && !strcmp(k[2].label, "Delete") && k[3].glyph == GLYPH_A && !strcmp(k[3].label, "Turn on"));
	ev(PEV_DELETE);
	n = cheats_ui_legend(&g_u, INPUT_PRO, k, 8);
	CHECK(n == 3 && k[0].glyph == GLYPH_HOME && !strcmp(k[1].label, "Cancel") && !strcmp(k[2].label, "OK"));
}

static int g_wrap;

static int panel(char *title, char *note, char *out)
{
	int kind = -1;
	g_wrap = -1;
	cheats_ui_panel(&g_u, title, CHEATS_NAME_MAX, note, CHEATS_NOTE_MAX, out, CHEATS_LINE_MAX, &kind, &g_wrap);
	return kind;
}

/* The panel: the selected row's full name, its note, and the line (the note not twice). */
static void the_panel_holds_the_name_note_and_line(void)
{
	char title[CHEATS_NAME_MAX], note[CHEATS_NOTE_MAX], out[CHEATS_LINE_MAX];
	CHECK(sizeof(g_c[0].note) == CHEATS_NOTE_MAX);
	open_at(1, LIVES);
	CHECK(panel(title, note, out) == CUL_NONE && !strcmp(title, "Infinite Lives") && !strcmp(note, "Lives stay at 9") && !out[0]);
	CHECK(g_wrap == 0);
	/* a long name stays whole, the tag apart */
	snprintf(g_c[JUMP].name, sizeof(g_c[JUMP].name), "%s", "A Very Long Cheat Name That Runs On And On Past The Row");
	select_row(JUMP);
	CHECK(panel(title, note, out) == CUL_NONE && !strcmp(title, g_c[JUMP].name) && !note[0]);
	/* a red line, with the note */
	select_row(LIVES);
	ev(PEV_OK);
	apply(CUF_CONFIG);
	CHECK(panel(title, note, out) == CUL_RED && !strcmp(note, "Lives stay at 9"));
	CHECK(!strcmp(out, "Couldn't save to the SD card (full, locked or removed?). OUR-0203") && g_wrap == 0);
	/* the path on the last row, with or without a note, and where it starts (R35: the panel breaks there) */
	open_at(0, TYPO);
	g_c[TYPO].bad_line = 0;
	snprintf(g_c[TYPO].note, sizeof(g_c[TYPO].note), "A note");
	CHECK(panel(title, note, out) == CUL_PATH && !strcmp(title, "Typo Code") && !strcmp(note, "A note"));
	CHECK(!strcmp(out, "Your codes: sd:/wiiu/our64/cheats/Mario Kart 64 (USA).z64.txt") && g_wrap == (int)strlen("Your codes: "));
	/* an empty list from Our ROMs: no name, the path */
	g_l.n = 0;
	cheats_ui_refresh(&g_u, &g_l, g_s, 0);
	CHECK(panel(title, note, out) == CUL_EMPTY && !title[0] && !note[0]);
	CHECK(!strcmp(out, "No cheats for this game. Your codes: sd:/wiiu/our64/cheats/Mario Kart 64 (USA).z64.txt"));
	CHECK(g_wrap == (int)strlen("No cheats for this game. Your codes: ") && !strncmp(out + g_wrap, "sd:/", 4));
	/* the panel's text holds while focus is in its choices; NULL outs are fine */
	open_at(1, LAPS);
	ev(PEV_OK);
	CHECK(panel(title, note, out) == CUL_NONE && !strcmp(title, "Laps Of Race"));
	cheats_ui_panel(&g_u, NULL, 0, NULL, 0, NULL, 0, NULL, NULL);
	/* small outs are cut, NUL-ended */
	char small[8];
	cheats_ui_panel(&g_u, small, sizeof small, NULL, 0, NULL, 0, NULL, NULL);
	CHECK(!strcmp(small, "Laps Of"));
}

int main(void)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	RUN(rows_are_the_cheats);
	RUN(the_value_is_on_off_or_the_variant);
	RUN(tags_come_apart_from_the_name);
	RUN(a_toggles_a_plain_cheat);
	RUN(a_failed_save_keeps_the_cheat_and_shows_the_red_line);
	RUN(a_on_a_cheat_with_variants_opens_the_picker);
	RUN(a_on_a_bad_line_does_nothing);
	RUN(y_asks_before_deleting_a_players_cheat);
	RUN(after_delete_the_row_after_is_selected);
	RUN(up_and_down_wrap);
	RUN(the_list_scrolls_with_the_selection);
	RUN(it_opens_on_the_row_last_used);
	RUN(the_line_takes_the_first_that_applies);
	RUN(a_button_code_asks_for_a_gameshark_button);
	RUN(a_game_start_code_takes_effect_after_reset);
	RUN(turned_off_mid_game_says_what_stays);
	RUN(the_widescreen_cheat_off_mid_game);
	RUN(the_widescreen_cheat_off_needs_reset_without_restore_codes);
	RUN(the_last_row_says_where_your_codes_go);
	RUN(an_empty_list_says_where_your_codes_go);
	RUN(the_warning_line);
	RUN(the_legend_names_what_a_does);
	RUN(the_picker_lists_off_then_the_variants);
	RUN(off_for_an_off_cheat_changes_nothing);
	RUN(the_picker_holds_140_variants);
	RUN(a_choice_named_off_is_left_out);
	RUN(a_plain_on_cheat_switches_with_a);
	RUN(the_picker_never_shows_off_twice);
	RUN(a_tap_selects_and_a_second_tap_acts);
	RUN(never_two_lines);
	RUN(a_touch_does_not_cross_screens);
	RUN(a_refresh_keeps_the_list_where_it_was);
	RUN(the_status_follows_the_caller);
	RUN(rows_and_panel_rects);
	RUN(seven_rows_shown_and_scroll);
	RUN(a_and_right_enter_the_panel_on_the_saved_choice);
	RUN(the_panel_sets_or_goes_back);
	RUN(the_panels_choices_scroll);
	RUN(a_refresh_in_the_choices_goes_back_to_the_list);
	RUN(a_tap_on_a_choice_sets_it);
	RUN(the_legend_per_state_has_no_dpad);
	RUN(the_panel_holds_the_name_note_and_line);
	printf("%d of %d failed\n", g_failed, g_run);
	return g_failed != 0;
}
