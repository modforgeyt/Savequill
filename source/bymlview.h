#pragma once
/* "All values" view of a BYML save: one container level at a time as Fields. */
#include "byml.h"
#include "fields.h"

/* Fields for the children of c (a list or dictionary). Nested lists become FIELD_LINK rows.
 * Returns the count, or -1 when out of memory. Free *out with free(). */
int  bymlview_fields(const BymlNode *c, Field **out);
/* Writes the changed fields back into c. */
void bymlview_apply(BymlNode *c, const Field *f, int n);
