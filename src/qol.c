/* AnyRack - a quality-of-life mod for GTA VI (Xbox build 1.0.2.1) on larp-based runners
 * (LarpCity, Vodka, ...). Drop the DLL into the runner's mods folder.
 *
 * MODIFIED VERSION (2026-12-25, "todas las tiendas"), based on AnyRack 1.0.0 by TripsHD, GPL-3.0. Changes:
 *   all_stores   each rack / tab offers what ANY store sells of that kind, not only this store (qol_union.h)
 *   extra_tabs   tabs for kinds of clothing this store has no rack for, up to max_nodes / max_items
 *   everything   (tabs=0) each rack also shows the other kinds of its category (wardrobe section), up to max_tiles
 *   other_shops  the same store check for shops that do not sell clothing (off)
 *   the tab rows are made for the two clothing shop types only
 * With all_stores=0 it works as AnyRack 1.0.0. What follows describes the original.
 *
 * At any rack of a clothing store, the game's own store menu shows everything THAT store sells, as a row of
 * tabs (one per rack of the store, named like the racks), at the game's normal prices. Nothing is free and
 * nothing from other stores is added: the store's own stock lists decide what is shown.
 *
 * How: the item-database natives the store scripts call are hooked (handlers checked on the live bytes
 * first; a handler that looks different is left alone).
 *   GET_ITEM_SUBSETS / GET_ITEM_SET_ENTRIES  the menu's tabs and items: each of the store's racks becomes a
 *                                            tab row; a tab shows the front of the rack's own entry list,
 *                                            reordered in place so this store's items come first
 *   IS_SOURCE_LIST_ITEM                      the game's "does this store sell it" check, asked for a tab's rack
 *   text lookup                              a tab's title = its rack's title
 * When you go to another store, every rack is put back the way the game had it before the new tabs go in.
 *
 * Files next to the DLL, named after it: <name>.ini (settings, written on first start) and <name>.log.
 * Natives and handler addresses: VISE's natives.1.0.2.1.json and ExtendedShops' modding notes (GPL-3.0). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include "qol_hook.h"
#include "qol_catalog.h"
#include "qol_wardrobe.h"
#include "qol_tabs.h"
#include "qol_spread.h"

#define QOL_VERSION      "1.0.0 + todas las tiendas 3"
#define BUILD_TIMESTAMP  0x6AF783D4u   /* game_scarlett_master.exe 1.0.2.1 */
#define IMAGE_MIN_SIZE   0x0B000000u

/* ------------------------------------------------------------------ log */
static CRITICAL_SECTION g_log_cs, g_det_cs;   /* g_det_cs: the detours' logging (scripts run on several threads) */
static FILE *g_log, *g_cat;
static LARGE_INTEGER g_qpf, g_qpc0;
static wchar_t g_dir[MAX_PATH], g_name[64] = L"AnyRack";   /* folder and base name of this DLL */

static double now_s(void) {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (double)(q.QuadPart - g_qpc0.QuadPart) / (double)g_qpf.QuadPart;
}

static int g_debug;   /* [wardrobe] debug=1: the long research log (every menu question, the catalog) */
static void qlog(const char *fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    EnterCriticalSection(&g_log_cs);
    if (g_log) {
        fprintf(g_log, "%02d:%02d:%02d %8.1f  %s\n", st.wHour, st.wMinute, st.wSecond, now_s(), buf);
        fflush(g_log);
    }
    LeaveCriticalSection(&g_log_cs);
}

#define vlog(...) do { if (g_debug) qlog(__VA_ARGS__); } while (0)

static void out_log(void *user, const char *line) { (void)user; qlog("%s", line); }
static void out_cat(void *user, const char *line) {
    (void)user;
    if (g_cat) fprintf(g_cat, "%s\n", line);
}

static FILE *open_in_dir(const wchar_t *name, const wchar_t *prev) {
    wchar_t p[MAX_PATH], q[MAX_PATH];
    _snwprintf(p, MAX_PATH, L"%s\\%s", g_dir, name);
    if (prev) {
        _snwprintf(q, MAX_PATH, L"%s\\%s", g_dir, prev);
        MoveFileExW(p, q, MOVEFILE_REPLACE_EXISTING);
    }
    return _wfopen(p, L"w");
}

/* ------------------------------------------------------------------ memory */
/* Reads fail instead of faulting (heap can be freed by another thread at any time). */
static int rd(uint64_t a, void *out, size_t n) {
    uint64_t end = a + n;
    if (a < 0x10000 || n == 0 || end < a || end > 0x7FFFFFFFFFFFull) return 0;
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(uintptr_t)a, out, n, &got) && got == n;
}

static uint64_t g_base;

/* The game image: a PE with this build's TimeDateStamp and the size of the title. larp maps it as a
 * module, but its address is found by walking memory, as DEXTER does, not by its name. */
static uint64_t find_image(void) {
    uint64_t a = 0x10000;
    MEMORY_BASIC_INFORMATION mbi;
    while (a < 0x7FFFFFFF0000ull && VirtualQuery((void *)(uintptr_t)a, &mbi, sizeof mbi)) {
        uint64_t b = (uint64_t)(uintptr_t)mbi.BaseAddress;
        if (mbi.State == MEM_COMMIT && mbi.AllocationBase == mbi.BaseAddress) {
            uint16_t mz; uint32_t lfa, sig, ts, size;
            if (rd(b, &mz, 2) && mz == 0x5A4D && rd(b + 0x3C, &lfa, 4) && lfa < 0x1000 && rd(b + lfa, &sig, 4) &&
                sig == 0x4550 && rd(b + lfa + 8, &ts, 4) && ts == BUILD_TIMESTAMP && rd(b + lfa + 24 + 56, &size, 4) &&
                size >= IMAGE_MIN_SIZE)
                return b;
        }
        uint64_t next = b + mbi.RegionSize;
        if (next <= a) break;
        a = next;
    }
    return 0;
}

/* ------------------------------------------------------------------ hooks */
static uint8_t *alloc_near(uint64_t target) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uint64_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    uint64_t base = target & ~(gran - 1);
    for (uint64_t d = gran; d < 0x7FF00000ull; d += gran)
        for (int s = 0; s < 2; s++) {
            if (s && d > base) continue;
            uint64_t a = s ? base - d : base + d;
            MEMORY_BASIC_INFORMATION mbi;
            if (a < 0x10000 || !VirtualQuery((void *)(uintptr_t)a, &mbi, sizeof mbi) || mbi.State != MEM_FREE) continue;
            void *p = VirtualAlloc((void *)(uintptr_t)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (p) return (uint8_t *)p;
        }
    return NULL;
}

