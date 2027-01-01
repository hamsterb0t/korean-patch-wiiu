/* All console API calls of the installer (wut + libmocha). Not built on the host.
 * API references: devkitPro/wut include/ and libraries/libwhb, wiiu-env/libmocha include/mocha/mocha.h.
 */
#include "platform_wiiu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <coreinit/cache.h>
#include <coreinit/energysaver.h>
#include <coreinit/filesystem_fsa.h>
#include <coreinit/ios.h>
#include <coreinit/mcp.h>
#include <coreinit/memfrmheap.h>
#include <coreinit/memheap.h>
#include <coreinit/memory.h>
#include <coreinit/mutex.h>
#include <coreinit/screen.h>
#include <coreinit/systeminfo.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <mocha/mocha.h>
#include <mocha/otp.h>
#include <nn/ac.h>
#include <proc_ui/procui.h>
#include <sysapp/launch.h>
#include <vpad/input.h>
#include <whb/proc.h>

#include "gfx.h"
#include "kp_http.h"

#define FRAME_HEAP_TAG 0x4B4F5054u /* 'KOPT' */
#define SCREEN_COLOUR 0x1A2A4AFFu  /* RGBA, dark blue */
#define MLC_MOUNT_NAME "storage_mlc"
#define MLC_MOUNT_PATH "/vol/storage_mlc01"
#define SD_FSA_PATH "/vol/external01"
/* frames a failed VPADRead may reuse the last held buttons before they count as released */
#define HOLD_GRACE_FRAMES 10

static int s_screen_init;   /* OSScreenInit done */
static int s_foreground;    /* buffers allocated, drawing allowed */
static int s_proc_init;
static int s_mocha_init;
static int s_mlc_mounted;
static int s_exit_requested;
static int s_busy;
static BOOL s_home_was_enabled;
static int s_apd_was_enabled;
static uint32_t s_last_held;
static int s_read_failures;

/* ------------------------------------------------------------------ screen */

/* Everything on screen is drawn by one thread on another core, so the picture keeps moving while the main thread
 * sits in the engine. wiiu_present only hands over the text; s_lock guards all of this. */
typedef struct { OSScreenID id; int w, h, pitch; uint32_t size; void *buf; uint32_t *pic; } out_screen;
static out_screen s_out[2] = {{SCREEN_DRC, 854, 480, 896, 0, NULL, NULL}, {SCREEN_TV, 1280, 720, 1280, 0, NULL, NULL}};
static OSMutex s_lock;
static ui_screen s_want, s_shown;   /* handed over / in the pictures */
static int s_have_want, s_have_shown, s_dirty;
static int s_korean;                /* gfx.cpp can draw; otherwise OSScreen's ASCII letters */
static OSThread s_thread __attribute__((aligned(16)));
static uint8_t s_stack[128 * 1024] __attribute__((aligned(16)));
static volatile int s_thread_run;

/* OSScreen buffers live in the MEM1 frame heap, which belongs to the app only while it is
 * in the foreground: allocate on ACQUIRE, free on RELEASE (ProcUI callbacks). */
static uint32_t screen_acquire(void *context)
{
    MEMHeapHandle heap = MEMGetBaseHeapHandle(MEM_BASE_HEAP_MEM1);
    int i;
    (void)context;
    OSLockMutex(&s_lock);
    MEMRecordStateForFrmHeap(heap, FRAME_HEAP_TAG);
    for (i = 0; i < 2; i++)
        s_out[i].buf = MEMAllocFromFrmHeapEx(heap, s_out[i].size, 0x100);
    if (!s_out[0].buf || !s_out[1].buf) {
        MEMFreeByStateToFrmHeap(heap, FRAME_HEAP_TAG);
        s_out[0].buf = s_out[1].buf = NULL;
        s_foreground = 0;
    } else {
        for (i = 0; i < 2; i++)
            OSScreenSetBufferEx(s_out[i].id, s_out[i].buf);
        s_foreground = 1;
        s_dirty = 1;
    }
    OSUnlockMutex(&s_lock);
    return 0;
}

