// What the GamePad holds, saved to the SD card before anybody changes its language pictures. Read only: no update call, no EEPROM
// write, nothing on the console is opened for writing. Each run makes a new folder sd:/wiiu/kopatch/gamepad-backup-N with
//   report.txt     language number and data version the GamePad reports, the EEPROM fields about the language bank, firmware versions
//   eeprom.bin     the GamePad's UIC EEPROM (0x300 bytes: calibration and pairing of this one GamePad. Keep it private)
//   sys/title/...  the console's own copies of the GamePad firmware and language data (what an official update would write)
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <cstdlib>
#include <dirent.h>
#include <malloc.h>
#include <nn/ccr/sys.h>
#include <nsysccr/cdc.h>
#include <string>
#include <whb/proc.h>
#ifndef KB_TEST
#include <mocha/mocha.h>
#endif
#include "copy.h"

static uint16_t crc16(const uint8_t *p, size_t n) {                          // the EEPROM fields end in this, low byte first
    uint16_t c = 0xFFFF;
    while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = c & 1 ? (c >> 1) ^ 0x8408 : c >> 1; }
    return c;
}

static int g_bad;
static void field(const uint8_t *e, const char *name, int at, int size) {
    char hex[3 * 16 + 1] = "";
    for (int i = 0; i < size && i < 16; i++) snprintf(hex + 3 * i, 4, "%02x ", e[at + i]);
    const uint16_t want = crc16(e + at, size - 2), got = e[at + size - 2] | e[at + size - 1] << 8;
    say("  %-14s @%03x: %s%s", name, at, hex, want == got ? "crc ok" : "crc ?");
}

static void read_pad(const std::string &dir) {
#ifndef KB_TEST
    static const struct { CCRCDCExt id; const char *name; } EXT[] = {{CCR_CDC_EXT_LANGUAGE, "language"}, {CCR_CDC_EXT_RC_DATABASE, "tv remote db"}};
    for (const auto &x : EXT) {
        uint32_t v = 0;
        const int32_t rc = CCRCDCSoftwareGetExtId(CCR_CDC_DESTINATION_DRC0, x.id, &v);
        say("%-12s: %08x rc %d (number %u, version 0x%04x)", x.name, (unsigned)v, (int)rc, (unsigned)(v >> 24), (unsigned)(v >> 8 & 0xFFFF));
        if (rc) g_bad++;
    }
    auto *info = (CCRCDCSysInfo *)memalign(64, 64);
    auto *ee = (CCRCDCEepromData *)memalign(64, 0x340);
    if (!info || !ee) { say("no memory"); g_bad++; return; }
    memset(info, 0, 64);
    int32_t rc = CCRCDCSysGetInfo(CCR_CDC_DESTINATION_DRC0, info);
    char hex[2 * sizeof(CCRCDCSysInfo) + 1];
    for (size_t i = 0; i < sizeof(CCRCDCSysInfo); i++) snprintf(hex + 2 * i, 3, "%02x", ((uint8_t *)info)[i]);
    say("system info : rc %d %s", (int)rc, hex);
    if (rc) g_bad++;
    memset(ee, 0, 0x340);
    rc = CCRCDCPerGetUicEeprom(CCR_CDC_DESTINATION_DRC0, ee);
    say("eeprom      : rc %d version %08x", (int)rc, (unsigned)ee->version);
    if (rc) { g_bad++; return; }
    const uint8_t *e = (const uint8_t *)ee->data;
    field(e, "language bank", 0x200, 3);
    field(e, "language id", 0x256, 6);
    field(e, "boot flag", 0x274, 3);
    FILE *f = fopen((dir + "eeprom.bin").c_str(), "wb");
    bool ok = f && fwrite(e, 1, 0x300, f) == 0x300;
    if (f && fclose(f)) ok = false;
    say("eeprom.bin  : %s", ok ? "saved" : "NOT SAVED");
    if (!ok) g_bad++;
    free(info); free(ee);
#endif
}