/* The stub's own hash sits in its error tail: mov r64,imm64 ; mov [..],r64 (see DEXTER's dx_stub_verify). */
static int stub_has_hash(const uint8_t *b, size_t n, uint64_t hash) {
    for (size_t i = 0; i + 12 <= n; i++)
        if (b[i] == 0x48 && b[i + 1] >= 0xB8 && b[i + 1] <= 0xBF && b[i + 10] == 0x48 && b[i + 11] == 0x89) {
            uint64_t h;
            memcpy(&h, b + i + 2, 8);
            return h == hash;
        }
    return 0;
}

typedef struct { const char *name; uint64_t hash; uint32_t rva; qol_handler detour; qol_handler orig; int on; } hook_t;

static void d_subsets(qol_ctx *c);
static void d_set_entries(qol_ctx *c);
static void d_source_list(qol_ctx *c);

static void d_f0(qol_ctx *c);
static void d_f1(qol_ctx *c);
static void d_f2(qol_ctx *c);
static void d_f3(qol_ctx *c);
static void d_f4(qol_ctx *c);

static void *d_text(void *table, uint32_t label, uint64_t flag, void *unused);

enum { H_SUBSETS, H_SET_ENTRIES, H_SOURCE_LIST, H_F0, H_F1, H_F2, H_F3, H_F4, H_TEXT, H_COUNT };
/* H_F0..H_F4: yes/no questions a store may use to pick what a rack shows (scout 3). Item = args[0]. */
static hook_t g_hooks[H_COUNT] = {
    { "GET_ITEM_SUBSETS",     0xFFE079C8E451C6C2ull, 0x03E8DD30u, d_subsets,     NULL, 0 },
    { "GET_ITEM_SET_ENTRIES", 0x5A40EA054C33F259ull, 0x03E8DA00u, d_set_entries, NULL, 0 },
    { "GET_ITEM_SOURCE_LIST", 0x8BFBFDE2CEE11699ull, 0x03E8DC00u, d_source_list, NULL, 0 },
    { "IS_SOURCE_LIST_ITEM",  0xD790C2F4B1F419C5ull, 0x03E8E090u, d_f0, NULL, 0 },
    { "UNLOCK_IS_UNLOCKED",   0x49FBF18A3B499F38ull, 0u /* off since wardrobe 1 */, d_f1, NULL, 0 },
    { "UNLOCK_IS_VISIBLE",    0x8A50F6947A775EB4ull, 0u /* off since wardrobe 1 */, d_f2, NULL, 0 },
    { "DOES_ITEM_HAVE_TAG",   0xA52A97A900A04A9Full, 0u /* off since wardrobe 1 */, d_f3, NULL, 0 },
    { "UNLOCK_FLAG_SET",      0xF79734D90E203BC7ull, 0u /* off since wardrobe 1 */, d_f4, NULL, 0 },
    /* not a native: the text lookup (table, u32 label, bool flag, unused) -> text entry (ExtendedShops notes);
     * hash 0 = no stub check, only its known first bytes */
    { "text lookup",          0, 0x037580D0u, (qol_handler)(uintptr_t)d_text, NULL, 0 },
};

static int install(hook_t *h, uint8_t *page) {
    uint64_t fn = g_base + h->rva;
    uint8_t b[0x100];
    if (!rd(fn, b, sizeof b)) { qlog("hook %s: handler not readable", h->name); return 0; }
    if (h->hash && !stub_has_hash(b, sizeof b, h->hash)) { qlog("hook %s: handler at +0x%X is not this native here - left alone", h->name, h->rva); return 0; }
    uint8_t patch[8];
    int len = qol_build_hook(fn, b, sizeof b, page, (uint64_t)(uintptr_t)h->detour, patch);
    if (!len) {
        qlog("hook %s: unknown first bytes %02X %02X %02X %02X %02X %02X %02X %02X (another mod hooked it?) - left alone", h->name,
             b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
        return 0;
    }
    h->orig = (qol_handler)(uintptr_t)(page + 16);
    FlushInstructionCache(GetCurrentProcess(), page, 64);
    DWORD old;
    if (!VirtualProtect((void *)(uintptr_t)fn, 8, PAGE_EXECUTE_READWRITE, &old)) { qlog("hook %s: VirtualProtect failed %lu", h->name, GetLastError()); return 0; }
    if ((fn & 7) == 0 && len <= 8) {
        /* one 8-byte store: a thread running the function meanwhile sees the old or the new start, never half */
        uint64_t word;
        memcpy(&word, (void *)(uintptr_t)fn, 8);
        memcpy(&word, patch, (size_t)len);
        InterlockedExchange64((volatile LONG64 *)(uintptr_t)fn, (LONG64)word);
    } else {
        memcpy((void *)(uintptr_t)fn, patch, (size_t)len);
    }
    VirtualProtect((void *)(uintptr_t)fn, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)(uintptr_t)fn, (SIZE_T)len);
    h->on = 1;
    qlog("hook %s: on (handler +0x%X, prologue %d bytes)", h->name, h->rva, len);
    return 1;
}

/* ------------------------------------------------------------------ repeat filter */
/* The menu asks the same questions many times a second: a question is written in full the first
 * time, then at most every 5 s as "again". */
#define SEEN 4096
static struct { uint64_t key; double at; uint32_t n; } g_seen[SEEN];

static uint64_t mix(uint64_t h, uint64_t v) { h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); return h; }

/* 0 = new (write all), 1 = again (one line), 2 = say nothing */
static int seen(uint64_t key, uint32_t *count, double window) {
    uint32_t i = (uint32_t)(key ^ key >> 29) & (SEEN - 1);
    double t = now_s();
    for (int k = 0; k < 16; k++, i = (i + 1) & (SEEN - 1)) {
        if (g_seen[i].key == key) {
            g_seen[i].n++;
            *count = g_seen[i].n;
            if (t - g_seen[i].at < window) return 2;
            g_seen[i].at = t;
            return 1;
        }
        if (!g_seen[i].key) { g_seen[i].key = key; g_seen[i].at = t; g_seen[i].n = 1; *count = 1; return 0; }
    }
    *count = 0;
    return 0;   /* table full here: just write it */
}

static int hex_u32s(char *o, size_t cap, uint64_t p, int n) {
    int w = 0;
    for (int i = 0; i < n; i++) {
        uint32_t v;
        if (!rd(p + (uint64_t)i * 4, &v, 4)) { w += snprintf(o + w, cap - w, "?"); break; }
        w += snprintf(o + w, cap - w, "%08X ", v);
    }
    return w;
}

