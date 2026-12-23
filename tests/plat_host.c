// PC test build of plat.h: fake saves in folders, scripted input, screenshots.
// Not part of the Switch app. Run by tests/run_host.sh.
#ifndef __SWITCH__
#include "../source/plat.h"
#include "../source/fsutil.h"
#include "../source/gfx.h"
#include "../source/settings.h"
#include <SDL.h>
#include <SDL_image.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char s_root[512];       /* HOST_ROOT */
static char s_app[600], s_app_old[600];
static bool s_keep_old;
int host_game_opens;   /* for tests: game-file opens and closes must pair up */
static char s_save_root[700];
static bool s_mounted, s_mount_ro;
static void *s_font;
static size_t s_font_size;
int host_fail_at, host_fail_seen; /* fail only commit number host_fail_at (unit tests) */
int host_commits;              /* counted for tests */

/* ---- script ---- */
typedef struct { u32 held; bool touch; int x, y; char shot[64]; bool quit; int menus; } Frame; /* menus: 1 on, 2 off */
static Frame *s_frames;
static int s_nframes, s_pos;
static char s_kbd[16][256];
static int s_nkbd, s_kpos;
static char s_pending_shot[64];
static FILE *s_log;

static Frame *add_frame(void)
{
    Frame *f = realloc(s_frames, (size_t)(s_nframes + 1) * sizeof(*f));
    if (!f) exit(2);
    s_frames = f;
    memset(&s_frames[s_nframes], 0, sizeof(Frame));
    return &s_frames[s_nframes++];
}

static u32 btn_of(const char *n)
{
    static const struct { const char *n; u32 b; } m[] = {
        { "A", BTN_A }, { "B", BTN_B }, { "X", BTN_X }, { "Y", BTN_Y }, { "L", BTN_L }, { "R", BTN_R },
        { "ZL", BTN_ZL }, { "ZR", BTN_ZR }, { "PLUS", BTN_PLUS }, { "MINUS", BTN_MINUS },
        { "UP", BTN_UP }, { "DOWN", BTN_DOWN }, { "LEFT", BTN_LEFT }, { "RIGHT", BTN_RIGHT },
    };
    for (size_t i = 0; i < sizeof(m) / sizeof(*m); i++)
        if (!strcmp(n, m[i].n)) return m[i].b;
    fprintf(stderr, "bad button %s\n", n);
    exit(2);
}

static void load_script(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); exit(2); }
    char line[512], a[256];
    int x, y, n, dy;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0] || line[0] == '#') continue;
        if (sscanf(line, "press %31s", a) == 1) {
            add_frame()->held = btn_of(a);
            add_frame();
        } else if (sscanf(line, "hold %31s %d", a, &n) == 2) {
            u32 b = btn_of(a);
            for (int i = 0; i < n; i++) add_frame()->held = b;
            add_frame();
        } else if (sscanf(line, "tap %d %d", &x, &y) == 2) {
            Frame *fr = add_frame(); fr->touch = true; fr->x = x; fr->y = y;
            add_frame();
        } else if (sscanf(line, "drag %d %d %d %d", &x, &y, &dy, &n) == 4) {
            for (int i = 0; i <= n; i++) { Frame *fr = add_frame(); fr->touch = true; fr->x = x; fr->y = y + dy * i / n; }
            add_frame();
        } else if (sscanf(line, "hdrag %d %d %d %d", &x, &y, &dy, &n) == 4) {   /* sideways: dy is the x distance */
            for (int i = 0; i <= n; i++) { Frame *fr = add_frame(); fr->touch = true; fr->x = x + dy * i / n; fr->y = y; }
            add_frame();
        } else if (sscanf(line, "wait %d", &n) == 1) {
            for (int i = 0; i < n; i++) add_frame();
        } else if (!strncmp(line, "kbd ", 4)) {
            if (s_nkbd < 16) snprintf(s_kbd[s_nkbd++], sizeof(s_kbd[0]), "%.255s", line + 4);
        } else if (sscanf(line, "shot %63s", a) == 1) {
            snprintf(add_frame()->shot, sizeof(((Frame *)0)->shot), "%.63s", a);
        } else if (!strcmp(line, "menus on") || !strcmp(line, "menus off")) {
            add_frame()->menus = line[7] == 'n' ? 1 : 2;   /* the Game menus setting, as if changed in Settings */
        } else if (!strcmp(line, "quit")) {
            add_frame()->quit = true;
        } else {
            fprintf(stderr, "bad script line: %s\n", line);
            exit(2);
        }
    }
    fclose(f);
}

