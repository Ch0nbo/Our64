/* PC tests for player/source/setup.c: Our Settings, Our Controllers, Change
 * order and Edit buttons (ux/flows/setup; rulings in docs/ux/requirements/2026-10-16-setup.md). */
#include "setup.h"
#include "gameopt.h"

#include <stdio.h>
#include <string.h>

static int g_failed, g_run;

#define CHECK(cond) do { if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); g_failed++; return; } } while (0)
#define BIT(s) (1u << (s))

static int tap_settings(settings_ui *s, int target)
{
	settings_event(s, PEV_TOUCH_DOWN, target);
	return settings_event(s, PEV_TOUCH_UP, target);
}

/* ---- Our Settings ---- */

static void settings_rows_are_five_pages(void)
{
	settings_ui s;
	settings_open(&s);
	CHECK(!strcmp(settings_row_name(SET_CONTROLLERS), "Controllers") && !strcmp(settings_row_name(SET_PICTURE), "Picture"));
	CHECK(!strcmp(settings_row_name(SET_GAMES), "Games") && !strcmp(settings_row_name(SET_THEME), "Theme"));
	CHECK(settings_event(&s, PEV_OK, -1) == SACT_CONTROLLERS);
	settings_event(&s, PEV_DOWN, -1);
	CHECK(settings_event(&s, PEV_OK, -1) == SACT_PICTURE);
	settings_event(&s, PEV_DOWN, -1);
	CHECK(settings_event(&s, PEV_OK, -1) == SACT_GAMES);
	settings_event(&s, PEV_DOWN, -1);
	CHECK(settings_event(&s, PEV_OK, -1) == SACT_THEME);
	settings_event(&s, PEV_DOWN, -1);
	CHECK(settings_event(&s, PEV_OK, -1) == SACT_UPDATE && !strcmp(settings_row_name(SET_UPDATE), "Update"));
	settings_event(&s, PEV_DOWN, -1);
	CHECK(s.row == SET_UPDATE); /* stops at the end */
	CHECK(settings_event(&s, PEV_LEFT, -1) == SACT_NONE && settings_event(&s, PEV_BACK, -1) == SACT_BACK);
	int r[4];
	settings_main_rect(SET_GAMES, r);
	settings_event(&s, PEV_TOUCH_DOWN, settings_hit(r[0] + 5, r[1] + 5));
	CHECK(settings_event(&s, PEV_TOUCH_UP, settings_hit(r[0] + 5, r[1] + 5)) == SACT_NONE && s.row == SET_GAMES);
	settings_event(&s, PEV_TOUCH_DOWN, settings_hit(r[0] + 5, r[1] + 5));
	CHECK(settings_event(&s, PEV_TOUCH_UP, settings_hit(r[0] + 5, r[1] + 5)) == SACT_GAMES);
}

/* The Update row says at its right when a start-up check found a version. */
static void settings_update_row_says_a_version_was_found(void)
{
	settings_ui s;
	char v[40];
	settings_open(&s);
	settings_value(&s, SET_UPDATE, v, sizeof(v));
	CHECK(v[0] == 0);
	snprintf(s.update, sizeof(s.update), "1.3.0");
	settings_value(&s, SET_UPDATE, v, sizeof(v));
	CHECK(!strcmp(v, "1.3.0 available"));
	settings_value(&s, SET_GAMES, v, sizeof(v));
	CHECK(v[0] == 0);
	int r[4], last[4];
	settings_main_rect(SET_UPDATE, last);
	CHECK(last[1] + last[3] <= 380); /* five rows end above the line under them (384) */
	settings_main_rect(SET_THEME, r);
	CHECK(r[1] + r[3] < last[1] && settings_hit(last[0] + 5, last[1] + 5) == SET_UPDATE);
}

/* Settings > Update (2026-11-15): the action row checks, then offers the version found. */
static void update_page_checks_then_offers_the_version(void)
{
	update_ui u;
	char t[64];
	upd_open(&u, 1, 0);
	upd_row_name(&u, UPD_ACTION, t, sizeof(t));
	CHECK(!strcmp(t, "Check for updates") && upd_event(&u, PEV_OK, -1) == UACT_CHECK);
	u.state = UPS_CHECKING;
	upd_value(&u, UPD_ACTION, t, sizeof(t));
	CHECK(!strcmp(t, "Checking...") && upd_event(&u, PEV_OK, -1) == UACT_NONE); /* one check at a time */
	upd_found(&u, "", 0, 0, 0, 1);
	upd_value(&u, UPD_ACTION, t, sizeof(t));
	CHECK(!strcmp(t, "Up to date") && upd_event(&u, PEV_OK, -1) == UACT_CHECK); /* A looks again */
	upd_found(&u, "1.3.0", 5035712, 1, 12000000, 1);
	upd_row_name(&u, UPD_ACTION, t, sizeof(t));
	CHECK(!strcmp(t, "Update to 1.3.0") && upd_event(&u, PEV_OK, -1) == UACT_UPDATE);
	upd_value(&u, UPD_ACTION, t, sizeof(t));
	CHECK(!strcmp(t, "4.8 MB")); /* shaders off: the app alone */
	upd_event(&u, PEV_DOWN, -1);
	upd_row_name(&u, UPD_NOTES, t, sizeof(t));
	CHECK(!strcmp(t, "Release notes") && upd_event(&u, PEV_OK, -1) == UACT_NOTES);
	upd_event(&u, PEV_DOWN, -1);
	upd_event(&u, PEV_DOWN, -1);
	upd_value(&u, UPD_AUTO, t, sizeof(t));
	CHECK(!strcmp(t, "On") && upd_event(&u, PEV_OK, -1) == UACT_AUTO);
	upd_event(&u, PEV_DOWN, -1);
	CHECK(u.row == UPD_AUTO && upd_event(&u, PEV_BACK, -1) == UACT_BACK && upd_event(&u, PEV_HOME, -1) == UACT_HOME);
	/* touch: a tap selects, a second acts */
	int r[4];
	settings_row_rect(UPD_ACTION, r);
	upd_event(&u, PEV_TOUCH_DOWN, upd_hit(r[0] + 5, r[1] + 5));
	CHECK(upd_event(&u, PEV_TOUCH_UP, upd_hit(r[0] + 5, r[1] + 5)) == UACT_NONE && u.row == UPD_ACTION);
	upd_event(&u, PEV_TOUCH_DOWN, upd_hit(r[0] + 5, r[1] + 5));
	CHECK(upd_event(&u, PEV_TOUCH_UP, upd_hit(r[0] + 5, r[1] + 5)) == UACT_UPDATE);
}

/* Include shaders (Zach, 2026-11-15): off each time, on only after a warning
 * with about how long they take, greyed when the release has none the card lacks. */
static void update_page_shaders_ask_first_and_grey_without_new_ones(void)
{
	update_ui u;
	char t[64];
	upd_open(&u, 1, 0);
	u.row = UPD_SHADERS;
	CHECK(upd_row_off(&u, UPD_SHADERS) && upd_event(&u, PEV_OK, -1) == UACT_NONE); /* before a check: nothing known to take */
	upd_found(&u, "1.3.0", 5035712, 0, 12000000, 1);
	CHECK(upd_row_off(&u, UPD_SHADERS) && upd_event(&u, PEV_OK, -1) == UACT_NONE && !u.shaders);
	CHECK(!strcmp(upd_row_about(&u), "No new shaders in this version"));
	upd_shaders_on(&u);
	CHECK(!u.shaders); /* nothing to include */
	upd_found(&u, "1.3.0", 5035712, 1, 12000000, 1);
	upd_value(&u, UPD_SHADERS, t, sizeof(t));
	CHECK(!upd_row_off(&u, UPD_SHADERS) && !strcmp(t, "Off"));
	CHECK(upd_event(&u, PEV_OK, -1) == UACT_SHADERS && !u.shaders); /* the caller asks; still off */
	upd_shaders_warning(&u, t, sizeof(t));
	CHECK(!strcmp(t, "About 4 to 11 minutes more.")); /* 12 MB: 600 files */
	upd_shaders_on(&u);
	upd_value(&u, UPD_SHADERS, t, sizeof(t));
	CHECK(u.shaders && !strcmp(t, "On"));
	upd_value(&u, UPD_ACTION, t, sizeof(t));
	CHECK(!strcmp(t, "16 MB")); /* the app and the shaders */
	CHECK(upd_event(&u, PEV_OK, -1) == UACT_NONE && !u.shaders); /* off again at once, no question */
	upd_shaders_on(&u);
	upd_found(&u, "1.3.0", 5035712, 0, 0, 1); /* a later check: none new any more */
	CHECK(!u.shaders);
	u.shaders_bytes = 100000;
	upd_shaders_warning(&u, t, sizeof(t));
	CHECK(!strcmp(t, "About 1 minute more."));
}

/* From a paused game the action is greyed: an update restarts Our64. */
static void update_page_is_off_while_a_game_is_loaded(void)
{
	update_ui u;
	pause_key keys[6];
	upd_open(&u, 1, 1);
	upd_found(&u, "1.3.0", 5035712, 0, 0, 1);
	CHECK(upd_row_off(&u, UPD_ACTION) && upd_event(&u, PEV_OK, -1) == UACT_NONE);
	CHECK(!strcmp(upd_row_about(&u), "Exit the game to update"));
	int n = upd_legend(&u, INPUT_GAMEPAD, keys, 6);
	CHECK(n == 4 && keys[3].dim);
	upd_event(&u, PEV_DOWN, -1);
	CHECK(!upd_row_off(&u, UPD_NOTES) && upd_event(&u, PEV_OK, -1) == UACT_NOTES); /* reading is fine */
}

/* The app is the newest but the release's shaders are not on the card: with
 * Include shaders on, the action takes them alone. */
static void update_page_shaders_alone(void)
{
	update_ui u;
	char t[64];
	upd_open(&u, 1, 0);
	upd_found(&u, "", 0, 1, 12000000, 1);
	CHECK(upd_event(&u, PEV_OK, -1) == UACT_CHECK); /* off: nothing to take */
	upd_shaders_on(&u);
	upd_row_name(&u, UPD_ACTION, t, sizeof(t));
	CHECK(!strcmp(t, "Update shaders") && upd_event(&u, PEV_OK, -1) == UACT_GET_SHADERS);
	upd_value(&u, UPD_ACTION, t, sizeof(t));
	CHECK(!strcmp(t, "11 MB"));
	upd_found(&u, "", 0, 0, 0, 1);
	CHECK(upd_event(&u, PEV_OK, -1) == UACT_CHECK);
}

/* An update's own screen: B stops it, until the new app is being put in place. */
static void update_screen_stops_until_the_app_is_put_in_place(void)
{
	update_ui u;
	char t[64];
	pause_key keys[6];
	upd_open(&u, 1, 0);
	upd_found(&u, "1.3.0", 5035712, 1, 12000000, 1);
	u.running = 1;
	upd_headline(&u, t, sizeof(t));
	CHECK(!strcmp(t, "Updating to 1.3.0"));
	upd_progress(&u, USTEP_APP, 0, 0);
	upd_step(&u, t, sizeof(t));
	CHECK(!strcmp(t, "Connecting...") && upd_bar(&u) == 0.0f);
	upd_progress(&u, USTEP_APP, 3250586, 5035712);
	upd_step(&u, t, sizeof(t));
	CHECK(!strcmp(t, "3.1 of 4.8 MB") && upd_bar(&u) > 0.6f && upd_bar(&u) < 0.7f);
	upd_progress(&u, USTEP_SHADERS, 6000000, 12000000);
	upd_step(&u, t, sizeof(t));
	CHECK(!strcmp(t, "Shaders: 6 of 11 MB"));
	upd_progress(&u, USTEP_UNPACK, 12, 220);
	upd_step(&u, t, sizeof(t));
	CHECK(!strcmp(t, "Shaders: 12 of 220"));
	CHECK(upd_event(&u, PEV_OK, -1) == UACT_NONE && upd_event(&u, PEV_HOME, -1) == UACT_NONE);
	CHECK(upd_event(&u, PEV_BACK, -1) == UACT_STOP);
	int n = upd_legend(&u, INPUT_GAMEPAD, keys, 6);
	CHECK(n == 1 && !strcmp(keys[0].label, "Stop"));
	upd_progress(&u, USTEP_INSTALL, 0, 0);
	upd_step(&u, t, sizeof(t));
	CHECK(!strcmp(t, "Restarting Our64") && upd_bar(&u) == 1.0f);
	CHECK(upd_event(&u, PEV_BACK, -1) == UACT_NONE && upd_legend(&u, INPUT_GAMEPAD, keys, 6) == 0);
	/* shaders alone: no version in the headline */
	upd_found(&u, "", 0, 1, 12000000, 1);
	upd_headline(&u, t, sizeof(t));
	CHECK(!strcmp(t, "Updating shaders"));
	upd_offer_title("1.3.0", t, sizeof(t));
	CHECK(!strcmp(t, "Our64 1.3.0 is available"));
}

