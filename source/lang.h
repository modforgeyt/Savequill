#pragma once
/* Menu languages. tr() gives the translation of an English menu word or phrase, or the English
 * itself when there is none. Only exact phrases in the table are translated; longer messages stay
 * in English. A translation keeps every %-code of the English, in the same order (the unit tests
 * check this), so translated format strings are as safe as the English ones. */
#include "common.h"

enum { LANG_EN, LANG_ES, LANG_FR, LANG_DE, LANG_IT, LANG_PT, LANG_COUNT };

typedef struct { const char *en, *t[LANG_COUNT - 1]; } LangRow;
extern const LangRow LANG_ROWS[];
extern const int LANG_NROWS;

/* "auto" uses the console's language. */
void lang_set(const char *code);
int  lang_current(void);
bool lang_code_ok(const char *code);
const char *lang_code(int i);       /* "en", "es"... */
const char *lang_name(int i);       /* each in its own language: "Español"... */
const char *tr(const char *en);
/* For the tests: the translation of en in language l (or en). */
const char *tr_in(int l, const char *en);
