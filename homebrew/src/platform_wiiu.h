/* Console side of the installer. Every wut/libmocha call lives in platform_wiiu.c;
 * this header uses no console types so main.c stays free of console APIs too.
 */
#ifndef KOPATCH_PLATFORM_WIIU_H
#define KOPATCH_PLATFORM_WIIU_H

#include <stddef.h>
#include <stdint.h>

#include "ui.h"

/* Mount name of the system storage and the SD folder of the package. */
#define WIIU_MLC_ROOT "storage_mlc:"
#define WIIU_SD_BASE "fs:/vol/external01/wiiu/kopatch"
/* The SD font plugin (sdfont/); restore can rename it to .wps.off, install back. Nothing else is renamed. */
#define WIIU_PLUGIN_DIR "fs:/vol/external01/wiiu/environments/aroma/plugins/"
#define WIIU_FONT_PLUGIN WIIU_PLUGIN_DIR "kopatch-font.wps"

/* ProcUI (WHBProcInit), OSScreen buffers on TV + GamePad, foreground callbacks. */
void wiiu_core_init(void);

/* Mocha_InitLibrary + mount of /vol/storage_mlc01 as "storage_mlc:".
 * Returns 0 on success; on failure writes an English message to err. */
int wiiu_mocha_init(char *err, size_t errlen);

/* Region ("JPN", "USA", ...) and system version ("5.5.6U"); "?" when unknown. */
void wiiu_sysinfo(char *region, size_t region_len, char *sysver, size_t sysver_len);

/* ProcUI message loop step (WHBProcIsRunning). 0 once the app must quit. */
int wiiu_running(void);

/* Read the GamePad once (sleeps ~one frame). Returns newly pressed UI_BTN_* bits,
 * writes the currently held bits to *held. */
uint32_t wiiu_poll(uint32_t *held);
/* battery value of the input wiiu_poll just read, -1 = there was none. A VPADRead right after wiiu_poll finds nothing new. */
int wiiu_battery(void);

/* Hand a screen to the drawing thread (TV and GamePad; nothing happens while in background). */
void wiiu_present(const ui_screen *s);

/* 1 if Korean can be drawn. The language of the last time (SD:/wiiu/kopatch/language.txt; default Korean). */
int wiiu_korean(void);
ui_lang wiiu_language(void);

/* Ask the system to go back to the Wii U Menu (SYSLaunchMenu); keep calling
 * wiiu_running() until it returns 0. Safe to call more than once. */
void wiiu_request_exit(void);

/* Unmount, Mocha_DeInitLibrary, OSScreenShutdown, WHBProcShutdown. Safe after partial init. */
void wiiu_shutdown(void);

/* ui_platform backed by the functions above. */
const ui_platform *wiiu_ui_platform(void);

#endif