/* Release notes: greyed until a check has them; the page scrolls and stops at both ends. */
static void release_notes_scroll_between_their_ends(void)
{
	update_ui u;
	upd_open(&u, 1, 0);
	u.row = UPD_NOTES;
	CHECK(upd_row_off(&u, UPD_NOTES) && upd_event(&u, PEV_OK, -1) == UACT_NONE);
	CHECK(!strcmp(upd_row_about(&u), "Check for updates first"));
	char text[400] = "";
	for (int i = 0; i < 25; i++)
		sprintf(text + strlen(text), "line %d\n", i);
	notes_ui n;
	notes_open(&n, "1.3.0", text);
	const char *s;
	int len;
	CHECK(n.lines == 25 && n.top == 0 && !notes_more(&n, 0) && notes_more(&n, 1));
	CHECK(notes_line(&n, 0, &s, &len) && len == 6 && !strncmp(s, "line 0", 6));
	CHECK(notes_line(&n, NOTES_SHOWN - 1, &s, &len) && !strncmp(s, "line 9", 6) && !notes_line(&n, NOTES_SHOWN, &s, &len));
	notes_event(&n, PEV_UP, -1);
	CHECK(n.top == 0);
	notes_event(&n, PEV_DOWN, -1);
	CHECK(n.top == 3 && notes_more(&n, 0) && notes_line(&n, 0, &s, &len) && !strncmp(s, "line 3", 6));
	notes_event(&n, PEV_RIGHT, -1);
	notes_event(&n, PEV_RIGHT, -1);
	CHECK(n.top == 25 - NOTES_SHOWN && !notes_more(&n, 1)); /* the last line is the last row */
	CHECK(notes_line(&n, NOTES_SHOWN - 1, &s, &len) && !strncmp(s, "line 24", 7));
	notes_event(&n, PEV_LEFT, -1);
	CHECK(n.top == 25 - NOTES_SHOWN - (NOTES_SHOWN - 1));
	CHECK(notes_event(&n, PEV_BACK, -1) == NACT_BACK && notes_event(&n, PEV_HOME, -1) == NACT_HOME);
	/* a table's rows start with a tab: each knows where its table starts and how long it is */
	notes_open(&n, "1.3.0", "words\n\tGame\tBefore\n\tMario\t2\n\tFox\t4\nmore\n\tOther\ttable\n");
	const char *first;
	int rows;
	CHECK(!notes_table(&n, 0, &first, &rows) && !notes_table(&n, 4, &first, &rows));
	CHECK(notes_table(&n, 1, &first, &rows) && rows == 3 && !strncmp(first, "\tGame", 5));
	const char *again;
	CHECK(notes_table(&n, 3, &again, &rows) && rows == 3 && again == first); /* the same table from its last row */
	CHECK(notes_table(&n, 5, &again, &rows) && rows == 1 && !strncmp(again, "\tOther", 6));
	notes_open(&n, "1.3.0", "\tA\tB\n\tC\tD\n"); /* a table at the very start */
	CHECK(notes_table(&n, 1, &first, &rows) && rows == 2 && first == n.text);
	notes_open(&n, "1.3.0", "short\n\nnotes"); /* fewer lines than the page: nothing scrolls */
	notes_event(&n, PEV_DOWN, -1);
	CHECK(n.lines == 3 && n.top == 0 && notes_line(&n, 1, &s, &len) && len == 0 && notes_line(&n, 2, &s, &len) && len == 5);
	CHECK(!notes_line(&n, 3, &s, &len));
	/* versions: L and R (minus and plus on a Wii Remote) to the next heading,
	 * the "You have" line kept over the one it marks */
	char v[1200] = "";
	strcat(v, "\001Our64 1.3.2\n");
	for (int i = 0; i < 14; i++)
		strcat(v, "new words\n");
	strcat(v, "\n\002You have 1.3.1\n\001Our64 1.3.1\n");
	for (int i = 0; i < 14; i++)
		strcat(v, "fixes\n");
	strcat(v, "\007\n\001Our64 1.3.0\n"); /* a rule over an older version's heading */
	for (int i = 0; i < 14; i++)
		strcat(v, "first\n");
	notes_open(&n, "1.3.2", v); /* headings at lines 0, 17, 33; "You have" at 16, the rule at 32; 48 lines */
	CHECK(n.versions == 3 && n.lines == 48 && notes_mark(&n, 0) == NOTES_VERSION && notes_mark(&n, 1) == NOTES_TEXT);
	notes_event(&n, NEV_OLDER, -1);
	CHECK(n.top == 16 && notes_mark(&n, 0) == NOTES_YOURS && notes_mark(&n, 1) == NOTES_VERSION);
	notes_event(&n, NEV_OLDER, -1); /* the rule over the heading comes with it */
	CHECK(n.top == 32 && notes_mark(&n, 0) == NOTES_RULE && notes_mark(&n, 1) == NOTES_VERSION);
	notes_event(&n, NEV_OLDER, -1); /* the last version: stays */
	CHECK(n.top == 32);
	notes_event(&n, NEV_NEWER, -1);
	CHECK(n.top == 16);
	notes_event(&n, PEV_DOWN, -1); /* in the middle of 1.3.1: L goes to its own heading */
	CHECK(n.top == 19);
	notes_event(&n, NEV_NEWER, -1);
	CHECK(n.top == 16);
	notes_event(&n, NEV_NEWER, -1);
	notes_event(&n, NEV_NEWER, -1); /* the first: stays */
	CHECK(n.top == 0);
	int ev[8];
	CHECK(notes_events(INPUT_PRO, BIT(SRC_L), ev, 8) == 1 && ev[0] == NEV_NEWER);
	CHECK(notes_events(INPUT_PRO, BIT(SRC_R), ev, 8) == 1 && ev[0] == NEV_OLDER);
	CHECK(notes_events(INPUT_WIIMOTE, BIT(SRC_MINUS), ev, 8) == 1 && ev[0] == NEV_NEWER);
	CHECK(notes_events(INPUT_WIIMOTE, BIT(SRC_PLUS), ev, 8) == 1 && ev[0] == NEV_OLDER);
}

/* Settings > Theme: the colors and Our ROMs' layout, each applied with A (2026-10-30). */
static void theme_page_applies_colors_and_layout(void)
{
	look_ui l;
	look_open(&l, THEME_STANDARD, LAYOUT_COVERS);
	CHECK(l.row == LOOK_COLORS && !strcmp(look_row_name(LOOK_COLORS), "Colors") && !strcmp(look_row_name(LOOK_LAYOUT), "Our ROMs"));
	CHECK(look_event(&l, PEV_OK, -1) == LACT_NONE);
	look_event(&l, PEV_RIGHT, -1);
	CHECK(l.pick[LOOK_COLORS] == THEME_COMRADE && l.theme == THEME_STANDARD);
	CHECK(look_event(&l, PEV_OK, -1) == LACT_COLORS);
	look_applied(&l);
	CHECK(l.theme == THEME_COMRADE && !strcmp(look_value_name(LOOK_COLORS, THEME_COMRADE), "Comrade"));
	look_event(&l, PEV_DOWN, -1);
	look_event(&l, PEV_RIGHT, -1);
	look_event(&l, PEV_RIGHT, -1);
	CHECK(l.pick[LOOK_LAYOUT] == LAYOUT_LIST && !strcmp(look_value_name(LOOK_LAYOUT, LAYOUT_LIST), "List"));
	look_event(&l, PEV_UP, -1);
	CHECK(l.pick[LOOK_LAYOUT] == LAYOUT_COVERS); /* leaving a row drops its pick */
	look_event(&l, PEV_DOWN, -1);
	look_event(&l, PEV_RIGHT, -1);
	CHECK(look_event(&l, PEV_OK, -1) == LACT_LAYOUT);
	look_applied(&l);
	CHECK(l.layout == LAYOUT_LIST && l.theme == THEME_COMRADE);
	CHECK(look_event(&l, PEV_BACK, -1) == LACT_BACK && look_event(&l, PEV_HOME, -1) == LACT_HOME);
	int r[4];
	settings_value_rect(LOOK_COLORS, THEME_STANDARD, r);
	CHECK(look_hit(r[0] + 3, r[1] + 3) == LOOK_COLORS * 8 + THEME_STANDARD + 1);
}

static void settings_leads_to_controllers_and_back(void)
{
	settings_ui s;
	settings_open(&s);
	CHECK(s.row == SET_CONTROLLERS && SET_CONTROLLERS == 0);
	settings_event(&s, PEV_UP, -1);
	CHECK(s.row == SET_CONTROLLERS);
	CHECK(settings_event(&s, PEV_HOME, -1) == SACT_HOME);
	CHECK(!strcmp(settings_row_about(&s), "Players, rumble and buttons"));
	pause_key keys[6];
	int n = settings_legend(&s, INPUT_PRO, keys, 6);
	CHECK(n == 4 && !strcmp(keys[3].label, "OK") && !keys[3].dim); /* every row opens a page: never dimmed */
}

static void settings_taps(void)
{
	settings_ui s;
	int r[4];
	settings_open(&s);
	settings_row_rect(SET_PICTURE, r);
	int t = settings_hit(r[0] + r[2] - 10, r[1] + 3); /* the row's right end, by its ">" */
	CHECK(t == SET_PICTURE);
	CHECK(tap_settings(&s, t) == SACT_NONE && s.row == SET_PICTURE);
	CHECK(tap_settings(&s, t) == SACT_PICTURE);
	settings_row_rect(SET_CONTROLLERS, r);
	t = settings_hit(r[0] + 3, r[1] + 3);
	CHECK(tap_settings(&s, t) == SACT_NONE && s.row == SET_CONTROLLERS);
	CHECK(tap_settings(&s, t) == SACT_CONTROLLERS);
	CHECK(settings_hit(5, 5) == -1);
}

/* ---- Settings > Picture ---- */

static void picture_applies_what_left_right_picked(void)
{
	picture_ui p;
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 1);
	CHECK(p.row == PIC_SCREEN && picture_event(&p, PEV_OK, -1) == PICT_NONE);
	picture_event(&p, PEV_RIGHT, -1);
	CHECK(p.pick[PIC_SCREEN] == MODE_GAMEPAD && p.mode == MODE_BOTH);
	picture_event(&p, PEV_RIGHT, -1);
	CHECK(p.pick[PIC_SCREEN] == MODE_GAMEPAD); /* stops at the end */
	CHECK(picture_event(&p, PEV_OK, -1) == PICT_MODE);
	picture_applied(&p);
	CHECK(p.mode == MODE_GAMEPAD);
	picture_event(&p, PEV_DOWN, -1);
	picture_event(&p, PEV_RIGHT, -1);
	CHECK(picture_event(&p, PEV_OK, -1) == PICT_SHAPE);
	picture_applied(&p);
	CHECK(p.shape == PICTURE_WIDE);
	CHECK(!strcmp(picture_row_name(PIC_SCREEN), "Screen mode") && !strcmp(picture_row_name(PIC_SHAPE), "Shape") &&
	      !strcmp(picture_row_name(PIC_SHADER), "Filter"));
	CHECK(!strcmp(picture_value_name(PIC_SHAPE, PICTURE_WIDE), "16:9 stretched") && !strcmp(picture_value_name(PIC_SHADER, SHADER_CRT), "CRT"));
	CHECK(picture_event(&p, PEV_BACK, -1) == PICT_BACK && picture_event(&p, PEV_HOME, -1) == PICT_HOME);
}

static void shader_steps_one_value_at_a_time_and_stops_at_the_ends(void)
{
	picture_ui p;
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 1);
	picture_event(&p, PEV_DOWN, -1);
	picture_event(&p, PEV_DOWN, -1);
	picture_event(&p, PEV_DOWN, -1);
	CHECK(p.row == PIC_SHADER && picture_values(PIC_SHADER) == SHADERS && picture_cycler(PIC_SHADER));
	picture_event(&p, PEV_LEFT, -1);
	CHECK(p.pick[PIC_SHADER] == SHADER_OFF);
	for (int i = 0; i < 10; i++)
		picture_event(&p, PEV_RIGHT, -1);
	CHECK(p.pick[PIC_SHADER] == SHADER_CURVED);
	CHECK(picture_event(&p, PEV_OK, -1) == PICT_SHADER);
	picture_applied(&p);
	CHECK(p.shader == SHADER_CURVED);
}

static void filter_line_says_what_each_filter_is(void)
{
	picture_ui p;
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 1);
	p.row = PIC_SHADER;
	CHECK(!strcmp(picture_row_about(&p), "No filter: the picture as the game draws it"));
	p.pick[PIC_SHADER] = SHADER_SCANLINES;
	CHECK(!strcmp(picture_row_about(&p), "The dark lines of a tube TV"));
	p.pick[PIC_SHADER] = SHADER_CRT;
	CHECK(!strcmp(picture_row_about(&p), "A tube TV's lines, softness and glow"));
	p.pick[PIC_SHADER] = SHADER_CURVED;
	CHECK(!strcmp(picture_row_about(&p), "CRT, with the bend of a tube's glass"));
	p.row = PIC_SCREEN; /* Screen mode and Shape: the same whatever is picked (Zach, 2026-10-23) */
	CHECK(!strcmp(picture_row_about(&p), "Which screens show the game. The prompt at each start begins on it."));
	p.row = PIC_SHAPE;
	CHECK(!strcmp(picture_row_about(&p), "4:3 is the games' own shape; 16:9 stretches it to fill a wide TV."));
}

