/* See pad.h. The order inside pad_state and the arguments follow nn_ccr.rpl (__CCRSysLanguageUpdate and the function it changes the state with). */
#include "pad.h"

#include <coreinit/ios.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <malloc.h>
#include <nn/ccr/sys.h>
#include <nsysccr/cdc.h>
#include <nsysccr/cfg.h>
#include <stdio.h>
#include <string.h>
#include <vpad/input.h>

#define DRC CCR_CDC_DESTINATION_DRC0
#define SLOT 0

static void sleep_ms(uint32_t ms) { OSSleepTicks(OSMillisecondsToTicks(ms)); }
static uint32_t since_ms(OSTime t) { return (uint32_t)OSTicksToMilliseconds(OSGetSystemTime() - t); }

static uint16_t crc16(const uint8_t *p, size_t n)   /* the EEPROM fields end in this, low byte first */
{
    uint16_t c = 0xFFFF;
    while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = c & 1 ? (c >> 1) ^ 0x8408 : c >> 1; }
    return c;
}
static int field_ok(const uint8_t *f, size_t size) { return crc16(f, size - 2) == (f[size - 2] | f[size - 1] << 8); }

int pad_read(pad_info *out, int32_t *rc)
{
    static uint8_t s_version[64] __attribute__((aligned(64)));
    uint32_t id = 0;
    memset(out, 0xFF, sizeof *out);
    if ((*rc = CCRCDCSoftwareGetExtId(DRC, CCR_CDC_EXT_LANGUAGE, &id)) != 0) return -1;
    memset(s_version, 0, sizeof s_version);
    if ((*rc = CCRCDCSoftwareGetVersion(DRC, (CCRCDCSoftwareVersion *)s_version)) != 0) return -2;
    CCRCDCEepromData *ee = memalign(64, 0x340);
    if (!ee) return -3;
    memset(ee, 0, 0x340);
    int r = 0;
    if ((*rc = CCRCDCPerGetUicEeprom(DRC, ee)) != 0) r = -4;
    const uint8_t *e = (const uint8_t *)ee->data;
    if (!r && (!field_ok(e + 0x200, 3) || !field_ok(e + 0x256, 6))) r = -5;
    if (!r && e[0x200] != id >> 24) r = -6;               /* two places that must name the same language */
    if (!r && e[0x256] > 1) r = -7;
    if (!r) {
        out->lang = (int)(id >> 24);
        out->version = (int)(id >> 8 & 0xFFFF);
        out->mark = (int)(id & 0xFF);
        out->bank = e[0x256];
        out->firmware = ((CCRCDCSoftwareVersion *)s_version)->runningVersion;
    }
    free(ee);
    return r;
}

int pad_battery(void)
{
    VPADStatus st;
    VPADReadError err = VPAD_READ_NO_SAMPLES;
    return VPADRead(VPAD_CHAN_0, &st, 1, &err) > 0 && err == VPAD_READ_SUCCESS ? st.battery : -1;
}

static int32_t get_state(int *state)
{
    static CCRCDCDrcState s __attribute__((aligned(64)));
    const int32_t rc = CCRCDCSysGetDrcState(DRC, &s);
    *state = s.state == CCR_CDC_DRC_STATE_STANDALONE ? CCR_CDC_DRC_STATE_ACTIVE : s.state;
    return rc;
}

int32_t pad_state(int state)
{
    static CCRCDCDrcState s __attribute__((aligned(64)));
    int now = -1;
    int32_t rc = get_state(&now);
    if (rc) return rc;
    if (now == state) return 0;
    __CCRSysInitReattach(SLOT);
    s.state = (uint8_t)state;
    if ((rc = CCRCDCSysSetDrcState(DRC, &s)) != 0) return rc;
    if ((rc = __CCRSysWaitReattach(SLOT, FALSE)) != 0) return rc;
    uint8_t byte;
    const OSTime from = OSGetSystemTime();
    while (CCRCFGGetCachedEeprom(SLOT, 0, &byte, 1) != 0) {   /* the console has read the GamePad's settings again */
        if (since_ms(from) > 2000) return -1;
        sleep_ms(200);
    }
    if ((rc = get_state(&now)) != 0) return rc;
    return now == state ? 0 : -1;
}

int32_t pad_abort(uint32_t limit_ms)
{
    const OSTime from = OSGetSystemTime();
    int32_t rc;
    while ((rc = CCRCDCSoftwareAbort(DRC)) != 0 && since_ms(from) < limit_ms) sleep_ms(200);
    return rc;
}

int32_t pad_drop_quick_start(void)
{
    static CCRCDCSoftwareVersion v __attribute__((aligned(64)));
    const int32_t rc = CCRCDCSoftwareGetVersion(DRC, &v);
    if (rc) return rc;
    return v.runningVersion > 0x180A0000u ? CCRSysCaffeineSetCaffeineSlot(0xFF) : 0;
}

/* ---------------------------------------------------------------- transfer */

static struct { volatile int running, done; volatile int32_t code; uint32_t version; int usable; char path[256]; } s_up __attribute__((aligned(64)));

void pad_open(void) { memset(&s_up, 0, sizeof s_up); CCRSysInit(); }   /* not CCRCFGInit: nsysccr keeps the copy of the GamePad's settings by itself, and that one may reset them */
void pad_close(void) { CCRSysExit(); }

static void finished(IOSError err, void *ctx)
{
    (void)ctx;
    s_up.code = (int32_t)err;
    s_up.done = 1;
    s_up.running = 0;
}

int32_t pad_begin(const char *path)
{
    if (s_up.running || strlen(path) >= sizeof s_up.path) return -1;
    strcpy(s_up.path, path);
    s_up.done = 0; s_up.code = -1; s_up.version = 0; s_up.usable = 0;
    s_up.running = 1;
    const int32_t rc = CCRCDCSoftwareLangUpdate(DRC, s_up.path, &s_up.version, finished, &s_up);
    if (rc) s_up.running = 0;
    return rc;
}

int pad_poll(int32_t *code, int *percent)
{
    static CCRCDCFWInfo info __attribute__((aligned(64)));
    *percent = -1;
    if (s_up.done) {
        *code = s_up.code;
        s_up.usable = s_up.code == 0;
        return 1;
    }
    if (CCRCDCGetFWInfo(DRC, &info) == 0 && info.updateProgress <= 100) *percent = (int)info.updateProgress;
    return 0;
}

uint32_t pad_version(void) { return s_up.version; }

int32_t pad_activate(uint32_t *result)
{
    *result = 0xFFFFFFFFu;
    if (!s_up.usable) return -1;
    s_up.usable = 0;                                       /* once per transfer */
    uint32_t r = 0xFFFFFFFFu;
    const int32_t rc = CCRCDCSoftwareLangActivate(DRC, s_up.version, &r);
    *result = r;
    return rc;
}

int pad_busy(void) { return s_up.running; }

void pad_screen(int on) { VPADSetLcdMode(VPAD_CHAN_0, on ? VPAD_LCD_ON : VPAD_LCD_OFF); }