/* ---- fake saves ---- */
typedef struct { u64 app_id; const char *game; const char *user; u8 r, g, b; } FakeSave;
static const FakeSave FAKES[] = {
    { 0x01003BC0000A0000ull, "Splatoon 2", "Greg", 230, 60, 140 },
    { 0x0100C2500FC20000ull, "Splatoon 3", "Greg", 240, 200, 40 },
    { 0x0100000000010000ull, "Super Mario Odyssey", "Greg", 220, 40, 40 },
    { 0x0100000000010000ull, "Super Mario Odyssey", "Player 2", 220, 40, 40 },
    { 0x0100ABCDEF000000ull, "Some Other Game", "Greg", 60, 120, 220 },
    { 0x0100152000022000ull, "Mario Kart 8 Deluxe", "Greg", 230, 120, 30 },
    { 0x01003DA010E8A000ull, "Miitopia", "Greg", 120, 200, 90 },
    { 0x010051F0207B2000ull, "Tomodachi Life: Living the Dream", "Greg", 250, 170, 60 },
    { 0x01007EF00011E000ull, "The Legend of Zelda: Breath of the Wild", "Greg", 60, 150, 200 },
    { 0x0100F2C0115B6000ull, "The Legend of Zelda: Tears of the Kingdom", "Greg", 40, 160, 120 },
    { 0x0100B8400A1C6000ull, "Bloons TD 5", "Greg", 200, 60, 60 },
    { 0x010015100B514000ull, "Super Mario Bros. Wonder", "Greg", 250, 200, 0 },
    { 0x010048701995E000ull, "Luigi's Mansion 2 HD", "Greg", 60, 180, 80 },
    { 0x0100DCA0064A6000ull, "Luigi's Mansion 3", "Greg", 120, 60, 170 },
    { 0x01006BB00C6F0000ull, "The Legend of Zelda: Link's Awakening", "Greg", 90, 190, 110 },
    { 0x01006B601380E000ull, "Kirby's Return to Dream Land Deluxe", "Greg", 250, 140, 190 },
    { 0x0100AE00096EA000ull, "Hyrule Warriors: Definitive Edition", "Greg", 200, 160, 40 },
    { 0x01007A3009184000ull, "Princess Peach: Showtime!", "Greg", 240, 120, 180 },
    { 0x0100A3900C3E2000ull, "Paper Mario: The Origami King", "Greg", 200, 60, 60 },
    { 0x01006A800016E000ull, "Super Smash Bros. Ultimate", "Greg", 40, 40, 40 },
    { 0x01002B30028F6000ull, "Celeste", "Greg", 160, 60, 200 },
    { 0x01006F8002326000ull, "Animal Crossing: New Horizons", "Console (every user)", 60, 180, 120 },
    { 0x010080B00AD66000ull, "Undertale", "Greg", 20, 20, 20 },
    { 0x0100633007D48000ull, "Hollow Knight", "Greg", 30, 40, 60 },
    { 0x0100A3D008C5C000ull, "Pokemon Scarlet", "Greg", 50, 70, 90 },
};
#define NFAKES ((int)(sizeof(FAKES) / sizeof(*FAKES)))
/* Listed after those only with HOST_EXTRA=1 (saves 26 to 32), so the older scripts keep their places. */
static const FakeSave EXTRA[] = {
    { 0x010003F003A34000ull, "Pokemon: Let's Go, Pikachu!", "Greg", 240, 200, 40 },
    { 0x0100535012974000ull, "Hades", "Greg", 160, 30, 30 },
    { 0x0100F4700B2E0000ull, "Moonlighter", "Greg", 60, 110, 160 },
    { 0x0100E65002BB8000ull, "Stardew Valley", "Greg", 90, 170, 60 },
    { 0x0100A5C00D162000ull, "Cuphead", "Greg", 200, 40, 40 },
    { 0x01009D60076F6000ull, "Enter the Gungeon", "Greg", 120, 90, 60 },
    { 0x010026300BA4A000ull, "Slay the Spire", "Greg", 150, 40, 90 },
    { 0x010076D00E4BA000ull, "Risk of Rain 2", "Greg", 70, 120, 200 },
    { 0x0100161011458000ull, "Demon's Tier+", "Greg", 180, 60, 120 },
    { 0x010057D0021E8000ull, "Shovel Knight: Treasure Trove", "Greg", 40, 90, 210 },
};
#define NEXTRA ((int)(sizeof(EXTRA) / sizeof(*EXTRA)))

