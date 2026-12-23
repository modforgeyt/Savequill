// Switch side of plat.h: services, input, system font, keyboard and save mounting.
#ifdef __SWITCH__
#include "plat.h"
#include "fsutil.h"
#include "saves.h"
#include <SDL.h>
#include <curl/curl.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>

#define SAVE_DEV  "save"
#define SAVE_ROOT "save:/"
/* Settings, backups and downloads. The app used OLD_APP_DIR before it was named Savequill; main.c
 * moves what's there into APP_DIR at start-up (see appdir.c). */
#define APP_DIR     "sdmc:/switch/savequill"
#define OLD_APP_DIR "sdmc:/switch/switch-save-editor"
static bool s_keep_old;

static PadState s_pad;
static bool s_ns_ok, s_acc_ok, s_pl_ok, s_mounted, s_psm_ok, s_psm_tried;
static PlFontData s_font, s_font_ext;
static bool s_ext_ok;

bool plat_init(void)
{
    /* Administrator access lists every user; fall back if this context can't get it. */
    s_acc_ok = R_SUCCEEDED(accountInitialize(AccountServiceType_Administrator)) ||
               R_SUCCEEDED(accountInitialize(AccountServiceType_Application));
    s_ns_ok = R_SUCCEEDED(nsInitialize());
    s_pl_ok = R_SUCCEEDED(plInitialize(PlServiceType_User)) &&
              R_SUCCEEDED(plGetSharedFontByType(&s_font, PlSharedFontType_Standard)) &&
              s_font.address && s_font.size;
    s_ext_ok = s_pl_ok && R_SUCCEEDED(plGetSharedFontByType(&s_font_ext, PlSharedFontType_NintendoExt)) &&
               s_font_ext.address && s_font_ext.size;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&s_pad);
    hidInitializeTouchScreen();
    /* Without the system font there is nothing to draw text with. */
    return s_pl_ok;
}

void plat_exit(void)
{
    plat_unmount_save();
    plat_game_data_close();
    plat_usb_stop();
    plat_keep_awake(false);
    plat_net_exit();
    if (s_psm_ok) psmExit();
    if (s_pl_ok) plExit();
    if (s_ns_ok) nsExit();
    if (s_acc_ok) accountExit();
}

bool plat_ns_ok(void) { return s_ns_ok; }

const void *plat_font(size_t *size)
{
    *size = s_pl_ok ? s_font.size : 0;
    return s_pl_ok ? s_font.address : NULL;
}

const void *plat_font_ext(size_t *size)
{
    *size = s_ext_ok ? s_font_ext.size : 0;
    return s_ext_ok ? s_font_ext.address : NULL;
}

bool plat_read_input(RawInput *in)
{
    SDL_Event ev;
    bool keep = true;
    while (SDL_PollEvent(&ev)) /* SDL runs the applet loop here (Home menu, sleep, close) */
        if (ev.type == SDL_QUIT) keep = false;

    padUpdate(&s_pad);
    u64 b = padGetButtons(&s_pad);
    static const struct { u64 nx; u32 btn; } map[] = {
        { HidNpadButton_A, BTN_A },        { HidNpadButton_B, BTN_B },
        { HidNpadButton_X, BTN_X },        { HidNpadButton_Y, BTN_Y },
        { HidNpadButton_L, BTN_L },        { HidNpadButton_R, BTN_R },
        { HidNpadButton_ZL, BTN_ZL },      { HidNpadButton_ZR, BTN_ZR },
        { HidNpadButton_Plus, BTN_PLUS },  { HidNpadButton_Minus, BTN_MINUS },
        { HidNpadButton_AnyUp, BTN_UP },   { HidNpadButton_AnyDown, BTN_DOWN },
        { HidNpadButton_AnyLeft, BTN_LEFT }, { HidNpadButton_AnyRight, BTN_RIGHT },
    };
    in->held = 0;
    for (size_t i = 0; i < sizeof(map) / sizeof(*map); i++)
        if (b & map[i].nx) in->held |= map[i].btn;

    HidTouchScreenState ts = { 0 };
    in->touch = false;
    if (hidGetTouchScreenStates(&ts, 1) && ts.count > 0) {
        in->touch = true;
        in->tx = (int)ts.touches[0].x;
        in->ty = (int)ts.touches[0].y;
    }
    return keep && appletMainLoop();
}

bool plat_keyboard(const char *guide, const char *initial, char *out, size_t outsz)
{
    SwkbdConfig kbd;
    if (outsz == 0 || R_FAILED(swkbdCreate(&kbd, 0))) return false;
    swkbdConfigMakePresetDefault(&kbd);
    swkbdConfigSetGuideText(&kbd, guide);
    swkbdConfigSetInitialText(&kbd, initial);
    swkbdConfigSetStringLenMax(&kbd, (u32)(outsz - 1));
    Result rc = swkbdShow(&kbd, out, outsz);
    swkbdClose(&kbd);
    if (R_FAILED(rc)) return false;
    out[outsz - 1] = '\0';
    return true;
}

const char *plat_language(void)
{
    const char *code = "en";
    u64 lc = 0;
    SetLanguage l;
    if (R_SUCCEEDED(setInitialize())) {
        if (R_SUCCEEDED(setGetSystemLanguage(&lc)) && R_SUCCEEDED(setMakeLanguage(lc, &l))) {
            switch (l) {
                case SetLanguage_ES: case SetLanguage_ES419: code = "es"; break;
                case SetLanguage_FR: case SetLanguage_FRCA: code = "fr"; break;
                case SetLanguage_DE: code = "de"; break;
                case SetLanguage_IT: code = "it"; break;
                case SetLanguage_PT: case SetLanguage_PTBR: code = "pt"; break;
                default: break;
            }
        }
        setExit();
    }
    return code;
}

