/* Wii U Korean system patch installer (Aroma .wuhb). Console calls are in platform_wiiu.c,
 * the menu logic in ui.c, the patching in engine/ (kopatch.h). */
#include <stdio.h>

#include "platform_wiiu.h"
#include "ui.h"

#ifdef KOPATCH_GAMEPAD
int gamepad_screen(void); /* gamepad-write/source/main.c built with KOPATCH_COMBINED */
#endif

int main(int argc, char **argv)
{
    static ui_app app; /* large-ish: keep it off the main thread stack */
    ui_config cfg;
    static ui_screen screen;
    char err[160];
    char region[16], sysver[24];
    int mocha_ok, started = 0, exiting = 0;

    (void)argc;
    (void)argv;

    wiiu_core_init();
    err[0] = '\0';
    mocha_ok = wiiu_mocha_init(err, sizeof(err)) == 0;
    wiiu_sysinfo(region, sizeof(region), sysver, sizeof(sysver));

    cfg.mlc_root = WIIU_MLC_ROOT;
    cfg.pkg_dir = WIIU_SD_BASE;
    cfg.backup_root = WIIU_SD_BASE "/backup";
    cfg.foreign_root = WIIU_SD_BASE "/backup-other";
    cfg.log_file = WIIU_SD_BASE "/log.txt";
    cfg.log_display = "SD:/wiiu/kopatch/log.txt";
    cfg.region = region;
    cfg.sysver = sysver;
    cfg.init_error = mocha_ok ? NULL : err;
    cfg.font_plugin = WIIU_FONT_PLUGIN;
    cfg.lang = wiiu_language();
    cfg.lang_fixed = !wiiu_korean();
#ifdef KOPATCH_GAMEPAD
    cfg.gamepad = wiiu_korean(); /* its screen is Korean only */
#else
    cfg.gamepad = 0;
#endif
    ui_init(&app, wiiu_ui_platform(), &cfg);

    while (wiiu_running()) {
        uint32_t held = 0, pressed;
        if (!started) {
            started = 1;
            ui_start(&app); /* loads the manifest and checks every file (read only) */
        }
#ifdef KOPATCH_GAMEPAD
        if (ui_wants_gamepad(&app)) {
            gamepad_screen(); /* returns on B, or when the console asks the app to end */
            ui_gamepad_done(&app);
            continue;
        }
#endif
        pressed = wiiu_poll(&held);
        if (!exiting) {
            ui_input(&app, pressed, held);
            if (ui_wants_exit(&app)) {
                exiting = 1;
                wiiu_request_exit(); /* back to the Wii U Menu; ProcUI then reports EXITING */
            }
        }
        ui_render(&app, &screen);
        wiiu_present(&screen);
    }

    ui_free(&app);
    wiiu_shutdown();
    return 0;
}
