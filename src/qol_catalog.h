/* qol_catalog.h - reads the game's shop catalog tree (catalog_shop_sp) for the log.
 * Layout from ExtendedShops (iMex6K, GPL-3.0) docs/modding-notes.md, build 1.0.2.1:
 *   [image + 0x0ABB8E50] -> catalog: +0x10 shop types (40 bytes each), +0x18 their count (u16)
 *   shop type: +0 key, +0x08 root nodes (array of node pointers), +0x10 their count (u16)
 *   node:      +0 key, +4 kind, +8 flags, +0x10 switch, +0x18 child nodes (array of pointers),
 *              +0x20 their count (u16), +0x28 items (24 bytes each, item key first), +0x30 their count (u16)
 * Every read goes through the caller's rd(), which fails instead of faulting. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define QOL_RVA_CATALOG   0x0ABB8E50u
#define QOL_TYPE_BYTES    40
#define QOL_MAX_TYPES     512
#define QOL_MAX_CHILDREN  1024   /* clothing stores have ~240 nodes under one root (scout 1) */
#define QOL_MAX_ITEMS     2048
#define QOL_MAX_DEPTH     8

typedef int (*qol_rd_fn)(uint64_t addr, void *out, size_t n);
typedef void (*qol_out_fn)(void *user, const char *line);

typedef struct { uint32_t key, kind, flags; uint16_t children, items; uint64_t child_arr, item_arr; } qol_node;

static inline int qol_read_node(qol_rd_fn rd, uint64_t p, qol_node *n) {
    uint8_t b[0x38];
    if (!p || !rd(p, b, sizeof b)) return 0;
    memcpy(&n->key, b, 4); memcpy(&n->kind, b + 4, 4); memcpy(&n->flags, b + 8, 4);
    memcpy(&n->child_arr, b + 0x18, 8); memcpy(&n->children, b + 0x20, 2);
    memcpy(&n->item_arr, b + 0x28, 8); memcpy(&n->items, b + 0x30, 2);
    return n->children <= QOL_MAX_CHILDREN && n->items <= QOL_MAX_ITEMS;
}

/* The catalog's shop-type array and count; 0 while it is not loaded. */
static inline int qol_catalog_types(qol_rd_fn rd, uint64_t image, uint64_t *types, uint16_t *count) {
    uint64_t cat = 0;
    if (!rd(image + QOL_RVA_CATALOG, &cat, 8) || !cat) return 0;
    if (!rd(cat + 0x10, types, 8) || !rd(cat + 0x18, count, 2)) return 0;
    return *types && *count && *count <= QOL_MAX_TYPES;
}

typedef struct { int nodes, items, leaves; } qol_tally;

/* One node and everything below it. all_items: write every item key, else the first 8. */
static void qol_dump_node(qol_rd_fn rd, qol_out_fn out, void *user, uint64_t p, int depth, int all_items, qol_tally *t) {
    qol_node n;
    char line[1024];
    if (depth > QOL_MAX_DEPTH || !qol_read_node(rd, p, &n)) return;
    t->nodes++;
    t->items += n.items;
    if (n.items) t->leaves++;
    int o = snprintf(line, sizeof line, "%*snode %08X kind %08X flags %08X children %u items %u", depth * 2, "", n.key, n.kind,
                     n.flags, n.children, n.items);
    if (n.items && n.item_arr && all_items) {
        /* every item on a line of its own, all six values (the 2nd to 6th may be price, flags ...) */
        out(user, line);
        for (int i = 0; i < n.items; i++) {
            uint32_t e[6];
            if (!rd(n.item_arr + (uint64_t)i * 24, e, sizeof e)) break;
            snprintf(line, sizeof line, "%*s  item %08X  %08X %08X %08X %08X %08X", depth * 2, "", e[0], e[1], e[2], e[3], e[4], e[5]);
            out(user, line);
        }
        line[0] = 0;
    } else if (n.items && n.item_arr) {
        int shown = n.items < 8 ? n.items : 8;
        o += snprintf(line + o, sizeof line - o, " :");
        out(user, line);
        o = snprintf(line, sizeof line, "%*s  ", depth * 2, "");
        for (int i = 0; i < shown; i++) {
            uint32_t e[6];
            if (!rd(n.item_arr + (uint64_t)i * 24, e, sizeof e)) break;
            if (i == 0) o += snprintf(line + o, sizeof line - o, "[first entry %08X %08X %08X %08X %08X %08X] ", e[0], e[1], e[2], e[3], e[4], e[5]);
            o += snprintf(line + o, sizeof line - o, "%08X ", e[0]);
        }
        if (shown < n.items) o += snprintf(line + o, sizeof line - o, "...");
    }
    if (line[0]) out(user, line);
    for (int i = 0; i < n.children; i++) {
        uint64_t c = 0;
        if (!rd(n.child_arr + (uint64_t)i * 8, &c, 8)) break;
        qol_dump_node(rd, out, user, c, depth + 1, all_items, t);
    }
}