/* item keys of n entries (stride bytes apart, key = first u32), wrapped over several log lines */
static void log_keys(const char *head, uint64_t p, uint32_t n, uint32_t stride) {
    char line[1100];
    int o = snprintf(line, sizeof line, "    %s", head);
    uint32_t shown = n > 600 ? 600 : n;
    for (uint32_t i = 0; i < shown; i++) {
        uint32_t k;
        if (!rd(p + (uint64_t)i * stride, &k, 4)) { o += snprintf(line + o, sizeof line - o, "(unreadable)"); break; }
        o += snprintf(line + o, sizeof line - o, "%08X ", k);
        if (o > 1000) { vlog("%s", line); o = snprintf(line, sizeof line, "      "); }
    }
    if (shown < n) o += snprintf(line + o, sizeof line - o, "... (%u more)", n - shown);
    vlog("%s", line);
}

/* first time a shop type is opened: its tree into qol.log */
#define TYPES_SEEN 64
static uint32_t g_type_seen[TYPES_SEEN];
static int g_type_n;
static void tree_once(uint32_t type) {
    if (!g_debug) return;
    for (int i = 0; i < g_type_n; i++) if (g_type_seen[i] == type) return;
    if (g_type_n < TYPES_SEEN) g_type_seen[g_type_n++] = type;
    uint64_t t = qol_find_type(rd, g_base, type);
    if (!t) { vlog("  (shop type %08X is not in the catalog)", type); return; }
    vlog("  tree of this shop type, first time it is opened:");
    qol_tally tl = qol_dump_type(rd, out_log, NULL, t, 0);
    vlog("  (%d nodes, %d with items, %d items)", tl.nodes, tl.leaves, tl.items);
}

/* ------------------------------------------------------------------ detours */
static void args_text(char *o, size_t cap, const qol_ctx *c) {
    int w = 0;
    int n = c->argc < 0 ? 0 : c->argc > 8 ? 8 : c->argc;
    for (int i = 0; i < n; i++) w += snprintf(o + w, cap - w, "%llX ", (unsigned long long)c->args[i]);
}

/* _ITEMDATABASE_GET_ITEM_SUBSETS(u32 shop type, path of node keys, ?) -> the tabs of the open node */
static void d_subsets_log(qol_ctx *c);
static void d_subsets(qol_ctx *c) {
    g_hooks[H_SUBSETS].orig(c);
    EnterCriticalSection(&g_det_cs);
    d_subsets_log(c);
    LeaveCriticalSection(&g_det_cs);
}
/* The path (args[1], scout 1): +0x08 u32 number of keys, +0x28 the keys (u32 each), e.g. [44C6B5A1 child].
 * A rack makes the script ask for the tabs of every node under the store's root (~240) within a frame or
 * two: such a run is written as ONE "TABS run" line with every key asked, when it ends. */
#define RUN_MAX 1024
static struct { uint32_t type, depth, parent; int n, with_tabs; double last, first; uint32_t keys[RUN_MAX]; } g_run;

static void agg_flush(void);
static qol_rack g_rack;
static qol_tabset g_ts[4];   /* wardrobe 4: per shop type, the racks that are tab rows now */
static double g_tab_burst_last = -1e9;
static uint32_t g_tab_burst_rack, g_tab_burst_type;
static int g_all_racks = 1, g_tabs = 1;
static int g_all_stores = 1, g_extra_tabs = 1, g_other_shops = 0, g_max_nodes = 800, g_max_items = 1500, g_everything = 1, g_max_tiles = 700;
static int is_clothing(uint32_t type) { return type == 0x39C5D33Fu || type == 0x9D28EA9Cu; }   /* Jason, Lucia */

/* everything on sale anywhere for a shop type; read once, again when the game loads another catalog */
static qol_union g_union[16];
static int g_union_next;
static const qol_union *union_of(uint32_t type) {
    if (!g_all_stores || !(is_clothing(type) || g_other_shops)) return NULL;
    uint64_t cat = 0;
    if (!rd(g_base + QOL_RVA_CATALOG, &cat, 8) || !cat) return NULL;
    qol_union *u = NULL;
    for (int i = 0; i < 16; i++) if (g_union[i].type == type) { u = &g_union[i]; break; }
    if (u && u->cat == cat) return u;
    if (!u) u = &g_union[g_union_next++ & 15];
    if (!qol_union_build(rd, g_base, type, u)) { memset(u, 0, sizeof *u); return NULL; }
    qlog("all stores: shop type %08X: %d pieces on sale somewhere", type, u->n);
    return u;
}
static void run_flush(void) {
    if (!g_run.n) return;
    agg_flush();   /* what was asked before this run */
    char line[1100];
    int o = snprintf(line, sizeof line, "TABS run: type %08X, %d nodes under %08X (path depth %u), %d answered with tabs, %.2f s:",
                     g_run.type, g_run.n, g_run.parent, g_run.depth, g_run.with_tabs, g_run.last - g_run.first);
    vlog("%s", line);
    o = snprintf(line, sizeof line, "    ");
    for (int i = 0; i < g_run.n && i < RUN_MAX; i++) {
        o += snprintf(line + o, sizeof line - o, "%08X ", g_run.keys[i]);
        if (o > 1000) { vlog("%s", line); o = snprintf(line, sizeof line, "    "); }
    }
    if (o > 4) vlog("%s", line);
    qol_rack_run_ended(&g_rack, g_run.type, g_run.depth, g_run.n, g_run.last);
    g_run.n = 0;
}

static void d_subsets_log(qol_ctx *c) {
    uint32_t type = (uint32_t)c->args[0];
    uint64_t a1 = c->argc > 1 ? c->args[1] : 0;
    uint32_t depth = 0, keys[8] = { 0 };
    if (a1 > 0x10000 && rd(a1 + 8, &depth, 4) && depth <= 8 && depth) rd(a1 + 0x28, keys, depth * 4);
    if (depth > 8) depth = 0;
    /* tabs in the answer: ret[1] low half (0 for most nodes in scout 1) */
    int with_tabs = (uint32_t)c->ret[1] != 0;
    double t = now_s();
    if (depth >= 2) {
        uint32_t parent = keys[depth - 2];
        if (g_run.n && (g_run.type != type || g_run.depth != depth || g_run.parent != parent || t - g_run.last > 0.5)) run_flush();
        if (!g_run.n) { g_run.type = type; g_run.depth = depth; g_run.parent = parent; g_run.first = t; g_run.with_tabs = 0; }
        if (g_run.n < RUN_MAX) g_run.keys[g_run.n] = keys[depth - 1];
        g_run.n++;
        g_run.with_tabs += with_tabs;
        g_run.last = t;
        return;
    }
    run_flush();
    char k[120] = "";
    int o = 0;
    for (uint32_t i = 0; i < depth; i++) o += snprintf(k + o, sizeof k - o, "%08X ", keys[i]);
    vlog("TABS asked: type %08X, path of %u keys [%s], answer %016llX %016llX", type, depth, k, (unsigned long long)c->ret[0],
         (unsigned long long)c->ret[1]);
    tree_once(type);
}

