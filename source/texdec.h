#pragma once
/* Reading pictures out of a game's own files: Yaz0 and SARC containers and BNTX textures
 * (Tegra block-linear layout, RGBA8/BGRA8/R8/RG8 and BC1-BC5, BC7). Every function checks every
 * offset against the buffer size and gives up (false) on anything it doesn't understand. */
#include "common.h"

#define TEX_DIM_MAX   2048
#define TEX_OUT_MAX   (16u * 1024u * 1024u)   /* the most any one decode may allocate */

/* Yaz0: *out is malloc'd; the size in the header must be 1..max_out. */
bool yaz0_decode(const u8 *src, size_t n, u8 **out, size_t *outn, size_t max_out);

/* SARC archives (either byte order). sarc_count is -1 if b isn't one. name gets the entry's
 * path ("" if it has none); data points into b. */
int  sarc_count(const u8 *b, size_t n);
bool sarc_entry(const u8 *b, size_t n, int i, char *name, size_t namesz, const u8 **data, size_t *len);

/* Tegra X1 block-linear to linear. wblk/hblk are the size in blocks (pixels for plain formats),
 * bpp the bytes per block. dst must hold wblk * hblk * bpp bytes. False if src is too short. */
bool tex_deswizzle(const u8 *src, size_t srcn, u8 *dst, u32 wblk, u32 hblk, u32 bpp, u32 block_height_log2);

/* BNTX: decodes mip 0 of the texture named want (or the first one if want is NULL or not
 * there) into malloc'd RGBA (4 bytes a pixel, R G B A). */
bool bntx_decode(const u8 *b, size_t n, const char *want, u8 **rgba, int *w, int *h);

/* Box-filters an RGBA picture down so neither side is over max (no change if it already fits).
 * Returns the new malloc'd picture or NULL; *w and *h are updated. */
u8  *tex_shrink(const u8 *rgba, int *w, int *h, int max);
