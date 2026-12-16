/* PC tests for cheats_ui.c: the Cheats page and its variant picker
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
static cheat g_c[NCHEATS];
static cheat_variant g_v[CHEATS_VARIANTS_MAX + 10];
static cheat_list g_l;
static cheat_state g_s[NCHEATS];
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
	g_l.cap = NCHEATS;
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

static void rows_are_the_cheats_then_find_in_a_game(void)
{
	char name[CHEATS_NAME_MAX], tag[CHEATS_TAG_MAX], value[CHEATS_VALUE_MAX];
	open_at(1, -1);
	CHECK(cheats_ui_rows(&g_u) == NCHEATS + 1 && cheats_ui_find_row(&g_u) == NCHEATS);
	for (int i = 0; i < NCHEATS; i++) {
		cheats_ui_row(&g_u, i, name, sizeof name, tag, sizeof tag, value, sizeof value);
		CHECK(!strcmp(name, g_c[i].name));
	}
	cheats_ui_row(&g_u, NCHEATS, name, sizeof name, tag, sizeof tag, value, sizeof value);
	CHECK(!strcmp(name, "Find a new code...") && !tag[0] && !value[0]);
	open_at(0, -1); /* from Our ROMs: nothing to search */
	CHECK(cheats_ui_rows(&g_u) == NCHEATS && cheats_ui_find_row(&g_u) == -1);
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
	/* Find a new code... counts the matches while a search is open */
	cheats_ui_status(&g_u, 1, 1, 2314);
	cheats_ui_row(&g_u, NCHEATS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "2,314 matches"));
	cheats_ui_matches(value, sizeof value, 1);
	CHECK(!strcmp(value, "1 match"));
	cheats_ui_matches(value, sizeof value, 0);
	CHECK(!strcmp(value, "No matches"));
	cheats_ui_matches(value, sizeof value, 8388608);
	CHECK(!strcmp(value, "8,388,608 matches"));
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
	CHECK(line(out, NULL) == CUL_NOTE);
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
	CHECK(g_u.row == MINE && cheats_ui_rows(&g_u) == NCHEATS + 1);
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
	CHECK(!strcmp(variant_title(&g_u.pick), "Laps Of Race"));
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
	/* Y on a bundled cheat, the bad-line one aside, and Find: nothing */
	for (int row = 0; row <= NCHEATS; row++) {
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
	CHECK(g_u.row == MINE && !strcmp(name, "Typo Code") && cheats_ui_rows(&g_u) == NCHEATS);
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
	open_at(1, -1);
	CHECK(g_u.row == 0);
	ev(PEV_UP);
	CHECK(g_u.row == NCHEATS); /* Find a new code... */
	ev(PEV_DOWN);
	CHECK(g_u.row == 0);
	open_at(0, -1);
	ev(PEV_UP);
	CHECK(g_u.row == NCHEATS - 1);
	ev(PEV_DOWN);
	CHECK(g_u.row == 0);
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
	open_at(1, -1);
	for (int i = 0; i < 2 * (NCHEATS + 1); i++) {
		CHECK(g_u.row >= g_u.top && g_u.row < g_u.top + CHEATS_SHOWN);
		ev(PEV_DOWN);
	}
	for (int i = 0; i < 2 * (NCHEATS + 1); i++) {
		ev(PEV_UP);
		CHECK(g_u.row >= g_u.top && g_u.row < g_u.top + CHEATS_SHOWN);
	}
	/* opened on a row far down, it is in view */
	open_at(1, NCHEATS);
	CHECK(g_u.row >= g_u.top && g_u.row < g_u.top + CHEATS_SHOWN && g_u.top + CHEATS_SHOWN <= cheats_ui_rows(&g_u));
}

/* R28, cheats D8: the row last used, else the first; Find while a search is open. */
static void it_opens_on_the_row_last_used(void)
{
	open_at(1, -1);
	CHECK(g_u.row == 0);
	open_at(1, STARS);
	CHECK(g_u.row == STARS);
	open_at(1, 99); /* a list that got shorter */
	CHECK(g_u.row == 0);
	list();
	g_f.row = STARS;
	g_f.search_open = 1;
	g_f.matches = 12;
	cheats_ui_open(&g_u, &g_f);
	CHECK(g_u.row == NCHEATS);
	open_at(0, NCHEATS); /* Find's row from a game is past the list from Our ROMs */
	CHECK(g_u.row == 0);
	open_at(0, -1);
	g_f.search_open = 1; /* no search outside a game */
	cheats_ui_open(&g_u, &g_f);
	CHECK(g_u.row == 0);
}

