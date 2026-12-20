// See mtp.h. Written from the MTP 1.1 specification (USB Implementers Forum).
#include "mtp.h"
#include "fsutil.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* container types */
enum { CT_COMMAND = 1, CT_DATA = 2, CT_RESPONSE = 3 };

/* operations */
enum {
    OP_GET_DEVICE_INFO = 0x1001, OP_OPEN_SESSION = 0x1002, OP_CLOSE_SESSION = 0x1003,
    OP_GET_STORAGE_IDS = 0x1004, OP_GET_STORAGE_INFO = 0x1005, OP_GET_NUM_OBJECTS = 0x1006,
    OP_GET_OBJECT_HANDLES = 0x1007, OP_GET_OBJECT_INFO = 0x1008, OP_GET_OBJECT = 0x1009,
    OP_DELETE_OBJECT = 0x100B, OP_SEND_OBJECT_INFO = 0x100C, OP_SEND_OBJECT = 0x100D,
    OP_GET_DEVICE_PROP_DESC = 0x1014, OP_GET_DEVICE_PROP_VALUE = 0x1015, OP_GET_PARTIAL_OBJECT = 0x101B,
    OP_GET_OBJECT_PROPS_SUPPORTED = 0x9801, OP_GET_OBJECT_PROP_DESC = 0x9802, OP_GET_OBJECT_PROP_VALUE = 0x9803,
};
static const u16 OPS[] = {
    OP_GET_DEVICE_INFO, OP_OPEN_SESSION, OP_CLOSE_SESSION, OP_GET_STORAGE_IDS, OP_GET_STORAGE_INFO,
    OP_GET_NUM_OBJECTS, OP_GET_OBJECT_HANDLES, OP_GET_OBJECT_INFO, OP_GET_OBJECT, OP_DELETE_OBJECT,
    OP_SEND_OBJECT_INFO, OP_SEND_OBJECT, OP_GET_DEVICE_PROP_DESC, OP_GET_DEVICE_PROP_VALUE,
    OP_GET_PARTIAL_OBJECT, OP_GET_OBJECT_PROPS_SUPPORTED, OP_GET_OBJECT_PROP_DESC, OP_GET_OBJECT_PROP_VALUE,
};

/* responses */
enum {
    RC_OK = 0x2001, RC_GENERAL_ERROR = 0x2002, RC_SESSION_NOT_OPEN = 0x2003, RC_NOT_SUPPORTED = 0x2005,
    RC_INCOMPLETE = 0x2007, RC_INVALID_STORAGE = 0x2008, RC_INVALID_HANDLE = 0x2009,
    RC_DEVICE_PROP_NOT_SUPPORTED = 0x200A, RC_STORE_FULL = 0x200C, RC_WRITE_PROTECTED = 0x200D,
    RC_ACCESS_DENIED = 0x200F, RC_NO_VALID_OBJECT_INFO = 0x2015, RC_INVALID_PARENT = 0x201A,
    RC_INVALID_PARAMETER = 0x201D, RC_SESSION_ALREADY_OPEN = 0x201E,
    RC_INVALID_PROP_CODE = 0xA801, RC_OBJECT_TOO_LARGE = 0xA809,
};

/* formats, properties, data types */
enum { FMT_UNDEFINED = 0x3000, FMT_FOLDER = 0x3001 };
enum {
    PR_STORAGE_ID = 0xDC01, PR_FORMAT = 0xDC02, PR_PROTECTION = 0xDC03, PR_SIZE = 0xDC04,
    PR_FILE_NAME = 0xDC07, PR_DATE_MODIFIED = 0xDC09, PR_PARENT = 0xDC0B, PR_PUID = 0xDC41, PR_NAME = 0xDC44,
};
static const u16 PROPS[] = { PR_STORAGE_ID, PR_FORMAT, PR_PROTECTION, PR_SIZE, PR_FILE_NAME, PR_DATE_MODIFIED,
                             PR_PARENT, PR_PUID, PR_NAME };
enum { DT_U16 = 0x0004, DT_U32 = 0x0006, DT_U64 = 0x0008, DT_U128 = 0x000A, DT_STR = 0xFFFF };
#define DP_FRIENDLY_NAME 0xD402
#define STORAGE_ID 0x00010001u
#define ROOT 0xFFFFFFFFu
#define H_OUT 1u           /* the From Switch folder */
#define H_IN  2u           /* the To Switch folder */
#define MAX_OBJ (XF_MAX_FILES * 2)
#define NAME "Savequill"

typedef struct {
    bool used;
    int folder;
    u32 handle;
    char name[XF_NAME];
} Obj;