static uint32_t screen_release(void *context)
{
    (void)context;
    OSLockMutex(&s_lock);
    if (s_out[0].buf || s_out[1].buf)
        MEMFreeByStateToFrmHeap(MEMGetBaseHeapHandle(MEM_BASE_HEAP_MEM1), FRAME_HEAP_TAG);
    s_out[0].buf = s_out[1].buf = NULL;
    s_foreground = 0;
    OSUnlockMutex(&s_lock);
    return 0;
}

/* The half of the buffer OSScreen draws into now: seen by letting it draw one dot. */
static uint32_t *back_buffer(const out_screen *o)
{
    volatile uint32_t *p = (volatile uint32_t *)o->buf;
    p[0] = 0;
    OSScreenPutPixelEx(o->id, 0, 0, 0x12345678);
    return (uint32_t *)o->buf + (p[0] ? 0 : o->size / 8);
}

static uint64_t now_ms(void) { return (uint64_t)OSTicksToMilliseconds(OSGetSystemTime()); }

/* with s_lock held */
static void draw_now(void)
{
    uint64_t now = now_ms();
    int i, r;
    scr_tick(&s_want, now);
    for (i = 0; i < 2; i++) {
        out_screen *o = &s_out[i];
        if (s_korean) {
            uint32_t bytes = (uint32_t)(o->pitch * o->h * 4), *to = back_buffer(o);
            gfx_draw(o->pic, o->w, o->h, o->pitch, &s_want, s_have_shown ? &s_shown : NULL, now);
            if (bytes > o->size / 2)
                bytes = o->size / 2;
            memcpy(to, o->pic, bytes);
            DCFlushRange(to, bytes);
        } else {
            char line[UI_COLS + 1];
            OSScreenClearBufferEx(o->id, SCREEN_COLOUR);
            for (r = 0; r < UI_ROWS; r++) {
                scr_ascii(&s_want, r, line, sizeof(line));
                if (line[0])
                    OSScreenPutFontEx(o->id, 0, (uint32_t)r, line);
            }
            DCFlushRange(o->buf, o->size);
        }
    }
    for (i = 0; i < 2; i++)
        OSScreenFlipBuffersEx(s_out[i].id);
    s_shown = s_want;
    s_have_shown = 1;
}

static int draw_thread(int argc, void *argv)
{
    uint64_t last = 0;
    (void)argc;
    (void)argv;
    while (s_thread_run) {
        OSLockMutex(&s_lock);
        if (s_foreground && s_have_want && (s_dirty || (s_want.busy_row && now_ms() - last >= 100))) {
            s_dirty = 0;
            last = now_ms();
            draw_now();
        }
        OSUnlockMutex(&s_lock);
        OSSleepTicks(OSMillisecondsToTicks(20));
    }
    return 0;
}

void wiiu_present(const ui_screen *s)
{
    if (!s)
        return;
    OSLockMutex(&s_lock);
    if (!s_have_want || memcmp(&s_want, s, sizeof(*s)) != 0) {
        s_want = *s;
        s_have_want = 1;
        s_dirty = 1;
    }
    OSUnlockMutex(&s_lock);
}

int wiiu_korean(void) { return s_korean; }

void wiiu_core_init(void)
{
    void *kr = NULL, *std = NULL;
    uint32_t kr_size = 0, std_size = 0;
    int i;

    WHBProcInit();
    s_proc_init = 1;
    OSInitMutex(&s_lock);
    if (!OSGetSharedData(OS_SHAREDDATATYPE_FONT_KOREAN, 0, &kr, &kr_size))
        kr = NULL;
    if (!OSGetSharedData(OS_SHAREDDATATYPE_FONT_STANDARD, 0, &std, &std_size))
        std = NULL;
    for (i = 0; i < 2; i++)
        s_out[i].pic = (uint32_t *)malloc((size_t)(s_out[i].pitch * s_out[i].h) * 4);
    s_korean = s_out[0].pic && s_out[1].pic && gfx_fonts(kr, kr_size, std, std_size);
    if (s_korean)
        for (i = 0; i < 2; i++)
            memset(s_out[i].pic, 0, (size_t)(s_out[i].pitch * s_out[i].h) * 4);
    OSScreenInit();
    s_screen_init = 1;
    for (i = 0; i < 2; i++)
        s_out[i].size = OSScreenGetBufferSizeEx(s_out[i].id);
    screen_acquire(NULL);
    OSScreenEnableEx(SCREEN_TV, TRUE);
    OSScreenEnableEx(SCREEN_DRC, TRUE);
    ProcUIRegisterCallback(PROCUI_CALLBACK_ACQUIRE, screen_acquire, NULL, 100);
    ProcUIRegisterCallback(PROCUI_CALLBACK_RELEASE, screen_release, NULL, 100);
    s_thread_run = 1;
    if (OSCreateThread(&s_thread, draw_thread, 0, NULL, s_stack + sizeof(s_stack), sizeof(s_stack), 17, OS_THREAD_ATTRIB_AFFINITY_CPU2)) {
        OSSetThreadName(&s_thread, "kopatch draw");
        OSResumeThread(&s_thread);
    } else {
        s_thread_run = 0;
    }
}

