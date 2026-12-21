/* The console calls of the GamePad language writer, one function per step. What may be called when is decided by core/langcore.c. */
#ifndef PAD_H
#define PAD_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int lang, version;     /* what the GamePad reports: 12, 0x1702 */
    int mark;              /* the last byte of the number: 0 from the factory. nn_ccr never looks at it, but the system sends nothing when all four are equal */
    int bank;              /* EEPROM: the half of the language data in use, 0 or 1 */
    uint32_t firmware;
} pad_info;

void pad_open(void);
void pad_close(void);

/* 0 = read, every check sum right; else a negative number (the step that failed) and the system's code in *rc */
int pad_read(pad_info *out, int32_t *rc);
/* raw battery value 0..7, -1 = no fresh input from the GamePad */
int pad_battery(void);
#define PAD_CHARGING 0             /* what it says with the charger in; 5 and 6 were seen without it */

/* Puts the GamePad into `state` (2 = update, 0 = normal) the way nn_ccr does: detach, set, wait until it is back, read again. 0 = it is in that state. */
int32_t pad_state(int state);
/* Forget an unfinished transfer, again and again until the GamePad agrees or the time is over. 0 = agreed. */
int32_t pad_abort(uint32_t limit_ms);
/* Throw the stored quick start data away, as nn_ccr does before a language update. */
int32_t pad_drop_quick_start(void);

/* path: /vol/storage_mlc01/..., opened by the system itself. 0 = running. */
int32_t pad_begin(const char *path);
/* 1 = finished, *code = the system's answer; 0 = running, *percent = how far (-1 = unknown) */
int pad_poll(int32_t *code, int *percent);
/* Use what was transferred. Only after pad_poll said 1 with code 0. 0 = done; *result: 0 ok, 2 = EEPROM not written */
uint32_t pad_version(void);     /* the version the transfer gave; pad_activate passes it on */
int32_t pad_activate(uint32_t *result);
/* A transfer whose answer has not come yet writes into this program's memory: the program must not end before it. */
int pad_busy(void);

/* GamePad screen off (the TV stays): the TV check. */
void pad_screen(int on);
#endif
