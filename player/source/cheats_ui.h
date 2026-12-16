/* Our64 player: the Cheats page and its variant picker (ux/flows/cheats,
 * screens cheats and variant; build rules R1-R46 in OurConsoles
 * apps/our64/docs/ux/requirements/2026-12-16-cheats.md): what is selected,
 * what each press does, where rows are for touch, and every word on them.
 * Plain C, so tests/ runs it on the PC. It owns no data and touches no file
 * and no memory: drawing is ui_draw.cpp's, the files and the running game
 * the caller's.
 *
 * The caller keeps the data (settled for the cheats plan's Task 9):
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
 * - Make a code (Task 10) saved a new cheat: the caller reads the list again
 *   and calls cheats_ui_added with its row ("Added to your codes").
 * - The row last used for this game this session is the caller's to keep
 *   (c->row when the page closes) and to pass back at the next open.
 * - gs_set, search_open and matches may change while the page is up (a
 *   controller connected): the caller passes them with cheats_ui_status.
 *
 * Rows: the cheats in list order (bundled, then the player's), then
 * "Find a new code..." only when paused (opened in a game). Up/down wrap.
 * Each row gives its name and its tag apart (cheats_ui_row), so drawing cuts
 * a long name and never the tag (R26).
 *
 * The one line under the list (cheats_ui_line), the first that applies:
 * the red SD card line; "Can't read line N of your file"; "Set a GameShark
 * button: ..." or "Takes effect after Reset game"; "What it changed
 * stays ..." or "Added to your codes"; the cheat's note; on the last row the
 * path of the player's file. The red line and the lines an action made
 * belong to the row they were made on: they go when the selection moves, and
 * at the next A. A saved variant past the picker's rows (a stale config/
 * entry) reads by its name in the list and has no ring in the picker.
 *
 * The variant picker (cheats_ui.screen CUS_VARIANT) is its own list here, not
 * setup.h's choice_ui: up to CHEATS_VARIANTS_MAX variants and Off, more than
 * choice_ui's CHOICES_MAX. It does not wrap (as choice_ui). The delete
 * confirm (CUS_ASK) is pause.h's two-button question: exit_ask_event's keys,
 * pause_button_rect's places, HOME and exit_ask_legend's legend; a tap
 * selects a button and a tap on the selected one acts (R4), as pause's own.
 * HOME closes the picker and the confirm, nothing changed, and is CUA_HOME.
 *
 * Function names are cheats_ui_ and variant_, so none meets cheats.h's
 * cheats_. */
