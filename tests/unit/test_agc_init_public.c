/* SPDX-License-Identifier: GPL-2.0-or-later */
/* libSceAgc HLE with the public register defaults (the default build, PS5C_AGC_CONSOLE_TABLES off):
 * runs the real sceAgcInit_0090 path of lib_agc.c (named_fill_all, new_slot, build_sh_packet,
 * make_lib_shaders, first_app_init) with no console library, then what a game does next: the two
 * RegisterDefaults getters, its name hash lookup, and sceAgcCreateShader for every stage.
 *
 * The HLE reads the caller's stack as guest memory, so the calls run on a stack mapped in the
 * (identity) guest address space. */
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>

#include "core/runtime.h"
#include "hle/agc_regdefs_public.h"
#include "hle/hle.h"
#include "loader/module_set.h"
#include "loader/nid.h"
#include "mem/gmem.h"
#include "pal/pal.h"

static ps5_runtime g_rt;
static module_set g_ms;
static gmem g_mem;
static guest_addr g_area;
static int g_result = 1;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); g_result = 1; return; } } while (0)

static uint64_t inv(const char *name, uint64_t a, uint64_t b, uint64_t d) {
    const hle_export *exp = hle_find("libSceAgc", nid_hash_name(name));
    if (!exp || !exp->fn) {
        fprintf(stderr, "no export %s\n", name);
        return 0xdeadull;
    }
    hle_args args = {.gpr = {a, b, d}};
    hle_call c = {.a = &args, .mem = &g_mem, .rt = &g_rt};
    exp->fn(&c);
    return args.ret[0];
}
static uint32_t r32(uint64_t a) { uint32_t v; memcpy(&v, (void *)(uintptr_t)a, 4); return v; }
static uint64_t r64(uint64_t a) { uint64_t v; memcpy(&v, (void *)(uintptr_t)a, 8); return v; }

/* The name hash lookup of KAGE's routine at eboot 0x3aa010: 0 on a miss */
static uint64_t lookup(uint64_t desc, uint32_t hash) {
    uint32_t n = r32(desc + 0x38);
    uint64_t h = r64(desc + 0x30);
    for (uint32_t i = 0; i < n; i++)
        if (r32(h + i * 12) == hash) {
            uint32_t info = r32(h + i * 12 + 4);
            uint64_t list = r64(desc + 8 * (info & 3));
            return r64(list + ((info >> 2) & 0xff) * 8);
        }
    return 0;
}

/* Value of a context register in a set's table, ~0 when absent */
static uint32_t cx_value(uint64_t desc, uint32_t reg) {
    uint64_t t = r64(r64(desc));
    for (uint32_t i = 0; i < r32(desc + 0x20); i++)
        if (r32(t + i * 8) == reg) return r32(t + i * 8 + 4);
    return 0xffffffffu;
}

/* A shader header as games hold them: three register pairs {0x0c8, lo, lo + 1} (lo = 0: {0x0c8, 0, 1}) */
static int32_t create(int slot, int stage, uint32_t lo, uint32_t regs_out[6], uint64_t *code_out) {
    uint8_t *h = (uint8_t *)(uintptr_t)(g_area + 0x1000 + (uint64_t)slot * 0x100);
    memset(h, 0, 0x100);
    uint32_t magic = 0x34333231, version = 0x18;
    memcpy(h, &magic, 4);
    memcpy(h + 4, &version, 4);
    uint64_t rel = 0x40; /* self-relative: the pairs sit at header + 0x60 */
    memcpy(h + 0x20, &rel, 8);
    h[0x5a] = (uint8_t)stage;
    h[0x5c] = 3;
    uint32_t regs[6] = {0x0c8, 0, lo, 0, lo + 1, 0};
    memcpy(h + 0x60, regs, sizeof(regs));
    uint64_t out = 0, code = g_area + 0x4000 + (uint64_t)slot * 0x100;
    int32_t r = (int32_t)inv("sceAgcCreateShader", (uint64_t)(uintptr_t)&out, (uint64_t)(uintptr_t)h, code);
    memcpy(regs_out, h + 0x60, sizeof(regs));
    *code_out = code;
    if (!r && out != (uint64_t)(uintptr_t)h) return -1;
    return r;
}

