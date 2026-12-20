#pragma once
#include "common.h"

#define BACKUP_ROOT_MAX 200

typedef struct {
    bool dark_theme;
    bool backup_before_write;   /* back up the whole save before the first write */
    bool confirm_writes;        /* ask before writing changes */
    int  max_backups;           /* per game and user; 0 keeps all */
    bool value_view;            /* open files in value view instead of hex */
    bool allow_encrypted_edit;  /* let Splatoon 2/3 save.dat be edited anyway */
    bool game_menus;            /* editors look and move like each game's own menus */
    bool item_grid;             /* show long item pages as a grid of pictures */
    bool item_pictures;         /* read item pictures from the installed game */
    bool home_screen;           /* start on the home screen (else the list of saves) */
    bool clock_24h;             /* the home screen's clock */
    bool sounds;                /* the menu sounds */
    bool update_check;          /* look for a new version on GitHub when the app starts (at most once a day) */
    long long update_last;      /* when it last looked (Unix time), 0 never */
    char lang[8];               /* menu language: "auto" (the console's) or a code from lang.h */
    char backup_root[BACKUP_ROOT_MAX];
} Settings;

extern Settings g_set;

void settings_defaults(Settings *s);
/* Loads from the SD card. Missing or bad values keep their defaults. */
void settings_load(void);
/* Returns 0 or -1 (see fs_error()). */
int  settings_save(void);
/* Checks a backup folder path. Returns NULL if fine, otherwise the reason. */
const char *settings_check_root(const char *path);
