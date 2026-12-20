#pragma once
/* Named editors that share one screen: each game lists groups of fields and writes them back.
 * fields() returns how many fields it made (0 if none, -1 if out of memory). apply() writes only
 * fields marked changed, and checks again that each one still points at the value it came from. */
#include "fields.h"

/* Turns a work buffer back into the file the game reads. *out is malloc'd unless it is w itself. */
typedef bool (*GameBuildFn)(u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz);

typedef struct {
    const char *title;
    int groups;
    const char *const *group_names;
    /* Checks that the buffer is a save this editor understands. */
    bool (*check)(const u8 *b, size_t size, char *err, size_t errsz);
    int  (*fields)(const u8 *b, size_t size, int g, Field **out);
    void (*apply)(u8 *b, size_t size, int g, const Field *f, int n);
    const char *bulk;     /* label of the "set all to their highest" button */
    const char *save_note;/* added to the save question */
    /* Optional, for saves whose size changes when a value does: load makes a malloc'd work buffer
     * that fields() and apply() use, and build turns it back into the file. Both NULL: the editor
     * works on the file itself. */
    bool (*load)(const u8 *b, size_t size, u8 **out, size_t *outn, char *err, size_t errsz);
    GameBuildFn build;
} GameMod;

extern const GameMod MOD_SPLAT2, MOD_MIITOPIA, MOD_LTD, MOD_BOTW, MOD_TOTK, MOD_WONDER, MOD_LM2, MOD_HWDE,
                     MOD_PMOK, MOD_SSBU, MOD_CELESTE, MOD_UNDERTALE,
                     MOD_STARDEW;

/* Runs m->apply, then reads the group back and returns how many changed values didn't end up as asked
 * (a limit tied to another value, or no room in a text save). -1 if it couldn't read the group back. */
int  game_apply(const GameMod *m, u8 *b, size_t size, int g, const Field *f, int n);

/* check, then load (or a plain copy): the work buffer the editor uses. false with err set if it can't. */
bool game_open(const GameMod *m, const u8 *b, size_t size, u8 **w, size_t *wn, char *err, size_t errsz);
/* build (or a plain copy): the file to write. *out is always malloc'd. */
bool game_build(const GameMod *m, u8 *w, size_t wn, u8 **out, size_t *outn, char *err, size_t errsz);

/* Luigi's Mansion 2 HD: its CRC-32 (starting at 0, no final XOR) and fixing both sections. */
u32  lm2_crc(const u8 *p, size_t n);
void lm2_fix(u8 *b, size_t size);

/* Helpers shared by the game modules. */
u32  le32(const u8 *p);
u16  le16(const u8 *p);
void put32(u8 *p, u32 v);
void put16(u8 *p, u16 v);
/* Allocates room for n fields (at least one). */
Field *fields_alloc(int n);
