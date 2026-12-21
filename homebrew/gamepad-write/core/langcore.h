/*
 * langcore: platform-independent safety core for rewriting the Wii U GamePad
 * "language picture data" (not the GamePad firmware).
 *
 * Design rule: whenever anything is unclear, the answer is "do not write, stop".
 *
 * - No dynamic allocation, no platform calls. Every real action goes through
 *   the function pointers in lc_ops, supplied by the caller.
 * - All parsers are bounds-checked and integer-overflow safe; they never read
 *   outside [data, data + size).
 * - C11, no dependencies beyond the C standard library headers.
 */
#ifndef LANGCORE_H
#define LANGCORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------ */
/* File layout constants                                                     */
/* ------------------------------------------------------------------------ */

#define LC_HEADER_SIZE      16u          /* file header before the image     */
#define LC_HDR_FIELD_04     0x400u       /* BE u32 at file 0x04              */
#define LC_HDR_FIELD_08     4u           /* BE u32 at file 0x08              */
#define LC_IMG_MAGIC        0x101u       /* BE u32 at image 0x0000           */
#define LC_BLOCK_SIZE       4096u        /* CRC block size inside the image  */
#define LC_BLOCK0_CRC_OFF   0x0FFCu      /* LE CRC32 of image[0:0xFFC]       */
#define LC_CRC_TABLE_END    0x3000u      /* CRC table must stay in blocks 1-2 */
#define LC_TOC_OFFSET       0x5000u      /* LE table of contents             */
#define LC_TOC_ENTRY_SIZE   24u
#define LC_TOC_MAX_ENTRIES  256u
#define LC_PALETTE_SIZE     1024u        /* 8bpp picture: palette bytes      */
#define LC_PICTURE_MAX_DIM  1024u
#define LC_PICTURE_TYPE     0x80u        /* top byte of id for 8bpp pictures */

/*
 * Largest accepted block count. The CRC slot of block n (n >= 5) is at image
 * 0xFEC + 4n; requiring the whole table to end at or before 0x3000 (inside
 * blocks 1 and 2) gives n <= 2052, i.e. at most 2053 blocks.
 */
#define LC_MAX_BLOCKS \
    (((LC_CRC_TABLE_END - 0xFECu - 4u) / 4u) + 1u)

/* ------------------------------------------------------------------------ */
/* Error codes                                                               */
/* ------------------------------------------------------------------------ */

typedef enum lc_err {
    LC_OK = 0,
    LC_ERR_NULL_ARG,
    /* header */
    LC_ERR_TRUNCATED_HEADER,     /* fewer than 16 bytes                   */
    LC_ERR_HEADER_RESERVED,      /* file byte 0x03 is not 0               */
    LC_ERR_HEADER_FIELD_04,      /* BE u32 at 0x04 is not 0x400           */
    LC_ERR_HEADER_FIELD_08,      /* BE u32 at 0x08 is not 4               */
    LC_ERR_HEADER_IMAGE_SIZE,    /* BE u32 at 0x0C != file size - 16      */
    /* image */
    LC_ERR_IMAGE_TOO_SMALL,      /* image cannot hold the TOC count       */
    LC_ERR_IMAGE_MAGIC,          /* image 0x0000 is not BE 0x101          */
    LC_ERR_TOO_MANY_BLOCKS,      /* CRC table would leave blocks 1-2      */
    LC_ERR_CRC_BLOCK0,           /* block 0 CRC mismatch                  */
    LC_ERR_CRC_BLOCK,            /* block n (n >= 1) CRC mismatch         */
    /* table of contents */
    LC_ERR_TOC_COUNT,            /* N not in 1..256                       */
    LC_ERR_TOC_TRUNCATED,        /* TOC runs past the end of the image    */
    LC_ERR_ENTRY_RANGE,          /* entry data outside the image          */
    LC_ERR_ENTRY_OVERLAP,        /* two entries share bytes               */
    LC_ERR_ENTRY_DUP_ID,         /* two entries share an id               */
    LC_ERR_PICTURE_DEPTH,        /* 0x80 entry with a != 8                */
    LC_ERR_PICTURE_DIM,          /* 0x80 entry with b or c not 1..1024    */
    LC_ERR_PICTURE_SIZE,         /* 0x80 entry with size != 1024 + b*c    */
    /* lc_check_against_original */
    LC_ERR_ORIGINAL_INVALID,     /* original failed lc_check_file         */
    LC_ERR_NEW_INVALID,          /* new file failed lc_check_file         */
    LC_ERR_DIFF_SIZE,
    LC_ERR_DIFF_HEADER,
    LC_ERR_DIFF_TOC,
    LC_ERR_DIFF_PALETTE,         /* palette of a 0x80 picture changed     */
    LC_ERR_DIFF_ENTRY,           /* content of a non-0x80 entry changed   */
    LC_ERR_DIFF_OUTSIDE,         /* byte outside pixels/CRC slots changed */
    LC_ERR__COUNT
} lc_err;

