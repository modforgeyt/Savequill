#include "texdec.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* bcdec (github.com/iOrange/bcdec, MIT or Unlicense, see the end of bcdec.h): BC1-BC5 and BC7
 * block decoders. It reads exactly one block and writes one 4x4 block; it allocates nothing. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#define BCDEC_STATIC
#define BCDEC_IMPLEMENTATION
#include "bcdec.h"
#pragma GCC diagnostic pop

static u32 rd16(const u8 *p, bool be) { return be ? (u32)p[0] << 8 | p[1] : (u32)p[1] << 8 | p[0]; }
static u32 rd32(const u8 *p, bool be)
{
    return be ? (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]
              : (u32)p[3] << 24 | (u32)p[2] << 16 | (u32)p[1] << 8 | p[0];
}
static u64 rd64le(const u8 *p) { return (u64)rd32(p, false) | (u64)rd32(p + 4, false) << 32; }

/* ---------- Yaz0 ---------- */

bool yaz0_decode(const u8 *src, size_t n, u8 **out, size_t *outn, size_t max_out)
{
    *out = NULL;
    *outn = 0;
    if (!src || n < 16 || memcmp(src, "Yaz0", 4)) return false;
    size_t size = rd32(src + 4, true);
    if (size == 0 || size > max_out) return false;
    u8 *o = malloc(size);
    if (!o) return false;
    size_t s = 16, d = 0;
    while (d < size) {
        if (s >= n) goto bad;
        u8 code = src[s++];
        for (int bit = 7; bit >= 0 && d < size; bit--) {
            if (code >> bit & 1) {
                if (s >= n) goto bad;
                o[d++] = src[s++];
                continue;
            }
            if (s + 2 > n) goto bad;
            u32 b1 = src[s], b2 = src[s + 1];
            s += 2;
            size_t dist = ((b1 & 0x0F) << 8 | b2) + 1, len = b1 >> 4;
            if (len == 0) {
                if (s >= n) goto bad;
                len = (size_t)src[s++] + 0x12;
            } else {
                len += 2;
            }
            if (dist > d) goto bad;
            for (size_t k = 0; k < len && d < size; k++, d++) o[d] = o[d - dist];   /* may overlap */
        }
    }
    *out = o;
    *outn = size;
    return true;
bad:
    free(o);
    return false;
}

/* ---------- SARC ---------- */

typedef struct { bool be; size_t data_off, nodes, count, names, names_end; } Sarc;

static bool sarc_open(const u8 *b, size_t n, Sarc *s)
{
    if (!b || n < 0x14 + 0x0C || memcmp(b, "SARC", 4)) return false;
    if (b[6] == 0xFE && b[7] == 0xFF) s->be = true;
    else if (b[6] == 0xFF && b[7] == 0xFE) s->be = false;
    else return false;
    size_t hl = rd16(b + 4, s->be);
    s->data_off = rd32(b + 0x0C, s->be);
    if (hl < 0x14 || hl + 0x0C > n || s->data_off > n) return false;
    const u8 *fat = b + hl;
    if (memcmp(fat, "SFAT", 4)) return false;
    size_t fl = rd16(fat + 4, s->be);
    s->count = rd16(fat + 6, s->be);
    s->nodes = hl + fl;
    if (fl < 0x0C || s->nodes > n || s->count > (n - s->nodes) / 16) return false;
    size_t fnt = s->nodes + s->count * 16;
    if (fnt + 8 > n || memcmp(b + fnt, "SFNT", 4)) return false;
    size_t nl = rd16(b + fnt + 4, s->be);
    if (nl < 8 || fnt + nl > n) return false;
    s->names = fnt + nl;
    s->names_end = s->data_off > s->names ? s->data_off : n;
    return true;
}

int sarc_count(const u8 *b, size_t n)
{
    Sarc s;
    return sarc_open(b, n, &s) ? (int)s.count : -1;
}

