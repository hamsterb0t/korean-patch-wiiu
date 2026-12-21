// Draws the installer's screens on the PC with real console fonts (not in the repository):
//   shot <CafeKr.ttf> <CafeStd.ttf> <output folder>   -> *.ppm, 854x480 and 1280x720
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
extern "C" {
#include "fake_engine.h"
#include "ui.h"
}
#include "gfx.h"

static std::string g_out;
static uint64_t g_now = 5000;
static int g_font;
static int g_worst;
static std::vector<uint32_t> g_pic[2];
static ui_screen g_prev;
static bool g_have;

static std::vector<uint8_t> read(const char *p) {
    std::vector<uint8_t> v;
    if (FILE *f = fopen(p, "rb")) { fseek(f, 0, SEEK_END); v.resize(ftell(f)); fseek(f, 0, SEEK_SET); if (fread(v.data(), 1, v.size(), f) != v.size()) v.clear(); fclose(f); }
    return v;
}
static void save(const ui_screen &s, const std::string &name) {
    static const int W[] = {854, 1280}, H[] = {480, 720}, P[] = {896, 1280};
    for (int i = 0; i < 2; i++) {
        std::vector<uint32_t> &a = g_pic[i], b(P[i] * H[i]);
        a.resize(P[i] * H[i]);
        gfx_draw(a.data(), W[i], H[i], P[i], &s, g_have ? &g_prev : nullptr, g_now);  // only what changed ...
        gfx_draw(b.data(), W[i], H[i], P[i], &s, nullptr, g_now);                      // ... must look like everything
        for (int y = 0; y < H[i]; y++) for (int x = 0; x < W[i]; x++) if (a[y * P[i] + x] != b[y * P[i] + x]) g_worst++;
        if (FILE *f = fopen((g_out + "/" + name + (i ? "-tv" : "") + ".ppm").c_str(), "wb")) {
            fprintf(f, "P6 %d %d 255\n", W[i], H[i]);
            for (int y = 0; y < H[i]; y++) for (int x = 0; x < W[i]; x++) { uint32_t c = b[y * P[i] + x]; uint8_t t[3] = {(uint8_t)(c >> 24), (uint8_t)(c >> 16), (uint8_t)(c >> 8)}; fwrite(t, 1, 3, f); }
            fclose(f);
        }
    }
    g_prev = s; g_have = true;
}
static std::string g_name;
static int g_n;
static void present(void *, const ui_screen *s) { ++g_n; if (g_n == 1 || g_n == 12 || g_n == 25 || g_n == 30) { g_now += 8200; ui_screen t = *s; scr_tick(&t, g_now); save(t, g_name + std::to_string(g_n)); } }
static void busy(void *, int) {}
static int space(void *, uint64_t *o) { *o = 12345678901ull; return 0; }
static uint64_t now(void *) { return g_now; }
static int font(void *, uint8_t h[20]) { for (int i = 0; i < 20; i++) h[i] = g_font; return 0; }

int main(int argc, char **argv) {
    if (argc < 4) return 2;
    auto kr = read(argv[1]), st = read(argv[2]);
    g_out = argv[3];
    if (!gfx_fonts(kr.data(), kr.size(), st.data(), st.size())) { puts("fonts unusable"); return 1; }
    static const char *P[] = {"sys/title/0005001b/10042400/content/CafeStd.ttf", "sys/title/00050030/1001000a/content/Common/Package/Hbm.pack", "sys/title/00050030/1001000a/meta/meta.xml",
        "sys/title/00050030/1001200a/content/initial.oma", "sys/title/00050030/1001500a/content/Common/Message/AllMessage.szs", "sys/title/00050030/1001800a/meta/meta.xml",
        "sys/title/00050010/1004e000/content/Common/Message/AllMessage.szs", "sys/title/00050010/10062000/content/message/JP_Japanese/migrator.msbt.zlb", "sys/title/00050030/1001400a/meta/meta.xml",
        "sys/title/0005001b/10050000/content/a.bin", "sys/title/00050010/10047000/content/Common/Message/AllMessage.szs"};
    static const ui_platform pf = {nullptr, present, busy, space, now, space, nullptr, font, nullptr, nullptr, nullptr, nullptr};
    for (int l = 0; l < 2; l++) {
        fake_reset();
        g_fake.file_count = 11;
        for (int i = 0; i < 11; i++) { g_fake.paths[i] = P[i]; g_fake.state[i] = i == 5 ? KP_ST_PATCHED : i == 4 ? KP_ST_OLD_PATCH : KP_ST_ORIGINAL; g_fake.orig_size[i] = 3000000; }
        ui_config c = {};
        c.mlc_root = "a"; c.pkg_dir = "b"; c.backup_root = "c"; c.log_display = "SD:/wiiu/kopatch/log.txt"; c.region = "JPN"; c.sysver = "5.5.6J"; c.lang = (ui_lang)l; c.gamepad = 1;
        static ui_app app;
        const std::string pre = l ? "en-" : "ko-";
        auto shot = [&](const char *n) { ui_screen s; ui_render(&app, &s); save(s, pre + n); };
        auto hold = [&] { ui_input(&app, 0, 0); for (int i = 0; i < 400 && app.state == UI_ST_CONFIRM; i++) { if (i == 120) shot("hold"); g_now += 16; ui_input(&app, i ? 0 : UI_BTN_A, UI_BTN_A); } };
        g_font = 9; g_n = 0; g_name = pre + "status";
        ui_init(&app, &pf, &c); ui_start(&app);
        shot("main");
        g_n = 0; g_name = pre + "install";
        ui_input(&app, UI_BTN_A, UI_BTN_A); hold();
        shot("report");
        ui_input(&app, UI_BTN_A, 0); shot("restart");
        ui_input(&app, UI_BTN_X, 0); hold();
        g_fake.fail_index = 3; g_fake.fail_msg = "cannot write temp file (file unchanged)";
        ui_input(&app, UI_BTN_B, 0); ui_input(&app, UI_BTN_A, 0); hold();
        for (int i = 0; i < 3; i++) ui_input(&app, UI_BTN_DOWN, 0);
        shot("failed");
        ui_free(&app);
        g_fake.file_count = 0; ui_init(&app, &pf, &c); ui_start(&app); shot("nopackage"); ui_free(&app);
        c.init_error = "Mocha_InitLibrary failed: MOCHA_RESULT_UNSUPPORTED_COMMAND";
        ui_init(&app, &pf, &c); shot("fatal"); ui_free(&app);
    }
    printf("characters without a glyph: %d, pixels that differ after a partial redraw: %d\n", gfx_missing(), g_worst);
    return gfx_missing() || g_worst ? 1 : 0;
}