/* One shop type (type_ptr = its 40-byte record). Returns the tally. */
static qol_tally qol_dump_type(qol_rd_fn rd, qol_out_fn out, void *user, uint64_t type_ptr, int all_items) {
    qol_tally t = { 0, 0, 0 };
    uint8_t b[QOL_TYPE_BYTES];
    char line[160];
    if (!rd(type_ptr, b, sizeof b)) return t;
    uint32_t key; uint64_t roots; uint16_t nroots;
    memcpy(&key, b, 4); memcpy(&roots, b + 8, 8); memcpy(&nroots, b + 0x10, 2);
    snprintf(line, sizeof line, "shop type %08X: %u root nodes", key, nroots);
    out(user, line);
    if (nroots > QOL_MAX_CHILDREN) return t;
    for (int i = 0; i < nroots; i++) {
        uint64_t c = 0;
        if (!rd(roots + (uint64_t)i * 8, &c, 8)) break;
        qol_dump_node(rd, out, user, c, 1, all_items, &t);
    }
    return t;
}

/* The record of shop type `key`, 0 if none. */
static inline uint64_t qol_find_type(qol_rd_fn rd, uint64_t image, uint32_t key) {
    uint64_t types; uint16_t n;
    if (!qol_catalog_types(rd, image, &types, &n)) return 0;
    for (int i = 0; i < n; i++) {
        uint32_t k;
        if (rd(types + (uint64_t)i * QOL_TYPE_BYTES, &k, 4) && k == key) return types + (uint64_t)i * QOL_TYPE_BYTES;
    }
    return 0;
}

/* Every item entry (24 bytes) below a shop type, in tree order, each item once. Returns the count. */
#define QOL_COLLECT_HASH 16384
static void qol_collect_node(qol_rd_fn rd, uint64_t p, int depth, uint8_t *out, int cap, int *n, uint32_t *hash) {
    qol_node nd;
    if (depth > QOL_MAX_DEPTH || !qol_read_node(rd, p, &nd)) return;
    for (int i = 0; i < nd.items && *n < cap; i++) {
        uint8_t e[24];
        if (!rd(nd.item_arr + (uint64_t)i * 24, e, 24)) break;
        uint32_t key;
        memcpy(&key, e, 4);
        if (!key) continue;
        uint32_t h = (key * 2654435761u) & (QOL_COLLECT_HASH - 1);
        int dup = 0;
        while (hash[h]) { if (hash[h] == key) { dup = 1; break; } h = (h + 1) & (QOL_COLLECT_HASH - 1); }
        if (dup) continue;
        hash[h] = key;
        memcpy(out + (size_t)*n * 24, e, 24);
        (*n)++;
    }
    for (int i = 0; i < nd.children; i++) {
        uint64_t c = 0;
        if (!rd(nd.child_arr + (uint64_t)i * 8, &c, 8)) break;
        qol_collect_node(rd, c, depth + 1, out, cap, n, hash);
    }
}

