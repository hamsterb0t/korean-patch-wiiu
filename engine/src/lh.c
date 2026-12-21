/* Nintendo "LH" compression (type byte 0x40), as in the Nintendo TVii layout archives *.arc.lh.
 * The format and both directions follow tools/lh.py; kp_lh_compress gives the very same bytes as
 * lh.compress() (the package builder relies on it: a KDF2 GROUP lh is rebuilt here and checked by sha1).
 *
 *   header  u32 LE = 0x40 | plain_size << 8
 *   tree A  literal/length symbols, 9-bit nodes: u16 LE n, the table takes (n + 1) * 4 bytes counting those 2
 *   tree B  distance-bit-count symbols, 5-bit nodes: u8 n, (n + 1) * 4 bytes counting that byte
 *   stream  Huffman codes, MSB first; the file is zero-padded to a multiple of 4 bytes
 * Inner node (width w): bit w-1 left child is a leaf, bit w-2 right child is a leaf, low bits offset;
 * children of node i are (i & ~1) + 2 * offset + 2 (+0 left, +1 right). Symbol < 0x100 literal, else a copy of
 * (sym - 0x100 + 3) bytes; tree B gives n: distance d = n (n < 2) or (1 << (n-1)) | next n-1 bits; the copy
 * starts d + 1 bytes back. */
#include <stdlib.h>
#include <string.h>
#include "kp_internal.h"

#define LH_MAGIC 0x40u
#define A_BITS 9
#define B_BITS 5
#define MIN_LEN 3u
#define MAX_LEN (0xFFu + 3u)
#define WINDOW 32767u        /* (1 << 15) - 1 */
#define CHAIN 24
#define NSYM_A 512
#define NSYM_B 32

/* ------------------------------------------------------------------ decode */
typedef struct { const uint8_t *d; size_t n, bitpos; } bitrd;

static int rd_bits(bitrd *r, unsigned k, uint32_t *v)
{
    uint32_t x = 0;
    while (k--) {
        size_t byte = r->bitpos >> 3;
        if (byte >= r->n) return KP_E_FORMAT;
        x = (x << 1) | ((r->d[byte] >> (7 - (r->bitpos & 7))) & 1u);
        r->bitpos++;
    }
    *v = x;
    return KP_OK;
}

typedef struct { uint16_t *tab; size_t len; unsigned w; } lhtree;

static int rd_table(const uint8_t *d, size_t n, size_t pos, unsigned w, unsigned size_bytes, lhtree *t, size_t *end)
{
    size_t cnt, nent, i;
    bitrd r;
    if (n < pos + size_bytes) return KP_E_FORMAT;
    cnt = size_bytes == 2 ? (size_t)(d[pos] | d[pos + 1] << 8) : d[pos];
    *end = pos + (cnt + 1) * 4;
    if (*end > n) return KP_E_FORMAT;
    nent = (*end - pos - size_bytes) * 8 / w;
    t->tab = (uint16_t *)malloc((nent + 1) * sizeof(uint16_t));
    if (!t->tab) return KP_E_NOMEM;
    t->tab[0] = 0;
    r.d = d; r.n = *end; r.bitpos = (pos + size_bytes) * 8;
    for (i = 1; i <= nent; i++) {
        uint32_t v;
        if (rd_bits(&r, w, &v) != KP_OK) { free(t->tab); return KP_E_FORMAT; }
        t->tab[i] = (uint16_t)v;
    }
    t->len = nent + 1;
    t->w = w;
    return KP_OK;
}

static int rd_sym(bitrd *r, const lhtree *t, uint32_t *sym)
{
    size_t i = 1;
    unsigned depth;
    uint32_t om = (1u << (t->w - 2)) - 1, lf = 1u << (t->w - 1), rf = 1u << (t->w - 2);
    if (t->len < 2) return KP_E_FORMAT;
    for (depth = 0; depth < 64; depth++) {
        uint32_t b, node = t->tab[i];
        size_t c;
        if (rd_bits(r, 1, &b) != KP_OK) return KP_E_FORMAT;
        c = (i & ~(size_t)1) + ((size_t)(node & om) << 1) + 2 + b;
        if (c >= t->len) return KP_E_FORMAT;
        if (node & (b ? rf : lf)) { *sym = t->tab[c]; return KP_OK; }
        i = c;
    }
    return KP_E_FORMAT;
}