/* _ITEMDATABASE_GET_ITEM_SET_ENTRIES(u32 shop type, u32 node, i32) -> span {entries, u32 count, u32 stride=24} */
typedef struct store_racks store_racks;
static const store_racks *racks_of(uint32_t type, uint32_t list);
static qol_spread *g_plan[256];
static int g_nplan;
static struct { uint32_t type, list; } g_last[4];   /* the store asked about last, per clothing type */
static void note_store(uint32_t type, uint32_t list) {
    for (int i = 0; i < 4; i++) if (g_last[i].type == type || !g_last[i].type) { g_last[i].type = type; g_last[i].list = list; return; }
}
static qol_spread *plan_of(uint32_t type);
static void d_set_entries_log(qol_ctx *c);
static void wardrobe(qol_ctx *c);
static void d_set_entries(qol_ctx *c) {
    g_hooks[H_SET_ENTRIES].orig(c);
    EnterCriticalSection(&g_det_cs);
    run_flush();
    d_set_entries_log(c);   /* the game's own answer */
    wardrobe(c);
    LeaveCriticalSection(&g_det_cs);
}

/* every item of the character's clothing type, read from the tree once per type */
#define ALL_CAP 8000
static struct { uint32_t type; int n; qol_entry *e; } g_all[4];
static const qol_entry *all_items(uint32_t type, int *n) {
    for (int i = 0; i < 4; i++) if (g_all[i].e && g_all[i].type == type) { *n = g_all[i].n; return g_all[i].e; }
    uint64_t t = qol_find_type(rd, g_base, type);
    if (!t) return NULL;
    qol_entry *e = (qol_entry *)malloc(sizeof(qol_entry) * ALL_CAP);
    if (!e) return NULL;
    int k = qol_collect(rd, t, (uint8_t *)e, ALL_CAP);
    if (k <= 0) { free(e); return NULL; }
    for (int i = 0; i < 4; i++)
        if (!g_all[i].e) { g_all[i].type = type; g_all[i].n = k; g_all[i].e = e; *n = k; vlog("wardrobe: shop type %08X holds %d items in all", type, k); return e; }
    free(e);
    return NULL;
}

/* The open rack's item question gets every item of the type, its own first; the game's store check
 * (IS_SOURCE_LIST_ITEM with this store) then keeps what this store sells. The list handed out stays
 * allocated: the menu keeps reading the span it was given. */
static struct { uint32_t type, node; int n; qol_entry *e; } g_given;
static void wardrobe(qol_ctx *c) {
    if (!g_all_racks || c->argc < 2) return;
    uint32_t type = (uint32_t)c->args[0], node = (uint32_t)c->args[1];
    int was_open = g_rack.open && g_rack.open_type == type && g_rack.open_node == node;
    if (g_tabs) {
        qol_rack_items(&g_rack, type, node, now_s());   /* keeps the open-rack tracking for the store check */
        double t = now_s();
        for (int i = 0; i < 4; i++) {
            uint32_t r = qol_tabs_rack_of(&g_ts[i], type, node);
            if (r) {   /* one of our tabs: a menu is opening. The first tab of a burst is the opened rack's own. */
                if (t - g_tab_burst_last > 0.3) { g_tab_burst_rack = r; g_tab_burst_type = type; }
                g_tab_burst_last = t;
                if ((uint32_t)c->ret[1] == 0) vlog("tabs: tab %08X (rack %08X) not found by the game", node, r);
                continue;
            }
            const qol_saved *v = qol_tabs_saved(&g_ts[i], type, node);
            if (!v || (uint32_t)c->ret[1] != 0) continue;
            /* A rack that is a tab row has 0 items in the tree. Right after its menu asked its tabs, it gets 0
             * (handing its list put the opened rack's items into every tab, wardrobe 7). Any other time (the
             * game deciding whether the rack can be used: wardrobe 8 lost the prompt) it gets the store's part. */
            int in_menu = node == g_tab_burst_rack && type == g_tab_burst_type && t - g_tab_burst_last < 0.5;
            uint16_t k = v->store_n ? v->store_n : v->nitems;
            if (in_menu) { vlog("tabs: rack %08X asked for its items while its menu opens: none", node); continue; }
            c->ret[0] = v->items;
            c->ret[1] = ((uint64_t)sizeof(qol_entry) << 32) | k;
            uint32_t cnt;
            if (seen(mix(mix(9, type), node), &cnt, 5.0) != 2) vlog("tabs: rack %08X asked for its items: this store's %u handed", node, k);
        }
        return;
    }
    if (g_all_stores) {
        if (!is_clothing(type) || !qol_rack_items(&g_rack, type, node, now_s())) return;
        uint32_t n = (uint32_t)c->ret[1], cnt;
        int first = seen(mix(mix(11, type), node), &cnt, 2.0) != 2;
        qol_spread *s = g_everything ? plan_of(type) : NULL;
        int r = s ? qol_spread_rack(s, node) : -1;
        if (r < 0 || !s->nx[r] || n > 4096 || (n && (uint32_t)(c->ret[1] >> 32) != sizeof(qol_entry))) {
            if (first) qlog("rack opened: type %08X kind %08X, %u pieces of its own kind only (%s)", type, node, n, !s ? "store not known yet" : r < 0 ? "rack not in the store's list" : "nothing to add");
            return;
        }
        if (!s->out[r] || s->out_own[r] != (int)n) {   /* its own pieces first, then the other kinds */
            qol_entry *own = (qol_entry *)malloc(sizeof(qol_entry) * (n + 1)), *out = (qol_entry *)malloc(sizeof(qol_entry) * (n + s->nx[r]));
            if (!own || !out || (n && !rd(c->ret[0], own, sizeof(qol_entry) * n))) { free(own); free(out); return; }
            s->nout[r] = qol_merge(own, (int)n, s->x[r], s->nx[r], out, (int)n + s->nx[r]);
            s->out[r] = out; s->out_own[r] = (int)n;   /* an older list is kept: the menu may still read it */
            free(own);
        }
        c->ret[0] = (uint64_t)(uintptr_t)s->out[r];
        c->ret[1] = ((uint64_t)sizeof(qol_entry) << 32) | (uint32_t)s->nout[r];
        if (first) qlog("rack opened: type %08X kind %08X, %u of its own kind + %d of other kinds", type, node, n, s->nout[r] - (int)n);
        return;
    }
    if (!qol_rack_items(&g_rack, type, node, now_s())) return;
    uint64_t p = c->ret[0];
    uint32_t n_own = (uint32_t)c->ret[1], stride = (uint32_t)(c->ret[1] >> 32);
    if (n_own && stride != sizeof(qol_entry)) { qlog("wardrobe: rack %08X answers with stride %u, left alone", node, stride); return; }
    if (n_own > 4096) return;
    if (!(was_open && g_given.e && g_given.type == type && g_given.node == node)) {
        int n_all = 0;
        const qol_entry *all = all_items(type, &n_all);
        if (!all) { qlog("wardrobe: shop type %08X not readable, rack left as it is", type); return; }
        qol_entry *own = n_own ? (qol_entry *)malloc(sizeof(qol_entry) * n_own) : NULL;
        if (n_own && (!own || !rd(p, own, sizeof(qol_entry) * n_own))) { free(own); return; }
        qol_entry *out = (qol_entry *)malloc(sizeof(qol_entry) * (n_own + n_all));
        if (!out) { free(own); return; }
        int n = qol_merge(own, (int)n_own, all, n_all, out, (int)(n_own + n_all));
        free(own);
        g_given.type = type; g_given.node = node; g_given.n = n; g_given.e = out;   /* the old list is kept (never freed) */
        vlog("RACK opened: type %08X node %08X, its own %u items -> handed %d items of every rack; the store check keeps this store's",
             type, node, n_own, n);
    }
    c->ret[0] = (uint64_t)(uintptr_t)g_given.e;
    c->ret[1] = ((uint64_t)sizeof(qol_entry) << 32) | (uint32_t)g_given.n;
}
static void d_set_entries_log(qol_ctx *c) {
    run_flush();
    uint32_t type = (uint32_t)c->args[0], node = c->argc > 1 ? (uint32_t)c->args[1] : 0;
    uint64_t p = c->ret[0];
    uint32_t cnt = (uint32_t)c->ret[1], stride = (uint32_t)(c->ret[1] >> 32);
    uint32_t n, n2;
    if (seen(mix(mix(4, type), node), &n, 1.0) == 2) return;          /* the same question within 1 s */
    int first = seen(mix(mix(2, type), node), &n2, 1e30) == 0;        /* keys only the first time */
    vlog("ITEMS: type %08X node %08X -> %u items%s", type, node, cnt, first ? "" : " (keys above)");
    if (first && p > 0x10000 && cnt && stride >= 4 && stride <= 64) {
        char e[120] = "";
        hex_u32s(e, sizeof e, p, stride / 4 > 6 ? 6 : stride / 4);
        vlog("    first entry: %s", e);
        log_keys("keys: ", p, cnt, stride);
    }
    tree_once(type);
}