#ifndef OUR64_CHEATS_UI_H
#define OUR64_CHEATS_UI_H
#include <stdint.h>
#include "cheats.h"
#include "pause.h"
#ifdef __cplusplus
extern "C" {
#endif

#define CHEATS_SHOWN 4           /* rows on screen at once, the cheats' and the picker's */
#define CHEATS_VARIANTS_MAX 140  /* a picker shows Off and at most this many variants */
#define CHEATS_NAME_MAX 96       /* cheats_ui_row's name: cheat.name's size */
#define CHEATS_TAG_MAX 40        /* its tag: "(GameShark button) (at game start)" and the NUL */
#define CHEATS_VALUE_MAX 48      /* its value: a variant's name (cheat_variant.name) or "4,294,967,295 matches" */
#define CHEATS_ASK_MAX 104       /* cheats_ui_ask's out: "Delete ", a 95-byte name, "?" and the NUL */
#define CHEATS_LINE_MAX 512      /* cheats_ui_line's out: the longer lead (37), a full dir (191), a 255-byte file name and ".txt": 487 and the NUL */

enum { CUS_LIST, CUS_ASK, CUS_VARIANT };
/* What the caller must do. TOGGLE: act.cheat to act.on (a cheat without
 * variants). VARIANT: act.cheat to act.on with variant act.var (on 0: Off
 * from the picker; var is the variant it had, so it stays the saved one).
 * DELETE: act.cheat, a player's, after the confirm. FIND: open Find a code. */
enum { CUA_NONE, CUA_BACK, CUA_HOME, CUA_TOGGLE, CUA_VARIANT, CUA_DELETE, CUA_FIND };
/* cheats_ui_done's result. CONFIG: a config/ write failed (OUR-0203). CODES:
 * the player's file could not be written (OUR-0207). FULL: cheatstate_set
 * returned -1, the on/off table is full (512 cheats on across all games). */
enum { CUF_OK, CUF_CONFIG, CUF_CODES, CUF_FULL };
/* cheats_ui_line's kinds, in the order they win. */
enum { CUL_NONE, CUL_RED, CUL_BAD_LINE, CUL_SET_GS, CUL_RESET, CUL_STAYS, CUL_ADDED, CUL_NOTE, CUL_PATH, CUL_EMPTY };

typedef struct {
	const cheat_list *list;  /* the game's cheats */
	const cheat_state *state; /* the caller's array, state[i] for list->c[i] */
	const char *file;        /* the ROM file name ("Mario Kart 64 (USA).z64") */
	const char *codes_dir;   /* where the player's file is, "/" at the end; NULL: "sd:/wiiu/our64/cheats/" */
	int paused;              /* opened in a game (pause menu, This Game's Settings): Find a new code... is there */
	int search_open;         /* a Find a code search is open (paused only) */
	uint32_t matches;        /* its count, for Find a new code...'s value */
	int gs_set;              /* a connected controller has a GameShark button in the mapping in use */
	int resumes;             /* from Our ROMs, for a game that will resume from its autosave */
	int row;                 /* the row last used for this game this session, -1 none */
} cheats_ui_from;

typedef struct { int cheat, on, var; } cheats_ui_act;

typedef struct {
	const cheat_list *list;
	int cheat;               /* the cheat it picks for */
	int count;               /* rows: Off, then the variants (at most CHEATS_VARIANTS_MAX) */
	int row, top, touched;
	int ring;                /* the row with the filled ring: 0 Off, 1 + the variant in use */
} variant_ui;

typedef struct {
	const cheat_list *list;
	const cheat_state *state;
	char file[256];
	char dir[192];
	int paused, search_open, gs_set, resumes;
	uint32_t matches;
	int screen;              /* CUS_ */
	int row, top, touched;
	int focus;               /* the confirm: 0 Cancel (where it opens), 1 Delete */
	int refused;             /* A that does nothing (a bad line, an empty list), counted: the row may flash it */
	cheats_ui_act act;       /* the last action's cheat and what it asks */
	int act_kind;            /* CUA_ waiting for cheats_ui_done, CUA_NONE */
	int was_on, was_var;     /* that cheat before the action */
	int fail;                /* CUF_ of the red line, CUF_OK none */
	int said;                /* CUL_RESET, CUL_STAYS or CUL_ADDED: a line an action made, CUL_NONE;
	                          * it and fail are the selected row's: any change of row clears both */
	variant_ui pick;
} cheats_ui;

void cheats_ui_open(cheats_ui *c, const cheats_ui_from *f);
/* The list was read again (after Delete, or a change on the SD card): the
 * page shows it with select_row selected (the last row when past it), the
 * red line and any action's line gone. */
void cheats_ui_refresh(cheats_ui *c, const cheat_list *list, const cheat_state *state, int select_row);
/* Make a code saved a cheat at row: refresh, that row selected, "Added to your codes". */
void cheats_ui_added(cheats_ui *c, const cheat_list *list, const cheat_state *state, int row);
/* What the caller learns while the page is up (a controller connected, a
 * search step): gs_set, search_open (kept only when paused) and its matches. */
void cheats_ui_status(cheats_ui *c, int gs_set, int search_open, uint32_t matches);
int  cheats_ui_rows(const cheats_ui *c);
int  cheats_ui_find_row(const cheats_ui *c);   /* Find a new code...'s row, -1 when not paused */
/* target: for touches, cheats_ui_hit at the touch, -1 none. A tap selects; a
 * tap on the selected row is A (on release, on the same row). */
int  cheats_ui_event(cheats_ui *c, int event, int target);
/* After CUA_TOGGLE, CUA_VARIANT or CUA_DELETE: fail CUF_; before any refresh. */
void cheats_ui_done(cheats_ui *c, int fail);

/* ---- words ---- */
#define CHEATS_WARNING "Cheats can crash the game or spoil its saves."
const char *cheats_ui_warning(void);     /* the line under the headline, in every state */
/* Row row: its name ("No Damage: Player 1", "Find a new code..."), its tag
 * ("(GameShark button)", "(at game start)", "" none) and its value at the
 * right ("On", "Off", "5 Laps", "2,314 matches", ""). Any out may be NULL;
 * CHEATS_NAME_MAX, CHEATS_TAG_MAX and CHEATS_VALUE_MAX bytes hold them whole. */
void cheats_ui_row(const cheats_ui *c, int row, char *name, unsigned name_size, char *tag, unsigned tag_size,
                   char *value, unsigned value_size);
/* The line under the list for the selected row: its CUL_ kind (CUL_RED is
 * drawn red), its words in out ("" for CUL_NONE). wrap_at: for the path
 * lines (CUL_PATH, CUL_EMPTY), the byte where the path starts, where drawing
 * breaks the line when it is too long, so the file name is never cut (R35);
 * 0 for the others. wrap_at may be NULL. */
int  cheats_ui_line(const cheats_ui *c, char *out, unsigned size, int *wrap_at);
/* "2,314 matches", "1 match", "No matches". */
void cheats_ui_matches(char *out, unsigned size, uint32_t matches);
/* The confirm's question, "Delete Moon Jump?" (CHEATS_ASK_MAX bytes hold it); its buttons are Cancel and "Delete". */
void cheats_ui_ask(const cheats_ui *c, char *out, unsigned size);
#define CHEATS_DELETE_BUTTON "Delete"

/* ---- layout, on the 854x480 canvas ---- */
void cheats_ui_row_rect(int shown, int r[4]);  /* the shown-th row on screen, the picker's too */
int  cheats_ui_hit(const cheats_ui *c, int x, int y); /* the list's row, the picker's row, the confirm's button; -1 */
int  cheats_ui_legend(const cheats_ui *c, int type, pause_key *keys, int max);

/* ---- the variant picker (c->pick while c->screen is CUS_VARIANT) ---- */
const char *variant_title(const variant_ui *v);          /* the cheat's name as its row reads it */
const char *variant_name(const variant_ui *v, int row);  /* "Off", "5 Laps" */
int  variant_ring(const variant_ui *v, int row);         /* 1: the filled ring */

#ifdef __cplusplus
}
#endif
#endif