/* R31: the first that applies; one line, never two. */
static void the_line_takes_the_first_that_applies(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, LIVES);
	CHECK(line(out, NULL) == CUL_NOTE && !strcmp(out, "Lives stay at 9"));
	/* What it changed stays beats the note */
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_STAYS && !strcmp(out, "What it changed stays until the game changes it back, or Reset game"));
	/* red beats it */
	ev(PEV_OK);
	apply(CUF_CONFIG);
	CHECK(line(out, NULL) == CUL_RED);
	/* a button code without a GameShark button beats the note, and the path on the last row */
	open_at(0, -1);
	g_c[TYPO].bad_line = 0;
	g_c[TYPO].button = 1;
	snprintf(g_c[TYPO].note, sizeof(g_c[TYPO].note), "A note");
	cheats_ui_status(&g_u, 0, g_u.search_open, g_u.matches);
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
	/* the note beats the path on the last row */
	open_at(0, TYPO);
	g_c[TYPO].bad_line = 0;
	snprintf(g_c[TYPO].note, sizeof(g_c[TYPO].note), "A note");
	CHECK(line(out, NULL) == CUL_NOTE);
	g_c[TYPO].note[0] = 0;
	CHECK(line(out, NULL) == CUL_PATH);
	/* nothing on a row without a note that is not the last */
	open_at(1, LAPS);
	CHECK(line(out, NULL) == CUL_NONE && !out[0]);
}

/* R32: a button code with no GameShark button set, On or Off. */
static void a_button_code_asks_for_a_gameshark_button(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, JUMP);
	CHECK(line(out, NULL) == CUL_NONE); /* gs_set */
	cheats_ui_status(&g_u, 0, g_u.search_open, g_u.matches);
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
	CHECK(line(out, NULL) == CUL_NOTE);
	ev(PEV_OK);
	apply(CUF_OK);
	ev(PEV_DOWN); /* goes when the selection moves */
	ev(PEV_UP);
	CHECK(line(out, NULL) == CUL_NOTE);
	/* from Our ROMs nothing runs: no line */
	open_at(0, LIVES);
	g_s[LIVES].on = 1;
	ev(PEV_OK);
	apply(CUF_OK);
	CHECK(line(out, NULL) == CUL_NOTE);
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

static void added_to_your_codes(void)
{
	char out[CHEATS_LINE_MAX];
	open_at(1, LIVES);
	cheats_ui_added(&g_u, &g_l, g_s, MINE);
	CHECK(g_u.row == MINE && line(out, NULL) == CUL_ADDED && !strcmp(out, "Added to your codes"));
	ev(PEV_DOWN);
	ev(PEV_UP);
	CHECK(line(out, NULL) != CUL_ADDED);
	/* Set a GameShark button comes first: a button code made with no button set */
	g_c[MINE].button = 1;
	cheats_ui_status(&g_u, 0, g_u.search_open, g_u.matches);
	cheats_ui_added(&g_u, &g_l, g_s, MINE);
	CHECK(line(out, NULL) == CUL_SET_GS);
}

/* R34, R35, cheats D3 D4: the path on the last row, a place to wrap before it. */
static void the_last_row_says_where_your_codes_go(void)
{
	char out[CHEATS_LINE_MAX];
	int wrap = -1;
	open_at(1, NCHEATS);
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
	int wrap = -1;
	open_at(1, -1);
	g_l.n = 0;
	cheats_ui_refresh(&g_u, &g_l, g_s, 0);
	CHECK(cheats_ui_rows(&g_u) == 1 && g_u.row == 0); /* Find a new code... */
	CHECK(line(out, &wrap) == CUL_EMPTY);
	CHECK(!strcmp(out, "No cheats for this game. Your codes: sd:/wiiu/our64/cheats/Mario Kart 64 (USA).z64.txt"));
	CHECK(!strncmp(out + wrap, "sd:/", 4));
	CHECK(ev(PEV_OK) == CUA_FIND);
	open_at(0, -1);
	g_l.n = 0;
	cheats_ui_refresh(&g_u, &g_l, g_s, 0);
	CHECK(cheats_ui_rows(&g_u) == 0 && line(out, &wrap) == CUL_EMPTY);
}

/* R22, R8: one warning line under the headline. */
static void the_warning_line(void)
{
	CHECK(!strcmp(cheats_ui_warning(), "Cheats can crash the game or spoil its saves."));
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
	CHECK(has_key(INPUT_PRO, GLYPH_B, "Back") && has_key(INPUT_PRO, GLYPH_DPAD, NULL));
	CHECK(!has_key(INPUT_PRO, GLYPH_Y, NULL));
	select_row(LAPS);
	CHECK(!strcmp(ok_label(), "Choose"));
	select_row(NCHEATS);
	CHECK(!strcmp(ok_label(), "Choose") && !has_key(INPUT_PRO, GLYPH_Y, NULL));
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
	/* the confirm: Cancel, Choose, OK */
	open_at(1, MINE);
	ev(PEV_DELETE);
	CHECK(has_key(INPUT_PRO, GLYPH_B, "Cancel") && !strcmp(ok_label(), "OK"));
	CHECK(has_key(INPUT_PRO, GLYPH_HOME, "Wii U Menu")); /* HOME acts there, as in pause's confirm */
	/* the picker: Choose */
	open_at(1, LAPS);
	ev(PEV_OK);
	CHECK(!strcmp(ok_label(), "Choose") && has_key(INPUT_PRO, GLYPH_B, "Back") && !has_key(INPUT_PRO, GLYPH_Y, NULL));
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
	CHECK(!strcmp(variant_name(&bad, 1), "") && !strcmp(variant_title(&bad), ""));
	bad.cheat = -1;
	CHECK(!strcmp(variant_name(&bad, 1), ""));
}