/* The filters are drawn on the GamePad too (2026-11-12): GamePad only no longer greys them. */
static void filters_can_be_chosen_in_gamepad_only_mode(void)
{
	picture_ui p;
	picture_open(&p, MODE_GAMEPAD, PICTURE_43, SHADER_OFF, 0, 480, 1);
	p.row = PIC_SHADER;
	picture_event(&p, PEV_RIGHT, -1);
	CHECK(p.pick[PIC_SHADER] == SHADER_SCANLINES && !picture_off(&p, PIC_SHADER, SHADER_SCANLINES));
	CHECK(picture_event(&p, PEV_OK, -1) == PICT_SHADER);
}

static void gamepad_only_is_skipped_without_a_gamepad_on_picture(void)
{
	picture_ui p;
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 0);
	picture_event(&p, PEV_RIGHT, -1);
	CHECK(p.pick[PIC_SCREEN] == MODE_BOTH); /* GamePad only skipped: nothing to the right */
	picture_open(&p, MODE_TV, PICTURE_43, SHADER_OFF, 0, 480, 0);
	picture_event(&p, PEV_RIGHT, -1);
	picture_event(&p, PEV_RIGHT, -1);
	CHECK(p.pick[PIC_SCREEN] == MODE_TV); /* both GamePad modes need the GamePad, as on the prompt */
}

static void leaving_a_picture_row_drops_its_unapplied_pick(void)
{
	picture_ui p;
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 1);
	picture_event(&p, PEV_LEFT, -1);
	CHECK(p.pick[PIC_SCREEN] == MODE_TV);
	picture_event(&p, PEV_DOWN, -1);
	CHECK(p.pick[PIC_SCREEN] == MODE_BOTH);
	pause_key keys[6];
	picture_legend(&p, INPUT_PRO, keys, 6);
	CHECK(keys[3].dim); /* nothing picked on Shape: nothing to apply */
	picture_event(&p, PEV_RIGHT, -1);
	picture_legend(&p, INPUT_PRO, keys, 6);
	CHECK(!keys[3].dim);
}

static void picture_taps_and_the_cycler_arrows(void)
{
	picture_ui p;
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 1);
	int r[4];
	picture_arrow_rect(PIC_SHADER, 1, r); /* the right arrow */
	int t = picture_hit(r[0] + 2, r[1] + 2);
	CHECK(t == PIC_SHADER * 8 + PIC_ARROW_RIGHT);
	picture_event(&p, PEV_TOUCH_DOWN, t);
	picture_event(&p, PEV_TOUCH_UP, t);
	CHECK(p.row == PIC_SHADER && p.pick[PIC_SHADER] == SHADER_SCANLINES); /* an arrow steps at once */
	picture_value_rect(PIC_SHAPE, PICTURE_WIDE, r);
	t = picture_hit(r[0] + 2, r[1] + 2);
	picture_event(&p, PEV_TOUCH_DOWN, t);
	picture_event(&p, PEV_TOUCH_UP, t);
	CHECK(p.row == PIC_SHAPE && p.pick[PIC_SHAPE] == PICTURE_WIDE && p.pick[PIC_SHADER] == SHADER_OFF); /* leaving drops the pick */
	picture_event(&p, PEV_TOUCH_DOWN, t);
	CHECK(picture_event(&p, PEV_TOUCH_UP, t) == PICT_SHAPE);
}

static void a_tap_on_the_shader_value_selects_then_applies(void)
{
	picture_ui p;
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 1);
	int r[4];
	picture_arrow_rect(PIC_SHADER, 0, r);
	CHECK(picture_hit(r[0] + 2, r[1] + 2) == PIC_SHADER * 8 + PIC_ARROW_LEFT);
	picture_cycler_rect(PIC_SHADER, r);
	int t = picture_hit(r[0] + r[2] / 2, r[1] + 2);
	CHECK(t == PIC_SHADER * 8);
	picture_event(&p, PEV_TOUCH_DOWN, t);
	CHECK(picture_event(&p, PEV_TOUCH_UP, t) == PICT_NONE && p.row == PIC_SHADER);
	picture_event(&p, PEV_RIGHT, -1);
	picture_event(&p, PEV_TOUCH_DOWN, t);
	CHECK(picture_event(&p, PEV_TOUCH_UP, t) == PICT_SHADER);
	picture_row_rect(PIC_SHADER, r);
	int a[4];
	picture_arrow_rect(PIC_SHADER, 1, a);
	CHECK(a[0] + a[2] <= r[0] + r[2] && a[1] >= r[1] && a[1] + a[3] <= r[1] + r[3]); /* the arrows inside the row */
}

/* ---- Our Controllers ---- */

static void controllers_cards_then_actions(void)
{
	controllers_ui c;
	controllers_open(&c);
	c.ports[0].type = INPUT_GAMEPAD;
	c.ports[1].type = INPUT_CLASSIC;
	c.ports[2].type = -1;
	c.ports[3].type = -1;
	c.rumble[1] = 1;
	CHECK(c.card == 0 && !c.in_actions);
	controllers_event(&c, PEV_RIGHT, -1);
	CHECK(c.card == 1);
	controllers_event(&c, PEV_DOWN, -1);
	CHECK(c.in_actions && c.action == CTL_RUMBLE);
	CHECK(!strcmp(controllers_action_name(&c, CTL_RUMBLE), "Rumble: On"));
	CHECK(controllers_event(&c, PEV_OK, -1) == CACT_RUMBLE);
	controllers_event(&c, PEV_RIGHT, -1);
	CHECK(controllers_event(&c, PEV_OK, -1) == CACT_EDIT);
	controllers_event(&c, PEV_RIGHT, -1);
	CHECK(controllers_event(&c, PEV_OK, -1) == CACT_ORDER);
	controllers_event(&c, PEV_RIGHT, -1);
	CHECK(c.action == CTL_ORDER); /* the last action: no Pair a controller */
	controllers_event(&c, PEV_UP, -1);
	CHECK(!c.in_actions && c.card == 1);
	CHECK(controllers_event(&c, PEV_BACK, -1) == CACT_BACK);
	CHECK(controllers_event(&c, PEV_HOME, -1) == CACT_HOME);
}

static void an_empty_port_has_no_buttons_to_edit(void)
{
	controllers_ui c;
	controllers_open(&c);
	for (int i = 0; i < INPUT_PORTS; i++)
		c.ports[i].type = -1;
	c.card = 2;
	CHECK(!controllers_action_enabled(&c, CTL_EDIT));
	c.in_actions = 1;
	c.action = CTL_EDIT;
	CHECK(controllers_event(&c, PEV_OK, -1) == CACT_NONE && c.refused == 1); /* counted: the button flashes */
	CHECK(!controllers_action_enabled(&c, CTL_RUMBLE)); /* no controller, no rumble to switch (Zach, 2026-10-29) */
	CHECK(controllers_action_enabled(&c, CTL_ORDER));
	/* it says why, and what to do (Zach, 2026-10-23) */
	CHECK(!strcmp(controllers_action_reason(&c, CTL_EDIT), "No controller"));
	CHECK(!strcmp(controllers_action_reason(&c, CTL_ORDER), ""));
	c.ports[2].type = INPUT_PRO;
	CHECK(!strcmp(controllers_action_reason(&c, CTL_EDIT), ""));
}

static void a_on_a_card_goes_to_its_actions(void)
{
	controllers_ui c;
	controllers_open(&c);
	c.ports[0].type = INPUT_PRO;
	CHECK(controllers_event(&c, PEV_OK, -1) == CACT_NONE && c.in_actions && c.action == CTL_RUMBLE);
}

/* ---- Change order ---- */

static void change_order_takes_each_controller_once(void)
{
	order_ui o;
	order_open(&o, 3);
	CHECK(!order_press(&o, 2));
	CHECK(!order_press(&o, 2) && o.count == 1); /* the same controller again: ignored */
	CHECK(!order_press(&o, 0));
	CHECK(order_press(&o, 4) && o.count == 3);
	CHECK(o.ids[0] == 2 && o.ids[1] == 0 && o.ids[2] == 4);
}

/* ---- Edit buttons ---- */

static mapping_ui g_m;
static input_map g_all, g_prof;

/* game: NULL from Our ROMs; profile: the game has one (C-Right on ZR) */
static void open_pro(const char *game, int profile)
{
	input_default_map(INPUT_PRO, &g_all);
	g_prof = g_all;
	g_prof.sources[N64_CRIGHT] = BIT(SRC_ZR);
	mapping_open(&g_m, INPUT_PRO, &g_all, profile ? &g_prof : NULL, game);
}

static int mev(int e) { return mapping_event(&g_m, e, -1, 0); }

/* What setup_wiiu.c does with MACT_WRITE when the card takes it. */
static int written(int act)
{
	if (act != MACT_WRITE)
		return 0;
	mapping_written(&g_m);
	return 1;
}

static void opens_on_the_list_with_the_buttons_in_use(void)
{
	char head[64], sub[96];
	open_pro(NULL, 0);
	CHECK(g_m.screen == MAP_LIST && g_m.row == N64_A && g_m.tab == MAP_TAB_ALL && !g_m.has_game);
	mapping_headline(&g_m, head, sizeof(head), sub, sizeof(sub));
	CHECK(!strcmp(head, "PRO CONTROLLER") && !strcmp(sub, "All games"));
	open_pro("Super Mario 64", 0);
	CHECK(g_m.tab == MAP_TAB_ALL && g_m.has_game);
	mapping_headline(&g_m, head, sizeof(head), sub, sizeof(sub));
	CHECK(!strcmp(sub, "")); /* the tabs name the scope */
	open_pro("Super Mario 64", 1); /* the profile is in use: its tab */
	CHECK(g_m.tab == MAP_TAB_GAME && g_m.edit.sources[N64_CRIGHT] == BIT(SRC_ZR));
	CHECK(mev(PEV_BACK) == MACT_BACK && mev(PEV_HOME) == MACT_HOME); /* nothing unsaved to ask about */
}

static void a_captures_y_adds_x_clears_each_written_at_once(void)
{
	open_pro(NULL, 0);
	CHECK(mev(PEV_OK) == MACT_CAPTURE && g_m.screen == MAP_CAPTURE && !g_m.capture_add);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_ZL))) && g_m.screen == MAP_LIST);
	CHECK(g_m.edit.sources[N64_A] == BIT(SRC_ZL) && g_m.all.sources[N64_A] == BIT(SRC_ZL));
	CHECK(mev(MEV_ADD) == MACT_CAPTURE && g_m.capture_add);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_A))));
	CHECK(g_m.edit.sources[N64_A] == (BIT(SRC_ZL) | BIT(SRC_A)));
	CHECK(written(mev(MEV_CLEAR)) && g_m.edit.sources[N64_A] == 0);
	CHECK(mev(MEV_CLEAR) == MACT_NONE && g_m.refused == 1); /* nothing to clear: the row flashes */
	char label[64], value[96];
	mapping_row_text(&g_m, N64_A, label, sizeof(label), value, sizeof(value));
	CHECK(!strcmp(label, "N64 A") && !strcmp(value, "None"));
}

/* An N64 input can have any number of buttons, and a button may press any
 * number of N64 inputs (Zach, 2026-10-31). Change swaps (Zach, 2026-10-29:
 * the other input gets this row's old buttons) and takes the button from
 * every other input, even when that leaves one with none; Add shares it.
 * Either way the photo blinks the other input. */
static void change_swaps_and_add_shares(void)
{
	char label[64], value[96];
	open_pro(NULL, 0);
	CHECK(g_all.sources[N64_CUP] & BIT(SRC_X));
	const uint32_t cright = g_all.sources[N64_CRIGHT], cup = g_all.sources[N64_CUP];
	g_m.row = N64_CRIGHT;
	mev(PEV_OK);
	const unsigned seq = g_m.other_seq;
	CHECK(written(mapping_capture(&g_m, BIT(SRC_X))));
	CHECK(g_m.edit.sources[N64_CRIGHT] == BIT(SRC_X));
	CHECK(g_m.edit.sources[N64_CUP] == ((cup & ~BIT(SRC_X)) | cright)); /* C-Up got C-Right's old buttons */
	CHECK(g_m.other_row == N64_CUP && g_m.other_seq == seq + 1);
	CHECK(!strcmp(g_m.line, "Swapped C-Right and C-Up")); /* said beside the tabs while it blinks */
	g_m.row = N64_A; /* Add shares B with N64 B, which keeps it */
	mev(MEV_ADD);
	mapping_capture(&g_m, BIT(SRC_B));
	CHECK(g_m.edit.sources[N64_A] == (BIT(SRC_A) | BIT(SRC_B)) && g_m.edit.sources[N64_B] == BIT(SRC_B));
	CHECK(g_m.other_row == N64_B && g_m.other_seq == seq + 2);
	CHECK(!strcmp(g_m.line, "Shared with B"));
	g_m.row = N64_R; /* N64 R has none: changing it to B takes B from N64 A, which keeps A, and from N64 B */
	g_m.edit.sources[N64_R] = 0;
	mev(PEV_OK);
	mapping_capture(&g_m, BIT(SRC_B));
	CHECK(g_m.edit.sources[N64_R] == BIT(SRC_B) && g_m.edit.sources[N64_A] == BIT(SRC_A));
	CHECK(g_m.edit.sources[N64_B] == 0 && g_m.other_seq == seq + 4);
	CHECK(!strcmp(g_m.line, "Unmapped B"));
	mapping_row_text(&g_m, N64_B, label, sizeof(label), value, sizeof(value));
	CHECK(!strcmp(value, "None"));
	g_m.row = N64_B; /* N64 B has none: changing it to ZL takes ZL from N64 Z, which keeps ZR */
	mev(PEV_OK);
	mapping_capture(&g_m, BIT(SRC_ZL));
	CHECK(g_m.edit.sources[N64_B] == BIT(SRC_ZL) && g_m.edit.sources[N64_Z] == BIT(SRC_ZR));
	CHECK(!strcmp(g_m.line, "Moved from Z to B")); /* not "Swapped": Z got nothing */
	g_m.row = N64_A;
	mev(PEV_OK); /* the row's own button again: nothing else changes, nothing blinks */
	mapping_capture(&g_m, BIT(SRC_A));
	CHECK(g_m.edit.sources[N64_A] == BIT(SRC_A) && g_m.other_seq == seq + 5);
}