bool plat_applet_mode(void)
{
    AppletType t = appletGetAppletType();
    return t != AppletType_Application && t != AppletType_SystemApplication;
}

bool plat_random(void *buf, size_t len)
{
    randomGet(buf, len); /* libnx: the kernel's random source */
    return true;
}

int plat_mount_save(const SaveEntry *e, bool read_only)
{
    plat_unmount_save();
    AccountUid uid;
    _Static_assert(sizeof(uid) == sizeof(e->uid), "uid layout");
    memcpy(&uid, e->uid, sizeof(uid));
    /* Console-wide saves have no read-only mount in libnx; nothing is kept unless it is committed. */
    Result rc = e->device ? fsdevMountDeviceSaveData(SAVE_DEV, e->app_id)
              : read_only ? fsdevMountSaveDataReadOnly(SAVE_DEV, e->app_id, uid)
                          : fsdevMountSaveData(SAVE_DEV, e->app_id, uid);
    if (R_FAILED(rc)) {
        fs_set_error("Can't open the save: %s", rc_str(rc));
        return -1;
    }
    s_mounted = true;
    return 0;
}

void plat_unmount_save(void)
{
    if (s_mounted) fsdevUnmountDevice(SAVE_DEV);
    s_mounted = false;
}

const char *plat_save_dev(void) { return SAVE_DEV; }
const char *plat_save_root(void) { return SAVE_ROOT; }

int plat_commit(const char *dev)
{
    Result rc = fsdevCommitDevice(dev);
    if (R_FAILED(rc)) {
        fs_set_error("Saving to the console failed: %s", rc_str(rc));
        return -1;
    }
    return 0;
}

const char *plat_app_dir(void) { return s_keep_old ? OLD_APP_DIR : APP_DIR; }
const char *plat_app_dir_old(void) { return OLD_APP_DIR; }
void plat_app_dir_keep_old(bool keep) { s_keep_old = keep; }

bool plat_path_allowed(const char *path) { return strncmp(path, "sdmc:/", 6) == 0 && path[6] != '\0'; }

/* ---------- installed game files (item pictures) ---------- */

#define GAME_DEV "gamedata"
static char s_game_err[200];
const char *plat_game_last_error(void) { return s_game_err; }
static void game_err(const char *what, Result rc)
{
    if (rc) snprintf(s_game_err, sizeof(s_game_err), "%s: %s", what, rc_str(rc));
    else snprintf(s_game_err, sizeof(s_game_err), "%s", what);
}
static int s_game_refs;
static u64 s_game_app;

static const NcmStorageId GAME_WHERE[] = { NcmStorageId_SdCard, NcmStorageId_BuiltInUser, NcmStorageId_GameCard };

/* Where the program content of meta_id (a game, or its update: game ID + 0x800) is installed. With
 * more than one place, the newest version wins. Needs ncm to be initialized. */
static bool program_content(u64 meta_id, NcmStorageId *storage, char path[FS_MAX_PATH])
{
    bool found = false;
    u32 best = 0;
    for (size_t i = 0; i < sizeof(GAME_WHERE) / sizeof(*GAME_WHERE); i++) {
        NcmContentMetaDatabase db;
        if (R_FAILED(ncmOpenContentMetaDatabase(&db, GAME_WHERE[i]))) continue;   /* e.g. no game card */
        NcmContentMetaKey key;
        NcmContentId cid;
        NcmContentStorage cs;
        if (R_SUCCEEDED(ncmContentMetaDatabaseGetLatestContentMetaKey(&db, &key, meta_id)) && key.id == meta_id &&
            (!found || key.version > best) &&
            R_SUCCEEDED(ncmContentMetaDatabaseGetContentIdByType(&db, &cid, &key, NcmContentType_Program)) &&
            R_SUCCEEDED(ncmOpenContentStorage(&cs, GAME_WHERE[i]))) {
            char p[FS_MAX_PATH] = { 0 };
            if (R_SUCCEEDED(ncmContentStorageGetPath(&cs, p, sizeof(p) - 1, &cid)) && p[0]) {
                memcpy(path, p, FS_MAX_PATH);
                *storage = GAME_WHERE[i];
                best = key.version;
                found = true;
            }
            ncmContentStorageClose(&cs);
        }
        ncmContentMetaDatabaseClose(&db);
    }
    return found;
}

/* ---------- the installed program file, read raw (gameread.c) ---------- */
static NcmContentStorage s_nca_cs;
static NcmContentId s_nca_cid;
static bool s_nca_open;