typedef struct {
    const MtpIo *io;
    u8 *buf;               /* MTP_BUF bytes: the transfer buffer */
    u8 *ds;                /* dataset being built */
    size_t dslen, dsoff;
    bool ds_over;
    bool session;
    u32 session_id, tid;
    Obj obj[MAX_OBJ];
    u32 next_handle;
    /* a file the PC announced with SendObjectInfo */
    bool pending;
    u32 pending_handle;
    char pending_name[XF_NAME];
    u64 pending_size;
} Mtp;

#define DS_MAX 32768

static void ev(Mtp *m, int e, const char *text, u64 done, u64 total)
{
    if (m->io->event) m->io->event(m->io->ud, e, text, done, total);
}

/* ---------- little-endian helpers ---------- */

static void wr16(u8 *p, u16 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void wr32(u8 *p, u32 v) { for (int i = 0; i < 4; i++) p[i] = (u8)(v >> (8 * i)); }
static u16 rd16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

static void put(Mtp *m, const void *p, size_t n)
{
    if (m->dslen + n > DS_MAX) { m->ds_over = true; return; }
    memcpy(m->ds + m->dslen, p, n);
    m->dslen += n;
}
static void put8(Mtp *m, u8 v) { put(m, &v, 1); }
static void put16(Mtp *m, u16 v) { u8 b[2]; wr16(b, v); put(m, b, 2); }
static void put32(Mtp *m, u32 v) { u8 b[4]; wr32(b, v); put(m, b, 4); }
static void put64(Mtp *m, u64 v) { put32(m, (u32)v); put32(m, (u32)(v >> 32)); }

/* An MTP string: a count of UTF-16 units including the ending zero (at most 255), then the units. */
static void put_str(Mtp *m, const char *s)
{
    u16 units[255];
    int n = 0;
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    while (*p && n < 252) {
        u32 c;
        size_t len;
        if (*p < 0x80) { c = *p; len = 1; }
        else if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { c = (u32)(*p & 0x1F) << 6 | (p[1] & 0x3F); len = 2; }
        else if ((*p & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
            c = (u32)(*p & 0x0F) << 12 | (u32)(p[1] & 0x3F) << 6 | (p[2] & 0x3F); len = 3;
        } else if ((*p & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
            c = (u32)(*p & 0x07) << 18 | (u32)(p[1] & 0x3F) << 12 | (u32)(p[2] & 0x3F) << 6 | (p[3] & 0x3F); len = 4;
        } else { c = '?'; len = 1; }
        if (c > 0x10FFFF) c = '?';
        if (c >= 0x10000) {
            c -= 0x10000;
            units[n++] = (u16)(0xD800 | (c >> 10));
            units[n++] = (u16)(0xDC00 | (c & 0x3FF));
        } else {
            units[n++] = (u16)(c >= 0xD800 && c <= 0xDFFF ? '?' : c);
        }
        p += len;
    }
    if (n == 0) { put8(m, 0); return; }
    put8(m, (u8)(n + 1));
    for (int i = 0; i < n; i++) put16(m, units[i]);
    put16(m, 0);
}

/* Reads an MTP string at *pos of b (len bytes) into UTF-8 out. False if it runs past the end or is broken. */
static bool get_str(const u8 *b, size_t len, size_t *pos, char *out, size_t outsz)
{
    if (*pos >= len || !outsz) return false;
    u8 n = b[(*pos)++];
    if ((size_t)n * 2 > len - *pos) return false;
    size_t k = 0;
    bool ok = true;
    for (int i = 0; i < n; i++) {
        u32 c = rd16(b + *pos + 2 * i);
        if (c == 0) { if (i != n - 1) ok = false; break; }
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n) {
            u32 lo = rd16(b + *pos + 2 * (i + 1));
            if (lo < 0xDC00 || lo > 0xDFFF) { ok = false; break; }
            c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
            i++;
        } else if (c >= 0xD800 && c <= 0xDFFF) { ok = false; break; }
        u8 e[4];
        size_t el;
        if (c < 0x80) { e[0] = (u8)c; el = 1; }
        else if (c < 0x800) { e[0] = (u8)(0xC0 | c >> 6); e[1] = (u8)(0x80 | (c & 0x3F)); el = 2; }
        else if (c < 0x10000) { e[0] = (u8)(0xE0 | c >> 12); e[1] = (u8)(0x80 | ((c >> 6) & 0x3F)); e[2] = (u8)(0x80 | (c & 0x3F)); el = 3; }
        else { e[0] = (u8)(0xF0 | c >> 18); e[1] = (u8)(0x80 | ((c >> 12) & 0x3F)); e[2] = (u8)(0x80 | ((c >> 6) & 0x3F)); e[3] = (u8)(0x80 | (c & 0x3F)); el = 4; }
        if (k + el >= outsz) { ok = false; break; }
        memcpy(out + k, e, el);
        k += el;
    }
    out[k] = '\0';
    *pos += (size_t)n * 2;
    return ok;
}

static void put_arr16(Mtp *m, const u16 *v, size_t n) { put32(m, (u32)n); for (size_t i = 0; i < n; i++) put16(m, v[i]); }

static void put_date(Mtp *m, time_t t)
{
    struct tm tmv;
    char s[20] = "";
    if (t > 0 && gmtime_r(&t, &tmv)) strftime(s, sizeof(s), "%Y%m%dT%H%M%S", &tmv);
    put_str(m, s);
}

/* ---------- sending ---------- */

/* Sends len bytes of buf as one transfer, or as several of whole packets. */
static int send_raw(Mtp *m, const u8 *b, size_t len) { return m->io->write(m->io->ud, b, len); }

static int respond(Mtp *m, u16 code, int np, u32 p0, u32 p1, u32 p2)
{
    u8 r[24];
    u32 ps[3] = { p0, p1, p2 };
    size_t len = 12 + 4 * (size_t)np;
    wr32(r, (u32)len);
    wr16(r + 4, CT_RESPONSE);
    wr16(r + 6, code);
    wr32(r + 8, m->tid);
    for (int i = 0; i < np; i++) wr32(r + 12 + 4 * i, ps[i]);
    return send_raw(m, r, len);
}

/* A data phase from a source: total bytes of payload, filled by fill(ud, dst, n) (returns false on a read error,
 * after which zeros are sent so the PC isn't left waiting). Returns 0, -1, -2, or 1 if fill failed. */
typedef bool (*Fill)(void *ud, u8 *dst, size_t n);
static int send_data(Mtp *m, u16 code, u64 total, Fill fill, void *ud, const char *what)
{
    u64 all = total + 12;
    size_t pk = m->io->packet ? m->io->packet : 512;
    size_t chunk = MTP_BUF - MTP_BUF % pk;
    wr32(m->buf, all > 0xFFFFFFFFull ? 0xFFFFFFFFu : (u32)all);
    wr16(m->buf + 4, CT_DATA);
    wr16(m->buf + 6, code);
    wr32(m->buf + 8, m->tid);
    size_t have = 12;
    u64 sent = 0;
    bool bad = false;
    while (true) {
        size_t room = chunk - have;
        u64 left = total - sent;
        size_t n = left < room ? (size_t)left : room;
        if (n) {
            if (!bad && !fill(ud, m->buf + have, n)) bad = true;
            if (bad) memset(m->buf + have, 0, n);
        }
        have += n;
        sent += n;
        int rc = send_raw(m, m->buf, have);
        if (rc) return rc;
        if (what && total > (1u << 20)) ev(m, XE_SENDING, what, sent, total);
        if (sent == total) {
            if (have % pk == 0) {   /* whole packets: an empty one marks the end */
                rc = send_raw(m, m->buf, 0);
                if (rc) return rc;
            }
            break;
        }
        have = 0;
    }
    return bad ? 1 : 0;
}

static bool fill_ds(void *ud, u8 *dst, size_t n)
{
    Mtp *m = ud;
    memcpy(dst, m->ds + m->dsoff, n);
    m->dsoff += n;
    return true;
}

static int send_ds(Mtp *m, u16 code)
{
    if (m->ds_over) return respond(m, RC_GENERAL_ERROR, 0, 0, 0, 0);
    m->dsoff = 0;
    int rc = send_data(m, code, m->dslen, fill_ds, m, NULL);
    if (rc < 0) return rc;
    return respond(m, RC_OK, 0, 0, 0, 0);
}

static bool fill_file(void *ud, u8 *dst, size_t n) { return fread(dst, 1, n, (FILE *)ud) == n; }

/* ---------- receiving ---------- */

/* Reads one data phase from the PC. Its payload goes to sink (if not NULL), or into m->ds when
 * keep_ds (at most DS_MAX bytes). Returns 0, -1, -2, or 1 when it wasn't a data phase for this
 * operation (or the sink refused part of it, after the rest was read and dropped). */
typedef bool (*Sink)(void *ud, const u8 *src, size_t n);
static int recv_data(Mtp *m, u16 code, Sink sink, void *ud, bool keep_ds, u64 *got_out, const char *what, u64 expect)
{
    m->dslen = 0;
    int n;
    do { n = m->io->read(m->io->ud, m->buf, MTP_BUF); } while (n == 0);   /* skip an empty packet left over */
    if (n < 0) return n;
    if (n < 12 || rd16(m->buf + 4) != CT_DATA || rd16(m->buf + 6) != code) return 1;
    u64 len = rd32(m->buf);
    if (len == 0xFFFFFFFFu) len = expect + 12;   /* over 4 GB: the size the PC announced */
    if (len < 12) return 1;
    u64 payload = len - 12, got = 0;
    bool ok = true;
    size_t off = 12, have = (size_t)n;
    while (true) {
        size_t take = have - off;
        if (got + take > payload) take = (size_t)(payload - got);
        if (take) {
            if (sink && ok) ok = sink(ud, m->buf + off, take);
            else if (keep_ds) {
                if (m->dslen + take <= DS_MAX) { memcpy(m->ds + m->dslen, m->buf + off, take); m->dslen += take; }
                else ok = false;
            }
            got += take;
        }
        if (what && payload > (1u << 20)) ev(m, XE_RECEIVING, what, got, payload);
        if (got >= payload) break;
        n = m->io->read(m->io->ud, m->buf, MTP_BUF);
        if (n < 0) return n;
        if (n == 0) break;   /* the PC ended it early */
        off = 0;
        have = (size_t)n;
    }
    if (got_out) *got_out = got;
    return ok && got == payload ? 0 : 1;
}

/* ---------- objects ---------- */

static void refresh(Mtp *m);

static Obj *find_known(Mtp *m, u32 h)
{
    for (int i = 0; i < MAX_OBJ; i++) if (m->obj[i].used && m->obj[i].handle == h) return &m->obj[i];
    return NULL;
}

/* A handle the PC knows from a listing, or one it may know from before (files can come and go). */
static Obj *find(Mtp *m, u32 h)
{
    Obj *o = find_known(m, h);
    if (!o && h >= 3) { refresh(m); o = find_known(m, h); }
    return o;
}

/* Matches the object table to what is in both folders now. */
static void refresh(Mtp *m)
{
    static XfFile files[XF_MAX_FILES];
    for (int f = 0; f < XF_COUNT; f++) {
        int n = xf_list(f, files, XF_MAX_FILES);
        for (int i = 0; i < MAX_OBJ; i++) {
            Obj *o = &m->obj[i];
            if (!o->used || o->folder != f) continue;
            bool there = false;
            for (int k = 0; k < n && !there; k++) there = !strcmp(files[k].name, o->name);
            if (!there && !(m->pending && o->handle == m->pending_handle)) o->used = false;
        }
        for (int k = 0; k < n; k++) {
            bool known = false;
            for (int i = 0; i < MAX_OBJ && !known; i++)
                known = m->obj[i].used && m->obj[i].folder == f && !strcmp(m->obj[i].name, files[k].name);
            if (known) continue;
            for (int i = 0; i < MAX_OBJ; i++)
                if (!m->obj[i].used) {
                    m->obj[i] = (Obj){ true, f, m->next_handle++, "" };
                    xf_copy_name(m->obj[i].name, files[k].name);
                    break;
                }
        }
    }
}

static bool obj_stat(const Obj *o, u64 *size, time_t *mt)
{
    char p[PATH_LEN];
    struct stat st;
    if (!xf_path(o->folder, o->name, p, sizeof(p)) || stat(p, &st) != 0 || !S_ISREG(st.st_mode)) return false;
    *size = (u64)st.st_size;
    *mt = st.st_mtime;
    return true;
}

/* Gathers the handles a GetObjectHandles / GetNumObjects asks for. Returns a response code. */
static u16 pick_handles(Mtp *m, u32 storage, u32 format, u32 parent, u32 *out, int *n)
{
    *n = 0;
    if (storage != STORAGE_ID && storage != 0xFFFFFFFFu) return RC_INVALID_STORAGE;
    refresh(m);
    bool folders = format == 0 || format == FMT_FOLDER, files = format == 0 || format == FMT_UNDEFINED;
    if (parent == ROOT || parent == 0) {
        if (folders) { out[(*n)++] = H_OUT; out[(*n)++] = H_IN; }
        if (parent == ROOT) return RC_OK;
    } else if (parent != H_OUT && parent != H_IN) {
        return find(m, parent) ? RC_OK : RC_INVALID_PARENT;   /* a file has nothing in it */
    }
    if (!files) return RC_OK;
    for (int i = 0; i < MAX_OBJ; i++) {
        Obj *o = &m->obj[i];
        if (!o->used || (m->pending && o->handle == m->pending_handle)) continue;
        if (parent == 0 || o->folder == (parent == H_OUT ? XF_OUT : XF_IN)) out[(*n)++] = o->handle;
    }
    return RC_OK;
}

/* ---------- operations ---------- */

static int op_device_info(Mtp *m)
{
    static const u16 dprops[] = { DP_FRIENDLY_NAME }, formats[] = { FMT_UNDEFINED, FMT_FOLDER };
    m->dslen = 0;
    m->ds_over = false;
    put16(m, 100);
    put32(m, 6);                     /* Microsoft's extension set, so Windows knows the MTP operations */
    put16(m, 100);
    put_str(m, "microsoft.com: 1.0; ");
    put16(m, 0);
    put_arr16(m, OPS, sizeof(OPS) / sizeof(OPS[0]));
    put32(m, 0);                     /* no events */
    put_arr16(m, dprops, 1);
    put32(m, 0);                     /* capture formats */
    put_arr16(m, formats, 2);
    put_str(m, NAME);
    put_str(m, NAME);
    put_str(m, APP_VERSION);
    put_str(m, "5341564551554C4C0000000000000001");
    return send_ds(m, OP_GET_DEVICE_INFO);
}

static int op_storage_info(Mtp *m, u32 sid)
{
    if (sid != STORAGE_ID) return respond(m, RC_INVALID_STORAGE, 0, 0, 0, 0);
    u64 total = 0, fr = xf_free_space(&total);
    m->dslen = 0;
    m->ds_over = false;
    put16(m, 0x0004);                /* removable RAM, like a memory card */
    put16(m, 0x0002);                /* folders */
    put16(m, 0x0000);                /* read and write */
    put64(m, total);
    put64(m, fr);
    put32(m, 0xFFFFFFFFu);
    put_str(m, NAME);
    put_str(m, "");
    return send_ds(m, OP_GET_STORAGE_INFO);
}

static void info_of(Mtp *m, u32 h, bool *ok)
{
    *ok = true;
    m->dslen = 0;
    m->ds_over = false;
    if (h == H_OUT || h == H_IN) {
        put32(m, STORAGE_ID); put16(m, FMT_FOLDER); put16(m, 0); put32(m, 0);
        put16(m, 0); put32(m, 0); put32(m, 0); put32(m, 0); put32(m, 0); put32(m, 0); put32(m, 0);
        put32(m, 0);                 /* in the top of the storage */
        put16(m, 0x0001); put32(m, 0); put32(m, 0);
        put_str(m, XF_FOLDER_NAMES[h == H_OUT ? XF_OUT : XF_IN]);
        put_str(m, ""); put_str(m, ""); put_str(m, "");
        return;
    }
    Obj *o = find(m, h);
    u64 size;
    time_t mt;
    if (!o || !obj_stat(o, &size, &mt)) { *ok = false; return; }
    put32(m, STORAGE_ID); put16(m, FMT_UNDEFINED); put16(m, 0); put32(m, size > 0xFFFFFFFFull ? 0xFFFFFFFFu : (u32)size);
    put16(m, 0); put32(m, 0); put32(m, 0); put32(m, 0); put32(m, 0); put32(m, 0); put32(m, 0);
    put32(m, o->folder == XF_OUT ? H_OUT : H_IN);
    put16(m, 0); put32(m, 0); put32(m, 0);
    put_str(m, o->name);
    put_date(m, mt);
    put_date(m, mt);
    put_str(m, "");
}

static int op_get_object(Mtp *m, u32 h, bool partial, u32 offset, u32 max)
{
    Obj *o = find(m, h);
    if (!o) return respond(m, RC_INVALID_HANDLE, 0, 0, 0, 0);
    char p[PATH_LEN];
    u64 size;
    time_t mt;
    FILE *f = NULL;
    if (!obj_stat(o, &size, &mt) || !xf_path(o->folder, o->name, p, sizeof(p)) || !(f = fopen(p, "rb")))
        return respond(m, RC_GENERAL_ERROR, 0, 0, 0, 0);
    u64 n = size;
    if (partial) {
        u64 start = offset > size ? size : offset;
        n = size - start;
        if (n > max) n = max;
        if (start && fseeko(f, (off_t)start, SEEK_SET) != 0) { fclose(f); return respond(m, RC_GENERAL_ERROR, 0, 0, 0, 0); }
    }
    int rc = send_data(m, partial ? OP_GET_PARTIAL_OBJECT : OP_GET_OBJECT, n, fill_file, f, o->name);
    fclose(f);
    if (rc < 0) return rc;
    if (rc == 1) return respond(m, RC_INCOMPLETE, 0, 0, 0, 0);
    if (!partial) ev(m, XE_SENT, o->name, size, size);
    return partial ? respond(m, RC_OK, 1, (u32)n, 0, 0) : respond(m, RC_OK, 0, 0, 0, 0);
}

static int op_send_info(Mtp *m, u32 storage, u32 parent)
{
    int rc = recv_data(m, OP_SEND_OBJECT_INFO, NULL, NULL, true, NULL, NULL, 0);
    if (rc < 0) return rc;
    if (m->pending) {   /* a file announced before but never sent */
        Obj *o = find(m, m->pending_handle);
        if (o) o->used = false;
        m->pending = false;
    }
    if (rc == 1 || m->dslen < 52) return respond(m, RC_INVALID_PARAMETER, 0, 0, 0, 0);
    if (storage != STORAGE_ID && storage != 0) return respond(m, RC_INVALID_STORAGE, 0, 0, 0, 0);
    const u8 *d = m->ds;
    u16 fmt = rd16(d + 4);
    u32 size = rd32(d + 8);
    char name[XF_NAME * 2];
    size_t pos = 52;
    if (parent != H_IN || fmt == FMT_FOLDER) {
        ev(m, XE_REFUSED, "Files from the PC can only go in To Switch, and no new folders.", 0, 0);
        return respond(m, RC_ACCESS_DENIED, 0, 0, 0, 0);
    }
    if (!get_str(d, m->dslen, &pos, name, sizeof(name)) || !xf_name_ok(name)) {
        ev(m, XE_REFUSED, "Only .zip files with plain names can go in To Switch.", 0, 0);
        return respond(m, RC_ACCESS_DENIED, 0, 0, 0, 0);
    }
    if (size == 0xFFFFFFFFu || size > XF_MAX_BYTES) {
        ev(m, XE_REFUSED, "That file is too big (2 GB at most).", 0, 0);
        return respond(m, RC_OBJECT_TOO_LARGE, 0, 0, 0, 0);
    }
    u64 fr = xf_free_space(NULL);
    if (fr && (u64)size + (16u << 20) > fr) {
        ev(m, XE_REFUSED, "There isn't enough free space on the SD card.", 0, 0);
        return respond(m, RC_STORE_FULL, 0, 0, 0, 0);
    }
    int slot = -1;
    for (int i = 0; i < MAX_OBJ && slot < 0; i++) if (!m->obj[i].used) slot = i;
    if (slot < 0) return respond(m, RC_STORE_FULL, 0, 0, 0, 0);
    m->obj[slot] = (Obj){ true, XF_IN, m->next_handle++, "" };
    xf_copy_name(m->obj[slot].name, name);
    m->pending = true;
    m->pending_handle = m->obj[slot].handle;
    m->pending_size = size;
    xf_copy_name(m->pending_name, name);
    return respond(m, RC_OK, 3, STORAGE_ID, H_IN, m->pending_handle);
}

static bool sink_file(void *ud, const u8 *src, size_t n) { return xf_recv_write(ud, src, n); }

static int op_send_object(Mtp *m)
{
    if (!m->pending) {
        int rc = recv_data(m, OP_SEND_OBJECT, NULL, NULL, false, NULL, NULL, 0);   /* drop the data */
        return rc < 0 ? rc : respond(m, RC_NO_VALID_OBJECT_INFO, 0, 0, 0, 0);
    }
    m->pending = false;
    Obj *o = find(m, m->pending_handle);
    XfRecv r;
    char why[120], final[XF_NAME];
    bool began = xf_recv_begin(&r, m->pending_name, m->pending_size, why, sizeof(why));
    if (!began) ev(m, XE_REFUSED, why, 0, 0);
    u64 got = 0;
    int rc = recv_data(m, OP_SEND_OBJECT, began ? sink_file : NULL, began ? &r : NULL, false, &got, m->pending_name, m->pending_size);
    if (rc < 0 || rc == 1 || !began || got != m->pending_size) {
        if (began) xf_recv_abort(&r);
        if (o) o->used = false;
        if (rc < 0) return rc;
        if (began) ev(m, XE_ERROR, "A file from the PC didn't arrive whole, so it was left out.", 0, 0);
        return respond(m, began ? RC_INCOMPLETE : RC_STORE_FULL, 0, 0, 0, 0);
    }
    if (!xf_recv_end(&r, final, sizeof(final))) {
        if (o) o->used = false;
        ev(m, XE_ERROR, "Couldn't save a file from the PC on the SD card.", 0, 0);
        return respond(m, RC_GENERAL_ERROR, 0, 0, 0, 0);
    }
    if (o) xf_copy_name(o->name, final);
    ev(m, XE_RECEIVED, final, got, got);
    return respond(m, RC_OK, 0, 0, 0, 0);
}

static int op_delete(Mtp *m, u32 h)
{
    if (h == H_OUT || h == H_IN || h == ROOT) return respond(m, RC_WRITE_PROTECTED, 0, 0, 0, 0);
    Obj *o = find(m, h);
    if (!o) return respond(m, RC_INVALID_HANDLE, 0, 0, 0, 0);
    if (xf_delete(o->folder, o->name) != 0) return respond(m, RC_ACCESS_DENIED, 0, 0, 0, 0);
    o->used = false;
    return respond(m, RC_OK, 0, 0, 0, 0);
}

static int prop_type(u16 prop)
{
    switch (prop) {
        case PR_STORAGE_ID: case PR_PARENT: return DT_U32;
        case PR_FORMAT: case PR_PROTECTION: return DT_U16;
        case PR_SIZE: return DT_U64;
        case PR_PUID: return DT_U128;
        case PR_FILE_NAME: case PR_NAME: case PR_DATE_MODIFIED: return DT_STR;
    }
    return -1;
}

static void put_default(Mtp *m, int type)
{
    switch (type) {
        case DT_U16: put16(m, 0); break;
        case DT_U32: put32(m, 0); break;
        case DT_U64: put64(m, 0); break;
        case DT_U128: put64(m, 0); put64(m, 0); break;
        default: put8(m, 0); break;
    }
}

static int op_prop_desc(Mtp *m, u32 prop)
{
    int t = prop_type((u16)prop);
    if (t < 0 || prop > 0xFFFF) return respond(m, RC_INVALID_PROP_CODE, 0, 0, 0, 0);
    m->dslen = 0;
    m->ds_over = false;
    put16(m, (u16)prop);
    put16(m, (u16)t);
    put8(m, 0);                      /* read only: no renaming */
    put_default(m, t);
    put32(m, 0);
    put8(m, prop == PR_DATE_MODIFIED ? 0x03 : 0x00);
    return send_ds(m, OP_GET_OBJECT_PROP_DESC);
}

static int op_prop_value(Mtp *m, u32 h, u32 prop)
{
    bool folder = h == H_OUT || h == H_IN;
    Obj *o = folder ? NULL : find(m, h);
    u64 size = 0;
    time_t mt = 0;
    if (!folder && (!o || !obj_stat(o, &size, &mt))) return respond(m, RC_INVALID_HANDLE, 0, 0, 0, 0);
    const char *name = folder ? XF_FOLDER_NAMES[h == H_OUT ? XF_OUT : XF_IN] : o->name;
    m->dslen = 0;
    m->ds_over = false;
    switch (prop) {
        case PR_STORAGE_ID: put32(m, STORAGE_ID); break;
        case PR_FORMAT: put16(m, folder ? FMT_FOLDER : FMT_UNDEFINED); break;
        case PR_PROTECTION: put16(m, 0); break;
        case PR_SIZE: put64(m, size); break;
        case PR_FILE_NAME: case PR_NAME: put_str(m, name); break;
        case PR_DATE_MODIFIED: put_date(m, mt); break;
        case PR_PARENT: put32(m, folder ? 0 : o->folder == XF_OUT ? H_OUT : H_IN); break;
        case PR_PUID: put32(m, h); put32(m, 0x53415645u); put32(m, 0); put32(m, 0); break;
        default: return respond(m, RC_INVALID_PROP_CODE, 0, 0, 0, 0);
    }
    return send_ds(m, OP_GET_OBJECT_PROP_VALUE);
}

static int op_device_prop(Mtp *m, u16 op, u32 prop)
{
    if (prop != DP_FRIENDLY_NAME) return respond(m, RC_DEVICE_PROP_NOT_SUPPORTED, 0, 0, 0, 0);
    m->dslen = 0;
    m->ds_over = false;
    if (op == OP_GET_DEVICE_PROP_DESC) {
        put16(m, DP_FRIENDLY_NAME);
        put16(m, DT_STR);
        put8(m, 0);
        put_str(m, NAME);
        put_str(m, NAME);
        put8(m, 0);
    } else {
        put_str(m, NAME);
    }
    return send_ds(m, op);
}

static int handle(Mtp *m, u16 op, const u32 *p)
{
    if (op == OP_GET_DEVICE_INFO) return op_device_info(m);
    if (op == OP_OPEN_SESSION) {
        if (p[0] == 0) return respond(m, RC_INVALID_PARAMETER, 0, 0, 0, 0);
        if (m->session) return respond(m, RC_SESSION_ALREADY_OPEN, 1, m->session_id, 0, 0);
        m->session = true;
        m->session_id = p[0];
        m->pending = false;
        refresh(m);
        ev(m, XE_CONNECTED, NULL, 0, 0);
        return respond(m, RC_OK, 0, 0, 0, 0);
    }
    bool known = false;
    for (size_t i = 0; i < sizeof(OPS) / sizeof(OPS[0]); i++) known = known || OPS[i] == op;
    if (!known) return respond(m, RC_NOT_SUPPORTED, 0, 0, 0, 0);
    if (!m->session) {
        if (op == OP_SEND_OBJECT_INFO || op == OP_SEND_OBJECT) {   /* these come with data: read it first */
            int rc = recv_data(m, op, NULL, NULL, false, NULL, NULL, 0);
            if (rc < 0) return rc;
        }
        return respond(m, RC_SESSION_NOT_OPEN, 0, 0, 0, 0);
    }
    switch (op) {
        case OP_CLOSE_SESSION:
            m->session = false;
            if (m->pending) { Obj *o = find(m, m->pending_handle); if (o) o->used = false; m->pending = false; }
            return respond(m, RC_OK, 0, 0, 0, 0);
        case OP_GET_STORAGE_IDS:
            m->dslen = 0; m->ds_over = false;
            put32(m, 1); put32(m, STORAGE_ID);
            return send_ds(m, op);
        case OP_GET_STORAGE_INFO: return op_storage_info(m, p[0]);
        case OP_GET_NUM_OBJECTS:
        case OP_GET_OBJECT_HANDLES: {
            static u32 hs[MAX_OBJ + 2];
            int n;
            u16 rc = pick_handles(m, p[0], p[1], p[2], hs, &n);
            if (rc != RC_OK) return respond(m, rc, 0, 0, 0, 0);
            if (op == OP_GET_NUM_OBJECTS) return respond(m, RC_OK, 1, (u32)n, 0, 0);
            m->dslen = 0; m->ds_over = false;
            put32(m, (u32)n);
            for (int i = 0; i < n; i++) put32(m, hs[i]);
            return send_ds(m, op);
        }
        case OP_GET_OBJECT_INFO: {
            bool ok;
            info_of(m, p[0], &ok);
            if (!ok) return respond(m, RC_INVALID_HANDLE, 0, 0, 0, 0);
            return send_ds(m, op);
        }
        case OP_GET_OBJECT: return op_get_object(m, p[0], false, 0, 0);
        case OP_GET_PARTIAL_OBJECT: return op_get_object(m, p[0], true, p[1], p[2]);
        case OP_DELETE_OBJECT: return op_delete(m, p[0]);
        case OP_SEND_OBJECT_INFO: return op_send_info(m, p[0], p[1]);
        case OP_SEND_OBJECT: return op_send_object(m);
        case OP_GET_OBJECT_PROPS_SUPPORTED:
            m->dslen = 0; m->ds_over = false;
            put_arr16(m, PROPS, sizeof(PROPS) / sizeof(PROPS[0]));
            return send_ds(m, op);
        case OP_GET_OBJECT_PROP_DESC: return op_prop_desc(m, p[0]);
        case OP_GET_OBJECT_PROP_VALUE: return op_prop_value(m, p[0], p[1]);
        case OP_GET_DEVICE_PROP_DESC:
        case OP_GET_DEVICE_PROP_VALUE: return op_device_prop(m, op, p[0]);
    }
    return respond(m, RC_NOT_SUPPORTED, 0, 0, 0, 0);
}

int mtp_serve(const MtpIo *io)
{
    Mtp *m = calloc(1, sizeof(*m));
    u8 *buf = m ? aligned_alloc(0x1000, MTP_BUF) : NULL;
    u8 *ds = buf ? malloc(DS_MAX) : NULL;
    if (!m || !buf || !ds) { free(m); free(buf); free(ds); return -1; }
    m->io = io;
    m->buf = buf;
    m->ds = ds;
    m->next_handle = 3;
    xf_clean_parts();
    ev(m, XE_WAITING, NULL, 0, 0);
    while (true) {
        int n = io->read(io->ud, m->buf, MTP_BUF);
        if (n == -2) break;
        if (n == -1) {   /* unplugged or started over */
            if (m->session) ev(m, XE_WAITING, NULL, 0, 0);
            m->session = false;
            m->pending = false;
            continue;
        }
        if (n < 12) continue;                          /* an empty packet or noise */
        u32 len = rd32(m->buf);
        u16 type = rd16(m->buf + 4), op = rd16(m->buf + 6);
        if (type != CT_COMMAND || len < 12 || len > (u32)n || len > 32 || (len - 12) % 4) continue;
        m->tid = rd32(m->buf + 8);
        u32 p[5] = { 0 };
        int np = (int)(len - 12) / 4;
        for (int i = 0; i < np; i++) p[i] = rd32(m->buf + 12 + 4 * i);
        int rc = handle(m, op, p);
        if (rc == -2) break;
        if (rc == -1) {
            if (m->session) ev(m, XE_WAITING, NULL, 0, 0);
            m->session = false;
            m->pending = false;
        }
    }
    ev(m, XE_STOPPED, NULL, 0, 0);
    free(ds);
    free(buf);
    free(m);
    return 0;
}