static int make_icon(const FakeSave *f, int (*add_icon_fn)(const u8 *, size_t))
{
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 128, 128, 32, SDL_PIXELFORMAT_RGBA32);
    if (!s) return -1;
    SDL_FillRect(s, NULL, SDL_MapRGB(s->format, f->r, f->g, f->b));
    SDL_Rect inner = { 32, 32, 64, 64 };
    SDL_FillRect(s, &inner, SDL_MapRGB(s->format, 255, 255, 255));
    char path[700];
    snprintf(path, sizeof(path), "%s/icon_%016llx.png", s_root, (unsigned long long)f->app_id);
    IMG_SavePNG(s, path);
    SDL_FreeSurface(s);
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    u8 buf[65536];
    size_t n = fread(buf, 1, sizeof(buf), fp);
    fclose(fp);
    return add_icon_fn(buf, n);
}

int host_saves_list(SaveEntry **out, int (*add_icon_fn)(const u8 *, size_t));
int host_saves_list(SaveEntry **out, int (*add_icon_fn)(const u8 *, size_t))
{
    int nall = NFAKES + (getenv("HOST_EXTRA") ? NEXTRA : 0);
    SaveEntry *l = calloc((size_t)nall, sizeof(*l));
    if (!l) return -1;
    for (int i = 0; i < nall; i++) {
        const FakeSave *fk = i < NFAKES ? &FAKES[i] : &EXTRA[i - NFAKES];
        l[i].save_data_id = (u64)i + 1;
        l[i].app_id = fk->app_id;
        /* Animal Crossing keeps its island in a console-wide save, as on a real Switch. */
        l[i].device = fk->app_id == 0x01006F8002326000ull;
        /* One id per user name, as on a Switch: every save of "Greg" has the same user. */
        l[i].uid[0] = l[i].device ? 0 : !strcmp(fk->user, "Greg") ? 0x1111 : 0x2222;
        l[i].uid[1] = l[i].device ? 0 : 0xAAAA;
        snprintf(l[i].game, sizeof(l[i].game), "%s", fk->game);
        snprintf(l[i].user, sizeof(l[i].user), "%s", fk->user);
        int j;
        for (j = 0; j < i; j++) if (l[j].app_id == l[i].app_id) break;
        l[i].icon = j < i ? l[j].icon : (i == 4 ? -1 : make_icon(fk, add_icon_fn));
    }
    *out = l;
    return nall;
}

/* ---- network: answers come from files, so the downloader can be tested offline ----
 * HOST_NET_DIR (default ROOT/net): tree.json answers the list request, raw/<file name> a download.
 * HOST_NET_MODE: "offline", "ratelimit" (GitHub's 403 with no requests left) or "http500". */
