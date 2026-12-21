/* Just enough of the console's declarations to build source/ on a PC; the functions are in tests/sim.c. */
#ifndef FAKE_H
#define FAKE_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <malloc.h>
#include <sys/stat.h>
#include <unistd.h>
typedef int BOOL;
#define FALSE 0
#define TRUE 1
typedef int64_t OSTime;
typedef int32_t IOSError;
typedef void (*IOSAsyncCallbackFn)(IOSError, void *);
#define OSMillisecondsToTicks(ms) ((OSTime)(ms) * 62156)
#define OSTicksToMilliseconds(t) ((t) / 62156)
OSTime OSGetSystemTime(void);
void OSSleepTicks(OSTime t);
enum { CCR_CDC_DESTINATION_DRC0 = 2 };
enum { CCR_CDC_EXT_LANGUAGE = 0 };
enum { CCR_CDC_DRC_STATE_ACTIVE = 0, CCR_CDC_DRC_STATE_STANDALONE = 3 };
typedef struct { uint32_t runningVersion, activeVersion; } CCRCDCSoftwareVersion;
typedef struct { uint8_t state; } CCRCDCDrcState;
typedef struct { uint32_t imageSize, blockSize, imageVersion, sequencePerSession, updateProgress; } CCRCDCFWInfo;
typedef struct { uint32_t version; uint8_t data[0x300]; } CCRCDCEepromData;
int32_t CCRCDCSoftwareGetExtId(int d, int e, uint32_t *id);
int32_t CCRCDCSoftwareGetVersion(int d, CCRCDCSoftwareVersion *v);
int32_t CCRCDCPerGetUicEeprom(int d, CCRCDCEepromData *e);
int32_t CCRCDCSysGetDrcState(int d, CCRCDCDrcState *s);
int32_t CCRCDCSysSetDrcState(int d, CCRCDCDrcState *s);
int32_t CCRCDCSoftwareAbort(int d);
int32_t CCRCDCGetFWInfo(int d, CCRCDCFWInfo *i);
int32_t CCRCDCSoftwareLangUpdate(int d, const char *path, uint32_t *version, IOSAsyncCallbackFn cb, void *ctx);
int32_t CCRCDCSoftwareLangActivate(int d, uint32_t version, uint32_t *result);
int32_t CCRCFGInit(void);
int32_t CCRCFGGetCachedEeprom(uint32_t slot, uint32_t offset, void *buf, uint32_t size);
void CCRSysInit(void);
void CCRSysExit(void);
int32_t CCRSysCaffeineSetCaffeineSlot(uint32_t slot);
void __CCRSysInitReattach(uint32_t slot);
int32_t __CCRSysWaitReattach(uint32_t slot, BOOL unknown);
typedef struct { uint8_t battery; } VPADStatus;
typedef int VPADReadError;
typedef int VPADLcdMode;
enum { VPAD_CHAN_0, VPAD_READ_SUCCESS = 0, VPAD_READ_NO_SAMPLES = -1, VPAD_LCD_OFF = 1, VPAD_LCD_ON = 0xFF };
int32_t VPADRead(int chan, VPADStatus *st, uint32_t n, VPADReadError *err);
int32_t VPADSetLcdMode(int chan, VPADLcdMode m);
/* files of the two storages are under the folder SIM_DIR */
FILE *sim_fopen(const char *path, const char *mode);
int sim_unlink(const char *path);
int sim_mkdir(const char *path, int mode);
int sim_usleep(unsigned us);
#ifdef SIM_APP   /* the files of source/, not the simulator */
#define fopen sim_fopen
#define unlink sim_unlink
#define mkdir sim_mkdir
#define usleep sim_usleep
#define main app_main
#define memalign(align, n) malloc(n)
#endif
#endif
