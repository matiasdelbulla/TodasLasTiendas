/* qol_union.h - "sold in any store" (fork "todas las tiendas", GPL-3.0 like the rest of AnyRack).
 *
 * Every (item, rack) pair the game puts on sale somewhere: the shop type's every-store pairs plus the also-sold
 * pairs of every store list in the catalog (layout: qol_catalog.h). Story rewards and other pieces that no store
 * sells are in no pair, so they stay out. Kept as one sorted array per shop type. */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t type; uint64_t cat; int n; uint64_t *k; } qol_union;   /* k = rack << 32 | item, sorted */

static int qol_u64_cmp(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

static int qol_union_add(qol_rd_fn rd, qol_union *u, int *cap, const qol_pairs *p) {
    if (!p->n || !p->pairs) return 1;
    if (u->n + p->n > *cap) {
        int c = (u->n + p->n) * 2 + 1024;
        uint64_t *k = (uint64_t *)realloc(u->k, (size_t)c * 8);
        if (!k) return 0;
        u->k = k;
        *cap = c;
    }
    uint32_t *pr = (uint32_t *)malloc((size_t)p->n * 8);
    if (!pr) return 0;
    if (rd(p->pairs, pr, (size_t)p->n * 8))
        for (uint32_t i = 0; i < p->n; i++)
            if (pr[i * 2] && pr[i * 2 + 1]) u->k[u->n++] = (uint64_t)pr[i * 2 + 1] << 32 | pr[i * 2];
    free(pr);
    return 1;
}

/* Returns 1 when the catalog was readable. u->k of an earlier build is freed. */
static int qol_union_build(qol_rd_fn rd, uint64_t image, uint32_t type, qol_union *u) {
    uint64_t cat = 0, lists; uint16_t nl;
    uint8_t c[0x40];
    free(u->k);
    memset(u, 0, sizeof *u);
    if (!rd(image + QOL_RVA_CATALOG, &cat, 8) || !cat || !rd(cat, c, sizeof c)) return 0;
    int cap = 0;
    qol_stock st;
    if (!qol_read_stock(rd, image, type, 0, &st)) return 0;
    if (!qol_union_add(rd, u, &cap, &st.base)) return 0;
    memcpy(&lists, c + 0x30, 8); memcpy(&nl, c + 0x38, 2);
    for (uint32_t i = 0; lists && i < nl; i++) {
        uint8_t r[40];
        qol_pairs p;
        if (!rd(lists + i * 40ull, r, sizeof r)) break;
        memcpy(&p.pairs, r + 8, 8); memcpy(&p.n, r + 0x10, 2);
        if (!qol_union_add(rd, u, &cap, &p)) return 0;
    }
    if (u->n) qsort(u->k, (size_t)u->n, 8, qol_u64_cmp);
    int o = 0;
    for (int i = 0; i < u->n; i++) if (!o || u->k[o - 1] != u->k[i]) u->k[o++] = u->k[i];
    u->n = o;
    u->type = type; u->cat = cat;
    return 1;
}

static int qol_union_sells(const qol_union *u, uint32_t item, uint32_t rack) {
    uint64_t want = (uint64_t)rack << 32 | item;
    int lo = 0, hi = u->n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (u->k[mid] == want) return 1;
        if (u->k[mid] < want) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}
