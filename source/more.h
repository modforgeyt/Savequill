#pragma once
/* Editors for binary saves whose layout someone has published (see more.c for each source):
 * A Hat in Time's save archive, fixed-offset saves and Unreal Engine 4 (GVAS) saves. */
#include "games.h"
#include "splat.h"

#define MG(name, tid, title) extern const GameMod MOD_MG_##name;
#include "more_list.h"
#undef MG

/* The editor for kind, or NULL. files: the save's file names, '|'-separated ('*' matches any text). */
const GameMod *more_mod(GameKind kind, const char **files);
const char *more_note(GameKind kind);
/* For tests: the editor whose short name (like "hat") is name, or NULL. */
const GameMod *more_by_name(const char *name);
/* For tests: MD5 of p (the one DARK SOULS: REMASTERED uses). */
void more_md5(const u8 *p, size_t n, u8 out[16]);
