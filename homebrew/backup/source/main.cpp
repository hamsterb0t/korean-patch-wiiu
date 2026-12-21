// Copies the console files that the Korean patch will replace to the SD card. Read only: nothing on the console is opened for
// writing. The list is sd:/wiiu/kopatch/backup-list.txt (paths below storage_mlc); every run uses a new folder
// sd:/wiiu/kopatch/console-backup-N, so an earlier backup is never overwritten.
#include <coreinit/screen.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <string>
#include <sys/stat.h>
#include <vector>
#include <vpad/input.h>
#include <whb/log.h>
#include <whb/log_console.h>
#include <whb/proc.h>
#ifndef KB_TEST
#include <mocha/mocha.h>
#endif
#include "copy.h"
static void run() {
    FILE *f = fopen((SD + "backup-list.txt").c_str(), "r");
    if (!f) { say("No list: sd:/wiiu/kopatch/backup-list.txt"); return; }
    std::vector<std::string> list;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        std::string s = line;
        while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back();
        if (s.compare(0, 10, "sys/title/") == 0 && s.find("..") == std::string::npos) list.push_back(s);
    }
    fclose(f);
    std::string dir;
    struct stat st;
    int n = 1;
    for (; n < 100; n++) {
        dir = SD + "console-backup-" + std::to_string(n) + "/";
        if (stat(dir.substr(0, dir.size() - 1).c_str(), &st) && !mkdir(dir.substr(0, dir.size() - 1).c_str(), 0777)) break;
    }
    if (n == 100) { say("Cannot create a folder on the SD card"); return; }
    g_log = fopen((dir + "log.txt").c_str(), "w");
    if (!g_log) { say("Cannot write to the SD card"); return; }
    say("Copying %d files to wiiu/kopatch/console-backup-%d", (int)list.size(), n);
    int copied = 0, absent = 0, failed = 0, i = 0;
    uint64_t total = 0;
    bool stopped = false;
    for (const std::string &p : list) {
        if (!WHBProcIsRunning()) { stopped = true; break; }
        std::string why;
        uint64_t size = 0;
        i++;
        switch (copy(MLC + p, dir + p, size, why)) {
            case COPIED: copied++; total += size; fprintf(g_log, "ok %llu %s\n", (unsigned long long)size, p.c_str()); break;
            case ABSENT: absent++; fprintf(g_log, "absent %s\n", p.c_str()); break;
            default: failed++; say("FAILED %s: %s", p.c_str(), why.c_str());
        }
        if (i % 25 == 0) say("%d / %d", i, (int)list.size());
    }
    say("%s: %d copied (%u KB), %d absent, %d failed", stopped ? "STOPPED" : failed ? "FINISHED WITH ERRORS" : "DONE",
        copied, (unsigned)(total >> 10), absent, failed);
    fclose(g_log);
    g_log = nullptr;
}

int main() {
    WHBProcInit();
    WHBLogConsoleInit();
    WHBLogConsoleSetColor(0x1A2A4AFF);
    g_a = (uint8_t *)memalign(64, CHUNK);
    g_b = (uint8_t *)memalign(64, CHUNK);
    say("KOPATCH backup v0.1 (reads the console, writes only to the SD card)");
    bool ready = g_a && g_b;
#ifndef KB_TEST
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
        if (ready && !done && go) { done = true; run(); if (WHBProcIsRunning()) say("Press HOME to leave."); }
        WHBLogConsoleDraw();
        OSSleepTicks(OSMillisecondsToTicks(30));
    }
#ifndef KB_TEST
    if (m == MOCHA_RESULT_SUCCESS) Mocha_UnmountFS("storage_mlc");
    if (mocha) Mocha_DeInitLibrary();
#endif
    WHBLogConsoleFree();
    WHBProcShutdown();
    return 0;
}