static void a_write_that_fails_puts_the_buttons_back(void)
{
	open_pro(NULL, 0);
	mev(PEV_OK);
	CHECK(mapping_capture(&g_m, BIT(SRC_ZL)) == MACT_WRITE);
	mapping_fail(&g_m, "Couldn't save your buttons", "OUR-0203");
	CHECK(g_m.screen == MAP_FAILED && g_m.edit.sources[N64_A] == BIT(SRC_A));
	CHECK(mev(PEV_RIGHT) == MACT_NONE && g_m.screen == MAP_FAILED); /* one button: OK */
	CHECK(mev(PEV_OK) == MACT_NONE && g_m.screen == MAP_LIST);
}

static void a_capture_gives_up_after_five_seconds(void)
{
	open_pro(NULL, 0);
	mapping_event(&g_m, PEV_OK, -1, 100);
	CHECK(g_m.screen == MAP_CAPTURE);
	CHECK(mapping_capture(&g_m, 0) == MACT_NONE);
	CHECK(!mapping_tick(&g_m, 104.9));
	CHECK(mapping_tick(&g_m, 105.0) && g_m.screen == MAP_LIST && g_m.edit.sources[N64_A] == BIT(SRC_A));
	CHECK(!strcmp(g_m.line, "Nothing pressed: unchanged"));
	mapping_event(&g_m, PEV_OK, -1, 200);
	CHECK(mapping_event(&g_m, PEV_HOME, -1, 200) == MACT_NONE && g_m.screen == MAP_LIST);
}

/* L or R switches tabs; the game's tab shows All games until its first change makes the profile. */
static void tabs_and_the_first_change_makes_the_profile(void)
{
	char head[64], sub[96];
	open_pro(NULL, 0);
	CHECK(mev(MEV_TAB) == MACT_NONE && g_m.tab == MAP_TAB_ALL && g_m.refused == 1); /* no game: no tab */
	open_pro("Super Mario 64", 0);
	mev(MEV_TAB);
	CHECK(g_m.tab == MAP_TAB_GAME && input_map_equal(&g_m.edit, &g_all));
	mapping_headline(&g_m, head, sizeof(head), sub, sizeof(sub));
	CHECK(!sub[0]); /* the tabs name the scope (Zach, 2026-10-29: "Uses All games" made no sense) */
	CHECK(!mapping_can_reset(&g_m)); /* no profile to remove */
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_ZL))) && g_m.has_profile && g_m.profile.sources[N64_A] == BIT(SRC_ZL));
	mapping_headline(&g_m, head, sizeof(head), sub, sizeof(sub));
	CHECK(!sub[0]); /* the last action is not shown (Zach, 2026-10-29) */
	mev(MEV_TAB);
	CHECK(g_m.tab == MAP_TAB_ALL && g_m.edit.sources[N64_A] == BIT(SRC_A)); /* All games kept its own */
	mev(MEV_TAB);
	CHECK(g_m.tab == MAP_TAB_GAME && g_m.edit.sources[N64_A] == BIT(SRC_ZL));
}

static void reset_then_undo_on_all_games(void)
{
	pause_key k[8];
	open_pro(NULL, 0);
	CHECK(!mapping_can_reset(&g_m) && mev(MEV_RESET) == MACT_NONE && g_m.refused == 1); /* already Our64's */
	mev(PEV_OK);
	written(mapping_capture(&g_m, BIT(SRC_ZL)));
	CHECK(mapping_can_reset(&g_m) && written(mev(MEV_RESET)));
	input_map def;
	input_default_map(INPUT_PRO, &def);
	CHECK(input_map_equal(&g_m.edit, &def) && g_m.can_undo);
	int n = mapping_legend(&g_m, INPUT_PRO, k, 8);
	CHECK(k[n - 1].glyph == GLYPH_MINUS && !strcmp(k[n - 1].label, "Undo reset") && !k[n - 1].dim);
	CHECK(written(mev(MEV_RESET)) && g_m.edit.sources[N64_A] == BIT(SRC_ZL) && !g_m.can_undo);
	written(mev(MEV_RESET));
	g_m.row = N64_B; /* any other change ends the undo */
	written(mev(MEV_CLEAR));
	CHECK(!g_m.can_undo && mapping_can_reset(&g_m) && !strcmp(mapping_legend(&g_m, INPUT_PRO, k, 8) ? k[4].label : "", "Reset"));
}

static void reset_on_the_game_tab_removes_its_profile(void)
{
	open_pro("Super Mario 64", 1);
	CHECK(mapping_can_reset(&g_m) && mev(MEV_RESET) == MACT_REMOVE_PROFILE);
	mapping_profile_removed(&g_m);
	CHECK(!g_m.has_profile && input_map_equal(&g_m.edit, &g_all) && g_m.can_undo);
	CHECK(written(mev(MEV_RESET)) && g_m.has_profile && g_m.edit.sources[N64_CRIGHT] == BIT(SRC_ZR));
	/* a removal that fails changes nothing */
	CHECK(mev(MEV_RESET) == MACT_REMOVE_PROFILE);
	mapping_fail(&g_m, "Couldn't remove the profile", "OUR-0203");
	CHECK(g_m.has_profile && g_m.edit.sources[N64_CRIGHT] == BIT(SRC_ZR) && g_m.screen == MAP_FAILED);
}

static void stick_values_step_and_stop(void)
{
	char label[64], value[64];
	open_pro(NULL, 0);
	g_m.row = MAP_DEAD_ZONE;
	float dz = g_m.edit.dead_zone;
	CHECK(written(mev(PEV_RIGHT)) && g_m.edit.dead_zone > dz);
	for (int i = 0; i < 40; i++) written(mev(PEV_RIGHT));
	CHECK(g_m.edit.dead_zone <= 0.401f && g_m.edit.dead_zone >= 0.399f);
	CHECK(mev(PEV_RIGHT) == MACT_NONE); /* at the end: nothing to write */
	for (int i = 0; i < 40; i++) mev(PEV_LEFT);
	CHECK(g_m.edit.dead_zone == 0);
	mapping_row_text(&g_m, MAP_DEAD_ZONE, label, sizeof(label), value, sizeof(value));
	CHECK(!strcmp(label, "Dead zone") && !strcmp(value, "0%"));
	CHECK(mev(PEV_OK) == MACT_NONE && mev(MEV_ADD) == MACT_NONE && mev(MEV_CLEAR) == MACT_NONE);
	g_m.row = MAP_RANGE;
	for (int i = 0; i < 40; i++) mev(PEV_RIGHT);
	CHECK(g_m.edit.range == 100);
	for (int i = 0; i < 40; i++) mev(PEV_LEFT);
	CHECK(g_m.edit.range == 60);
}

static void the_list_scrolls_to_keep_the_selection_shown(void)
{
	open_pro(NULL, 0);
	for (int i = 0; i < 10; i++) mev(PEV_DOWN);
	CHECK(g_m.row == 10 && g_m.row >= g_m.top && g_m.row < g_m.top + MAP_SHOWN);
	for (int i = 10; i < MAP_RANGE; i++) mev(PEV_DOWN);
	CHECK(g_m.row == MAP_RANGE && g_m.top == MAP_ROWS - MAP_SHOWN);
	/* the list wraps both ways (Zach, 2026-10-19) */
	mev(PEV_DOWN);
	CHECK(g_m.row == N64_A && g_m.top == 0);
	mev(PEV_UP);
	CHECK(g_m.row == MAP_RANGE && g_m.top == MAP_ROWS - MAP_SHOWN);
}

static int has_key(const pause_key *k, int n, int glyph, const char *label)
{
	for (int i = 0; i < n; i++)
		if (k[i].glyph == glyph && !strcmp(k[i].label, label))
			return 1;
	return 0;
}

/* ---- the GameShark button row ---- */

static void gameshark_row_sits_before_dead_zone(void)
{
	char label[64], value[64], q[96];
	open_pro(NULL, 0);
	CHECK((int)MAP_GS == (int)N64_INPUTS && MAP_DEAD_ZONE == MAP_GS + 1 && MAP_RANGE == MAP_GS + 2 && MAP_ROWS == MAP_GS + 3);
	for (int i = 0; i < N64_INPUTS; i++) mev(PEV_DOWN);
	CHECK(g_m.row == MAP_GS);
	mapping_row_text(&g_m, MAP_GS, label, sizeof(label), value, sizeof(value));
	CHECK(!strcmp(label, "GameShark button") && !strcmp(value, "None"));
	pause_key k[8];
	int n = mapping_legend(&g_m, INPUT_PRO, k, 8);
	CHECK(has_key(k, n, GLYPH_A, "Change") && has_key(k, n, GLYPH_Y, "Add") && has_key(k, n, GLYPH_X, "Unmap"));
	CHECK(mev(MEV_CLEAR) == MACT_NONE && g_m.refused == 1); /* nothing to clear */
	CHECK(mev(PEV_OK) == MACT_CAPTURE);
	mapping_capture_text(&g_m, q, sizeof(q));
	CHECK(!strcmp(q, "Press the button for GameShark button"));
	mapping_event(&g_m, PEV_HOME, -1, 0);
	CHECK(mev(MEV_ADD) == MACT_CAPTURE);
	mapping_capture_text(&g_m, q, sizeof(q));
	CHECK(!strcmp(q, "Press a button to add to GameShark button"));
	CHECK(written(mapping_capture(&g_m, BIT(SRC_MINUS))) && g_m.edit.gs == BIT(SRC_MINUS) && g_m.edit.gs_own);
	CHECK(!g_m.line[0]); /* - pressed nothing else */
	mapping_row_text(&g_m, MAP_GS, label, sizeof(label), value, sizeof(value));
	CHECK(!strcmp(value, "-"));
	CHECK(mapping_can_reset(&g_m));
	CHECK(written(mev(MEV_CLEAR)) && g_m.edit.gs == 0 && g_m.edit.gs_own);
	/* the N64 rows keep their place */
	g_m.row = N64_A;
	mapping_event(&g_m, PEV_OK, -1, 0);
	mapping_capture_text(&g_m, q, sizeof(q));
	CHECK(!strcmp(q, "Press the button for N64 A"));
}

static void gameshark_capture_takes_the_button_off_n64_inputs(void)
{
	open_pro(NULL, 0);
	g_m.row = MAP_GS;
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_ZL))));
	CHECK(g_m.edit.gs == BIT(SRC_ZL) && g_m.edit.sources[N64_Z] == BIT(SRC_ZR));
	CHECK(!strcmp(g_m.line, "Moved from Z to GameShark button") && g_m.other_row == N64_Z);
	/* Change: ZR replaces ZL (no swap: ZL goes free) and Z has none left */
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_ZR))));
	CHECK(g_m.edit.gs == BIT(SRC_ZR) && g_m.edit.sources[N64_Z] == 0);
	CHECK(!strcmp(g_m.line, "Unmapped Z"));
	/* Add never shares here: A leaves N64 A */
	mev(MEV_ADD);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_A))));
	CHECK(g_m.edit.gs == (BIT(SRC_ZR) | BIT(SRC_A)) && g_m.edit.sources[N64_A] == 0);
	CHECK(!strcmp(g_m.line, "Unmapped A"));
}

static void gameshark_button_captured_on_an_n64_row_leaves_it(void)
{
	open_pro(NULL, 0);
	g_m.row = MAP_GS;
	mev(PEV_OK);
	written(mapping_capture(&g_m, BIT(SRC_MINUS) | BIT(SRC_LSTICK_PRESS))); /* the lowest: - */
	mev(MEV_ADD);
	written(mapping_capture(&g_m, BIT(SRC_LSTICK_PRESS)));
	CHECK(g_m.edit.gs == (BIT(SRC_MINUS) | BIT(SRC_LSTICK_PRESS)));
	g_m.row = N64_L;
	mev(PEV_OK); /* Change */
	CHECK(written(mapping_capture(&g_m, BIT(SRC_MINUS))));
	CHECK(g_m.edit.sources[N64_L] == BIT(SRC_MINUS) && g_m.edit.gs == BIT(SRC_LSTICK_PRESS));
	CHECK(!strcmp(g_m.line, "Moved from GameShark button to L") && g_m.other_row == MAP_GS);
	g_m.row = N64_R;
	mev(MEV_ADD); /* Add: still leaves the GameShark row */
	CHECK(written(mapping_capture(&g_m, BIT(SRC_LSTICK_PRESS))));
	CHECK(g_m.edit.sources[N64_R] == (BIT(SRC_R) | BIT(SRC_LSTICK_PRESS)) && g_m.edit.gs == 0);
	CHECK(!strcmp(g_m.line, "Moved from GameShark button to R"));
}

