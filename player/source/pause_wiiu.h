/* Our64 player: the pause menu on the console. What states_wiiu.c (the
 * game's state and the SD card), pause_wiiu.c (the menu loop) and main.c
 * share. Everything here runs on the CPU core unless it says otherwise. */
#ifndef OUR64_PAUSE_WIIU_H
#define OUR64_PAUSE_WIIU_H
#include "pause.h"
#include "library.h"
#include "covers.h"
#include "prompt.h"
#include "player.h"
#ifdef __cplusplus
extern "C" {
#endif

/* ---- states_wiiu.c ---- */
int  states_on(void);              /* save states and the autosave work this session */
/* HOME during play: the game is captured at the next instruction boundary,
 * its autosave and in-game saves go to the SD, and the pause menu runs
 * there with the game frozen (pause_run). */
void states_pause(void);
uint16_t *states_now_thumb(void);  /* the paused game's picture, THUMB_W x THUMB_H RGB565 */
/* A card's header and thumbnail (thumb: THUMB_BYTES). Returns 1 when it has a picture. */
int  states_card_scan(int card, pause_card *c, void *thumb);
/* SD writer jobs with the paused game: a slot (keep_old: its old copy
 * becomes the Undo card), or the Undo card itself (undo: UNDO_LOAD or
 * UNDO_RESET). Poll states_job_running. */
void states_card_save(int card, int keep_old, int undo);
int  states_job_running(void);
int  states_job_result(void);      /* STATEFILE_ of the last job */
int  states_card_read(int card);   /* into the load buffer, checked: STATEFILE_ */
int  states_card_delete(int card); /* 0 when the card is empty after */
void states_autosave(pause_autosave *a); /* for the menu's autosave line */
int  states_writing(void);         /* an autosave or in-game save is going to the SD */
/* What the menu chose that needs go() stopped (main.c, after go() returns). */
enum { ACTION_NONE, ACTION_LOAD, ACTION_RESET };
int  states_take_action(void);
void states_set_aside(void);       /* the autosave cannot be used: renamed, kept, not replaced */
int  states_load_now(void);        /* the card read last becomes the game; -1 when it no longer matched (nothing loaded) */
void states_after_reset(void);     /* nothing now: no resume point after a load or reset (2026-11-10) */
int  states_forget_all(const char *root, void (*each)(int done, int total, void *ctx), void *ctx); /* Auto-Resume off: every game's resume points deleted; the count */
int  states_autosaves(const char *root); /* the games with Auto-Saves on the card */
/* An autosave or in-game save reached the SD card or did not (writer thread). */
enum { WRITE_AUTOSAVE, WRITE_INGAME };
void states_write_done(int what, int ok);

/* ---- pause_wiiu.c ---- */
enum { PAUSE_RESUME, PAUSE_LOAD, PAUSE_RESET, PAUSE_EXIT, PAUSE_ROMS };
/* The pause menu, until the player resumes, loads, resets or leaves (for
 * the Wii U Menu or Our ROMs). captured: the game is in the pause buffer
 * (save states work). */
int  pause_run(int captured);
/* ---- setup_wiiu.c ---- */
/* One frame of a menu's input: the rest of the frame waited, the controllers read, HOME,
 * each controller's presses as events (events: pause_events, or a page's own)
 * in order, then touch: a touch's target is hit's at the touch (-1 with hit
 * NULL), and a tap acts on release, on the row it went down on. glyphs (may be
 * NULL): the INPUT_ type of the controller pressed last, for the legend. */
typedef struct {
	int events[24], targets[24], n;
	input_menu m;
} frame_input;
void read_frame_with(frame_input *f, int (*events)(int type, uint32_t pressed, int *out, int max),
                     int (*hit)(int x, int y), int *touching, int *target, int *glyphs);
void setup_start(const char *root, const our_settings *s); /* settings.cfg as read at launch */
const our_settings *setup_settings(void);
int  setup_save_settings(void);    /* 0 when written */
int  setup_save_game_options(void); /* config/game-options.txt (gameopt.h) as held; 0 when written */
/* The ROM file from became to (Rename, or a zip of its name that replaced it):
 * Recent, the last game, its own settings and its cheats (on/off and the
 * player's codes file, renamed at once) follow. Which files changed
 * (SETUP_RENAMED_*, 0 none); with save, those are written at once, else
 * setup_save_renamed writes them later (a scan saves each file once). */
enum { SETUP_RENAMED_SETTINGS = 1, SETUP_RENAMED_OPTIONS = 2, SETUP_RENAMED_CHEATS = 4 };
int  setup_renamed(const char *from, const char *to, int save);
void setup_save_renamed(int changed);
/* Our Settings, from the pause menu or Our ROMs. HOME there: settings_take_home is 1 after. */
int  settings_run(int from_pause); /* 1: a paused game is to restart (a new default resolution it draws at, accepted) */
int  settings_take_home(void);
/* The updater (Settings > Update, update_wiiu.h). update_startup: once, after
 * setup_start: looks for a new version when check is set and Check
 * automatically is on.
 * update_news: each frame of Our ROMs; 1 once a version, when that check
 * found one the player was not asked about yet (version: "1.3.0").
 * update_now: the player said Update there: the update on its own screen;
 * 1 when Our64 closes to restart (or the system closes it), 0 when it did
 * not happen, why in line. */
void update_startup(int check);
int  update_news(char *version, unsigned size);
int  update_now(int glyphs, char *line, unsigned size);
/* That question's Release notes button: the notes' page, then back to the
 * question. 1: HOME there, and leaving was confirmed, or closing. */
int  update_notes(int glyphs);
/* Our ROMs' A on a ROM folder not found: Settings > Games' ROM folder picker on
 * its own. glyphs: the controller's (INPUT_). 1: HOME, and leaving was confirmed. */
int  settings_pick_rom_folder(int glyphs);
/* This Game's Settings, for the game with this ROM file: from Our ROMs (X) or the
 * pause menu (paused: no Delete, HOME is the pause menu's to ask). 0 back,
 * 1 HOME (confirmed, or for the pause menu to ask), 2 Delete was chosen,
 * 3 the running game's resolution changed and the player accepted a restart,
 * 4 the ROM was renamed (the list was read again: file and title are gone),
 * 5 Resume on Cheats > Find a code (paused), 6 HOME on a Cheats page and Exit
 * answered there (paused: leave for the Wii U Menu; from Our ROMs that is 1). */
void player_restart_request(void);            /* main.c: the game starts again right after it leaves */
int  game_options_run(const char *file, const char *title, int glyphs, int paused, int usb);
void library_custom_cover_path(const char *file, char *out, unsigned size);
int  library_cover_state(const char *file);   /* COVER_ (setup.h), -1 not listed */
int  library_cover_fetched(const char *file); /* 1: art/<id>.png is on the card */
void library_cover_changed(const char *file);
int  library_rename(const char *file, const char *to); /* 0 done (the list read again), 1 name taken, 2 refused, 3 USB */
int  library_decode_png(const char *path, int max_w, int max_h, uint8_t *out, int *pw, int *ph); /* 0 when read */
/* keyboard_wiiu.cpp: the Wii U's own keyboard over the last screen, starting from initial. 1: OK, the
 * text in out (UTF-8); 0: cancelled; -1: it could not be shown. */
int  keyboard_ask(const char *initial, char *out, unsigned size);
const char *player_rom_file(void);            /* main.c: the running game's ROM file name */

/* ---- library_wiiu.c: Our ROMs ---- */
enum { LIB_PLAY, LIB_WIIU, LIB_SYSTEM };
int  library_scan(const char *root);   /* the count */
int  library_count(void);
const library_game *library_get(int i);
int  library_index_of(const char *file); /* -1 */
void library_path(int i, char *out, unsigned size);
void library_refresh(int i);            /* after playing: its autosave and save states again */
void library_mark_failed(int i, int r);  /* its load failed (r: romzip result, 0 unread): unreadable until the next scan */
int  library_run(int *game, const char *notice);
void library_rescan(void);              /* Settings chose another ROM folder: its games listed now (indices change) */
int  library_usb_rescan(void);          /* usbfs_rescan, the loader idle first, and the ROM folder's device found again */
struct dirent;
int  library_is_folder(const char *dir, const struct dirent *e); /* e, read from dir, is a folder (stat when unsaid) */
const char *library_folder_label(void); /* the ROM folder in settings.cfg as a full path, for people: "SD card: /wiiu/our64/roms" */
/* Readable games without a cover, one per game id. The headers not read yet
 * are read first; reading (or NULL) is told how far that got, about every
 * 100 ms, and stops it by returning nonzero: the count is -1 then. */
int  library_missing_covers(int (*reading)(int read, int total));
int  library_missing_list(covers_game *out, int max, int (*reading)(int read, int total)); /* those games, for covers_start; the count */
void library_cover_saved(const char *id); /* Fetch covers saved this game id's cover: the list shows it */
/* The ROM file's game for covers_start (its header read now if it wasn't): 0, or -1 when it is not listed or unreadable. */
int  library_cover_game(const char *file, covers_game *out);
int  library_on_usb(void);              /* the folder listed is on a USB drive */
int  library_missing(void);             /* ROMS_NO_DRIVE, ROMS_NO_FOLDER (ui.h): the folder listed can't be read; 0 */

/* ---- main.c ---- */
int  player_closing(void);         /* the system asked Our64 to close (power button) */
/* A menu's wait between frames: the rest of a 60 Hz frame. ui_show already
 * waits for the screen, so a menu that draws each frame does not wait here. */
void player_menu_wait(void);
void player_paused(int on);        /* a menu holds the game: the watchdog expects no VIs */
/* The menu's Exit (or a power press) finished its writes. warned: the
 * player saw a failed write on the menu and left anyway. */
enum { LEAVE_WIIU, LEAVE_SYSTEM, LEAVE_ROMS };
void player_left(int where, int warned);
int  player_us(void);              /* US console: 12-hour clock, month first */
const char *player_title(void);    /* the game, for people */
void player_reset_machine(void);   /* the N64 as at power on; in-game save memory stays */

#ifdef __cplusplus
}
#endif
#endif