bool plat_nca_open(u64 app_id, char *what, size_t whatsz, char *err, size_t errsz)
{
    plat_nca_close();
    Result rc = ncmInitialize();
    if (R_FAILED(rc)) { snprintf(err, errsz, "The content service didn't start: %s", rc_str(rc)); return false; }
    bool found = false;
    u32 best = 0;
    Result last = 0;
    for (int upd = 1; upd >= 0 && !found; upd--) {   /* the update holds the newest program */
        u64 meta = upd ? (app_id | 0x800) : app_id;
        for (size_t i = 0; i < sizeof(GAME_WHERE) / sizeof(*GAME_WHERE); i++) {
            NcmContentMetaDatabase db;
            if (R_FAILED(ncmOpenContentMetaDatabase(&db, GAME_WHERE[i]))) continue;
            NcmContentMetaKey key;
            NcmContentId cid;
            NcmContentStorage cs;
            rc = ncmContentMetaDatabaseGetLatestContentMetaKey(&db, &key, meta);
            if (R_SUCCEEDED(rc) && key.id == meta && (!found || key.version > best)) {
                rc = ncmContentMetaDatabaseGetContentIdByType(&db, &cid, &key, NcmContentType_Program);
                if (R_SUCCEEDED(rc)) rc = ncmOpenContentStorage(&cs, GAME_WHERE[i]);
                if (R_SUCCEEDED(rc)) {
                    if (found) ncmContentStorageClose(&s_nca_cs);
                    s_nca_cs = cs;
                    s_nca_cid = cid;
                    best = key.version;
                    found = true;
                    snprintf(what, whatsz, upd ? "update v%u" : "game v%u", (unsigned)key.version);
                }
            }
            if (R_FAILED(rc)) last = rc;
            ncmContentMetaDatabaseClose(&db);
        }
    }
    if (!found) {
        ncmExit();
        if (last) snprintf(err, errsz, "Splatoon 3's program isn't installed, or the content list couldn't be read: %s", rc_str(last));
        else snprintf(err, errsz, "Splatoon 3's program isn't installed on this Switch.");
        return false;
    }
    s_nca_open = true;
    return true;
}

bool plat_nca_read(u64 off, void *buf, size_t n)
{
    return s_nca_open && R_SUCCEEDED(ncmContentStorageReadContentIdFile(&s_nca_cs, buf, n, &s_nca_cid, (s64)off));
}

void plat_nca_close(void)
{
    if (!s_nca_open) return;
    ncmContentStorageClose(&s_nca_cs);
    ncmExit();
    s_nca_open = false;
}

static bool bis_read(void *ctx, u64 off, void *buf, size_t n)
{
    return R_SUCCEEDED(fsStorageRead((FsStorage *)ctx, (s64)off, buf, n));
}

bool plat_es_tickets(bool personalized, EsTicketFiles *out, char *err, size_t errsz)
{
    FsStorage st;
    Result rc = fsOpenBisStorage(&st, FsBisPartitionId_System);
    if (R_FAILED(rc)) { snprintf(err, errsz, "The system partition couldn't be opened: %s", rc_str(rc)); return false; }
    bool ok = es_tickets_load(bis_read, &st, personalized, out, err, errsz);
    fsStorageClose(&st);
    return ok;
}

#define ES_PROGRAM_ID 0x0100000000000033ull

u8 *plat_es_memory(size_t *n, char *err, size_t errsz)
{
    *n = 0;
    if (!envIsSyscallHinted(0x60) || !envIsSyscallHinted(0x69) || !envIsSyscallHinted(0x6A)) {
        snprintf(err, errsz, "This setup doesn't let the app read system memory (debug calls not allowed).");
        return NULL;
    }
    u64 pid = 0;
    Result rc = pmdmntInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = pmdmntGetProcessId(&pid, ES_PROGRAM_ID);
        pmdmntExit();
    }
    if (R_FAILED(rc)) { snprintf(err, errsz, "The ticket service wasn't found: %s", rc_str(rc)); return NULL; }
    Handle h = INVALID_HANDLE;
    rc = svcDebugActiveProcess(&h, pid);   /* pauses ES until the handle is closed: keep it short */
    if (R_FAILED(rc)) { snprintf(err, errsz, "Reading the ticket service failed: %s", rc_str(rc)); return NULL; }
    u8 *data = NULL;
    size_t size = 0;
    u64 addr = 0;
    bool ok = true;
    do {
        MemoryInfo mi;
        u32 pi;
        rc = svcQueryDebugProcessMemory(&mi, &pi, h, addr);
        if (R_FAILED(rc)) { snprintf(err, errsz, "Reading the ticket service failed: %s", rc_str(rc)); ok = false; break; }
        u64 next = mi.addr + mi.size;
        if (next <= addr) break;
        addr = next;
        if (mi.attr || !(mi.perm & Perm_R) || !mi.size) continue;   /* as nxdumptool memRetrieveProgramMemory */
        if (mi.size > 256ull * 1024 * 1024 || size + mi.size > 256ull * 1024 * 1024) {
            snprintf(err, errsz, "The ticket service's memory is too big to read.");
            ok = false;
            break;
        }
        u8 *t = realloc(data, size + mi.size);
        if (!t) { snprintf(err, errsz, "Not enough memory to read the ticket service."); ok = false; break; }
        data = t;
        rc = svcReadDebugProcessMemory(data + size, h, mi.addr, mi.size);
        if (R_FAILED(rc)) { snprintf(err, errsz, "Reading the ticket service failed: %s", rc_str(rc)); ok = false; break; }
        size += mi.size;
    } while (addr != 0);
    svcCloseHandle(h);
    if (!ok || !size) {
        if (ok) snprintf(err, errsz, "No readable memory was found in the ticket service.");
        if (data) { memset(data, 0, size); free(data); }
        return NULL;
    }
    *n = size;
    return data;
}

u32 plat_system_version(void) { return hosversionGet() & 0xFFFFFF; }