int kp_lh_decompress(const uint8_t *in, size_t in_len, kp_buf *out)
{
    size_t size, pa, pb, olen = 0;
    lhtree ta = {0}, tb = {0};
    bitrd r;
    uint8_t *o = NULL;
    int rc = KP_E_FORMAT;
    kp_buf_init(out);
    if (!in || in_len < 8 || in[0] != LH_MAGIC) return KP_E_FORMAT;
    size = (size_t)in[1] | (size_t)in[2] << 8 | (size_t)in[3] << 16;
    if (size == 0) return KP_E_FORMAT;
    if (size > KP_MAX_SIZE) return KP_E_RANGE;
    if ((rc = rd_table(in, in_len, 4, A_BITS, 2, &ta, &pa)) != KP_OK) return rc;
    if ((rc = rd_table(in, in_len, pa, B_BITS, 1, &tb, &pb)) != KP_OK) { free(ta.tab); return rc; }
    rc = KP_E_FORMAT;
    o = (uint8_t *)malloc(size);
    if (!o) { rc = KP_E_NOMEM; goto done; }
    r.d = in; r.n = in_len; r.bitpos = pb * 8;
    while (olen < size) {
        uint32_t s, nb, extra, dist;
        size_t ln, src, j;
        if (rd_sym(&r, &ta, &s) != KP_OK) goto done;
        if (s < 0x100) { o[olen++] = (uint8_t)s; continue; }
        ln = s - 0x100 + MIN_LEN;
        if (rd_sym(&r, &tb, &nb) != KP_OK) goto done;
        if (nb < 2) dist = nb;
        else {
            if (nb - 1 > 30 || rd_bits(&r, nb - 1, &extra) != KP_OK) goto done;
            dist = (1u << (nb - 1)) | extra;
        }
        if ((size_t)dist + 1 > olen) goto done;      /* copy before the start */
        if (ln > size - olen) goto done;            /* copy runs past the plain size */
        src = olen - dist - 1;
        for (j = 0; j < ln; j++) o[olen + j] = o[src + j];
        olen += ln;
    }
    out->data = o; out->size = size; out->cap = size;
    o = NULL;
    rc = KP_OK;
done:
    free(o);
    free(ta.tab);
    free(tb.tab);
    return rc;
}

/* ------------------------------------------------------------------ encode (same bytes as lh.compress) */
typedef struct { uint8_t *d; size_t n, cap; uint64_t acc; unsigned nacc; } bitwr;

static int wr_bit(bitwr *w, unsigned b)
{
    w->acc = (w->acc << 1) | (b & 1u);
    if (++w->nacc == 8) {
        if (w->n == w->cap) {
            size_t nc = w->cap ? w->cap * 2 : 4096;
            uint8_t *nd = (uint8_t *)realloc(w->d, nc);
            if (!nd) return KP_E_NOMEM;
            w->d = nd; w->cap = nc;
        }
        w->d[w->n++] = (uint8_t)w->acc;
        w->acc = 0; w->nacc = 0;
    }
    return KP_OK;
}

static int wr_bits(bitwr *w, uint32_t v, unsigned k)
{
    while (k--) if (wr_bit(w, (v >> k) & 1u) != KP_OK) return KP_E_NOMEM;
    return KP_OK;
}

static int wr_flush(bitwr *w)
{
    while (w->nacc) if (wr_bit(w, 0) != KP_OK) return KP_E_NOMEM;
    return KP_OK;
}

/* a tree: node ids < NSYM are leaves (the symbol), id >= NSYM is inner node id - NSYM */
#define TMAX 1024
typedef struct {
    int nsym;
    int left[TMAX], right[TMAX];      /* inner nodes */
    int ninner;
    int root;
    int parent[2 * TMAX], side[2 * TMAX];
} tree_t;

static int t_inner(tree_t *t, int a, int b)
{
    int id = t->ninner++;
    t->left[id] = a; t->right[id] = b;
    return t->nsym + id;
}

/* Huffman tree as _huff_tree(): heap items (freq, key, node), keys: rank of the symbol, 1 << 20 for the
 * added leaf, 1 << 21 + k for merged nodes (all distinct, so any min selection gives the same tree) */