/* _ITEMDATABASE_GET_ITEM_SOURCE_LIST(u32 list, out*, u32) -> bool; out = {u32 key, pad, u64 *entries, u32 count, u32 stride} */
static void d_source_list_log(qol_ctx *c);
static void d_source_list(qol_ctx *c) {
    g_hooks[H_SOURCE_LIST].orig(c);
    EnterCriticalSection(&g_det_cs);
    d_source_list_log(c);
    LeaveCriticalSection(&g_det_cs);
}
static void d_source_list_log(qol_ctx *c) {
    run_flush();
    uint64_t key = mix(mix(3, c->args[0]), c->argc > 2 ? c->args[2] : 0);
    uint32_t n;
    int s = seen(key, &n, 5.0);
    if (s == 2) return;
    uint32_t list = (uint32_t)c->args[0];
    int ok = (int)(c->ret[0] & 0xFF);
    uint8_t out[24] = { 0 };
    int out_ok = c->argc > 1 && ok && rd(c->args[1], out, sizeof out);
    uint64_t ents = 0; uint32_t cnt = 0, stride = 0;
    if (out_ok) { memcpy(&ents, out + 8, 8); memcpy(&cnt, out + 16, 4); memcpy(&stride, out + 20, 4); }
    if (s == 1) { vlog("LIST again: list %08X -> %s, %u items (asked %u times)", list, ok ? "yes" : "no", cnt, n); return; }
    char a[200] = "";
    args_text(a, sizeof a, c);
    vlog("LIST asked: list %08X args [%s] -> %s, %u items, stride %u", list, a, ok ? "yes" : "no", cnt, stride);
    if (out_ok && ents && cnt && stride >= 4 && stride <= 64) log_keys("keys: ", ents, cnt, stride);
}

/* ------------------------------------------------------------------ yes/no questions (scout 3)
 * Called for many items in a row; counted per question kind and its other arguments, written as one
 * summary when a rack run ends (run_flush) or after 1.5 s of quiet. Item = args[0] (low 32 bits). */
#define AGG_N 256
#define AGG_YES 64
#define AGG_NO 24
typedef struct { int hook; uint64_t g1, g2; uint32_t yes, no; int ny, nn; uint32_t yk[AGG_YES], nk[AGG_NO]; } agg_t;
static agg_t g_agg[AGG_N];
static int g_agg_n, g_agg_lost;
static double g_agg_last, g_agg_first;

static void add_key(uint32_t *arr, int *n, int cap, uint32_t k) {
    for (int i = 0; i < *n; i++) if (arr[i] == k) return;
    if (*n < cap) arr[(*n)++] = k;
}

static uint32_t g_widened, g_asked_again, g_tab_asks;
static void agg_flush(void) {
    if (!g_agg_n) return;
    vlog("QUESTIONS since the last summary (%d kinds%s); store check asked again for any rack %u times, %u more items shown:", g_agg_n,
         g_agg_lost ? ", some not counted: table full" : "", g_asked_again, g_widened);
    if (g_tab_asks) vlog("    store check asked for one of our tabs %u times (answered for its rack)", g_tab_asks);
    g_asked_again = g_widened = g_tab_asks = 0;
    for (int i = 0; i < g_agg_n; i++) {
        agg_t *a = &g_agg[i];
        char line[1100];
        int o = snprintf(line, sizeof line, "  %s(item, %llX, %llX): yes %u, no %u | yes:", g_hooks[a->hook].name, (unsigned long long)a->g1,
                         (unsigned long long)a->g2, a->yes, a->no);
        for (int k = 0; k < a->ny; k++) o += snprintf(line + o, sizeof line - o, " %08X", a->yk[k]);
        if ((int)a->yes > a->ny) o += snprintf(line + o, sizeof line - o, " ...");
        o += snprintf(line + o, sizeof line - o, " | no:");
        for (int k = 0; k < a->nn; k++) o += snprintf(line + o, sizeof line - o, " %08X", a->nk[k]);
        if ((int)a->no > a->nn) o += snprintf(line + o, sizeof line - o, " ...");
        vlog("%s", line);
    }
    g_agg_n = 0;
    g_agg_lost = 0;
}