/* The base game's RomFS, found through the content databases. Used when the direct call isn't allowed. */
static bool game_fs_from_ncm(u64 app_id, FsFileSystem *out)
{
    if (R_FAILED(ncmInitialize())) return false;
    NcmStorageId st;
    char path[FS_MAX_PATH];
    bool ok = program_content(app_id, &st, path) &&
              R_SUCCEEDED(fsOpenFileSystemWithId(out, app_id, FsFileSystemType_ContentData, path, FsContentAttributes_All));
    ncmExit();
    return ok;
}

static void game_data_unmount(void)
{
    if (s_game_refs > 0) fsdevUnmountDevice(GAME_DEV);
    s_game_refs = 0;
    s_game_app = 0;
}

bool plat_game_data_open(u64 app_id, char *root, size_t rootsz)
{
    if (!app_id || !root || rootsz < sizeof(GAME_DEV ":/")) return false;
    if (s_game_refs > 0 && s_game_app == app_id) {   /* already open: share it */
        s_game_refs++;
        snprintf(root, rootsz, "%s:/", GAME_DEV);
        return true;
    }
    game_data_unmount();
    FsFileSystem fs;
    /* Resolves the game wherever it is installed, with its update applied when the system does so. */
    Result rc = fsOpenDataFileSystemByProgramId(&fs, app_id);
    if (R_FAILED(rc) && R_FAILED(fsOpenFileSystemWithPatch(&fs, app_id, FsFileSystemType_ContentData)) &&
        !game_fs_from_ncm(app_id, &fs)) { game_err("Opening the game's files failed", rc); return false; }
    if (fsdevMountDevice(GAME_DEV, fs) == -1) { game_err("Mounting the game's files failed", 0); return false; }   /* closes fs on failure */
    s_game_err[0] = '\0';
    s_game_refs = 1;
    s_game_app = app_id;
    snprintf(root, rootsz, "%s:/", GAME_DEV);
    return true;
}

void plat_game_data_close(void)
{
    if (s_game_refs > 1) s_game_refs--;
    else game_data_unmount();
}

/* ---------- the running game's memory (read only) ---------- */

#define MAIN_IMAGE_MAX (256u << 20)
#define DATA_READ_MAX  (64u << 20)    /* data is followed by zeroed memory (bss): read only its start */

static bool read_debug(Handle h, u64 addr, u8 *dst, u64 len)
{
    while (len) {
        u64 k = len > 0x100000 ? 0x100000 : len;
        if (R_FAILED(svcReadDebugProcessMemory(dst, h, addr, k))) return false;
        dst += k;
        addr += k;
        len -= k;
    }
    return true;
}

/* Reads one module (code, then read-only data, then data) of a process opened for debugging. */
static u8 *read_module(Handle h, u64 base, u64 msize, size_t *n, u32 off[3], u32 size[3], char *err, size_t errsz)
{
    static const u32 WANT[3] = { Perm_Rx, Perm_R, Perm_Rw };
    if (msize == 0 || msize > MAIN_IMAGE_MAX) { snprintf(err, errsz, "The game's main program has an unexpected size."); return NULL; }
    int seg = 0;
    u64 addr = base, end = base + msize;
    while (addr < end && seg < 3) {
        MemoryInfo mi;
        u32 pi;
        Result rc = svcQueryDebugProcessMemory(&mi, &pi, h, addr);
        if (R_FAILED(rc) || mi.size == 0 || mi.addr + mi.size <= addr) break;
        u64 rend = mi.addr + mi.size < end ? mi.addr + mi.size : end;
        if ((mi.perm & (Perm_R | Perm_W | Perm_X)) == WANT[seg]) {
            u64 len = rend - addr;
            if (seg == 2 && len > DATA_READ_MAX) len = DATA_READ_MAX;
            off[seg] = (u32)(addr - base);
            size[seg] = (u32)len;
            seg++;
        }
        addr = rend;
    }
    if (seg < 3) { snprintf(err, errsz, "The game's main program isn't laid out as expected."); return NULL; }
    size_t total = (size_t)off[2] + size[2];
    u8 *img = malloc(total);
    if (!img) { snprintf(err, errsz, "Not enough memory to read the game (%u MB). Open the app by holding R while starting a game.", (unsigned)(total >> 20)); return NULL; }
    for (int k = 0; k < 3; k++)
        if (!read_debug(h, base + off[k], img + off[k], size[k])) {
            free(img);
            snprintf(err, errsz, "Reading the game's memory failed.");
            return NULL;
        }
    *n = total;
    return img;
}