/* Stable ASCII name for an error code ("LC_OK", "LC_ERR_CRC_BLOCK", ...). */
const char *lc_err_name(lc_err e);

/* ------------------------------------------------------------------------ */
/* Checksums                                                                 */
/* ------------------------------------------------------------------------ */

/* zlib-compatible CRC32. Start with crc = 0. */
uint32_t lc_crc32(uint32_t crc, const uint8_t *data, size_t len);

typedef struct lc_sha256_ctx {
    uint32_t state[8];
    uint64_t total_len;          /* bytes hashed so far */
    uint8_t  block[64];
    size_t   block_len;
} lc_sha256_ctx;

void lc_sha256_init(lc_sha256_ctx *ctx);
void lc_sha256_update(lc_sha256_ctx *ctx, const uint8_t *data, size_t len);
void lc_sha256_final(lc_sha256_ctx *ctx, uint8_t out[32]);
void lc_sha256(const uint8_t *data, size_t len, uint8_t out[32]);

/* ------------------------------------------------------------------------ */
/* 1) File check                                                             */
/* ------------------------------------------------------------------------ */

typedef struct lc_toc_entry {
    uint32_t id, off, size, a, b, c;
} lc_toc_entry;

#define LC_NO_BLOCK UINT32_MAX

typedef struct lc_file_info {
    uint8_t  lang;               /* file 0x00 */
    uint16_t version;            /* file 0x01, BE */
    uint32_t image_size;
    uint32_t block_count;
    uint32_t toc_count;
    uint32_t data_base;          /* image offset of the end of the TOC */
    uint32_t bad_block;          /* block with a CRC mismatch, or LC_NO_BLOCK */
    uint32_t bad_entry;          /* TOC index involved in an entry error, or UINT32_MAX */
    lc_toc_entry entries[LC_TOC_MAX_ENTRIES];
} lc_file_info;

/*
 * Validate a complete language data file. `out` may be NULL. On error the
 * fields of `out` that were already parsed are filled in. About 6 KiB when
 * `out` is used; nothing large is put on the stack internally.
 */
lc_err lc_check_file(const uint8_t *data, size_t size, lc_file_info *out);

/* ------------------------------------------------------------------------ */
/* 2) Check against the original                                             */
/* ------------------------------------------------------------------------ */

typedef struct lc_diff {
    uint32_t changed_count;                    /* pictures whose pixels differ */
    uint32_t changed_ids[LC_TOC_MAX_ENTRIES];  /* in TOC order */
    lc_err   file_err;          /* lc_check_file result for the failing file */
    uint32_t first_bad_offset;  /* image offset of the first forbidden diff, or UINT32_MAX */
    uint32_t bad_entry_id;      /* id involved in DIFF_PALETTE/DIFF_ENTRY */
} lc_diff;

