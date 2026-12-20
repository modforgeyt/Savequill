#include "fields.h"
#include <errno.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void field_value_text(const Field *f, char *out, size_t outsz)
{
    switch (f->kind) {
        case FIELD_INT:
            if (f->choices && f->value >= f->min && f->value <= f->max && f->max - f->min < 100000)
                snprintf(out, outsz, "%s", f->choices[f->value - f->min]);
            else
                snprintf(out, outsz, "%" PRId64, f->value);
            break;
        case FIELD_FLOAT: snprintf(out, outsz, "%g", f->fvalue); break;
        case FIELD_BOOL:  snprintf(out, outsz, "%s", f->value ? "On" : "Off"); break;
        case FIELD_TEXT:
        case FIELD_LINK:  snprintf(out, outsz, "%s", f->text); break;
    }
}

static const char *skip_space(const char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    return s;
}

bool field_parse(Field *f, const char *in, char *why, size_t whysz)
{
    const char *s = skip_space(in);
    char *end = NULL;
    errno = 0;
    if (f->kind == FIELD_INT) {
        long long v = strtoll(s, &end, 10);
        if (end == s || *skip_space(end) || errno == ERANGE) {
            snprintf(why, whysz, "\"%s\" isn't a whole number.", in);
            return false;
        }
        if (v < f->min || v > f->max) {
            snprintf(why, whysz, "Pick a number from %" PRId64 " to %" PRId64 ".", f->min, f->max);
            return false;
        }
        if (v != f->value) { f->value = v; f->changed = true; }
        return true;
    }
    if (f->kind == FIELD_FLOAT) {
        double v = strtod(s, &end);
        if (end == s || *skip_space(end) || !isfinite(v) || (f->float32 && fabs(v) > FLT_MAX)) {
            snprintf(why, whysz, "\"%s\" isn't a number this value can hold.", in);
            return false;
        }
        if (f->float32) v = (double)(float)v;
        if (v != f->fvalue) { f->fvalue = v; f->changed = true; }
        return true;
    }
    snprintf(why, whysz, "This value can't be typed in.");
    return false;
}

void field_toggle(Field *f)
{
    if (f->kind != FIELD_BOOL) return;
    f->value = !f->value;
    f->changed = true;
}

int field_bulk(Field *f, int n)
{
    int changed = 0;
    for (int i = 0; i < n; i++) {
        if (!f[i].bulk) continue;
        s64 want = f[i].kind == FIELD_BOOL ? 1 : f[i].max;
        if ((f[i].kind == FIELD_BOOL || f[i].kind == FIELD_INT) && f[i].value != want) {
            f[i].value = want;
            f[i].changed = true;
            changed++;
        }
    }
    return changed;
}

int field_bulk_count(const Field *f, int n)
{
    int c = 0;
    for (int i = 0; i < n; i++) c += f[i].bulk;
    return c;
}

bool fields_changed(const Field *f, int n)
{
    for (int i = 0; i < n; i++)
        if (f[i].changed) return true;
    return false;
}

void field_int(Field *f, const char *label, const char *id, s64 value, s64 min, s64 max, bool bulk)
{
    memset(f, 0, sizeof(*f));
    snprintf(f->label, sizeof(f->label), "%s", label);
    snprintf(f->id, sizeof(f->id), "%s", id);
    f->kind = FIELD_INT;
    f->value = value;
    f->min = min;
    f->max = max;
    f->bulk = bulk;
}
