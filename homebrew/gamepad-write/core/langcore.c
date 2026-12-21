/*
 * langcore.c - see langcore.h. C11, no dynamic allocation, no platform calls.
 */
#include "langcore.h"

#include <string.h>

/* ------------------------------------------------------------------------ */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------ */

static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint16_t rd_be16(const uint8_t *p)
{
    return (uint16_t)(((uint32_t)p[0] << 8) | (uint32_t)p[1]);
}

static uint32_t rd_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* ------------------------------------------------------------------------ */
/* Names                                                                     */
/* ------------------------------------------------------------------------ */

const char *lc_err_name(lc_err e)
{
    switch (e) {
    case LC_OK: return "LC_OK";
    case LC_ERR_NULL_ARG: return "LC_ERR_NULL_ARG";
    case LC_ERR_TRUNCATED_HEADER: return "LC_ERR_TRUNCATED_HEADER";
    case LC_ERR_HEADER_RESERVED: return "LC_ERR_HEADER_RESERVED";
    case LC_ERR_HEADER_FIELD_04: return "LC_ERR_HEADER_FIELD_04";
    case LC_ERR_HEADER_FIELD_08: return "LC_ERR_HEADER_FIELD_08";
    case LC_ERR_HEADER_IMAGE_SIZE: return "LC_ERR_HEADER_IMAGE_SIZE";
    case LC_ERR_IMAGE_TOO_SMALL: return "LC_ERR_IMAGE_TOO_SMALL";
    case LC_ERR_IMAGE_MAGIC: return "LC_ERR_IMAGE_MAGIC";
    case LC_ERR_TOO_MANY_BLOCKS: return "LC_ERR_TOO_MANY_BLOCKS";
    case LC_ERR_CRC_BLOCK0: return "LC_ERR_CRC_BLOCK0";
    case LC_ERR_CRC_BLOCK: return "LC_ERR_CRC_BLOCK";
    case LC_ERR_TOC_COUNT: return "LC_ERR_TOC_COUNT";
    case LC_ERR_TOC_TRUNCATED: return "LC_ERR_TOC_TRUNCATED";
    case LC_ERR_ENTRY_RANGE: return "LC_ERR_ENTRY_RANGE";
    case LC_ERR_ENTRY_OVERLAP: return "LC_ERR_ENTRY_OVERLAP";
    case LC_ERR_ENTRY_DUP_ID: return "LC_ERR_ENTRY_DUP_ID";
    case LC_ERR_PICTURE_DEPTH: return "LC_ERR_PICTURE_DEPTH";
    case LC_ERR_PICTURE_DIM: return "LC_ERR_PICTURE_DIM";
    case LC_ERR_PICTURE_SIZE: return "LC_ERR_PICTURE_SIZE";
    case LC_ERR_ORIGINAL_INVALID: return "LC_ERR_ORIGINAL_INVALID";
    case LC_ERR_NEW_INVALID: return "LC_ERR_NEW_INVALID";
    case LC_ERR_DIFF_SIZE: return "LC_ERR_DIFF_SIZE";
    case LC_ERR_DIFF_HEADER: return "LC_ERR_DIFF_HEADER";
    case LC_ERR_DIFF_TOC: return "LC_ERR_DIFF_TOC";
    case LC_ERR_DIFF_PALETTE: return "LC_ERR_DIFF_PALETTE";
    case LC_ERR_DIFF_ENTRY: return "LC_ERR_DIFF_ENTRY";
    case LC_ERR_DIFF_OUTSIDE: return "LC_ERR_DIFF_OUTSIDE";
    case LC_ERR__COUNT: break;
    }
    return "LC_ERR_UNKNOWN";
}

const char *lc_outcome_name(lc_outcome o)
{
    switch (o) {
    case LC_OUT_NOT_STARTED: return "NOT_STARTED";
    case LC_OUT_DRY_RUN_OK: return "DRY_RUN_OK";
    case LC_OUT_ABORTED: return "ABORTED";
    case LC_OUT_SUCCESS: return "SUCCESS";
    case LC_OUT_UNKNOWN: return "UNKNOWN";
    }
    return "?";
}

const char *lc_stage_name(lc_stage s)
{
    static const char *const names[LC_STAGE__COUNT] = {
        "ARGS", "READ_STATE", "PRECHECK", "VERIFY_STAGED", "ENTER_UPDATE",
        "BEGIN", "TRANSFER", "RECHECK", "ACTIVATE", "FINAL_READ", "DONE"
    };
    if ((unsigned)s < (unsigned)LC_STAGE__COUNT) return names[s];
    return "?";
}

const char *lc_reason_name(lc_reason r)
{
    static const char *const names[LC_R__COUNT] = {
        "NONE", "BAD_ARGS", "READ_FAILED", "BAD_BATTERY_VALUE",
        "VERSION_MISMATCH", "BATTERY_LOW", "NO_CHARGER", "NOT_CONFIRMED",
        "LOAD_FAILED", "LOAD_BAD_SIZE", "NOT_ALLOWED", "FILE_INVALID",
        "FILE_VERSION_MISMATCH", "ENTER_FAILED", "BEGIN_FAILED",
        "TRANSFER_FAILED", "DISCONNECTED", "TIMEOUT", "RECHECK_READ_FAILED",
        "STATE_CHANGED", "ACTIVATE_FAILED", "FINAL_READ_FAILED"
    };
    if ((unsigned)r < (unsigned)LC_R__COUNT) return names[r];
    return "?";
}