/* R4: rows at least 62 px tall; a tap selects, a tap on the selected row is A. */
static void a_tap_selects_and_a_second_tap_acts(void)
{
	int r[4];
	for (int i = 0; i < CHEATS_SHOWN; i++) {
		cheats_ui_row_rect(i, r);
		CHECK(r[3] >= 62 && r[2] >= 62 && r[1] + r[3] <= 412); /* above the legend's bar */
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
	select_row(NCHEATS);
	cheats_ui_row_rect(0, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == g_u.top);
	/* the picker's rows */
	open_at(1, LAPS);
	ev(PEV_OK);
	cheats_ui_row_rect(3, r);
	CHECK(cheats_ui_hit(&g_u, r[0] + 4, r[1] + 4) == 3);
	CHECK(tap(3) == CUA_NONE && g_u.pick.row == 3);
	CHECK(tap(3) == CUA_VARIANT && g_u.act.var == 2);
	/* Find a new code... */
	open_at(1, -1);
	select_row(NCHEATS);
	CHECK(ev(PEV_OK) == CUA_FIND);
	CHECK(ev(PEV_BACK) == CUA_BACK && ev(PEV_HOME) == CUA_HOME);
}

/* R31: whatever the state, one line, no line break in it. */
static void never_two_lines(void)
{
	char out[CHEATS_LINE_MAX];
	for (int paused = 0; paused < 2; paused++)
		for (int gs = 0; gs < 2; gs++)
			for (int fail = 0; fail < 4; fail++)
				for (int row = 0; row < NCHEATS + paused; row++) {
					open_at(paused, row);
					cheats_ui_status(&g_u, gs, g_u.search_open, g_u.matches);
					g_u.resumes = 1;
					for (int i = 0; i < NCHEATS; i++)
						snprintf(g_c[i].note, sizeof(g_c[i].note), "Note %d", i);
					g_s[row < NCHEATS ? row : 0].on = 1;
					const int a = ev(PEV_OK);
					if (g_u.screen == CUS_VARIANT)
						ev(PEV_OK);
					if (a == CUA_TOGGLE || g_u.act_kind)
						apply(fail);
					const int k = line(out, NULL);
					CHECK(!strchr(out, '\n') && (k == CUL_NONE) == !out[0]);
					CHECK((k == CUL_RED) == (fail != CUF_OK && a != CUA_NONE && a != CUA_FIND));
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
	/* down in the picker, B, up on the list: nothing */
	ev(PEV_OK);
	cheats_ui_event(&g_u, PEV_TOUCH_DOWN, 1);
	ev(PEV_BACK);
	CHECK(cheats_ui_event(&g_u, PEV_TOUCH_UP, 1) == CUA_NONE && g_u.row == LAPS && g_u.screen == CUS_LIST);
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
	open_at(1, -1);
	select_row(MINE);
	CHECK(g_u.top == 1);
	cheats_ui_refresh(&g_u, &g_l, g_s, MINE);
	CHECK(g_u.row == MINE && g_u.top == 1);
	g_l.n = 2; /* shorter: top clamped */
	cheats_ui_refresh(&g_u, &g_l, g_s, 1);
	CHECK(g_u.row == 1 && g_u.top == 0);
}

/* cheats_ui_status: what the caller learns while the page is up. */
static void the_status_follows_the_caller(void)
{
	char out[CHEATS_LINE_MAX], value[CHEATS_VALUE_MAX];
	open_at(1, JUMP);
	cheats_ui_status(&g_u, 0, 0, 0);
	CHECK(line(out, NULL) == CUL_SET_GS);
	cheats_ui_status(&g_u, 1, 1, 12);
	CHECK(line(out, NULL) == CUL_NONE);
	cheats_ui_row(&g_u, NCHEATS, NULL, 0, NULL, 0, value, sizeof value);
	CHECK(!strcmp(value, "12 matches"));
	open_at(0, JUMP); /* no search outside a game */
	cheats_ui_status(&g_u, 1, 1, 12);
	CHECK(!g_u.search_open);
}

int main(void)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	RUN(rows_are_the_cheats_then_find_in_a_game);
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
	RUN(added_to_your_codes);
	RUN(the_last_row_says_where_your_codes_go);
	RUN(an_empty_list_says_where_your_codes_go);
	RUN(the_warning_line);
	RUN(the_legend_names_what_a_does);
	RUN(the_picker_lists_off_then_the_variants);
	RUN(off_for_an_off_cheat_changes_nothing);
	RUN(the_picker_holds_140_variants);
	RUN(a_tap_selects_and_a_second_tap_acts);
	RUN(never_two_lines);
	RUN(a_touch_does_not_cross_screens);
	RUN(a_refresh_keeps_the_list_where_it_was);
	RUN(the_status_follows_the_caller);
	printf("%d of %d failed\n", g_failed, g_run);
	return g_failed != 0;
}
