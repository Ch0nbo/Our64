/* Our64 player: box art from libretro-thumbnails, the portable parts: the
 * cover's file name, its URL on GitHub (HTTPS, the first source since
 * 1.3.1) and its path on thumbnails.libretro.com (plain HTTP, the fallback),
 * that server's request and reply, and the fetch's rules (covers.c). Plain C. Every output is NUL-terminated inside size; one
 * that does not fit comes out "" (a cut name or path would ask for another
 * file). */
#ifndef OUR64_COVERS_H
#define OUR64_COVERS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define COVERS_HOST "thumbnails.libretro.com"
/* The same files on GitHub (2026-11-22: thumbnails.libretro.com answered 404
 * for every cover). HTTPS only: plain HTTP gets a 301. */
#define COVERS_GITHUB_DIR "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Nintendo_64/master/Named_Boxarts/"

/* libretro-thumbnails' file name for a title: each of & * / : ` < > ? \ | " becomes _
 * (RetroArch's gfx_thumbnail.c). */
void covers_thumb_name(const char *title, char *out, unsigned size);
/* "/Nintendo%20-%20Nintendo%2064/Named_Boxarts/<percent-encoded name>.png" */
void covers_path(const char *thumb_name, char *out, unsigned size);
/* COVERS_GITHUB_DIR "<percent-encoded name>.png", encoded as covers_path. */
void covers_github_url(const char *thumb_name, char *out, unsigned size);
/* The request: GET <path> HTTP/1.0, Host: thumbnails.libretro.com,
 * User-Agent: Our64/<version>, Connection: close. Its length, or -1 when it
 * does not fit. */
int covers_request(const char *path, char *out, unsigned size);
/* A whole reply of n bytes: 200 with a body -> 200, the body's offset and
 * length (Content-Length when given); else the status (404...), or -1 when
 * it is not HTTP, its headers never end, the body is shorter than its
 * Content-Length (a cut-off download), or it is chunked (Transfer-Encoding:
 * the request is HTTP/1.0, so a server should never send that). */
int covers_reply(const unsigned char *reply, unsigned n, unsigned *body, unsigned *body_n);
/* The second try: the ROM's file name without its folder and extension
 * ("roms/Banjo-Kazooie (USA).z64" -> "Banjo-Kazooie (USA)"). */
void covers_file_title(const char *file, char *out, unsigned size);

/* ---- Fetch covers (Settings > Games): the rules the console's fetch
 * follows, here so tests/ checks them ---- */

/* A reply bigger than this is not a cover (libretro's N64 covers are about
 * 350 KB). */
#define COVERS_MAX_REPLY (2u * 1024 * 1024)
/* Failed downloads in a row that end a fetch: the server is down or gone. */
#define COVERS_NET_TRIES 3

/* What one game's try came to. COVERS_NOT_FOUND is only a 404: no cover
 * under that name. COVERS_NOT_PNG (a body that is not a whole PNG, or one
 * too big) and COVERS_NET_FAILED (no connection, a reset, a timeout, a
 * cut-off or garbled reply, any other status) are both a cover that couldn't
 * be downloaded. */
enum { COVERS_GOT_PNG, COVERS_NOT_FOUND, COVERS_NOT_PNG, COVERS_NET_FAILED };
/* covers_reply's status as an outcome: 200 COVERS_GOT_PNG (the body still has
 * to be a PNG), 404 COVERS_NOT_FOUND, anything else COVERS_NET_FAILED. */
int covers_status_outcome(int status);
/* The first 8 bytes are PNG's signature. */
int covers_is_png(const unsigned char *body, unsigned n);
/* After each game: counts failed downloads in a row in *streak
 * (COVERS_NET_FAILED or COVERS_NOT_PNG; a cover or a 404 ends the run); 1
 * when this one was the COVERS_NET_TRIES'th and the fetch stops. */
int covers_server_gone(int *streak, int outcome);

/* Where covers come from (2026-11-22): GitHub first. A try that failed
 * below HTTP there (below_http: the name not looked up, no connection, TLS
 * or its certificate refused, no reply in time) moves the fetch to
 * thumbnails.libretro.com, for that title again and every one after. A 404,
 * any other status or a cut-off reply from GitHub never moves it. */