/*
 * Both files must pass lc_check_file. Then size, header, TOC, palettes and
 * non-picture entries must be identical, and every byte outside picture pixels
 * and CRC slots must be identical. `out` may be NULL.
 */
lc_err lc_check_against_original(const uint8_t *orig, size_t orig_size,
                                 const uint8_t *new_data, size_t new_size,
                                 lc_diff *out);

/* The same; with LC_CMP_PALETTE a picture's palette may change too (it then
 * counts as changed). The Korean pictures are one set drawn on the Japanese
 * pictures: in the files of other languages some palettes differ. */
#define LC_CMP_PALETTE 1u
lc_err lc_check_against_original_ex(const uint8_t *orig, size_t orig_size,
                                    const uint8_t *new_data, size_t new_size,
                                    unsigned flags, lc_diff *out);

/* ------------------------------------------------------------------------ */
/* 3) Allow list                                                             */
/* ------------------------------------------------------------------------ */

typedef struct lc_allow_entry {
    uint8_t     sha256[32];
    const char *name;            /* display name, may be NULL */
} lc_allow_entry;

/* Index of the entry whose SHA-256 equals sha256(data), or -1. */
int lc_allowlist_find(const lc_allow_entry *list, size_t count,
                      const uint8_t *data, size_t size);

/* ------------------------------------------------------------------------ */
/* 4) Write sequence                                                         */
/* ------------------------------------------------------------------------ */

typedef enum lc_pad_mode {
    LC_PAD_NORMAL = 0,
    LC_PAD_UPDATE = 1
} lc_pad_mode;

typedef enum lc_poll_status {
    LC_POLL_BUSY = 0,
    LC_POLL_DONE,
    LC_POLL_FAILED,
    LC_POLL_DISCONNECTED
} lc_poll_status;

typedef struct lc_pad_state {
    uint8_t  lang;
    uint16_t version;
    uint32_t bank;
    uint8_t  battery;            /* 0..6 */
    bool     charger;
} lc_pad_state;

/*
 * Platform callbacks. Every int32_t return value is 0 on success, otherwise a
 * platform result code that is copied into the report. All members except
 * `log` are required.
 */
typedef struct lc_ops {
    void *ctx;
    /* Read the pad. Non-zero means the read failed or the pad is not connected. */
    int32_t (*read_pad)(void *ctx, lc_pad_state *out);
    /* Re-read the staged file from where it was stored into buf[0..cap). */
    int32_t (*load_staged)(void *ctx, uint8_t *buf, size_t cap, size_t *out_size);
    int32_t (*set_pad_state)(void *ctx, lc_pad_mode mode);
    /* Start the asynchronous transfer of exactly these bytes. */
    int32_t (*begin_update)(void *ctx, const uint8_t *data, size_t size);
    lc_poll_status (*poll_update)(void *ctx, int32_t *code);
    int32_t (*activate)(void *ctx);
    int32_t (*abort_update)(void *ctx);
    uint64_t (*now_ms)(void *ctx);
    void (*sleep_ms)(void *ctx, uint32_t ms);
    void (*log)(void *ctx, const char *msg);   /* optional */
} lc_ops;

typedef struct lc_request {
    const lc_allow_entry *allow;     /* allow list, required */
    size_t   allow_count;
    uint8_t *buf;                    /* work buffer for the staged file */
    size_t   buf_cap;
    uint16_t file_version;           /* version of the file to write */
    bool     confirmed;              /* the user confirmed this write */
    bool     dry_run;                /* stop before touching the pad */
    uint32_t transfer_timeout_ms;    /* step 4 limit, > 0 */
    uint32_t poll_interval_ms;       /* > 0 */
    uint32_t restore_timeout_ms;     /* limit for set_pad_state(NORMAL) retries, > 0 */
} lc_request;