static int hexd(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

int plat_http_get(const char *url, const char *const *headers, FILE *out, u64 max_bytes,
                  NetProgress cb, void *ud, NetResult *r)
{
    memset(r, 0, sizeof(*r));
    r->rate_left = -1;
    if (s_log) fprintf(s_log, "http %s\n", url);
    bool ua = false;
    for (int i = 0; headers && headers[i]; i++)
        if (strncmp(headers[i], "User-Agent: ", 12) == 0) ua = true;
    if (!ua && s_log) fprintf(s_log, "BAD no user agent\n");
    if (strncmp(url, "https://", 8) != 0) { snprintf(r->error, sizeof(r->error), "not https"); return -1; }
    const char *mode = getenv("HOST_NET_MODE");
    if (mode && !strcmp(mode, "offline")) { r->offline = true; snprintf(r->error, sizeof(r->error), "No internet connection."); return -1; }
    if (mode && !strcmp(mode, "http500")) { r->status = 500; return -1; }
    char dir[700], path[1700];
    const char *nd = getenv("HOST_NET_DIR");
    if (nd) snprintf(dir, sizeof(dir), "%s", nd);
    else snprintf(dir, sizeof(dir), "%s/net", s_root);
    const char *tree = "https://api.github.com/repos/Viren070/NX_Saves/git/trees/main?recursive=1";
    const char *raw = "https://raw.githubusercontent.com/Viren070/NX_Saves/main/";
    const char *apps = "https://raw.githubusercontent.com/tester/Savequill/main/apps.json";
    const char *gh = "https://github.com/tester/";
    if (!strcmp(url, "https://api.github.com/repos/tester/Savequill/releases/latest")) {
        snprintf(path, sizeof(path), "%s/release.json", dir);
    } else if (!strcmp(url, apps)) {
        if (mode && !strcmp(mode, "noapps")) { r->status = 404; return -1; }
        snprintf(path, sizeof(path), "%s/apps.json", dir);
    } else if (!strncmp(url, gh, strlen(gh))) {
        const char *base = strrchr(url, '/');
        snprintf(path, sizeof(path), "%s/gh/%s", dir, base + 1);
    } else if (!strcmp(url, tree)) {
        if (mode && !strcmp(mode, "ratelimit")) { r->status = 403; r->rate_left = 0; r->rate_reset = (long long)time(NULL) + 900; return -1; }
        snprintf(path, sizeof(path), "%s/tree.json", dir);
        r->rate_left = 59;
    } else if (!strncmp(url, raw, strlen(raw))) {
        char dec[900];
        size_t k = 0;
        for (const char *p = url + strlen(raw); *p; p++) {
            if (k + 1 >= sizeof(dec)) return -1;
            if (*p == '%') {
                int a = hexd(p[1]), b = a < 0 ? -1 : hexd(p[2]);
                if (b < 0) { snprintf(r->error, sizeof(r->error), "bad escape"); return -1; }
                dec[k++] = (char)(a << 4 | b);
                p += 2;
            } else if (*p == ' ' || *p == '[' || *p == ']' || (unsigned char)*p >= 0x80) {
                if (s_log) fprintf(s_log, "BAD unescaped byte in url\n");
                return -1;
            } else {
                dec[k++] = *p;
            }
        }
        dec[k] = 0;
        const char *base = strrchr(dec, '/');
        snprintf(path, sizeof(path), "%s/raw/%s", dir, base ? base + 1 : dec);
    } else {
        r->status = 404;
        return -1;
    }
    FILE *f = fopen(path, "rb");
    if (!f) { r->status = 404; return -1; }
    r->status = 200;
    fseek(f, 0, SEEK_END);
    u64 total = (u64)ftell(f), done = 0;
    fseek(f, 0, SEEK_SET);
    u8 buf[4096];
    size_t n;
    int rc = 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        if (done + n > max_bytes) { r->too_big = true; rc = -1; break; }
        if (fwrite(buf, 1, n, out) != n) { snprintf(r->error, sizeof(r->error), "write failed"); rc = -1; break; }
        done += n;
        if (cb && !cb(ud, done, total)) { r->cancelled = true; rc = -1; break; }
    }
    fclose(f);
    return rc;
}

void plat_net_exit(void) {}

/* ---- Send to PC ----
 * The web server really runs on 127.0.0.1; HOST_NO_LAN=1 acts as if there were no network.
 * USB: HOST_NO_USB=1 refuses to start; otherwise it waits for nothing and stops when cancelled. */