u8 *plat_running_main(u64 app_id, size_t *n, u32 off[3], u32 size[3], bool *running, char *err, size_t errsz)
{
    *n = 0;
    *running = false;
    err[0] = '\0';
    if (!plat_applet_mode()) {   /* opened as a game itself: no other game runs */
        snprintf(err, errsz, "Savequill was started in place of a game, so no game is running.");
        return NULL;
    }
    u64 pid = 0, tid = 0;
    Result rc = pmdmntInitialize();
    if (R_FAILED(rc)) { snprintf(err, errsz, "Checking for a running game failed: %s", rc_str(rc)); return NULL; }
    rc = pmdmntGetApplicationProcessId(&pid);
    bool none = R_FAILED(rc);
    if (R_SUCCEEDED(rc)) rc = pmdmntGetProgramId(&tid, pid);
    pmdmntExit();
    if (none) { snprintf(err, errsz, "No game is running."); return NULL; }
    if (R_FAILED(rc)) { snprintf(err, errsz, "Checking the running game failed: %s", rc_str(rc)); return NULL; }
    if (tid != app_id) { snprintf(err, errsz, "The game that's running isn't the one this save is for."); return NULL; }
    *running = true;
    LoaderModuleInfo mods[16];
    s32 nm = 0;
    rc = ldrDmntInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = ldrDmntGetProcessModuleInfo(pid, mods, 16, &nm);
        ldrDmntExit();
    }
    if (R_FAILED(rc) || nm <= 0 || nm > 16) {
        snprintf(err, errsz, "Listing the game's program parts failed: %s", rc_str(rc));
        return NULL;
    }
    /* Games load rtld first, then main, then the SDK; with only two parts, main is first. */
    int m = nm > 2 ? 1 : 0;
    Handle h;
    rc = svcDebugActiveProcess(&h, pid);
    if (R_FAILED(rc)) { snprintf(err, errsz, "The system didn't let the app read the game's memory: %s", rc_str(rc)); return NULL; }
    u8 *img = read_module(h, mods[m].base_address, mods[m].size, n, off, size, err, errsz);
    svcCloseHandle(h);   /* lets the game go on as before */
    return img;
}

/* ---------- home screen ---------- */

static bool s_sock_ok, s_nifm_ok, s_curl_ok;

void plat_status(PlatStatus *s)
{
    memset(s, 0, sizeof(*s));
    s->wifi = -1;
    if (!s_psm_tried) { s_psm_tried = true; s_psm_ok = R_SUCCEEDED(psmInitialize()); }
    u32 pct = 0;
    PsmChargerType ch;
    if (s_psm_ok && R_SUCCEEDED(psmGetBatteryChargePercentage(&pct)) && pct <= 100) {
        s->battery_known = true;
        s->battery = (int)pct;
        s->charging = R_SUCCEEDED(psmGetChargerType(&ch)) && ch != PsmChargerType_Unconnected;
    }
    if (!s_nifm_ok) s_nifm_ok = R_SUCCEEDED(nifmInitialize(NifmServiceType_User));
    NifmInternetConnectionType ty;
    NifmInternetConnectionStatus st;
    u32 strength = 0;
    if (s_nifm_ok && R_SUCCEEDED(nifmGetInternetConnectionStatus(&ty, &strength, &st)) &&
        st == NifmInternetConnectionStatus_Connected) {
        s->wired = ty == NifmInternetConnectionType_Ethernet;
        s->wifi = strength > 3 ? 3 : (int)strength;
    }
}

u8 *plat_user_image(const u64 uid[2], size_t *size)
{
    *size = 0;
    if (!s_acc_ok) return NULL;
    AccountUid u = { { uid[0], uid[1] } };
    AccountProfile p;
    if (!accountUidIsValid(&u) || R_FAILED(accountGetProfile(&p, u))) return NULL;
    u32 isz = 0, got = 0;
    u8 *buf = NULL;
    if (R_SUCCEEDED(accountProfileGetImageSize(&p, &isz)) && isz > 0 && isz <= 0x80000 && (buf = malloc(isz))) {
        if (R_FAILED(accountProfileLoadImage(&p, buf, isz, &got)) || got == 0 || got > isz) { free(buf); buf = NULL; }
        else *size = got;
    }
    accountProfileClose(&p);
    return buf;
}

bool plat_current_user(u64 uid[2])
{
    AccountUid u;
    if (!s_acc_ok) return false;
    if ((R_SUCCEEDED(accountGetPreselectedUser(&u)) && accountUidIsValid(&u)) ||
        (R_SUCCEEDED(accountGetLastOpenedUser(&u)) && accountUidIsValid(&u))) {
        uid[0] = u.uid[0];
        uid[1] = u.uid[1];
        return true;
    }
    return false;
}

const char *plat_switch_dir(void) { return "sdmc:/switch"; }
const char *plat_sd_root(void) { return "sdmc:/"; }

bool plat_can_launch(void) { return !plat_applet_mode(); }

bool plat_launch_game(u64 app_id, char *why, size_t whysz)
{
    if (!plat_can_launch()) { snprintf(why, whysz, "Games can only be started when the app runs in place of a game, not from the Album."); return false; }
    plat_unmount_save();
    plat_game_data_close();
    Result rc = appletRequestLaunchApplication(app_id, NULL);
    if (R_FAILED(rc)) { snprintf(why, whysz, "The system wouldn't start the game (%s).", rc_str(rc)); return false; }
    return true;
}

/* ---------- network ---------- */

static bool net_init(NetResult *r)
{
    if (!s_sock_ok) s_sock_ok = R_SUCCEEDED(socketInitializeDefault());
    if (!s_nifm_ok) s_nifm_ok = R_SUCCEEDED(nifmInitialize(NifmServiceType_User));
    if (!s_curl_ok && s_sock_ok) s_curl_ok = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    if (!s_sock_ok || !s_curl_ok) {
        snprintf(r->error, sizeof(r->error), "The network service couldn't start.");
        return false;
    }
    NifmInternetConnectionType ty;
    NifmInternetConnectionStatus st;
    u32 strength;
    if (s_nifm_ok && (R_FAILED(nifmGetInternetConnectionStatus(&ty, &strength, &st)) || st != NifmInternetConnectionStatus_Connected)) {
        r->offline = true;
        snprintf(r->error, sizeof(r->error), "The console isn't connected to the internet.");
        return false;
    }
    return true;
}