static void gameshark_free_buttons_line(void)
{
	char out[128];
	input_map gp;
	input_default_map(INPUT_GAMEPAD, &gp);
	mapping_open(&g_m, INPUT_GAMEPAD, &gp, NULL, NULL);
	mapping_under_line(&g_m, out, sizeof(out));
	CHECK(!out[0]); /* only on the GameShark row */
	g_m.row = MAP_GS;
	mapping_under_line(&g_m, out, sizeof(out));
	CHECK(!strcmp(out, "Free on this controller: -, Left stick press, Right stick press"));
	mev(PEV_OK);
	written(mapping_capture(&g_m, BIT(SRC_MINUS)));
	mapping_under_line(&g_m, out, sizeof(out));
	CHECK(!strcmp(out, "Free on this controller: Left stick press, Right stick press"));
	g_m.row = N64_A;
	mev(MEV_ADD);
	written(mapping_capture(&g_m, BIT(SRC_LSTICK_PRESS)));
	mev(MEV_ADD);
	written(mapping_capture(&g_m, BIT(SRC_RSTICK_PRESS)));
	g_m.row = MAP_GS;
	mapping_under_line(&g_m, out, sizeof(out));
	CHECK(!strcmp(out, "No free button: set one and it leaves its N64 input"));
	/* a Wii Remote's defaults use every button it has */
	input_map wm;
	input_default_map(INPUT_WIIMOTE, &wm);
	mapping_open(&g_m, INPUT_WIIMOTE, &wm, NULL, NULL);
	g_m.row = MAP_GS;
	mapping_under_line(&g_m, out, sizeof(out));
	CHECK(!strcmp(out, "No free button: set one and it leaves its N64 input"));
	/* every button free on every type: the whole list fits MAP_UNDER_LINE, its last name whole */
	for (int type = 0; type < INPUT_TYPES; type++) {
		char whole[MAP_UNDER_LINE], names[MAP_UNDER_LINE];
		input_map none;
		memset(&none, 0, sizeof(none));
		mapping_open(&g_m, type, &none, NULL, NULL);
		g_m.row = MAP_GS;
		mapping_under_line(&g_m, whole, sizeof(whole));
		input_sources_text(names, sizeof(names), input_type_sources(type), type);
		CHECK(strlen(whole) + 1 < sizeof(whole) && !strncmp(whole, "Free on this controller: ", 25) && !strcmp(whole + 25, names));
	}
}

/* D12: a game's profile with no GameShark button of its own uses All games' */
static void gameshark_profile_uses_the_default_until_it_owns_one(void)
{
	char label[64], value[64];
	input_default_map(INPUT_PRO, &g_all);
	g_all.gs = BIT(SRC_MINUS);
	g_all.gs_own = 1;
	g_prof = g_all;
	g_prof.sources[N64_CRIGHT] = BIT(SRC_ZR);
	g_prof.gs = 0; /* stale: the file had no GameShark line */
	g_prof.gs_own = 0;
	mapping_open(&g_m, INPUT_PRO, &g_all, &g_prof, "Mario Kart 64");
	CHECK(g_m.tab == MAP_TAB_GAME && g_m.edit.gs == BIT(SRC_MINUS) && !g_m.edit.gs_own);
	mapping_row_text(&g_m, MAP_GS, label, sizeof(label), value, sizeof(value));
	CHECK(!strcmp(value, "-"));
	/* All games changes it: the profile, not owning one, follows */
	mev(MEV_TAB);
	g_m.row = MAP_GS;
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_LSTICK_PRESS))) && g_m.all.gs == BIT(SRC_LSTICK_PRESS));
	mev(MEV_TAB);
	CHECK(g_m.tab == MAP_TAB_GAME && g_m.edit.gs == BIT(SRC_LSTICK_PRESS) && !g_m.edit.gs_own);
	/* an unrelated change on the game's tab keeps it not owning one */
	g_m.row = N64_A;
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_X))) && !g_m.profile.gs_own);
	/* the default's button captured on the game's N64 row: L has it, the profile
	 * still follows All games (the resolve leaves out what L uses) */
	g_m.row = N64_L;
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_LSTICK_PRESS))));
	CHECK(g_m.profile.sources[N64_L] == BIT(SRC_LSTICK_PRESS));
	CHECK(g_m.profile.gs == 0 && g_m.profile.gs_own == 0 && g_m.all.gs == BIT(SRC_LSTICK_PRESS));
	CHECK(!strcmp(g_m.line, "Moved from GameShark button to L"));
	/* a later All games change reaches it */
	mev(MEV_TAB);
	g_m.row = MAP_GS;
	mev(PEV_OK);
	written(mapping_capture(&g_m, BIT(SRC_RSTICK_PRESS)));
	mev(MEV_TAB);
	CHECK(g_m.tab == MAP_TAB_GAME && g_m.edit.gs == BIT(SRC_RSTICK_PRESS) && !g_m.edit.gs_own);
	/* owning one (Unmap on its GameShark row): All games' changes no longer reach it */
	g_m.row = MAP_GS;
	CHECK(written(mev(MEV_CLEAR)) && g_m.profile.gs == 0 && g_m.profile.gs_own);
	mev(MEV_TAB);
	g_m.row = MAP_GS;
	mev(PEV_OK);
	written(mapping_capture(&g_m, BIT(SRC_MINUS)));
	mev(MEV_TAB);
	CHECK(g_m.edit.gs == 0 && g_m.edit.gs_own);
	/* an owning profile: the GameShark button captured on an N64 row leaves its own button, as now */
	g_m.row = MAP_GS;
	mev(PEV_OK);
	written(mapping_capture(&g_m, BIT(SRC_LSTICK_PRESS))); /* takes it off L */
	g_m.row = N64_L;
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_LSTICK_PRESS))) && g_m.profile.gs == 0 && g_m.profile.gs_own);
	/* a profile made on the game's tab does not copy All games' ownership */
	mapping_open(&g_m, INPUT_PRO, &g_all, NULL, "Mario Kart 64");
	mev(MEV_TAB);
	CHECK(g_m.tab == MAP_TAB_GAME && g_m.edit.gs == BIT(SRC_MINUS) && !g_m.edit.gs_own);
	g_m.row = N64_A;
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_X))) && g_m.has_profile && !g_m.profile.gs_own);
	CHECK(mev(MEV_RESET) == MACT_REMOVE_PROFILE);
	mapping_profile_removed(&g_m);
	CHECK(g_m.edit.gs == BIT(SRC_MINUS) && !g_m.edit.gs_own);
	/* a capture on the profile's GameShark row owns it */
	open_pro("Mario Kart 64", 1);
	CHECK(g_m.tab == MAP_TAB_GAME && !g_m.edit.gs_own);
	g_m.row = MAP_GS;
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_MINUS))) && g_m.profile.gs == BIT(SRC_MINUS) && g_m.profile.gs_own);
}

/* The reviewer's case: the game's profile has - on N64 L, then All games sets
 * - as its GameShark button; the game's tab keeps - on L only (C13 over D12). */
static void gameshark_inherited_never_shares_a_profile_input(void)
{
	char label[64], value[64];
	input_default_map(INPUT_PRO, &g_all);
	g_prof = g_all;
	g_prof.sources[N64_L] |= BIT(SRC_MINUS);
	mapping_open(&g_m, INPUT_PRO, &g_all, &g_prof, "Game");
	mev(MEV_TAB); /* All games */
	g_m.row = MAP_GS;
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_MINUS))) && g_m.all.gs == BIT(SRC_MINUS));
	mev(MEV_TAB); /* the game's tab */
	CHECK(g_m.tab == MAP_TAB_GAME && (g_m.edit.sources[N64_L] & BIT(SRC_MINUS)) && !(g_m.edit.gs & BIT(SRC_MINUS)));
	mapping_row_text(&g_m, MAP_GS, label, sizeof(label), value, sizeof(value));
	CHECK(!strcmp(value, "None"));
	/* L gives up - (Change to a free button: no swap): the profile, still not owning one, now gets All games' - */
	g_m.row = N64_L;
	mev(PEV_OK);
	CHECK(written(mapping_capture(&g_m, BIT(SRC_RSTICK_PRESS))) && !g_m.profile.gs_own);
	CHECK(g_m.edit.gs == BIT(SRC_MINUS) && g_m.profile.gs == BIT(SRC_MINUS));
}

static void the_legend_follows_the_row_and_the_controller(void)
{
	pause_key k[8];
	open_pro(NULL, 0);
	int n = mapping_legend(&g_m, INPUT_PRO, k, 8);
	CHECK(n == 5 && has_key(k, n, GLYPH_B, "Back") && has_key(k, n, GLYPH_A, "Change") && has_key(k, n, GLYPH_Y, "Add")
	      && has_key(k, n, GLYPH_X, "Unmap") && has_key(k, n, GLYPH_MINUS, "Reset"));
	CHECK(k[4].dim); /* already Our64's buttons */
	n = mapping_legend(&g_m, INPUT_WIIMOTE, k, 8); /* no X or Y: plus adds, minus clears; no reset */
	CHECK(n == 4 && has_key(k, n, GLYPH_1, "Back") && has_key(k, n, GLYPH_2, "Change") && has_key(k, n, GLYPH_PLUS, "Add")
	      && has_key(k, n, GLYPH_MINUS, "Unmap"));
	g_m.row = MAP_DEAD_ZONE;
	n = mapping_legend(&g_m, INPUT_PRO, k, 8);
	CHECK(n == 3 && has_key(k, n, GLYPH_DPAD, "Change") && !has_key(k, n, GLYPH_A, "Change"));
	g_m.row = N64_A;
	mapping_event(&g_m, PEV_OK, -1, 0);
	n = mapping_legend(&g_m, INPUT_PRO, k, 8);
	CHECK(n == 1 && k[0].glyph == GLYPH_HOME && !strcmp(k[0].label, "Cancel"));
}

static int has_event(const int *ev, int n, int e)
{
	for (int i = 0; i < n; i++)
		if (ev[i] == e)
			return 1;
	return 0;
}

static void each_controller_has_its_buttons_for_the_actions(void)
{
	int ev[8], n;
	n = mapping_events(INPUT_PRO, BIT(SRC_Y) | BIT(SRC_X) | BIT(SRC_MINUS) | BIT(SRC_L), ev, 8);
	CHECK(n == 4 && has_event(ev, n, MEV_ADD) && has_event(ev, n, MEV_CLEAR) && has_event(ev, n, MEV_RESET)
	      && has_event(ev, n, MEV_TAB) && !has_event(ev, n, PEV_DELETE));
	n = mapping_events(INPUT_GAMEPAD, BIT(SRC_R) | BIT(SRC_A), ev, 8);
	CHECK(n == 2 && has_event(ev, n, MEV_TAB) && has_event(ev, n, PEV_OK));
	n = mapping_events(INPUT_WIIMOTE, BIT(SRC_MINUS) | BIT(SRC_PLUS) | BIT(SRC_2), ev, 8);
	CHECK(n == 3 && has_event(ev, n, MEV_CLEAR) && has_event(ev, n, MEV_ADD) && has_event(ev, n, PEV_OK)
	      && !has_event(ev, n, PEV_DELETE) && !has_event(ev, n, MEV_RESET));
}

static void taps_select_a_row_then_change_it_and_switch_tabs_at_once(void)
{
	open_pro("Super Mario 64", 0);
	int r[4];
	mapping_tab_rect(MAP_TAB_GAME, r);
	int t = mapping_hit(&g_m, r[0] + 5, r[1] + 5);
	CHECK(t == MAP_TAB_TARGET + MAP_TAB_GAME);
	mapping_event(&g_m, PEV_TOUCH_DOWN, t, 0);
	CHECK(mapping_event(&g_m, PEV_TOUCH_UP, t, 0) == MACT_NONE && g_m.tab == MAP_TAB_GAME);
	mapping_row_rect(1, r);
	t = mapping_hit(&g_m, r[0] + 5, r[1] + 5);
	CHECK(t == N64_B);
	mapping_event(&g_m, PEV_TOUCH_DOWN, t, 0);
	CHECK(mapping_event(&g_m, PEV_TOUCH_UP, t, 0) == MACT_NONE && g_m.row == N64_B);
	mapping_event(&g_m, PEV_TOUCH_DOWN, t, 0);
	CHECK(mapping_event(&g_m, PEV_TOUCH_UP, t, 0) == MACT_CAPTURE);
	open_pro(NULL, 0); /* no game: no tabs to tap */
	mapping_tab_rect(MAP_TAB_GAME, r);
	CHECK(mapping_hit(&g_m, r[0] + 5, r[1] + 5) == -1);
}

/* ---- Settings > Games (2026-11-04) ---- */

