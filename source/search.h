#pragma once
// Finding games by name: case and accents don't matter, and words can come in any order.
#include <stdbool.h>
#include <stddef.h>

/* Lowercase letters and digits, with é, ü and the like turned into e, u..., and one space between words. */
void search_norm(const char *in, char *out, size_t outsz);
/* Does every word of the query appear in the name? An empty query matches nothing. */
bool search_match(const char *name, const char *query);
