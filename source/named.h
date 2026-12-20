#pragma once
/* Editors for games that keep plain numbers in a text save (JSON, XML or key=value lines) with no
 * checksum. Each one changes only the values it names and keeps everything else byte for byte. */
#include "games.h"
#include "splat.h"

#define NV(name, tid, title) extern const GameMod MOD_NV_##name;
#include "named_list.h"
#undef NV

/* The editor for kind, or NULL. files: the save's file names, '|'-separated ('*' matches any text). */
const GameMod *named_mod(GameKind kind, const char **files);
/* The note shown for kind, or NULL. */
const char *named_note(GameKind kind);
bool named_kind(GameKind kind);
/* For tests: the editor whose short name (like "ror2") is name, or NULL. */
const GameMod *named_by_name(const char *name);
