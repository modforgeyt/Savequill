#pragma once
/* Mario Kart 8 Deluxe userdata.dat. Layout (EdiZon "Save research/Mario Kart 8 Deluxe"):
 * "SUTC" at 0x0 and 0x48, CRC32 of 0x48..end stored at 0x38. Stat positions come from
 * EdiZon's MK8 config (2018); newer game updates may have moved them, so the editor
 * shows the current numbers first and asks the user to compare them with the game. */
#include "fields.h"

#define MK8_FILE "userdata.dat"
#define MK8_MIN_SIZE 0x2000

enum { MK8_MAIN, MK8_WIRELESS, MK8_GROUPS };

/* Checks the magic and the CRC32. */
bool mk8_check(const u8 *b, size_t size, char *err, size_t errsz);
const char *mk8_group_name(int g);
int  mk8_fields(const u8 *b, size_t size, int g, Field **out);
void mk8_apply(u8 *b, size_t size, int g, const Field *f, int n);
void mk8_fix_crc(u8 *b, size_t size);