bool sarc_entry(const u8 *b, size_t n, int i, char *name, size_t namesz, const u8 **data, size_t *len)
{
    Sarc s;
    if (namesz) name[0] = '\0';
    *data = NULL;
    *len = 0;
    if (!sarc_open(b, n, &s) || i < 0 || (size_t)i >= s.count) return false;
    const u8 *node = b + s.nodes + (size_t)i * 16;
    u32 attr = rd32(node + 4, s.be);
    size_t start = rd32(node + 8, s.be), end = rd32(node + 12, s.be);
    if (end < start || s.data_off + end > n) return false;
    if (attr >> 24 && namesz) {
        size_t off = s.names + (size_t)(attr & 0xFFFF) * 4, k = 0;
        while (off + k < s.names_end && b[off + k] && k + 1 < namesz) { name[k] = (char)b[off + k]; k++; }
        name[k] = '\0';
    }
    *data = b + s.data_off + start;
    *len = end - start;
    return true;
}

/* ---------- Tegra block-linear ---------- */

static size_t round_up(size_t x, size_t a) { return (x + a - 1) / a * a; }

bool tex_deswizzle(const u8 *src, size_t srcn, u8 *dst, u32 wblk, u32 hblk, u32 bpp, u32 block_height_log2)
{
    if (!src || !dst || !wblk || !hblk || !bpp || bpp > 16 || block_height_log2 > 5) return false;
    const size_t bh = (size_t)1 << block_height_log2;
    const size_t gobs_w = round_up((size_t)wblk * bpp, 64) / 64;
    for (size_t y = 0; y < hblk; y++) {
        for (size_t x = 0; x < wblk; x++) {
            size_t xb = x * bpp;
            size_t gob = (y / (8 * bh)) * 512 * bh * gobs_w + (xb / 64) * 512 * bh + (y % (8 * bh) / 8) * 512;
            size_t a = gob + (xb % 64) / 32 * 256 + (y % 8) / 2 * 64 + (xb % 32) / 16 * 32 + (y % 2) * 16 + xb % 16;
            if (a > srcn || bpp > srcn - a) return false;
            memcpy(dst + (y * wblk + x) * bpp, src + a, bpp);
        }
    }
    return true;
}

/* ---------- BNTX ---------- */

enum { FMT_R8 = 0x02, FMT_RG8 = 0x09, FMT_RGBA8 = 0x0B, FMT_BGRA8 = 0x0C,
       FMT_BC1 = 0x1A, FMT_BC2 = 0x1B, FMT_BC3 = 0x1C, FMT_BC4 = 0x1D, FMT_BC5 = 0x1E, FMT_BC7 = 0x20 };

static bool fmt_info(u32 type, u32 *bpp, bool *block)
{
    *block = true;
    switch (type) {
    case FMT_BC1: case FMT_BC4: *bpp = 8; return true;
    case FMT_BC2: case FMT_BC3: case FMT_BC5: case FMT_BC7: *bpp = 16; return true;
    case FMT_R8: *bpp = 1; break;
    case FMT_RG8: *bpp = 2; break;
    case FMT_RGBA8: case FMT_BGRA8: *bpp = 4; break;
    default: return false;   /* ASTC and the rest: not supported */
    }
    *block = false;
    return true;
}

