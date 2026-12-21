#pragma once
// Shared by the backup app and the GamePad check: console lines that also go to the log, and a file copy that reads both sides again.
#include <cerrno>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <vpad/input.h>
#include <whb/log.h>
#include <whb/log_console.h>
#ifndef KB_TEST
static const char MLC[] = "storage_mlc:/";
#else
static const char MLC[] = "fs:/vol/storage_mlc01/";      // emulator build: no Mocha there
#endif
static const std::string SD = "fs:/vol/external01/wiiu/kopatch/";

static FILE *g_log;
static void say(const char *fmt, ...) {
    char b[256];
    va_list a;
    va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    WHBLogPrint(b);
    WHBLogConsoleDraw();
    if (g_log) { fprintf(g_log, "%s\n", b); fflush(g_log); }
}

static bool held(uint32_t button) {
    VPADStatus st;
    VPADReadError err;
    return VPADRead(VPAD_CHAN_0, &st, 1, &err) > 0 && err == VPAD_READ_SUCCESS && (st.hold & button);
}

static void make_dirs(const std::string &path) {                             // every folder above the file
    for (size_t i = SD.size(); (i = path.find('/', i)) != std::string::npos; i++) mkdir(path.substr(0, i).c_str(), 0777);
}

static constexpr size_t CHUNK = 1 << 20;
static uint8_t *g_a, *g_b;

enum Result { COPIED, ABSENT, FAILED };
static Result copy(const std::string &from, const std::string &to, uint64_t &size, std::string &why) {
    FILE *in = fopen(from.c_str(), "rb");
    if (!in) {
        if (errno == ENOENT) return ABSENT;
        why = std::string("open: ") + strerror(errno);
        return FAILED;
    }
    setvbuf(in, nullptr, _IONBF, 0);
    make_dirs(to);
    FILE *out = fopen(to.c_str(), "wb");
    if (!out) { why = std::string("create on SD: ") + strerror(errno); fclose(in); return FAILED; }
    setvbuf(out, nullptr, _IONBF, 0);
    size = 0;
    bool ok = true;
    for (size_t n; ok && (n = fread(g_a, 1, CHUNK, in)) > 0; size += n)
        if (fwrite(g_a, 1, n, out) != n) { why = std::string("write to SD: ") + strerror(errno); ok = false; }
    if (ok && ferror(in)) { why = std::string("read: ") + strerror(errno); ok = false; }
    if (fclose(out) && ok) { why = std::string("close on SD: ") + strerror(errno); ok = false; }
    if (ok) {                                                                // read both again and compare
        rewind(in);
        FILE *chk = fopen(to.c_str(), "rb");
        if (!chk) { why = "reopen on SD"; ok = false; }
        else {
            setvbuf(chk, nullptr, _IONBF, 0);
            uint64_t seen = 0;
            for (;;) {
                const size_t n = fread(g_a, 1, CHUNK, in), m = fread(g_b, 1, CHUNK, chk);
                if (n != m || memcmp(g_a, g_b, n)) { why = "the copy differs"; ok = false; break; }
                if (!n) break;
                seen += n;
            }
            if (ok && seen != size) { why = "size changed"; ok = false; }
            fclose(chk);
        }
    }
    fclose(in);
    return ok ? COPIED : FAILED;
}
