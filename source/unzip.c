/* Minimal .zip reader. Format: PKWARE APPNOTE.TXT (local headers, central directory, end record). */
#include "unzip.h"
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static u16 rd16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

static bool read_at(FILE *f, u64 off, void *buf, size_t n)
{
    if (fseeko(f, (off_t)off, SEEK_SET) != 0) return false;
    return fread(buf, 1, n, f) == n;
}

const char *zip_err(int e)
{
    switch (e) {
        case ZIP_OK: return "OK";
        case ZIP_IO: return "Couldn't read or write a file.";
        case ZIP_NOT_ZIP: return "This file isn't a zip file.";
        case ZIP_BAD: return "The zip file is damaged or malformed.";
        case ZIP_UNSUPPORTED: return "The zip file uses a feature this app doesn't support (encryption, zip64 or an unusual compression).";
        case ZIP_TOO_MANY: return "The zip file has too many entries.";
        case ZIP_NOMEM: return "Out of memory.";
        case ZIP_CRC: return "A file in the zip didn't match its checksum.";
        case ZIP_SIZE: return "A file in the zip didn't match its listed size.";
        default: return "Unknown zip error.";
    }
}

void zip_close(Zip *z)
{
    if (z->f) fclose(z->f);
    free(z->e);
    memset(z, 0, sizeof(*z));
}

static int find_eocd(Zip *z, u64 *eocd)
{
    size_t span = z->fsize < 65557 ? (size_t)z->fsize : 65557;
    if (span < 22) return ZIP_NOT_ZIP;
    u8 *buf = calloc(1, span);   /* zeroed only to keep the analyzer quiet */
    if (!buf) return ZIP_NOMEM;
    u64 base = z->fsize - span;
    if (!read_at(z->f, base, buf, span)) { free(buf); return ZIP_IO; }
    int r = ZIP_NOT_ZIP;
    for (size_t i = span - 22 + 1; i-- > 0;) {
        if (rd32(buf + i) != 0x06054b50) continue;
        u16 clen = rd16(buf + i + 20);
        if (base + i + 22 + clen == z->fsize) { *eocd = base + i; r = ZIP_OK; break; }
    }
    free(buf);
    return r;
}

int zip_open(Zip *z, const char *path)
{
    memset(z, 0, sizeof(*z));
    z->f = fopen(path, "rb");
    if (!z->f) return ZIP_IO;
    if (fseeko(z->f, 0, SEEK_END) != 0) { zip_close(z); return ZIP_IO; }
    off_t sz = ftello(z->f);
    if (sz < 22) { zip_close(z); return ZIP_NOT_ZIP; }
    z->fsize = (u64)sz;
    u64 eo = 0;
    int r = find_eocd(z, &eo);
    if (r != ZIP_OK) { zip_close(z); return r; }
    u8 h[22];
    if (!read_at(z->f, eo, h, 22)) { zip_close(z); return ZIP_IO; }
    u16 disk = rd16(h + 4), cddisk = rd16(h + 6), here = rd16(h + 8), total = rd16(h + 10);
    u32 cdsize = rd32(h + 12), cdoff = rd32(h + 16);
    if (total == 0xFFFF || cdsize == 0xFFFFFFFFu || cdoff == 0xFFFFFFFFu) { zip_close(z); return ZIP_UNSUPPORTED; }
    if (disk != 0 || cddisk != 0 || here != total) { zip_close(z); return ZIP_UNSUPPORTED; }
    if ((u64)cdoff + cdsize > eo) { zip_close(z); return ZIP_BAD; }
    if (total > ZIP_MAX_ENTRIES) { zip_close(z); return ZIP_TOO_MANY; }
    z->cd_off = cdoff;
    z->e = calloc(total ? total : 1, sizeof(ZipEntry));
    if (!z->e) { zip_close(z); return ZIP_NOMEM; }
    u8 *cd = calloc(1, cdsize ? cdsize : 1);
    if (!cd) { zip_close(z); return ZIP_NOMEM; }
    if (cdsize && !read_at(z->f, cdoff, cd, cdsize)) { free(cd); zip_close(z); return ZIP_IO; }
    size_t p = 0;
    r = ZIP_OK;
    for (int i = 0; i < total && r == ZIP_OK; i++) {
        if (p + 46 > cdsize || rd32(cd + p) != 0x02014b50) { r = ZIP_BAD; break; }
        const u8 *c = cd + p;
        ZipEntry *e = &z->e[i];
        u16 made = rd16(c + 4);
        e->flags = rd16(c + 8);
        e->method = rd16(c + 10);
        e->crc = rd32(c + 16);
        u32 cs = rd32(c + 20), us = rd32(c + 24);
        u16 nl = rd16(c + 28), xl = rd16(c + 30), kl = rd16(c + 32);
        u16 dstart = rd16(c + 34);
        u32 ext = rd32(c + 38), lo = rd32(c + 42);
        if (cs == 0xFFFFFFFFu || us == 0xFFFFFFFFu || lo == 0xFFFFFFFFu || dstart != 0) { r = ZIP_UNSUPPORTED; break; }
        if (p + 46 + (size_t)nl + xl + kl > cdsize) { r = ZIP_BAD; break; }
        if (nl == 0 || nl >= ZIP_NAME_MAX) { r = ZIP_BAD; break; }
        memcpy(e->name, c + 46, nl);
        e->name[nl] = '\0';
        if (memchr(e->name, 0, nl)) { r = ZIP_BAD; break; }
        e->csize = cs;
        e->usize = us;
        e->local_off = lo;
        e->is_dir = e->name[nl - 1] == '/';
        e->is_link = (made >> 8) == 3 && ((ext >> 16) & 0170000) == 0120000;
        if (e->flags & 1) { r = ZIP_UNSUPPORTED; break; }               /* encrypted */
        if (!e->is_dir && e->method != 0 && e->method != 8) { r = ZIP_UNSUPPORTED; break; }
        if (e->method == 0 && cs != us) { r = ZIP_BAD; break; }
        if ((u64)lo + 30 > cdoff) { r = ZIP_BAD; break; }
        p += 46 + (size_t)nl + xl + kl;
    }
    free(cd);
    if (r != ZIP_OK) { zip_close(z); return r; }
    z->count = total;
    return ZIP_OK;
}