static void games_rows_and_fetch_progress(void)
{
	games_ui g;
	games_open(&g, "SD card: /wiiu/our64/roms", 1, START_RECENT, 0);
	CHECK(!strcmp(games_row_name(GAMES_FOLDER), "ROM folder") && !strcmp(games_row_name(GAMES_COVERS), "Fetch covers"));
	char v[64];
	games_value(&g, GAMES_FOLDER, v, sizeof(v));
	CHECK(!strcmp(v, "SD card: /wiiu/our64/roms"));
	games_value(&g, GAMES_COVERS, v, sizeof(v));
	CHECK(!strcmp(v, "")); /* no count: opening the page reads no game */
	CHECK(games_event(&g, PEV_OK, -1) == GACT_FOLDER);
	games_event(&g, PEV_DOWN, -1);
	CHECK(games_event(&g, PEV_OK, -1) == GACT_FETCH);
	games_reading(&g, 0, 200); /* the headers first, on the fetch screen */
	games_fetch_step(&g, v, sizeof(v));
	CHECK(!strcmp(v, "Reading your games: 0 of 200") && games_fetch_progress(&g) == 0.0f);
	games_reading(&g, 80, 200);
	games_fetch_step(&g, v, sizeof(v));
	CHECK(!strcmp(v, "Reading your games: 80 of 200") && games_fetch_progress(&g) == 0.4f);
	CHECK(games_event(&g, PEV_BACK, -1) == GACT_STOP);      /* B stops the reading too */
	games_fetching(&g, 3, 12);
	games_fetch_step(&g, v, sizeof(v)); /* the fetch screen's line under the bar */
	CHECK(!strcmp(v, "3 of 12") && games_fetch_progress(&g) == 0.25f);
	CHECK(games_event(&g, PEV_OK, -1) == GACT_NONE);       /* already running */
	CHECK(games_event(&g, PEV_UP, -1) == GACT_NONE && g.row == GAMES_COVERS); /* stays while it runs */
	CHECK(games_event(&g, PEV_BACK, -1) == GACT_STOP);      /* B stops, does not leave */
	games_fetched(&g);
	CHECK(!g.running && !g.reading);
	CHECK(games_event(&g, PEV_OK, -1) == GACT_FETCH);       /* again, whenever asked */
	CHECK(games_event(&g, PEV_BACK, -1) == GACT_BACK);
}

static void fetch_covers_is_always_available(void)
{
	games_ui g;
	games_open(&g, "SD card: /wiiu/our64/roms", 1, START_RECENT, 0);
	g.row = GAMES_COVERS;
	CHECK(games_event(&g, PEV_OK, -1) == GACT_FETCH);
	pause_key k[6];
	int n = games_legend(&g, INPUT_PRO, k, 6);
	CHECK(n == 4 && !strcmp(k[3].label, "OK") && !k[3].dim);
	g.row = GAMES_FOLDER;
	n = games_legend(&g, INPUT_PRO, k, 6);
	CHECK(n == 4 && !k[3].dim);
}

static void games_legend_and_lines_while_fetching(void)
{
	games_ui g;
	games_open(&g, "SD card: /wiiu/our64/roms", 1, START_RECENT, 0);
	CHECK(!strcmp(games_row_about(&g), "Where we find your games"));
	g.row = GAMES_COVERS;
	CHECK(!strcmp(games_row_about(&g), "Fetches box art from the internet. Requires Wi-Fi"));
	games_fetching(&g, 0, 5);
	CHECK(games_fetch_progress(&g) == 0.0f);
	games_fetching(&g, 0, 0); /* no games: an empty bar, never a division by zero */
	CHECK(games_fetch_progress(&g) == 0.0f);
	games_fetching(&g, 0, 5);
	pause_key k[6];
	int n = games_legend(&g, INPUT_PRO, k, 6);
	CHECK(n == 2 && k[0].glyph == GLYPH_HOME && k[1].glyph == GLYPH_B && !strcmp(k[1].label, "Stop"));
	CHECK(games_event(&g, PEV_HOME, -1) == GACT_HOME); /* the loop stops the fetch first */
	games_reading(&g, 10, 50); /* while the headers are read: the same keys */
	n = games_legend(&g, INPUT_PRO, k, 6);
	CHECK(n == 2 && !strcmp(k[1].label, "Stop"));
}

static int tap_games(games_ui *g, int target)
{
	games_event(g, PEV_TOUCH_DOWN, target);
	return games_event(g, PEV_TOUCH_UP, target);
}

static void games_taps_select_then_act(void)
{
	games_ui g;
	games_open(&g, "SD card: /wiiu/our64/roms", 1, START_RECENT, 0);
	int r[4];
	settings_main_rect(GAMES_COVERS, r);
	const int t = games_hit(r[0] + 5, r[1] + 5);
	CHECK(t == GAMES_COVERS && games_hit(5, 5) == -1);
	CHECK(tap_games(&g, t) == GACT_NONE && g.row == GAMES_COVERS); /* a tap selects */
	CHECK(tap_games(&g, t) == GACT_FETCH);                          /* a tap on the selected acts */
	games_fetching(&g, 1, 3);
	settings_main_rect(GAMES_FOLDER, r);
	CHECK(tap_games(&g, games_hit(r[0] + 5, r[1] + 5)) == GACT_NONE && g.row == GAMES_COVERS); /* not while it runs */
}

/* Auto-Resume and Start on, below Fetch covers (2026-11-06). */
static void auto_resume_and_start_on_rows(void)
{
	games_ui g;
	games_open(&g, "SD card: /wiiu/our64/roms", 1, START_RECENT, 0);
	CHECK(!strcmp(games_row_name(GAMES_RESUME), "Auto-Resume") && !strcmp(games_row_name(GAMES_START), "Start-up ROM Category"));
	CHECK(GAMES_MATCH == GAMES_COVERS + 1 && GAMES_RESUME == GAMES_MATCH + 1 && GAMES_START == GAMES_RESUME + 1 &&
	      GAMES_ROWS == 5); /* Resolution moved to Settings > Picture (2026-11-27) */
	char v[64];
	games_value(&g, GAMES_RESUME, v, sizeof(v));
	CHECK(!strcmp(v, "On"));
	games_value(&g, GAMES_START, v, sizeof(v));
	CHECK(!strcmp(v, "Recent"));
	for (int i = 0; i < 6; i++)
		games_event(&g, PEV_DOWN, -1);
	CHECK(g.row == GAMES_START && /* stops at the last row */ !strcmp(games_row_about(&g), "The category shown when Our64 starts"));
	CHECK(games_event(&g, PEV_OK, -1) == GACT_START);
	games_event(&g, PEV_UP, -1);
	CHECK(g.row == GAMES_RESUME && !strcmp(games_row_about(&g), "Saves where you stop and picks up there next time"));
	CHECK(games_event(&g, PEV_OK, -1) == GACT_RESUME_OFF); /* On: the caller asks before turning it off */
	g.auto_resume = 0;                                       /* confirmed */
	games_value(&g, GAMES_RESUME, v, sizeof(v));
	CHECK(!strcmp(v, "Off"));
	CHECK(games_event(&g, PEV_OK, -1) == GACT_RESUME_ON);  /* Off: on at once, nothing asked */
	pause_key k[6];
	CHECK(games_legend(&g, INPUT_PRO, k, 6) == 4 && !k[3].dim);
	games_open(&g, "SD card: /wiiu/our64/roms", 0, START_FAVORITES, 0);
	games_value(&g, GAMES_RESUME, v, sizeof(v));
	CHECK(!strcmp(v, "Off"));
	games_value(&g, GAMES_START, v, sizeof(v));
	CHECK(!strcmp(v, "Favorites"));
	int r[4];
	settings_main_rect(GAMES_START, r);
	const int t = games_hit(r[0] + 5, r[1] + 5);
	CHECK(t == GAMES_START && tap_games(&g, t) == GACT_NONE && tap_games(&g, t) == GACT_START);
}

/* Match changed ROMs (2026-11-15): under Fetch covers, off unless turned on, A switches it. */
static void match_changed_roms_row(void)
{
	games_ui g;
	games_open(&g, "SD card: /wiiu/our64/roms", 1, START_RECENT, 0);
	CHECK(!strcmp(games_row_name(GAMES_MATCH), "Match changed ROMs"));
	char v[64];
	games_value(&g, GAMES_MATCH, v, sizeof(v));
	CHECK(!strcmp(v, "Off"));
	games_event(&g, PEV_DOWN, -1);
	games_event(&g, PEV_DOWN, -1);
	CHECK(g.row == GAMES_MATCH && games_event(&g, PEV_OK, -1) == GACT_MATCH);
	CHECK(!strcmp(games_row_about(&g), "Hacks and translations get the original game's cover"));
	games_open(&g, "SD card: /wiiu/our64/roms", 1, START_RECENT, 1);
	games_value(&g, GAMES_MATCH, v, sizeof(v));
	CHECK(!strcmp(v, "On"));
}

static int tap_picture(picture_ui *p, int target)
{
	picture_event(p, PEV_TOUCH_DOWN, target);
	return picture_event(p, PEV_TOUCH_UP, target);
}

/* Resolution (2026-11-27, moved from Settings > Games): Settings > Picture's
 * fifth row, Native, 480p or 720p, applied with A (the caller asks before 720p). */
static void picture_resolution_row(void)
{
	picture_ui p;
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 1);
	CHECK(PIC_RES == PIC_SHADER + 1 && PIC_ROWS == 5 && !strcmp(picture_row_name(PIC_RES), "Resolution"));
	CHECK(picture_values(PIC_RES) == 3 && !picture_cycler(PIC_RES) && picture_in_use(&p, PIC_RES) == 1);
	CHECK(!strcmp(picture_value_name(PIC_RES, 0), "Native") && !strcmp(picture_value_name(PIC_RES, 1), "480p") &&
	      !strcmp(picture_value_name(PIC_RES, 2), "720p"));
	for (int i = 0; i < 6; i++)
		picture_event(&p, PEV_DOWN, -1);
	CHECK(p.row == PIC_RES); /* the last row */
	CHECK(!strcmp(picture_row_about(&p), "Native is the N64's own. 720p is sharper, but many games slow down"));
	CHECK(picture_event(&p, PEV_OK, -1) == PICT_NONE); /* 480p is in use */
	picture_event(&p, PEV_RIGHT, -1);
	CHECK(p.pick[PIC_RES] == 2 && picture_event(&p, PEV_OK, -1) == PICT_RES);
	picture_event(&p, PEV_UP, -1); /* a pick not applied is dropped */
	CHECK(p.pick[PIC_RES] == 1 && p.res == 1);
	picture_event(&p, PEV_DOWN, -1);
	picture_event(&p, PEV_LEFT, -1);
	picture_event(&p, PEV_LEFT, -1);
	CHECK(picture_event(&p, PEV_OK, -1) == PICT_RES);
	picture_applied(&p);
	CHECK(p.res == 0 && res_lines(p.res) == GAMEOPT_NATIVE);
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 720, 1);
	CHECK(p.res == 2);
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, GAMEOPT_NATIVE, 1);
	CHECK(p.res == 0);
	for (int pick = 0; pick < 3; pick++)
		CHECK(res_pick(res_lines(pick)) == pick);
	CHECK(res_lines(0) == GAMEOPT_NATIVE && res_lines(1) == 480 && res_lines(2) == 720 && res_pick(0) == 1);
	/* five rows in the room of four, apart; the line under them above the legend */
	int r[4], prev[4], under[4];
	for (int row = 1; row < PIC_ROWS; row++) {
		picture_row_rect(row - 1, prev);
		picture_row_rect(row, r);
		CHECK(r[1] >= prev[1] + prev[3]);
	}
	picture_row_rect(PIC_ROWS, under);
	CHECK(under[1] >= r[1] + r[3] && under[1] + 24 <= 420);
	/* each value inside its row; a tap on 720p selects it, the next applies */
	picture_value_rect(PIC_RES, 2, r);
	picture_row_rect(PIC_RES, under);
	CHECK(r[1] > under[1] && r[1] + r[3] < under[1] + under[3] && r[0] + r[2] <= under[0] + under[2]);
	picture_open(&p, MODE_BOTH, PICTURE_43, SHADER_OFF, 0, 480, 1);
	const int t = picture_hit(r[0] + 5, r[1] + 5);
	CHECK(t == PIC_RES * 8 + 3 && tap_picture(&p, t) == PICT_NONE && p.row == PIC_RES && p.pick[PIC_RES] == 2);
	CHECK(tap_picture(&p, t) == PICT_RES);
}

/* This Game's Settings (2026-11-27): Picture first, no Resolution row (it is on the Picture page). */
static void options_rows_without_resolution(void)
{
	options_ui o;
	char v[64];
	options_open(&o, 0, COVER_NONE, 1, 0, 0);
	CHECK(OPT_PICTURE == 0 && OPT_ROWS == 6 && options_rows(&o) == 6 && !strcmp(options_row_name(OPT_PICTURE), "Picture"));
	options_value(&o, OPT_PICTURE, v, sizeof(v));
	CHECK(!strcmp(v, "Default"));
	CHECK(o.row == OPT_PICTURE && options_event(&o, PEV_OK, -1) == OACT_PICTURE);
	CHECK(!strcmp(options_row_about(&o), "Settings > Picture for this game alone"));
	options_open(&o, 1, COVER_NONE, 1, 0, 0);
	options_value(&o, OPT_PICTURE, v, sizeof(v));
	CHECK(!strcmp(v, "Custom"));
	int r[4], prev[4], under[4];
	for (int row = 1; row < options_rows(&o); row++) {
		options_row_rect(&o, row - 1, prev);
		options_row_rect(&o, row, r);
		CHECK(r[1] >= prev[1] + prev[3]);
	}
	options_row_rect(&o, options_rows(&o), under);
	CHECK(under[1] >= r[1] + r[3] && under[1] + 24 <= 420);
	options_open(&o, 0, COVER_NONE, 0, 0, 1); /* from the pause menu: no Rename or Delete */
	CHECK(options_rows(&o) == 4);
}

