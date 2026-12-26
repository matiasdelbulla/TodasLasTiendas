/* qol_hook.h - inline hooks on the game's native handlers (no game data, testable on its own).
 *
 * A native handler of build 1.0.2.1 starts with a short prologue that only pushes registers and
 * moves rsp, then "cmp dword [rcx+10h],0":
 *     56 57 48 83 EC 28            push rsi; push rdi; sub rsp,28h          (6 bytes)
 *     56 57 53 48 83 EC 30         push rsi; push rdi; push rbx; sub rsp,30h (7 bytes)
 * Those bytes do not depend on where they run, so they are copied into a trampoline as they are,
 * followed by a jump back behind them. The handler's first bytes become "jmp rel32" to a small
 * jump stub within 2 GB (absolute jump to our detour), the rest of the prologue is filled with NOPs.
 * A handler whose first bytes are anything else is left alone. */
#pragma once
#include <stdint.h>
#include <string.h>

typedef struct { uint64_t *args; uint64_t *ret; int32_t argc, pad; } qol_ctx;
typedef void (*qol_handler)(qol_ctx *);

/* Length of the known prologue at b (n bytes readable), 0 if it is not one we copy. */
static inline int qol_prologue_len(const uint8_t *b, size_t n) {
    static const uint8_t p6[] = { 0x56, 0x57, 0x48, 0x83, 0xEC };          /* + imm8 */
    static const uint8_t p7[] = { 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC };    /* + imm8 */
    /* push r15; push r14; push r13; push r12: a plain function (the text lookup), no stub check behind it */
    static const uint8_t p8[] = { 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54 };
    if (n >= 8 && memcmp(b, p8, sizeof p8) == 0) return 8;
    int len = 0;
    if (n >= 6 && memcmp(b, p6, sizeof p6) == 0) len = 6;
    else if (n >= 7 && memcmp(b, p7, sizeof p7) == 0) len = 7;
    if (!len || n < (size_t)len + 4) return 0;
    /* the stub's own check must follow: cmp dword [rcx+10h],0 */
    if (!(b[len] == 0x83 && b[len + 1] == 0x79 && b[len + 2] == 0x10 && b[len + 3] == 0x00)) return 0;
    return len;
}

/* Writes "jmp qword [rip+0]; dq target" (14 bytes) at p. */
static inline void qol_abs_jmp(uint8_t *p, uint64_t target) {
    p[0] = 0xFF; p[1] = 0x25; p[2] = p[3] = p[4] = p[5] = 0;
    memcpy(p + 6, &target, 8);
}

/* Builds one hook's code into page (at least 64 bytes, within 2 GB of fn):
 *   page+0   jump stub      -> detour
 *   page+16  trampoline     prologue bytes, then jump to fn+len  (call this as the original)
 * and fills patch[0..len) with what fn's first len bytes must become.
 * Returns len, or 0 if fn's prologue is not known or page is out of rel32 reach. */
static inline int qol_build_hook(uint64_t fn, const uint8_t *fn_bytes, size_t n, uint8_t *page, uint64_t detour,
                                 uint8_t patch[8]) {
    int len = qol_prologue_len(fn_bytes, n);
    if (!len) return 0;
    uint64_t pg = (uint64_t)(uintptr_t)page;
    int64_t rel = (int64_t)pg - (int64_t)(fn + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) return 0;
    qol_abs_jmp(page, detour);
    memcpy(page + 16, fn_bytes, (size_t)len);
    qol_abs_jmp(page + 16 + len, fn + (uint64_t)len);
    int32_t r32 = (int32_t)rel;
    patch[0] = 0xE9;
    memcpy(patch + 1, &r32, 4);
    for (int i = 5; i < len; i++) patch[i] = 0x90;
    return len;
}
