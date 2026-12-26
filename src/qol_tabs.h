/* Modificado / modified 2026-12-25: "todas las tiendas" (all, extras, row). Original: AnyRack 1.0.0, TripsHD, GPL-3.0. */
/* qol_tabs.h - every rack of the store becomes a row of tabs, one tab per rack of the store (wardrobe 4).
 *
 * The clothing menu already knows tab rows: Lucia's node E03EC1CD (kind 89BA4F9A, no items) has two children of
 * kind 70734FA0 holding the items. ExtendedShops (split_list) turns a list into tabs the same way: children of the
 * tab kind first, then the list's item count to 0. A tab's title is the text whose label is the node key, so a tab
 * keyed like a rack is titled like that rack ("TANK TOPS").
 *
 * Node: +0 key, +4 kind, +8 flags, +0x10 switch, +0x18 children*, +0x20 u16 count, +0x22 u16 capacity,
 *       +0x28 items*, +0x30 u16 count, +0x32 u16 capacity.
 * Reads go through rd (fails instead of faulting); writes go through wr. Blocks handed to the game are never freed. */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "qol_union.h"

#define QOL_TAB_KIND   0x70734FA0u
#define QOL_NODE_BYTES 0x38
#define QOL_MAX_TABS   64

/* "todas las tiendas": u = everything on sale anywhere (NULL = only this store, as AnyRack 1.0.0). extras = also
 * add kinds of clothing this store has no rack for. The store script makes one entry per node of the whole tree and
 * per tile, out of a limited script memory, so both are kept below max_nodes / max_items. */
typedef struct { const qol_union *u; int extras, max_nodes, max_items; int tabs, items, left_out; } qol_all;

typedef int (*qol_wr_fn)(uint64_t addr, const void *src, size_t n);

/* A tab's own key. Keyed like its rack (wardrobe 4) every rack key was in the tree 16 times and the menu opened
 * nothing; the game's own tab rows have keys of their own. The text lookup answers a tab's title with its rack's. */
static inline uint32_t qol_tab_key(uint32_t rack) {
    uint32_t h = rack * 0x9E3779B1u ^ 0x514F4C54u;   /* "QOLT" */
    h ^= h >> 15; h *= 0x85EBCA77u; h ^= h >> 13;
    return (h && h != rack) ? h : 0x514F4C01u;
}

/* what a rack looked like before it became a tab row */
typedef struct { uint64_t node; uint32_t key; uint64_t kids, items; uint16_t nkids, capkids, nitems, capitems, store_n; uint8_t *order; uint8_t row; } qol_saved;
/* row: 1 = this rack was made a tab row; 0 = a kind this store has no rack for, only shown as a tab of the others */
/* store_n: how many of the rack's entries this store sells (its tab's count; 0 = not filtered) */
/* order: the rack's entries in the game's order before this store's were moved to the front (NULL: not moved) */

typedef struct {
    uint32_t type, list;
    int n;                        /* racks made into tab rows */
    qol_saved s[QOL_MAX_TABS];
} qol_tabset;

static int qol_node_kids(qol_rd_fn rd, uint64_t node, uint64_t *arr, uint16_t *n) {
    return rd(node + 0x18, arr, 8) && rd(node + 0x20, n, 2);
}

/* the first node of a kind below a node list (depth first) */
static uint64_t qol_first_of_kind(qol_rd_fn rd, uint64_t arr, uint16_t n, uint32_t kind, int depth) {
    if (depth > QOL_MAX_DEPTH || n > QOL_MAX_CHILDREN) return 0;
    for (uint16_t i = 0; i < n; i++) {
        uint64_t c = 0; uint32_t k = 0;
        if (!rd(arr + i * 8ull, &c, 8) || !c || !rd(c + 4, &k, 4)) continue;
        if (k == kind) return c;
        uint64_t a2; uint16_t n2;
        if (qol_node_kids(rd, c, &a2, &n2) && n2) {
            uint64_t f = qol_first_of_kind(rd, a2, n2, kind, depth + 1);
            if (f) return f;
        }
    }
    return 0;
}

/* a shop type's root node list */
static int qol_type_roots(qol_rd_fn rd, uint64_t image, uint32_t type, uint64_t *arr, uint16_t *n) {
    uint64_t t = qol_find_type(rd, image, type);
    return t && rd(t + 8, arr, 8) && rd(t + 0x10, n, 2) && *n && *n <= QOL_MAX_CHILDREN;
}

/* Put every changed rack back as it was. Items first, then the children leave. */
static void qol_tabs_restore(qol_wr_fn wr, qol_tabset *ts) {
    for (int i = 0; i < ts->n; i++) {
        qol_saved *v = &ts->s[i];
        if (v->order) { wr(v->items, v->order, (size_t)v->nitems * 24); free(v->order); v->order = NULL; }
        if (!v->row) continue;
        wr(v->node + 0x30, &v->nitems, 2);
        wr(v->node + 0x20, &v->nkids, 2);
        wr(v->node + 0x18, &v->kids, 8);
        wr(v->node + 0x22, &v->capkids, 2);
    }
    ts->n = 0;
}

