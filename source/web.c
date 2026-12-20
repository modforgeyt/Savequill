// See web.h. One connection at a time, each closed after its answer.
#include "web.h"
#include "fsutil.h"
#include "plat.h"
#include <SDL.h>
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#define PORT_FIRST 8080
#define PORT_LAST  8089
#define HEAD_MAX   8192
#define MAX_WRONG  5
#define IDLE_MS    10000      /* a PC that stops sending or reading for this long is dropped */
#define STEP_MS    250

struct WebServer {
    int fd, port;
    char ip[48], host[64];
    char code[8];
    char token[40];
    int wrong;
    SDL_atomic_t stop, ended;
    SDL_Thread *th;
    XfEvent ev;
    void *ud;
    u8 *io;                /* file transfer buffer */
};

#define IO_BUF (128 * 1024)

static void ev(WebServer *w, int e, const char *text, u64 done, u64 total)
{
    if (w->ev) w->ev(w->ud, e, text, done, total);
}

/* ---------- a growing text buffer ---------- */

typedef struct { char *p; size_t n, cap; bool bad; } Str;

static void sadd(Str *s, const char *t, size_t n)
{
    if (s->bad) return;
    if (s->n + n + 1 > s->cap) {
        size_t c = s->cap ? s->cap : 4096;
        while (c < s->n + n + 1) c *= 2;
        char *q = c > (4u << 20) ? NULL : realloc(s->p, c);
        if (!q) { s->bad = true; return; }
        s->p = q;
        s->cap = c;
    }
    memcpy(s->p + s->n, t, n);
    s->n += n;
    s->p[s->n] = '\0';
}
static void scat(Str *s, const char *t) { sadd(s, t, strlen(t)); }

static void shtml(Str *s, const char *t)
{
    for (; *t; t++) {
        switch (*t) {
            case '&': scat(s, "&amp;"); break;
            case '<': scat(s, "&lt;"); break;
            case '>': scat(s, "&gt;"); break;
            case '"': scat(s, "&quot;"); break;
            case '\'': scat(s, "&#39;"); break;
            default: sadd(s, t, 1);
        }
    }
}

/* Percent-encodes everything but letters, digits and -._~ */
static void surl(Str *s, const char *t)
{
    static const char hex[] = "0123456789ABCDEF";
    for (const unsigned char *p = (const unsigned char *)t; *p; p++) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || strchr("-._~", *p)) {
            sadd(s, (const char *)p, 1);
        } else {
            char e[3] = { '%', hex[*p >> 4], hex[*p & 15] };
            sadd(s, e, 3);
        }
    }
}

/* Decodes %XX (no '+' to space, no %00). False if broken or too long. */
static bool url_decode(const char *in, size_t len, char *out, size_t outsz)
{
    size_t k = 0;
    for (size_t i = 0; i < len; i++) {
        int c = (unsigned char)in[i];
        if (c == '%') {
            if (i + 2 >= len) return false;
            int v = 0;
            for (int j = 1; j <= 2; j++) {
                char h = in[i + j];
                v <<= 4;
                if (h >= '0' && h <= '9') v |= h - '0';
                else if (h >= 'a' && h <= 'f') v |= h - 'a' + 10;
                else if (h >= 'A' && h <= 'F') v |= h - 'A' + 10;
                else return false;
            }
            if (v == 0) return false;
            c = v;
            i += 2;
        }
        if (k + 1 >= outsz) return false;
        out[k++] = (char)c;
    }
    out[k] = '\0';
    return true;
}

/* ---------- socket helpers ---------- */

static bool stopping(WebServer *w) { return SDL_AtomicGet(&w->stop) != 0; }