/* One block or pixel to RGBA at out (pitch in bytes). */
static void put_unit(u32 type, const u8 *u, u8 *out, size_t pitch)
{
    u8 tmp[4 * 4 * 4];
    switch (type) {
    case FMT_BC1: bcdec_bc1(u, out, (int)pitch); return;
    case FMT_BC2: bcdec_bc2(u, out, (int)pitch); return;
    case FMT_BC3: bcdec_bc3(u, out, (int)pitch); return;
    case FMT_BC7: bcdec_bc7(u, out, (int)pitch); return;
    case FMT_BC4:
        bcdec_bc4(u, tmp, 4);
        for (int y = 0; y < 4; y++)
            for (int x = 0; x < 4; x++) {
                u8 *p = out + y * pitch + x * 4;
                p[0] = tmp[y * 4 + x]; p[1] = 0; p[2] = 0; p[3] = 255;
            }
        return;
    case FMT_BC5:
        bcdec_bc5(u, tmp, 8);
        for (int y = 0; y < 4; y++)
            for (int x = 0; x < 4; x++) {
                u8 *p = out + y * pitch + x * 4;
                p[0] = tmp[y * 8 + x * 2]; p[1] = tmp[y * 8 + x * 2 + 1]; p[2] = 0; p[3] = 255;
            }
        return;
    case FMT_R8: out[0] = u[0]; out[1] = 0; out[2] = 0; out[3] = 255; return;
    case FMT_RG8: out[0] = u[0]; out[1] = u[1]; out[2] = 0; out[3] = 255; return;
    case FMT_RGBA8: memcpy(out, u, 4); return;
    case FMT_BGRA8: out[0] = u[2]; out[1] = u[1]; out[2] = u[0]; out[3] = u[3]; return;
    }
}

/* Channel selectors: 0 zero, 1 one, 2..5 red, green, blue, alpha of the decoded colour. */
static void apply_comp_sel(u8 *rgba, size_t px, u32 sel)
{
    u8 s[4] = { (u8)sel, (u8)(sel >> 8), (u8)(sel >> 16), (u8)(sel >> 24) };
    if (s[0] == 2 && s[1] == 3 && s[2] == 4 && s[3] == 5) return;   /* already R G B A */
    for (int c = 0; c < 4; c++) if (s[c] > 5) return;               /* unknown: leave it */
    for (size_t i = 0; i < px; i++) {
        u8 *p = rgba + i * 4, in[4] = { p[0], p[1], p[2], p[3] };
        for (int c = 0; c < 4; c++) p[c] = s[c] == 0 ? 0 : s[c] == 1 ? 255 : in[s[c] - 2];
    }
}

static bool cstr_at(const u8 *b, size_t n, u64 off, char *out, size_t outsz)
{
    /* BNTX names: a u16 length, then the bytes */
    if (off > n || n - off < 2 || !outsz) return false;
    size_t len = rd16(b + off, false), k;
    if (len > n - off - 2) return false;
    for (k = 0; k < len && k + 1 < outsz; k++) out[k] = (char)b[off + 2 + k];
    out[k] = '\0';
    return true;
}