static void agg_add(int hook, qol_ctx *c) {
    if (!g_debug) return;   /* only for the research log */
    uint64_t g1 = c->argc > 1 ? c->args[1] : 0, g2 = c->argc > 2 ? c->args[2] : 0;
    if (hook == H_F0 && c->argc > 3) { g1 = (c->args[1] << 32) | (uint32_t)c->args[2]; g2 = (uint32_t)c->args[3]; }   /* type:list, rack */
    uint32_t item = (uint32_t)c->args[0];
    int yes = (c->ret[0] & 0xFF) != 0;
    agg_t *a = NULL;
    for (int i = 0; i < g_agg_n; i++)
        if (g_agg[i].hook == hook && g_agg[i].g1 == g1 && g_agg[i].g2 == g2) { a = &g_agg[i]; break; }
    if (!a) {
        if (g_agg_n >= AGG_N) { g_agg_lost = 1; return; }
        if (!g_agg_n) g_agg_first = now_s();
        a = &g_agg[g_agg_n++];
        memset(a, 0, sizeof *a);
        a->hook = hook; a->g1 = g1; a->g2 = g2;
    }
    if (yes) { a->yes++; add_key(a->yk, &a->ny, AGG_YES, item); }
    else { a->no++; add_key(a->nk, &a->nn, AGG_NO, item); }
    g_agg_last = now_s();
}

#define FILTER_DETOUR(fn, idx) \
    static void fn(qol_ctx *c) { \
        g_hooks[idx].orig(c); \
        if (c->argc < 1) return; \
        EnterCriticalSection(&g_det_cs); \
        agg_add(idx, c); \
        LeaveCriticalSection(&g_det_cs); \
    }
/* IS_SOURCE_LIST_ITEM(item, type, store list, rack node): the store's stock is {item, rack} pairs, so for an
 * open rack the game asks "sold on THIS rack". With all_racks the open rack's "no" is asked again for rack 0 =
 * "sold on any rack of this store" (the game's own lists, the game's own check). */
static void stock_once(uint32_t type, uint32_t list);
/* a store's own racks = the racks of its list's also-sold pairs */
struct store_racks { uint32_t type, list; int n; uint32_t r[64]; };
static store_racks g_sr[8];
static int g_sr_n;
static const store_racks *racks_of(uint32_t type, uint32_t list) {
    for (int i = 0; i < g_sr_n; i++) if (g_sr[i].type == type && g_sr[i].list == list) return &g_sr[i];
    qol_stock st;
    if (!qol_read_stock(rd, g_base, type, list, &st)) return NULL;
    store_racks *sr = &g_sr[g_sr_n < 8 ? g_sr_n++ : 7];
    memset(sr, 0, sizeof *sr);
    sr->type = type; sr->list = list;
    for (uint32_t i = 0; i < st.also.n; i++) {
        uint32_t pr[2];
        if (!rd(st.also.pairs + i * 8ull, pr, 8)) break;
        sr->n = qol_add_rack(sr->r, sr->n, 64, pr[1]);
    }
    vlog("store list %08X: %d racks of its own", list, sr->n);
    return sr;
}
/* the shared-out kinds of the store asked about last; NULL while none is known */
static qol_spread *plan_of(uint32_t type) {
    uint32_t list = 0;
    uint64_t cat = 0;
    for (int i = 0; i < 4; i++) if (g_last[i].type == type) list = g_last[i].list;
    if (!list || !rd(g_base + QOL_RVA_CATALOG, &cat, 8)) return NULL;
    for (int i = 0; i < g_nplan; i++) if (g_plan[i]->type == type && g_plan[i]->list == list && g_plan[i]->cat == cat) return g_plan[i];
    if (g_nplan >= 256) return NULL;
    const store_racks *sr = racks_of(type, list);
    const qol_union *u = union_of(type);
    qol_spread *s = sr && sr->n && u ? (qol_spread *)malloc(sizeof *s) : NULL;
    if (!s) return NULL;
    if (!qol_spread_build(rd, g_base, type, list, sr->r, sr->n, u, g_max_tiles, s)) { free(s); return NULL; }
    s->cat = cat;
    g_plan[g_nplan++] = s;
    int most = 0;
    for (int i = 0; i < s->n; i++) if (s->own[i] + s->nx[i] > most) most = s->own[i] + s->nx[i];
    qlog("categories: type %08X store %08X: %d pieces of this character, %d wardrobe sections, %d racks (longest %d pieces); no rack of their category: %d kinds, %d pieces; no room: %d kinds, %d pieces",
         type, list, s->total, s->sections, s->n, most, s->left_kinds, s->left_pieces, s->full_kinds, s->full_pieces);
    for (int i = 0; i < s->n; i++) qlog("    rack %08X: section %d, %d of its kind + %d of its category", s->rack[i], s->section[i], s->own[i], s->nx[i]);
    return s;
}
/* ---- tabs (wardrobe 4): per shop type the store whose racks are tab rows now */
static int wr(uint64_t a, const void *src, size_t n) {
    SIZE_T got = 0;
    return WriteProcessMemory(GetCurrentProcess(), (void *)(uintptr_t)a, src, n, &got) && got == n;
}
static int g_ts_builds;
static void tabs_for(uint32_t type, uint32_t list, const store_racks *sr) {
    qol_tabset *ts = NULL;
    for (int i = 0; i < 4; i++) if (g_ts[i].type == type) { ts = &g_ts[i]; break; }
    if (!ts) for (int i = 0; i < 4; i++) if (!g_ts[i].type) { ts = &g_ts[i]; break; }
    if (!ts || (ts->type == type && ts->list == list)) return;
    if (g_ts_builds >= 5000) {   /* ~3 KB never freed per store change */   /* lists flipping back and forth: stop changing the tree */
        if (g_ts_builds++ == 5000) { qlog("tabs: 5000 store changes, tabs off for this session"); for (int i = 0; i < 4; i++) qol_tabs_restore(wr, &g_ts[i]); }
        return;
    }
    g_ts_builds++;
    int had = ts->n;
    qol_tabs_restore(wr, ts);
    qol_stock st;
    int have_stock = qol_read_stock(rd, g_base, type, list, &st);
    qol_all all = { union_of(type), g_extra_tabs, g_max_nodes, g_max_items, 0, 0, 0 };
    int n = sr ? qol_tabs_build(rd, wr, g_base, type, list, sr->r, sr->n, have_stock ? &st : NULL, &all, ts) : 0;
    ts->type = type; ts->list = list;
    qlog("tabs: type %08X store list %08X: %d racks are tab rows now (%d put back); %d tabs with %d pieces, %d more kinds left out", type, list, n, had,
         all.tabs, all.items, all.left_out);
}

/* A tab's title: the text lookup asked for a tab key is asked for its rack's key instead. Lock-free: g_ts only
 * grows or is rewritten on the script thread; a stale read only gives one wrong title. */
