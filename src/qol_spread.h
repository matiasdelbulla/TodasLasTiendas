/* qol_spread.h - "the whole category at every rack" (fork "todas las tiendas", GPL-3.0). The tree is not changed: an opened
 * rack is only handed a longer list: its own kind, then the other kinds of the same category, nearest in the tree's
 * (clothing) order first, up to max_tiles. The category is the game's own: the section of the character's wardrobe
 * (584369CB Jason, D1F7F979 Lucia; below its root 8B4AFEEF) that holds the kind's pieces. A kind with no rack of its
 * category in the store is left out. When a category is longer than one rack, each kind gets a place at one rack first. */
#pragma once
#include "qol_union.h"
#include "qol_wardrobe.h"

#define QOL_SPREAD_RACKS 64
typedef struct {
    uint32_t type, list; uint64_t cat;
    int n;                                     /* racks */
    uint32_t rack[QOL_SPREAD_RACKS];
    int own[QOL_SPREAD_RACKS];                 /* pieces of the rack's own kind on sale anywhere */
    int nx[QOL_SPREAD_RACKS];                  /* pieces of other kinds given to it */
    qol_entry *x[QOL_SPREAD_RACKS];
    qol_entry *out[QOL_SPREAD_RACKS]; int nout[QOL_SPREAD_RACKS], out_own[QOL_SPREAD_RACKS];   /* the list handed out; never freed */
    int section[QOL_SPREAD_RACKS];
    int total, left_kinds, left_pieces, full_kinds, full_pieces, sections;   /* left: no rack of the category; full: no room */
} qol_spread;

/* entries of a node and of its tabs that are on sale anywhere; out may be NULL (count only) */
static int qol_sold_entries(qol_rd_fn rd, const qol_union *u, uint64_t p, uint32_t parent, int depth, qol_entry *out, int cap) {
    qol_node nd;
    if (depth > 3 || !qol_read_node(rd, p, &nd)) return 0;
    int n = 0;
    for (int i = 0; i < nd.items && n < cap; i++) {
        qol_entry e;
        if (!rd(nd.item_arr + (uint64_t)i * 24, &e, sizeof e)) break;
        if (e.item && (qol_union_sells(u, e.item, nd.key) || (parent && qol_union_sells(u, e.item, parent)))) { if (out) out[n] = e; n++; }
    }
    for (int i = 0; i < nd.children && n < cap; i++) {
        uint64_t c = 0;
        if (!rd(nd.child_arr + (uint64_t)i * 8, &c, 8)) break;
        n += qol_sold_entries(rd, u, c, nd.key, depth + 1, out ? out + n : NULL, cap - n);
    }
    return n;
}

/* item -> wardrobe section: sorted item << 32 | section number (from 1) */
typedef struct { int n, cap, sections; uint64_t *k; } qol_sections;
static void qol_sections_walk(qol_rd_fn rd, uint64_t p, int section, int depth, qol_sections *w) {
    qol_node nd;
    if (depth > 6 || !qol_read_node(rd, p, &nd)) return;
    for (int i = 0; i < nd.items; i++) {
        uint32_t item;
        if (!rd(nd.item_arr + (uint64_t)i * 24, &item, 4)) break;
        if (w->n == w->cap) {
            uint64_t *k = (uint64_t *)realloc(w->k, (size_t)(w->cap * 2 + 1024) * 8);
            if (!k) return;
            w->k = k; w->cap = w->cap * 2 + 1024;
        }
        if (item) w->k[w->n++] = (uint64_t)item << 32 | (uint32_t)section;
    }
    for (int i = 0; i < nd.children; i++) {
        uint64_t c = 0;
        if (!rd(nd.child_arr + (uint64_t)i * 8, &c, 8)) break;
        qol_sections_walk(rd, c, section, depth + 1, w);
    }
}
static void qol_sections_read(qol_rd_fn rd, uint64_t image, uint32_t type, qol_sections *w) {
    memset(w, 0, sizeof *w);
    uint64_t t = qol_find_type(rd, image, type == 0x39C5D33Fu ? 0x584369CBu : 0xD1F7F979u), roots; uint16_t nr;
    if (!t || !rd(t + 8, &roots, 8) || !rd(t + 0x10, &nr, 2) || nr > QOL_MAX_CHILDREN) return;
    for (int r = 0; r < nr; r++) {
        uint64_t root = 0; qol_node rn;
        if (!rd(roots + r * 8ull, &root, 8) || !qol_read_node(rd, root, &rn)) continue;
        for (int i = 0; i < rn.children && w->sections < 63; i++) {
            uint64_t c = 0;
            if (rd(rn.child_arr + i * 8ull, &c, 8) && c) qol_sections_walk(rd, c, ++w->sections, 0, w);
        }
    }
    if (w->n) qsort(w->k, (size_t)w->n, 8, qol_u64_cmp);
}
/* the section most of these pieces are in, 0 = none */
static int qol_section_of(const qol_sections *w, const qol_entry *e, int n) {
    int votes[64] = { 0 }, best = 0;
    for (int i = 0; i < n; i++) {
        int lo = 0, hi = w->n;
        while (lo < hi) { int m = (lo + hi) / 2; if (w->k[m] < (uint64_t)e[i].item << 32) lo = m + 1; else hi = m; }
        if (lo < w->n && (uint32_t)(w->k[lo] >> 32) == e[i].item) votes[(uint32_t)w->k[lo] & 63]++;
    }
    for (int i = 1; i < 64; i++) if (votes[i] > (best ? votes[best] : 0)) best = i;
    return best;
}

