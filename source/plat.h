#pragma once
/* Everything that differs between the Switch and the PC test build. */
#include "common.h"
#include "saves.h"
#include <stdio.h>

enum {
    BTN_A = 1 << 0, BTN_B = 1 << 1, BTN_X = 1 << 2, BTN_Y = 1 << 3,
    BTN_L = 1 << 4, BTN_R = 1 << 5, BTN_ZL = 1 << 6, BTN_ZR = 1 << 7,
    BTN_PLUS = 1 << 8, BTN_MINUS = 1 << 9,
    BTN_UP = 1 << 10, BTN_DOWN = 1 << 11, BTN_LEFT = 1 << 12, BTN_RIGHT = 1 << 13,
};

typedef struct {
    u32 held;     /* BTN_* currently held */
    bool touch;   /* a finger is on the screen */
    int tx, ty;   /* its position, 1280x720 */
} RawInput;

bool plat_init(void);
void plat_exit(void);
bool plat_ns_ok(void);
/* Reads input for this frame. Returns false when the app must close. */
bool plat_read_input(RawInput *in);
/* Font file in memory (the console's shared system font on Switch). */
const void *plat_font(size_t *size);
/* The system's button-icon font (NintendoExt), or NULL. */
const void *plat_font_ext(size_t *size);
bool plat_keyboard(const char *guide, const char *initial, char *out, size_t outsz);
/* The console's language as a code from lang.h ("en", "es"...), "en" for any other. */
const char *plat_language(void);
bool plat_applet_mode(void);
/* Fills buf with random bytes from the system. */
bool plat_random(void *buf, size_t len);

/* Save mounting. The mounted save is reachable at plat_save_root(). */
int  plat_mount_save(const SaveEntry *e, bool read_only);
void plat_unmount_save(void);
const char *plat_save_dev(void);   /* device name to commit, e.g. "save" */
const char *plat_save_root(void);  /* e.g. "save:/" */
int  plat_commit(const char *dev); /* 0 or -1 with fs_error() set */

const char *plat_app_dir(void);    /* e.g. "sdmc:/switch/savequill" */
/* The folder the app used before it was named Savequill. */
const char *plat_app_dir_old(void);
/* true: keep using the old folder (its move failed), so plat_app_dir() returns plat_app_dir_old(). */
void plat_app_dir_keep_old(bool keep);
bool plat_path_allowed(const char *path); /* is this a valid place for backups? */

/* Read-only access to an installed game's own files (its RomFS), wherever it is installed: SD card,
 * system memory (NAND) or game card. Fills root with e.g. "gamedata:/". False if it can't be read. */
/* Opening the same game again while it is open (item pictures and an editor at once) shares the one
 * mount: each open needs its own close. Opening another game closes the first. */
bool plat_game_data_open(u64 app_id, char *root, size_t rootsz);
void plat_game_data_close(void);
/* Why the last plat_game_data_open failed, in a few words with the system's
 * error code, for the player to pass on. Empty if nothing failed. */
const char *plat_game_last_error(void);
/* When app_id is the game running right now (the app was opened over it from the Album), reads its
 * main program from the game's memory. Returns a malloc'd image of main, with the code, read-only data
 * and data segments' offsets and sizes in it. *running tells whether that game is running at all;
 * err says why it couldn't read the game, or, when it isn't running, why not (for the player). Reads
 * only: nothing in the game is changed. */
u8 *plat_running_main(u64 app_id, size_t *n, u32 off[3], u32 size[3], bool *running, char *err, size_t errsz);

/* ---- reading an installed game's program file (for gameread.c). All of these only read. ---- */
#include "es_tickets.h"
/* Opens the newest installed program file (NCA) of app_id: its update if one is installed, else the
 * game. what says which (for messages). Only one is open at a time. */
