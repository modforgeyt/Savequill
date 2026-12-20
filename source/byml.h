#pragma once
/* BYML ("binary YAML") reader and writer, versions 2 to 4, either byte order.
 * Format: zeldamods.org/wiki/Byml. Binary/file nodes (v4+) and v7 hash nodes aren't supported. */
#include "common.h"

enum {
    BYML_STR = 0xA0, BYML_ARRAY = 0xC0, BYML_DICT = 0xC1,
    BYML_BOOL = 0xD0, BYML_INT = 0xD1, BYML_FLOAT = 0xD2, BYML_UINT = 0xD3,
    BYML_INT64 = 0xD4, BYML_UINT64 = 0xD5, BYML_DOUBLE = 0xD6, BYML_NULL = 0xFF,
};

#define BYML_MAX_DEPTH 64
#define BYML_MAX_NODES (1u << 19)        /* limits memory use on hostile files */
#define BYML_MAX_TEXT  (32u * 1024u * 1024u) /* bytes of copied strings and keys */

typedef struct BymlNode BymlNode;
struct BymlNode {
    u8 type;
    u32 count;          /* children of an array or dict */
    BymlNode *kids;     /* count children */
    char **keys;        /* dict keys, one per child */
    char *str;          /* BYML_STR */
    union {
        bool b;
        s32 i;
        u32 u;          /* also the raw bits of a float */
        s64 i64;
        u64 u64;        /* also the raw bits of a double */
    } v;
};

typedef struct {
    u16 version;
    bool big_endian;
    BymlNode root;      /* BYML_ARRAY, BYML_DICT, or BYML_NULL for an empty document */
} BymlDoc;

/* Parses a document. Every offset and index is checked. On failure err says why. */
bool byml_parse(const u8 *buf, size_t size, BymlDoc *doc, char *err, size_t errsz);
/* Writes the document in the same version and byte order. *out is malloc'd. */
bool byml_write(const BymlDoc *doc, u8 **out, size_t *outlen, char *err, size_t errsz);
void byml_free(BymlDoc *doc);

bool byml_is_container(const BymlNode *n);
BymlNode *byml_dict_get(const BymlNode *dict, const char *key);
/* Replaces a string node's text. Returns false when out of memory. */
bool byml_set_str(BymlNode *n, const char *s);
float  byml_float(const BymlNode *n);
double byml_double(const BymlNode *n);
void byml_set_float(BymlNode *n, float f);
void byml_set_double(BymlNode *n, double d);
