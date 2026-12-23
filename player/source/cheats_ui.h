/* Our64 player: the Cheats page, its list at the left and its panel at the
 * right (layout B, docs/plans/2026-12-16-cheats-rework-design.md; ux/flows/cheats,
 * screens cheats and variant; build rules R1-R46, in
 * docs/ux/requirements/2026-12-16-cheats.md): what is selected,
 * what each press does, where rows are for touch, and every word on them.
 * Plain C, so tests/ runs it on the PC. It owns no data and touches no file
 * and no memory: drawing is ui_draw.cpp's, the files and the running game
 * the caller's.
 *
 * The caller keeps the data:
 * - the cheat_list and the cheat_state array (s[i] for list->c[i]) it passes
 *   are read, never written: the state shown is always the caller's. An
 *   action (CUA_) says what to change (c->act); the caller writes it
 *   (cheatstate_set and config/cheats.txt, or the player's file), changes its
 *   array only when the write worked, and reports back with cheats_ui_done.
 *   So a failed write leaves the cheat as it was by itself; the page adds
 *   the red line.
 * - Delete: after CUA_DELETE the caller removes the cheat's lines from the
 *   player's file and reads the list again (a later cheat of the same name
 *   loses its " (2)": the caller moves its on/off entry), then
 *   cheats_ui_refresh(c, list, state, c->act.cheat): the row after the
 *   deleted one sits at that index and is selected. Always cheats_ui_done
 *   first (CUF_OK, or CUF_CODES when the write failed and the row stays),
 *   then any refresh: a refresh clears the action's line.
 * - The row last used for this game this session is the caller's to keep
 *   (c->row when the page closes) and to pass back at the next open.
 * - gs_set may change while the page is up (a controller connected): the
 *   caller passes it with cheats_ui_status.
 *
 * Rows: the cheats in list order (bundled, then the player's),
 * in a game and from Our ROMs alike. Up/down wrap;
 * CHEATS_SHOWN rows are in view. Each row gives its name and its tag apart
 * (cheats_ui_row), so drawing cuts a long name and never the tag (R26).
 *
 * The panel at the right (cheats_ui_panel) holds the selected row's full
 * name, the cheat's note, and its line; under them, for a cheat with choices,
 * those choices (c->pick). The page has no line under the list.
 *
 * The line (cheats_ui_line), the first that applies:
 * the red SD card line; "Can't read line N of your file"; "Set a GameShark
 * button: ..." or "Takes effect after Reset game"; "What it changed
 * stays ..."; on the last row the path of the
 * player's file. The note is the panel's own, never the line. The red line
 * and the lines an action made belong to the row they were made on: they go
 * when the selection moves, and at the next A. The widescreen cheat (wide)
 * turned off mid-game, or from Our ROMs for a game that will resume: none
 * when it has restore codes (the game's own come back at the next VI, or
 * the resume's), "Takes effect after Reset game" when it has none
 * (cheats_wide_off_reset), never "What it changed stays". A saved variant not among the panel's choices (a stale config/
 * entry, or a choice named Off, left out) reads by its name in the list and
 * has no ring in the panel. A plain-"On" cheat (cheats_ui_plain_var) reads On
 * only when on with its On variant, else Off, and switches with A: it has no
 * choices in the panel.
 *
 * The panel's choices (c->pick, a variant_ui) are their own list here, not
 * setup.h's choice_ui: Off, then up to CHEATS_VARIANTS_MAX choices
 * (cheats_ui_choices: never a second Off), more than choice_ui's CHOICES_MAX.
 * They are the selected row's: c->pick.count is 0 when it has none (a plain
 * cheat, a plain-"On" one, one with a bad line).
 * CHEATS_CHOICES_SHOWN are in view, bottom-aligned in the panel.
 * - A, or D-pad right, on a cheat with choices puts the selection in them
 *   (c->screen CUS_VARIANT), on the saved one, else the first; the list's row
 *   stays selected. Up/down move, no wrap (as choice_ui). A sets the one
 *   focused (CUA_VARIANT; nothing for the one in use, or Off for an Off
 *   cheat) and goes back to the list on the same row; B and D-pad left go back
 *   with nothing changed.
 * - Touch: a tap on a choice (cheats_ui_hit's CHEATS_HIT_CHOICE + k) sets it
 *   at once, from the list or from the choices, the selection staying on the
 *   list's row; a tap on a list row while in the choices goes back to the list
 *   and selects that row. Taps are down and up on the same target.
 * - On the list the choices show the saved one in view; they have no focus.
 *
 * The delete confirm (CUS_ASK) is pause.h's two-button question:
 * exit_ask_event's keys, pause_button_rect's places, HOME and exit_ask_legend's
 * legend without its D-pad entry; a tap selects a button and a tap on the
 * selected one acts (R4), as pause's own. HOME closes the choices and the
 * confirm, nothing changed, and is CUA_HOME.
 *
 * The legend has no D-pad entry: Wii U Menu, Back, Delete (Y, minus on a Wii
 * Remote) on the player's cheats, A naming what it does; in the choices Wii U
 * Menu, "Back to the list" and OK.
 *
 * Function names are cheats_ui_ and variant_, so none meets
 * cheats.h's cheats_. */
