// Korean system font and application names from the SD card (Aroma plugin).
// Font: applications get the standard system font with OSGetSharedData(FONT_STANDARD); when sd:/wiiu/kopatch/CafeStd.ttf exists, is a
// complete font and is not the very font the console already has, they get a copy of that file instead, in every process. Option
// "Chinese characters" (default: when the multilingual keyboard has Chinese input on): sd:/wiiu/kopatch/CafeStd-cn.ttf instead, to
// system software only (games keep the console's font).
// font_log.txt also says which font the console itself keeps in memory. Names: sd:/wiiu/kopatch/names.txt (names.h) replaces the Japanese-slot names of the listed system applications when
// the menu or another application reads them. The plugin writes nothing to the console: without it the installed font and names
// are back (the menu itself may keep a new name in its icon cache until that application is updated).
#include "fontfile.h"
#include "names.h"
#include <coreinit/cache.h>
#include <coreinit/debug.h>
#include <coreinit/time.h>
#include <coreinit/filesystem.h>
#include <coreinit/memory.h>
#include <coreinit/mutex.h>
#include <coreinit/title.h>
#include <cstdio>
#include <malloc.h>
#include <wups.h>
#include <wups/config/WUPSConfigCategory.h>
#include <wups/config/WUPSConfigItemMultipleValues.h>
#include <cstring>

WUPS_PLUGIN_NAME("Korean Font and App Names (SD)");
WUPS_PLUGIN_DESCRIPTION("System font and application names from sd:/wiiu/kopatch");
WUPS_PLUGIN_VERSION("v0.7");
WUPS_PLUGIN_AUTHOR("hamsterb0t");
WUPS_PLUGIN_LICENSE("MIT");
WUPS_USE_WUT_DEVOPTAB();
WUPS_USE_STORAGE("kopatch_font");

static const char FONT[] = "fs:/vol/external01/wiiu/kopatch/CafeStd.ttf", FONT_CN[] = "fs:/vol/external01/wiiu/kopatch/CafeStd-cn.ttf", LOG[] = "fs:/vol/external01/wiiu/kopatch/font_log.txt",
                  NAMES[] = "fs:/vol/external01/wiiu/kopatch/names.txt", FOUND[] = "fs:/vol/external01/wiiu/kopatch/names_found.txt";
static uint8_t *g_font;                  // kept for the whole session (plugin memory, the same address in every application)
static uint32_t g_size;
// The font with Chinese characters added (CafeStd-cn.ttf, about 10 MB) is for what is typed with the Chinese keyboard (folder names...).
// Option: automatic (default: used when the multilingual keyboard has Chinese input turned on), off, on. Some games lay text out
// wrongly with it (Wii Sports Club: the spaces between English words vanished), so it goes to system software only, never to games.
enum { CN_AUTO, CN_OFF, CN_ON };
static int32_t g_cnMode = CN_AUTO;
static bool g_chinese, g_systemOnly;     // g_chinese: decided once per power-on, when the font is loaded
static const char KBD_SETTINGS[] = "fs:/vol/external01/wiiu/ukbd_settings.txt";
static bool g_give = true;               // false when the console already has the very same font: then nothing is replaced
static bool g_tried, g_icons;            // g_icons: the Wii U Menu or the Daily Log runs (they read the icon database)
static AppNames g_names;
static FoundNames g_found;
static OSMutex g_lock;
static const char *g_result = "";
static char g_console[160];              // the font the console loaded at power-on, and when this plugin started
static volatile uint32_t g_asked[32];    // font requests per process (OSGetUPID)
static volatile uint32_t g_meta, g_cache;                                    // names replaced: from meta.xml, from the icon database or server

// The multilingual keyboard's own settings file: on with at least one Chinese way of input.
static bool keyboard_chinese() {
    FILE *f = fopen(KBD_SETTINGS, "rb");
    if (!f) return false;
    char line[64];
    bool on = false, zh = false;
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "enabled=1", 9)) on = true;
        else if (!strncmp(line, "zh_", 3) && strchr(line, '=') && strchr(line, '=')[1] == '1') zh = true;
    }
    fclose(f);
    return on && zh;
}

static const char *load() {
    g_chinese = g_cnMode == CN_ON || (g_cnMode == CN_AUTO && keyboard_chinese());
    FILE *f = g_chinese ? fopen(FONT_CN, "rb") : nullptr;
    g_systemOnly = f != nullptr;
    if (!f) f = fopen(FONT, "rb");
    if (!f) return "no font file";
    const char *err = nullptr;
    uint8_t *p = nullptr;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 100000 || size > (16 << 20)) err = "size out of range";
    else if (!(p = (uint8_t *)memalign(64, (size + 63) & ~63))) err = "no memory";
    else if (fread(p, 1, size, f) != (size_t)size) err = "read error";
    else if (!font_file_ok(p, size)) err = "damaged font file";
    fclose(f);
    if (err) { free(p); return err; }
    DCFlushRange(p, size);
    g_size = size; g_font = p;
    return "font loaded";
}

