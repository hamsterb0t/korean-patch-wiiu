/* kopatch engine — applies a KOPATCH 1 package (docs/package-format.md) to a Wii U mlc tree.
 * Shared by the PC CLI (engine/cli) and the Wii U homebrew (homebrew/). Plain C99, no globals,
 * files through stdio/POSIX (works on the console through wut/libmocha devoptabs: "storage_mlc:/...").
 */
#ifndef KOPATCH_H
#define KOPATCH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------- low level */
typedef struct { uint32_t h[5]; uint64_t len; uint8_t buf[64]; size_t n; } kp_sha1_ctx;
void kp_sha1_init(kp_sha1_ctx *c);
void kp_sha1_update(kp_sha1_ctx *c, const void *data, size_t len);
void kp_sha1_final(kp_sha1_ctx *c, uint8_t out[20]);
void kp_sha1(const void *data, size_t len, uint8_t out[20]);
void kp_sha1_hex(const uint8_t digest[20], char out[41]);

/* a growable byte buffer owned by the caller: free with kp_buf_free */
typedef struct { uint8_t *data; size_t size; size_t cap; } kp_buf;
void kp_buf_free(kp_buf *b);

/* all return 0 on success, negative KP_E* on error; outputs are fresh buffers */
int kp_yaz0_decompress(const uint8_t *in, size_t in_len, kp_buf *out);
int kp_yaz0_compress(const uint8_t *in, size_t in_len, uint32_t align, kp_buf *out);
int kp_zlib_unwrap(const uint8_t *in, size_t in_len, int with_size, kp_buf *out);
int kp_zlib_wrap(const uint8_t *in, size_t in_len, int with_size, int level, kp_buf *out);
int kp_bfttf_decrypt(const uint8_t *in, size_t in_len, uint32_t key, uint32_t *magic, kp_buf *out);
int kp_bfttf_encrypt(const uint8_t *in, size_t in_len, uint32_t key, uint32_t magic, kp_buf *out);
/* Nintendo LH (type 0x40, *.arc.lh); the encoder gives the same bytes as tools/lh.py compress() */
int kp_lh_decompress(const uint8_t *in, size_t in_len, kp_buf *out);
int kp_lh_compress(const uint8_t *in, size_t in_len, kp_buf *out);

/* apply a .kdf diff (KDF1, or KDF2 with nested compressed parts); sources[0] = unpacked original,
 * sources[1..] = refs */
int kp_diff_apply(const uint8_t *diff, size_t diff_len, const uint8_t *const *sources, const size_t *source_lens,
                  size_t source_count, kp_buf *out);

/* ---------------------------------------------------------------- manifest */
typedef enum { KP_WRAP_NONE = 0, KP_WRAP_YAZ0, KP_WRAP_ZLIB, KP_WRAP_SZLIB, KP_WRAP_BFTTF } kp_wrap_kind;

typedef struct {
    char *path;
    uint8_t sha1[20];
} kp_ref;

typedef struct {
    uint8_t orig_sha1[20];
    uint64_t orig_size;
    kp_wrap_kind wrap;
    uint32_t wrap_arg;            /* yaz0: align; zlib/szlib: level; bfttf: magic */
    uint8_t unpacked_orig_sha1[20];
    uint8_t result_sha1[20];
    uint64_t result_size;
    int has_packed_sha1;
    uint8_t packed_sha1[20];
    char *diff;                   /* relative to the package folder */
    uint8_t diff_sha1[20];
    kp_ref *refs; size_t ref_count;
    uint8_t (*prev_result_sha1)[20]; size_t prev_count;
} kp_variant;

typedef struct {
    char *path;                   /* relative to the mlc root, e.g. sys/title/0005001b/10042400/content/CafeStd.ttf */
    kp_variant *variants; size_t variant_count;
} kp_file;