/* ------------------------------------------------------------------ font in use, language */

/* size of the TrueType font at p (n bytes readable), 0 = no font there */
static uint32_t font_size(const uint8_t *p, uint32_t n)
{
#define BE32(q) ((uint32_t)(q)[0] << 24 | (uint32_t)(q)[1] << 16 | (uint32_t)(q)[2] << 8 | (q)[3])
    uint32_t i, tables, end = 0;
    if (n < 12 || BE32(p) != 0x00010000u)
        return 0;
    tables = (uint32_t)p[4] << 8 | p[5];
    if (tables < 7 || tables > 40 || n < 12 + 16 * tables)
        return 0;
    for (i = 0; i < tables; i++) {
        const uint8_t *t = p + 12 + 16 * i;
        uint32_t off = BE32(t + 8), len = BE32(t + 12);
        if (off > n || len > n - off)
            return 0;
        if (off + len > end)
            end = off + len;
    }
    return (end + 3) & ~3u;
#undef BE32
}

/* The standard font the console loaded at power-on. A font plugin may hand out another one, but the fonts of the
 * console lie one after the other in shared memory (0xF8000000...), so it is found next to the other three. */
static const uint8_t *console_font(uint32_t *size)
{
    static const OSSharedDataType OTHER[] = {OS_SHAREDDATATYPE_FONT_KOREAN, OS_SHAREDDATATYPE_FONT_CHINESE, OS_SHAREDDATATYPE_FONT_TAIWANESE};
    uint32_t at[4], len[4], i, j;
    void *p = NULL;
    if (OSGetSharedData(OS_SHAREDDATATYPE_FONT_STANDARD, 0, &p, size) && p && (uint32_t)p >= 0xF0000000u)
        return (const uint8_t *)p;
    for (i = 0; i < 3; i++) {
        at[i] = len[i] = 0;
        if (OSGetSharedData(OTHER[i], 0, &p, &len[i]) && (uint32_t)p >= 0xF0000000u)
            at[i] = (uint32_t)p;
    }
    for (i = 0; i < 3; i++) { /* a gap between two of them */
        uint32_t from = (at[i] + len[i] + 3) & ~3u, to = 0, q;
        if (!at[i])
            continue;
        for (j = 0; j < 3; j++)
            if (at[j] > at[i] && (!to || at[j] < to))
                to = at[j];
        if (!to || to <= from + 100000)
            continue;
        for (q = from; q < from + 0x2000; q += 4)
            if ((*size = font_size((const uint8_t *)q, to - q)) > 100000)
                return (const uint8_t *)q;
    }
    return NULL;
}

static int pf_font_now(void *ctx, uint8_t sha1[20])
{
    uint32_t size = 0;
    const uint8_t *p = console_font(&size);
    char hex[41];
    FILE *f;
    (void)ctx;
    if (p) {
        kp_sha1(p, size, sha1);
        kp_sha1_hex(sha1, hex);
    }
    f = fopen(WIIU_SD_BASE "/font_memory.txt", "w");
    if (f) {
        static const char *const NAME[] = {"Cn", "Kr", "Std (may be a plugin's)", "Tw"};
        int i;
        if (p) fprintf(f, "console font in memory: %u B at %p, sha1 %s\n", (unsigned)size, (const void *)p, hex);
        else fprintf(f, "console font in memory: not found\n");
        for (i = 0; i < 4; i++) {
            void *q = NULL;
            uint32_t n = 0;
            BOOL ok = OSGetSharedData((OSSharedDataType)i, 0, &q, &n);
            fprintf(f, "%s: %d %p %u B\n", NAME[i], (int)ok, q, (unsigned)n);
        }
        fclose(f);
    }
    return p ? 0 : -1;
}