static void huff_tree(tree_t *t, const uint32_t *freq, int nsym)
{
    uint64_t f[TMAX]; uint32_t key[TMAX]; int node[TMAX];
    int n = 0, s, k = 0;
    uint32_t seq = 1u << 21;
    t->nsym = nsym; t->ninner = 0;
    for (s = 0; s < nsym; s++)
        if (freq[s]) { f[n] = freq[s]; key[n] = (uint32_t)k; node[n] = s; n++; k++; }
    if (n == 1) { f[1] = 0; key[1] = 1u << 20; node[1] = node[0] ? 0 : 1; n = 2; }
    while (n > 1) {
        uint64_t pf[2]; int pn[2], q, j;
        for (q = 0; q < 2; q++) {           /* heappop: smallest (freq, key) */
            int best = 0;
            for (j = 1; j < n; j++)
                if (f[j] < f[best] || (f[j] == f[best] && key[j] < key[best])) best = j;
            pf[q] = f[best]; pn[q] = node[best];
            n--;
            f[best] = f[n]; key[best] = key[n]; node[best] = node[n];
        }
        f[n] = pf[0] + pf[1]; key[n] = seq++; node[n] = t_inner(t, pn[0], pn[1]);
        n++;
    }
    t->root = node[0];
}

/* comb fallback as _chain_tree(): symbols by falling count, ties in first-seen order */
static void chain_tree(tree_t *t, const uint32_t *freq, const int *order, int norder, int nsym)
{
    int syms[TMAX], n = 0, i, j, cur;
    t->nsym = nsym; t->ninner = 0;
    for (i = 0; i < norder; i++) if (freq[order[i]]) syms[n++] = order[i];
    /* stable sort by -freq (insertion sort keeps equal counts in order) */
    for (i = 1; i < n; i++) {
        int v = syms[i];
        for (j = i - 1; j >= 0 && freq[syms[j]] < freq[v]; j--) syms[j + 1] = syms[j];
        syms[j + 1] = v;
    }
    if (n == 0) syms[n++] = 0;
    if (n == 1) { syms[1] = syms[0] ? 0 : 1; n = 2; }
    cur = syms[n - 1];
    for (i = n - 2; i >= 0; i--) cur = t_inner(t, syms[i], cur);
    t->root = cur;
}

/* _layout(): -> table length (entries 1..len-1 valid) or 0 when earliest-deadline placement does not fit */
static size_t layout(const tree_t *t, unsigned w, uint16_t *tab)
{
    long maxoff = (1L << (w - 2)) - 1;
    uint32_t lf = 1u << (w - 1), rf = 1u << (w - 2);
    long hdl[TMAX], hidx[TMAX]; int hnode[TMAX];
    int hn = 0;
    long k = 1;
    size_t len = 2;
    if (t->root < t->nsym) return 0;
    hdl[0] = (1 >> 1) + 1 + maxoff; hidx[0] = 1; hnode[0] = t->root; hn = 1;
    while (hn) {
        int best = 0, j, c;
        long dl, idx;
        int node, kids[2];
        uint32_t v;
        for (j = 1; j < hn; j++)
            if (hdl[j] < hdl[best] || (hdl[j] == hdl[best] && hidx[j] < hidx[best])) best = j;
        dl = hdl[best]; idx = hidx[best]; node = hnode[best];
        hn--; hdl[best] = hdl[hn]; hidx[best] = hidx[hn]; hnode[best] = hnode[hn];
        if (k > dl) return 0;
        len = (size_t)(2 * k + 2);
        if (len > 2 * TMAX) return 0;
        v = (uint32_t)(k - (idx >> 1) - 1);
        kids[0] = t->left[node - t->nsym]; kids[1] = t->right[node - t->nsym];
        for (c = 0; c < 2; c++) {
            long ci = 2 * k + c;
            if (kids[c] >= t->nsym) {
                hdl[hn] = k + 1 + maxoff; hidx[hn] = ci; hnode[hn] = kids[c]; hn++;
            } else {
                tab[ci] = (uint16_t)kids[c];
                v |= c ? rf : lf;
            }
        }
        tab[idx] = (uint16_t)v;
        k++;
    }
    return len;
}

