/* Between the screens (main.c) and core/langcore.c: which files may be written, and the core's steps done with pad.c. */
#ifndef GLUE_H
#define GLUE_H
#include <stddef.h>
#include <stdint.h>

enum { JOB_ORIGINAL, JOB_ONE, JOB_ALL, JOBS };   /* JOB_ONE was step 2 of the trial; its number (byte 3 & 3 == 2) may still be on a GamePad */
enum { LANGUAGES = 13, MAX_SIZE = 7185972 };
enum { STEP_CHECK, STEP_PREPARE, STEP_SEND, STEP_ACTIVATE, STEP_FINISH };

typedef struct {
    int job, dry_run;
    const char *system_path;      /* what the system opens: /vol/storage_mlc01/... */
    const char *file_path;        /* the same file for fopen: storage_mlc:/... */
    const uint8_t *original;      /* the console's own lang_NN.bin, already checked */
    size_t size;
    int lang;                     /* the GamePad's language: the file's byte 0 has to be this */
    int mark_byte;                /* the last byte of the file's number (byte 3), 0 in a rehearsal; everything else is the known file */
    uint8_t *scratch;             /* size + 1 bytes: the file is read again into this */
    int battery;                  /* from the charger check: the value without the charger */
    int (*mark)(void);            /* called right before the first change to the GamePad; not 0 = do not start */
    void (*log)(const char *fmt, ...);
    void (*step)(int step, int percent);   /* draws the TV picture; percent -1 = unknown */
} run_args;

/* normal: the GamePad is back in its normal state (or never left it) */
typedef struct { int ok, written, unsure, normal; int stage; int32_t code; char text[256]; } run_result;

/* The console's own file of a language: its size, 0 = not a language this app knows. */
size_t glue_size(int lang);
/* What the patch for `lang` must start from and must make (SHA-256), for kd_apply. */
const uint8_t *glue_sha(int job, int lang);
/* 0 = exactly the known file of this job for this language (the original, or the Korean one made from it); else a short reason in why */
int glue_file(int job, int lang, const uint8_t *data, size_t size, const uint8_t *original, size_t original_size, char *why, size_t n);
/* The Korean pictures' revision, kept in the number (bits 3..7) so a GamePad with an older set can get the new one. Raise it whenever
 * langs.h gets new Korean files. Revision 0 = the first trial (numbers 1, 2, 3, 5, 6, 7). */
#define KOREAN_REVISION 1
/* The byte 3 for a file that goes to a GamePad which has `now`: never the same, bits 0..1 say which job it was (1 original, 2 the
 * trial's one picture, 3 Korean), bit 2 only makes it differ from `now`, bits 3..7 the Korean revision. */
int glue_mark(int job, int now);
/* 1 = this is what the GamePad with number byte `mark` has now (Korean: of this revision) */
int glue_has(int job, int mark);
void glue_run(const run_args *a, run_result *r);
#endif
