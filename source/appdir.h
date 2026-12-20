#pragma once
/* Moves the app's data folder (settings, backups, downloads, pictures) from the folder it had
 * before it was called Savequill to its new one. Nothing is deleted from the old folder until
 * every file has been copied and checked byte for byte. */
#include <stdbool.h>

#define APPDIR_CONFLICT "from-old-folder"   /* files that differed from the new folder's go here */
#define APPDIR_STAGING  ".savequill-moving" /* copies are written here first, inside the new folder */

enum { APPDIR_NOTHING, APPDIR_MOVED, APPDIR_FAILED };

typedef struct {
    int state;         /* APPDIR_* */
    int files;         /* files now in the new folder (copied, or already there unchanged) */
    int conflicts;     /* files that differed and were put in APPDIR_CONFLICT */
    bool left_behind;  /* the old folder is still there */
    bool old_app;      /* it still holds an older copy of the app (.nro) */
    int kept;          /* files left in the old folder that may not be in the new one */
    char error[400];   /* why it failed */
} AppDirMove;

/* True if old_dir holds anything to move (an .nro directly inside it doesn't count). */
bool appdir_move_needed(const char *old_dir);

/* Copies and checks everything in old_dir into new_dir, then deletes what was copied from
 * old_dir. If anything fails before that, every file this call made is removed again, nothing in
 * old_dir is touched, and r->state is APPDIR_FAILED: keep using old_dir.
 * Files that exist in both and differ keep the new folder's copy; the old one is put in
 * new_dir/APPDIR_CONFLICT/<same path>. Returns 0, or -1 if it failed. */
int appdir_move(const char *old_dir, const char *new_dir, AppDirMove *r);

/* True if path is dir or inside it ("a/b" is inside "a", "ab" isn't). */
bool appdir_inside(const char *path, const char *dir);

/* For settings: if path is old_dir or inside it, writes the same path inside new_dir to out. */
bool appdir_map_path(const char *path, const char *old_dir, const char *new_dir, char *out, unsigned outsz);