static int data_start(Zip *z, const ZipEntry *e, u64 *start)
{
    u8 h[30];
    if (!read_at(z->f, e->local_off, h, 30)) return ZIP_IO;
    if (rd32(h) != 0x04034b50) return ZIP_BAD;
    if (rd16(h + 6) & 1) return ZIP_UNSUPPORTED;
    u64 s = e->local_off + 30 + rd16(h + 26) + rd16(h + 28);
    if (s + e->csize > z->cd_off) return ZIP_BAD;
    *start = s;
    return ZIP_OK;
}

int zip_extract(Zip *z, int i, const char *dst_path)
{
    if (i < 0 || i >= z->count) return ZIP_BAD;
    const ZipEntry *e = &z->e[i];
    if (e->is_dir || e->is_link) return ZIP_BAD;
    u64 start;
    int r = data_start(z, e, &start);
    if (r != ZIP_OK) return r;
    if (fseeko(z->f, (off_t)start, SEEK_SET) != 0) return ZIP_IO;
    FILE *out = NULL;
    if (dst_path && !(out = fopen(dst_path, "wb"))) return ZIP_IO;
    enum { CH = 64 * 1024 };
    u8 *in = malloc(CH), *ob = malloc(CH);
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    bool zinit = false;
    if (!in || !ob) r = ZIP_NOMEM;
    if (r == ZIP_OK && e->method == 8) {
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) r = ZIP_NOMEM;
        else zinit = true;
    }
    u64 left_in = e->csize, written = 0;
    uLong crc = crc32(0L, Z_NULL, 0);
    bool done = false;
    while (r == ZIP_OK && !done) {
        size_t want = left_in > CH ? CH : (size_t)left_in;
        size_t got = want ? fread(in, 1, want, z->f) : 0;
        if (got != want) { r = ZIP_IO; break; }
        left_in -= got;
        if (e->method == 0) {
            if (out && got && fwrite(in, 1, got, out) != got) { r = ZIP_IO; break; }
            crc = crc32(crc, in, (uInt)got);
            written += got;
            done = left_in == 0;
            continue;
        }
        zs.next_in = in;
        zs.avail_in = (uInt)got;
        do {
            zs.next_out = ob;
            zs.avail_out = CH;
            int zr = inflate(&zs, Z_NO_FLUSH);
            if (zr != Z_OK && zr != Z_STREAM_END && !(zr == Z_BUF_ERROR && zs.avail_in == 0)) { r = ZIP_BAD; break; }
            size_t have = CH - zs.avail_out;
            if (written + have > e->usize) { r = ZIP_SIZE; break; }
            if (out && have && fwrite(ob, 1, have, out) != have) { r = ZIP_IO; break; }
            crc = crc32(crc, ob, (uInt)have);
            written += have;
            if (zr == Z_STREAM_END) { done = true; break; }
        } while (zs.avail_out == 0 || zs.avail_in > 0);
        if (r == ZIP_OK && !done && left_in == 0) r = ZIP_BAD; /* ran out of data before the end */
    }
    if (zinit) inflateEnd(&zs);
    free(in);
    free(ob);
    if (out && fclose(out) != 0 && r == ZIP_OK) r = ZIP_IO;
    if (r == ZIP_OK && written != e->usize) r = ZIP_SIZE;
    if (r == ZIP_OK && (u32)crc != e->crc) r = ZIP_CRC;
    if (r != ZIP_OK && dst_path) remove(dst_path);
    return r;
}

int zip_check(Zip *z, int i) { return zip_extract(z, i, NULL); }