bool plat_lan_start(char *ip, size_t ipsz, char *why, size_t whysz)
{
    if (getenv("HOST_NO_LAN")) { snprintf(why, whysz, "The Switch isn't connected to a network. Connect it to Wi-Fi in System Settings first."); return false; }
    snprintf(ip, ipsz, "127.0.0.1");
    return true;
}
void plat_keep_awake(bool on) { (void)on; }
static SDL_atomic_t s_usb_cancel, s_usb_on;
bool plat_usb_start(char *why, size_t whysz)
{
    if (getenv("HOST_NO_USB")) { snprintf(why, whysz, "The USB port is in use by something else, like another app or a background tool."); return false; }
    SDL_AtomicSet(&s_usb_cancel, 0);
    SDL_AtomicSet(&s_usb_on, 1);
    return true;
}
int plat_usb_read(void *buf, size_t max)
{
    (void)buf; (void)max;
    while (SDL_AtomicGet(&s_usb_on) && !SDL_AtomicGet(&s_usb_cancel)) SDL_Delay(20);
    return -2;
}
int plat_usb_write(const void *buf, size_t n) { (void)buf; (void)n; return SDL_AtomicGet(&s_usb_cancel) ? -2 : 0; }
size_t plat_usb_packet(void) { return 512; }
void plat_usb_cancel(void) { SDL_AtomicSet(&s_usb_cancel, 1); }
void plat_usb_stop(void) { SDL_AtomicSet(&s_usb_on, 0); }

/* ---- home screen ----
 * HOST_BATTERY (percent, default 82, "none" for no battery), HOST_CHARGING=1, HOST_WIFI (bars 0-3,
 * default 3, -1 offline, "wired"), HOST_USER=2 opens as Player 2, HOST_NO_LAUNCH=1 refuses to start games. */
void plat_status(PlatStatus *s)
{
    memset(s, 0, sizeof(*s));
    const char *b = getenv("HOST_BATTERY"), *w = getenv("HOST_WIFI");
    s->battery_known = !(b && !strcmp(b, "none"));
    s->battery = b && s->battery_known ? atoi(b) : 82;
    s->charging = getenv("HOST_CHARGING") != NULL;
    s->wired = w && !strcmp(w, "wired");
    s->wifi = s->wired ? 3 : w ? atoi(w) : 3;
}

u8 *plat_user_image(const u64 uid[2], size_t *size)
{
    *size = 0;
    if (uid[0] != 0x1111 || getenv("HOST_NO_AVATAR")) return NULL;   /* Player 2 has no picture: the letter is drawn */
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 96, 96, 32, SDL_PIXELFORMAT_RGBA32);
    if (!s) return NULL;
    SDL_FillRect(s, NULL, SDL_MapRGB(s->format, 250, 150, 60));
    SDL_Rect head = { 34, 18, 28, 28 }, body = { 22, 54, 52, 42 };
    SDL_FillRect(s, &head, SDL_MapRGB(s->format, 255, 235, 210));
    SDL_FillRect(s, &body, SDL_MapRGB(s->format, 60, 90, 200));
    char path[700];
    snprintf(path, sizeof(path), "%s/avatar.png", s_root);
    IMG_SavePNG(s, path);
    SDL_FreeSurface(s);
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    u8 *buf = malloc(65536);
    size_t n = buf ? fread(buf, 1, 65536, fp) : 0;
    fclose(fp);
    if (!n) { free(buf); return NULL; }
    *size = n;
    return buf;
}

bool plat_current_user(u64 uid[2])
{
    const char *u = getenv("HOST_USER");
    uid[0] = u && !strcmp(u, "2") ? 0x2222 : 0x1111;
    uid[1] = 0xAAAA;
    return true;
}

static char s_sd_root[720];
const char *plat_sd_root(void)
{
    snprintf(s_sd_root, sizeof(s_sd_root), "%s/", s_root);
    return s_sd_root;
}

static char s_switch_dir[720];
const char *plat_switch_dir(void)
{
    snprintf(s_switch_dir, sizeof(s_switch_dir), "%s/switch", s_root);
    return s_switch_dir;
}

bool plat_can_launch(void) { return !plat_applet_mode() && !getenv("HOST_NO_LAUNCH"); }

bool plat_launch_game(u64 app_id, char *why, size_t whysz)
{
    if (!plat_can_launch()) { snprintf(why, whysz, "Games can only be started when the app runs in place of a game, not from the Album."); return false; }
    if (s_log) fprintf(s_log, "launch %016llx\n", (unsigned long long)app_id);
    return true;
}