bool bntx_decode(const u8 *b, size_t n, const char *want, u8 **rgba, int *w, int *h)
{
    *rgba = NULL;
    *w = *h = 0;
    if (!b || n < 0x40 || memcmp(b, "BNTX\0\0\0\0", 8)) return false;
    if (!(b[0x0C] == 0xFF && b[0x0D] == 0xFE)) return false;          /* the Switch's are little endian */
    if (memcmp(b + 0x20, "NX  ", 4)) return false;
    u32 count = rd32(b + 0x24, false);
    u64 info = rd64le(b + 0x28);
    if (count == 0 || count > 4096 || info > n || (n - info) / 8 < count) return false;
    u64 brti = 0;
    for (u32 t = 0; t < count; t++) {
        u64 p = rd64le(b + info + (size_t)t * 8);
        if (p > n || n - p < 0x90 || memcmp(b + p, "BRTI", 4)) continue;
        if (!brti) brti = p;                                            /* the first good one */
        char name[96];
        if (want && cstr_at(b, n, rd64le(b + p + 0x60), name, sizeof(name)) && !strcasecmp(name, want)) { brti = p; break; }
        if (!want) break;
    }
    if (!brti) return false;
    const u8 *t = b + brti;
    u32 tile = rd16(t + 0x12, false), mips = rd16(t + 0x16, false), fmt = rd32(t + 0x1C, false);
    s32 tw = (s32)rd32(t + 0x24, false), th = (s32)rd32(t + 0x28, false);
    u32 layout = rd32(t + 0x34, false), image_size = rd32(t + 0x50, false), comp = rd32(t + 0x58, false);
    u64 ptrs = rd64le(t + 0x70);
    u32 type = fmt >> 8, variant = fmt & 0xFF;
    if (tw < 1 || th < 1 || tw > TEX_DIM_MAX || th > TEX_DIM_MAX || mips < 1 || tile > 1) return false;
    if (variant != 0x01 && variant != 0x06) return false;              /* UNORM or SRGB only */
    u32 bpp;
    bool block;
    if (!fmt_info(type, &bpp, &block)) return false;
    if (ptrs > n || n - ptrs < 8) return false;
    u64 data = rd64le(b + ptrs);
    if (data > n || image_size == 0 || image_size > n - data) return false;
    u32 bw = block ? 4 : 1;
    u32 wblk = ((u32)tw + bw - 1) / bw, hblk = ((u32)th + bw - 1) / bw;
    size_t lin_size = (size_t)wblk * hblk * bpp;
    if (lin_size > TEX_OUT_MAX || (size_t)tw * (size_t)th * 4 > TEX_OUT_MAX) return false;
    u8 *lin = malloc(lin_size);
    if (!lin) return false;
    bool ok;
    if (tile == 1) {                                                   /* linear: rows padded to 32 bytes */
        size_t pitch = round_up((size_t)wblk * bpp, 32);
        ok = pitch * hblk <= image_size;
        for (u32 y = 0; ok && y < hblk; y++) memcpy(lin + (size_t)y * wblk * bpp, b + data + y * pitch, (size_t)wblk * bpp);
    } else {
        ok = tex_deswizzle(b + data, image_size, lin, wblk, hblk, bpp, layout & 7);
    }
    /* decode into a buffer padded to whole blocks, then crop */
    size_t pw = (size_t)wblk * bw, ph = (size_t)hblk * bw;
    u8 *pad = ok ? malloc(pw * ph * 4) : NULL;
    u8 *out = pad ? malloc((size_t)tw * (size_t)th * 4) : NULL;
    if (!out) { free(lin); free(pad); return false; }
    for (u32 y = 0; y < hblk; y++)
        for (u32 x = 0; x < wblk; x++)
            put_unit(type, lin + ((size_t)y * wblk + x) * bpp, pad + ((size_t)y * bw * pw + (size_t)x * bw) * 4, pw * 4);
    for (s32 y = 0; y < th; y++) memcpy(out + (size_t)y * tw * 4, pad + (size_t)y * pw * 4, (size_t)tw * 4);
    free(lin);
    free(pad);
    apply_comp_sel(out, (size_t)tw * th, comp);
    *rgba = out;
    *w = tw;
    *h = th;
    return true;
}

u8 *tex_shrink(const u8 *rgba, int *w, int *h, int max)
{
    if (!rgba || *w < 1 || *h < 1 || max < 1) return NULL;
    int sw = *w, sh = *h, f = 1;
    while ((sw + f - 1) / f > max || (sh + f - 1) / f > max) f++;
    int dw = (sw + f - 1) / f, dh = (sh + f - 1) / f;
    u8 *o = malloc((size_t)dw * dh * 4);
    if (!o) return NULL;
    for (int y = 0; y < dh; y++)
        for (int x = 0; x < dw; x++) {
            u32 acc[4] = { 0 }, cnt = 0;
            for (int yy = y * f; yy < y * f + f && yy < sh; yy++)
                for (int xx = x * f; xx < x * f + f && xx < sw; xx++, cnt++)
                    for (int c = 0; c < 4; c++) acc[c] += rgba[((size_t)yy * sw + xx) * 4 + c];
            for (int c = 0; c < 4; c++) o[((size_t)y * dw + x) * 4 + c] = (u8)(acc[c] / (cnt ? cnt : 1));
        }
    *w = dw;
    *h = dh;
    return o;
}