ui_lang wiiu_language(void)
{
    int c = 0;
    FILE *f = fopen(WIIU_SD_BASE "/language.txt", "r");
    if (f) {
        c = fgetc(f);
        fclose(f);
    }
    return c == 'e' || !s_korean ? UI_LANG_EN : UI_LANG_KO;
}

static void pf_save_lang(void *ctx, ui_lang lang)
{
    FILE *f = fopen(WIIU_SD_BASE "/language.txt", "w");
    (void)ctx;
    if (f) {
        fputs(lang == UI_LANG_EN ? "en\n" : "ko\n", f);
        fclose(f);
    }
}

/* ------------------------------------------------------------------ mocha / mlc */

int wiiu_mocha_init(char *err, size_t errlen)
{
    MochaUtilsStatus st = Mocha_InitLibrary();
    if (st != MOCHA_RESULT_SUCCESS) {
        snprintf(err, errlen, "Mocha_InitLibrary failed: %s", Mocha_GetStatusStr(st));
        return -1;
    }
    s_mocha_init = 1;
    /* dev_path NULL: reuse the system's existing /vol/storage_mlc01 mount */
    st = Mocha_MountFS(MLC_MOUNT_NAME, NULL, MLC_MOUNT_PATH);
    if (st != MOCHA_RESULT_SUCCESS) {
        snprintf(err, errlen, "Mounting %s failed: %s", MLC_MOUNT_PATH, Mocha_GetStatusStr(st));
        return -1;
    }
    s_mlc_mounted = 1;
    return 0;
}

/* ------------------------------------------------------------------ system info */

static const char *region_name(MCPRegion r)
{
    switch (r) {
    case MCP_REGION_JAPAN: return "JPN";
    case MCP_REGION_USA: return "USA";
    case MCP_REGION_EUROPE: return "EUR";
    case MCP_REGION_CHINA: return "CHN";
    case MCP_REGION_KOREA: return "KOR";
    case MCP_REGION_TAIWAN: return "TWN";
    }
    return NULL;
}

void wiiu_sysinfo(char *region, size_t region_len, char *sysver, size_t sysver_len)
{
    /* IOS buffers: keep them 0x40-aligned to be safe */
    static MCPSysProdSettings prod __attribute__((aligned(0x40)));
    static MCPSystemVersion ver __attribute__((aligned(0x40)));
    int32_t h;

    snprintf(region, region_len, "?");
    snprintf(sysver, sysver_len, "?");
    h = MCP_Open();
    if (h < 0)
        return;
    memset(&prod, 0, sizeof(prod));
    if (MCP_GetSysProdSettings(h, &prod) >= 0) {
        const char *name = region_name(prod.product_area);
        if (name)
            snprintf(region, region_len, "%s", name);
        else
            snprintf(region, region_len, "0x%02X", (unsigned)prod.product_area);
    }
    memset(&ver, 0, sizeof(ver));
    if (MCP_GetSystemVersion(h, &ver) >= 0) {
        char rc = (ver.region >= 0x20 && ver.region < 0x7f) ? ver.region : '?';
        snprintf(sysver, sysver_len, "%u.%u.%u%c", (unsigned)ver.major, (unsigned)ver.minor, (unsigned)ver.patch, rc);
    }
    MCP_Close(h);
}

/* ------------------------------------------------------------------ ui_platform */

static void pf_present(void *ctx, const ui_screen *s)
{
    (void)ctx;
    wiiu_present(s);
}

/* One /dev/fsa client for the life of the app, opened when first needed. 0 = none. */
static FSAClientHandle s_fsa;
static int s_fsa_unlocked;
static FSAClientHandle fsa_client(void)
{
    if (s_fsa <= 0) {
        s_fsa = FSAAddClient(NULL);
        if (s_fsa <= 0)
            return 0;
    }
    if (!s_fsa_unlocked && s_mocha_init)
        s_fsa_unlocked = Mocha_UnlockFSClientEx(s_fsa) == MOCHA_RESULT_SUCCESS;
    return s_fsa;
}