typedef enum lc_outcome {
    LC_OUT_NOT_STARTED = 0,  /* stopped before set_pad_state(UPDATE) */
    LC_OUT_DRY_RUN_OK,       /* all checks passed, nothing touched */
    LC_OUT_ABORTED,          /* pad touched, activate NOT called */
    LC_OUT_SUCCESS,          /* activate succeeded and the pad was read back */
    LC_OUT_UNKNOWN           /* activate was called, then something failed */
} lc_outcome;

typedef enum lc_stage {
    LC_STAGE_ARGS = 0,
    LC_STAGE_READ_STATE,     /* step 1 */
    LC_STAGE_PRECHECK,       /* step 1 */
    LC_STAGE_VERIFY_STAGED,  /* step 2 */
    LC_STAGE_ENTER_UPDATE,   /* step 3 */
    LC_STAGE_BEGIN,          /* step 3 */
    LC_STAGE_TRANSFER,       /* step 4 */
    LC_STAGE_RECHECK,        /* step 5 */
    LC_STAGE_ACTIVATE,       /* step 6 */
    LC_STAGE_FINAL_READ,     /* step 7 */
    LC_STAGE_DONE,
    LC_STAGE__COUNT
} lc_stage;

typedef enum lc_reason {
    LC_R_NONE = 0,
    LC_R_BAD_ARGS,
    LC_R_READ_FAILED,
    LC_R_BAD_BATTERY_VALUE,
    LC_R_VERSION_MISMATCH,
    LC_R_BATTERY_LOW,
    LC_R_NO_CHARGER,
    LC_R_NOT_CONFIRMED,
    LC_R_LOAD_FAILED,
    LC_R_LOAD_BAD_SIZE,
    LC_R_NOT_ALLOWED,
    LC_R_FILE_INVALID,
    LC_R_FILE_VERSION_MISMATCH,
    LC_R_ENTER_FAILED,
    LC_R_BEGIN_FAILED,
    LC_R_TRANSFER_FAILED,
    LC_R_DISCONNECTED,
    LC_R_TIMEOUT,
    LC_R_RECHECK_READ_FAILED,
    LC_R_STATE_CHANGED,
    LC_R_ACTIVATE_FAILED,
    LC_R_FINAL_READ_FAILED,
    LC_R__COUNT
} lc_reason;

typedef struct lc_report {
    lc_outcome outcome;
    lc_stage   stage;            /* where the sequence stopped (DONE on success) */
    lc_reason  reason;
    lc_err     file_err;         /* lc_check_file result when reason is FILE_INVALID */
    int32_t    code;             /* platform code behind `reason`, 0 if none */
    int        allow_index;      /* matched allow list entry, -1 if none */
    bool       entered_update;   /* set_pad_state(UPDATE) was called */
    bool       begin_called;
    bool       transfer_confirmed; /* poll_update reported DONE */
    bool       abort_called;
    int32_t    abort_code;
    bool       activate_called;
    uint32_t   restore_attempts; /* set_pad_state(NORMAL) calls */
    bool       restored_normal;  /* the last of those calls succeeded */
    int32_t    restore_code;     /* last failing code */
    bool       have_before;
    lc_pad_state before;
    bool       have_after;
    lc_pad_state after;
    const char *message_ko;      /* one line of Korean for the user, never NULL */
} lc_report;

/*
 * Run the write sequence. Returns rep->outcome (LC_OUT_NOT_STARTED when rep
 * is NULL). Invariants:
 *  - activate is called at most once, and only after poll_update reported
 *    DONE and a fresh read_pad shows the same language and bank as at start;
 *  - begin_update is called at most once (no automatic retry);
 *  - whenever set_pad_state(UPDATE) was called, set_pad_state(NORMAL) is
 *    retried until it succeeds or restore_timeout_ms runs out.
 */
lc_outcome lc_run(const lc_ops *ops, const lc_request *req, lc_report *rep);

const char *lc_outcome_name(lc_outcome o);
const char *lc_stage_name(lc_stage s);
const char *lc_reason_name(lc_reason r);

#ifdef __cplusplus
}
#endif

#endif /* LANGCORE_H */