typedef struct {
    char *package, *version, *created;
    char **prev_versions; size_t prev_version_count;
    kp_file *files; size_t file_count;
    int has_total;                /* 'total' and 'eof' present: known to be complete (packages before that: 0) */
} kp_manifest;

/* parse manifest text (not NUL-terminated is fine); on error returns <0 and writes a message with the line number */
int kp_manifest_parse(const char *text, size_t len, kp_manifest **out, char *err, size_t errlen);
int kp_manifest_load(const char *pkg_dir, kp_manifest **out, char *err, size_t errlen);
void kp_manifest_free(kp_manifest *m);

/* ---------------------------------------------------------------- installer */
typedef enum {
    KP_EV_APPLIED = 0,       /* original -> patched */
    KP_EV_UPDATED,           /* older patch -> this version (from the backup) */
    KP_EV_ALREADY,           /* already this version */
    KP_EV_RESTORED,          /* backup copied back */
    KP_EV_ALREADY_ORIGINAL,  /* restore: file already equals the backup */
    KP_EV_MISSING,           /* path not on this console (other region / title not installed) */
    KP_EV_SKIP_MISMATCH,     /* file is neither the original nor a known patch: left untouched */
    KP_EV_SKIP_BACKUP,       /* backup missing / differs / unwritable: left untouched */
    KP_EV_SKIP_KEY,          /* bfttf variant but no key file */
    KP_EV_RECOVERED,         /* leftover .kptmp/.kpold from an interrupted run cleaned up */
    KP_EV_FAILED,            /* error; message says why (the file itself is unchanged unless message says otherwise) */
    KP_EV_STATUS,            /* kp_status only: state in message */
    KP_EV_BEGIN,             /* kp_apply / kp_restore: work on this file starts now (progress only, not logged) */
    KP_EV_CHECK,             /* kp_apply: this file passed the check that runs before anything is written (progress only) */
    KP_EV_FETCH,             /* the original of this file is being downloaded (progress only, not logged) */
    KP_EV_FOREIGN            /* a file that is not ours was copied to kp_options.foreign_root */
} kp_event_kind;

typedef enum { KP_ST_MISSING = 0, KP_ST_ORIGINAL, KP_ST_PATCHED, KP_ST_OLD_PATCH, KP_ST_UNKNOWN } kp_state;

typedef struct {
    kp_event_kind kind;
    kp_state state;              /* state found before acting */
    size_t index, total;         /* file index in the manifest (0-based) and file count */
    const char *path;
    const char *message;         /* short English text, may be "" */
} kp_event;

typedef void (*kp_event_fn)(void *ctx, const kp_event *ev);

typedef struct {
    const char *mlc_root;        /* host: ".../mlc01"; console: "storage_mlc:" */
    const char *pkg_dir;         /* folder with manifest.txt and diffs/ */
    const char *backup_root;     /* host: any folder; console: "fs:/vol/external01/wiiu/kopatch/backup" */
    const char *bfttf_key_file;  /* may be NULL: default <pkg_dir>/bfttf_key.txt */
    const char *log_file;        /* may be NULL: no log */
    int dry_run;                 /* 1: decide and report only, write nothing */
    int partial;                 /* kp_apply. 0: every file is checked first and nothing is installed unless all
                                  * of them are ready (KP_E_NOTREADY). 1: install what can be installed */
    /* may be NULL: free bytes of the system storage (mlc = 1) or the backup medium (0); non-zero = not known.
     * Gets the same ctx as on_event. Used by the check before kp_apply */
    int (*free_space)(void *ctx, int mlc, uint64_t *out);
    /* may be NULL: give the new file `to` the owner, group and permissions of the live file `from` (stdio cannot;
     * a file written by the installer belongs to the installer, and another title may then not be able to read it).
     * Non-zero = could not: the live file is left as it is. `note`: short text for the event and the log. Same ctx */
    int (*keep_owner)(void *ctx, const char *from, const char *to, char *note, size_t note_size);
    kp_event_fn on_event; void *ctx;
    /* may be NULL: before a file that is neither an original nor ours (another patch) is looked at for replacing,
     * kp_apply and kp_restore copy it to <foreign_root>/<path> (.2, .3, ... when another copy is there). Without
     * that copy the file is not replaced. Outside mlc_root like backup_root. */
    const char *foreign_root;
    /* may be NULL: get the genuine original of `rel` from somewhere else (kp_nus_fetch), used when a file cannot be
     * patched or restored from what is on the console and the SD card. Fill `out` with a file whose SHA-1 is one of
     * accept[0..count). KP_OK; KP_E_IO = the source cannot be reached (not asked again in this run); other codes
     * = not for this file. `why`: short text for the event and the log. Same ctx. The engine checks the SHA-1 again
     * and stores the file in backup_root. */
    int (*fetch_original)(void *ctx, const char *rel, const uint8_t (*accept)[20], size_t count, kp_buf *out,
                          char *why, size_t why_size);
} kp_options;