/* This Game's Settings > Cheats (2026-12-16, cheats R19-R21): right after Fixes,
 * from Our ROMs and from the pause menu. */
static void options_cheats_row_after_fixes(void)
{
	static const char *const roms[] = { "Picture", "Fixes", "Cheats", "Cover", "Rename", "Delete" };
	options_ui o;
	options_open(&o, 0, COVER_NONE, 1, 0, 0);
	CHECK(OPT_CHEATS == OPT_FIXES + 1 && options_rows(&o) == 6);
	for (int row = 0; row < 6; row++)
		CHECK(!strcmp(options_row_name(row), roms[row]));
	options_open(&o, 0, COVER_NONE, 0, 0, 1); /* the pause menu: Picture, Fixes, Cheats, Cover */
	CHECK(options_rows(&o) == 4 && !strcmp(options_row_name(OPT_CHEATS), "Cheats") && !strcmp(options_row_name(3), "Cover"));
	o.row = OPT_FIXES;
	options_event(&o, PEV_DOWN, -1);
	CHECK(o.row == OPT_CHEATS);
	options_event(&o, PEV_DOWN, -1);
	options_event(&o, PEV_DOWN, -1);
	CHECK(o.row == OPT_COVER); /* the last row from the pause menu */
}

static void options_cheats_value_names_how_many_are_on(void)
{
	options_ui o;
	char v[64];
	options_open(&o, 0, COVER_NONE, 1, 0, 0); /* no counts given: none */
	options_value(&o, OPT_CHEATS, v, sizeof(v));
	CHECK(!strcmp(v, "None for this game"));
	options_cheats(&o, 7, 2);
	options_value(&o, OPT_CHEATS, v, sizeof(v));
	CHECK(!strcmp(v, "2 on"));
	options_cheats(&o, 7, 0); /* never "0 on" */
	options_value(&o, OPT_CHEATS, v, sizeof(v));
	CHECK(!strcmp(v, "Off"));
	options_cheats(&o, 0, 0);
	options_value(&o, OPT_CHEATS, v, sizeof(v));
	CHECK(!strcmp(v, "None for this game"));
	options_cheats(&o, 1, 1);
	options_value(&o, OPT_CHEATS, v, sizeof(v));
	CHECK(!strcmp(v, "1 on"));
	options_cheats(&o, 3, 2); /* B from Cheats: the caller gives the new counts */
	options_value(&o, OPT_CHEATS, v, sizeof(v));
	CHECK(!strcmp(v, "2 on"));
	options_value(&o, OPT_FIXES, v, sizeof(v)); /* its neighbours keep theirs */
	CHECK(!strcmp(v, "Auto"));
	options_value(&o, OPT_COVER, v, sizeof(v));
	CHECK(!strcmp(v, "None"));
}

static void options_cheats_row_opens_cheats(void)
{
	options_ui o;
	pause_key keys[6];
	for (int paused = 0; paused < 2; paused++)
		for (int listed = 0; listed < 2; listed++) { /* "None for this game" opens it too, not greyed */
			options_open(&o, 0, COVER_NONE, !paused, !paused, paused); /* on a USB drive too */
			options_cheats(&o, listed, 0);
			o.row = OPT_CHEATS;
			CHECK(!options_row_off(&o, OPT_CHEATS));
			int n = options_legend(&o, 0, keys, 6);
			CHECK(n == 4 && !strcmp(keys[3].label, "OK") && !keys[3].dim);
			CHECK(options_event(&o, PEV_OK, -1) == OACT_CHEATS);
			CHECK(!strcmp(options_row_about(&o), "GameShark codes for this game"));
		}
	options_open(&o, 0, COVER_NONE, 1, 0, 0); /* a tap selects it, a tap on it opens it */
	CHECK(options_event(&o, PEV_TOUCH_DOWN, OPT_CHEATS) == OACT_NONE && options_event(&o, PEV_TOUCH_UP, OPT_CHEATS) == OACT_NONE);
	CHECK(o.row == OPT_CHEATS);
	CHECK(options_event(&o, PEV_TOUCH_DOWN, OPT_CHEATS) == OACT_NONE && options_event(&o, PEV_TOUCH_UP, OPT_CHEATS) == OACT_CHEATS);
	int r[4];
	options_row_rect(&o, OPT_CHEATS, r);
	CHECK(options_hit(&o, r[0] + r[2] / 2, r[1] + r[3] / 2) == OPT_CHEATS);
}

/* Six rows from Our ROMs: each as tall as the next, none overlapping (a
 * selected row's frame grows 5 px), the about line between the last and the
 * legend bar (412). */
static void options_six_rows_fit_above_the_legend(void)
{
	options_ui o;
	int r[4], prev[4], next[4], under[4], first[4];
	options_open(&o, 0, COVER_NONE, 1, 0, 0);
	options_row_rect(&o, 0, first);
	CHECK(first[1] >= 120); /* under the game's name */
	for (int row = 1; row < options_rows(&o); row++) {
		options_row_rect(&o, row - 1, prev);
		options_row_rect(&o, row, r);
		CHECK(r[3] == first[3] && r[0] == first[0] && r[2] == first[2]);
		CHECK(r[1] >= prev[1] + prev[3] + 5);
	}
	options_row_rect(&o, options_rows(&o), under);
	CHECK(under[1] >= r[1] + r[3] + 5 && under[1] + 4 + 20 <= 412);
	for (int row = 0; row + 1 < options_rows(&o); row++) { /* a tap in the gap under a row is that row's */
		options_row_rect(&o, row, r);
		options_row_rect(&o, row + 1, next);
		for (int y = r[1] + r[3]; y < next[1]; y++)
			CHECK(options_hit(&o, r[0] + 10, y) == row);
		CHECK(options_hit(&o, r[0] + 10, next[1]) == row + 1);
	}
	options_open(&o, 0, COVER_NONE, 0, 0, 1); /* four from the pause menu: Settings' own rows */
	options_row_rect(&o, 0, r);
	CHECK(options_hit(&o, r[0] + 10, r[1] + r[3] + 2) == -1); /* their gaps as they were */
	options_row_rect(&o, 3, r);
	options_row_rect(&o, 4, under);
	CHECK(r[3] == 54 && under[1] >= r[1] + r[3] && under[1] + 24 <= 412);
}

/* This Game's Settings > Picture > Resolution: Default (Settings'), Native, 480p, 720p. */
static void gamepic_resolution_row(void)
{
	gamepic_ui g;
	gamepic_open(&g, -1, -1, -1, -1, GAMEOPT_DEFAULT, 1, 0);
	CHECK(GAMEPIC_ROWS == 5 && g.set[PIC_RES] == -1 && gamepic_lines(&g) == GAMEOPT_DEFAULT);
	CHECK(gamepic_columns(&g, PIC_RES) == 4 && !strcmp(gamepic_column_name(PIC_RES, 0), "Default") &&
	      !strcmp(gamepic_column_name(PIC_RES, 1), "Native") && !strcmp(gamepic_column_name(PIC_RES, 3), "720p"));
	for (int i = 0; i < 6; i++)
		gamepic_event(&g, PEV_DOWN, -1);
	CHECK(g.row == PIC_RES && gamepic_event(&g, PEV_OK, -1) == GPACT_NONE); /* Default is in use */
	gamepic_event(&g, PEV_RIGHT, -1);
	gamepic_event(&g, PEV_RIGHT, -1);
	gamepic_event(&g, PEV_RIGHT, -1);
	CHECK(gamepic_pick_lines(&g) == 720 && gamepic_event(&g, PEV_OK, -1) == GPACT_SET);
	gamepic_applied(&g);
	CHECK(gamepic_lines(&g) == 720 && g.set[PIC_RES] == 2);
	gamepic_open(&g, -1, -1, -1, -1, 480, 1, 0);
	CHECK(gamepic_lines(&g) == 480);
	gamepic_event(&g, PEV_UP, -1);
	for (int i = 0; i < 6; i++)
		gamepic_event(&g, PEV_DOWN, -1);
	gamepic_event(&g, PEV_LEFT, -1);
	gamepic_event(&g, PEV_LEFT, -1);
	CHECK(gamepic_pick_lines(&g) == GAMEOPT_DEFAULT && gamepic_event(&g, PEV_OK, -1) == GPACT_SET); /* Default clears it */
	gamepic_open(&g, -1, -1, -1, -1, GAMEOPT_NATIVE, 1, 0);
	CHECK(gamepic_lines(&g) == GAMEOPT_NATIVE);
	gamepic_open(&g, -1, -1, -1, -1, 999, 1, 0);
	CHECK(gamepic_lines(&g) == GAMEOPT_DEFAULT);
	/* the four columns fit in the row; a tap on 720p selects it */
	int r[4], row[4];
	gamepic_value_rect(PIC_RES, 3, r);
	picture_row_rect(PIC_RES, row);
	CHECK(r[0] + r[2] <= row[0] + row[2] && r[1] > row[1] && r[1] + r[3] < row[1] + row[3]);
	CHECK(gamepic_hit(&g, r[0] + 5, r[1] + 5) == PIC_RES * 8 + 4);
}

/* Shape's 4th column, "16:9 widescreen cheat" (2026-12-17): only on a game with a widescreen cheat. */
static void gamepic_wide_cheat_column(void)
{
	gamepic_ui g;
	int r[4], row[4];
	gamepic_open(&g, -1, -1, -1, -1, GAMEOPT_DEFAULT, 1, 0);
	CHECK(gamepic_columns(&g, PIC_SHAPE) == 3 && gamepic_columns(&g, PIC_RES) == 4 && gamepic_columns(&g, PIC_SPEED) == 3);
	gamepic_value_rect(PIC_SHAPE, 3, r);
	CHECK(gamepic_hit(&g, r[0] + 5, r[1] + 5) == PIC_SHAPE * 8); /* no column there: the row */
	gamepic_event(&g, PEV_DOWN, -1);
	for (int i = 0; i < 4; i++)
		gamepic_event(&g, PEV_RIGHT, -1);
	CHECK(g.row == PIC_SHAPE && g.pick[PIC_SHAPE] == 2);
	gamepic_open(&g, -1, GAMEOPT_SHAPE_CHEAT, -1, -1, GAMEOPT_DEFAULT, 1, 0); /* its list changed: read as Default */
	CHECK(g.set[PIC_SHAPE] == -1 && g.pick[PIC_SHAPE] == 0);

	gamepic_open(&g, -1, -1, -1, -1, GAMEOPT_DEFAULT, 1, 1);
	CHECK(gamepic_columns(&g, PIC_SHAPE) == 4 && gamepic_columns(&g, PIC_SCREEN) == picture_values(PIC_SCREEN) + 1 &&
	      gamepic_columns(&g, PIC_RES) == 4 && gamepic_columns(&g, PIC_SPEED) == 3);
	CHECK(!strcmp(gamepic_column_name(PIC_SHAPE, 3), "16:9 widescreen cheat") && !strcmp(gamepic_column_name(PIC_SHAPE, 2), "16:9 stretched"));
	picture_row_rect(PIC_SHAPE, row);
	CHECK(r[0] + r[2] <= row[0] + row[2] && r[1] > row[1] && r[1] + r[3] < row[1] + row[3]);
	CHECK(gamepic_hit(&g, r[0] + 5, r[1] + 5) == PIC_SHAPE * 8 + 4);
	gamepic_event(&g, PEV_DOWN, -1);
	for (int i = 0; i < 4; i++)
		gamepic_event(&g, PEV_RIGHT, -1);
	CHECK(g.row == PIC_SHAPE && g.pick[PIC_SHAPE] == 3 && gamepic_event(&g, PEV_OK, -1) == GPACT_SET);
	gamepic_applied(&g);
	CHECK(g.set[PIC_SHAPE] == GAMEOPT_SHAPE_CHEAT && gamepic_event(&g, PEV_OK, -1) == GPACT_NONE);
	/* a tap on it and A: GPACT_SET with pick 3 */
	gamepic_open(&g, -1, PICTURE_WIDE, -1, -1, GAMEOPT_DEFAULT, 1, 1);
	const int t = gamepic_hit(&g, r[0] + 5, r[1] + 5);
	CHECK(gamepic_event(&g, PEV_TOUCH_DOWN, t) == GPACT_NONE && gamepic_event(&g, PEV_TOUCH_UP, t) == GPACT_NONE);
	CHECK(g.row == PIC_SHAPE && g.pick[PIC_SHAPE] == 3 && gamepic_event(&g, PEV_OK, -1) == GPACT_SET);
	gamepic_open(&g, -1, GAMEOPT_SHAPE_CHEAT, -1, -1, GAMEOPT_DEFAULT, 1, 1); /* set: in use */
	CHECK(g.set[PIC_SHAPE] == GAMEOPT_SHAPE_CHEAT && g.pick[PIC_SHAPE] == 3);
}