/* ---- plat API ---- */
bool plat_init(void)
{
    const char *r = getenv("HOST_ROOT"), *script = getenv("HOST_SCRIPT"), *font = getenv("HOST_FONT");
    if (!r || !script || !font) { fprintf(stderr, "set HOST_ROOT, HOST_SCRIPT, HOST_FONT\n"); return false; }
    snprintf(s_root, sizeof(s_root), "%s", r);
    snprintf(s_app, sizeof(s_app), "%s/app", s_root);
    snprintf(s_app_old, sizeof(s_app_old), "%s/switch-save-editor", s_root);
    load_script(script);
    const char *fa = getenv("HOST_FAIL_AT"); /* fail only that commit number */
    if (fa) host_fail_at = atoi(fa);
    char logp[700];
    snprintf(logp, sizeof(logp), "%s/log.txt", s_root);
    s_log = fopen(logp, "w");
    FILE *f = fopen(font, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    s_font_size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    s_font = malloc(s_font_size);
    if (!s_font || fread(s_font, 1, s_font_size, f) != s_font_size) { fclose(f); return false; }
    fclose(f);
    return true;
}

void plat_exit(void)
{
    if (s_log) { fprintf(s_log, "commits %d\nframes_left %d\ngame_opens %d\n", host_commits, s_nframes - s_pos, host_game_opens); fclose(s_log); }
    free(s_font);
    free(s_frames);
}

bool plat_ns_ok(void) { return true; }
const void *plat_font(size_t *size) { *size = s_font_size; return s_font; }
/* No Nintendo font on a PC: HOST_FONT_EXT can name any font to test that a font without the
 * button icons falls back to drawn badges. */
const void *plat_font_ext(size_t *size)
{
    static void *ext;
    static size_t ext_n;
    const char *p = getenv("HOST_FONT_EXT");
    if (!ext && p) {
        FILE *f = fopen(p, "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            long l = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (l > 0 && (ext = malloc((size_t)l)) && fread(ext, 1, (size_t)l, f) != (size_t)l) { free(ext); ext = NULL; }
            ext_n = ext ? (size_t)l : 0;
            fclose(f);
        }
    }
    *size = ext_n;
    return ext;
}

bool plat_read_input(RawInput *in)
{
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {}
    memset(in, 0, sizeof(*in));
    if (s_pos >= s_nframes) return false;
    Frame *f = &s_frames[s_pos++];
    if (f->quit) return false;
    if (f->menus) {
        g_set.game_menus = f->menus == 1;
        if (s_log) fprintf(s_log, "game_menus %d\n", g_set.game_menus);
    }
    in->held = f->held;
    in->touch = f->touch;
    in->tx = f->x;
    in->ty = f->y;
    if (f->shot[0]) snprintf(s_pending_shot, sizeof(s_pending_shot), "%s", f->shot);
    return true;
}

bool plat_keyboard(const char *guide, const char *initial, char *out, size_t outsz)
{
    if (s_log) fprintf(s_log, "keyboard '%s' initial '%s'\n", guide, initial);
    if (s_kpos >= s_nkbd || !strcmp(s_kbd[s_kpos], "<cancel>")) { s_kpos++; return false; }
    snprintf(out, outsz, "%s", s_kbd[s_kpos++]);
    return true;
}

const char *plat_language(void) { const char *l = getenv("HOST_LANG"); return l ? l : "en"; }

bool plat_applet_mode(void) { return getenv("HOST_APPLET") != NULL; }

bool plat_random(void *buf, size_t len)
{
    FILE *f = fopen("/dev/urandom", "rb");
    size_t got = f ? fread(buf, 1, len, f) : 0;
    if (f) fclose(f);
    return got == len;
}

int plat_mount_save(const SaveEntry *e, bool read_only)
{
    plat_unmount_save();
    snprintf(s_save_root, sizeof(s_save_root), "%s/saves/%llu/", s_root, (unsigned long long)e->save_data_id);
    if (!fs_is_dir(s_save_root)) { fs_set_error("Can't open the save: no folder %s", s_save_root); return -1; }
    s_mounted = true;
    s_mount_ro = read_only;
    if (s_log) fprintf(s_log, "mount %llu %s\n", (unsigned long long)e->save_data_id, read_only ? "ro" : "rw");
    return 0;
}

void plat_unmount_save(void)
{
    if (s_mounted && s_log) fprintf(s_log, "unmount\n");
    s_mounted = false;
}

const char *plat_save_dev(void) { return "save"; }
const char *plat_save_root(void) { return s_save_root; }

int plat_commit(const char *dev)
{
    if (s_mount_ro) { fs_set_error("commit on read-only mount"); if (s_log) fprintf(s_log, "BAD commit on ro\n"); return -1; }
    if (getenv("HOST_FAIL_COMMIT")) { fs_set_error("Saving to the console failed: test failure"); return -1; }
    if (host_fail_at && ++host_fail_seen == host_fail_at) { fs_set_error("Saving to the console failed: test failure"); return -1; }
    (void)dev;
    host_commits++;
    return 0;
}

const char *plat_app_dir(void) { return s_keep_old ? s_app_old : s_app; }
const char *plat_app_dir_old(void) { return s_app_old; }
void plat_app_dir_keep_old(bool keep) { s_keep_old = keep; }

/* The PC build reads a game's files from HOST_ROOT/romfs/<TITLEID>/. */
static int s_game_refs;
static u64 s_game_app;
bool plat_game_data_open(u64 app_id, char *root, size_t rootsz)
{
    if (!app_id || !root) return false;
    int n = snprintf(root, rootsz, "%s/romfs/%016llX/", s_root, (unsigned long long)app_id);
    if (n < 0 || (size_t)n >= rootsz) { if (rootsz) root[0] = '\0'; return false; }
    if (s_game_refs > 0 && s_game_app == app_id) { s_game_refs++; host_game_opens++; return true; }
    host_game_opens -= s_game_refs;   /* another game: the first one is closed */
    s_game_refs = 0;
    struct stat st;
    if (stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) { root[0] = '\0'; return false; }
    s_game_refs = 1;
    s_game_app = app_id;
    host_game_opens++;
    return true;
}
void plat_game_data_close(void)
{
    if (s_game_refs > 0) { s_game_refs--; host_game_opens--; }
}

const char *plat_game_last_error(void) { return getenv("HOST_GAME_ERR") ? getenv("HOST_GAME_ERR") : ""; }

/* ---------- the installed program file (gameread.c) ----------
 * The PC build reads HOST_ROOT/contents/<TITLEID>.nca (the update's ID first), the ticket save's files
 * from HOST_ROOT/es/common/ (or es/personalized/) and the ticket service's memory from
 * HOST_ROOT/es/memory.bin. HOST_SYSVER sets the system version (hex, default 0x150000). */
static FILE *s_nca;

bool plat_nca_open(u64 app_id, char *what, size_t whatsz, char *err, size_t errsz)
{
    plat_nca_close();
    char p[700];
    for (int upd = 1; upd >= 0; upd--) {
        snprintf(p, sizeof(p), "%s/contents/%016llX.nca", s_root, (unsigned long long)(upd ? (app_id | 0x800) : app_id));
        if ((s_nca = fopen(p, "rb"))) {
            snprintf(what, whatsz, upd ? "update v917504" : "game v0");
            return true;
        }
    }
    snprintf(err, errsz, "Splatoon 3's program isn't installed on this Switch.");
    return false;
}

bool plat_nca_read(u64 off, void *buf, size_t n)
{
    if (!s_nca || (off % 16) != 0 || fseek(s_nca, (long)off, SEEK_SET) != 0) return false;
    return fread(buf, 1, n, s_nca) == n;
}

void plat_nca_close(void)
{
    if (s_nca) fclose(s_nca);
    s_nca = NULL;
}

static u8 *host_file(const char *rel, size_t *n)
{
    char p[700];
    snprintf(p, sizeof(p), "%s/%s", s_root, rel);
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = malloc(sz > 0 ? (size_t)sz : 1);
    if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); b = NULL; }
    fclose(f);
    *n = (size_t)sz;
    return b;
}