/* ------------------------------------------------------------------------ */
/* CRC32 (reflected, poly 0xEDB88320, as zlib crc32)                         */
/* ------------------------------------------------------------------------ */

static const uint32_t crc_table[256] = {
    0x00000000u, 0x77073096u, 0xEE0E612Cu, 0x990951BAu, 0x076DC419u, 0x706AF48Fu,
    0xE963A535u, 0x9E6495A3u, 0x0EDB8832u, 0x79DCB8A4u, 0xE0D5E91Eu, 0x97D2D988u,
    0x09B64C2Bu, 0x7EB17CBDu, 0xE7B82D07u, 0x90BF1D91u, 0x1DB71064u, 0x6AB020F2u,
    0xF3B97148u, 0x84BE41DEu, 0x1ADAD47Du, 0x6DDDE4EBu, 0xF4D4B551u, 0x83D385C7u,
    0x136C9856u, 0x646BA8C0u, 0xFD62F97Au, 0x8A65C9ECu, 0x14015C4Fu, 0x63066CD9u,
    0xFA0F3D63u, 0x8D080DF5u, 0x3B6E20C8u, 0x4C69105Eu, 0xD56041E4u, 0xA2677172u,
    0x3C03E4D1u, 0x4B04D447u, 0xD20D85FDu, 0xA50AB56Bu, 0x35B5A8FAu, 0x42B2986Cu,
    0xDBBBC9D6u, 0xACBCF940u, 0x32D86CE3u, 0x45DF5C75u, 0xDCD60DCFu, 0xABD13D59u,
    0x26D930ACu, 0x51DE003Au, 0xC8D75180u, 0xBFD06116u, 0x21B4F4B5u, 0x56B3C423u,
    0xCFBA9599u, 0xB8BDA50Fu, 0x2802B89Eu, 0x5F058808u, 0xC60CD9B2u, 0xB10BE924u,
    0x2F6F7C87u, 0x58684C11u, 0xC1611DABu, 0xB6662D3Du, 0x76DC4190u, 0x01DB7106u,
    0x98D220BCu, 0xEFD5102Au, 0x71B18589u, 0x06B6B51Fu, 0x9FBFE4A5u, 0xE8B8D433u,
    0x7807C9A2u, 0x0F00F934u, 0x9609A88Eu, 0xE10E9818u, 0x7F6A0DBBu, 0x086D3D2Du,
    0x91646C97u, 0xE6635C01u, 0x6B6B51F4u, 0x1C6C6162u, 0x856530D8u, 0xF262004Eu,
    0x6C0695EDu, 0x1B01A57Bu, 0x8208F4C1u, 0xF50FC457u, 0x65B0D9C6u, 0x12B7E950u,
    0x8BBEB8EAu, 0xFCB9887Cu, 0x62DD1DDFu, 0x15DA2D49u, 0x8CD37CF3u, 0xFBD44C65u,
    0x4DB26158u, 0x3AB551CEu, 0xA3BC0074u, 0xD4BB30E2u, 0x4ADFA541u, 0x3DD895D7u,
    0xA4D1C46Du, 0xD3D6F4FBu, 0x4369E96Au, 0x346ED9FCu, 0xAD678846u, 0xDA60B8D0u,
    0x44042D73u, 0x33031DE5u, 0xAA0A4C5Fu, 0xDD0D7CC9u, 0x5005713Cu, 0x270241AAu,
    0xBE0B1010u, 0xC90C2086u, 0x5768B525u, 0x206F85B3u, 0xB966D409u, 0xCE61E49Fu,
    0x5EDEF90Eu, 0x29D9C998u, 0xB0D09822u, 0xC7D7A8B4u, 0x59B33D17u, 0x2EB40D81u,
    0xB7BD5C3Bu, 0xC0BA6CADu, 0xEDB88320u, 0x9ABFB3B6u, 0x03B6E20Cu, 0x74B1D29Au,
    0xEAD54739u, 0x9DD277AFu, 0x04DB2615u, 0x73DC1683u, 0xE3630B12u, 0x94643B84u,
    0x0D6D6A3Eu, 0x7A6A5AA8u, 0xE40ECF0Bu, 0x9309FF9Du, 0x0A00AE27u, 0x7D079EB1u,
    0xF00F9344u, 0x8708A3D2u, 0x1E01F268u, 0x6906C2FEu, 0xF762575Du, 0x806567CBu,
    0x196C3671u, 0x6E6B06E7u, 0xFED41B76u, 0x89D32BE0u, 0x10DA7A5Au, 0x67DD4ACCu,
    0xF9B9DF6Fu, 0x8EBEEFF9u, 0x17B7BE43u, 0x60B08ED5u, 0xD6D6A3E8u, 0xA1D1937Eu,
    0x38D8C2C4u, 0x4FDFF252u, 0xD1BB67F1u, 0xA6BC5767u, 0x3FB506DDu, 0x48B2364Bu,
    0xD80D2BDAu, 0xAF0A1B4Cu, 0x36034AF6u, 0x41047A60u, 0xDF60EFC3u, 0xA867DF55u,
    0x316E8EEFu, 0x4669BE79u, 0xCB61B38Cu, 0xBC66831Au, 0x256FD2A0u, 0x5268E236u,
    0xCC0C7795u, 0xBB0B4703u, 0x220216B9u, 0x5505262Fu, 0xC5BA3BBEu, 0xB2BD0B28u,
    0x2BB45A92u, 0x5CB36A04u, 0xC2D7FFA7u, 0xB5D0CF31u, 0x2CD99E8Bu, 0x5BDEAE1Du,
    0x9B64C2B0u, 0xEC63F226u, 0x756AA39Cu, 0x026D930Au, 0x9C0906A9u, 0xEB0E363Fu,
    0x72076785u, 0x05005713u, 0x95BF4A82u, 0xE2B87A14u, 0x7BB12BAEu, 0x0CB61B38u,
    0x92D28E9Bu, 0xE5D5BE0Du, 0x7CDCEFB7u, 0x0BDBDF21u, 0x86D3D2D4u, 0xF1D4E242u,
    0x68DDB3F8u, 0x1FDA836Eu, 0x81BE16CDu, 0xF6B9265Bu, 0x6FB077E1u, 0x18B74777u,
    0x88085AE6u, 0xFF0F6A70u, 0x66063BCAu, 0x11010B5Cu, 0x8F659EFFu, 0xF862AE69u,
    0x616BFFD3u, 0x166CCF45u, 0xA00AE278u, 0xD70DD2EEu, 0x4E048354u, 0x3903B3C2u,
    0xA7672661u, 0xD06016F7u, 0x4969474Du, 0x3E6E77DBu, 0xAED16A4Au, 0xD9D65ADCu,
    0x40DF0B66u, 0x37D83BF0u, 0xA9BCAE53u, 0xDEBB9EC5u, 0x47B2CF7Fu, 0x30B5FFE9u,
    0xBDBDF21Cu, 0xCABAC28Au, 0x53B39330u, 0x24B4A3A6u, 0xBAD03605u, 0xCDD70693u,
    0x54DE5729u, 0x23D967BFu, 0xB3667A2Eu, 0xC4614AB8u, 0x5D681B02u, 0x2A6F2B94u,
    0xB40BBE37u, 0xC30C8EA1u, 0x5A05DF1Bu, 0x2D02EF8Du,
};