typedef void *(*text_fn)(void *, uint32_t, uint64_t, void *);
static volatile LONG g_text_logged;
static void *d_text(void *table, uint32_t label, uint64_t flag, void *unused) {
    uint32_t use = label;
    if (g_tabs)
        for (int i = 0; i < 4 && use == label; i++)
            for (int k = 0; k < g_ts[i].n; k++)
                if (qol_tab_key(g_ts[i].s[k].key) == label) { use = g_ts[i].s[k].key; break; }
    void *r = ((text_fn)(uintptr_t)g_hooks[H_TEXT].orig)(table, use, flag, unused);
    if (use != label && InterlockedIncrement(&g_text_logged) <= 40)
        vlog("text: title of tab %08X asked (flag %u) -> rack %08X's text %s", label, (unsigned)(flag & 0xFF), use, r ? "found" : "MISSING");
    return r;
}

static uint32_t tab_rack(uint32_t type, uint32_t tab) {
    for (int i = 0; i < 4; i++) { uint32_t r = qol_tabs_rack_of(&g_ts[i], type, tab); if (r) return r; }
    return 0;
}
static void d_f0(qol_ctx *c) {
    if (c->argc < 4) { g_hooks[H_F0].orig(c); return; }
    EnterCriticalSection(&g_det_cs);
    uint32_t type = (uint32_t)c->args[1], rack = (uint32_t)c->args[3];
    if (is_clothing(type) && c->args[2]) note_store(type, (uint32_t)c->args[2]);
    if (g_all_racks && g_tabs && is_clothing(type)) tabs_for(type, (uint32_t)c->args[2], racks_of(type, (uint32_t)c->args[2]));
    /* a tab of ours: the store's stock of its rack */
    uint32_t tr = (g_all_racks && g_tabs && rack) ? tab_rack(type, rack) : 0;
    if (tr) { c->args[3] = tr; g_tab_asks++; }
    g_hooks[H_F0].orig(c);
    if (tr) c->args[3] = rack;
    if (g_all_racks && rack && !(c->ret[0] & 0xFF)) {   /* not sold here: sold in any other store? */
        /* Only for a rack this store has (or one of our tabs). On entering, the store script asks about all ~250 kinds
         * of the tree; version 1 said yes to every one of them, so the script kept the whole game's stock. */
        const qol_union *u = union_of(type);
        int mine = tr != 0;
        if (u && !mine) {
            const store_racks *sr = racks_of(type, (uint32_t)c->args[2]);
            for (int i = 0; sr && i < sr->n && !mine; i++) mine = sr->r[i] == rack;
        }
        if (u && mine && qol_union_sells(u, (uint32_t)c->args[0], tr ? tr : rack)) { c->ret[0] = 1; g_widened++; }
        else if (u && !g_tabs && g_everything && g_rack.open && g_rack.open_type == type && g_rack.open_node == rack) {
            const qol_spread *s = plan_of(type);   /* a piece of another kind handed to the open rack */
            if (s && qol_spread_has(s, rack, (uint32_t)c->args[0])) c->ret[0] = 1;
        }
    }
    if (!g_tabs && !g_all_stores && !(c->ret[0] & 0xFF) && g_all_racks && rack && g_rack.open && type == g_rack.open_type) {
        /* only the racks this store has: the every-store part of the lists holds racks (body armour ...) a
         * store may not have */
        const store_racks *sr = racks_of(type, (uint32_t)c->args[2]);
        uint64_t keep = c->args[3];
        for (int i = 0; sr && i < sr->n && !(c->ret[0] & 0xFF); i++) {
            if (sr->r[i] == (uint32_t)keep) continue;
            c->args[3] = sr->r[i];
            g_hooks[H_F0].orig(c);
        }
        c->args[3] = keep;
        g_asked_again++;
        if (c->ret[0] & 0xFF) g_widened++;
    }
    agg_add(H_F0, c);
    stock_once(type, (uint32_t)c->args[2]);
    LeaveCriticalSection(&g_det_cs);
}

/* the store's stock, rack by rack, once per (type, list): for the tab version later */
static void stock_once(uint32_t type, uint32_t list) {
    uint32_t n;
    if (seen(mix(mix(7, type), list), &n, 1e30)) return;
    qol_stock st;
    if (!qol_read_stock(rd, g_base, type, list, &st)) return;
    vlog("STOCK type %08X list %08X: every-store pairs %u, also-sold %u, not-sold %u", type, list, st.base.n, st.also.n, st.nots.n);
    const qol_pairs *parts[3] = { &st.base, &st.also, &st.nots };
    const char *names[3] = { "every-store", "also-sold", "not-sold" };
    for (int p = 0; p < 3; p++) {
        enum { MAXR = 256 };
        uint32_t racks[MAXR], cnt[MAXR];
        int nr = 0;
        for (uint32_t i = 0; i < parts[p]->n; i++) {
            uint32_t pr[2];
            if (!rd(parts[p]->pairs + i * 8ull, pr, 8)) break;
            int k = 0;
            while (k < nr && racks[k] != pr[1]) k++;
            if (k == nr) { if (nr == MAXR) continue; racks[nr] = pr[1]; cnt[nr++] = 0; }
            cnt[k]++;
        }
        char line[1100];
        int o = snprintf(line, sizeof line, "    %s by rack (%d racks):", names[p], nr);
        for (int k = 0; k < nr; k++) {
            o += snprintf(line + o, sizeof line - o, " %08X:%u", racks[k], cnt[k]);
            if (o > 1000) { vlog("%s", line); o = snprintf(line, sizeof line, "     "); }
        }
        if (o > 6) vlog("%s", line);
    }
}
FILTER_DETOUR(d_f1, H_F1)
FILTER_DETOUR(d_f2, H_F2)
FILTER_DETOUR(d_f3, H_F3)
FILTER_DETOUR(d_f4, H_F4)

/* ------------------------------------------------------------------ crash notes */
/* The first faults inside the game's code go to the log (where, which address, the stack); nothing is handled. */
static volatile LONG g_faults;
static LONG WINAPI on_fault(EXCEPTION_POINTERS *x) {
    DWORD code = x->ExceptionRecord->ExceptionCode;
    uint64_t rip = x->ContextRecord->Rip, sp = x->ContextRecord->Rsp;
    if ((code != 0xC0000005u && code != 0x80000003u) || !g_base || rip < g_base || rip >= g_base + IMAGE_MIN_SIZE) return 0;
    if (InterlockedIncrement(&g_faults) > 4) return 0;
    char line[700];
    int o = snprintf(line, sizeof line, "FAULT %08lX at game+0x%llX, address %llX, rsp %llX; game code on the stack:", code,
                     (unsigned long long)(rip - g_base), x->ExceptionRecord->NumberParameters > 1 ? (unsigned long long)x->ExceptionRecord->ExceptionInformation[1] : 0ull,
                     (unsigned long long)sp);
    for (int i = 0, k = 0; i < 400 && k < 24; i++) {
        uint64_t v;
        if (!rd(sp + i * 8ull, &v, 8)) break;
        if (v > g_base + 0x1000 && v < g_base + 0x06000000ull) { o += snprintf(line + o, sizeof line - o, " +%llX", (unsigned long long)(v - g_base)); k++; }
    }
    qlog("%s", line);
    return 0;
}