bool plat_es_tickets(bool personalized, EsTicketFiles *out, char *err, size_t errsz)
{
    memset(out, 0, sizeof(*out));
    const char *d = personalized ? "es/personalized" : "es/common";
    char a[64], b[64];
    snprintf(a, sizeof(a), "%s/ticket_list.bin", d);
    snprintf(b, sizeof(b), "%s/ticket.bin", d);
    out->list = host_file(a, &out->list_n);
    out->tik = host_file(b, &out->tik_n);
    if (!out->list || !out->tik) {
        es_tickets_free(out);
        snprintf(err, errsz, "/save/80000000000000e%c isn't on the partition.", personalized ? '2' : '1');
        return false;
    }
    return true;
}

u8 *plat_es_memory(size_t *n, char *err, size_t errsz)
{
    u8 *m = host_file("es/memory.bin", n);
    if (!m) { *n = 0; snprintf(err, errsz, "Reading the ticket service failed: 2001-0123 (0x7E01)"); }
    return m;
}

u32 plat_system_version(void)
{
    const char *v = getenv("HOST_SYSVER");
    return v ? (u32)strtoul(v, NULL, 16) : 0x150000;
}

/* The PC build's "running game": HOST_ROOT/running/<TITLEID>/main, an uncompressed NSO laid out as in
 * memory. HOST_RUNNING_FAIL=1 makes reading it fail. */
