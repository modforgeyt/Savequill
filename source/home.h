#pragma once
/* The home screen: user pictures, the clock, connection and battery at the top, a row of game
 * tiles, and a row of round buttons. The layout follows the console's own home screen, but every
 * picture, colour and name here is drawn by the app itself. */
#include "saves.h"
#include "plat.h"

#define HOME_MAX_USERS 8

enum { HB_APPS, HB_DOWNLOADS, HB_ALBUM, HB_EDITOR, HB_SHARE, HB_SETTINGS, HB_TOOLS, HB_POWER, HB_COUNT };
enum { HOME_GAME, HOME_START_GAME, HOME_BUTTON, HOME_EXIT, HOME_SEARCH };
enum { HZ_USERS, HZ_GAMES, HZ_BUTTONS };

typedef struct {
    u64 uid[2];
    char name[0x40];
    u8 *img;           /* profile picture, JPEG */
    size_t img_size;
    bool img_tried;
} HomeUser;

typedef struct {
    const SaveEntry *saves;
    const bool *editor;     /* per save: has an editor (a badge on its tile) */
    int count;
    HomeUser users[HOME_MAX_USERS];
    int nusers;             /* users with saves; nusers itself stands for "every user" */
    int cur_user;
    int *shown;             /* save indexes in the row */
    int nshown;
    int zone, game_sel, btn_sel, user_sel;
    float scroll, target;
    PlatStatus st;
    u32 st_time;
    bool st_valid;
    float ring_g, ring_b, ring_u;   /* where each selection ring is drawn: glides to the selection */
    int bump_dir, bump_t;           /* a little nudge when the selection can't go further */
    float fade;                     /* fades the screen in when it opens */
} Home;

extern const char *const HOME_BUTTON_NAMES[HB_COUNT];

/* Users that have saves (console-wide saves don't count), first seen first, at most max. */
int  home_users(const SaveEntry *s, int n, HomeUser *out, int max);
/* Indexes of the saves shown for uid (NULL: every user). Console-wide saves are always shown. */
int  home_filter(const SaveEntry *s, int n, const u64 *uid, int *out);
/* The scroll that keeps tile i in view, for a row of n tiles. */
float home_reveal(float scroll, int i, int n);
float home_max_scroll(int n);

bool home_init(Home *h, const SaveEntry *saves, const bool *editor, int count);
void home_free(Home *h);
/* Shows saves of user u (h->nusers: every user). */
void home_set_user(Home *h, int u);
/* Runs the screen until something is picked. *out is the save index (HOME_GAME, HOME_START_GAME)
 * or the button (HOME_BUTTON). */
int  home_run(Home *h, int *out);
/* After a save page: puts favourites first again and keeps save index si picked in the row. */
void home_keep(Home *h, int si);
/* The name of the user shown, or "Every user". */
const char *home_user_name(const Home *h);