static void load_names() {
    static char text[32768];
    FILE *f = fopen(NAMES, "rb");
    if (!f) return;
    names_parse(g_names, text, fread(text, 1, sizeof text, f));
    fclose(f);
}

static void look_at_console_font();

static uint32_t asked_mask() {
    uint32_t m = 0;
    for (int i = 0; i < 32; i++) if (g_asked[i]) m |= 1u << i;
    return m;
}

static void write_log() {
    if (FILE *f = fopen(LOG, "w")) {
        fprintf(f, "%s\nfont given to processes:", g_console);
        for (int i = 0; i < 32; i++) if (g_asked[i]) fprintf(f, " %d(%u)", i, (unsigned)g_asked[i]);
        fputc('\n', f);
        fprintf(f, "%s%s (%u B at %p)\nnames: %d, replaced: meta %u, icons %u, other names: %d\n", g_result, !g_font ? "" : !g_give ? ", same as the console font: not replaced" : g_systemOnly ? ", with Chinese: system software only" : "",
                (unsigned)g_size, (void *)g_font,
                g_names.n, (unsigned)g_meta, (unsigned)g_cache, g_found.n);
        fclose(f);
    }
}

static void write_found() {
    if (FILE *f = fopen(FOUND, "w")) {
        for (int i = 0; i < g_found.n; i++) fprintf(f, "%016llX = %s\r\n", (unsigned long long)g_found.e[i].id, g_found.e[i].name);
        fclose(f);
    }
}

ON_APPLICATION_START() {
    OSInitMutex(&g_lock);                // (each time: an application may have been stopped inside the lock)
    static uint32_t logged, asked;
    static int found;
    const uint64_t tid = OSGetTitleID() & ~0x0000000000000F00ull;            // (region digit)
    if (!g_tried) {                      // once, before the first application asks for the font
        g_tried = true;
        g_result = load();
        load_names();
        look_at_console_font();          // (also decides g_give)
        OSReport("[kofont] %s (%u B at %p), %d names\n", g_result, (unsigned)g_size, g_font, g_names.n);
        write_log();
    } else if (g_meta + g_cache != logged || g_found.n != found || asked_mask() != asked) {  // what the previous applications have read
        logged = g_meta + g_cache;
        asked = asked_mask();
        if (g_found.n != found) { found = g_found.n; write_found(); }
        write_log();
    }
    g_icons = tid == 0x0005001010040000ull || tid == 0x000500101004C000ull;
}

// Games, demos, homebrew: anything that is not a system application (00050010) or applet (00050030).
static bool is_game() {
    const uint32_t high = (uint32_t)(OSGetTitleID() >> 32);
    return high != 0x00050010 && high != 0x00050030;
}

DECL_FUNCTION(BOOL, OSGetSharedData, OSSharedDataType type, uint32_t unk, void **outPtr, uint32_t *outSize) {
    BOOL ok = real_OSGetSharedData(type, unk, outPtr, outSize);
    if (ok && g_font && g_give && type == OS_SHAREDDATATYPE_FONT_STANDARD && outPtr && outSize && !(g_systemOnly && is_game())) {
        *outPtr = g_font; *outSize = g_size;
        const uint32_t who = OSGetUPID() & 31;
        g_asked[who] = g_asked[who] + 1;
    }
    return ok;
}
WUPS_MUST_REPLACE_FOR_PROCESS(OSGetSharedData, WUPS_LOADER_LIBRARY_COREINIT, OSGetSharedData, WUPS_FP_TARGET_PROCESS_ALL);

static void look_at_console_font() {
    void *p = nullptr;
    uint32_t n = 0;
    OSCalendarTime t;
    OSTicksToCalendarTime(OSGetTime(), &t);
    const bool ok = real_OSGetSharedData(OS_SHAREDDATATYPE_FONT_STANDARD, 0, &p, &n) && p && n;
    if (ok && g_font && n == g_size && !memcmp(p, g_font, n)) g_give = false;
    snprintf(g_console, sizeof g_console, "console font in memory: %u B at %p, %s\nstarted %02d:%02d:%02d", (unsigned)n, p,
             !ok ? "not readable" : !g_font ? "no SD font to compare" : n == g_size && !memcmp(p, g_font, n) ? "same as the SD font" : "NOT the SD font",
             t.tm_hour, t.tm_min, t.tm_sec);
}

