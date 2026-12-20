// See search.h.
#include "search.h"
#include <string.h>

/* Latin-1 letters U+00C0..U+00FF without their accents ('\0': not a letter). */
static const char LATIN1[65] = "aaaaaaaceeeeiiiidnooooo\0ouuuuyts" "aaaaaaaceeeeiiiidnooooo\0ouuuuyty";

void search_norm(const char *in, char *out, size_t outsz)
{
    if (!outsz) return;
    size_t k = 0;
    bool space = true;   /* no space at the start */
    const unsigned char *s = (const unsigned char *)(in ? in : "");
    while (*s && k + 2 < outsz) {
        char c = 0;
        size_t adv = 1;
        if (*s == '\'') { s++; continue; }                   /* Luigi's: luigis */
        if (*s < 0x80) {
            if (*s >= 'A' && *s <= 'Z') c = (char)(*s + 32);
            else if ((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9')) c = (char)*s;
        } else if ((*s == 0xC3) && (s[1] & 0xC0) == 0x80) {
            c = LATIN1[(s[1] - 0x80) & 63];
            adv = 2;
        } else {
            /* another letter: kept as it is, whole, if it fits */
            size_t len = (*s & 0xE0) == 0xC0 ? 2 : (*s & 0xF0) == 0xE0 ? 3 : (*s & 0xF8) == 0xF0 ? 4 : 1;
            bool ok = len > 1;
            for (size_t i = 1; ok && i < len; i++) ok = (s[i] & 0xC0) == 0x80;
            if (ok && k + len + 1 < outsz) {
                bool punct = *s == 0xE2 && s[1] == 0x80;   /* ’ “ ” – — … and friends */
                if (punct && (s[2] == 0x98 || s[2] == 0x99)) { s += len; continue; }   /* ‘ ’ like ' */
                if (!punct) {
                    memcpy(out + k, s, len);
                    k += len;
                    space = false;
                } else if (!space) { out[k++] = ' '; space = true; }
                s += len;
                continue;
            }
            if (!ok) { s++; continue; }
            break;
        }
        if (c) { out[k++] = c; space = false; }
        else if (!space) { out[k++] = ' '; space = true; }
        s += adv;
    }
    while (k > 0 && out[k - 1] == ' ') k--;
    out[k] = '\0';
}

bool search_match(const char *name, const char *query)
{
    char n[512], q[256];
    search_norm(name, n + 1, sizeof(n) - 2);
    search_norm(query, q, sizeof(q));
    if (!q[0]) return false;
    n[0] = ' ';                       /* so a word can be found at the start too */
    size_t nl = strlen(n);
    n[nl] = ' ';
    n[nl + 1] = '\0';
    const char *w = q;
    while (*w) {
        const char *e = strchr(w, ' ');
        size_t len = e ? (size_t)(e - w) : strlen(w);
        char word[256];
        memcpy(word, w, len);
        word[len] = '\0';
        if (!strstr(n, word)) return false;   /* part of a word is fine: "mar" finds Mario */
        w += len;
        while (*w == ' ') w++;
    }
    return true;
}