u8 *plat_running_main(u64 app_id, size_t *n, u32 off[3], u32 size[3], bool *running, char *err, size_t errsz)
{
    char p[1024];
    *n = 0;
    *running = false;
    err[0] = '\0';
    snprintf(p, sizeof(p), "%s/running/%016llX/main", s_root, (unsigned long long)app_id);
    FILE *f = fopen(p, "rb");
    if (!f) { snprintf(err, errsz, "No game is running."); return NULL; }
    *running = true;
    if (getenv("HOST_RUNNING_FAIL")) { fclose(f); snprintf(err, errsz, "test failure"); return NULL; }
    fseek(f, 0, SEEK_END);
    long fl = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *nso = fl > 0x100 && fl < (64L << 20) ? malloc((size_t)fl) : NULL;
    bool ok = nso && fread(nso, 1, (size_t)fl, f) == (size_t)fl && !memcmp(nso, "NSO0", 4);
    fclose(f);
    u8 *img = NULL;
    if (ok) {
        u32 fo[3];
        for (int k = 0; k < 3; k++) {
            fo[k] = (u32)nso[0x10 + 0x10 * k] | (u32)nso[0x11 + 0x10 * k] << 8 | (u32)nso[0x12 + 0x10 * k] << 16 | (u32)nso[0x13 + 0x10 * k] << 24;
            off[k] = (u32)nso[0x14 + 0x10 * k] | (u32)nso[0x15 + 0x10 * k] << 8 | (u32)nso[0x16 + 0x10 * k] << 16 | (u32)nso[0x17 + 0x10 * k] << 24;
            size[k] = (u32)nso[0x18 + 0x10 * k] | (u32)nso[0x19 + 0x10 * k] << 8 | (u32)nso[0x1A + 0x10 * k] << 16 | (u32)nso[0x1B + 0x10 * k] << 24;
            if ((u64)fo[k] + size[k] > (u64)fl || (u64)off[k] + size[k] > (64u << 20)) ok = false;
        }
        if (ok && (nso[0xC] & 7)) ok = false;   /* must be uncompressed */
        size_t total = ok ? (size_t)off[2] + size[2] : 0;
        if (ok && (img = calloc(1, total))) {
            for (int k = 0; k < 3; k++) memcpy(img + off[k], nso + fo[k], size[k]);
            *n = total;
        }
    }
    free(nso);
    if (!img) snprintf(err, errsz, "bad test image");
    else remove(p);   /* as if the player then closed the game */
    return img;
}

bool plat_path_allowed(const char *path)
{
    size_t n = strlen(s_root);
    return strncmp(path, s_root, n) == 0 && path[n] == '/' && path[n + 1] != '\0';
}

void plat_frame_done(struct SDL_Texture *frame)
{
    if (!s_pending_shot[0]) return;
    SDL_SetRenderTarget(g_ren, frame);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 32, SDL_PIXELFORMAT_RGBA32);
    if (s && SDL_RenderReadPixels(g_ren, NULL, SDL_PIXELFORMAT_RGBA32, s->pixels, s->pitch) == 0) {
        char p[800];
        snprintf(p, sizeof(p), "%s/shots/%s.png", s_root, s_pending_shot);
        IMG_SavePNG(s, p);
    }
    if (s) SDL_FreeSurface(s);
    s_pending_shot[0] = 0;
}
#endif
