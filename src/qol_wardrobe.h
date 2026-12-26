/* qol_wardrobe.h - "every item of this store at any rack" (pure logic, tested in tests/test_qol.c).
 *
 * What scouts 1-3 found (Jason in ENDZONE, 2026-12-15):
 *   - The clothing of a character is one shop type (Jason 39C5D33F, Lucia 9D28EA9C): one root 44C6B5A1 with
 *     ~240 nodes, one node per KIND of clothing, holding that kind for every store in the game.
 *   - Opening a rack: GET_ITEM_SUBSETS for the root and for every one of the ~240 nodes (a "run"), at once
 *     GET_ITEM_SET_ENTRIES(type, rack's node), then IS_SOURCE_LIST_ITEM(item, type, store) for every entry:
 *     only items with "yes" are shown (Tank Tops: 94 entries, 2 shown).
 * So a rack shows every item of the store when its node's entries are ALL the type's items: the game's own
 * store check then keeps exactly this store's stock. The rack's own items stay first. */
#pragma once
#include <stdint.h>
#include <string.h>

typedef struct { uint32_t item, f[5]; } qol_entry;   /* 24 bytes, as the tree and the native hand them out */

/* own entries first, then every entry of all[] whose item is not already there. Returns the count (<= cap). */
static inline int qol_merge(const qol_entry *own, int n_own, const qol_entry *all, int n_all, qol_entry *out, int cap) {
    int n = 0;
    for (int i = 0; i < n_own && n < cap; i++) {
        int dup = 0;
        for (int k = 0; k < n; k++) if (out[k].item == own[i].item) { dup = 1; break; }
        if (!dup) out[n++] = own[i];
    }
    int first_other = n;
    for (int i = 0; i < n_all && n < cap; i++) {
        int dup = 0;
        for (int k = 0; k < first_other; k++) if (out[k].item == all[i].item) { dup = 1; break; }
        if (!dup) out[n++] = all[i];   /* all[] itself has no duplicates (qol_collect) */
    }
    return n;
}

/* Rack detection. A run of at least QOL_RACK_RUN nodes at path depth 2, then within QOL_RACK_GAP seconds
 * an item question for the same type = a rack opening on that node. (At store entry the run is followed by
 * runs of the other character's type and item questions only seconds later: not a rack.) */
#define QOL_RACK_RUN 100
#define QOL_RACK_GAP 0.30
typedef struct { int armed; uint32_t armed_type; double armed_at; int open; uint32_t open_type, open_node; } qol_rack;

static inline void qol_rack_run_ended(qol_rack *r, uint32_t type, uint32_t depth, int n, double last) {
    if (!(depth == 2 && n >= QOL_RACK_RUN)) return;   /* small runs (the wardrobe's) change nothing */
    r->open = 0;   /* a run of a store tree: the open rack (if any) is closed, another may be opening */
    r->armed = 1;
    r->armed_type = type;
    r->armed_at = last;
}

/* An item question. Returns 1 if its answer should be the whole store (and records the open rack). */
static inline int qol_rack_items(qol_rack *r, uint32_t type, uint32_t node, double now) {
    if (r->armed && type == r->armed_type && now - r->armed_at <= QOL_RACK_GAP) {
        r->armed = 0;
        r->open = 1; r->open_type = type; r->open_node = node;
        return 1;
    }
    r->armed = 0;
    return r->open && type == r->open_type && node == r->open_node;
}

/* add a rack key to a set (no zero, no duplicates). Returns the new count. */
static inline int qol_add_rack(uint32_t *r, int n, int cap, uint32_t key) {
    if (!key) return n;
    for (int i = 0; i < n; i++) if (r[i] == key) return n;
    if (n < cap) r[n++] = key;
    return n;
}