static void save(const std::string &dir, const std::string &path) {
    std::string why;
    uint64_t size = 0;
    switch (copy(MLC + path, dir + path, size, why)) {
        case COPIED: say("ok %s (%llu)", path.c_str() + 10, (unsigned long long)size); break;
        case ABSENT: say("absent %s", path.c_str() + 10); break;
        default: say("FAILED %s: %s", path.c_str() + 10, why.c_str()); g_bad++;
    }
}

static void run() {
    std::string dir;
    struct stat st;
    int n = 1;
    mkdir(SD.substr(0, SD.size() - 1).c_str(), 0777);
    for (; n < 100; n++) {
        dir = SD + "gamepad-backup-" + std::to_string(n) + "/";
        if (stat(dir.substr(0, dir.size() - 1).c_str(), &st) && !mkdir(dir.substr(0, dir.size() - 1).c_str(), 0777)) break;
    }
    if (n == 100) { say("Cannot create a folder on the SD card"); return; }
    g_log = fopen((dir + "report.txt").c_str(), "w");
    if (!g_log) { say("Cannot write to the SD card"); return; }
    g_bad = 0;
    read_pad(dir);
    int files = 0;
    for (const char *title : {"00050010/10043000", "00050010/10044000", "00050010/10043100", "00050010/10044100", "00050010/10043200", "00050010/10044200"}) {
        const std::string t = std::string("sys/title/") + title + "/";
        DIR *d = opendir((MLC + t + "content").c_str());                     // firmware, language data; only this region's exist
        if (!d) continue;
        std::string names;
        while (dirent *x = readdir(d)) if (x->d_name[0] != '.') { names += x->d_name; names += '\n'; }
        closedir(d);
        for (size_t a = 0, b; (b = names.find('\n', a)) != std::string::npos; a = b + 1) { save(dir, t + "content/" + names.substr(a, b - a)); files++; }
        save(dir, t + "code/app.xml");
    }
    if (files < 2) { say("GamePad titles not found (%d files)", files); g_bad++; }
    say("%s: wiiu/kopatch/gamepad-backup-%d", g_bad ? "FINISHED WITH ERRORS" : "DONE", n);
    fclose(g_log);
    g_log = nullptr;
}

int main() {
    WHBProcInit();
    WHBLogConsoleInit();
    WHBLogConsoleSetColor(0x0F4A44FF);
    g_a = (uint8_t *)memalign(64, CHUNK);
    g_b = (uint8_t *)memalign(64, CHUNK);
    say("GamePad check v0.1 (read only: writes only to the SD card)");
    bool ready = g_a && g_b;
#ifndef KB_TEST
    CCRSysInit();
    MochaUtilsStatus m = Mocha_InitLibrary();
    const bool mocha = m == MOCHA_RESULT_SUCCESS;
    if (mocha) m = Mocha_MountFS("storage_mlc", nullptr, "/vol/storage_mlc01");
    if (m != MOCHA_RESULT_SUCCESS) { say("Mocha: %s", Mocha_GetStatusStr(m)); ready = false; }
#endif
    say(ready ? "Press A to start, HOME to leave." : "Cannot start. Press HOME to leave.");
    bool done = false;
    while (WHBProcIsRunning()) {
#ifdef KB_TEST
        const bool go = true;
#else
        const bool go = held(VPAD_BUTTON_A);
#endif
        if (ready && !done && go) { done = true; run(); say("Press HOME to leave."); }
        WHBLogConsoleDraw();
        OSSleepTicks(OSMillisecondsToTicks(30));
    }
#ifndef KB_TEST
    if (m == MOCHA_RESULT_SUCCESS) Mocha_UnmountFS("storage_mlc");
    if (mocha) Mocha_DeInitLibrary();
    CCRSysExit();
#endif
    WHBLogConsoleFree();
    WHBProcShutdown();
    return 0;
}