/* After a write run: ask the FS to commit the MLC volume (renames included) so that a power cut
 * right after "done" cannot lose them. File contents were already flushed per file (the engine
 * calls fsync, which libmocha's devoptab maps to FSAFlushFile). Best effort; errors are ignored. */
static void flush_mlc(void)
{
    FSAClientHandle h;
    if (!s_mlc_mounted)
        return;
    h = fsa_client();
    if (h > 0 && s_fsa_unlocked)
        (void)FSAFlushVolume(h, MLC_MOUNT_PATH);
}

static void pf_set_busy(void *ctx, int busy)
{
    (void)ctx;
    if (busy && !s_busy) {
        uint32_t apd = 0;
        /* The HOME menu cannot open while files are written (and ProcUI messages are not
         * processed during that time anyway). The power button cannot be blocked: the engine's
         * .kptmp/.kpold recovery repairs an interrupted run on the next start. */
        s_home_was_enabled = OSIsHomeButtonMenuEnabled();
        OSEnableHomeButtonMenu(FALSE);
        s_apd_was_enabled = (IMIsAPDEnabled(&apd) == 0 && apd) ? 1 : 0;
        if (s_apd_was_enabled)
            IMDisableAPD();
        s_busy = 1;
    } else if (!busy && s_busy) {
        flush_mlc();
        if (s_apd_was_enabled)
            IMEnableAPD();
        OSEnableHomeButtonMenu(s_home_was_enabled);
        s_busy = 0;
    }
}

/* FSA free space of the SD card (wut's statvfs returns ENOSYS for the SD card). */
static int fsa_free(const char *path, uint64_t *out)
{
    FSAClientHandle h;
    FSError e;
    uint64_t freeb = 0;
    h = fsa_client(); /* not unlocked: the query of the system storage fails and its space counts as unknown */
    if (h <= 0)
        return -1;
    e = FSAGetFreeSpaceSize(h, path, &freeb);
    if (e < 0)
        return -1;
    *out = freeb;
    return 0;
}

static int pf_sd_free(void *ctx, uint64_t *out)
{
    (void)ctx;
    return fsa_free(SD_FSA_PATH, out);
}

static int pf_mlc_free(void *ctx, uint64_t *out)
{
    (void)ctx;
    return fsa_free(MLC_MOUNT_PATH, out);
}

/* Owner, group and full permissions of a system file (kp_options.keep_owner). wut has the request but no function for
 * changing the owner; it is an ordinary ioctl of /dev/fsa (FSA_COMMAND_CHANGE_OWNER), sent on the client's own handle the way
 * coreinit sends the others. The result is read back: whatever the ioctl says, only a file that matches may go live. */
static int fsa_path(const char *path, char *out, size_t size)
{
    static const char prefix[] = MLC_MOUNT_NAME ":";
    if (strncmp(path, prefix, sizeof(prefix) - 1) != 0)
        return -1;
    return (size_t)snprintf(out, size, MLC_MOUNT_PATH "%s", path + sizeof(prefix) - 1) < size ? 0 : -1;
}

static int pf_keep_owner(void *ctx, const char *from, const char *to, char *note, size_t note_size)
{
    static FSAShimBuffer shim __attribute__((aligned(0x40)));
    static char a[FS_MAX_PATH + 1], b[FS_MAX_PATH + 1];
    FSAStat sa, sb;
    FSAClientHandle h;
    int rc = -1, ioc = 0, mode = 0;

    (void)ctx;
    if (fsa_path(from, a, sizeof(a)) != 0 || fsa_path(to, b, sizeof(b)) != 0) {
        snprintf(note, note_size, "bad path");
        return -1;
    }
    h = fsa_client();
    if (h <= 0) {
        snprintf(note, note_size, "no FSA client");
        return -1;
    }
    if (!s_fsa_unlocked) {
        snprintf(note, note_size, "FSA client not unlocked");
    } else if (FSAGetStat(h, a, &sa) < 0 || FSAGetStat(h, b, &sb) < 0) {
        snprintf(note, note_size, "cannot read the owner");
    } else {
        if (sa.mode != sb.mode)
            mode = (int)FSAChangeMode(h, b, sa.mode);
        if (sa.owner != sb.owner || sa.group != sb.group) {
            memset(&shim, 0, sizeof(shim));
            snprintf(shim.request.changeOwner.path, sizeof(shim.request.changeOwner.path), "%s", b);
            shim.request.changeOwner.owner = sa.owner;
            shim.request.changeOwner.group = sa.group;
            ioc = (int)IOS_Ioctl((IOSHandle)h, FSA_COMMAND_CHANGE_OWNER, &shim.request, sizeof(shim.request), &shim.response, sizeof(shim.response));
        }
        snprintf(note, note_size, "owner %08x:%x mode %03x", (unsigned)sa.owner, (unsigned)sa.group, (unsigned)sa.mode);
        if (FSAGetStat(h, b, &sb) >= 0 && sa.owner == sb.owner && sa.group == sb.group && !(sa.mode & ~sb.mode))
            rc = 0;
        else
            snprintf(note, note_size, "owner %08x:%x mode %03x not %08x:%x %03x (%x %x)", (unsigned)sb.owner, (unsigned)sb.group, (unsigned)sb.mode,
                     (unsigned)sa.owner, (unsigned)sa.group, (unsigned)sa.mode, (unsigned)ioc, (unsigned)mode);
    }
    return rc;
}

