/* Our64 player: GameShark codes on the console (2026-12-16, cheats plan
 * Task 12). Holds one game's cheat_list and its on/off array, built from the
 * bundled list (our64_cheatdb, by the ROM header's CRCs and country), then
 * Our64's own list (none yet), then the player's file
 * <root>/cheats/<ROM file name>.txt; on/off comes from config/cheats.txt
 * (cheatstate.h), read once, at the first call that needs it. A
 * config/cheats.txt there that can't be read (the card, over 1 MB, out of
 * memory) leaves every cheat Off and every save refused (-1) until a read at
 * a later load works; a missing one is empty and written at the first change.
 *
 * main.c: cheats_wiiu_game_start at game start, cheats_wiiu_vi each VI after
 * the controllers are read, cheats_wiiu_started before go() at a start and
 * after Reset game or a load. setup_renamed: cheats_wiiu_renamed.
 *
 * When codes run, as mupen64plus's gs_apply_cheats (main.c, its list was made
 * for it): after a fresh start or Reset game, boot codes (F0/F1) once at the
 * first VI, when the game's boot code has copied the game into RDRAM, then
 * no codes until CHEATS_WIIU_DELAY VIs have passed (the 61st VI runs the
 * first); after a resume from the autosave or a state load, no boot codes and
 * every code from the first VI.
 *
 * The Cheats page (Task 13) reads cheats_wiiu_list and cheats_wiiu_state and
 * changes them only through the functions below; each writes its file at
 * once.
 *
 * Threads: there is one, main.c's emulation thread on the CPU core (core 1);
 * it runs Our ROMs and the game in turn. cheats_wiiu_vi runs in the game,
 * inside go() at each VI; cheats_wiiu_started just before go(), and states_wiiu.c's
 * savestates_load inside it. cheats_wiiu_game_start runs while the game loads,
 * before go(). The page's calls (load, set, append, delete, counts, paths)
 * and cheats_wiiu_renamed run from Our ROMs with no game running, or from
 * the pause menu, which runs inside a VI's interrupt with the game stopped:
 * so no codes run while a page changes them. */
#ifndef OUR64_CHEATS_WIIU_H
#define OUR64_CHEATS_WIIU_H
#include <stdint.h>
#include "cheats.h"
#ifdef __cplusplus
extern "C" {
#endif

#define CHEATS_WIIU_DELAY 60 /* mupen64plus's g_gs_vi_counter limit */

/* The running game (ROM_HEADER, player_rom_file): loads its cheats and logs
 * "CHEATS: N listed, M on". run 0 (the sweep): no code ever runs this game,
 * and the GameShark button shows no notice. */
void cheats_wiiu_game_start(int run);
/* Before go(): fresh 1 after a fresh start or Reset game, 0 after a resume
 * from the autosave or a state load (see above). A resume whose restore
 * fails, so the game starts fresh, calls it again with 1 (states_wiiu.c). */
void cheats_wiiu_started(int fresh);
/* main.c, once after a state load or Reset game from the pause menu: Find a
 * code's search stays (the manifest), and the log says so when one is open. */
void cheats_wiiu_load_or_reset(void);
/* Any game's (This Game's Settings from Our ROMs): the list for file and its
 * header's CRCs and country. Replaces what is held. The count listed. */
int  cheats_wiiu_load(const char *file, uint32_t crc1, uint32_t crc2, unsigned char country);
/* Each VI: the GameShark button's notice, then the codes due (none on:
 * nothing runs). A changed byte's compiled code is thrown away. */
void cheats_wiiu_vi(void);

const cheat_list  *cheats_wiiu_list(void);   /* never NULL; n 0 before a load */
const cheat_state *cheats_wiiu_state(void);  /* s[i] for list->c[i]; NULL when n is 0 */
void cheats_wiiu_counts(int *listed, int *on); /* This Game's Settings' options_cheats */

/* Cheat i on or off; var: its variant (kept in memory when turned off, as
 * the page's CUA_VARIANT asks). config/cheats.txt is written at once.
 * 0 done; -1 the file could not be written (CUF_CONFIG, OUR-0203: nothing
 * changed); -2 no room for it (CUF_FULL: 512 entries, or a name the file
 * can't hold; nothing changed). Logs "CHEATS: N listed, M on". */
int  cheats_wiiu_set(int i, int on, int var);
/* A code of the player's: name and one code line (cheats_code_line) added at
 * the end of their file (the cheats folder made on first write), the list
 * read again; *row (row may be NULL): the list's last row, the new cheat's,
 * -1 when the list is empty. 0 done; 1 written, but the list could not be
 * read again whole (out of memory: logged; the code is in the file, and the
 * list holds what was read); -1 the file could not be read or written
 * (CUF_CODES, OUR-0207); -2 refused by cheats_user_append (nothing written). */
int  cheats_wiiu_append(const char *name, const char *code_line, int *row);
/* Deletes the player's cheat i: its lines go from their file, the list is
 * read again, its on/off entry goes, and a later cheat whose shown name
 * changes (" (3)" becoming " (2)") takes its old on/off with it.
 * 0 done; 1 done, but config/cheats.txt could not be written (the codes are
 * gone; the on/off in memory is right and the next write keeps it);
 * -1 the player's file could not be read or written (CUF_CODES, OUR-0207:
 * nothing changed); -2 i is not a cheat of the player's. */
int  cheats_wiiu_delete(int i);
/* "<root>/cheats/" and "<root>/cheats/<file>.txt" for the loaded game ("" without an SD). */
const char *cheats_wiiu_codes_dir(void);
const char *cheats_wiiu_codes_path(void);
/* cheats_wiiu_codes_dir as people read it, "sd:/wiiu/our64/cheats/" (a
 * standalone app's own folder too): the Cheats page's path line. */
const char *cheats_wiiu_codes_dir_shown(void);

/* The ROM file from became to (setup_renamed): its on/off line follows
 * (1 when it moved: write it with cheats_wiiu_save_state), and the player's
 * cheats/<from>.txt is renamed at once to cheats/<to>.txt, unless that file
 * is already there (both stay, logged). */
int  cheats_wiiu_renamed(const char *from, const char *to);
int  cheats_wiiu_save_state(void);           /* config/cheats.txt; 0 when written */

/* ---- the pages (ux/flows/cheats; cheats_ui.h is their logic, ui_draw.cpp
 * draws them as UI_CHEATS) ----
 * The Cheats page on the list held, until B, HOME or Find a code's Resume:
 * from Our ROMs after cheats_wiiu_load (no Find a new code...; resumes: the
 * game will resume from its autosave), or in a game (paused 1: the running
 * game's list, Find a new code... and its search). CHEATS_RUN_HOME: HOME
 * and "Exit to the Wii U Menu?" answered Exit over the page (Cancel stays on
 * it), or the system closing: the caller leaves as its own Exit does. A cheat turned on or off is saved and runs (or stops) at the next
 * VI; a code made is added to the player's file. */
enum { CHEATS_RUN_BACK, CHEATS_RUN_HOME, CHEATS_RUN_RESUME };
int  cheats_run_page(const char *file, const char *title, int glyphs, int paused, int resumes);
/* The game's session ended (to Our ROMs or the Wii U Menu): Find a code's
 * search (about 18 MB) goes, and its Size is Small numbers again. */
void cheats_wiiu_game_end(void);

#ifdef __cplusplus
}
#endif
#endif