static void body(void) {
    g_result = 1;
    CHECK((int32_t)inv("sceAgcInit_0090", g_area, 13, 0) == 0);
    uint64_t d2 = inv("sceAgcGetRegisterDefaults2", 13, 0, 0), di = inv("sceAgcGetRegisterDefaults2Internal", 13, 0, 0);
    CHECK(d2 && di && d2 != di);
    /* the sets: every table of the public data, context defaults with PA_CL_VRS_CNTL */
    size_t n;
    for (int t = 0; t < AGC_T_COUNT; t++) {
        agc_pub_table(AGC_SET_DEFAULTS2, t, &n);
        CHECK(r32(d2 + 0x20 + 4 * (uint64_t)t) == n);
        agc_pub_table(AGC_SET_INTERNAL, t, &n);
        CHECK(r32(di + 0x20 + 4 * (uint64_t)t) == n);
    }
    CHECK(r32(d2 + 0x20) > 600 && r32(d2 + 0x24) && r32(d2 + 0x28) && r32(di + 0x24));
    CHECK(cx_value(d2, 0x212) == 0);
    /* queue type 13: DB_EQAA.HIGH_QUALITY_INTERSECTIONS */
    CHECK(cx_value(d2, 0x201) == 0x10000);

    /* what a game finds by name hash: only the associations a game binary shows */
    /* hash, register, its default (CLEAR_STATE; CB_COLOR_CONTROL from Mesa) */
    static const struct { uint32_t hash, reg, value; } k_found[] = {{0x9ebfab10, 0x242, 0}, {0x9890d9fa, 0x1ba, 0}, {0xdc484f18, 0x218, 0},
                                                                    {0x38e92c91, 0x318, 0}, {0x9e5ad592, 0x08e, 0xffffffff},
                                                                    {0x7690af6f, 0x10f, 0}, {0xef550356, 0x1e0, 0},
                                                                    {0xa6d12629, 0x1e0, 0}, {0xe24f806d, 0x202, 0x00cc0010}, {0x569f7444, 0x2fe, 0}};
    CHECK(r32(d2 + 0x38) == sizeof(k_found) / sizeof(k_found[0]) && r32(di + 0x38) == 0);
    for (size_t i = 0; i < sizeof(k_found) / sizeof(k_found[0]); i++) {
        uint64_t p = lookup(d2, k_found[i].hash);
        CHECK(p && r32(p) == k_found[i].reg && r32(p + 4) == k_found[i].value);
    }
    /* not answered: HLE-lineage hash links, analogies, and hashes with no proven register */
    static const uint32_t k_miss[] = {0xc918df3e, 0xc9e01b31, 0xc9751c9c, 0xc97ef77a, 0x48531062, 0x5f5a3e7b,
                                      0xc92a1ec5, 0xc927c6b9, 0xb2609506, 0x4cc673a0};
    for (size_t i = 0; i < sizeof(k_miss) / sizeof(k_miss[0]); i++) CHECK(!lookup(d2, k_miss[i]) && !lookup(di, k_miss[i]));

    /* sceAgcCreateShader relocates the stage's program address pair, which the HLE knows by id:
     * stages 0, 1, 2, 6 from the game's shader headers, 3 and 7 by analogy; 4 and 5 have none */
    static const uint32_t k_lo[8] = {0x20c, 0x008, 0x0c8, 0x148, 0, 0, 0x088, 0x108};
    for (int stage = 0; stage < 8; stage++) {
        uint32_t regs[6];
        uint64_t code;
        CHECK(create(stage, stage, k_lo[stage], regs, &code) == 0);
        uint32_t want = (uint32_t)(code >> 8);
        if (stage == 4 || stage == 5) {
            CHECK(regs[1] == 0 && regs[3] == 0 && regs[5] == 0);
        } else if (stage == 2) { /* the first 0x0c8 pair is the one */
            CHECK(regs[1] == want && regs[3] == 0);
        } else {
            CHECK(regs[1] == 0 && regs[2] == k_lo[stage] && regs[3] == want);
            CHECK((regs[5] & 0xff) == (uint32_t)(code >> 40));
        }
    }
    /* a tessellation shader without the register of the analogy: refused (and its registers logged once) */
    {
        uint32_t regs[6];
        uint64_t code;
        CHECK(create(8, 3, 0x300, regs, &code) == (int32_t)0x8A6C0005);
        CHECK(create(9, 0, 0x300, regs, &code) == (int32_t)0x8A6C0005); /* so is a proven stage's miss */
    }
    /* sceAgcGetGsOversubscription has none of its registers: an error, not two all-ones pairs */
    {
        uint32_t *o = (uint32_t *)(uintptr_t)(g_area + 0x8000);
        memset(o, 0x5a, 16);
        CHECK((int32_t)inv("sceAgcGetGsOversubscription", (uint64_t)(uintptr_t)o, 0, 0) == (int32_t)0x8A6C0001);
        CHECK(o[0] == 0x5a5a5a5a && o[3] == 0x5a5a5a5a);
    }

    /* a second init of the same type, then the other variant (queue type below 11: no EQAA bit) */
    CHECK((int32_t)inv("sceAgcInit_0090", g_area, 13, 0) == 0);
    CHECK(inv("sceAgcGetRegisterDefaults2", 13, 0, 0) == d2);
    CHECK((int32_t)inv("sceAgcInit_0090", g_area, 4, 0) == 0);
    uint64_t d4 = inv("sceAgcGetRegisterDefaults2", 4, 0, 0);
    CHECK(d4 && d4 != d2 && cx_value(d4, 0x201) == 0 && cx_value(d2, 0x201) == 0x10000);
    /* the named copies survive the re-init: shaders still relocate */
    {
        uint32_t regs[6];
        uint64_t code;
        CHECK(create(10, 1, 0x008, regs, &code) == 0 && regs[3] == (uint32_t)(code >> 8));
    }
    g_result = 0;
}