static void set_parents(tree_t *t)
{
    int i;
    for (i = 0; i < 2 * TMAX; i++) t->parent[i] = -1;
    for (i = 0; i < t->ninner; i++) {
        int id = t->nsym + i;
        t->parent[t->left[i]] = id; t->side[t->left[i]] = 0;
        t->parent[t->right[i]] = id; t->side[t->right[i]] = 1;
    }
}

/* the Huffman code of a symbol, root first (it may be longer than 64 bits for a comb) */
static int wr_code(bitwr *w, const tree_t *t, int sym)
{
    uint8_t bits[TMAX];
    int n = 0, x = sym;
    while (t->parent[x] >= 0 && n < TMAX) { bits[n++] = (uint8_t)t->side[x]; x = t->parent[x]; }
    while (n--) if (wr_bit(w, bits[n]) != KP_OK) return KP_E_NOMEM;
    return KP_OK;
}

static int tree_bytes(tree_t *t, const uint32_t *freq, const int *order, int norder, int nsym, unsigned w,
                      unsigned size_bytes, kp_buf *out)
{
    static uint16_t tab[2 * TMAX + 2];
    size_t len = layout(t, w, tab), i, total, cnt, body;
    bitwr bw = {0};
    if (!len) {
        chain_tree(t, freq, order, norder, nsym);
        len = layout(t, w, tab);
        if (!len) return KP_E_FORMAT;
    }
    set_parents(t);
    for (i = 1; i < len; i++) if (wr_bits(&bw, tab[i], w) != KP_OK) { free(bw.d); return KP_E_NOMEM; }
    if (wr_flush(&bw) != KP_OK) { free(bw.d); return KP_E_NOMEM; }
    body = bw.n;
    total = (size_bytes + body + 3) / 4 * 4;
    cnt = total / 4 - 1;
    if (cnt >= ((size_t)1 << (8 * size_bytes))) { free(bw.d); return KP_E_FORMAT; }
    if (kp_buf_reserve(out, out->size + total) != KP_OK) { free(bw.d); return KP_E_NOMEM; }
    out->data[out->size++] = (uint8_t)cnt;
    if (size_bytes == 2) out->data[out->size++] = (uint8_t)(cnt >> 8);
    if (body) memcpy(out->data + out->size, bw.d, body);
    out->size += body;
    for (i = size_bytes + body; i < total; i++) out->data[out->size++] = 0;
    free(bw.d);
    return KP_OK;
}

static unsigned bit_length(uint32_t v)
{
    unsigned n = 0;
    while (v) { n++; v >>= 1; }
    return n;
}