static uint64_t pf_now_ms(void *ctx)
{
    (void)ctx;
    return now_ms();
}

/* Only the SD font plugin and its .off name: anything else is refused. */
static int plugin_path(const char *path)
{
    static const char OFF[] = WIIU_FONT_PLUGIN ".off";
    return path && (strcmp(path, WIIU_FONT_PLUGIN) == 0 || strcmp(path, OFF) == 0);
}

static int pf_file_exists(void *ctx, const char *path)
{
    struct stat st;
    (void)ctx;
    return plugin_path(path) && stat(path, &st) == 0 && S_ISREG(st.st_mode) ? 1 : 0;
}

static int pf_file_rename(void *ctx, const char *from, const char *to)
{
    (void)ctx;
    return plugin_path(from) && plugin_path(to) && rename(from, to) == 0 ? 0 : -1;
}

static int pf_file_remove(void *ctx, const char *path)
{
    (void)ctx;
    return plugin_path(path) && remove(path) == 0 ? 0 : -1;
}

/* ------------------------------------------------------------------ originals from Nintendo's server */

static kp_nus *s_nus;
static kp_http s_http = {KP_NUS_URL, NULL};
static int s_ac_init;

/* version of an installed title: the download must be of exactly that one */
static int title_version(void *ctx, uint64_t tid)
{
    static MCPTitleListType info __attribute__((aligned(0x40)));
    int32_t h = MCP_Open();
    int v = KP_NUS_NO_TITLE;
    (void)ctx;
    if (h < 0)
        return v;
    memset(&info, 0, sizeof(info));
    if (MCP_GetTitleInfo(h, tid, &info) >= 0)
        v = info.titleVersion;
    MCP_Close(h);
    return v;
}

/* Network connection and the console's own common key (from its OTP through Mocha; kept in memory only). */
static int nus_open(char *why, size_t why_size)
{
    static WiiUConsoleOTP otp __attribute__((aligned(0x40)));
    kp_nus_io io;
    MochaUtilsStatus st;
    if (s_nus)
        return KP_OK;
    if (!s_ac_init) {
        if (ACInitialize().value < 0 || ACConnect().value < 0) {
            snprintf(why, why_size, "cannot reach the server: no network connection");
            return KP_E_IO;
        }
        s_ac_init = 1;
    }
    memset(&io, 0, sizeof(io));
    st = Mocha_ReadOTP(&otp);
    if (st != MOCHA_RESULT_SUCCESS) {
        snprintf(why, why_size, "cannot read the console's key: %s", Mocha_GetStatusStr(st));
        return KP_E_ARG;
    }
    memcpy(io.common_key, otp.wiiUBank.wiiUCommonKey, sizeof(io.common_key));
    memset(&otp, 0, sizeof(otp));
    io.ctx = &s_http;
    io.get = kp_http_get;
    io.title_version = title_version;
    st = kp_nus_new(&io, &s_nus) == KP_OK ? MOCHA_RESULT_SUCCESS : MOCHA_RESULT_OUT_OF_MEMORY;
    memset(&io, 0, sizeof(io));
    if (st != MOCHA_RESULT_SUCCESS) {
        snprintf(why, why_size, "out of memory");
        return KP_E_NOMEM;
    }
    return KP_OK;
}