static int qol_collect(qol_rd_fn rd, uint64_t type_ptr, uint8_t *out, int cap) {
    static uint32_t hash[QOL_COLLECT_HASH];   /* callers hold their own lock */
    uint8_t b[QOL_TYPE_BYTES];
    if (cap > QOL_COLLECT_HASH / 2) cap = QOL_COLLECT_HASH / 2;
    if (!rd(type_ptr, b, sizeof b)) return 0;
    uint64_t roots; uint16_t nroots;
    memcpy(&roots, b + 8, 8); memcpy(&nroots, b + 0x10, 2);
    if (nroots > QOL_MAX_CHILDREN) return 0;
    memset(hash, 0, sizeof hash);
    int n = 0;
    for (int i = 0; i < nroots; i++) {
        uint64_t c = 0;
        if (!rd(roots + (uint64_t)i * 8, &c, 8)) break;
        qol_collect_node(rd, c, 1, out, cap, &n, hash);
    }
    return n;
}

/* Stock lists (from the store check 0x03E9B220, wardrobe 2). Catalog +0x20: per shop type a 24-byte record
 * {key, +8 pairs*, +0x10 count u16} = what every store of that type sells; catalog +0x30 (count +0x38): per store
 * list a 40-byte record {key, +8 also-sold pairs*, +0x10 count u16, +0x18 not-sold pairs*, +0x20 count u16}.
 * Both sorted by key. A pair is {u32 item, u32 rack node}. IS_SOURCE_LIST_ITEM(item, type, list, rack):
 * yes = (pair in the type's record and not in the list's not-sold) or (not in the type's record and in also-sold);
 * rack 0 = any rack. */
typedef struct { uint64_t pairs; uint16_t n; } qol_pairs;
typedef struct { qol_pairs base, also, nots; } qol_stock;

static int qol_find_sorted(qol_rd_fn rd, uint64_t arr, uint16_t n, uint32_t stride, uint32_t key, uint64_t *found) {
    int lo = 0, hi = (int)n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        uint32_t k;
        if (!rd(arr + (uint64_t)mid * stride, &k, 4)) return 0;
        if (k == key) { *found = arr + (uint64_t)mid * stride; return 1; }
        if (k < key) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

/* 1 if the catalog is readable; parts not found stay empty. */
static int qol_read_stock(qol_rd_fn rd, uint64_t image, uint32_t type, uint32_t list, qol_stock *s) {
    memset(s, 0, sizeof *s);
    uint64_t cat = 0;
    uint8_t c[0x40];
    if (!rd(image + QOL_RVA_CATALOG, &cat, 8) || !cat || !rd(cat, c, sizeof c)) return 0;
    uint64_t a, r; uint16_t n;
    memcpy(&a, c + 0x20, 8); memcpy(&n, c + 0x28, 2);
    if (a && n && qol_find_sorted(rd, a, n, 24, type, &r)) { rd(r + 8, &s->base.pairs, 8); rd(r + 0x10, &s->base.n, 2); }
    memcpy(&a, c + 0x30, 8); memcpy(&n, c + 0x38, 2);
    if (a && n && qol_find_sorted(rd, a, n, 40, list, &r)) {
        rd(r + 8, &s->also.pairs, 8); rd(r + 0x10, &s->also.n, 2);
        rd(r + 0x18, &s->nots.pairs, 8); rd(r + 0x20, &s->nots.n, 2);
    }
    return 1;
}

static int qol_pairs_have(qol_rd_fn rd, const qol_pairs *p, uint32_t item, uint32_t rack) {
    for (uint32_t i = 0; i < p->n; i++) {
        uint32_t pr[2];
        if (!rd(p->pairs + i * 8ull, pr, 8)) return 0;
        if (pr[0] == item && (!rack || pr[1] == rack)) return 1;
    }
    return 0;
}

/* The store check (0x03E9B220) on the stock read by qol_read_stock: sold here on this rack (0 = any rack)? */
static int qol_stock_sells(qol_rd_fn rd, const qol_stock *s, uint32_t item, uint32_t rack) {
    if (qol_pairs_have(rd, &s->base, item, rack)) return !qol_pairs_have(rd, &s->nots, item, rack);
    return qol_pairs_have(rd, &s->also, item, rack);
}