#define HB 18
int kp_lh_compress(const uint8_t *in, size_t in_len, kp_buf *out)
{
    int32_t *prev = NULL, *hchain = NULL, *head = NULL;
    uint32_t *tok = NULL;             /* per token: length << 16 | (dist - 1), or 0x8000_0000 | literal */
    size_t ntok = 0, i, j;
    uint32_t fa[NSYM_A], fb[NSYM_B];
    int oa[NSYM_A], ob[NSYM_B], noa = 0, nob = 0;
    static tree_t A, B;
    bitwr bw = {0};
    int rc = KP_E_NOMEM;
    kp_buf_init(out);
    if (!in || in_len == 0 || in_len >= ((size_t)1 << 24)) return KP_E_ARG;
    prev = (int32_t *)malloc(in_len * sizeof(int32_t));
    hchain = (int32_t *)malloc(in_len * sizeof(int32_t));
    head = (int32_t *)malloc(((size_t)1 << HB) * sizeof(int32_t));
    tok = (uint32_t *)malloc(in_len * sizeof(uint32_t));
    if (!prev || !hchain || !head || !tok) goto done;
    /* prev[j] = the previous position with the same 3 bytes (exact, as the dict in _lz) */
    memset(head, 0xFF, ((size_t)1 << HB) * sizeof(int32_t));
    for (j = 0; j < in_len; j++) prev[j] = -1;
    for (j = 0; j + 2 < in_len; j++) {
        uint32_t key = (uint32_t)in[j] << 16 | (uint32_t)in[j + 1] << 8 | in[j + 2];
        uint32_t h = (key * 2654435761u) >> (32 - HB);
        int32_t c = head[h];
        while (c >= 0 && !(in[c] == in[j] && in[c + 1] == in[j + 1] && in[c + 2] == in[j + 2])) c = hchain[c];
        prev[j] = c;
        hchain[j] = head[h];
        head[h] = (int32_t)j;
    }
    free(hchain); hchain = NULL;
    free(head); head = NULL;
    /* greedy LZ77 as _lz() */
    i = 0;
    while (i < in_len) {
        size_t best_l = 0, best_d = 0;
        if (i + MIN_LEN <= in_len) {
            int32_t c = prev[i];
            int tries = CHAIN;
            size_t maxl = in_len - i < MAX_LEN ? in_len - i : MAX_LEN;
            while (c >= 0 && tries && i - (size_t)c <= WINDOW) {
                tries--;
                if (best_l < maxl && in[c + best_l] == in[i + best_l]) {
                    size_t ln = 0;
                    while (ln < maxl && in[c + ln] == in[i + ln]) ln++;
                    if (ln > best_l) {
                        best_l = ln; best_d = i - (size_t)c;
                        if (ln == maxl) break;
                    }
                }
                c = prev[c];
            }
        }
        if (best_l >= MIN_LEN) { tok[ntok++] = (uint32_t)(best_l << 16 | (best_d - 1)); i += best_l; }
        else { tok[ntok++] = 0x80000000u | in[i]; i++; }
    }
    free(prev); prev = NULL;
    /* counts, and first-seen order (dict insertion order in lh.py, used by the comb fallback) */
    memset(fa, 0, sizeof fa); memset(fb, 0, sizeof fb);
    for (j = 0; j < ntok; j++) {
        uint32_t t = tok[j];
        unsigned sa, nb;
        if (t & 0x80000000u) sa = t & 0xFF;
        else {
            sa = (t >> 16) - MIN_LEN + 0x100;
            nb = bit_length(t & 0xFFFF);
            if (!fb[nb]) ob[nob++] = (int)nb;
            fb[nb]++;
        }
        if (!fa[sa]) oa[noa++] = (int)sa;
        fa[sa]++;
    }
    if (!nob) { fb[0] = 1; ob[nob++] = 0; }
    /* header, trees */
    rc = KP_E_NOMEM;
    if (kp_buf_reserve(out, 4) != KP_OK) goto done;
    out->data[0] = LH_MAGIC;
    out->data[1] = (uint8_t)in_len; out->data[2] = (uint8_t)(in_len >> 8); out->data[3] = (uint8_t)(in_len >> 16);
    out->size = 4;
    huff_tree(&A, fa, NSYM_A);
    if ((rc = tree_bytes(&A, fa, oa, noa, NSYM_A, A_BITS, 2, out)) != KP_OK) goto done;
    huff_tree(&B, fb, NSYM_B);
    if ((rc = tree_bytes(&B, fb, ob, nob, NSYM_B, B_BITS, 1, out)) != KP_OK) goto done;
    /* body */
    rc = KP_E_NOMEM;
    for (j = 0; j < ntok; j++) {
        uint32_t t = tok[j];
        if (t & 0x80000000u) { if (wr_code(&bw, &A, (int)(t & 0xFF)) != KP_OK) goto done; continue; }
        {
            uint32_t d = t & 0xFFFF;
            unsigned nb = bit_length(d);
            if (wr_code(&bw, &A, (int)((t >> 16) - MIN_LEN + 0x100)) != KP_OK) goto done;
            if (wr_code(&bw, &B, (int)nb) != KP_OK) goto done;
            if (nb >= 2 && wr_bits(&bw, d & ((1u << (nb - 1)) - 1), nb - 1) != KP_OK) goto done;
        }
    }
    if (wr_flush(&bw) != KP_OK) goto done;
    if (kp_buf_reserve(out, out->size + bw.n + 4) != KP_OK) goto done;
    if (bw.n) memcpy(out->data + out->size, bw.d, bw.n);
    out->size += bw.n;
    while (out->size % 4) out->data[out->size++] = 0;
    rc = KP_OK;
done:
    free(prev); free(hchain); free(head); free(tok); free(bw.d);
    if (rc != KP_OK) kp_buf_free(out);
    return rc;
}