static int pf_fetch_original(void *ctx, const char *rel, const uint8_t (*accept)[20], size_t count, kp_buf *out, char *why,
                             size_t why_size)
{
    int rc = nus_open(why, why_size);
    (void)ctx;
    return rc != KP_OK ? rc : kp_nus_fetch(s_nus, rel, accept, count, out, why, why_size);
}

static const ui_platform s_platform = {NULL,          pf_present,     pf_set_busy,     pf_sd_free,     pf_now_ms,
                                       pf_mlc_free,   pf_keep_owner,  pf_font_now,     pf_save_lang,   pf_file_exists,
                                       pf_file_rename, pf_file_remove, pf_fetch_original};

const ui_platform *wiiu_ui_platform(void)
{
    return &s_platform;
}

/* ------------------------------------------------------------------ loop */

int wiiu_running(void)
{
    return WHBProcIsRunning() ? 1 : 0;
}

static uint32_t map_buttons(uint32_t v)
{
    uint32_t b = 0;
    if (v & VPAD_BUTTON_A) b |= UI_BTN_A;
    if (v & VPAD_BUTTON_B) b |= UI_BTN_B;
    if (v & VPAD_BUTTON_X) b |= UI_BTN_X;
    if (v & VPAD_BUTTON_Y) b |= UI_BTN_Y;
    if (v & VPAD_BUTTON_UP) b |= UI_BTN_UP;
    if (v & VPAD_BUTTON_DOWN) b |= UI_BTN_DOWN;
    if (v & VPAD_BUTTON_LEFT) b |= UI_BTN_LEFT;
    if (v & VPAD_BUTTON_RIGHT) b |= UI_BTN_RIGHT;
    if (v & VPAD_BUTTON_L) b |= UI_BTN_L;
    if (v & VPAD_BUTTON_R) b |= UI_BTN_R;
    if (v & VPAD_BUTTON_MINUS) b |= UI_BTN_LANG;
    if (v & VPAD_BUTTON_PLUS) b |= UI_BTN_PLUS;
    return b;
}

static int s_battery = -1;
int wiiu_battery(void) { return s_battery; }
uint32_t wiiu_poll(uint32_t *held)
{
    VPADStatus st;
    VPADReadError err = VPAD_READ_SUCCESS;
    int32_t n;

    OSSleepTicks(OSMillisecondsToTicks(16));
    memset(&st, 0, sizeof(st));
    n = VPADRead(VPAD_CHAN_0, &st, 1, &err);
    if (n > 0 && err == VPAD_READ_SUCCESS) {
        s_read_failures = 0;
        s_battery = st.battery;
        s_last_held = map_buttons(st.hold);
        *held = s_last_held;
        return map_buttons(st.trigger);
    }
    /* no new sample: keep the held state briefly, then treat as released so a
     * disconnected GamePad can never complete a hold-to-confirm */
    s_battery = -1;
    if (++s_read_failures > HOLD_GRACE_FRAMES)
        s_last_held = 0;
    *held = s_last_held;
    return 0;
}

void wiiu_request_exit(void)
{
    if (s_exit_requested)
        return;
    s_exit_requested = 1;
    SYSLaunchMenu();
}

void wiiu_shutdown(void)
{
    pf_set_busy(NULL, 0);
    kp_nus_free(s_nus);
    s_nus = NULL;
    if (s_ac_init) {
        ACFinalize();
        s_ac_init = 0;
    }
    if (s_fsa > 0) {
        FSADelClient(s_fsa);
        s_fsa = 0;
        s_fsa_unlocked = 0;
    }
    if (s_mlc_mounted) {
        Mocha_UnmountFS(MLC_MOUNT_NAME);
        s_mlc_mounted = 0;
    }
    if (s_mocha_init) {
        Mocha_DeInitLibrary();
        s_mocha_init = 0;
    }
    if (s_thread_run) {
        s_thread_run = 0;
        OSJoinThread(&s_thread, NULL);
    }
    if (s_screen_init) {
        if (s_foreground) {
            OSScreenShutdown();
            screen_release(NULL);
        }
        s_screen_init = 0;
    }
    if (s_proc_init) {
        WHBProcShutdown();
        s_proc_init = 0;
    }
}