void plat_net_exit(void)
{
    if (s_curl_ok) curl_global_cleanup();
    if (s_nifm_ok) nifmExit();
    if (s_sock_ok) socketExit();
    s_curl_ok = s_nifm_ok = s_sock_ok = false;
}

typedef struct {
    FILE *out;
    u64 max, got;
    NetProgress cb;
    void *ud;
    NetResult *r;
} Xfer;

static size_t on_data(char *p, size_t sz, size_t nm, void *ud)
{
    Xfer *x = ud;
    size_t n = sz * nm;
    if (x->got + n > x->max) { x->r->too_big = true; return 0; }
    if (fwrite(p, 1, n, x->out) != n) { snprintf(x->r->error, sizeof(x->r->error), "Couldn't write to the SD card."); return 0; }
    x->got += n;
    return n;
}

static bool header_is(const char *line, size_t n, const char *name, const char **val)
{
    size_t l = strlen(name);
    if (n <= l || strncasecmp(line, name, l) != 0 || line[l] != ':') return false;
    *val = line + l + 1;
    return true;
}

static size_t on_header(char *p, size_t sz, size_t nm, void *ud)
{
    Xfer *x = ud;
    size_t n = sz * nm;
    char line[128];
    size_t k = n < sizeof(line) - 1 ? n : sizeof(line) - 1;
    memcpy(line, p, k);
    line[k] = '\0';
    const char *v;
    if (header_is(line, k, "x-ratelimit-remaining", &v)) x->r->rate_left = atoi(v);
    else if (header_is(line, k, "x-ratelimit-reset", &v)) x->r->rate_reset = atoll(v);
    return n;
}

static int on_progress(void *ud, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ut, curl_off_t un)
{
    (void)ut; (void)un;
    Xfer *x = ud;
    if (x->cb && !x->cb(x->ud, dlnow > 0 ? (u64)dlnow : 0, dltotal > 0 ? (u64)dltotal : 0)) {
        x->r->cancelled = true;
        return 1;
    }
    return 0;
}

int plat_http_get(const char *url, const char *const *headers, FILE *out, u64 max_bytes,
                  NetProgress cb, void *ud, NetResult *r)
{
    memset(r, 0, sizeof(*r));
    r->rate_left = -1;
    if (strncmp(url, "https://", 8) != 0) { snprintf(r->error, sizeof(r->error), "Only secure (https) addresses are allowed."); return -1; }
    if (!net_init(r)) return -1;
    CURL *c = curl_easy_init();
    if (!c) { snprintf(r->error, sizeof(r->error), "Out of memory."); return -1; }
    struct curl_slist *hl = NULL;
    for (int i = 0; headers && headers[i]; i++) {
        struct curl_slist *t = curl_slist_append(hl, headers[i]);
        if (!t) { curl_slist_free_all(hl); curl_easy_cleanup(c); snprintf(r->error, sizeof(r->error), "Out of memory."); return -1; }
        hl = t;
    }
    Xfer x = { out, max_bytes, 0, cb, ud, r };
    char eb[CURL_ERROR_SIZE] = "";
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, (long)CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, (long)CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);   /* the console's own trusted certificates */
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hl);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &x);
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, on_header);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &x);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &x);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)max_bytes);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 64L);     /* give up below 64 bytes/s ... */
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);      /* ... for 30 seconds */
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, eb);
    CURLcode cr = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &r->status);
    curl_slist_free_all(hl);
    curl_easy_cleanup(c);
    if (cr == CURLE_FILESIZE_EXCEEDED) r->too_big = true;
    if (cr != CURLE_OK) {
        if (!r->error[0]) snprintf(r->error, sizeof(r->error), "%s", eb[0] ? eb : curl_easy_strerror(cr));
        return -1;
    }
    return r->status == 200 ? 0 : -1;
}

/* ---------- Send to PC ---------- */

bool plat_lan_start(char *ip, size_t ipsz, char *why, size_t whysz)
{
    if (!s_sock_ok) s_sock_ok = R_SUCCEEDED(socketInitializeDefault());
    if (!s_nifm_ok) s_nifm_ok = R_SUCCEEDED(nifmInitialize(NifmServiceType_User));
    if (!s_sock_ok || !s_nifm_ok) { snprintf(why, whysz, "The network service couldn't start."); return false; }
    u32 a = 0;
    if (R_FAILED(nifmGetCurrentIpAddress(&a)) || a == 0) {
        snprintf(why, whysz, "The Switch isn't connected to a network. Connect it to Wi-Fi in System Settings first.");
        return false;
    }
    struct in_addr in = { .s_addr = a };
    snprintf(ip, ipsz, "%s", inet_ntoa(in));
    return true;
}

static bool s_awake;
void plat_keep_awake(bool on)
{
    if (on == s_awake) return;
    if (R_SUCCEEDED(appletSetAutoSleepDisabled(on))) s_awake = on;
}

/* USB: one interface of class 6 (still image, which MTP uses) with bulk in, bulk out and interrupt in. */
static bool s_usb_on, s_usb_was_up;
static UsbDsInterface *s_usb_if;
static UsbDsEndpoint *s_ep_in, *s_ep_out, *s_ep_int;
static UEvent s_usb_cancel;
static u8 *s_usb_buf;