/* 1 = built (s->n racks found in the tree) */
static int qol_spread_build(qol_rd_fn rd, uint64_t image, uint32_t type, uint32_t list, const uint32_t *racks, int nracks,
                            const qol_union *u, int max_tiles, qol_spread *s) {
    memset(s, 0, sizeof *s);
    uint64_t roots; uint16_t nroots;
    uint64_t t = qol_find_type(rd, image, type);
    if (!t || !rd(t + 8, &roots, 8) || !rd(t + 0x10, &nroots, 2) || !nroots || nroots > QOL_MAX_CHILDREN) return 0;
    typedef struct { uint64_t p; int sold, rack, section; qol_entry *e; uint64_t at; } kind;   /* at: racks that show it */
    kind *k = (kind *)malloc(sizeof(kind) * QOL_MAX_CHILDREN);
    if (!k) return 0;
    qol_sections w;
    qol_sections_read(rd, image, type, &w);
    s->sections = w.sections;
    int nk = 0, pos[QOL_SPREAD_RACKS];
    for (int r = 0; r < nroots; r++) {
        uint64_t root = 0; qol_node rn;
        if (!rd(roots + r * 8ull, &root, 8) || !qol_read_node(rd, root, &rn)) continue;
        for (int i = 0; i < rn.children && nk < QOL_MAX_CHILDREN; i++) {
            uint64_t c = 0; uint32_t key = 0;
            if (!rd(rn.child_arr + i * 8ull, &c, 8) || !c || !rd(c, &key, 4)) continue;
            k[nk].p = c; k[nk].sold = qol_sold_entries(rd, u, c, 0, 0, NULL, 100000); k[nk].rack = -1; k[nk].at = 0; k[nk].section = 0;
            k[nk].e = k[nk].sold ? (qol_entry *)malloc(sizeof(qol_entry) * k[nk].sold) : NULL;
            if (!k[nk].e) k[nk].sold = 0;
            else { k[nk].sold = qol_sold_entries(rd, u, c, 0, 0, k[nk].e, k[nk].sold); k[nk].section = qol_section_of(&w, k[nk].e, k[nk].sold); }
            for (int w = 0; w < nracks; w++)
                if (racks[w] == key && s->n < QOL_SPREAD_RACKS) {
                    pos[s->n] = nk; s->rack[s->n] = key; s->own[s->n] = k[nk].sold; k[nk].rack = s->n; s->section[s->n++] = k[nk].section;
                    break;
                }
            s->total += k[nk].sold;
            nk++;
        }
    }
    int room[QOL_SPREAD_RACKS];
    for (int r = 0; r < s->n; r++) room[r] = max_tiles - s->own[r];
#define QOL_DIST(r, i) (pos[r] > (i) ? pos[r] - (i) : (i) - pos[r])
    /* one place for every kind that has no rack of its own here */
    for (int i = 0; i < nk; i++) {
        if (k[i].rack >= 0 || !k[i].sold) continue;
        int best = -1, any = 0;
        for (int r = 0; r < s->n; r++) {
            if (!k[i].section || s->section[r] != k[i].section) continue;
            any = 1;
            if (k[i].sold <= room[r] && (best < 0 || QOL_DIST(r, i) < QOL_DIST(best, i))) best = r;
        }
        if (best >= 0) { k[i].at |= 1ull << best; room[best] -= k[i].sold; }
        else if (any) { s->full_kinds++; s->full_pieces += k[i].sold; }
        else { s->left_kinds++; s->left_pieces += k[i].sold; }
    }
    /* then the rest of the category at each rack, nearest first; written in that order */
    for (int r = 0; r < s->n; r++) {
        if (!s->section[r]) continue;
        for (int d = 1; d < nk; d++)
            for (int side = 0; side < 2; side++) {
                int i = side ? pos[r] + d : pos[r] - d;
                if (i < 0 || i >= nk || !k[i].sold || k[i].section != s->section[r]) continue;
                if (!(k[i].at >> r & 1)) { if (k[i].sold > room[r]) continue; room[r] -= k[i].sold; }
                qol_entry *g = (qol_entry *)realloc(s->x[r], sizeof(qol_entry) * (s->nx[r] + k[i].sold));
                if (!g) continue;
                s->x[r] = g;
                memcpy(g + s->nx[r], k[i].e, sizeof(qol_entry) * k[i].sold);
                s->nx[r] += k[i].sold;
            }
    }
#undef QOL_DIST
    for (int i = 0; i < nk; i++) free(k[i].e);
    free(w.k);
    free(k);
    s->type = type; s->list = list;
    return s->n > 0;
}

static int qol_spread_rack(const qol_spread *s, uint32_t rack) {
    for (int i = 0; i < s->n; i++) if (s->rack[i] == rack) return i;
    return -1;
}
static int qol_spread_has(const qol_spread *s, uint32_t rack, uint32_t item) {
    int r = qol_spread_rack(s, rack);
    if (r >= 0) for (int i = 0; i < s->nx[r]; i++) if (s->x[r][i].item == item) return 1;
    return 0;
}
