/* SPDX-License-Identifier: GPL-2.0-or-later */
/* libkernel's sceKernelWrite*Command writers produce the same record, byte for byte, as the
 * libSceAmpr call that appends it to a command buffer, and report its size through their
 * last argument (on the stack for the WithGpuMaskId forms of MapDirect and
 * ModifyMtypeProtect). A null destination only reports the size; a bad range writes nothing. */
#include "core/runtime.h"
#include "hle/hle.h"
#include "loader/nid.h"
#include "pal/pal.h"
#include "test.h"
#include <string.h>

static ps5_runtime rt;
static guest_addr page;
#define CB (page)
#define BUF (page + 0x100)
#define DST (page + 0x400)
#define OUT (page + 0x600)
#define STACK (page + 0x700)
#define E_INVAL ((int32_t)0x80020016)

/* up to 8 integer arguments: six in registers, the rest on the guest stack */
static int32_t callv(const char *library, const char *name, const uint64_t *v, unsigned n) {
    const hle_export *exp = hle_find(library, nid_hash_name(name));
    if (!exp || !exp->fn) return INT32_MIN;
    hle_args args = {.stack = STACK};
    for (unsigned i = 0; i < n; i++) {
        if (i < 6) args.gpr[i] = v[i];
        else gmem_write_u64(&rt.mem, STACK + 8 * (i - 6), v[i]);
    }
    hle_call context = {.rt = &rt, .mem = &rt.mem, .a = &args};
    exp->fn(&context);
    return (int32_t)args.ret[0];
}

static void clear(void) {
    static uint8_t zero[0x800];
    gmem_write(&rt.mem, page, zero, sizeof(zero));
}

/* The kernel writer (args: dst first, *bytes last) against the Ampr appender (args: cb first). */
static bool same_record(const char *kname, const uint64_t *kargs, unsigned kn, const char *aname,
                        const uint64_t *aargs, unsigned an) {
    clear();
    uint64_t setup[3] = {CB, BUF, 0x200};
    if (callv("libSceAmpr", "sceAmprCommandBufferConstructor", setup, 1) != 0) return false;
    if (callv("libSceAmpr", "sceAmprCommandBufferSetBuffer", setup, 3) != 0) return false;
    uint64_t a[8], k[8];
    memcpy(a, aargs, an * 8), memcpy(k, kargs, kn * 8);
    a[0] = CB, k[0] = DST, k[kn - 1] = OUT;
    int32_t ra = callv("libSceAmpr", aname, a, an), rk = callv("libkernel", kname, k, kn);
    uint32_t used = 0;
    uint64_t reported = 0;
    gmem_read(&rt.mem, CB + 4, &used, 4);
    gmem_read_u64(&rt.mem, OUT, &reported);
    uint8_t ra_bytes[0x40] = {0}, rk_bytes[0x40] = {0};
    if (used > sizeof(ra_bytes)) return false;
    gmem_read(&rt.mem, BUF, ra_bytes, used);
    gmem_read(&rt.mem, DST, rk_bytes, used);
    bool ok = ra == 0 && rk == 0 && used && reported == used && !memcmp(ra_bytes, rk_bytes, used);
    if (!ok) fprintf(stderr, "%s: ret %d/%d, %u bytes appended, %llu reported\n", kname, ra, rk, used,
                     (unsigned long long)reported);
    /* without a destination: the size only */
    k[0] = 0;
    gmem_write_u64(&rt.mem, OUT, 0);
    uint8_t before[0x40], after[0x40];
    gmem_read(&rt.mem, DST, before, sizeof(before));
    ok &= callv("libkernel", kname, k, kn) == 0;
    gmem_read_u64(&rt.mem, OUT, &reported);
    gmem_read(&rt.mem, DST, after, sizeof(after));
    ok &= reported == used && !memcmp(before, after, sizeof(before));
    return ok;
}

#define VA 0x8000400000ull
#define SRC 0x8000800000ull
#define SZ 0x10000ull
#define N(x) (sizeof(x) / sizeof((x)[0]))
#define SAME(kname, aname, ...)                                                                    \
    do {                                                                                           \
        const uint64_t ka[] = {0, __VA_ARGS__, 0}, aa[] = {0, __VA_ARGS__};                          \
        CHECK(same_record("sceKernel" kname, ka, N(ka), "sceAmpr" aname, aa, N(aa)));              \
    } while (0)