static Result usb_setup(void)
{
    static const u16 langs[] = { 0x0409 };
    u8 im = 0, ip = 0, is = 0;
    Result rc = usbDsClearDeviceData();
    if (R_SUCCEEDED(rc)) rc = usbDsAddUsbLanguageStringDescriptor(NULL, langs, 1);
    if (R_SUCCEEDED(rc)) rc = usbDsAddUsbStringDescriptor(&im, "Savequill");
    if (R_SUCCEEDED(rc)) rc = usbDsAddUsbStringDescriptor(&ip, "Savequill");
    if (R_SUCCEEDED(rc)) rc = usbDsAddUsbStringDescriptor(&is, "SAVEQUILL0001");
    if (R_FAILED(rc)) return rc;

    struct usb_device_descriptor dd = {
        .bLength = USB_DT_DEVICE_SIZE, .bDescriptorType = USB_DT_DEVICE, .bcdUSB = 0x0110,
        .bMaxPacketSize0 = 0x40, .idVendor = 0x057E, .idProduct = 0x3000, .bcdDevice = 0x0100,
        .iManufacturer = im, .iProduct = ip, .iSerialNumber = is, .bNumConfigurations = 1,
    };
    rc = usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_Full, &dd);
    dd.bcdUSB = 0x0200;
    if (R_SUCCEEDED(rc)) rc = usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_High, &dd);
    dd.bcdUSB = 0x0300;
    dd.bMaxPacketSize0 = 0x09;
    if (R_SUCCEEDED(rc)) rc = usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_Super, &dd);
    static const u8 bos[0x16] = {
        0x05, USB_DT_BOS, 0x16, 0x00, 0x02,
        0x07, USB_DT_DEVICE_CAPABILITY, 0x02, 0x02, 0x00, 0x00, 0x00,
        0x0A, USB_DT_DEVICE_CAPABILITY, 0x03, 0x00, 0x0E, 0x00, 0x03, 0x00, 0x00, 0x00,
    };
    if (R_SUCCEEDED(rc)) rc = usbDsSetBinaryObjectStore(bos, sizeof(bos));
    if (R_SUCCEEDED(rc)) rc = usbDsRegisterInterface(&s_usb_if);
    if (R_FAILED(rc)) return rc;

    u8 n = s_usb_if->interface_index;
    struct usb_interface_descriptor id = {
        .bLength = USB_DT_INTERFACE_SIZE, .bDescriptorType = USB_DT_INTERFACE, .bInterfaceNumber = n,
        .bNumEndpoints = 3, .bInterfaceClass = 6, .bInterfaceSubClass = 1, .bInterfaceProtocol = 1,
    };
    struct usb_endpoint_descriptor ein = { USB_DT_ENDPOINT_SIZE, USB_DT_ENDPOINT, (u8)(USB_ENDPOINT_IN | (n + 1)), USB_TRANSFER_TYPE_BULK, 0x40, 0 };
    struct usb_endpoint_descriptor eout = { USB_DT_ENDPOINT_SIZE, USB_DT_ENDPOINT, (u8)(USB_ENDPOINT_OUT | (n + 1)), USB_TRANSFER_TYPE_BULK, 0x40, 0 };
    struct usb_endpoint_descriptor eint = { USB_DT_ENDPOINT_SIZE, USB_DT_ENDPOINT, (u8)(USB_ENDPOINT_IN | (n + 2)), USB_TRANSFER_TYPE_INTERRUPT, 0x1C, 0x10 };
    struct usb_ss_endpoint_companion_descriptor ss_bulk = { USB_DT_SS_ENDPOINT_COMPANION_SIZE, USB_DT_SS_ENDPOINT_COMPANION, 0x0F, 0, 0 };
    struct usb_ss_endpoint_companion_descriptor ss_int = { USB_DT_SS_ENDPOINT_COMPANION_SIZE, USB_DT_SS_ENDPOINT_COMPANION, 0, 0, 0x1C };

    static const UsbDeviceSpeed speeds[3] = { UsbDeviceSpeed_Full, UsbDeviceSpeed_High, UsbDeviceSpeed_Super };
    static const u16 bulk_size[3] = { 0x40, 0x200, 0x400 };
    static const u8 int_interval[3] = { 0x10, 0x08, 0x08 };
    for (int i = 0; i < 3 && R_SUCCEEDED(rc); i++) {
        bool ss = speeds[i] == UsbDeviceSpeed_Super;
        ein.wMaxPacketSize = eout.wMaxPacketSize = bulk_size[i];
        eint.bInterval = int_interval[i];
        rc = usbDsInterface_AppendConfigurationData(s_usb_if, speeds[i], &id, USB_DT_INTERFACE_SIZE);
        if (R_SUCCEEDED(rc)) rc = usbDsInterface_AppendConfigurationData(s_usb_if, speeds[i], &ein, USB_DT_ENDPOINT_SIZE);
        if (R_SUCCEEDED(rc) && ss) rc = usbDsInterface_AppendConfigurationData(s_usb_if, speeds[i], &ss_bulk, USB_DT_SS_ENDPOINT_COMPANION_SIZE);
        if (R_SUCCEEDED(rc)) rc = usbDsInterface_AppendConfigurationData(s_usb_if, speeds[i], &eout, USB_DT_ENDPOINT_SIZE);
        if (R_SUCCEEDED(rc) && ss) rc = usbDsInterface_AppendConfigurationData(s_usb_if, speeds[i], &ss_bulk, USB_DT_SS_ENDPOINT_COMPANION_SIZE);
        if (R_SUCCEEDED(rc)) rc = usbDsInterface_AppendConfigurationData(s_usb_if, speeds[i], &eint, USB_DT_ENDPOINT_SIZE);
        if (R_SUCCEEDED(rc) && ss) rc = usbDsInterface_AppendConfigurationData(s_usb_if, speeds[i], &ss_int, USB_DT_SS_ENDPOINT_COMPANION_SIZE);
    }
    if (R_SUCCEEDED(rc)) rc = usbDsInterface_RegisterEndpoint(s_usb_if, &s_ep_in, ein.bEndpointAddress);
    if (R_SUCCEEDED(rc)) rc = usbDsInterface_RegisterEndpoint(s_usb_if, &s_ep_out, eout.bEndpointAddress);
    if (R_SUCCEEDED(rc)) rc = usbDsInterface_RegisterEndpoint(s_usb_if, &s_ep_int, eint.bEndpointAddress);
    if (R_SUCCEEDED(rc)) rc = usbDsInterface_EnableInterface(s_usb_if);
    if (R_SUCCEEDED(rc)) rc = usbDsEnable();
    return rc;
}