/* Runs body() on `top`, with the thread's stack bounds moved there for the duration */
__attribute__((noinline)) static void on_stack(void *top) {
    NT_TIB *tib = (NT_TIB *)NtCurrentTeb();
    void *old_base = tib->StackBase, *old_limit = tib->StackLimit;
    tib->StackBase = top;
    tib->StackLimit = (char *)top - 0x100000;
    __asm__ volatile("movq %%rsp, %%r12\n movq %0, %%rsp\n subq $64, %%rsp\n call *%1\n movq %%r12, %%rsp\n"
                     :
                     : "r"(top), "r"((uintptr_t)&body)
                     : "r12", "rax", "rcx", "rdx", "r8", "r9", "r10", "r11", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "memory",
                       "cc");
    tib->StackBase = old_base;
    tib->StackLimit = old_limit;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    gmem_reserve_early();
    module_set_init(&g_ms);
    g_rt.ms = &g_ms; /* no module loaded: no console libSceAgc anywhere */
    pal_init();
    if (hle_registry_init() != PS5C_OK) return 2;
    gmem_config cfg = gmem_default_config();
    if (gmem_init(&g_mem, &cfg) != PS5C_OK) return 2;
    if (!g_mem.identity) {
        printf("agc init with public tables: skipped (guest memory is not identity mapped)\n");
        return 0;
    }
    guest_addr stack = 0;
    if (gmem_map(&g_mem, 0, 0x100000, GPROT_RW, 0, "test stack", &stack) != PS5C_OK) return 2;
    if (gmem_map(&g_mem, 0, 0x10000, GPROT_RW, 0, "test area", &g_area) != PS5C_OK) return 2;
    memset((void *)(uintptr_t)stack, 0, 0x100000); /* commit */
    on_stack((char *)(uintptr_t)stack + 0x100000 - 0x100);
    if (!g_result) printf("agc init with public tables: ok\n");
    return g_result;
}
#else
int main(void) {
    printf("agc init with public tables: skipped (needs the Windows stack switch)\n");
    return 0;
}
#endif
