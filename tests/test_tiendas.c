/* Offline test of "todas las tiendas": the real detours of qol.c on a fake catalog the size of the game's. */
#include "../src/qol.c"
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
enum { RACKS = 254, STORES = 60, NSOLD_EVERY = 7 };
static uint8_t wsec[5][0x38], wroot[0x38]; static uint64_t wkids[5], wroots[1]; static uint32_t (*witems[5])[6];
static uint8_t node[RACKS][0x38], root[0x38], tabn[0x38], cat[0x40], types[2][40], recs[2][24], lists[STORES][40];
static uint64_t kids[RACKS], roots[1], tkid[1], slot;
static uint32_t (*items[RACKS])[6], (*orig_items[RACKS])[6]; static int cnt[RACKS];
static uint32_t (*also[STORES])[2]; static uint16_t nalso[STORES];
static uint32_t base_p[1][2], not_p[1][2];
#define J 0x39C5D33Fu
#define RK(r) (0x10000000u + (r) * 0x1357u)
#define IT(r,i) (0x40000000u + (r) * 1000u + (i))
#define ST(s) (0x70000000u + (s))
static void P(uint8_t *b, int o, void *p) { uint64_t v = (uint64_t)(uintptr_t)p; memcpy(b + o, &v, 8); }
static void U32(uint8_t *b, int o, uint32_t v) { memcpy(b + o, &v, 4); }
static void U16(uint8_t *b, int o, uint16_t v) { memcpy(b + o, &v, 2); }
static void fake_check(qol_ctx *c) {   /* the game's own IS_SOURCE_LIST_ITEM */
    qol_stock st; qol_read_stock(rd, g_base, (uint32_t)c->args[1], (uint32_t)c->args[2], &st);
    c->ret[0] = qol_stock_sells(rd, &st, (uint32_t)c->args[0], (uint32_t)c->args[3]);
}
static int ask(uint32_t item, uint32_t type, uint32_t list, uint32_t rack) {
    uint64_t a[5] = { item, type, list, rack, 0 }, r[2] = { 0 }; qol_ctx c = { a, r, 5, 0 };
    d_f0(&c); CHECK(a[3] == rack); return (int)(r[0] & 0xFF);
}
static void fake_entries(qol_ctx *c) {
    c->ret[0] = c->ret[1] = 0;
    for (int r = 0; r < RACKS; r++) if (RK(r) == (uint32_t)c->args[1]) { c->ret[0] = (uint64_t)(uintptr_t)items[r]; c->ret[1] = (24ull << 32) | (uint32_t)cnt[r]; }
}
static int sold_here(int s, int r, int i) { return i % NSOLD_EVERY && (r + i) % 3 == s % 3; }
static int store_has(int s, int r) { return s == 0 ? r < 20 : s == 1 ? r == 5 : (r + s) % 13 == 0; }
int main(void) {
    InitializeCriticalSection(&g_log_cs); InitializeCriticalSection(&g_det_cs);
    QueryPerformanceFrequency(&g_qpf); QueryPerformanceCounter(&g_qpc0); g_log = stdout;
    g_hooks[H_F0].orig = fake_check;
    int all_n = 0;
    for (int r = 0; r < RACKS; r++) {
        cnt[r] = r == 0 ? 225 : 3 + (r * 7) % 40;
        items[r] = calloc(cnt[r], 24); orig_items[r] = calloc(cnt[r], 24);
        for (int i = 0; i < cnt[r]; i++) { items[r][i][0] = IT(r, i); items[r][i][1] = i; }
        memcpy(orig_items[r], items[r], cnt[r] * 24);
        U32(node[r], 0, RK(r)); U32(node[r], 4, 0x89BA4F9A); P(node[r], 0x28, items[r]); U16(node[r], 0x30, cnt[r]);
        kids[r] = (uint64_t)(uintptr_t)node[r]; all_n += cnt[r];
    }
    /* the last rack is a tab row of the game's own */
    U32(tabn, 0, 0x880328CF); U32(tabn, 4, QOL_TAB_KIND); P(tabn, 0x28, items[253]); U16(tabn, 0x30, 2);
    tkid[0] = (uint64_t)(uintptr_t)tabn; P(node[253], 0x18, tkid); U16(node[253], 0x20, 1); U16(node[253], 0x30, 0);
    P(root, 0x18, kids); U16(root, 0x20, RACKS); roots[0] = (uint64_t)(uintptr_t)root;
    U32(types[0], 0, J); P(types[0], 8, roots); U16(types[0], 0x10, 1);
    /* wardrobe: 5 sections of ~50 neighbouring kinds */
    for (int q = 0; q < 5; q++) { witems[q] = calloc(9000, 24); int n = 0;
        for (int r = q * 51; r < (q + 1) * 51 && r < 253; r++) for (int i = 0; i < cnt[r]; i++) witems[q][n++][0] = IT(r, i);
        U32(wsec[q], 0, 0x900 + q); P(wsec[q], 0x28, witems[q]); U16(wsec[q], 0x30, n); CHECK(n <= QOL_MAX_ITEMS); wkids[q] = (uint64_t)(uintptr_t)wsec[q]; }
    P(wroot, 0x18, wkids); U16(wroot, 0x20, 5); wroots[0] = (uint64_t)(uintptr_t)wroot;
    U32(types[1], 0, 0x584369CB); P(types[1], 8, wroots); U16(types[1], 0x10, 1);
    P(cat, 0x10, types); U16(cat, 0x18, 2);
    for (int s = 0; s < STORES; s++) {
        also[s] = calloc(20000, 8);
        for (int r = 0; r < 253; r++) for (int i = 0; i < cnt[r]; i++) {
            int in = sold_here(s, r, i) && store_has(s, r);
            if (!in && i % NSOLD_EVERY && s == 2 + (r * 7 + i) % 58) in = 1;     /* everything else is sold in some store */
            if (in) { also[s][nalso[s]][0] = IT(r, i); also[s][nalso[s]++][1] = RK(r); }
        }
        U32(lists[s], 0, ST(s)); P(lists[s], 8, also[s]); U16(lists[s], 0x10, nalso[s]);
    }
    /* one piece sold in every store except store 0 */
    base_p[0][0] = IT(0, 0); base_p[0][1] = RK(0); not_p[0][0] = IT(0, 0); not_p[0][1] = RK(0);
    U32(recs[0], 0, J); P(recs[0], 8, base_p); U16(recs[0], 0x10, 1); P(lists[0], 0x18, not_p); U16(lists[0], 0x20, 1);
    P(cat, 0x20, recs); U16(cat, 0x28, 1); P(cat, 0x30, lists); U16(cat, 0x38, STORES);
    slot = (uint64_t)(uintptr_t)cat; g_base = (uint64_t)(uintptr_t)&slot - QOL_RVA_CATALOG;

    /* 1. a big store (20 racks) */
    LARGE_INTEGER a, b; QueryPerformanceCounter(&a);
    ask(IT(0, 1), J, ST(0), RK(0));
    QueryPerformanceCounter(&b); printf("first question of a store: %.1f ms\n", (b.QuadPart - a.QuadPart) * 1000.0 / g_qpf.QuadPart);
    uint16_t nk; memcpy(&nk, node[0] + 0x20, 2); uint64_t *tk; memcpy(&tk, node[0] + 0x18, 8);
    int nodes = RACKS, tiles = 0;
    for (int r = 0; r < RACKS; r++) { uint16_t k; memcpy(&k, node[r] + 0x20, 2); nodes += k; }
    CHECK(nk > 20 && nk <= 64 && nodes <= 802);
    for (int t = 0; t < nk; t++) {
        uint8_t *n = (uint8_t *)(uintptr_t)tk[t]; uint16_t ni; memcpy(&ni, n + 0x30, 2); uint64_t ip; memcpy(&ip, n + 0x28, 8);
        uint32_t (*e)[6] = (void *)(uintptr_t)ip; uint32_t key; memcpy(&key, n, 4);
        int r = -1; for (int q = 0; q < RACKS; q++) if (qol_tab_key(RK(q)) == key) r = q;
        CHECK(r >= 0);
        int want = 0; for (int i = 0; i < cnt[r]; i++) want += i % NSOLD_EVERY != 0; if (r == 0) want++;
        CHECK(ni == want);          /* every piece sold anywhere, none of the unsold ones */
        for (int i = 0; i < ni; i++) CHECK(ask(e[i][0], J, ST(0), key));
        for (int i = ni; i < cnt[r]; i++) CHECK(!ask(e[i][0], J, ST(0), key));
        tiles += ni;
    }
    CHECK(tiles <= 1500);
    printf("big store: %d tabs, %d tiles, %d nodes in the tree (whole game: %d pieces)\n", nk, tiles, nodes, all_n);
    /* the t-shirt rack: this store's own come first */
    { int seen_other = 0; for (int i = 0; i < 193; i++) { int own = sold_here(0, 0, items[0][i][0] - IT(0, 0)); if (!own) seen_other = 1; else CHECK(!seen_other); } }
    /* 2. a store with one rack; the first one is put back */
    ask(IT(5, 2), J, ST(1), RK(5));
    memcpy(&nk, node[5] + 0x20, 2); CHECK(nk > 1);
    { uint16_t z; memcpy(&z, node[0] + 0x20, 2); CHECK(z == 0); memcpy(&z, node[0] + 0x30, 2); CHECK(z == cnt[0]); }
    printf("one-rack store: %d tabs\n", nk);
    /* 3. everything back = the game's bytes again */
    for (int i = 0; i < 4; i++) qol_tabs_restore(wr, &g_ts[i]);
    for (int r = 0; r < RACKS; r++) CHECK(!memcmp(items[r], orig_items[r], cnt[r] * 24));
    { uint16_t z; memcpy(&z, node[5] + 0x20, 2); CHECK(z == 0); memcpy(&z, node[5] + 0x30, 2); CHECK(z == cnt[5]); }
    /* 4. 200 store changes, then put back */
    for (int k = 0; k < 200; k++) ask(IT(0, 1), J, ST(k % STORES), RK(0));
    for (int i = 0; i < 4; i++) qol_tabs_restore(wr, &g_ts[i]);
    for (int r = 0; r < RACKS; r++) CHECK(!memcmp(items[r], orig_items[r], cnt[r] * 24));
    /* 5. all_stores=0: this store only, as AnyRack 1.0.0 */
    memset(g_ts, 0, sizeof g_ts); g_all_stores = 0;
    ask(IT(0, 1), J, ST(0), RK(0)); memcpy(&nk, node[0] + 0x20, 2); CHECK(nk == 20);
    for (int i = 0; i < cnt[0]; i++) CHECK(ask(IT(0, i), J, ST(0), qol_tab_key(RK(0))) == (sold_here(0, 0, i) || (i % NSOLD_EVERY && 0)));
    for (int i = 0; i < 4; i++) qol_tabs_restore(wr, &g_ts[i]);
    /* 6. tabs=0: a rack keeps its own kind, with every store's pieces */
    memset(g_ts, 0, sizeof g_ts); g_all_stores = 1; g_tabs = 0;
    int yes = 0; for (int i = 0; i < cnt[0]; i++) yes += ask(IT(0, i), J, ST(0), RK(0)); CHECK(yes == 193);
    /* what the script keeps on entering a store: only its own racks get more, no other kind appears */
    g_sr_n = 0; int kinds = 0, kinds0 = 0, keep = 0, keep0 = 0;
    for (int r = 0; r < 253; r++) { int a = 0, b = 0; for (int i = 0; i < cnt[r]; i++) {
        uint64_t q[4] = { IT(r, i), J, ST(0), RK(r) }, z[2] = { 0 }; qol_ctx x = { q, z, 4, 0 }; fake_check(&x); b += (int)z[0]; a += ask(IT(r, i), J, ST(0), RK(r)); }
        kinds += a > 0; kinds0 += b > 0; keep += a; keep0 += b; }
    printf("entering a store, tabs off: %d kinds / %d pieces kept (game alone: %d / %d)\n", kinds, keep, kinds0, keep0); CHECK(kinds == kinds0);
    memcpy(&nk, node[0] + 0x20, 2); CHECK(nk == 0);
    /* 6b. everything=1: racks opened one after another show every piece on sale, each list within the limit */
    { g_hooks[H_SET_ENTRIES].orig = fake_entries;
      for (int st = 0; st < 2; st++) {
        ask(IT(0, 1), J, ST(st), RK(0));
        static unsigned char got[RACKS][256]; memset(got, 0, sizeof got); int most = 0; unsigned secs = 0;
        for (int r = 0; r < 253; r++) { if (!store_has(st, r)) continue;
            secs |= 1u << r / 51;
            qol_rack_run_ended(&g_rack, J, 2, 254, now_s());
            uint64_t q[3] = { J, RK(r), 0 }, z[2] = { 0 }; qol_ctx x = { q, z, 3, 0 }; d_set_entries(&x);
            uint32_t n = (uint32_t)z[1]; uint32_t (*e)[6] = (void *)(uintptr_t)z[0]; int tiles = 0, other = 0; static unsigned char here[RACKS][256]; memset(here, 0, sizeof here);
            for (uint32_t i = 0; i < n; i++) { int k = ask(e[i][0], J, ST(st), RK(r)); uint32_t v = e[i][0] - 0x40000000u; int kr = v / 1000, ki = v % 1000;
                if (!k) continue;
                tiles++; CHECK(!here[kr][ki]); here[kr][ki] = 1; got[kr][ki] = 1;
                CHECK(kr / 51 == r / 51);                            /* only its own category */
                if (kr != r) other = 1; else CHECK(!other);          /* its own kind first */
                CHECK(ki % NSOLD_EVERY || (kr == 0 && ki == 0)); }   /* nothing that no store sells */
            CHECK(tiles <= 700); if (tiles > most) most = tiles; }
        g_rack.open = 0;
        int want = 0, have = 0;
        for (int r = 0; r < 253; r++) if (secs >> r / 51 & 1) for (int i = 0; i < cnt[r]; i++) if (i % NSOLD_EVERY) { want++; have += got[r][i]; }
        printf("store %d: %d of the %d pieces of its categories shown, longest rack %d\n", st, have, want, most);
        if (st == 0) CHECK(have == want || most > 650); } }
    /* 7. another kind of shop (barber, guns ...) is left alone */
    g_tabs = 1; CHECK(!ask(IT(0, 1), 0x12345678, ST(1), RK(0)));
    printf(fails ? "%d FAILED\n" : "tiendas: all tests passed\n", fails);
    return fails != 0;
}