// ---- application names
static int32_t meta_done(int32_t res, void *meta) {
    if (res == 0 && meta && g_names.n && names_meta(g_names, (uint8_t *)meta)) g_meta = g_meta + 1;
    return res;
}
DECL_FUNCTION(int32_t, ACPGetTitleMetaXml, uint64_t titleId, void *meta) { return meta_done(real_ACPGetTitleMetaXml(titleId, meta), meta); }
DECL_FUNCTION(int32_t, ACPGetTitleMetaXmlByDevice, uint64_t titleId, void *meta, uint32_t device) {
    return meta_done(real_ACPGetTitleMetaXmlByDevice(titleId, meta, device), meta);
}
DECL_FUNCTION(int32_t, ACPGetTitleSaveMetaXml, uint64_t titleId, void *meta, uint32_t device) {
    return meta_done(real_ACPGetTitleSaveMetaXml(titleId, meta, device), meta);
}
DECL_FUNCTION(int32_t, ACPGetLaunchMetaXml, void *meta) { return meta_done(real_ACPGetLaunchMetaXml(meta), meta); }
WUPS_MUST_REPLACE(ACPGetTitleMetaXml, WUPS_LOADER_LIBRARY_NN_ACP, ACPGetTitleMetaXml);
WUPS_MUST_REPLACE(ACPGetTitleMetaXmlByDevice, WUPS_LOADER_LIBRARY_NN_ACP, ACPGetTitleMetaXmlByDevice);
WUPS_MUST_REPLACE(ACPGetTitleSaveMetaXml, WUPS_LOADER_LIBRARY_NN_ACP, ACPGetTitleSaveMetaXml);
WUPS_MUST_REPLACE(ACPGetLaunchMetaXml, WUPS_LOADER_LIBRARY_NN_ACP, ACPGetLaunchMetaXml);

// The menu and the Daily Log show the names kept in BaristaIconDataBase.dat and read that file one whole record at a time.
static void icon_record(uint8_t *rec) {
    OSLockMutex(&g_lock);
    if (names_icon_record(g_names, rec)) g_cache = g_cache + 1;
    else names_found(g_found, g_names, rec);
    OSUnlockMutex(&g_lock);
}
DECL_FUNCTION(FSStatus, FSReadFile, FSClient *client, FSCmdBlock *block, uint8_t *buffer, uint32_t size, uint32_t count,
              FSFileHandle handle, uint32_t unk1, FSErrorFlag errorMask) {
    const FSStatus res = real_FSReadFile(client, block, buffer, size, count, handle, unk1, errorMask);
    if (g_icons && g_names.n && buffer && size == 1 && count == ICON_REC_SIZE && res == (FSStatus)ICON_REC_SIZE) icon_record(buffer);
    return res;
}
WUPS_MUST_REPLACE(FSReadFile, WUPS_LOADER_LIBRARY_COREINIT, FSReadFile);

// Icons that are not in the file come from Nintendo's server; the decrypted file has the same layout as a record.
DECL_FUNCTION(uint32_t, DecryptIconFile__Q2_2nn4idbeFPvPCv, uint8_t *out, const void *in) {
    const uint32_t res = real_DecryptIconFile__Q2_2nn4idbeFPvPCv(out, in);
    if (g_icons && g_names.n && out) icon_record(out);
    return res;
}
WUPS_MUST_REPLACE(DecryptIconFile__Q2_2nn4idbeFPvPCv, WUPS_LOADER_LIBRARY_NN_IDBE, DecryptIconFile__Q2_2nn4idbeFPvPCv);

// ---- options
static const WUPSConfigItemMultipleValues::ValuePair CN_MODES[] = {
    {CN_AUTO, "with the Chinese keyboard"}, {CN_OFF, "off"}, {CN_ON, "on"}};
static void chinese_changed(ConfigItemMultipleValues *, uint32_t v) {
    g_cnMode = v <= CN_ON ? (int32_t)v : CN_AUTO;
    WUPSStorageAPI::Store("chinese_mode", g_cnMode);
}
static WUPSConfigAPICallbackStatus config_opened(WUPSConfigCategoryHandle rootHandle) {
    WUPSConfigCategory root(rootHandle);
    WUPSConfigAPIStatus err;
    auto cn = WUPSConfigItemMultipleValues::CreateFromValue("chinese_mode", "Chinese characters (system only, after restart)", CN_AUTO,
                                                            g_cnMode, CN_MODES, chinese_changed, err);
    if (!cn || !root.add(std::move(*cn), err)) return WUPSCONFIG_API_CALLBACK_RESULT_ERROR;
    return WUPSCONFIG_API_CALLBACK_RESULT_SUCCESS;
}
static void config_closed() { WUPSStorageAPI::SaveStorage(); }
INITIALIZE_PLUGIN() {
    int32_t mode = CN_AUTO;
    if (WUPSStorageAPI::GetOrStoreDefault("chinese_mode", mode, (int32_t)CN_AUTO) != WUPS_STORAGE_ERROR_SUCCESS || mode < CN_AUTO || mode > CN_ON) mode = CN_AUTO;
    g_cnMode = mode;
    WUPSStorageAPI::SaveStorage();
    WUPSConfigAPIOptionsV1 cfg = {.name = "Korean Font (SD)"};
    if (WUPSConfigAPI_Init(cfg, config_opened, config_closed) != WUPSCONFIG_API_RESULT_SUCCESS) OSReport("[kofont] config menu unavailable\n");
}