bool plat_nca_open(u64 app_id, char *what, size_t whatsz, char *err, size_t errsz);
/* Reads the program file as stored (still encrypted). */
bool plat_nca_read(u64 off, void *buf, size_t n);
void plat_nca_close(void);
/* ticket_list.bin and ticket.bin from the system's ticket save (common or personalized). */
bool plat_es_tickets(bool personalized, EsTicketFiles *out, char *err, size_t errsz);
/* The ticket service's (ES) memory, for its volatile ticket keys. free() it; NULL with why. */
u8 *plat_es_memory(size_t *n, char *err, size_t errsz);
/* The system version, as major << 16 | minor << 8 | micro. */
u32 plat_system_version(void);

/* ---------- home screen ---------- */
typedef struct {
    bool battery_known;
    int battery;        /* percent */
    bool charging;
    int wifi;           /* -1 not connected, 0..3 signal bars */
    bool wired;         /* connected by cable */
} PlatStatus;
/* Battery and connection, for the top-right corner. Cheap enough to call every second. */
void plat_status(PlatStatus *s);
/* The user's profile picture as JPEG bytes (free() it), or NULL. */
u8 *plat_user_image(const u64 uid[2], size_t *size);
/* The user who opened the app (or who last played), if the system says. */
bool plat_current_user(u64 uid[2]);
/* The folder homebrew apps live in, "sdmc:/switch". */
const char *plat_switch_dir(void);
/* The top of the SD card, "sdmc:/". */
const char *plat_sd_root(void);
/* Starting a game needs the app to run in place of a game (not from the Album). */
bool plat_can_launch(void);
/* Asks the system to start the game; the app should close straight after. false with why. */
bool plat_launch_game(u64 app_id, char *why, size_t whysz);

/* ---------- network (save downloader) ---------- */
typedef struct {
    long status;           /* HTTP status, 0 if there was no answer */
    int rate_left;         /* GitHub's x-ratelimit-remaining, -1 if not sent */
    long long rate_reset;  /* GitHub's x-ratelimit-reset (Unix time), 0 if not sent */
    bool offline;          /* the console has no internet connection */
    bool cancelled;        /* the progress callback said stop */
    bool too_big;          /* the answer was bigger than max_bytes */
    char error[160];       /* why the transfer failed, if it did */
} NetResult;
/* Called during a transfer. total is 0 if unknown. Return false to cancel. */
typedef bool (*NetProgress)(void *ud, u64 done, u64 total);
/* HTTPS GET into out, with certificate checks. Only https:// addresses are allowed, also for
 * redirects. Returns 0 when the whole answer arrived with HTTP 200, else -1 (see r). */
int plat_http_get(const char *url, const char *const *headers, FILE *out, u64 max_bytes,
                  NetProgress cb, void *ud, NetResult *r);
void plat_net_exit(void);

/* ---------- Send to PC ---------- */
/* Starts the network for a local server and gets the console's address on its network
 * ("192.168.1.20"). False with why when it isn't connected to one. */
bool plat_lan_start(char *ip, size_t ipsz, char *why, size_t whysz);
/* Stops the console from going to sleep by itself while a transfer screen is open. */
void plat_keep_awake(bool on);
/* The USB port as a file-transfer (MTP) device. Start and stop are called from the main thread,
 * read and write from one transfer thread, cancel from any thread. */
#define PLAT_USB_MAX (256 * 1024)
bool plat_usb_start(char *why, size_t whysz);
/* Bytes read (0 = an empty packet), -1 when the cable was pulled or the PC started over, -2 after cancel. */
int  plat_usb_read(void *buf, size_t max);
/* Sends n bytes (0 sends an empty packet). 0, -1 or -2 as above. */
int  plat_usb_write(const void *buf, size_t n);
/* The packet size of the connection now: 64, 512 or 1024. */
size_t plat_usb_packet(void);
void plat_usb_cancel(void);
void plat_usb_stop(void);

/* Called after each frame is drawn (the PC build takes screenshots here). */
struct SDL_Texture;
void plat_frame_done(struct SDL_Texture *frame);