/* how many of a rack's entries are on sale anywhere */
static int qol_union_count(qol_rd_fn rd, const qol_union *u, const qol_saved *v) {
    int k = 0;
    uint8_t *e = (uint8_t *)malloc((size_t)v->nitems * 24);
    if (e && rd(v->items, e, (size_t)v->nitems * 24))
        for (uint16_t i = 0; i < v->nitems; i++) { uint32_t item; memcpy(&item, e + i * 24u, 4); k += qol_union_sells(u, item, v->key); }
    free(e);
    return k;
}

/* Make each rack of `racks` that hangs right under the type's root (a list: no children, items > 0) a tab row
 * holding one tab per such rack, its own tab first, the rest in tree order (= clothing order). `model` = a node of
 * the tab kind whose first 0x18 bytes (kind, flags, switch) the tabs copy. Returns the number of tab rows. */
/* `stock` (may be NULL = keep all): each tab holds only the rack's items this store sells on that rack. Inside a
 * tab row the menu does not hide what the store check says no to (wardrobe 5: blank tiles, other stores' items). */
static int qol_tabs_build(qol_rd_fn rd, qol_wr_fn wr, uint64_t image, uint32_t type, uint32_t list,
                          const uint32_t *racks, int nracks, const qol_stock *stock, qol_all *all, qol_tabset *ts) {
    ts->type = type; ts->list = list; ts->n = 0;
    uint64_t roots; uint16_t nroots;
    if (!qol_type_roots(rd, image, type, &roots, &nroots)) return 0;
    uint64_t model = qol_first_of_kind(rd, roots, nroots, QOL_TAB_KIND, 0);
    if (!model) {   /* Jason's clothing has no tab row: borrow a tab of any other shop type */
        uint64_t types; uint16_t nt;
        if (qol_catalog_types(rd, image, &types, &nt))
            for (uint16_t i = 0; i < nt && !model; i++) {
                uint64_t ra; uint16_t rn;
                if (rd(types + i * (uint64_t)QOL_TYPE_BYTES + 8, &ra, 8) && rd(types + i * (uint64_t)QOL_TYPE_BYTES + 0x10, &rn, 2) &&
                    ra && rn && rn <= QOL_MAX_CHILDREN)
                    model = qol_first_of_kind(rd, ra, rn, QOL_TAB_KIND, 0);
            }
    }
    if (!model) return 0;
    uint8_t model_head[0x18];
    if (!rd(model, model_head, sizeof model_head)) return 0;
    /* the racks, in tree order, under every root (clothing has one root) */
    qol_saved found[QOL_MAX_TABS];
    int nf = 0;
    typedef struct { qol_saved v; int sold; } extra_t;
    extra_t *ex = NULL;
    int nex = 0, nodes = 0, total = 0;
    const qol_union *u = all ? all->u : NULL;
    if (u && all->extras) ex = (extra_t *)malloc(sizeof(extra_t) * QOL_MAX_CHILDREN);
    for (uint16_t r = 0; r < nroots; r++) {
        uint64_t root = 0, arr; uint16_t n;
        if (!rd(roots + r * 8ull, &root, 8) || !root || !qol_node_kids(rd, root, &arr, &n) || n > QOL_MAX_CHILDREN) continue;
        nodes += n;
        for (uint16_t i = 0; i < n; i++) {
            uint64_t c = 0; uint8_t nd[QOL_NODE_BYTES];
            if (!rd(arr + i * 8ull, &c, 8) || !c || !rd(c, nd, sizeof nd)) continue;
            uint32_t key; memcpy(&key, nd, 4);
            int want = 0;
            for (int k = 0; k < nracks; k++) if (racks[k] == key) { want = 1; break; }
            if (!want && !ex) continue;
            qol_saved v;
            memset(&v, 0, sizeof v);
            v.node = c; v.key = key;
            memcpy(&v.kids, nd + 0x18, 8); memcpy(&v.nkids, nd + 0x20, 2); memcpy(&v.capkids, nd + 0x22, 2);
            memcpy(&v.items, nd + 0x28, 8); memcpy(&v.nitems, nd + 0x30, 2); memcpy(&v.capitems, nd + 0x32, 2);
            if (v.nkids || !v.nitems || !v.items) continue;   /* not a plain list */
            int sold = u ? qol_union_count(rd, u, &v) : 0;
            if (want) { if (nf < QOL_MAX_TABS) { v.row = 1; found[nf++] = v; total += sold; } }
            else if (sold && nex < QOL_MAX_CHILDREN) { ex[nex].v = v; ex[nex++].sold = sold; }
        }
    }
    int rows = nf;
    /* the kinds with the most pieces first, while the tree and the tiles stay small enough */
    if (rows)
        for (;;) {
            int b = -1;
            for (int i = 0; i < nex; i++) if (ex[i].sold > 0 && (b < 0 || ex[i].sold > ex[b].sold)) b = i;
            if (b < 0 || nf >= QOL_MAX_TABS || nodes + rows * (nf + 1) > all->max_nodes) break;
            if (total + ex[b].sold <= all->max_items) { total += ex[b].sold; found[nf++] = ex[b].v; }
            ex[b].sold = 0;
        }
    if (all) all->left_out = nex - (nf - rows);
    free(ex);
    if (!rows || nf < 2) return 0;
    /* one tab per rack: the rack's head with the tab kind's kind/flags/switch, the rack's items */
    uint64_t tabs[QOL_MAX_TABS];
    for (int i = 0; i < nf; i++) {
        uint8_t *t = (uint8_t *)calloc(1, QOL_NODE_BYTES + 8);
        if (!t) {   /* put the entry order of the racks done so far back */
            for (int k = 0; k < i; k++) { ts->s[k] = found[k]; ts->s[k].row = 0; }
            ts->n = i;
            qol_tabs_restore(wr, ts);
            return 0;
        }
        uint64_t items = found[i].items;
        uint16_t nitems = found[i].nitems;
        if (stock) {
            /* The store's entries to the front of the rack's own list, in place; the tab = that front part.
             * Copies in memory of our own (wardrobe 6) made the menu show the opened rack's items in every tab:
             * it wants the game's own entries. The game's order is put back by qol_tabs_restore. */
            size_t bytes = (size_t)found[i].nitems * 24;
            uint8_t *old = (uint8_t *)malloc(bytes), *neu = (uint8_t *)malloc(bytes);
            uint16_t nk = 0;
            if (old && neu && rd(found[i].items, old, bytes)) {
                size_t o = 0;
                for (int pass = 0; pass < 3; pass++)
                    for (uint16_t e = 0; e < found[i].nitems; e++) {
                        uint32_t item;
                        memcpy(&item, old + (size_t)e * 24, 4);
                        /* 0 = this store's, 1 = another store's, 2 = on sale nowhere (or not here, without u) */
                        int rank = qol_stock_sells(rd, stock, item, found[i].key) ? 0 : u && qol_union_sells(u, item, found[i].key) ? 1 : 2;
                        if (rank == pass) { memcpy(neu + o, old + (size_t)e * 24, 24); o += 24; if (rank < 2) nk++; }
                    }
                if (nk && wr(found[i].items, neu, bytes)) { found[i].order = old; old = NULL; nitems = nk; found[i].store_n = nk; }
            }
            free(old);
            free(neu);
        }
        memcpy(t, model_head, 0x18);
        uint32_t tk = qol_tab_key(found[i].key);
        memcpy(t, &tk, 4);
        memcpy(t + 0x28, &items, 8);
        memcpy(t + 0x30, &nitems, 2);
        memcpy(t + 0x32, &nitems, 2);
        tabs[i] = (uint64_t)(uintptr_t)t;
    }
    for (int i = 0; i < nf; i++) {
        if (i >= rows) { ts->s[ts->n++] = found[i]; continue; }   /* a tab only: its own node stays a plain list */
        uint64_t *arr = (uint64_t *)malloc(sizeof(uint64_t) * nf);
        if (!arr) { found[i].row = 0; ts->s[ts->n++] = found[i]; continue; }
        int o = 0;
        arr[o++] = tabs[i];
        for (int k = 0; k < nf; k++) if (k != i) arr[o++] = tabs[k];
        uint64_t a = (uint64_t)(uintptr_t)arr;
        uint16_t cnt = (uint16_t)nf, zero = 0;
        ts->s[ts->n++] = found[i];
        /* the tabs first, then the items leave the list: a reader in between sees both */
        wr(found[i].node + 0x18, &a, 8);
        wr(found[i].node + 0x22, &cnt, 2);
        wr(found[i].node + 0x20, &cnt, 2);
        wr(found[i].node + 0x30, &zero, 2);
    }
    if (all) { all->tabs = nf; all->items = 0; for (int i = 0; i < nf; i++) all->items += found[i].store_n; }
    return rows;
}

/* the saved items of a rack that is a tab row now (for item questions asked of the rack itself) */
static const qol_saved *qol_tabs_saved(const qol_tabset *ts, uint32_t type, uint32_t key) {
    if (ts->type != type) return NULL;
    for (int i = 0; i < ts->n; i++) if (ts->s[i].key == key && ts->s[i].row) return &ts->s[i];
    return NULL;
}

/* the rack whose tab has this key (0: not one of ours) */
static uint32_t qol_tabs_rack_of(const qol_tabset *ts, uint32_t type, uint32_t tab) {
    if (ts->type != type) return 0;
    for (int i = 0; i < ts->n; i++) if (qol_tab_key(ts->s[i].key) == tab) return ts->s[i].key;
    return 0;
}
