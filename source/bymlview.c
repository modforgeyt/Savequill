#include "bymlview.h"
#include "saves.h"
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A short readable name for a child: its key, or "#n" plus its Name for list entries. */
static void child_label(const BymlNode *c, u32 i, char *out, size_t outsz)
{
    char clean[64];
    if (c->type == BYML_DICT) {
        saves_copy_name(out, outsz, c->keys[i], 200);
        return;
    }
    const BymlNode *k = &c->kids[i];
    const BymlNode *name = byml_dict_get(k, "Name");
    if (name && name->type == BYML_STR) {
        saves_copy_name(clean, sizeof(clean), name->str, 200);
        snprintf(out, outsz, "#%u  %s", i + 1, clean);
    } else {
        snprintf(out, outsz, "#%u", i + 1);
    }
}

int bymlview_fields(const BymlNode *c, Field **out)
{
    *out = NULL;
    if (!byml_is_container(c)) return 0;
    if (c->count == 0) return 0;
    Field *f = calloc(c->count, sizeof(*f));
    if (!f) return -1;
    for (u32 i = 0; i < c->count; i++) {
        const BymlNode *k = &c->kids[i];
        Field *x = &f[i];
        child_label(c, i, x->label, sizeof(x->label));
        switch (k->type) {
            case BYML_ARRAY:
            case BYML_DICT:
                x->kind = FIELD_LINK;
                snprintf(x->text, sizeof(x->text), "%u %s", k->count, k->count == 1 ? "item" : "items");
                break;
            case BYML_BOOL:
                x->kind = FIELD_BOOL;
                x->value = k->v.b;
                x->max = 1;
                x->bulk = true;
                break;
            case BYML_INT:
                x->kind = FIELD_INT;
                x->value = k->v.i;
                x->min = INT32_MIN;
                x->max = INT32_MAX;
                break;
            case BYML_UINT:
                x->kind = FIELD_INT;
                x->value = k->v.u;
                x->max = UINT32_MAX;
                break;
            case BYML_INT64:
                x->kind = FIELD_INT;
                x->value = k->v.i64;
                x->min = INT64_MIN;
                x->max = INT64_MAX;
                break;
            case BYML_UINT64:
                if (k->v.u64 > INT64_MAX) {
                    x->kind = FIELD_TEXT;
                    snprintf(x->text, sizeof(x->text), "%" PRIu64, k->v.u64);
                } else {
                    x->kind = FIELD_INT;
                    x->value = (s64)k->v.u64;
                    x->max = INT64_MAX;
                }
                break;
            case BYML_FLOAT:
                x->kind = FIELD_FLOAT;
                x->float32 = true;
                x->fvalue = byml_float(k);
                break;
            case BYML_DOUBLE:
                x->kind = FIELD_FLOAT;
                x->fvalue = byml_double(k);
                break;
            case BYML_STR:
                x->kind = FIELD_TEXT;
                if (k->str[0]) saves_copy_name(x->text, sizeof(x->text), k->str, 200);
                else snprintf(x->text, sizeof(x->text), "(empty)");
                break;
            default:
                x->kind = FIELD_TEXT;
                snprintf(x->text, sizeof(x->text), "(nothing)");
                break;
        }
    }
    *out = f;
    return (int)c->count;
}

void bymlview_apply(BymlNode *c, const Field *f, int n)
{
    if (!byml_is_container(c)) return;
    for (int i = 0; i < n && (u32)i < c->count; i++) {
        if (!f[i].changed) continue;
        BymlNode *k = &c->kids[i];
        switch (k->type) {
            case BYML_BOOL:   if (f[i].kind == FIELD_BOOL) k->v.b = f[i].value != 0; break;
            case BYML_INT:    if (f[i].kind == FIELD_INT && f[i].value >= INT32_MIN && f[i].value <= INT32_MAX) k->v.i = (s32)f[i].value; break;
            case BYML_UINT:   if (f[i].kind == FIELD_INT && f[i].value >= 0 && f[i].value <= UINT32_MAX) k->v.u = (u32)f[i].value; break;
            case BYML_INT64:  if (f[i].kind == FIELD_INT) k->v.i64 = f[i].value; break;
            case BYML_UINT64: if (f[i].kind == FIELD_INT && f[i].value >= 0) k->v.u64 = (u64)f[i].value; break;
            case BYML_FLOAT:  if (f[i].kind == FIELD_FLOAT) byml_set_float(k, (float)f[i].fvalue); break;
            case BYML_DOUBLE: if (f[i].kind == FIELD_FLOAT) byml_set_double(k, f[i].fvalue); break;
            default: break;
        }
    }
}