static void start_on_picks_all_recent_or_favorites(void)
{
	start_ui s;
	start_open(&s, START_RECENT);
	CHECK(s.row == START_RECENT && s.in_use == START_RECENT); /* opens on the one in use */
	CHECK(START_ALL == 0 && START_RECENT == 1 && START_FAVORITES == 2);
	CHECK(start_event(&s, PEV_LEFT, -1) == STACT_NONE && s.row == START_RECENT); /* rows, no arrows */
	start_event(&s, PEV_UP, -1);
	start_event(&s, PEV_UP, -1);
	CHECK(s.row == START_ALL);
	start_event(&s, PEV_DOWN, -1);
	start_event(&s, PEV_DOWN, -1);
	start_event(&s, PEV_DOWN, -1);
	CHECK(s.row == START_FAVORITES);
	CHECK(start_event(&s, PEV_OK, -1) == STACT_PICK && s.row == START_FAVORITES);
	CHECK(start_event(&s, PEV_BACK, -1) == STACT_BACK && start_event(&s, PEV_HOME, -1) == STACT_HOME);
	int r[4];
	settings_row_rect(START_ALL, r);
	const int t = start_hit(r[0] + 5, r[1] + 5);
	CHECK(t == START_ALL && start_hit(5, 5) == -1);
	start_event(&s, PEV_TOUCH_DOWN, t);
	CHECK(start_event(&s, PEV_TOUCH_UP, t) == STACT_NONE && s.row == START_ALL); /* a tap selects */
	start_event(&s, PEV_TOUCH_DOWN, t);
	CHECK(start_event(&s, PEV_TOUCH_UP, t) == STACT_PICK);                     /* a tap on the selected picks */
	pause_key k[6];
	int n = start_legend(&s, INPUT_PRO, k, 6);
	CHECK(n == 4 && k[0].glyph == GLYPH_HOME && !strcmp(k[3].label, "OK"));
	start_open(&s, 7); /* a bad value: Recent */
	CHECK(s.row == START_RECENT);
}

/* ---- Settings > Games > ROM folder (2026-11-04) ---- */

static void browser_opens_drives_then_folders_and_uses_one(void)
{
	static browse_ui b;
	browse_open(&b);
	browse_add(&b, "SD card", "sd:/", 0);
	browse_add(&b, "USB GAMES", "usb1p1:/", 0);
	browse_add(&b, "USB drive 2: no FAT32 or exFAT partition", "", 1); /* shown, greyed */
	CHECK(b.depth == 0 && b.count == 3 && browse_rows(&b) == 3);    /* no Use row on the drive list */
	browse_event(&b, PEV_DOWN, -1);
	browse_event(&b, PEV_DOWN, -1);
	CHECK(b.row == 2 && browse_event(&b, PEV_OK, -1) == BACT_NONE);  /* greyed */
	browse_event(&b, PEV_UP, -1);
	CHECK(browse_event(&b, PEV_OK, -1) == BACT_OPEN && !strcmp(b.path, "usb1p1:/"));
	/* the caller lists usb1p1:/ */
	browse_entered(&b, 4);                 /* 4 ROMs right in this folder */
	browse_add(&b, "Games", "usb1p1:/Games", 0);
	CHECK(b.depth == 1 && b.row == 0 && browse_rows(&b) == 2); /* Use this folder, then Games */
	char v[32];
	browse_row_value(&b, 0, v, sizeof(v));
	CHECK(!strcmp(browse_row_name(&b, 0), "Use this folder") && !strcmp(v, "4 games"));
	browse_event(&b, PEV_DOWN, -1);
	CHECK(browse_event(&b, PEV_OK, -1) == BACT_OPEN && !strcmp(b.path, "usb1p1:/Games"));
	browse_entered(&b, 0);
	CHECK(b.depth == 2);
	CHECK(!strcmp(browse_title(&b), "USB GAMES: /Games")); /* a full path, as Settings > Games shows it */
	CHECK(browse_event(&b, PEV_OK, -1) == BACT_USE && !strcmp(b.path, "usb1p1:/Games"));
	CHECK(browse_event(&b, PEV_BACK, -1) == BACT_UP && !strcmp(b.path, "usb1p1:/") && b.depth == 1);
	browse_entered(&b, 4);
	browse_add(&b, "Games", "usb1p1:/Games", 0);
	CHECK(b.row == 1); /* back on the folder it came out of */
	CHECK(browse_event(&b, PEV_BACK, -1) == BACT_UP && b.depth == 0 && !strcmp(b.path, ""));
	CHECK(browse_event(&b, PEV_BACK, -1) == BACT_BACK);
}

static void browser_scrolls_long_lists(void)
{
	static browse_ui b;
	browse_open(&b);
	b.depth = 1;
	snprintf(b.path, sizeof(b.path), "sd:/");
	browse_entered(&b, 0);
	char name[16], path[32];
	for (int i = 0; i < 30; i++) {
		snprintf(name, sizeof(name), "Folder %02d", i);
		snprintf(path, sizeof(path), "sd:/Folder %02d", i);
		browse_add(&b, name, path, 0);
	}
	for (int i = 0; i < 20; i++)
		browse_event(&b, PEV_DOWN, -1);
	CHECK(b.row == 20 && b.top <= 20 && b.top + BROWSE_SHOWN > 20);
	int r[4];
	browse_row_rect(0, r);
	CHECK(browse_hit(&b, r[0] + 3, r[1] + 3) == b.top); /* the first row on screen */
}

static void browser_titles_values_and_legend(void)
{
	static browse_ui b;
	browse_open(&b);
	CHECK(!strcmp(browse_title(&b), "Choose a drive"));
	browse_add(&b, "SD card", "sd:/", 0);
	browse_add(&b, "USB drive 2: no FAT32 or exFAT partition", "", 1);
	pause_key k[6];
	int n = browse_legend(&b, INPUT_PRO, k, 6);
	CHECK(n == 4 && !strcmp(k[1].label, "Back") && !strcmp(k[3].label, "OK") && !k[3].dim);
	browse_event(&b, PEV_DOWN, -1);
	n = browse_legend(&b, INPUT_PRO, k, 6);
	CHECK(k[3].dim); /* a greyed row */
	browse_event(&b, PEV_UP, -1);
	CHECK(browse_event(&b, PEV_OK, -1) == BACT_OPEN);
	browse_entered(&b, 1);
	CHECK(!strcmp(browse_title(&b), "SD card: /"));
	n = browse_legend(&b, INPUT_PRO, k, 6);
	CHECK(!strcmp(k[1].label, "Up"));
	char v[32];
	browse_row_value(&b, 0, v, sizeof(v));
	CHECK(!strcmp(v, "1 game"));
	browse_add(&b, "wiiu", "sd:/wiiu", 0);
	browse_row_value(&b, 1, v, sizeof(v));
	CHECK(!strcmp(v, "") && !strcmp(browse_row_name(&b, 1), "wiiu"));
	browse_event(&b, PEV_DOWN, -1);
	browse_event(&b, PEV_OK, -1);
	browse_entered(&b, 0);
	browse_row_value(&b, 0, v, sizeof(v));
	CHECK(!strcmp(v, "No games"));
	browse_add(&b, "our64", "sd:/wiiu/our64", 0);
	browse_event(&b, PEV_DOWN, -1);
	browse_event(&b, PEV_OK, -1);
	browse_entered(&b, 0);
	browse_add(&b, "roms", "sd:/wiiu/our64/roms", 0);
	browse_event(&b, PEV_DOWN, -1);
	browse_event(&b, PEV_OK, -1);
	browse_entered(&b, 12);
	CHECK(!strcmp(browse_title(&b), "SD card: /wiiu/our64/roms"));
}

/* A folder that couldn't be opened: Use this folder is greyed, with no count. */
static void browser_greys_use_for_a_folder_it_couldnt_open(void)
{
	static browse_ui b;
	browse_open(&b);
	browse_add(&b, "SD card", "sd:/", 0);
	CHECK(browse_event(&b, PEV_OK, -1) == BACT_OPEN);
	browse_entered(&b, -1);
	char v[32];
	browse_row_value(&b, 0, v, sizeof(v));
	CHECK(browse_row_off(&b, 0) && !strcmp(v, "") && !strcmp(browse_row_name(&b, 0), "Use this folder"));
	CHECK(browse_event(&b, PEV_OK, -1) == BACT_NONE);
	pause_key k[6];
	browse_legend(&b, INPUT_PRO, k, 6);
	CHECK(k[3].dim);
	CHECK(browse_event(&b, PEV_BACK, -1) == BACT_UP); /* B still goes up */
	browse_entered(&b, 0);                           /* a folder it could open, even empty: usable */
	CHECK(browse_event(&b, PEV_OK, -1) == BACT_NONE); /* the drive list has no Use row */
	browse_add(&b, "SD card", "sd:/", 0);
	CHECK(browse_event(&b, PEV_OK, -1) == BACT_OPEN);
	browse_entered(&b, 0);
	CHECK(!browse_row_off(&b, 0) && browse_event(&b, PEV_OK, -1) == BACT_USE);
}

static void browser_taps_select_then_open(void)
{
	static browse_ui b;
	browse_open(&b);
	browse_add(&b, "SD card", "sd:/", 0);
	browse_add(&b, "USB GAMES", "usb1p1:/", 0);
	int r[4];
	browse_row_rect(1, r);
	const int t = browse_hit(&b, r[0] + 3, r[1] + 3);
	CHECK(t == 1);
	browse_row_rect(2, r);
	CHECK(browse_hit(&b, r[0] + 3, r[1] + 3) == -1); /* no row there */
	browse_event(&b, PEV_TOUCH_DOWN, t);
	CHECK(browse_event(&b, PEV_TOUCH_UP, t) == BACT_NONE && b.row == 1);
	browse_event(&b, PEV_TOUCH_DOWN, t);
	CHECK(browse_event(&b, PEV_TOUCH_UP, t) == BACT_OPEN && !strcmp(b.path, "usb1p1:/"));
}

#define RUN(fn) do { g_run++; int before = g_failed; fn(); if (g_failed == before) printf("  ok   %s\n", #fn); } while (0)

int main(void)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	RUN(settings_rows_are_five_pages);
	RUN(settings_update_row_says_a_version_was_found);
	RUN(update_page_checks_then_offers_the_version);
	RUN(update_page_is_off_while_a_game_is_loaded);
	RUN(update_page_shaders_ask_first_and_grey_without_new_ones);
	RUN(update_page_shaders_alone);
	RUN(release_notes_scroll_between_their_ends);
	RUN(update_screen_stops_until_the_app_is_put_in_place);
	RUN(settings_leads_to_controllers_and_back);
	RUN(settings_taps);
	RUN(picture_applies_what_left_right_picked);
	RUN(shader_steps_one_value_at_a_time_and_stops_at_the_ends);
	RUN(filter_line_says_what_each_filter_is);
	RUN(filters_can_be_chosen_in_gamepad_only_mode);
	RUN(gamepad_only_is_skipped_without_a_gamepad_on_picture);
	RUN(leaving_a_picture_row_drops_its_unapplied_pick);
	RUN(picture_taps_and_the_cycler_arrows);
	RUN(a_tap_on_the_shader_value_selects_then_applies);
	RUN(controllers_cards_then_actions);
	RUN(an_empty_port_has_no_buttons_to_edit);
	RUN(a_on_a_card_goes_to_its_actions);
	RUN(change_order_takes_each_controller_once);
	RUN(opens_on_the_list_with_the_buttons_in_use);
	RUN(theme_page_applies_colors_and_layout);
	RUN(a_captures_y_adds_x_clears_each_written_at_once);
	RUN(change_swaps_and_add_shares);
	RUN(a_write_that_fails_puts_the_buttons_back);
	RUN(a_capture_gives_up_after_five_seconds);
	RUN(tabs_and_the_first_change_makes_the_profile);
	RUN(reset_then_undo_on_all_games);
	RUN(reset_on_the_game_tab_removes_its_profile);
	RUN(stick_values_step_and_stop);
	RUN(the_list_scrolls_to_keep_the_selection_shown);
	RUN(the_legend_follows_the_row_and_the_controller);
	RUN(gameshark_row_sits_before_dead_zone);
	RUN(gameshark_capture_takes_the_button_off_n64_inputs);
	RUN(gameshark_button_captured_on_an_n64_row_leaves_it);
	RUN(gameshark_free_buttons_line);
	RUN(gameshark_profile_uses_the_default_until_it_owns_one);
	RUN(gameshark_inherited_never_shares_a_profile_input);
	RUN(each_controller_has_its_buttons_for_the_actions);
	RUN(taps_select_a_row_then_change_it_and_switch_tabs_at_once);
	RUN(games_rows_and_fetch_progress);
	RUN(fetch_covers_is_always_available);
	RUN(games_legend_and_lines_while_fetching);
	RUN(games_taps_select_then_act);
	RUN(auto_resume_and_start_on_rows);
	RUN(match_changed_roms_row);
	RUN(picture_resolution_row);
	RUN(options_rows_without_resolution);
	RUN(options_cheats_row_after_fixes);
	RUN(options_cheats_value_names_how_many_are_on);
	RUN(options_cheats_row_opens_cheats);
	RUN(options_six_rows_fit_above_the_legend);
	RUN(gamepic_resolution_row);
	RUN(gamepic_wide_cheat_column);
	RUN(start_on_picks_all_recent_or_favorites);
	RUN(browser_opens_drives_then_folders_and_uses_one);
	RUN(browser_scrolls_long_lists);
	RUN(browser_titles_values_and_legend);
	RUN(browser_greys_use_for_a_folder_it_couldnt_open);
	RUN(browser_taps_select_then_open);
	printf("%d of %d failed\n", g_failed, g_run);
	return g_failed != 0;
}