enum { COVERS_GITHUB, COVERS_LIBRETRO };
int covers_next_source(int source, int outcome, int below_http);

/* An empty source reads as games with no covers (2026-11-20: every path a
 * 404). So after COVERS_PROBE_AFTER games came to a 404 with no cover found
 * first, or at the last game when one did, the fetch asks once for a cover
 * the source has; a 404 for it too ends the fetch with COVERS_EMPTY. */
#define COVERS_KNOWN_TITLE "Super Mario 64 (USA)"
#define COVERS_PROBE_AFTER 3
typedef struct { int not_found, done; } covers_probe; /* zeroed at the start */
/* After each game (outcome as covers.h's; -1 for a game not asked, its
 * cover on the card already; last: the fetch's last game): 1 when the
 * known cover is to be asked for now. Once 1, or once a cover was found,
 * never again. */
int covers_probe_due(covers_probe *p, int outcome, int last);

/* How a fetch ended. COVERS_NO_START: it never began (no memory or thread).
 * COVERS_EMPTY: the source answered 404 for the known cover too. */
enum { COVERS_OK, COVERS_NO_NETWORK, COVERS_NO_SERVER, COVERS_CARD_FULL, COVERS_NO_START, COVERS_EMPTY };
/* The fetch's result with its counts: a download that failed with nothing
 * saved is the server not reached (COVERS_NO_SERVER), however few games were
 * tried. */
int covers_final(int result, int saved, int failed);
/* The line under Settings > Games' header after a fetch (result as
 * covers_final gives it): "Fetched 9 covers. 3 not found.", "Fetched 2
 * covers. 3 couldn't be downloaded.", "Fetched 1 cover.", "No covers
 * found.", "All games have covers." (all on the card already), "Stopped: fetched 2 covers." after B, or the failure's own line
 * with its OUR- code. saved counts covers downloaded, not those already on
 * the card; not_found 404s; failed downloads that failed. */
void covers_summary(int result, int stopped, int saved, int not_found, int failed, char *out, unsigned size);

/* One game to fetch a cover for, copied when the fetch starts. */
typedef struct {
	char id[64];      /* library_rom.id: the cover is <root>/art/<id>.png */
	uint32_t crc1, crc2;
	char country;
	char code[5];     /* the header's game code ("NZSE"), "" when unknown */
	char file[128];   /* the ROM's file name: the second title */
	int wide;         /* Match changed ROMs (2026-11-15): also by game code and by title */
	int replace;      /* a cover on the card is replaced when another is found (This Game's Settings > Cover) */
} covers_game;

/* The titles to try for a game, in order, each once (2026-11-13): the name
 * its header CRCs have (covertitles_find), the name its game code has (a
 * translated or patched ROM keeps the code), a name whose title is its file
 * name's (covertitles_by_title), and last the file name itself. The code and
 * title steps only when g->wide: a hack keeps its game's code, so it gets
 * the original game's cover (Zach, 2026-11-15: a setting, off by default). The first
 * that is not a 404 is the cover. The count (at least 1 with a file name). */
#define COVERS_TITLES 4
int covers_titles(const covers_game *g, char out[COVERS_TITLES][256]);

/* ---- On the console (covers_wiiu.c): one fetch at a time, on a thread of
 * its own; every call below is the menu thread's ---- */

/* Starts fetching the n games' covers into <root>/art. 0 started; -1 when a
 * fetch is still running, or no memory or thread. */
int  covers_start(const char *root, const covers_game *games, int n);
/* 1 while the thread works; 0 once it has finished (or was never started). */
int  covers_running(void);
void covers_progress(int *done, int *total, int *saved); /* games tried, games, covers downloaded and saved */
int  covers_not_found(void);       /* games whose cover is not on the server (404) */
int  covers_failed(void);          /* games whose download failed */
/* The next game id with a cover on the card since the last call (saved, or
 * found already there), NULL when none: for library_cover_saved. Valid until
 * the next covers_start. */
const char *covers_take_saved(void);
/* Asks the thread to stop (between games and inside every wait) and waits
 * for it to end. Also ends a fetch that finished: call it before
 * covers_result. */
void covers_stop(void);
int  covers_result(void);          /* COVERS_OK..., once stopped */

#ifdef __cplusplus
}
#endif
#endif
