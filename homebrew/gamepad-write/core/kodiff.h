/* The Korean GamePad pictures as a patch: XOR bytes against the console's own lang_NN.bin (format KOGP 1, made by the maintainer's picture tool, which is not in this repository).
 * Without the console's original the patch is no picture at all. Portable C, no allocation, tested on a PC. */
#ifndef KODIFF_H
#define KODIFF_H
#include <stddef.h>
#include <stdint.h>

#define KD_HEAD_SIZE 80u

typedef enum {
    KD_OK = 0,
    KD_ERR_SHORT,          /* shorter than the head */
    KD_ERR_MAGIC,          /* not "KOGP" 1 */
    KD_ERR_SIZE,           /* the original or out has another size than the patch says */
    KD_ERR_LANG,           /* the original's language or version is not the patch's */
    KD_ERR_ORIGINAL,       /* SHA-256 of the original is not the expected one (or not the patch's) */
    KD_ERR_RESULT_NAME,    /* the patch makes another file than the expected one */
    KD_ERR_PIECE,          /* a piece is empty, out of order, past the end of the file or of the patch */
    KD_ERR_TRAILING,       /* bytes after the last piece */
    KD_ERR_RESULT,         /* SHA-256 of the result is not the expected one */
    KD_ERR_OVERLAP         /* out shares bytes with patch or orig; nothing was touched */
} kd_err;

/* out (out_cap >= orig_size) = orig with the patch applied. expect_orig / expect_new: the SHA-256 the caller knows; the patch must name
 * the same two, and the result must have expect_new. On any error out holds nothing usable: out[0..out_cap) is zeroed (out_cap must be
 * the real size of out). The one exception is KD_ERR_OVERLAP: out overlaps patch or orig (in-place use is not supported), and then
 * nothing is written at all, because zeroing out would destroy the inputs. A NULL expect_orig / expect_new is refused as
 * KD_ERR_ORIGINAL / KD_ERR_RESULT_NAME. */
kd_err kd_apply(const uint8_t *patch, size_t patch_size, const uint8_t *orig, size_t orig_size, uint8_t *out, size_t out_cap,
                const uint8_t expect_orig[32], const uint8_t expect_new[32]);
const char *kd_err_name(kd_err e);
#endif
