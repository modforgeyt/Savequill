#pragma once
/* Finding and changing values inside a JSON text save without rewriting the rest of it.
 * Everything is bounded by the buffer's size and never recurses, so damaged files are safe. */
#include "common.h"

typedef struct { size_t off, len; } JtTok;

/* Skips spaces, tabs and line breaks from pos. */
size_t jt_ws(const u8 *b, size_t n, size_t pos);
/* The end of the value starting at pos (a string, number, literal, object or array), or 0 if
 * it is cut short. */
size_t jt_value_end(const u8 *b, size_t n, size_t pos);
/* In the object starting at obj (its '{'), the value of member key. */
bool jt_member(const u8 *b, size_t n, size_t obj, const char *key, JtTok *out);
/* Follows a path of member names from the top-level object. */
bool jt_path(const u8 *b, size_t n, const char *const *keys, int nkeys, JtTok *out);
/* Like jt_path, with the names in one string separated by '/'. */
bool jt_find(const u8 *b, size_t n, const char *path, JtTok *out);
/* Walks the members of the object at obj: *it starts at 0; returns false at the end. */
bool jt_next_member(const u8 *b, size_t n, size_t obj, size_t *it, JtTok *key, JtTok *val);
/* Reads a whole number (a number with ".0" counts). */
bool jt_int(const u8 *b, const JtTok *t, s64 *out);
/* Reads a string without escapes into out. */
bool jt_str(const u8 *b, const JtTok *t, char *out, size_t outsz);

/* A copy of the text that values can be swapped in, longer or shorter. */
typedef struct {
    u8 *buf;
    size_t len, cap, body;   /* body: the length the text must have again when done */
    size_t first, last_end;  /* where the first change was and where the last one ended */
    bool any;
} JtEdit;

bool jt_edit_begin(JtEdit *e, const u8 *b, size_t body, size_t extra);
/* Puts text in place of the value at path. */
bool jt_edit_set(JtEdit *e, const char *path, const char *text);
/* Gives the text its old length again by taking out or adding spaces outside strings, which
 * JSON ignores. Returns false (and nothing should be kept) if there isn't room. */
bool jt_edit_finish(JtEdit *e);
void jt_edit_free(JtEdit *e);