/* ------------------------------------------------------------------ start */
static void dump_catalog(void) {
    uint64_t types; uint16_t n;
    if (!qol_catalog_types(rd, g_base, &types, &n)) return;
    g_cat = open_in_dir(L"AnyRack-catalog.txt", L"AnyRack-catalog.prev.txt");
    if (!g_cat) { qlog("catalog: could not write qol-catalog.txt"); return; }
    fprintf(g_cat, "Shop catalog of GTA VI 1.0.2.1 as qol.dll %s read it (%u shop types). Item key = first value.\n\n", QOL_VERSION, n);
    qlog("catalog: %u shop types (summary; every item is in qol-catalog.txt):", n);
    for (int i = 0; i < n; i++) {
        uint64_t t = types + (uint64_t)i * QOL_TYPE_BYTES;
        qol_tally tl = qol_dump_type(rd, out_cat, NULL, t, 1);
        fprintf(g_cat, "\n");
        uint32_t k = 0, roots = 0;
        rd(t, &k, 4);
        rd(t + 0x10, &roots, 2);
        qlog("  type %08X: %u roots, %d nodes, %d with items, %d items", k, roots & 0xFFFF, tl.nodes, tl.leaves, tl.items);
    }
    fclose(g_cat);
    g_cat = NULL;
    qlog("catalog: written");
}

static void read_config(void) {
    wchar_t ini[MAX_PATH];
    _snwprintf(ini, MAX_PATH, L"%s\\%s.ini", g_dir, g_name);
    if (GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES) {
        FILE *f = _wfopen(ini, L"w");
        if (f) {
            fprintf(f, "; read when the game starts\n[wardrobe]\nall_racks=1\ntabs=0\nall_stores=1\nextra_tabs=0\nother_shops=0\neverything=1\nmax_tiles=700\nmax_nodes=800\nmax_items=1500\ndebug=0\n");
            fclose(f);
        }
    }
    g_all_racks = GetPrivateProfileIntW(L"wardrobe", L"all_racks", 1, ini) != 0;
    g_tabs = GetPrivateProfileIntW(L"wardrobe", L"tabs", 1, ini) != 0;
    g_all_stores = GetPrivateProfileIntW(L"wardrobe", L"all_stores", 1, ini) != 0;
    g_extra_tabs = GetPrivateProfileIntW(L"wardrobe", L"extra_tabs", 1, ini) != 0;
    g_other_shops = GetPrivateProfileIntW(L"wardrobe", L"other_shops", 0, ini) != 0;
    g_max_nodes = GetPrivateProfileIntW(L"wardrobe", L"max_nodes", 800, ini);
    g_max_items = GetPrivateProfileIntW(L"wardrobe", L"max_items", 1500, ini);
    g_everything = GetPrivateProfileIntW(L"wardrobe", L"everything", 1, ini) != 0;
    g_max_tiles = GetPrivateProfileIntW(L"wardrobe", L"max_tiles", 700, ini);
    g_debug = GetPrivateProfileIntW(L"wardrobe", L"debug", 0, ini) != 0;
}

static DWORD WINAPI init_thread(LPVOID unused) {
    (void)unused;
    read_config();
    for (int i = 0; i < 1200 && !g_base; i++) {   /* up to 10 minutes */
        g_base = find_image();
        if (!g_base) Sleep(500);
    }
    if (!g_base) { qlog("game image 1.0.2.1 not found in 10 minutes - doing nothing"); return 0; }
    qlog("game image at 0x%llX", (unsigned long long)g_base);

    AddVectoredExceptionHandler(1, on_fault);
    uint8_t *page = alloc_near(g_base + 0x03E8DA00u);
    if (!page) { qlog("no free page within 2 GB of the handlers - doing nothing"); return 0; }
    int on = 0;
    int want = 0;
    for (int i = 0; i < H_COUNT; i++) {
        if (!g_hooks[i].rva) continue;
        want++;
        on += install(&g_hooks[i], page + i * 64);
    }
    qlog("%d of %d hooks on. Every rack shows the whole store: %s, as tabs: %s, debug log: %s (%ls.ini)", on, want,
         g_all_racks ? "ON" : "off", g_tabs ? "ON" : "off", g_debug ? "ON" : "off", g_name);
    qlog("pieces of all stores: %s, extra tabs: %s, other shops: %s, everything: %s (max_tiles %d), max_nodes %d, max_items %d", g_all_stores ? "ON" : "off",
         g_extra_tabs ? "ON" : "off", g_other_shops ? "ON" : "off", g_everything ? "ON" : "off", g_max_tiles, g_max_nodes, g_max_items);
    if (on < want) qlog("not every hook is on (another mod on the same natives, or another game build?) - racks may act as normal");

    /* the catalog is read once it is loaded and has stopped growing */
    uint16_t last = 0;
    int same = 0;
    for (int i = 0; i < 1800; i++) {   /* up to 60 minutes */
        uint64_t types; uint16_t n = 0;
        if (qol_catalog_types(rd, g_base, &types, &n)) {
            same = n == last ? same + 1 : 0;
            last = n;
            if (same >= 3) { if (g_debug) dump_catalog(); break; }
        }
        Sleep(2000);
    }
    for (;;) {   /* a TABS run that has ended is written within a second */
        Sleep(500);
        EnterCriticalSection(&g_det_cs);
        if (g_run.n && now_s() - g_run.last > 1.0) run_flush();
        if (g_agg_n && (now_s() - g_agg_last > 1.5 || now_s() - g_agg_first > 10.0)) agg_flush();   /* quiet, or every 10 s */
        LeaveCriticalSection(&g_det_cs);
    }
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(h);
    InitializeCriticalSection(&g_log_cs);
    InitializeCriticalSection(&g_det_cs);
    QueryPerformanceFrequency(&g_qpf);
    QueryPerformanceCounter(&g_qpc0);
    GetModuleFileNameW(h, g_dir, MAX_PATH);
    wchar_t *slash = wcsrchr(g_dir, L'\\');
    if (slash) {
        *slash = 0;
        wcsncpy(g_name, slash + 1, 63);
        g_name[63] = 0;
        wchar_t *dot = wcsrchr(g_name, L'.');
        if (dot) *dot = 0;
    }
    wchar_t lg[80], pv[90];
    _snwprintf(lg, 80, L"%s.log", g_name);
    _snwprintf(pv, 90, L"%s.prev.log", g_name);
    g_log = open_in_dir(lg, pv);
    qlog("AnyRack %s loaded (%ls.dll)", QOL_VERSION, g_name);
    HANDLE t = CreateThread(NULL, 0, init_thread, NULL, 0, NULL);
    if (t) CloseHandle(t);
    return TRUE;
}