uint32_t lc_crc32(uint32_t crc, const uint8_t *data, size_t len)
{
    crc = ~crc;
    if (data != NULL) {
        for (size_t i = 0; i < len; i++)
            crc = crc_table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return ~crc;
}

/* ------------------------------------------------------------------------ */
/* SHA-256 (FIPS 180-4), written for this module                             */
/* ------------------------------------------------------------------------ */

static const uint32_t sha_k[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static uint32_t rotr32(uint32_t x, unsigned n)
{
    return (x >> n) | (x << (32u - n));
}

static void sha256_compress(uint32_t st[8], const uint8_t blk[64])
{
    uint32_t w[64];
    for (unsigned i = 0; i < 16; i++)
        w[i] = rd_be32(blk + 4u * i);
    for (unsigned i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = st[0], b = st[1], c = st[2], d = st[3];
    uint32_t e = st[4], f = st[5], g = st[6], h = st[7];
    for (unsigned i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + S1 + ch + sha_k[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    st[0] += a; st[1] += b; st[2] += c; st[3] += d;
    st[4] += e; st[5] += f; st[6] += g; st[7] += h;
}

void lc_sha256_init(lc_sha256_ctx *ctx)
{
    static const uint32_t iv[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    memcpy(ctx->state, iv, sizeof iv);
    ctx->total_len = 0;
    ctx->block_len = 0;
}

void lc_sha256_update(lc_sha256_ctx *ctx, const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0)
        return;
    ctx->total_len += (uint64_t)len;
    if (ctx->block_len > 0) {
        size_t take = 64u - ctx->block_len;
        if (take > len) take = len;
        memcpy(ctx->block + ctx->block_len, data, take);
        ctx->block_len += take;
        data += take;
        len -= take;
        if (ctx->block_len < 64u)
            return;
        sha256_compress(ctx->state, ctx->block);
        ctx->block_len = 0;
    }
    while (len >= 64u) {
        sha256_compress(ctx->state, data);
        data += 64;
        len -= 64u;
    }
    if (len > 0) {
        memcpy(ctx->block, data, len);
        ctx->block_len = len;
    }
}

void lc_sha256_final(lc_sha256_ctx *ctx, uint8_t out[32])
{
    uint64_t bits = ctx->total_len * 8u;
    ctx->block[ctx->block_len++] = 0x80u;
    if (ctx->block_len > 56u) {
        memset(ctx->block + ctx->block_len, 0, 64u - ctx->block_len);
        sha256_compress(ctx->state, ctx->block);
        ctx->block_len = 0;
    }
    memset(ctx->block + ctx->block_len, 0, 56u - ctx->block_len);
    for (unsigned i = 0; i < 8; i++)
        ctx->block[56u + i] = (uint8_t)(bits >> (56u - 8u * i));
    sha256_compress(ctx->state, ctx->block);
    for (unsigned i = 0; i < 8; i++) {
        out[4u * i + 0u] = (uint8_t)(ctx->state[i] >> 24);
        out[4u * i + 1u] = (uint8_t)(ctx->state[i] >> 16);
        out[4u * i + 2u] = (uint8_t)(ctx->state[i] >> 8);
        out[4u * i + 3u] = (uint8_t)(ctx->state[i]);
    }
    memset(ctx->block, 0, sizeof ctx->block);
    ctx->block_len = 0;
}

void lc_sha256(const uint8_t *data, size_t len, uint8_t out[32])
{
    lc_sha256_ctx ctx;
    lc_sha256_init(&ctx);
    lc_sha256_update(&ctx, data, len);
    lc_sha256_final(&ctx, out);
}

/* ------------------------------------------------------------------------ */
/* 1) File check                                                             */
/* ------------------------------------------------------------------------ */

/* Image offset of the stored CRC of block n (n >= 1). */
static uint32_t crc_slot(uint32_t n)
{
    return n <= 4u ? 4u + 4u * (n - 1u) : 0xFECu + 4u * n;
}

static void read_entry(const uint8_t *img, uint32_t i, lc_toc_entry *e)
{
    const uint8_t *p = img + LC_TOC_OFFSET + 4u + (size_t)LC_TOC_ENTRY_SIZE * i;
    e->id = rd_le32(p + 0);
    e->off = rd_le32(p + 4);
    e->size = rd_le32(p + 8);
    e->a = rd_le32(p + 12);
    e->b = rd_le32(p + 16);
    e->c = rd_le32(p + 20);
}

static bool is_picture(uint32_t id)
{
    return (id >> 24) == LC_PICTURE_TYPE;
}

lc_err lc_check_file(const uint8_t *data, size_t size, lc_file_info *out)
{
    /* All writes to `out` go through this macro so that out may be NULL. */
#define SET(field, val) do { if (out != NULL) out->field = (val); } while (0)
    if (out != NULL)
        memset(out, 0, sizeof *out);
    SET(bad_block, LC_NO_BLOCK);
    SET(bad_entry, UINT32_MAX);

    if (data == NULL)
        return LC_ERR_NULL_ARG;
    if (size < LC_HEADER_SIZE)
        return LC_ERR_TRUNCATED_HEADER;

    SET(lang, data[0]);
    SET(version, rd_be16(data + 1));
    if (data[3] != 0)
        return LC_ERR_HEADER_RESERVED;
    if (rd_be32(data + 4) != LC_HDR_FIELD_04)
        return LC_ERR_HEADER_FIELD_04;
    if (rd_be32(data + 8) != LC_HDR_FIELD_08)
        return LC_ERR_HEADER_FIELD_08;

    size_t img_size_z = size - LC_HEADER_SIZE;
    uint32_t hdr_img = rd_be32(data + 12);
    if ((uint64_t)hdr_img != (uint64_t)img_size_z)
        return LC_ERR_HEADER_IMAGE_SIZE;
    /* From here the image size is known to fit in 32 bits. */
    const uint32_t img_size = hdr_img;
    const uint8_t *img = data + LC_HEADER_SIZE;
    SET(image_size, img_size);

    if (img_size < LC_TOC_OFFSET + 4u)
        return LC_ERR_IMAGE_TOO_SMALL;
    if (rd_be32(img) != LC_IMG_MAGIC)
        return LC_ERR_IMAGE_MAGIC;

    uint64_t nblocks64 = ((uint64_t)img_size + (LC_BLOCK_SIZE - 1u)) / LC_BLOCK_SIZE;
    if (nblocks64 > LC_MAX_BLOCKS)
        return LC_ERR_TOO_MANY_BLOCKS;
    const uint32_t nblocks = (uint32_t)nblocks64;   /* >= 6 because img_size >= 0x5004 */
    SET(block_count, nblocks);

    /* CRCs. Block 0 covers image[0:0xFFC]. */
    if (rd_le32(img + LC_BLOCK0_CRC_OFF) != lc_crc32(0, img, LC_BLOCK0_CRC_OFF)) {
        SET(bad_block, 0);
        return LC_ERR_CRC_BLOCK0;
    }
    for (uint32_t n = 1; n < nblocks; n++) {
        uint32_t start = n * LC_BLOCK_SIZE;
        uint32_t len = img_size - start;
        if (len > LC_BLOCK_SIZE)
            len = LC_BLOCK_SIZE;
        if (rd_le32(img + crc_slot(n)) != lc_crc32(0, img + start, len)) {
            SET(bad_block, n);
            return LC_ERR_CRC_BLOCK;
        }
    }

    /* Table of contents (little endian). */
    uint32_t count = rd_le32(img + LC_TOC_OFFSET);
    if (count < 1u || count > LC_TOC_MAX_ENTRIES)
        return LC_ERR_TOC_COUNT;
    uint32_t toc_end = LC_TOC_OFFSET + 4u + LC_TOC_ENTRY_SIZE * count; /* <= 0x6804 */
    if (toc_end > img_size)
        return LC_ERR_TOC_TRUNCATED;
    SET(toc_count, count);
    SET(data_base, toc_end);

    for (uint32_t i = 0; i < count; i++) {
        lc_toc_entry e;
        read_entry(img, i, &e);
        if (out != NULL)
            out->entries[i] = e;
        uint64_t start = (uint64_t)toc_end + e.off;
        uint64_t end = start + e.size;
        if (end > img_size) {
            SET(bad_entry, i);
            return LC_ERR_ENTRY_RANGE;
        }
        if (is_picture(e.id)) {
            if (e.a != 8u) {
                SET(bad_entry, i);
                return LC_ERR_PICTURE_DEPTH;
            }
            if (e.b < 1u || e.b > LC_PICTURE_MAX_DIM || e.c < 1u || e.c > LC_PICTURE_MAX_DIM) {
                SET(bad_entry, i);
                return LC_ERR_PICTURE_DIM;
            }
            if ((uint64_t)e.size != (uint64_t)LC_PALETTE_SIZE + (uint64_t)e.b * e.c) {
                SET(bad_entry, i);
                return LC_ERR_PICTURE_SIZE;
            }
        }
    }

    /* Pairwise: unique ids and no shared bytes. N <= 256, so O(N^2) is fine. */
    for (uint32_t i = 0; i < count; i++) {
        lc_toc_entry ei;
        read_entry(img, i, &ei);
        uint64_t si = (uint64_t)toc_end + ei.off, endi = si + ei.size;
        for (uint32_t j = i + 1u; j < count; j++) {
            lc_toc_entry ej;
            read_entry(img, j, &ej);
            if (ei.id == ej.id) {
                SET(bad_entry, j);
                return LC_ERR_ENTRY_DUP_ID;
            }
            uint64_t sj = (uint64_t)toc_end + ej.off, endj = sj + ej.size;
            if (ei.size != 0u && ej.size != 0u && si < endj && sj < endi) {
                SET(bad_entry, j);
                return LC_ERR_ENTRY_OVERLAP;
            }
        }
    }
    return LC_OK;
#undef SET
}

/* ------------------------------------------------------------------------ */
/* 2) Check against the original                                             */
/* ------------------------------------------------------------------------ */

static bool is_crc_slot_byte(uint32_t off, uint32_t nblocks)
{
    if (off >= LC_BLOCK0_CRC_OFF && off < LC_BLOCK0_CRC_OFF + 4u)
        return true;
    /* Slots of blocks 1..min(4, nblocks-1). */
    uint32_t low_blocks = nblocks - 1u < 4u ? nblocks - 1u : 4u;
    if (off >= 4u && off < 4u + 4u * low_blocks)
        return true;
    /* Slots of blocks 5..nblocks-1 start at 0x1000. */
    if (nblocks > 5u && off >= 0x1000u && off < 0x1000u + 4u * (nblocks - 5u))
        return true;
    return false;
}

/* Returns the index of the first differing byte in [from, to), or `to`. */
static uint32_t first_diff(const uint8_t *x, const uint8_t *y, uint32_t from, uint32_t to)
{
    for (uint32_t i = from; i < to; i++)
        if (x[i] != y[i])
            return i;
    return to;
}

lc_err lc_check_against_original(const uint8_t *orig, size_t orig_size,
                                 const uint8_t *new_data, size_t new_size,
                                 lc_diff *out)
{
    return lc_check_against_original_ex(orig, orig_size, new_data, new_size, 0u, out);
}

lc_err lc_check_against_original_ex(const uint8_t *orig, size_t orig_size,
                                    const uint8_t *new_data, size_t new_size,
                                    unsigned flags, lc_diff *out)
{
    lc_diff scratch;
    lc_diff *d = out != NULL ? out : &scratch;
    memset(d, 0, out != NULL ? sizeof *d : offsetof(lc_diff, changed_ids));
    d->first_bad_offset = UINT32_MAX;

    if (orig == NULL || new_data == NULL)
        return LC_ERR_NULL_ARG;

    lc_err e = lc_check_file(orig, orig_size, NULL);
    if (e != LC_OK) {
        d->file_err = e;
        return LC_ERR_ORIGINAL_INVALID;
    }
    e = lc_check_file(new_data, new_size, NULL);
    if (e != LC_OK) {
        d->file_err = e;
        return LC_ERR_NEW_INVALID;
    }
    if (orig_size != new_size)
        return LC_ERR_DIFF_SIZE;
    if (memcmp(orig, new_data, LC_HEADER_SIZE) != 0)
        return LC_ERR_DIFF_HEADER;

    /* Both files are valid and the same size, so these reads are in range. */
    const uint8_t *io = orig + LC_HEADER_SIZE;
    const uint8_t *in = new_data + LC_HEADER_SIZE;
    const uint32_t img_size = (uint32_t)(orig_size - LC_HEADER_SIZE);
    const uint32_t nblocks = (uint32_t)(((uint64_t)img_size + LC_BLOCK_SIZE - 1u) / LC_BLOCK_SIZE);
    const uint32_t count = rd_le32(io + LC_TOC_OFFSET);
    const uint32_t toc_end = LC_TOC_OFFSET + 4u + LC_TOC_ENTRY_SIZE * count;

    if (memcmp(io + LC_TOC_OFFSET, in + LC_TOC_OFFSET, toc_end - LC_TOC_OFFSET) != 0) {
        d->first_bad_offset = first_diff(io, in, LC_TOC_OFFSET, toc_end);
        return LC_ERR_DIFF_TOC;
    }

    /* Everything before the TOC: only CRC slot bytes may differ. */
    for (uint32_t i = 0; i < LC_TOC_OFFSET; i++) {
        if (io[i] != in[i] && !is_crc_slot_byte(i, nblocks)) {
            d->first_bad_offset = i;
            return LC_ERR_DIFF_OUTSIDE;
        }
    }

    /* Entries, in TOC order. Entries are identical in both files. */
    for (uint32_t i = 0; i < count; i++) {
        lc_toc_entry en;
        read_entry(io, i, &en);
        uint32_t s = toc_end + en.off;      /* in range: checked by lc_check_file */
        uint32_t end = s + en.size;
        if (is_picture(en.id)) {
            uint32_t pal_end = s + LC_PALETTE_SIZE;
            uint32_t p = first_diff(io, in, s, pal_end);
            if (p != pal_end && !(flags & LC_CMP_PALETTE)) {
                d->first_bad_offset = p;
                d->bad_entry_id = en.id;
                return LC_ERR_DIFF_PALETTE;
            }
            if (p != pal_end || memcmp(io + pal_end, in + pal_end, end - pal_end) != 0)
                d->changed_ids[d->changed_count++] = en.id;
        } else {
            uint32_t p = first_diff(io, in, s, end);
            if (p != end) {
                d->first_bad_offset = p;
                d->bad_entry_id = en.id;
                return LC_ERR_DIFF_ENTRY;
            }
        }
    }

    /*
     * Bytes after the TOC that belong to no entry must be identical. Walk the
     * entries in start order (selection by repeated minimum, no allocation).
     */
    uint32_t pos = toc_end;
    uint64_t last_start = 0;
    bool have_last = false;
    for (;;) {
        /* Find the entry with the smallest start strictly after the last one
         * picked (ties broken by index, zero-size entries skipped). */
        uint32_t best = UINT32_MAX;
        uint64_t best_start = 0;
        for (uint32_t i = 0; i < count; i++) {
            lc_toc_entry en;
            read_entry(io, i, &en);
            if (en.size == 0u)
                continue;
            uint64_t s = (uint64_t)toc_end + en.off;
            if (have_last && s <= last_start)
                continue;
            if (best == UINT32_MAX || s < best_start) {
                best = i;
                best_start = s;
            }
        }
        if (best == UINT32_MAX)
            break;
        lc_toc_entry en;
        read_entry(io, best, &en);
        uint32_t s = (uint32_t)best_start;
        uint32_t p = first_diff(io, in, pos, s);   /* pos <= s: entries do not overlap */
        if (p != s) {
            d->first_bad_offset = p;
            return LC_ERR_DIFF_OUTSIDE;
        }
        pos = s + en.size;
        last_start = best_start;
        have_last = true;
    }
    {
        uint32_t p = first_diff(io, in, pos, img_size);
        if (p != img_size) {
            d->first_bad_offset = p;
            return LC_ERR_DIFF_OUTSIDE;
        }
    }
    return LC_OK;
}

/* ------------------------------------------------------------------------ */
/* 3) Allow list                                                             */
/* ------------------------------------------------------------------------ */

int lc_allowlist_find(const lc_allow_entry *list, size_t count,
                      const uint8_t *data, size_t size)
{
    if (list == NULL || count == 0 || data == NULL || count > (size_t)INT32_MAX)
        return -1;
    uint8_t digest[32];
    lc_sha256(data, size, digest);
    for (size_t i = 0; i < count; i++) {
        if (memcmp(list[i].sha256, digest, sizeof digest) == 0)
            return (int)i;
    }
    return -1;
}

/* ------------------------------------------------------------------------ */
/* 4) Write sequence                                                         */
/* ------------------------------------------------------------------------ */

#define LC_MIN_BATTERY 4u
#define LC_MAX_BATTERY 6u

static const char MSG_NOT_STARTED[] =
    "쓰기 전에 멈췄습니다. 패드는 쓰기 전 화면 그대로입니다.";
static const char MSG_DRY_RUN[] =
    "점검만 했습니다. 패드에는 아무것도 쓰지 않았습니다.";
static const char MSG_ABORTED[] =
    "쓰기를 중단했습니다. 패드는 쓰기 전 화면 그대로입니다.";
static const char MSG_ABORTED_NO_RESTORE[] =
    "쓰기를 중단했습니다. 패드는 쓰기 전 화면 그대로지만 평소 상태로 되돌리지 못했습니다.";
static const char MSG_SUCCESS[] =
    "새 언어 그림을 적용했습니다.";
static const char MSG_SUCCESS_NO_RESTORE[] =
    "새 언어 그림을 적용했지만 패드를 평소 상태로 되돌리지 못했습니다.";
static const char MSG_UNKNOWN[] =
    "결과를 알 수 없습니다. 다시 쓰지 말고 패드 상태를 확인해 주세요.";
static const char MSG_UNKNOWN_NO_RESTORE[] =
    "결과를 알 수 없고 패드를 평소 상태로 되돌리지 못했습니다. 다시 쓰지 마세요.";

static void lc_log(const lc_ops *ops, const char *msg)
{
    if (ops->log != NULL)
        ops->log(ops->ctx, msg);
}

static bool ops_valid(const lc_ops *o)
{
    return o != NULL && o->read_pad != NULL && o->load_staged != NULL &&
           o->set_pad_state != NULL && o->begin_update != NULL &&
           o->poll_update != NULL && o->activate != NULL &&
           o->abort_update != NULL && o->now_ms != NULL && o->sleep_ms != NULL;
}

static bool req_valid(const lc_request *r)
{
    return r != NULL && r->allow != NULL && r->allow_count > 0 &&
           r->buf != NULL && r->buf_cap >= LC_HEADER_SIZE &&
           r->transfer_timeout_ms > 0 && r->poll_interval_ms > 0 &&
           r->restore_timeout_ms > 0;
}

/* Elapsed time with unsigned wrap; a clock going backwards reads as "very
 * late", which ends waits early (the safe direction). */
static uint64_t elapsed_ms(const lc_ops *o, uint64_t start)
{
    return o->now_ms(o->ctx) - start;
}

/* Upper bound on loop iterations, so a stuck clock cannot hang the loop. */
static uint64_t iteration_cap(uint32_t timeout_ms, uint32_t interval_ms)
{
    return (uint64_t)timeout_ms / interval_ms * 4u + 8u;
}

static void restore_normal(const lc_ops *o, const lc_request *r, lc_report *rep)
{
    const uint64_t start = o->now_ms(o->ctx);
    const uint64_t cap = iteration_cap(r->restore_timeout_ms, r->poll_interval_ms);
    for (uint64_t i = 0;; i++) {
        rep->restore_attempts++;
        int32_t rc = o->set_pad_state(o->ctx, LC_PAD_NORMAL);
        if (rc == 0) {
            rep->restored_normal = true;
            lc_log(o, "pad back in normal state");
            return;
        }
        rep->restore_code = rc;
        if (elapsed_ms(o, start) >= r->restore_timeout_ms || i + 1u >= cap) {
            lc_log(o, "giving up restoring normal pad state");
            return;
        }
        o->sleep_ms(o->ctx, r->poll_interval_ms);
    }
}

static void do_abort(const lc_ops *o, lc_report *rep)
{
    if (rep->abort_called)
        return;
    rep->abort_called = true;
    rep->abort_code = o->abort_update(o->ctx);
    lc_log(o, "transfer aborted, not activating");
}

static void stop(lc_report *rep, lc_reason reason, int32_t code)
{
    rep->reason = reason;
    if (rep->code == 0)
        rep->code = code;
}

static const char *pick_message(const lc_report *rep)
{
    switch (rep->outcome) {
    case LC_OUT_NOT_STARTED: return MSG_NOT_STARTED;
    case LC_OUT_DRY_RUN_OK: return MSG_DRY_RUN;
    case LC_OUT_ABORTED: return rep->restored_normal ? MSG_ABORTED : MSG_ABORTED_NO_RESTORE;
    case LC_OUT_SUCCESS: return rep->restored_normal ? MSG_SUCCESS : MSG_SUCCESS_NO_RESTORE;
    case LC_OUT_UNKNOWN: return rep->restored_normal ? MSG_UNKNOWN : MSG_UNKNOWN_NO_RESTORE;
    }
    return MSG_UNKNOWN_NO_RESTORE;
}

lc_outcome lc_run(const lc_ops *ops, const lc_request *req, lc_report *rep)
{
    if (rep == NULL)
        return LC_OUT_NOT_STARTED;
    memset(rep, 0, sizeof *rep);
    rep->outcome = LC_OUT_NOT_STARTED;
    rep->stage = LC_STAGE_ARGS;
    rep->allow_index = -1;
    rep->file_err = LC_OK;

    int32_t rc;
    size_t staged_size = 0;

    if (!ops_valid(ops) || !req_valid(req)) {
        stop(rep, LC_R_BAD_ARGS, 0);
        rep->message_ko = MSG_NOT_STARTED;
        return rep->outcome;
    }

    /* (1) Read the pad and check the preconditions. */
    rep->stage = LC_STAGE_READ_STATE;
    rc = ops->read_pad(ops->ctx, &rep->before);
    if (rc != 0) {
        stop(rep, LC_R_READ_FAILED, rc);
        goto finish;
    }
    rep->have_before = true;

    rep->stage = LC_STAGE_PRECHECK;
    if (rep->before.battery > LC_MAX_BATTERY) {
        stop(rep, LC_R_BAD_BATTERY_VALUE, 0);
        goto finish;
    }
    if (rep->before.version != req->file_version) {
        stop(rep, LC_R_VERSION_MISMATCH, 0);
        goto finish;
    }
    if (rep->before.battery < LC_MIN_BATTERY) {
        stop(rep, LC_R_BATTERY_LOW, 0);
        goto finish;
    }
    if (!rep->before.charger) {
        stop(rep, LC_R_NO_CHARGER, 0);
        goto finish;
    }
    if (!req->confirmed) {
        stop(rep, LC_R_NOT_CONFIRMED, 0);
        goto finish;
    }

    /* (2) Re-read the staged file and verify exactly those bytes. */
    rep->stage = LC_STAGE_VERIFY_STAGED;
    rc = ops->load_staged(ops->ctx, req->buf, req->buf_cap, &staged_size);
    if (rc != 0) {
        stop(rep, LC_R_LOAD_FAILED, rc);
        goto finish;
    }
    if (staged_size == 0 || staged_size > req->buf_cap) {
        stop(rep, LC_R_LOAD_BAD_SIZE, 0);
        goto finish;
    }
    rep->allow_index = lc_allowlist_find(req->allow, req->allow_count, req->buf, staged_size);
    if (rep->allow_index < 0) {
        stop(rep, LC_R_NOT_ALLOWED, 0);
        goto finish;
    }
    rep->file_err = lc_check_file(req->buf, staged_size, NULL);
    if (rep->file_err != LC_OK) {
        stop(rep, LC_R_FILE_INVALID, 0);
        goto finish;
    }
    if (rd_be16(req->buf + 1) != req->file_version) {
        stop(rep, LC_R_FILE_VERSION_MISMATCH, 0);
        goto finish;
    }
    if (req->dry_run) {
        rep->outcome = LC_OUT_DRY_RUN_OK;
        lc_log(ops, "dry run: all checks passed, pad untouched");
        goto finish;
    }

    /* (3) Put the pad into update state and start the transfer. From here on
     * the pad has been touched: outcome is at least ABORTED. */
    rep->outcome = LC_OUT_ABORTED;
    rep->stage = LC_STAGE_ENTER_UPDATE;
    rep->entered_update = true;
    rc = ops->set_pad_state(ops->ctx, LC_PAD_UPDATE);
    if (rc != 0) {
        stop(rep, LC_R_ENTER_FAILED, rc);
        goto cleanup;
    }

    rep->stage = LC_STAGE_BEGIN;
    rep->begin_called = true;
    rc = ops->begin_update(ops->ctx, req->buf, staged_size);
    if (rc != 0) {
        stop(rep, LC_R_BEGIN_FAILED, rc);
        do_abort(ops, rep);
        goto cleanup;
    }

    /* (4) Wait for the transfer within the time limit. */
    rep->stage = LC_STAGE_TRANSFER;
    {
        const uint64_t start = ops->now_ms(ops->ctx);
        const uint64_t cap = iteration_cap(req->transfer_timeout_ms, req->poll_interval_ms);
        for (uint64_t i = 0;; i++) {
            int32_t code = 0;
            lc_poll_status st = ops->poll_update(ops->ctx, &code);
            if (st == LC_POLL_DONE)
                break;
            if (st == LC_POLL_DISCONNECTED) {
                stop(rep, LC_R_DISCONNECTED, code);
                do_abort(ops, rep);
                goto cleanup;
            }
            if (st != LC_POLL_BUSY) {   /* FAILED or an unknown value */
                stop(rep, LC_R_TRANSFER_FAILED, code);
                do_abort(ops, rep);
                goto cleanup;
            }
            if (elapsed_ms(ops, start) >= req->transfer_timeout_ms || i + 1u >= cap) {
                stop(rep, LC_R_TIMEOUT, 0);
                do_abort(ops, rep);
                goto cleanup;
            }
            ops->sleep_ms(ops->ctx, req->poll_interval_ms);
        }
    }
    rep->transfer_confirmed = true;

    /* (5) Right before activation: still connected, same language and bank. */
    rep->stage = LC_STAGE_RECHECK;
    {
        lc_pad_state now;
        memset(&now, 0, sizeof now);
        rc = ops->read_pad(ops->ctx, &now);
        if (rc != 0) {
            stop(rep, LC_R_RECHECK_READ_FAILED, rc);
            do_abort(ops, rep);
            goto cleanup;
        }
        if (now.lang != rep->before.lang || now.bank != rep->before.bank) {
            stop(rep, LC_R_STATE_CHANGED, 0);
            do_abort(ops, rep);
            goto cleanup;
        }
    }

    /* (6) Activate, exactly once. Any failure from here on is "unknown". */
    rep->stage = LC_STAGE_ACTIVATE;
    rep->activate_called = true;
    rep->outcome = LC_OUT_UNKNOWN;
    rc = ops->activate(ops->ctx);
    if (rc != 0) {
        stop(rep, LC_R_ACTIVATE_FAILED, rc);
        lc_log(ops, "activate failed: result unknown");
    }

    /* (7) Read the pad back for the report. */
    if (rep->reason == LC_R_NONE)
        rep->stage = LC_STAGE_FINAL_READ;
    rc = ops->read_pad(ops->ctx, &rep->after);
    if (rc == 0) {
        rep->have_after = true;
    } else {
        memset(&rep->after, 0, sizeof rep->after);
        if (rep->reason == LC_R_NONE)
            stop(rep, LC_R_FINAL_READ_FAILED, rc);
    }
    if (rep->reason == LC_R_NONE) {
        rep->outcome = LC_OUT_SUCCESS;
        rep->stage = LC_STAGE_DONE;
    }

cleanup:
    if (rep->entered_update)
        restore_normal(ops, req, rep);
finish:
    rep->message_ko = pick_message(rep);
    return rep->outcome;
}