#ifndef OUR64_CHEATS_UI_H
#define OUR64_CHEATS_UI_H
#include <stdint.h>
#include "cheats.h"
#include "pause.h"
#ifdef __cplusplus
extern "C" {
#endif

#define CHEATS_SHOWN 7           /* list rows on screen at once */
#define CHEATS_CHOICES_SHOWN 4   /* the panel's choices on screen at once */
#define CHEATS_VARIANTS_MAX 140  /* the panel's choices: Off and at most this many variants */
#define CHEATS_HIT_CHOICE 0x40000000 /* cheats_ui_hit: CHEATS_HIT_CHOICE + k, the panel's choice row k (0 Off) */
#define CHEATS_NAME_MAX 96       /* cheats_ui_row's name: cheat.name's size */
#define CHEATS_NOTE_MAX 256      /* cheats_ui_panel's note: cheat.note's size */
#define CHEATS_TAG_MAX 40        /* its tag: "(GameShark button) (at game start)" and the NUL */
#define CHEATS_VALUE_MAX 48      /* its value: a variant's name (cheat_variant.name) */
#define CHEATS_ASK_MAX 104       /* cheats_ui_ask's out: "Delete ", a 95-byte name, "?" and the NUL */
#define CHEATS_LINE_MAX 512      /* cheats_ui_line's out: the longer lead (37), a full dir (191), a 255-byte file name and ".txt": 487 and the NUL */

enum { CUS_LIST, CUS_ASK, CUS_VARIANT };
/* What the caller must do. TOGGLE: act.cheat to act.on (a cheat without
 * variants). VARIANT: act.cheat to act.on with variant act.var (on 0: Off
 * from the panel's choices; var is the variant it had, so it stays the saved one).
 * DELETE: act.cheat, a player's, after the confirm. */
enum { CUA_NONE, CUA_BACK, CUA_HOME, CUA_TOGGLE, CUA_VARIANT, CUA_DELETE };
/* cheats_ui_done's result. CONFIG: a config/ write failed (OUR-0203). CODES:
 * the player's file could not be written (OUR-0207). FULL: cheatstate_set
 * returned -1: the on/off table is full (512 cheats on across all games),
 * or the ROM file name can't be a line's name. */
enum { CUF_OK, CUF_CONFIG, CUF_CODES, CUF_FULL };
/* cheats_ui_line's kinds, in the order they win. */
enum { CUL_NONE, CUL_RED, CUL_BAD_LINE, CUL_SET_GS, CUL_RESET, CUL_STAYS, CUL_PATH, CUL_EMPTY };

typedef struct {
	const cheat_list *list;  /* the game's cheats */
	const cheat_state *state; /* the caller's array, state[i] for list->c[i] */
	const char *file;        /* the ROM file name ("Mario Kart 64 (USA).z64") */
	const char *codes_dir;   /* where the player's file is, "/" at the end; NULL: "sd:/wiiu/our64/cheats/" */
	int paused;              /* opened in a game (pause menu, This Game's Settings) */
	int gs_set;              /* a connected controller has a GameShark button in the mapping in use */
	int resumes;             /* from Our ROMs, for a game that will resume from its autosave */
	int row;                 /* the row last used for this game this session, -1 none */
} cheats_ui_from;

typedef struct { int cheat, on, var; } cheats_ui_act;

typedef struct {
	const cheat_list *list;
	const cheat_state *state; /* the caller's array: the ring follows it */
	int cheat;               /* the cheat whose choices these are, -1 none */
	int count;               /* rows: Off, then map's choices (at most CHEATS_VARIANTS_MAX); 0 none */
	int map[CHEATS_VARIANTS_MAX]; /* row r > 0 is variant map[r - 1] (cheats_ui_choices) */
	int row;                 /* the focused choice in CUS_VARIANT; on the list, the saved one (else the first) */
	int top;                 /* the first in view (CHEATS_CHOICES_SHOWN at most) */
} variant_ui;

typedef struct {
	const cheat_list *list;
	const cheat_state *state;
	char file[256];
	char dir[192];
	int paused, gs_set, resumes;
	int screen;              /* CUS_ */
	int row, top;
	int touched;             /* cheats_ui_hit's target a touch began on, -1 none */
	int focus;               /* the confirm: 0 Cancel (where it opens), 1 Delete */
	int refused;             /* A that does nothing (a bad line, an empty list), counted: the row may flash it */
	cheats_ui_act act;       /* the last action's cheat and what it asks */
	int act_kind;            /* CUA_ waiting for cheats_ui_done, CUA_NONE */
	int was_on, was_var;     /* that cheat before the action */
	int fail;                /* CUF_ of the red line, CUF_OK none */
	int said;                /* CUL_RESET or CUL_STAYS: a line an action made, CUL_NONE;
	                          * it and fail are the selected row's: any change of row clears both */
	variant_ui pick;         /* the panel's choices, the selected row's */
} cheats_ui;

void cheats_ui_open(cheats_ui *c, const cheats_ui_from *f);
/* The list was read again (after Delete, or a change on the SD card): the
 * page shows it with select_row selected (the last row when past it), the
 * red line and any action's line gone. */
void cheats_ui_refresh(cheats_ui *c, const cheat_list *list, const cheat_state *state, int select_row);
/* What the caller learns while the page is up (a controller connected). */
void cheats_ui_status(cheats_ui *c, int gs_set);
int  cheats_ui_rows(const cheats_ui *c);
/* target: for touches, cheats_ui_hit at the touch, -1 none. A tap selects; a
 * tap on the selected row is A (on release, on the same row). */
int  cheats_ui_event(cheats_ui *c, int event, int target);
/* After CUA_TOGGLE, CUA_VARIANT or CUA_DELETE: fail CUF_; before any refresh. */
void cheats_ui_done(cheats_ui *c, int fail);

/* ---- words ---- */
#define CHEATS_WARNING "Warning: Cheats can crash the game or corrupt its saves"
const char *cheats_ui_warning(void);     /* the line beside the headline, in every state */
/* Row row: its name ("No Damage: Player 1"), its tag
 * ("(GameShark button)", "(at game start)", "" none) and its value at the
 * right ("On", "Off", "5 Laps", ""). Any out may be NULL;
 * CHEATS_NAME_MAX, CHEATS_TAG_MAX and CHEATS_VALUE_MAX bytes hold them whole. */
void cheats_ui_row(const cheats_ui *c, int row, char *name, unsigned name_size, char *tag, unsigned tag_size,
                   char *value, unsigned value_size);
/* The line for the selected row: its CUL_ kind (CUL_RED is
 * drawn red), its words in out ("" for CUL_NONE). wrap_at: for the path
 * lines (CUL_PATH, CUL_EMPTY), the byte where the path starts, where drawing
 * breaks the line when it is too long, so the file name is never cut (R35);
 * 0 for the others. wrap_at may be NULL. */
int  cheats_ui_line(const cheats_ui *c, char *out, unsigned size, int *wrap_at);
/* The panel's words for the selected row, in every state: title its full
 * name ("" on an empty list), note the cheat's note
 * (its cd line, "" none), line and *line_kind cheats_ui_line's.
 * wrap_at: as cheats_ui_line's, where the path starts in line (CUL_PATH,
 * CUL_EMPTY), so the panel breaks the line there and never cuts the file name
 * (R35); 0 for the others. Any out may be NULL; CHEATS_NAME_MAX,
 * CHEATS_NOTE_MAX and CHEATS_LINE_MAX bytes hold them whole. */
void cheats_ui_panel(const cheats_ui *c, char *title, unsigned title_size, char *note, unsigned note_size,
                     char *line, unsigned line_size, int *line_kind, int *wrap_at);
/* The confirm's question, "Delete Moon Jump?" (CHEATS_ASK_MAX bytes hold it); its buttons are Cancel and "Delete". */
void cheats_ui_ask(const cheats_ui *c, char *out, unsigned size);
#define CHEATS_DELETE_BUTTON "Delete"

/* ---- layout, on the 854x480 canvas (layout B) ----
 * List rows x 40, 450 wide, 44 high, 4 px apart, CHEATS_SHOWN from y 80 (the
 * last ends at y 412, the legend's bar); its scroll bar x 498, 6 wide, y 80-412;
 * the panel x 516, y 80, 298 by 332; its choices x 532, 266 wide, 40 high,
 * 6 px apart, the last ending at y 398. */
void cheats_ui_row_rect(int shown, int r[4]);  /* the shown-th list row on screen */
void cheats_ui_scrollbar_rect(int r[4]);     /* the list's scroll bar: x 498, 6 wide, y 80-412 */
void cheats_ui_panel_rect(int r[4]);
/* The shown-th choice row in view when count_shown (1 to CHEATS_CHOICES_SHOWN) are. */
void cheats_ui_choice_rect(int shown, int count_shown, int r[4]);
/* The list's row; CHEATS_HIT_CHOICE + k for the panel's choice row k while
 * the selected row's choices are shown; the confirm's button; -1. */
int  cheats_ui_hit(const cheats_ui *c, int x, int y);
int  cheats_ui_legend(const cheats_ui *c, int type, pause_key *keys, int max);

/* ---- a cheat's choices ----
 * The choices the page shows for cheat (l->c[cheat]): map gets their indices
 * into its variants (0-based from var0), in list order, at most max; returns
 * their count. A variant named "Off" (spaces at either end ignored, any case)
 * is left out, since the panel's choices have their own Off, unless that would leave none.
 * map NULL: the count only. 0 for a cheat without variants or not in l. */
int  cheats_ui_choices(const cheat_list *l, int cheat, int *map, int max);
/* A cheat whose choices shown are exactly one, named "On" (as above): that
 * variant's index; else -1. Such a cheat is a plain cheat on the page: it
 * reads On only when on with this variant (else Off), A switches it with
 * CUA_VARIANT (on = !(on with this variant), var = this index), and it has no
 * choices in the panel. */
int  cheats_ui_plain_var(const cheat_list *l, int cheat);

/* ---- the panel's choices (c->pick) ---- */
const char *variant_name(const variant_ui *v, int row);  /* "Off", "5 Laps" */
int  variant_ring(const variant_ui *v, int row);         /* 1: the filled ring */

#ifdef __cplusplus
}
#endif
#endif