bool plat_usb_start(char *why, size_t whysz)
{
    if (s_usb_on) return true;
    if (!hosversionAtLeast(5, 0, 0)) { snprintf(why, whysz, "USB transfer needs system version 5.0.0 or newer."); return false; }
    if (!s_usb_buf && !(s_usb_buf = aligned_alloc(0x1000, PLAT_USB_MAX))) { snprintf(why, whysz, "Out of memory."); return false; }
    ueventCreate(&s_usb_cancel, false);
    Result rc = usbDsInitialize();
    if (R_FAILED(rc)) {
        snprintf(why, whysz, "The USB port is in use by something else, like another app or a background tool (%s).", rc_str(rc));
        return false;
    }
    rc = usb_setup();
    if (R_FAILED(rc)) {
        usbDsExit();
        s_usb_if = NULL;
        snprintf(why, whysz, "USB couldn't be set up (%s).", rc_str(rc));
        return false;
    }
    s_usb_on = true;
    s_usb_was_up = false;
    return true;
}

static bool usb_up(void)
{
    UsbState st;
    return R_SUCCEEDED(usbDsGetState(&st)) && st == UsbState_Configured;
}

/* Waits for the PC to set the Switch up. 0 ready, -1 the connection went away, -2 cancelled. */
static int usb_wait_up(void)
{
    while (!usb_up()) {
        if (s_usb_was_up) { s_usb_was_up = false; return -1; }
        if (R_SUCCEEDED(waitSingle(waiterForUEvent(&s_usb_cancel), 100000000ull))) return -2;
    }
    s_usb_was_up = true;
    return 0;
}

static int usb_xfer(UsbDsEndpoint *ep, size_t size, u32 *got)
{
    int w = usb_wait_up();
    if (w) return w;
    u32 urb = 0;
    if (R_FAILED(usbDsEndpoint_PostBufferAsync(ep, s_usb_buf, size, &urb))) return -1;
    while (true) {
        s32 idx = -1;
        Result rc = waitMulti(&idx, 500000000ull, waiterForEvent(&ep->CompletionEvent), waiterForUEvent(&s_usb_cancel));
        if (R_SUCCEEDED(rc) && idx == 0) break;
        bool cancel = R_SUCCEEDED(rc) && idx == 1;
        if (cancel || !usb_up()) {
            usbDsEndpoint_Cancel(ep);
            eventWait(&ep->CompletionEvent, 1000000000ull);
            eventClear(&ep->CompletionEvent);
            if (!cancel) s_usb_was_up = false;
            return cancel ? -2 : -1;
        }
    }
    eventClear(&ep->CompletionEvent);
    UsbDsReportData rd;
    u32 n = 0;
    if (R_FAILED(usbDsEndpoint_GetReportData(ep, &rd)) || R_FAILED(usbDsParseReportData(&rd, urb, NULL, &n)) || n > size)
        return -1;
    *got = n;
    return 0;
}

int plat_usb_read(void *buf, size_t max)
{
    if (!s_usb_on) return -2;
    if (max > PLAT_USB_MAX) max = PLAT_USB_MAX;
    u32 got = 0;
    int rc = usb_xfer(s_ep_out, max, &got);
    if (rc) return rc;
    memcpy(buf, s_usb_buf, got);
    return (int)got;
}

int plat_usb_write(const void *buf, size_t n)
{
    if (!s_usb_on) return -2;
    const u8 *p = buf;
    do {
        size_t k = n > PLAT_USB_MAX ? PLAT_USB_MAX : n;
        if (k) memcpy(s_usb_buf, p, k);
        u32 got = 0;
        int rc = usb_xfer(s_ep_in, k, &got);
        if (rc) return rc;
        if (got != k) return -1;
        p += k;
        n -= k;
    } while (n);
    return 0;
}

size_t plat_usb_packet(void)
{
    UsbDeviceSpeed sp = UsbDeviceSpeed_None;
    if (!s_usb_on || R_FAILED(usbDsGetSpeed(&sp))) return 512;
    return sp == UsbDeviceSpeed_Super ? 1024 : sp == UsbDeviceSpeed_High ? 512 : 64;
}

void plat_usb_cancel(void) { if (s_usb_on) ueventSignal(&s_usb_cancel); }

void plat_usb_stop(void)
{
    if (!s_usb_on) return;
    usbDsDisable();
    usbDsExit();
    s_usb_if = NULL;
    s_ep_in = s_ep_out = s_ep_int = NULL;
    s_usb_on = false;
}

void plat_frame_done(struct SDL_Texture *frame) { (void)frame; }
#endif