/* Waits until fd can be read (or written). 1 ready, 0 stop or timed out, -1 error. */
static int wait_fd(WebServer *w, int fd, bool out)
{
    for (int t = 0; t < IDLE_MS; t += STEP_MS) {
        if (stopping(w)) return 0;
        struct pollfd p = { fd, (short)(out ? POLLOUT : POLLIN), 0 };
        int r = poll(&p, 1, STEP_MS);
        if (r > 0) return (p.revents & (POLLERR | POLLNVAL)) && !(p.revents & (POLLIN | POLLOUT)) ? -1 : 1;
        if (r < 0 && errno != EINTR) return -1;
    }
    return 0;
}

static bool send_all(WebServer *w, int fd, const void *buf, size_t n)
{
    const char *p = buf;
    while (n) {
        if (wait_fd(w, fd, true) != 1) return false;
        ssize_t k = send(fd, p, n, 0);
        if (k <= 0) { if (k < 0 && (errno == EINTR || errno == EAGAIN)) continue; return false; }
        p += k;
        n -= (size_t)k;
    }
    return true;
}

static ssize_t recv_some(WebServer *w, int fd, void *buf, size_t n)
{
    while (true) {
        if (wait_fd(w, fd, false) != 1) return -1;
        ssize_t k = recv(fd, buf, n, 0);
        if (k < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        return k;
    }
}

static bool private_ip(u32 a /* host order */)
{
    return (a >> 24) == 10 || (a >> 24) == 127 || (a >> 20) == (172u << 4 | 1) ||
           (a >> 16) == (192u << 8 | 168) || (a >> 16) == (169u << 8 | 254);
}

/* ---------- answers ---------- */

static const char SEC[] =
    "Content-Security-Policy: default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; connect-src 'self'; "
    "form-action 'self'; frame-ancestors 'none'; base-uri 'none'\r\n"
    "X-Frame-Options: DENY\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"
    "Cache-Control: no-store\r\nConnection: close\r\n";

static void answer(WebServer *w, int fd, int code, const char *status, const char *type, const char *extra,
                   const char *body, size_t len)
{
    char head[1024];
    int k = snprintf(head, sizeof(head), "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n%s%s\r\n",
                     code, status, type, len, SEC, extra ? extra : "");
    if (k < 0 || (size_t)k >= sizeof(head)) return;
    if (send_all(w, fd, head, (size_t)k) && len) send_all(w, fd, body, len);
}

static void answer_text(WebServer *w, int fd, int code, const char *status, const char *text)
{
    answer(w, fd, code, status, "text/plain; charset=utf-8", NULL, text, strlen(text));
}

static const char STYLE[] =
    "<style>body{font-family:system-ui,sans-serif;background:#f4f4f6;color:#222;margin:0}"
    "main{max-width:640px;margin:40px auto;background:#fff;border-radius:16px;padding:28px;box-shadow:0 2px 10px #0002}"
    "h1{margin:0 0 4px;font-size:26px}h2{font-size:18px;margin:26px 0 8px}p{color:#555}"
    "a.f{display:block;padding:10px 12px;border-radius:10px;background:#eef3ff;margin:6px 0;color:#1a46c2;text-decoration:none;word-break:break-all}"
    "li{word-break:break-all;margin:4px 0}input,button{font-size:18px;padding:8px 12px;border-radius:10px;border:1px solid #bbb}"
    "button{background:#2e5be6;color:#fff;border:0}.bad{color:#c22}#log{white-space:pre-wrap}</style>";

static void page_login(WebServer *w, int fd, int left)
{
    Str s = { 0 };
    scat(&s, "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content=\"width=device-width\">"
             "<title>Savequill</title>");
    scat(&s, STYLE);
    scat(&s, "</head><body><main><h1>Savequill</h1><p>Type the code shown on your Switch.</p>");
    if (left < MAX_WRONG) {
        char t[96];
        snprintf(t, sizeof(t), "<p class=bad>That code isn't right. %d %s left.</p>", left, left == 1 ? "try" : "tries");
        scat(&s, t);
    }
    scat(&s, "<form method=post action=/login><input name=code inputmode=numeric autocomplete=off maxlength=6 autofocus> "
             "<button>Open</button></form></main></body></html>");
    if (s.bad) answer_text(w, fd, 500, "Internal Server Error", "Out of memory");
    else answer(w, fd, left < MAX_WRONG ? 403 : 200, left < MAX_WRONG ? "Forbidden" : "OK", "text/html; charset=utf-8",
                NULL, s.p, s.n);
    free(s.p);
}

static void page_main(WebServer *w, int fd)
{
    static XfFile files[XF_MAX_FILES];
    Str s = { 0 };
    scat(&s, "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content=\"width=device-width\">"
             "<title>Savequill</title>");
    scat(&s, STYLE);
    scat(&s, "<script src=/app.js defer></script></head><body><main><h1>Savequill</h1>"
             "<p>Saves on your Switch, ready for this PC. Press B on the Switch when you're done.</p><h2>");
    shtml(&s, XF_FOLDER_NAMES[XF_OUT]);
    scat(&s, "</h2>");
    int n = xf_list(XF_OUT, files, XF_MAX_FILES);
    if (!n) scat(&s, "<p>No saves here yet.</p>");
    for (int i = 0; i < n; i++) {
        char num[24];
        snprintf(num, sizeof(num), "/get/%d/", i);
        scat(&s, "<a class=f download href=\"");
        scat(&s, num);
        surl(&s, files[i].name);
        scat(&s, "\">");
        shtml(&s, files[i].name);
        scat(&s, "</a>");
    }
    scat(&s, "<h2>Send to your Switch</h2><p>Pick save zips made by Savequill. They go in ");
    shtml(&s, XF_FOLDER_NAMES[XF_IN]);
    scat(&s, ", and you choose on the Switch whether to put them in a game.</p>"
             "<input type=file id=pick accept=.zip multiple> <button id=send>Send</button><p id=log></p>");
    n = xf_list(XF_IN, files, XF_MAX_FILES);
    if (n) {
        scat(&s, "<h2>Already sent</h2><ul>");
        for (int i = 0; i < n; i++) { scat(&s, "<li>"); shtml(&s, files[i].name); scat(&s, "</li>"); }
        scat(&s, "</ul>");
    }
    scat(&s, "</main></body></html>");
    if (s.bad) answer_text(w, fd, 500, "Internal Server Error", "Out of memory");
    else answer(w, fd, 200, "OK", "text/html; charset=utf-8", NULL, s.p, s.n);
    free(s.p);
}

static const char APP_JS[] =
    "document.getElementById('send').onclick=async function(){\n"
    "  const files=document.getElementById('pick').files,log=document.getElementById('log');\n"
    "  if(!files.length){log.textContent='Pick a zip first.';return;}\n"
    "  this.disabled=true;let ok=0;\n"
    "  for(const f of files){\n"
    "    log.textContent+='Sending '+f.name+'...\\n';\n"
    "    try{const r=await fetch('/put/'+encodeURIComponent(f.name),{method:'PUT',headers:{'X-Savequill':'1'},body:f});\n"
    "      log.textContent+=(await r.text())+'\\n';if(r.ok)ok++;}\n"
    "    catch(e){log.textContent+='The Switch stopped answering.\\n';}\n"
    "  }\n"
    "  this.disabled=false;if(ok)setTimeout(function(){location.reload();},1500);\n"
    "};\n";

/* ---------- requests ---------- */

typedef struct {
    char method[8];
    char path[600];
    long long length;      /* -1 if not sent */
    bool chunked, expect, our_header, host_ok, authed;
} Req;

/* Finds header name (case-insensitive) in a block of header lines; value copied to out. */
static bool header(const char *head, const char *name, char *out, size_t outsz)
{
    size_t nl = strlen(name);
    const char *p = strstr(head, "\r\n");
    while (p && p[2]) {
        p += 2;
        const char *e = strstr(p, "\r\n");
        if (!e) break;
        if ((size_t)(e - p) > nl && p[nl] == ':' && !strncasecmp(p, name, nl)) {
            const char *v = p + nl + 1;
            while (v < e && (*v == ' ' || *v == '\t')) v++;
            const char *ve = e;
            while (ve > v && (ve[-1] == ' ' || ve[-1] == '\t')) ve--;
            size_t n = (size_t)(ve - v);
            if (n >= outsz) n = outsz - 1;
            memcpy(out, v, n);
            out[n] = '\0';
            return true;
        }
        p = e;
    }
    return false;
}

static bool same(const char *a, const char *b)
{
    size_t n = strlen(b);
    if (strlen(a) != n) return false;
    unsigned char d = 0;
    for (size_t i = 0; i < n; i++) d |= (unsigned char)(a[i] ^ b[i]);
    return d == 0;
}

static bool parse(WebServer *w, char *head, Req *r)
{
    memset(r, 0, sizeof(*r));
    r->length = -1;
    char *sp1 = strchr(head, ' ');
    if (!sp1 || sp1 - head >= (long)sizeof(r->method)) return false;
    memcpy(r->method, head, (size_t)(sp1 - head));
    char *sp2 = strchr(sp1 + 1, ' ');
    char *eol = strstr(head, "\r\n");
    if (!sp2 || !eol || sp2 > eol || (size_t)(sp2 - sp1 - 1) >= sizeof(r->path)) return false;
    memcpy(r->path, sp1 + 1, (size_t)(sp2 - sp1 - 1));
    if (strncmp(sp2 + 1, "HTTP/1.", 7)) return false;
    char v[512];
    if (header(head, "Host", v, sizeof(v))) r->host_ok = !strcmp(v, w->host);
    if (header(head, "Content-Length", v, sizeof(v))) {
        char *end;
        errno = 0;
        long long n = strtoll(v, &end, 10);
        if (errno || *end || end == v || n < 0 || v[0] == '-' || v[0] == '+') return false;
        r->length = n;
    }
    r->chunked = header(head, "Transfer-Encoding", v, sizeof(v));
    r->expect = header(head, "Expect", v, sizeof(v)) && !strcasecmp(v, "100-continue");
    r->our_header = header(head, "X-Savequill", v, sizeof(v)) && !strcmp(v, "1");
    if (header(head, "Cookie", v, sizeof(v))) {
        char *save = NULL;
        for (char *t = strtok_r(v, ";", &save); t; t = strtok_r(NULL, ";", &save)) {
            while (*t == ' ') t++;
            if (!strncmp(t, "sq=", 3) && same(t + 3, w->token)) r->authed = true;
        }
    }
    return true;
}

static void do_login(WebServer *w, int fd, const char *body)
{
    char code[16] = "";
    const char *c = strstr(body, "code=");
    if (c && (c == body || c[-1] == '&')) {
        c += 5;
        size_t n = strcspn(c, "&");
        if (n < sizeof(code)) { memcpy(code, c, n); code[n] = '\0'; }
    }
    if (same(code, w->code)) {
        char extra[160];
        snprintf(extra, sizeof(extra), "Location: /\r\nSet-Cookie: sq=%s; Path=/; HttpOnly; SameSite=Strict\r\n", w->token);
        answer(w, fd, 303, "See Other", "text/plain; charset=utf-8", extra, "", 0);
        ev(w, XE_CONNECTED, NULL, 0, 0);
        return;
    }
    w->wrong++;
    if (w->wrong >= MAX_WRONG) {
        answer_text(w, fd, 403, "Forbidden", "Too many wrong codes. Start Wi-Fi again on the Switch to get a new code.");
        SDL_AtomicSet(&w->ended, 1);
        SDL_AtomicSet(&w->stop, 1);
        ev(w, XE_REFUSED, "Stopped after 5 wrong codes were typed on a PC.", 0, 0);
        return;
    }
    page_login(w, fd, MAX_WRONG - w->wrong);
}

static void do_get(WebServer *w, int fd, const char *rest)
{
    static XfFile files[XF_MAX_FILES];
    char *end;
    long idx = strtol(rest, &end, 10);
    char name[XF_NAME];
    if (end == rest || *end != '/' || idx < 0 || !url_decode(end + 1, strlen(end + 1), name, sizeof(name))) {
        answer_text(w, fd, 404, "Not Found", "Not found");
        return;
    }
    int n = xf_list(XF_OUT, files, XF_MAX_FILES);
    if (idx >= n || strcmp(files[idx].name, name)) { answer_text(w, fd, 404, "Not Found", "That file isn't there any more. Reload the page."); return; }
    char p[PATH_LEN];
    FILE *f = xf_path(XF_OUT, name, p, sizeof(p)) ? fopen(p, "rb") : NULL;
    if (!f) { answer_text(w, fd, 404, "Not Found", "That file isn't there any more. Reload the page."); return; }
    u64 size = files[idx].size;
    char ascii[XF_NAME];
    size_t k = 0;
    for (const char *q = name; *q && k + 1 < sizeof(ascii); q++) ascii[k++] = (*q & 0x80) || *q == '%' ? '_' : *q;
    ascii[k] = '\0';
    Str extra = { 0 };
    scat(&extra, "Content-Disposition: attachment; filename=\"");
    scat(&extra, ascii);
    scat(&extra, "\"; filename*=UTF-8''");
    surl(&extra, name);
    scat(&extra, "\r\n");
    char head[2048];
    int hk = extra.bad ? -1 : snprintf(head, sizeof(head), "HTTP/1.1 200 OK\r\nContent-Type: application/zip\r\nContent-Length: %llu\r\n%s%s\r\n",
                                     (unsigned long long)size, SEC, extra.p);
    free(extra.p);
    if (hk < 0 || (size_t)hk >= sizeof(head)) { fclose(f); return; }
    bool ok = send_all(w, fd, head, (size_t)hk);
    u64 done = 0;
    while (ok && done < size) {
        size_t want = size - done < IO_BUF ? (size_t)(size - done) : IO_BUF;
        size_t got = fread(w->io, 1, want, f);
        if (got == 0) { ok = false; break; }
        ok = send_all(w, fd, w->io, got);
        done += got;
        if (size > (1u << 20)) ev(w, XE_SENDING, name, done, size);
    }
    fclose(f);
    if (ok && done == size) ev(w, XE_SENT, name, size, size);
    else if (!stopping(w)) ev(w, XE_ERROR, "A download to the PC was cut off.", 0, 0);
}

static void do_put(WebServer *w, int fd, const Req *r, const char *have, size_t havelen)
{
    char name[XF_NAME * 2];
    const char *enc = r->path + 5;
    if (!r->our_header) { answer_text(w, fd, 403, "Forbidden", "Use the Send button on the page."); return; }
    if (r->chunked) { answer_text(w, fd, 411, "Length Required", "The file's size has to be sent first."); return; }
    if (r->length < 0) { answer_text(w, fd, 411, "Length Required", "The file's size has to be sent first."); return; }
    if (!url_decode(enc, strlen(enc), name, sizeof(name)) || !xf_name_ok(name)) {
        ev(w, XE_REFUSED, "Only .zip files with plain names can go in To Switch.", 0, 0);
        answer_text(w, fd, 400, "Bad Request", "Only .zip files with plain names can be sent.");
        return;
    }
    XfRecv rv;
    char why[120];
    if (!xf_recv_begin(&rv, name, (u64)r->length, why, sizeof(why))) {
        ev(w, XE_REFUSED, why, 0, 0);
        answer_text(w, fd, (u64)r->length > XF_MAX_BYTES ? 413 : 507, (u64)r->length > XF_MAX_BYTES ? "Payload Too Large" : "Insufficient Storage", why);
        return;
    }
    if (r->expect && !send_all(w, fd, "HTTP/1.1 100 Continue\r\n\r\n", 25)) { xf_recv_abort(&rv); return; }
    u64 total = (u64)r->length, got = 0;
    bool ok = true;
    if (havelen) {
        size_t take = havelen > total ? (size_t)total : havelen;
        ok = xf_recv_write(&rv, have, take);
        got = take;
    }
    while (ok && got < total) {
        size_t want = total - got < IO_BUF ? (size_t)(total - got) : IO_BUF;
        ssize_t k = recv_some(w, fd, w->io, want);
        if (k <= 0) { ok = false; break; }
        ok = xf_recv_write(&rv, w->io, (size_t)k);
        got += (u64)k;
        if (total > (1u << 20)) ev(w, XE_RECEIVING, name, got, total);
    }
    char final[XF_NAME];
    if (!ok || got != total || !xf_recv_end(&rv, final, sizeof(final))) {
        if (!ok || got != total) xf_recv_abort(&rv);
        if (!stopping(w)) ev(w, XE_ERROR, "A file from the PC didn't arrive whole, so it was left out.", 0, 0);
        answer_text(w, fd, 500, "Internal Server Error", "It didn't arrive whole. Try again.");
        return;
    }
    ev(w, XE_RECEIVED, final, got, got);
    Str t = { 0 };
    scat(&t, "Sent ");
    scat(&t, final);
    scat(&t, " to the Switch.");
    if (t.bad) answer_text(w, fd, 201, "Created", "Sent.");
    else answer_text(w, fd, 201, "Created", t.p);
    free(t.p);
}

static void serve(WebServer *w, int fd)
{
    char *head = malloc(HEAD_MAX + 1);
    if (!head) return;
    size_t n = 0;
    char *end = NULL;
    while (!end) {
        if (n >= HEAD_MAX) { answer_text(w, fd, 431, "Request Header Fields Too Large", "Too big"); free(head); return; }
        ssize_t k = recv_some(w, fd, head + n, HEAD_MAX - n);
        if (k <= 0) { free(head); return; }
        n += (size_t)k;
        head[n] = '\0';
        end = strstr(head, "\r\n\r\n");   /* a zero byte in the headers hides the end: then 431 */
    }
    size_t hlen = (size_t)(end - head) + 4;
    char saved = head[hlen];
    head[hlen] = '\0';
    Req r;
    bool ok = parse(w, head, &r);
    head[hlen] = saved;
    if (!ok) { answer_text(w, fd, 400, "Bad Request", "Bad request"); free(head); return; }
    if (!r.host_ok) { answer_text(w, fd, 421, "Misdirected Request", "Open the address shown on the Switch."); free(head); return; }
    const char *body = head + hlen;
    size_t bodylen = n - hlen;

    if (!strcmp(r.method, "GET") && !strcmp(r.path, "/app.js")) {
        answer(w, fd, 200, "OK", "text/javascript; charset=utf-8", NULL, APP_JS, sizeof(APP_JS) - 1);
    } else if (!strcmp(r.method, "GET") && (!strcmp(r.path, "/") || !strncmp(r.path, "/?", 2))) {
        if (r.authed) page_main(w, fd);
        else page_login(w, fd, MAX_WRONG);
    } else if (!strcmp(r.method, "POST") && !strcmp(r.path, "/login")) {
        char form[72];
        if (r.chunked || r.length < 0 || r.length >= (long long)sizeof(form)) {
            answer_text(w, fd, 400, "Bad Request", "Bad request");
        } else {
            size_t want = (size_t)r.length, have = bodylen < want ? bodylen : want;
            memcpy(form, body, have);
            while (have < want) {
                ssize_t k = recv_some(w, fd, form + have, want - have);
                if (k <= 0) break;
                have += (size_t)k;
            }
            form[have] = '\0';
            if (have == want) do_login(w, fd, form);
        }
    } else if (!r.authed) {
        answer_text(w, fd, 403, "Forbidden", "Type the code first.");
    } else if (!strcmp(r.method, "GET") && !strncmp(r.path, "/get/", 5)) {
        do_get(w, fd, r.path + 5);
    } else if (!strcmp(r.method, "PUT") && !strncmp(r.path, "/put/", 5)) {
        do_put(w, fd, &r, body, bodylen);
    } else {
        answer_text(w, fd, 404, "Not Found", "Not found");
    }
    free(head);
}

static int run(void *arg)
{
    WebServer *w = arg;
    ev(w, XE_WAITING, NULL, 0, 0);
    while (!stopping(w)) {
        struct pollfd p = { w->fd, POLLIN, 0 };
        int r = poll(&p, 1, STEP_MS);
        if (r < 0 && errno != EINTR) { SDL_AtomicSet(&w->ended, 1); ev(w, XE_ERROR, "The network stopped working.", 0, 0); break; }
        if (r <= 0) continue;
        struct sockaddr_in peer;
        socklen_t pl = sizeof(peer);
        int c = accept(w->fd, (struct sockaddr *)&peer, &pl);
        if (c < 0) continue;
        if (peer.sin_family == AF_INET && private_ip(ntohl(peer.sin_addr.s_addr))) serve(w, c);
        shutdown(c, SHUT_RDWR);
        close(c);
    }
    ev(w, XE_STOPPED, NULL, 0, 0);
    return 0;
}

WebServer *web_start(const char *ip, XfEvent evf, void *ud, char *why, size_t whysz)
{
    WebServer *w = calloc(1, sizeof(*w));
    u8 rnd[20];
    if (!w || !(w->io = malloc(IO_BUF))) { free(w); snprintf(why, whysz, "Out of memory."); return NULL; }
    if (!plat_random(rnd, sizeof(rnd))) { free(w->io); free(w); snprintf(why, whysz, "Couldn't make a code."); return NULL; }
    /* 6 digits with no bias: take 32-bit values below the largest multiple of 1,000,000 */
    u32 v = 0;
    bool got = false;
    for (int tries = 0; tries < 64 && !got; tries++) {
        u8 b[4];
        if (!plat_random(b, 4)) break;
        v = (u32)b[0] | (u32)b[1] << 8 | (u32)b[2] << 16 | (u32)b[3] << 24;
        got = v < 4294000000u;
    }
    if (!got) { free(w->io); free(w); snprintf(why, whysz, "Couldn't make a code."); return NULL; }
    snprintf(w->code, sizeof(w->code), "%06u", v % 1000000u);
    for (int i = 0; i < 16; i++) snprintf(w->token + 2 * i, 3, "%02x", rnd[i]);
    snprintf(w->ip, sizeof(w->ip), "%s", ip);
    w->ev = evf;
    w->ud = ud;
    w->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (w->fd < 0) { free(w->io); free(w); snprintf(why, whysz, "The network isn't ready."); return NULL; }
    int one = 1;
    setsockopt(w->fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    bool bound = false;
    for (int port = PORT_FIRST; port <= PORT_LAST && !bound; port++) {
        struct sockaddr_in a = { 0 };
        a.sin_family = AF_INET;
        a.sin_port = htons((u16)port);
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        if (bind(w->fd, (struct sockaddr *)&a, sizeof(a)) == 0) { bound = true; w->port = port; }
    }
    if (!bound || listen(w->fd, 4) != 0) {
        close(w->fd);
        free(w->io);
        free(w);
        snprintf(why, whysz, "Ports 8080 to 8089 are all busy.");
        return NULL;
    }
    snprintf(w->host, sizeof(w->host), "%s:%d", w->ip, w->port);
    w->th = SDL_CreateThread(run, "web", w);
    if (!w->th) {
        close(w->fd);
        free(w->io);
        free(w);
        snprintf(why, whysz, "Couldn't start.");
        return NULL;
    }
    return w;
}

const char *web_code(const WebServer *w) { return w->code; }
int web_port(const WebServer *w) { return w->port; }
bool web_ended(const WebServer *w) { return SDL_AtomicGet((SDL_atomic_t *)&w->ended) != 0; }

void web_stop(WebServer *w)
{
    if (!w) return;
    SDL_AtomicSet(&w->stop, 1);
    SDL_WaitThread(w->th, NULL);
    close(w->fd);
    free(w->io);
    free(w);
}