static void amm_records(void) {
    SAME("WriteMapCommand", "AmmCommandBufferMap", VA, SZ, 3, 0x33);
    SAME("WriteMapWithGpuMaskIdCommand", "AmmCommandBufferMapWithGpuMaskId", VA, SZ, 3, 0x33, 2);
    SAME("WriteMapDirectCommand", "AmmCommandBufferMapDirect", VA, 0x200000, SZ, 3, 0x13);
    SAME("WriteMapDirectWithGpuMaskIdCommand", "AmmCommandBufferMapDirectWithGpuMaskId", VA, 0x200000, SZ, 3, 0x13, 1);
    SAME("WriteUnmapCommand", "AmmCommandBufferUnmap", VA, SZ);
    SAME("WriteRemapCommand", "AmmCommandBufferRemap", VA, SRC, SZ, 0x33);
    SAME("WriteRemapWithGpuMaskIdCommand", "AmmCommandBufferRemapWithGpuMaskId", VA, SRC, SZ, 0x33, 1);
    SAME("WriteMultiMapCommand", "AmmCommandBufferMultiMap", VA, SRC, SZ, 0x11);
    SAME("WriteMultiMapWithGpuMaskIdCommand", "AmmCommandBufferMultiMapWithGpuMaskId", VA, SRC, SZ, 0x11, 1);
    SAME("WriteModifyProtectCommand", "AmmCommandBufferModifyProtect", VA, SZ, 0x11, 0x33);
    SAME("WriteModifyProtectWithGpuMaskIdCommand", "AmmCommandBufferModifyProtectWithGpuMaskId", VA, SZ, 0x11, 0x33, 1);
    SAME("WriteModifyMtypeProtectCommand", "AmmCommandBufferModifyMtypeProtect", VA, SZ, 3, 0x11, 0x33);
    SAME("WriteModifyMtypeProtectWithGpuMaskIdCommand", "AmmCommandBufferModifyMtypeProtectWithGpuMaskId", VA, SZ, 3, 0x11,
         0x33, 1);
    SAME("WriteRemapIntoPrtCommand", "AmmCommandBufferRemapIntoPrt", VA, SRC, SZ, 0x33, 0);
    SAME("WriteUnmapToPrtCommand", "AmmCommandBufferUnmapToPrt", VA, SZ);
}

static void map2(void) {
    { /* prt 0: an ordinary map */
        const uint64_t ka[] = {0, VA, SZ, 3, 0x33, 0, 0}, aa[] = {0, VA, SZ, 3, 0x33};
        CHECK(same_record("sceKernelWriteMapCommand2", ka, N(ka), "sceAmprAmmCommandBufferMap", aa, N(aa)));
    }
    { /* prt 1: the range becomes PRT */
        const uint64_t ka[] = {0, VA, SZ, 0, 0, 1, 0}, aa[] = {0, VA, SZ};
        CHECK(same_record("sceKernelWriteMapCommand2", ka, N(ka), "sceAmprAmmCommandBufferMapAsPrt", aa, N(aa)));
    }
}

static void sync_records(void) {
    SAME("WriteEventQueueOnCompletionCommand", "CommandBufferWriteKernelEventQueueOnCompletion", 0x1234, 7, 0xc000021000ull);
    SAME("WriteWriteAddressCommand", "CommandBufferWriteAddressOnCompletion", 0xc000040008ull, 0x55aa);
    SAME("WriteWaitOnAddressCommand", "CommandBufferWaitOnAddress", 0xc000040008ull, 9, 2, 0);
    SAME("WriteWriteCounterCommand", "CommandBufferWriteCounterOnCompletion", 5, 0x77);
    SAME("WriteWaitOnCounterCommand", "CommandBufferWaitOnCounter", 5, 0x77, 1, 1);
}

static void rejects(void) {
    clear();
    const uint64_t bad_map[] = {DST, VA + 1, SZ, 3, 0x33, OUT};
    gmem_write_u64(&rt.mem, OUT, 0xdead);
    CHECK(callv("libkernel", "sceKernelWriteMapCommand", bad_map, N(bad_map)) == E_INVAL);
    uint64_t v = 0;
    gmem_read_u64(&rt.mem, OUT, &v);
    CHECK(v == 0xdead); /* nothing reported */
    const uint64_t bad_wait[] = {DST, 0xc000040004ull, 9, 2, 0, OUT};
    CHECK(callv("libkernel", "sceKernelWriteWaitOnAddressCommand", bad_wait, N(bad_wait)) == E_INVAL);
    const uint64_t bad_counter[] = {DST, 200, 1, OUT};
    CHECK(callv("libkernel", "sceKernelWriteWriteCounterCommand", bad_counter, N(bad_counter)) == E_INVAL);
    const uint64_t bad_cmp[] = {DST, 5, 1, 4, 0, OUT};
    CHECK(callv("libkernel", "sceKernelWriteWaitOnCounterCommand", bad_cmp, N(bad_cmp)) == E_INVAL);
}

int main(void) {
    if (pal_init() != PS5C_OK || hle_registry_init() != PS5C_OK) return 2;
    gmem_config cfg = gmem_default_config();
    cfg.identity = false;
    if (gmem_init(&rt.mem, &cfg) != PS5C_OK ||
        gmem_map(&rt.mem, 0, GUEST_PAGE_SIZE, GPROT_RW, 0, "APR commands test", &page) != PS5C_OK) return 2;
    const test_case tests[] = {TEST_CASE(amm_records), TEST_CASE(map2), TEST_CASE(sync_records), TEST_CASE(rejects)};
    int result = test_run_all("kernel_apr_commands", tests, PS5C_ARRAY_COUNT(tests));
    gmem_free(&rt.mem);
    hle_registry_free();
    pal_shutdown();
    return result;
}