typedef struct {
    size_t total, applied, updated, already, restored, already_original, missing,
           skipped, failed, recovered;
    size_t fetched;              /* originals downloaded through kp_options.fetch_original */
    size_t foreign_saved;        /* copies made in kp_options.foreign_root */
    size_t state_count[5];       /* indexed by kp_state (kp_status) */
    size_t leftovers;            /* kp_status: files with .kptmp/.kpold of an interrupted run (run kp_recover) */
} kp_report;

int kp_recover(const kp_options *o, const kp_manifest *m, kp_report *r);
int kp_status(const kp_options *o, const kp_manifest *m, kp_report *r);
/* runs kp_recover, then checks every file (see kp_options.partial), then installs, the system font first.
 * KP_E_NOTREADY: nothing installed, the events say why. KP_E_FONT: the system font of the package could not
 * be installed, so the texts that need it were not installed either. *r is valid in both cases. */
int kp_apply(const kp_options *o, const kp_manifest *m, kp_report *r);
int kp_restore(const kp_options *o, const kp_manifest *m, kp_report *r);  /* runs kp_recover first */

/* ---------------------------------------------------------------- originals from Nintendo's server (nus.c) */
#define KP_NUS_NO_TITLE (-2)
#define KP_NUS_URL "http://ccs.cdn.wup.shop.nintendo.net/ccs/download"

typedef struct {
    void *ctx;
    /* `len` bytes at `off` of <server>/<path> ("0005001010040000/cetk"), the whole file when len is 0.
     * KP_E_IO: cannot reach the server; other codes: no such file. `why` as above. (engine/net/kp_http.h) */
    int (*get)(void *ctx, const char *path, uint64_t off, size_t len, kp_buf *out, char *why, size_t why_size);
    /* may be NULL: version of the installed title; -1 = not known (the newest one is asked for),
     * KP_NUS_NO_TITLE = must be known but is not: nothing is downloaded for this title */
    int (*title_version)(void *ctx, uint64_t title_id);
    uint8_t common_key[16];      /* the console's own (OTP); never part of a package */
} kp_nus_io;

typedef struct kp_nus kp_nus;
int kp_nus_new(const kp_nus_io *io, kp_nus **out);
void kp_nus_free(kp_nus *n);
/* kp_options.fetch_original with ctx = kp_nus*: one file of a system title (sys/title/<hi>/<lo>/<path>) */
int kp_nus_fetch(void *nus, const char *rel, const uint8_t (*accept)[20], size_t count, kp_buf *out, char *why, size_t why_size);

/* error codes */
#define KP_OK 0
#define KP_E_IO       (-1)
#define KP_E_FORMAT   (-2)
#define KP_E_NOMEM    (-3)
#define KP_E_HASH     (-4)
#define KP_E_RANGE    (-5)
#define KP_E_ARG      (-6)
#define KP_E_NOTREADY (-7)
#define KP_E_FONT     (-8)
const char *kp_strerror(int code);

#ifdef __cplusplus
}
#endif
#endif
