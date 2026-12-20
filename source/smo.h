#pragma once
/* Super Mario Odyssey FileN.bin saves.
 * Layout (switchbrew.org/wiki/Mario_Odyssey_(Save_Format) and EdiZon's SMO research):
 * 0x0 CRC32 of 0x4..end, 0x4 version (1), 0x8 file size, 0xC BYML size, then a BYML v3 document
 * padded with zeros to the file size. Item names come from EdiZon's SMO config. */
#include "byml.h"
#include "fields.h"

#define SMO_HDR 0x10

typedef struct {
    BymlDoc doc;
    size_t size;      /* file size, kept the same when saving */
    bool crc_ok;      /* the stored CRC32 matched when loaded */
} SmoSave;

enum { SMO_COINS, SMO_OUTFITS, SMO_CAPS, SMO_STICKERS, SMO_SOUVENIRS, SMO_CAT_COUNT };

/* True for names like File0.bin. */
bool smo_is_save_name(const char *name);
bool smo_load(const u8 *buf, size_t size, SmoSave *s, char *err, size_t errsz);
/* Builds the whole new file (same size), with the sizes and CRC32 updated. *out is malloc'd. */
bool smo_build(const SmoSave *s, const u8 *orig, u8 **out, char *err, size_t errsz);
void smo_free(SmoSave *s);

const char *smo_cat_name(int cat);
bool smo_cat_present(const SmoSave *s, int cat);
/* Returns the field count or -1. Free *out with free(). */
int  smo_cat_fields(const SmoSave *s, int cat, Field **out);
/* Writes changed fields back. Returns how many items didn't fit (no free slot), or -1 when out of memory. */
int  smo_cat_apply(SmoSave *s, int cat, const Field *f, int n);
