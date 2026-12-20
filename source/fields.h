#pragma once
/* Named values shown in the collectables editor. Each game module turns its save into a list
 * of these, the screen edits them, and the module writes the changed ones back. */
#include "common.h"

typedef enum { FIELD_INT, FIELD_FLOAT, FIELD_BOOL, FIELD_TEXT, FIELD_LINK } FieldKind;

typedef struct {
    char label[96];
    char id[64];       /* the game's own name for the value, if any */
    char text[64];     /* FIELD_TEXT: the (read-only) value. FIELD_LINK: a summary like "12 items" */
    FieldKind kind;
    s64 value, min, max; /* FIELD_INT, and FIELD_BOOL as 0 or 1 */
    double fvalue;     /* FIELD_FLOAT */
    bool float32;      /* FIELD_FLOAT stored in 32 bits */
    bool bulk;         /* set by "Max all" / "Turn all on" */
    bool changed;
    /* FIELD_INT: names for the values min to max. The list shows the name and A opens a list to
     * pick from, instead of typing a number. */
    const char *const *choices;
} Field;

void field_value_text(const Field *f, char *out, size_t outsz);
/* Parses typed input into an int or float field. On failure why says what's wrong. */
bool field_parse(Field *f, const char *in, char *why, size_t whysz);
/* Toggles a bool field. */
void field_toggle(Field *f);
/* Sets every bulk field to its maximum (numbers) or on (switches). Returns how many changed. */
int field_bulk(Field *f, int n);
/* How many bulk fields there are. */
int field_bulk_count(const Field *f, int n);
bool fields_changed(const Field *f, int n);
/* Fills in a whole-number field. bulk: "Max all" may change it. */
void field_int(Field *f, const char *label, const char *id, s64 value, s64 min, s64 max, bool bulk);
