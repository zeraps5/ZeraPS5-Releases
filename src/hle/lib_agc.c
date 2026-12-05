/* SPDX-License-Identifier: GPL-2.0-or-later */
/* libSceAgc: the PS5 graphics library that builds command buffer packets (PM4),
 * shader and register state for the GPU. The console's libSceAgc.sprx is used
 * when it is in a module folder (policy AUTO); this HLE stands in when it is
 * missing and its static imports are covered, or when selected with --hle libSceAgc.
 *
 * Every function is written from the console library's own code
 * (libSceAgc.sprx, disassembled) so that the packets come out the same: the
 * GPU emulation parses them exactly as it parses the real library's. Where the
 * real library asks libSceAgcDriver for something (trace initiators, user
 * data packets), the answer is what our libSceAgcDriver HLE gives.
 *
 * The DATA is another matter. By default nothing here comes from the console
 * library: register defaults, the registers looked up by name and the
 * library's internal shaders are built from public sources
 * (agc_regdefs_public.c).
 *
 * The exports games use are written; one not written yet is reported as
 * missing at link time. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/log.h"
#include "core/runtime.h"
#include "loader/module_set.h"
#include "hle/hle.h"
#include "mem/gmem.h"

void hle_register_table(const hle_export *table, size_t count);

/* ---- Command buffers ----
 * struct CommandBuffer (guest):
 *   0x00 u32 *bottom      0x08 u32 *top
 *   0x10 u32 *cursor_up   0x18 u32 *cursor_down
 *   0x20 bool (*grow)(CommandBuffer *, u32 dwords, void *user)
 *   0x28 void *user       0x30 u32 reserved_dwords */
enum { CB_UP = 0x10, CB_DOWN = 0x18, CB_GROW = 0x20, CB_USER = 0x28, CB_RESERVED = 0x30, CB_SIZE = 0x34 };

static uint64_t rd64(const uint8_t *p, size_t off) {
    uint64_t v;
    memcpy(&v, p + off, 8);
    return v;
}

/* Dwords free above the cursor, as the library counts them: (down - up) >> 2
 * (signed), minus the reserved dwords, 0 when that would go below zero. */
static uint64_t cb_available(const uint8_t *cb) {
    uint64_t span = (uint64_t)((int64_t)(rd64(cb, CB_DOWN) - rd64(cb, CB_UP)) >> 2);
    uint32_t reserved;
    memcpy(&reserved, cb + CB_RESERVED, 4);
    return span >= reserved ? span - reserved : 0;
}

/* Reserves `dwords` dwords and returns their guest address (cursor rounded up
 * to 4 bytes), 0 when the buffer is full and its grow callback (called with
 * reserved + dwords) cannot make room. */
static guest_addr cb_alloc(hle_call *c, guest_addr buf, uint64_t dwords) {
    uint8_t *cb = (uint8_t *)hle_mem(c, buf, CB_SIZE);
    if (!cb) return 0;
    if (cb_available(cb) < dwords) {
        uint32_t reserved;
        memcpy(&reserved, cb + CB_RESERVED, 4);
        uint64_t need = (uint64_t)reserved + dwords;
        guest_addr grow = rd64(cb, CB_GROW);
        uint64_t ok = 0;
        if (need >> 32 || !grow || !runtime_call_nested(c->rt, grow, buf, need, rd64(cb, CB_USER), &ok) || !(ok & 0xff))
            return 0;
        cb = (uint8_t *)hle_mem(c, buf, CB_SIZE);
        if (!cb || cb_available(cb) < dwords) return 0;
    }
    guest_addr cmd = (rd64(cb, CB_UP) + 3) & ~(guest_addr)3;
    guest_addr up = cmd + dwords * 4;
    memcpy(cb + CB_UP, &up, 8);
    return cmd;
}

/* Host view of `dwords` dwords at guest `cmd` */
static uint32_t *cmd_ptr(hle_call *c, guest_addr cmd, uint64_t dwords) { return (uint32_t *)hle_mem(c, cmd, dwords * 4); }

/* PM4 type 3 header of an `n`-dword packet, computed as the library does:
 * ((n << 16) + 0x3ffe0000) | 0xc0000000 | op << 8 */
static uint32_t pm4(uint32_t op, uint32_t n) { return ((n << 16) + 0x3ffe0000u) | 0xc0000000u | op << 8; }

enum {
    IT_NOP = 0x10,
    IT_DISPATCH_DIRECT = 0x15,
    IT_COND_WRITE = 0x45,
    IT_RELEASE_MEM = 0x49,
    IT_SET_SH_REG = 0x76,
    IT_SET_UCONFIG_REG = 0x79,
};

/* sceAgcDriverGetTraceInitiator(n) as libSceAgc caches it at sceAgcInit: our
 * libSceAgcDriver answers 0 for every n. Index 10 is the compute dispatch one. */
static uint32_t trace_initiator(uint32_t n) {
    (void)n;
    return 0;
}

/* ---- Cb: packets common to the draw, compute and async command buffers ---- */

/* u32 *sceAgcCbNop(CommandBuffer *cb, u32 dwords): one NOP packet covering `dwords` */
static void cb_nop(hle_call *c) {
    uint32_t n = hle_arg_u32(c, 1);
    guest_addr cmd = n ? cb_alloc(c, hle_arg_ptr(c, 0), n) : 0;
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 1) : NULL;
    if (p) *p = pm4(IT_NOP, n);
    hle_ret_u64(c, p ? cmd : 0);
}
static void cb_nop_get_size(hle_call *c) { hle_ret_u64(c, (uint32_t)(hle_arg_u32(c, 0) * 4)); }

/* u32 *sceAgcCbDispatch(CommandBuffer *, u32 x, u32 y, u32 z, u32 modifier) */
static void cb_dispatch(hle_call *c) {
    uint32_t initiator = (hle_arg_u32(c, 4) & 0xa038) | trace_initiator(10) | 0x41;
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 5);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 5) : NULL;
    if (p) {
        p[0] = 0xc0031500; /* pm4(IT_DISPATCH_DIRECT, 5) */
        p[1] = hle_arg_u32(c, 1);
        p[2] = hle_arg_u32(c, 2);
        p[3] = hle_arg_u32(c, 3);
        p[4] = initiator;
    }
    hle_ret_u64(c, p ? cmd : 0);
}
static void ret_20(hle_call *c) { hle_ret_u64(c, 0x14); }

/* SET_SH_REG / SET_UCONFIG_REG of `count` values from register `offset`.
 * The library writes the SH header as pm4() does and the UCONFIG one as
 * count << 16 | 0xc0007900 (the same for every real count). */
static guest_addr set_reg_range(hle_call *c, guest_addr buf, uint32_t op, uint32_t offset, guest_addr values,
                                uint32_t count, const uint32_t *host_values) {
    uint32_t n = count + 2;
    if (!n) return 0;
    guest_addr cmd = cb_alloc(c, buf, n);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, n) : NULL;
    if (!p) return 0;
    p[0] = op == IT_SET_SH_REG ? pm4(op, n) : (count << 16 | 0xc0000000u | op << 8);
    p[1] = offset & 0xffff;
    if (host_values) memcpy(p + 2, host_values, (size_t)count * 4);
    else if (values) {
        const void *src = hle_mem(c, values, (uint64_t)count * 4);
        if (src) memcpy(p + 2, src, (size_t)count * 4);
    }
    return cmd;
}

/* u32 *sceAgcCb{Sh,Uc}RegisterRangeDirect(CommandBuffer *, u32 offset, const u32 *values, u32 count) */
static void cb_set_sh_range(hle_call *c) {
    hle_ret_u64(c, set_reg_range(c, hle_arg_ptr(c, 0), IT_SET_SH_REG, hle_arg_u32(c, 1), hle_arg_ptr(c, 2),
                                 hle_arg_u32(c, 3), NULL));
}
static void cb_set_uc_range(hle_call *c) {
    hle_ret_u64(c, set_reg_range(c, hle_arg_ptr(c, 0), IT_SET_UCONFIG_REG, hle_arg_u32(c, 1), hle_arg_ptr(c, 2),
                                 hle_arg_u32(c, 3), NULL));
}
static void reg_range_get_size(hle_call *c) { hle_ret_u64(c, (uint32_t)(hle_arg_u32(c, 0) * 4 + 8)); }

/* u32 *sceAgcCb{Sh,Uc}RegistersDirect(CommandBuffer *, const {u32 offset, value} *regs, u32 count):
 * one packet per run of consecutive offsets; returns the first packet written
 * (the last attempt's result when none was). */
static void set_registers(hle_call *c, uint32_t op) {
    guest_addr buf = hle_arg_ptr(c, 0), regs = hle_arg_ptr(c, 1);
    uint32_t count = hle_arg_u32(c, 2);
    const uint32_t *r = count ? (const uint32_t *)hle_mem(c, regs, (uint64_t)count * 8) : NULL;
    if (!r) {
        hle_ret_u64(c, 0);
        return;
    }
    uint32_t *values = (uint32_t *)malloc((size_t)count * 4);
    if (!values) {
        hle_ret_u64(c, 0);
        return;
    }
    guest_addr first = 0, last = 0;
    uint32_t run_first = r[0], run_last = r[0], start = 0;
    values[0] = r[1];
    for (uint32_t i = 1; i < count; i++) {
        uint32_t off = r[i * 2];
        if (off != run_last + 1) {
            last = set_reg_range(c, buf, op, run_first, 0, run_last - run_first + 1, values + start);
            if (!first) first = last;
            run_first = off;
            start = i;
        }
        run_last = off;
        values[i] = r[i * 2 + 1];
    }
    last = set_reg_range(c, buf, op, run_first, 0, run_last - run_first + 1, values + start);
    free(values);
    hle_ret_u64(c, first ? first : last);
}
static void cb_set_sh_registers(hle_call *c) { set_registers(c, IT_SET_SH_REG); }
static void cb_set_uc_registers(hle_call *c) { set_registers(c, IT_SET_UCONFIG_REG); }
static void registers_get_size(hle_call *c) { hle_ret_u64(c, (uint32_t)(hle_arg_u32(c, 0) * 12)); }

/* u32 *sceAgcCbCondWrite(CommandBuffer *, u32 function, u32 poll_space, u64 write_addr, u32 write_data,
 *                        u64 poll_addr, u32 reference, u32 mask) */
static void cb_cond_write(hle_call *c) {
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 9);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 9) : NULL;
    if (p) {
        uint64_t write = hle_arg(c, 3), poll = hle_arg(c, 5);
        p[0] = 0xc0074500;
        p[1] = 0x10 + (hle_arg_u32(c, 1) & 7) + ((hle_arg_u32(c, 2) & 3) << 8);
        p[2] = (uint32_t)poll;
        p[3] = (uint32_t)(poll >> 32);
        p[4] = hle_arg_u32(c, 6);
        p[5] = hle_arg_u32(c, 7);
        p[6] = (uint32_t)write;
        p[7] = (uint32_t)(write >> 32);
        p[8] = hle_arg_u32(c, 4);
    }
    hle_ret_u64(c, p ? cmd : 0);
}
static void ret_36(hle_call *c) { hle_ret_u64(c, 0x24); }

/* u32 *sceAgcCbReleaseMem(CommandBuffer *, u8 event, u16 cache_action, u32 queue_sel, u8 cache_policy,
 *                         u64 address, u8 data_sel, u64 data, u16 counter_lo, u16 counter_hi,
 *                         u8 interrupt_sel, u32 context_id) */
static void cb_release_mem(hle_call *c) {
    uint32_t event = hle_arg_u32(c, 1) & 0xff, cache = hle_arg_u32(c, 2);
    uint32_t queue = hle_arg_u32(c, 3), policy = hle_arg_u32(c, 4) & 0xff, data_sel = hle_arg_u32(c, 6);
    uint64_t addr = hle_arg(c, 5), data = hle_arg(c, 7);
    uint32_t int_sel = hle_arg_u32(c, 10) & 0xff;
    if ((cache & 0x300) == 0x100) cache |= 0x200;
    uint32_t addr_lo = 0, addr_hi = 0, data_lo = 0, data_hi = 0;
    if (int_sel != 4) {
        addr_lo = (uint32_t)addr & ~3u;
        addr_hi = (uint32_t)(addr >> 32);
        if ((data_sel & 0xff) == 5) data_lo = (hle_arg_u32(c, 8) & 0xffff) | (hle_arg_u32(c, 9) & 0xffff) << 16;
        else {
            data_lo = (uint32_t)data;
            data_hi = (uint32_t)(data >> 32);
        }
    }
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 8);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 8) : NULL;
    if (p) {
        uint64_t q = ((uint64_t)(int_sel & 7) << 56) | ((uint64_t)(queue & 3) << 48) |
                     (((policy & 3) << 25) | ((cache & 0xfff) << 12) | (event & 0x3f) | (uint32_t)(event >= 0x2f) << 8);
        q += 0x500 + ((uint64_t)data_sel << 61);
        p[0] = 0xc0064900;
        memcpy(p + 1, &q, 8);
        p[3] = addr_lo;
        p[4] = addr_hi;
        p[5] = data_lo;
        p[6] = data_hi;
        p[7] = hle_arg_u32(c, 11) & 0x7ffffff;
    }
    hle_ret_u64(c, p ? cmd : 0);
}
static void ret_32(hle_call *c) { hle_ret_u64(c, 0x20); }
static void ret_56(hle_call *c) { hle_ret_u64(c, 0x38); }

/* u32 *sceAgcCbBranch(CommandBuffer *, u32 mode, u32 compare_function, u64 compare_addr, u64 reference,
 *                     u64 mask, u8 then_policy, u64 then_target, u32 then_dwords, u8 else_policy,
 *                     u64 else_target, u32 else_dwords): 14 dwords; a null target leaves its fields 0 */
static void cb_branch(hle_call *c) {
    uint64_t addr = hle_arg(c, 3), ref = hle_arg(c, 4), mask = hle_arg(c, 5);
    uint64_t then_t = hle_arg(c, 7), else_t = hle_arg(c, 10);
    uint32_t then_lo = 0, then_hi = 0, then_ctl = 0, else_lo = 0, else_hi = 0, else_ctl = 0;
    if (then_t) {
        then_lo = (uint32_t)then_t & ~3u;
        then_hi = (uint32_t)(then_t >> 32);
        then_ctl = (hle_arg_u32(c, 6) & 3) << 28 | (hle_arg_u32(c, 8) & 0xfffff);
    }
    if (else_t) {
        else_lo = (uint32_t)else_t & ~3u;
        else_hi = (uint32_t)(else_t >> 32);
        else_ctl = (hle_arg_u32(c, 9) & 3) << 28 | (hle_arg_u32(c, 11) & 0xfffff);
    }
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 14);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 14) : NULL;
    if (p) {
        p[0] = 0xc00c3f00;
        p[1] = (hle_arg_u32(c, 2) & 7) << 8 | (hle_arg_u32(c, 1) & 3);
        p[2] = (uint32_t)addr & ~7u;
        p[3] = (uint32_t)(addr >> 32);
        p[4] = (uint32_t)ref;
        p[5] = (uint32_t)(ref >> 32);
        p[6] = (uint32_t)mask;
        p[7] = (uint32_t)(mask >> 32);
        p[8] = then_lo;
        p[9] = then_hi;
        p[10] = then_ctl;
        p[11] = else_lo;
        p[12] = else_hi;
        p[13] = else_ctl;
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* u32 *sceAgcCbMemSemaphore(CommandBuffer *, u64 address, u32 use_mailbox, u32 signal_type, u32 operation) */
static void cb_mem_semaphore(hle_call *c) {
    uint64_t addr = hle_arg(c, 1);
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 4);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 4) : NULL;
    if (p) {
        p[0] = 0xc0023900;
        p[1] = (uint32_t)addr & ~7u;
        p[2] = (uint32_t)(addr >> 32);
        p[3] = hle_arg_u32(c, 4) << 29 | (hle_arg_u32(c, 3) & 1) << 20 | (hle_arg_u32(c, 2) & 1) << 16;
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* ---- Dcb: draw command buffer ---- */

/* sceKernelGetMainSocId() as libSceAgc reads it when it loads; our kernel answers 0 (a retail PS5),
 * so the chip variants the library checks for ((id & ~0x1f) == 0x840f00 / 0x840fc0) never apply */
static bool soc_is(uint32_t id) { return (0u & ~0x1fu) == id; }

/* u32 *sceAgcDcbSet{Sh,Cx,Uc,Cf}RegisterDirect(CommandBuffer *, {u32 offset; u32 value} reg): 3 dwords */
static void set_register_direct(hle_call *c, uint32_t header) {
    uint64_t reg = hle_arg(c, 1);
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 3);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 3) : NULL;
    if (p) {
        p[0] = header;
        p[1] = (uint32_t)reg & 0xffff;
        p[2] = (uint32_t)(reg >> 32);
    }
    hle_ret_u64(c, p ? cmd : 0);
}
static void dcb_set_sh_register(hle_call *c) { set_register_direct(c, 0xc0017600); }
static void dcb_set_cx_register(hle_call *c) { set_register_direct(c, 0xc0016900); }
static void dcb_set_uc_register(hle_call *c) { set_register_direct(c, 0xc0017900); }
static void dcb_set_cf_register(hle_call *c) { set_register_direct(c, 0xc0016800); }

/* u32 *sceAgcDcbSet{Sh,Cx,Uc}RegistersIndirect(CommandBuffer *, const {u32 offset, value} *regs, u32 count):
 * a 5-dword packet pointing at the register list */
static void set_registers_indirect(hle_call *c, uint32_t header) {
    uint64_t regs = hle_arg(c, 1);
    uint32_t count = hle_arg_u32(c, 2);
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 5);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 5) : NULL;
    if (p) {
        p[0] = header;
        p[1] = (uint32_t)regs & ~3u;
        p[2] = (uint32_t)(regs >> 32);
        p[3] = 0x80000000u;
        p[4] = count & 0x3fff;
    }
    hle_ret_u64(c, p ? cmd : 0);
}
static void dcb_set_sh_registers_indirect(hle_call *c) { set_registers_indirect(c, 0xc0036300); }
static void dcb_set_cx_registers_indirect(hle_call *c) { set_registers_indirect(c, 0xc0039f00); }
static void dcb_set_uc_registers_indirect(hle_call *c) {
    set_registers_indirect(c, 0xc0036400 + (soc_is(0x840f00) ? 4 : 0));
}

/* Draw initiator bits from a draw modifier: bit 8 of the modifier becomes bit 5 (use opaque),
 * unless bit 32 is set */
static uint32_t draw_modifier_bits(uint64_t modifier) {
    return (modifier >> 32) & 1 ? 0 : ((uint32_t)modifier >> 3) & 0x20;
}

/* Writes a fixed packet of `n` dwords and returns its address (0 when the buffer is full) */
static guest_addr put_packet(hle_call *c, guest_addr buf, const uint32_t *words, uint32_t n) {
    guest_addr cmd = cb_alloc(c, buf, n);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, n) : NULL;
    if (!p) return 0;
    memcpy(p, words, (size_t)n * 4);
    return cmd;
}

/* u32 *sceAgcDcbDrawIndexAuto(CommandBuffer *, u32 index_count, u64 modifier) */
static void dcb_draw_index_auto(hle_call *c) {
    uint32_t w[3] = {0xc0012d00, hle_arg_u32(c, 1), 2 | draw_modifier_bits(hle_arg(c, 2)) | trace_initiator(2)};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 3));
}

/* u32 *sceAgcDcbDrawIndex(CommandBuffer *, u32 index_count, const void *indices, u64 modifier) */
static void dcb_draw_index(hle_call *c) {
    uint32_t count = hle_arg_u32(c, 1);
    uint64_t addr = hle_arg(c, 2);
    uint32_t w[6] = {0xc0042700, count ? count : 1, (uint32_t)addr, (uint32_t)(addr >> 32), count,
                     draw_modifier_bits(hle_arg(c, 3)) | trace_initiator(1)};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 6));
}

/* u32 *sceAgcDcbDrawIndexOffset(CommandBuffer *, u32 index_offset, u32 index_count, u64 modifier) */
static void dcb_draw_index_offset(hle_call *c) {
    uint32_t count = hle_arg_u32(c, 2);
    uint32_t w[5] = {0xc0033500, count ? count : 1, hle_arg_u32(c, 1), count,
                     draw_modifier_bits(hle_arg(c, 3)) | trace_initiator(3)};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 5));
}

/* u32 *sceAgcDcbSetIndexBuffer(CommandBuffer *, const void *indices) */
static void dcb_set_index_buffer(hle_call *c) {
    uint64_t addr = hle_arg(c, 1);
    uint32_t w[3] = {0xc0012600, (uint32_t)addr & ~1u, (uint32_t)(addr >> 32)};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 3));
}

/* u32 *sceAgcDcbSetIndexCount(CommandBuffer *, u32 count): 0 is written as 1 */
static void dcb_set_index_count(hle_call *c) {
    uint32_t count = hle_arg_u32(c, 1);
    uint32_t w[2] = {0xc0001300, count ? count : 1};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 2));
}

/* u32 *sceAgcDcbSetNumInstances(CommandBuffer *, u32 count) */
static void dcb_set_num_instances(hle_call *c) {
    uint32_t w[2] = {0xc0002f00, hle_arg_u32(c, 1)};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 2));
}

/* u32 *sceAgcDcbSetIndexSize(CommandBuffer *, u8 index_size, u8 cache_policy): VGT_INDEX_TYPE */
static void dcb_set_index_size(hle_call *c) {
    uint32_t v = (uint8_t)((hle_arg_u32(c, 2) << 6) | (hle_arg_u32(c, 1) & 3));
    uint32_t w[3] = {0xc0017a00, 0x20000243, v | 0x400};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 3));
}
/* u32 *sceAgcDcbSetIndexSize_0600(CommandBuffer *, u8 index_size, u8 cache_policy, u32 primitive_restart) */
static void dcb_set_index_size_0600(hle_call *c) {
    uint32_t v = (uint8_t)((hle_arg_u32(c, 2) << 6) | (hle_arg_u32(c, 1) & 3));
    uint32_t w[3] = {0xc0017a00, 0x20000243, 0x400 + ((hle_arg_u32(c, 3) & 1) << 14) + v};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 3));
}

/* u32 *sceAgcDcbSetBaseIndirectArgs(CommandBuffer *, u32 shader_type, const void *args) */
static void dcb_set_base_indirect_args(hle_call *c) {
    uint64_t addr = hle_arg(c, 2);
    uint32_t w[4] = {(hle_arg_u32(c, 1) * 2) | 0xc0021100, 1, (uint32_t)addr & ~7u, (uint32_t)(addr >> 32)};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 4));
}

/* u32 *sceAgcDcbDispatchIndirect(CommandBuffer *, u32 args_offset, u32 modifier) */
static void dcb_dispatch_indirect(hle_call *c) {
    uint32_t w[3] = {0xc0011600, hle_arg_u32(c, 1), (hle_arg_u32(c, 2) & 0xa038) | trace_initiator(11) | 0x41};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 3));
}

/* u32 *sceAgcDcbSetIndexIndirectArgs(CommandBuffer *, const void *args, u16 count) */
static void dcb_set_index_indirect_args(hle_call *c) {
    uint64_t addr = hle_arg(c, 1);
    uint32_t w[4] = {0xc0029100, (uint32_t)addr & ~0xfu, (uint32_t)(addr >> 32), hle_arg_u32(c, 2) & 0xffff};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 4));
}

/* User SGPR registers an indirect draw loads its vertex offset / draw index / instance offset into:
 * bits 9 / 14 / 19 of the modifier (5 bits each) count from SPI_SHADER_USER_DATA 0x8c (0x10c for NGG,
 * stage bits 29-31 equal to 3 or 5); a field not enabled by modifier bits 0 / 1 / 2 is 0x280 (none) */
static uint32_t indirect_user_reg(uint32_t m, uint32_t shift) {
    uint32_t stage = (m >> 29) - 3;
    return 0x8c + ((stage & ~2u) == 0 ? 0x80 : 0) + ((m >> shift) & 0x1f);
}

/* u32 *sceAgcDcbDrawIndirect(CommandBuffer *, u32 args_offset, u64 modifier) */
static void dcb_draw_indirect(hle_call *c) {
    uint64_t mod = hle_arg(c, 2);
    uint32_t m = (uint32_t)mod;
    uint32_t w[5] = {0xc0032400, hle_arg_u32(c, 1), m & 1 ? indirect_user_reg(m, 9) : 0x280,
                     m & 4 ? indirect_user_reg(m, 19) : 0x280, 2 | draw_modifier_bits(mod) | trace_initiator(8)};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 5));
}

/* u32 *sceAgcDcbDrawIndexIndirect(CommandBuffer *, u32 args_offset, u64 modifier) */
static void dcb_draw_index_indirect(hle_call *c) {
    uint64_t mod = hle_arg(c, 2);
    uint32_t m = (uint32_t)mod;
    uint32_t lo = (m & 1 ? indirect_user_reg(m, 9) : 0x280) | (m & 2 ? indirect_user_reg(m, 14) << 16 : 0);
    uint32_t hi = (m & 4 ? indirect_user_reg(m, 19) : 0x280) | (m & 2) << 27;
    uint32_t w[5] = {0xc0032500, hle_arg_u32(c, 1), lo, hi, draw_modifier_bits(mod) | trace_initiator(4)};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 5));
}

/* Size of sceAgcDriverUserDataWritePacket's packet for a kind; our libSceAgcDriver writes none */
static uint64_t user_data_dwords(uint32_t kind) {
    (void)kind;
    return 0;
}

/* The byte libSceAgc sets in sceAgcInit from the executable's SDK version (and title workarounds
 * 0x52/0x53/0x70, never enabled by our kernel): 1 for a 4.x SDK, where ACQUIRE_MEM takes two packets */
static bool sdk4_acquire(hle_call *c) { return (hle_kernel_compiled_sdk_version(c) >> 24) == 4; }

/* Room for `dwords` at the cursor as the user-data-wrapped packets check it: no 4-byte rounding,
 * and the grow callback's answer is not looked at (only the space after it). The cursor is not
 * moved. 0 when there is no room. */
static guest_addr cb_room(hle_call *c, guest_addr buf, uint64_t dwords) {
    uint8_t *cb = (uint8_t *)hle_mem(c, buf, CB_SIZE);
    if (!cb) return 0;
    if (cb_available(cb) < dwords) {
        uint32_t reserved;
        memcpy(&reserved, cb + CB_RESERVED, 4);
        uint64_t need = (uint64_t)reserved + dwords, ok;
        guest_addr grow = rd64(cb, CB_GROW);
        if (!(need >> 32) && grow) runtime_call_nested(c->rt, grow, buf, need, rd64(cb, CB_USER), &ok);
        cb = (uint8_t *)hle_mem(c, buf, CB_SIZE);
        if (!cb || cb_available(cb) < dwords) return 0;
    }
    return rd64(cb, CB_UP);
}
static void cb_advance(hle_call *c, guest_addr buf, uint64_t dwords) {
    uint8_t *cb = (uint8_t *)hle_mem(c, buf, CB_SIZE);
    if (cb) {
        guest_addr up = rd64(cb, CB_UP) + dwords * 4;
        memcpy(cb + CB_UP, &up, 8);
    }
}

/* Multi draws: the packet sits between two user data packets (empty here) at the cursor, not rounded;
 * the reservation does not look at the grow callback's answer. Returns the packet's address. */
static guest_addr wrapped_packet(hle_call *c, guest_addr buf, const uint32_t *words, uint32_t n) {
    guest_addr start = cb_room(c, buf, 2 * user_data_dwords(0) + n);
    uint32_t *p = start ? cmd_ptr(c, start, n) : NULL;
    if (!p) return 0;
    memcpy(p, words, (size_t)n * 4);
    cb_advance(c, buf, n);
    return start;
}

/* u32 *sceAgcDcbDrawIndirectMulti(CommandBuffer *, u32 args_offset, u8 count_indirect, u32 max_count,
 *                                 u64 count_address, u32 stride, u64 modifier): DRAW_INDIRECT_MULTI */
static void dcb_draw_indirect_multi(hle_call *c) {
    uint64_t mod = hle_arg(c, 6), count_addr = hle_arg(c, 4);
    uint32_t m = (uint32_t)mod;
    uint32_t w[10] = {0xc0082c00,
                      hle_arg_u32(c, 1),
                      m & 1 ? indirect_user_reg(m, 9) : 0x280,
                      m & 4 ? indirect_user_reg(m, 19) : 0x280,
                      (m & 8 ? indirect_user_reg(m, 24) : 0x280) | (m & 0x10) << 23 | (hle_arg_u32(c, 2) & 1) << 30 |
                          ((m >> 3) & 1) << 31,
                      hle_arg_u32(c, 3),
                      (uint32_t)count_addr & ~3u,
                      (uint32_t)(count_addr >> 32),
                      hle_arg_u32(c, 5),
                      2 | draw_modifier_bits(mod) | trace_initiator(8)};
    hle_ret_u64(c, wrapped_packet(c, hle_arg_ptr(c, 0), w, 10));
}

/* u32 *sceAgcDcbDrawIndexIndirectMulti(CommandBuffer *, u32 args_offset, u8 count_indirect, u32 max_count,
 *                                      u64 count_address, u32 stride, u64 modifier): DRAW_INDEX_INDIRECT_MULTI */
static void dcb_draw_index_indirect_multi(hle_call *c) {
    uint64_t mod = hle_arg(c, 6), count_addr = hle_arg(c, 4);
    uint32_t m = (uint32_t)mod;
    uint32_t w[10] = {0xc0083800,
                      hle_arg_u32(c, 1),
                      (m & 1 ? indirect_user_reg(m, 9) : 0x280) | (m & 2 ? indirect_user_reg(m, 14) << 16 : 0),
                      m & 4 ? indirect_user_reg(m, 19) : 0x280,
                      (m & 2) << 27 | (m & 8 ? indirect_user_reg(m, 24) : 0x280) | (m & 0x10) << 23 |
                          (hle_arg_u32(c, 2) & 1) << 30 | ((m >> 3) & 1) << 31,
                      hle_arg_u32(c, 3),
                      (uint32_t)count_addr & ~3u,
                      (uint32_t)(count_addr >> 32),
                      hle_arg_u32(c, 5),
                      draw_modifier_bits(mod) | trace_initiator(5)};
    hle_ret_u64(c, wrapped_packet(c, hle_arg_ptr(c, 0), w, 10));
}

/* u32 *sceAgcDcbDrawIndexMultiInstanced(CommandBuffer *, u32 index_offset?, u64 index_address, u64 object_address,
 *                                       u32 count, u64 modifier): DRAW_INDEX_MULTI_INST */
static void dcb_draw_index_multi_instanced(hle_call *c) {
    uint64_t a2 = hle_arg(c, 2), a3 = hle_arg(c, 3), mod = hle_arg(c, 5);
    uint32_t count = hle_arg_u32(c, 4);
    uint32_t w[9] = {0xc0073a00,       hle_arg_u32(c, 1),   (uint32_t)a2, (uint32_t)(a2 >> 32), count ? count : 1,
                     (uint32_t)a3,     (uint32_t)(a3 >> 32), count,
                     0x80 | draw_modifier_bits(mod) | trace_initiator(6)};
    hle_ret_u64(c, wrapped_packet(c, hle_arg_ptr(c, 0), w, 9));
}

/* u32 *sceAgc{Dcb,Acb}MemSemaphore(CommandBuffer *, u64 address, u32 use_mailbox, u32 signal_type, u32 operation):
 * MEM_SEMAPHORE between user data packets; operation 6 also pads with a NOP the size of a user data packet
 * (none here), operation 7 adds a closing one. Unlike sceAgcCbMemSemaphore the high address is not masked. */
static void dcb_mem_semaphore(hle_call *c) {
    uint64_t addr = hle_arg(c, 1);
    uint32_t op = hle_arg_u32(c, 4) & 0xff;
    uint32_t w[4] = {0xc0023900, (uint32_t)addr & ~7u, (uint32_t)(addr >> 32),
                     op << 29 | (hle_arg_u32(c, 3) & 1) << 20 | (hle_arg_u32(c, 2) & 1) << 16};
    hle_ret_u64(c, wrapped_packet(c, hle_arg_ptr(c, 0), w, 4));
}

/* u32 *sceAgcAcbAtomicMem(CommandBuffer *, u32 op, u32 cache_policy?, u64 address, u8, u64 source, u64 compare,
 *                         u32 loop_cycles): ATOMIC_MEM without the Dcb's command field */
static void acb_atomic_mem(hle_call *c) {
    uint64_t addr = hle_arg(c, 3), src = hle_arg(c, 5), cmp = hle_arg(c, 6);
    uint32_t loop = hle_arg_u32(c, 7) >> 6;
    if (loop > 0xfff) loop = 0xfff;
    uint32_t w[9] = {0xc0071e00,
                     (hle_arg_u32(c, 4) & 3) << 25 | (hle_arg_u32(c, 2) & 0xf) << 8 | (hle_arg_u32(c, 1) & 0x7f),
                     (uint32_t)addr,
                     (uint32_t)(addr >> 32),
                     (uint32_t)src,
                     (uint32_t)(src >> 32),
                     (uint32_t)cmp,
                     (uint32_t)(cmp >> 32),
                     loop};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 9));
}

/* u32 *sceAgcAcbRewind(CommandBuffer *, u32 valid, u8 offload_polling): REWIND */
static void acb_rewind(hle_call *c) {
    uint32_t w[2] = {0xc0005900, hle_arg_u32(c, 1) << 31 | (hle_arg_u32(c, 2) & 1) << 24};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 2));
}

/* u32 *sceAgcAcbPrimeUtcl2(CommandBuffer *, u8 cache_perm, u8 prime_mode, u64 address, u32 pages): the Dcb
 * packet without bit 30 */
static void acb_prime_utcl2(hle_call *c) {
    uint64_t addr = hle_arg(c, 3);
    uint32_t w[5] = {0xc0035d00, ((((hle_arg_u32(c, 2) & 0xff) << 3) & 8) | (hle_arg_u32(c, 1) & 7)) & 0xff,
                     (uint32_t)addr & 0xffffc000, (uint32_t)(addr >> 32), hle_arg_u32(c, 4) & 0x3fff};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 5));
}

/* u32 *sceAgcDcbGetLodStats(CommandBuffer *, u32 mode, u64 address, u32 stride?, u8, u32, u8, u8): GET_LOD_STATS */
static void dcb_get_lod_stats(hle_call *c) {
    uint64_t addr = hle_arg(c, 2);
    uint32_t last = (hle_arg_u32(c, 1) & 3) << 28 | (hle_arg_u32(c, 6) & 1) << 19 | (hle_arg_u32(c, 5) & 1) << 18 |
                    (((hle_arg_u32(c, 4) & 0xff) << 10) + (hle_arg_u32(c, 7) & 0xff) * 4);
    uint32_t w[5] = {0xc0038e00, hle_arg_u32(c, 3), (uint32_t)addr & ~0x3fu, (uint32_t)(addr >> 32), last};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 5));
}

/* u32 *sceAgcDcbWaitRegMem(CommandBuffer *, u32 size, u32 compare_function, u8 operation, u8 cache_policy,
 *                          u64 address, u64 reference, u64 mask, u32 poll_cycles): WAIT_REG_MEM64 for
 * size 1, WAIT_REG_MEM for size 0 (else nothing), between two user data packets (empty here) */
static guest_addr wait_reg_mem(hle_call *c, guest_addr buf, uint32_t size, uint32_t cf, uint32_t op,
                               uint32_t policy, uint64_t addr, uint64_t ref, uint64_t mask, uint32_t poll) {
    cf &= 7;
    op &= 0xff;
    policy = (policy & 3) << 25;
    poll >>= 4;
    if (poll > 0xffff) poll = 0xffff;
    uint32_t n = size == 1 ? 9 : 7;
    guest_addr start = size <= 1 ? cb_room(c, buf, user_data_dwords(4) + user_data_dwords(0) + n) : 0;
    uint32_t *p = start ? cmd_ptr(c, start, n) : NULL;
    if (!p) return 0;
    if (size == 1) {
        uint32_t w[9] = {0xc0079300, (0x10 + cf + ((op & 6) << 5)) | (op & 1) << 8 | policy, (uint32_t)addr & ~7u,
                         (uint32_t)(addr >> 32) & 0x3ffff, (uint32_t)ref, (uint32_t)(ref >> 32), (uint32_t)mask,
                         (uint32_t)(mask >> 32), poll};
        memcpy(p, w, sizeof(w));
    } else {
        uint32_t w[7] = {0xc0053c00, (0x10 + cf + ((op & 0xc) << 4)) | (op & 3) << 8 | policy, (uint32_t)addr & ~3u,
                         (uint32_t)(addr >> 32) & 0x3ffff, (uint32_t)ref, (uint32_t)mask, poll};
        memcpy(p, w, sizeof(w));
    }
    cb_advance(c, buf, n);
    return start;
}
static void dcb_wait_reg_mem(hle_call *c) {
    hle_ret_u64(c, wait_reg_mem(c, hle_arg_ptr(c, 0), hle_arg_u32(c, 1), hle_arg_u32(c, 2), hle_arg_u32(c, 3),
                                hle_arg_u32(c, 4), hle_arg(c, 5), hle_arg(c, 6), hle_arg(c, 7), hle_arg_u32(c, 8)));
}
/* u32 *sceAgcAcbWaitRegMem(CommandBuffer *, u32 size, u32 compare_function, u8 cache_policy, u64 address,
 *                          u64 reference, u64 mask, u32 poll_cycles): the Dcb packet with operation 0 */
static void acb_wait_reg_mem(hle_call *c) {
    hle_ret_u64(c, wait_reg_mem(c, hle_arg_ptr(c, 0), hle_arg_u32(c, 1), hle_arg_u32(c, 2), 0, hle_arg_u32(c, 3),
                                hle_arg(c, 4), hle_arg(c, 5), hle_arg(c, 6), hle_arg_u32(c, 7)));
}

/* u32 *sceAgcDcbAcquireMem(CommandBuffer *, u8 engine, u32 cache_action, u32 gcr_cntl, u64 base, u64 size,
 *                          u32 poll_cycles): ACQUIRE_MEM. Executables built with a 4.x SDK get an extra one
 * first when gcr_cntl asks for both the 0x100 and 0x8 invalidations plus one of 0x2a0 (libSceAgc's
 * workaround); returns the first packet written, 0 if the last one did not fit. */
static guest_addr acquire_mem(hle_call *c, guest_addr buf, bool acb, uint32_t engine, uint32_t action, uint32_t gcr,
                              uint64_t base, uint64_t size, uint32_t poll) {
    engine = (engine & 0xff) << 31;
    poll >>= 4;
    if (poll > 0xffff) poll = 0xffff;
    if ((gcr & 0xc000) == 0x4000) gcr |= 0x8000;
    uint64_t bytes = (((base & 0xff) + size) & 0xffffffffffffull) + 0xff, limit = 0xffffffffff00ull - base;
    if (bytes > limit) bytes = limit; /* both cmp operands are unsigned */
    uint64_t units = bytes >> 8;
    /* sceAgcInit: bit0 = 4.x SDK and title workaround 0x52 off, bit1 = 4.x SDK with 0x52 on (bit2 = 0x53);
     * our kernel reports every title workaround off */
    uint32_t flag = sdk4_acquire(c) ? 1 : 0;
    guest_addr first = 0;
    bool workaround = false;
    if ((flag & 1) && (gcr & 0x108) == 0x108) {
        if (gcr & 0x2a0) {
            guest_addr cmd = cb_alloc(c, buf, 8);
            uint32_t *p = cmd ? cmd_ptr(c, cmd, 8) : NULL;
            if (!p) return 0;
            uint32_t w[8] = {0xc0065800, engine | (action & 0x6007fc0), (uint32_t)units, (uint8_t)(units >> 32),
                             (uint32_t)(base >> 8), (uint32_t)(base >> 40), poll, 0x100};
            if (acb) memset(w + 1, 0, 5 * 4); /* the async one leaves the range and base 0 */
            memcpy(p, w, sizeof(w));
            first = cmd;
            gcr &= ~0x100u;
            action = 0;
            workaround = true;
        } else gcr &= 0xfffffd53;
    } else if (!(flag & 1) && (flag & 2) && (gcr & 0x108) == 0x108) gcr &= ~0xcu;
    if (!workaround && (action & 0x4000000)) {
        action |= 0x4000;
        units = 0xfffffffffeull;
        base = 0x100;
        uint32_t v = (gcr & 2) ? (gcr & ~0xbu) + 1 : gcr & ~8u;
        gcr = (v & 0x1000) ? v & 0xffffeff7 : v;
    }
    guest_addr cmd = cb_alloc(c, buf, 8);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 8) : NULL;
    if (p) {
        uint32_t w[8] = {0xc0065800, engine | (action & 0x6007fc0), (uint32_t)units, (uint8_t)(units >> 32),
                         (uint32_t)(base >> 8), (uint32_t)(base >> 40), poll, gcr & 0x7ffff};
        memcpy(p, w, sizeof(w));
    }
    return p ? (first ? first : cmd) : 0;
}
static void dcb_acquire_mem(hle_call *c) {
    hle_ret_u64(c, acquire_mem(c, hle_arg_ptr(c, 0), false, hle_arg_u32(c, 1), hle_arg_u32(c, 2), hle_arg_u32(c, 3),
                               hle_arg(c, 4), hle_arg(c, 5), hle_arg_u32(c, 6)));
}
/* u32 *sceAgcAcbAcquireMem(CommandBuffer *, u32 gcr_cntl, u64 base, u64 size, u32 poll_cycles): the Dcb
 * packet without engine and cache action */
static void acb_acquire_mem(hle_call *c) {
    hle_ret_u64(c, acquire_mem(c, hle_arg_ptr(c, 0), true, 0, 0, hle_arg_u32(c, 1), hle_arg(c, 2), hle_arg(c, 3),
                               hle_arg_u32(c, 4)));
}

/* u32 *sceAgcDcbEventWrite(CommandBuffer *, u32 event_type, u64 address): EVENT_WRITE. Events 0x38/0x39
 * (ZPASS_DONE, SAMPLE_PIPELINESTAT) take an address (4 dwords); 7, 15, 16 get event index 4, the rest index 0 */
static void dcb_event_write(hle_call *c) {
    uint32_t ev = hle_arg_u32(c, 1);
    uint64_t addr = hle_arg(c, 2);
    uint32_t n = ((ev & 0xfe) == 0x38) ? 4 : 2;
    uint32_t w[4] = {((n << 16) + 0x3ffe0000u) | 0xc0004600u, 0, 0, 0};
    bool with_addr;
    if (ev <= 0x39 && ((0x18080ull >> ev) & 1)) {
        w[1] = (ev & 0xff) | 0x400;
        with_addr = false;
    } else if (ev <= 0x39 && ((0x300000000000000ull >> ev) & 1)) {
        w[1] = (ev & 0xff) | 0x100;
        with_addr = true;
    } else {
        w[1] = ev & 0x3f;
        with_addr = (ev & 0xfe) == 0x38; /* a high event number whose low byte is 0x38/0x39 */
    }
    if (with_addr) {
        w[2] = (uint32_t)addr & ~7u;
        w[3] = (uint32_t)(addr >> 32);
    }
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), n);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, n) : NULL;
    if (p) memcpy(p, w, n * 4);
    hle_ret_u64(c, p ? cmd : 0);
}

/* u32 *sceAgcDcbWriteData(CommandBuffer *, u8 dst_sel, u8 cache_policy, u64 address, const u32 *data, u32 count,
 *                         u8 write_confirm, u8 wr_one_addr): WRITE_DATA, header + first dword reserved first,
 * the rest of the data in a second reservation right after it */
static void write_data(hle_call *c, bool acb) {
    guest_addr buf = hle_arg_ptr(c, 0), data = hle_arg_ptr(c, 4);
    uint32_t sel = hle_arg_u32(c, 1) & 0xff, policy = hle_arg_u32(c, 2) & 3, count = hle_arg_u32(c, 5);
    uint64_t addr = hle_arg(c, 3);
    uint32_t confirm = hle_arg_u32(c, 6) & 1, one_addr = sel ? hle_arg_u32(c, 7) & 1 : 0;
    if (!cb_room(c, buf, (uint32_t)(count + 4))) {
        hle_ret_u64(c, 0);
        return;
    }
    const uint32_t *src = (const uint32_t *)hle_mem(c, data, 4);
    guest_addr cmd = src ? cb_alloc(c, buf, 5) : 0;
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 5) : NULL;
    if (!p) {
        hle_ret_u64(c, 0);
        return;
    }
    p[0] = ((((count - 1) * 4) << 14) + 0x30000) | 0xc0003700;
    p[1] = acb ? policy << 25 | one_addr << 20 | confirm << 16 | (sel & 0xf) << 8
               : (sel & 1) << 30 | policy << 25 | one_addr << 20 | confirm << 16 | (sel & 0x1e) << 7;
    p[2] = (uint32_t)addr & ~3u;
    p[3] = (uint32_t)(addr >> 32);
    p[4] = src[0];
    if (count >= 2) {
        guest_addr rest = cb_alloc(c, buf, count - 1);
        uint32_t *q = rest ? cmd_ptr(c, rest, count - 1) : NULL;
        src = (const uint32_t *)hle_mem(c, data, (uint64_t)count * 4);
        if (q && src) memcpy(q, src + 1, (size_t)(count - 1) * 4);
    }
    hle_ret_u64(c, cmd);
}
static void dcb_write_data(hle_call *c) { write_data(c, false); }
/* sceAgcAcbWriteData: same arguments; the async packet has no bit 30 and takes dst_sel in bits 8-11 */
static void acb_write_data(hle_call *c) { write_data(c, true); }

/* u32 *sceAgcAcbDmaData(CommandBuffer *, u8 dst_sel, u8 dst_cache, u64 dst, u32 src_sel, u8 src_cache, u64 src,
 *                       u32 bytes, u8 disable_wr_confirm, u8 raw_wait): DMA_DATA on the async queue (no engine
 * or cp_sync bits; its named counters are 0x14/0x24/0x25) */
static void acb_dma_data(hle_call *c) {
    uint32_t dsel = hle_arg_u32(c, 1) & 0xff, dcache = hle_arg_u32(c, 2) & 3, ssel = hle_arg_u32(c, 4);
    uint32_t scache = hle_arg_u32(c, 5) & 3, bytes = hle_arg_u32(c, 7);
    uint32_t no_confirm = hle_arg_u32(c, 8) & 1, raw_wait = hle_arg_u32(c, 9) & 1;
    uint64_t dst = hle_arg(c, 3), src;
    if (ssel == 0x14) src = 0x30174;
    else if (ssel == 0x24) src = 0x3017c;
    else if (ssel == 0x25) src = 0x30184;
    else src = hle_arg(c, 6);
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 7);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 7) : NULL;
    if (p) {
        uint32_t s = ssel & 0xff;
        p[0] = 0xc0055000;
        p[1] = (s & 3) << 29 | dcache << 25 | (dsel & 3) << 20 | scache << 13;
        p[2] = (uint32_t)src;
        p[3] = (uint32_t)(src >> 32);
        p[4] = (uint32_t)dst;
        p[5] = (uint32_t)(dst >> 32);
        p[6] = raw_wait << 31 | no_confirm << 30 | (dsel & 8) << 26 | (dsel & 4) << 25 | (s & 8) << 25 | (s & 4) << 24 |
               (bytes & 0x3ffffff);
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* u32 *sceAgcAcbEventWrite(CommandBuffer *, u32 event_type): EVENT_WRITE without address (index 4 for event 7) */
static void acb_event_write(hle_call *c) {
    uint32_t ev = hle_arg_u32(c, 1);
    uint32_t w[2] = {0xc0004600, (ev == 7 ? 0x400u : 0) | (ev & 0x3f)};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 2));
}

/* u32 *sceAgcAcbDispatchIndirect(CommandBuffer *, u64 args_address, u32 modifier): DISPATCH_INDIRECT with the
 * arguments' address in the packet */
static void acb_dispatch_indirect(hle_call *c) {
    uint64_t addr = hle_arg(c, 1);
    uint32_t w[4] = {0xc0021600, (uint32_t)addr, (uint32_t)(addr >> 32),
                     (hle_arg_u32(c, 2) & 0xa038) | trace_initiator(10) | 0x41};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 4));
}

/* u32 *sceAgcAcbJump(CommandBuffer *, u8 cache_policy, u64 address, u32 dwords): INDIRECT_BUFFER */
static void acb_jump(hle_call *c) {
    uint64_t addr = hle_arg(c, 2);
    uint32_t w[4] = {0xc0023f00, (uint32_t)addr & ~3u, (uint32_t)(addr >> 32),
                     (hle_arg_u32(c, 3) & 0xfffff) + ((hle_arg_u32(c, 1) & 3) << 28) + 0xf900000};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 4));
}

/* u32 *sceAgcDcbDmaData(CommandBuffer *, u8 engine, u8 dst_sel, u8 dst_cache, u64 dst, u32 src_sel, u8 src_cache,
 *                       u64 src, u32 bytes, u8 disable_wr_confirm, u8 raw_wait, u8 cp_sync): DMA_DATA.
 * src_sel 0x14/0x24/0x64 are named GPU counters whose register address the library fills in */
static void dcb_dma_data(hle_call *c) {
    uint32_t engine = hle_arg_u32(c, 1) & 0xff, dsel = hle_arg_u32(c, 2) & 0xff, dcache = hle_arg_u32(c, 3) & 3;
    uint64_t dst = hle_arg(c, 4), src;
    uint32_t ssel = hle_arg_u32(c, 5), scache = hle_arg_u32(c, 6) & 3, bytes = hle_arg_u32(c, 8);
    uint32_t no_confirm = hle_arg_u32(c, 9) & 1, raw_wait = hle_arg_u32(c, 10) & 1, cp_sync = hle_arg_u32(c, 11) & 1;
    if (ssel == 0x14) src = engine == 1 ? 0x30148 : 0x30174;
    else if (ssel == 0x24) src = engine == 1 ? 0x30150 : 0x3017c;
    else if (ssel == 0x64) src = engine == 1 ? 0x30158 : 0x30184;
    else src = hle_arg(c, 7);
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 7);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 7) : NULL;
    if (p) {
        uint32_t s = ssel & 0xff;
        p[0] = 0xc0055000;
        p[1] = (s & 3) << 29 | dcache << 25 | (dsel & 3) << 20 | scache << 13 | (engine & 1) | cp_sync << 31;
        p[2] = (uint32_t)src;
        p[3] = (uint32_t)(src >> 32);
        p[4] = (uint32_t)dst;
        p[5] = (uint32_t)(dst >> 32);
        p[6] = raw_wait << 31 | no_confirm << 30 | (dsel & 8) << 26 | (dsel & 4) << 25 | (s & 8) << 25 | (s & 4) << 24 |
               (bytes & 0x3ffffff);
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* u32 *sceAgcDcbSetFlip(CommandBuffer *, int video_handle, int index, u32 flip_mode, i64 flip_arg): the
 * driver's flip packet at the cursor (not rounded), its size asked from libSceAgcDriver */
static void cb_set_flip(hle_call *c) {
    guest_addr buf = hle_arg_ptr(c, 0);
    uint32_t n = hle_agc_driver_flip_packet_dwords();
    guest_addr start = cb_room(c, buf, n);
    if (!start) {
        hle_ret_u64(c, 0);
        return;
    }
    int32_t r = hle_agc_driver_set_flip(c, buf + CB_UP, n, hle_arg_u32(c, 1), hle_arg_u32(c, 2), hle_arg_u32(c, 3),
                                        hle_arg(c, 4));
    hle_ret_u64(c, r == 0 ? start : 0);
}

/* u32 *sceAgcDcbWaitUntilSafeForRendering(CommandBuffer *, int video_handle, int index) */
static void cb_wait_until_safe_for_rendering(hle_call *c) {
    guest_addr buf = hle_arg_ptr(c, 0);
    uint32_t n = hle_agc_driver_wait_rendering_packet_dwords();
    guest_addr start = cb_room(c, buf, n);
    if (!start) {
        hle_ret_u64(c, 0);
        return;
    }
    int32_t r = hle_agc_driver_wait_until_safe_for_rendering(c, buf + CB_UP, n, hle_arg_u32(c, 1), hle_arg_u32(c, 2));
    hle_ret_u64(c, r == 0 ? start : 0);
}

/* u32 *sceAgcDcbAtomicMem(CommandBuffer *, u32 command, u32 op, u32 cache_policy, u8 engine?, u64 address,
 *                         u64 source, u64 compare, u32 loop_cycles): ATOMIC_MEM */
static void dcb_atomic_mem(hle_call *c) {
    uint32_t a1 = hle_arg_u32(c, 1), a2 = hle_arg_u32(c, 2), a3 = hle_arg_u32(c, 3), a4 = hle_arg_u32(c, 4);
    uint64_t addr = hle_arg(c, 5), src = hle_arg(c, 6), cmp = hle_arg(c, 7);
    uint32_t loop = hle_arg_u32(c, 8) >> 6;
    if (loop > 0xfff) loop = 0xfff;
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 9);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 9) : NULL;
    if (p) {
        uint32_t w[9] = {0xc0071e00,
                         a1 << 30 | (a4 & 3) << 25 | (a3 & 0xf) << 8 | (a2 & 0x7f),
                         (uint32_t)addr,
                         (uint32_t)(addr >> 32),
                         (uint32_t)src,
                         (uint32_t)(src >> 32),
                         (uint32_t)cmp,
                         (uint32_t)(cmp >> 32),
                         loop};
        memcpy(p, w, sizeof(w));
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* u32 *sceAgcDcbAtomicGds(CommandBuffer *, u32 engine, u32 op, u32 ..., u32, u32, u16 gds_offset0, u16 gds_offset1,
 *                         u32, u32, u64 source0, u64 source1): ATOMIC_GDS, fields packed as the library does */
/* `k` is the index of the op argument (2 on Dcb, which takes the engine first; 1 on Acb); `op_mask` keeps
 * op bits 0-6 and 16 (original) or 0-7 (_0900) */
static void atomic_gds(hle_call *c, uint32_t k, uint32_t op_mask) {
    uint32_t a1 = k == 2 ? hle_arg_u32(c, 1) : 0, a2 = hle_arg_u32(c, k), a3 = hle_arg_u32(c, k + 1);
    uint32_t a4 = hle_arg_u32(c, k + 2), a5 = hle_arg_u32(c, k + 3), a6 = hle_arg_u32(c, k + 4) & 0xffff;
    uint32_t a7 = hle_arg_u32(c, k + 5) & 0xffff, a8 = hle_arg_u32(c, k + 6), a9 = hle_arg_u32(c, k + 7);
    uint64_t s0 = hle_arg(c, k + 8), s1 = hle_arg(c, k + 9);
    uint32_t bit18 = (a2 & 0x20) << 13, flag = (a3 == 1 && !bit18) ? 1 : 0;
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 11);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 11) : NULL;
    if (p) {
        uint32_t w[11] = {0xc0091d00,
                          a1 << 30 | (a2 & 0x40) << 14 | (a2 & op_mask) | ((a2 << 7) & 0x10000) | bit18 | flag << 17,
                          (a5 & 0x3f) | (a4 & 1) << 8,
                          a6,
                          a7,
                          a8 & 0xff00ff,
                          a9,
                          (uint32_t)s0,
                          (uint32_t)(s0 >> 32),
                          (uint32_t)s1,
                          (uint32_t)(s1 >> 32)};
        memcpy(p, w, sizeof(w));
    }
    hle_ret_u64(c, p ? cmd : 0);
}
static void dcb_atomic_gds(hle_call *c) { atomic_gds(c, 2, 0x1007f); }
static void dcb_atomic_gds_0900(hle_call *c) { atomic_gds(c, 2, 0xff); }
/* sceAgcAcbAtomicGds(_0900): the same without the engine argument and field */
static void acb_atomic_gds(hle_call *c) { atomic_gds(c, 1, 0x1007f); }
static void acb_atomic_gds_0900(hle_call *c) { atomic_gds(c, 1, 0xff); }

/* u32 *sceAgcDcbClearState(CommandBuffer *, u32 command): CLEAR_STATE */
static void dcb_clear_state(hle_call *c) {
    uint32_t cmdword = hle_arg_u32(c, 1) & 0xf;
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 2);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 2) : NULL;
    if (p) {
        p[0] = 0xc0001200;
        p[1] = cmdword;
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* u32 *sceAgcDcbPrimeUtcl2(CommandBuffer *, u8 cache_perm, u8 prime_mode, u64 address, u32 pages):
 * PRIME_UTCL2 (address in 16 KiB pages) */
static void dcb_prime_utcl2(hle_call *c) {
    uint64_t addr = hle_arg(c, 3);
    uint32_t mode = ((((hle_arg_u32(c, 2) & 0xff) << 3) & 8) | (hle_arg_u32(c, 1) & 7)) & 0xff;
    uint32_t pages = hle_arg_u32(c, 4) & 0x3fff;
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 5);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 5) : NULL;
    if (p) {
        p[0] = 0xc0035d00;
        p[1] = mode | 0x40000000;
        p[2] = (uint32_t)addr & 0xffffc000;
        p[3] = (uint32_t)(addr >> 32);
        p[4] = pages;
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* u32 *sceAgcDcbSetPredication(CommandBuffer *, u32 hint, u32 operation, u32 action, u64 address):
 * SET_PREDICATION */
static void dcb_set_predication(hle_call *c) {
    uint64_t addr = hle_arg(c, 4);
    uint32_t flags = (hle_arg_u32(c, 2) & 7) << 16 | (hle_arg_u32(c, 1) & 1) << 8 | (hle_arg_u32(c, 3) & 1) << 12;
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 4);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 4) : NULL;
    if (p) {
        p[0] = 0xc0022000;
        p[1] = flags;
        p[2] = (uint32_t)addr & ~0xfu;
        p[3] = (uint32_t)(addr >> 32);
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* u32 *sceAgcDcbCopyData(CommandBuffer *, u8 dst_sel, u8 dst_cache, u64 dst, u32 src_sel, u32 src_cache, u64 src,
 *                        u8 count_sel, u8 write_confirm): COPY_DATA (selectors as the library packs them) */
static void copy_data(hle_call *c, bool acb) {
    uint32_t dsel = hle_arg_u32(c, 1) & 0xff, dcache = hle_arg_u32(c, 2) & 3, ssel = hle_arg_u32(c, 4);
    uint32_t scache = hle_arg_u32(c, 5) & 3, count_sel = hle_arg_u32(c, 7) & 1, confirm = hle_arg_u32(c, 8) & 1;
    uint64_t dst = hle_arg(c, 3), src = hle_arg(c, 6);
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 6);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 6) : NULL;
    if (p) {
        p[0] = 0xc0044000;
        p[1] = acb ? dcache << 25 | confirm << 20 | count_sel << 16 | scache << 13 | (dsel & 0xf) << 8 | (ssel & 0xf)
                   : (ssel & 1) << 30 | dcache << 25 | confirm << 20 | count_sel << 16 | scache << 13 |
                         ((dsel >> 1) & 0xf) << 8 | ((ssel >> 1) & 0xf);
        p[2] = (uint32_t)src;
        p[3] = (uint32_t)(src >> 32);
        p[4] = (uint32_t)dst;
        p[5] = (uint32_t)(dst >> 32);
    }
    hle_ret_u64(c, p ? cmd : 0);
}
static void dcb_copy_data(hle_call *c) { copy_data(c, false); }
/* sceAgcAcbCopyData: same arguments, selectors in 4-bit fields without the Dcb's bit 30 */
static void acb_copy_data(hle_call *c) { copy_data(c, true); }

/* u32 *sceAgcDcbJump(CommandBuffer *, u32 valid, u8 cache_policy, u64 address, u32 dwords): INDIRECT_BUFFER
 * that chains to another command buffer */
static void dcb_jump(hle_call *c) {
    uint64_t addr = hle_arg(c, 3);
    uint32_t last = ((hle_arg_u32(c, 1) & 1) << 20) + (((hle_arg_u32(c, 2) & 3) << 28) | (hle_arg_u32(c, 4) & 0xfffff)) +
                    0xf200000;
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 4);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 4) : NULL;
    if (p) {
        p[0] = 0xc0023f00;
        p[1] = (uint32_t)addr & ~3u;
        p[2] = (uint32_t)(addr >> 32);
        p[3] = last;
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* u32 *sceAgcDcbRewind(CommandBuffer *, u32 valid): REWIND */
static void dcb_rewind(hle_call *c) {
    uint32_t valid = hle_arg_u32(c, 1) << 31;
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 2);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 2) : NULL;
    if (p) {
        p[0] = 0xc0005900;
        p[1] = valid;
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* u32 *sceAgcDcbCondExec(CommandBuffer *, u64 address, u32 dwords): COND_EXEC skipping the next `dwords`
 * when the dword at `address` is 0 */
static void dcb_cond_exec(hle_call *c) {
    uint64_t addr = hle_arg(c, 1);
    uint32_t n = hle_arg_u32(c, 2) & 0x3fff;
    guest_addr cmd = cb_alloc(c, hle_arg_ptr(c, 0), 5);
    uint32_t *p = cmd ? cmd_ptr(c, cmd, 5) : NULL;
    if (p) {
        p[0] = 0xc0032200;
        p[1] = (uint32_t)addr & ~3u;
        p[2] = (uint32_t)(addr >> 32);
        p[3] = 0;
        p[4] = n;
    }
    hle_ret_u64(c, p ? cmd : 0);
}

/* Push/Pop/SetMarker(Span) and SetWorkloadsActive/SetWorkloadComplete/SetWorkloadStreamInactive: a
 * libSceAgcDriver packet (marker user data, workload timing). Ours are 0 dwords and write nothing, so
 * the call answers the cursor and leaves it where it is. */
static void cb_marker(hle_call *c) { hle_ret_u64(c, cb_room(c, hle_arg_ptr(c, 0), user_data_dwords(0))); }

/* u32 *sceAgcDcbStallCommandBufferParser(CommandBuffer *) */
static void dcb_stall_parser(hle_call *c) {
    uint32_t w[2] = {0xc0004200, 0};
    hle_ret_u64(c, put_packet(c, hle_arg_ptr(c, 0), w, 2));
}

static void ret_8(hle_call *c) { hle_ret_u64(c, 8); }
static void ret_12(hle_call *c) { hle_ret_u64(c, 0xc); }
static void ret_16(hle_call *c) { hle_ret_u64(c, 0x10); }
static void ret_24(hle_call *c) { hle_ret_u64(c, 0x18); }
static void ret_28(hle_call *c) { hle_ret_u64(c, 0x1c); }
static void ret_44(hle_call *c) { hle_ret_u64(c, 0x2c); }

static void acquire_mem_get_size(hle_call *c) { hle_ret_u64(c, 0x20 + (sdk4_acquire(c) ? 0x20 : 0)); }
static void write_data_get_size(hle_call *c) { hle_ret_u64(c, (uint32_t)(hle_arg_u32(c, 0) * 4 + 0x10)); }
static void dcb_event_write_get_size(hle_call *c) {
    hle_ret_u64(c, (hle_arg_u32(c, 0) & 0xfe) == 0x38 ? 0x10 : 8);
}
/* (u32 type): 0x120 for type 1, 0x10 for type 0, 0 otherwise */
static void begin_occlusion_query_get_size(hle_call *c) {
    uint32_t t = hle_arg_u32(c, 0);
    hle_ret_u64(c, t == 1 ? 0x120 : t == 0 ? 0x10 : 0);
}
static void context_state_op_get_size(hle_call *c) {
    static const uint64_t sizes[4] = {0x14, 0x6c, 0x6c, 0x80};
    uint32_t op = hle_arg_u32(c, 0);
    hle_ret_u64(c, op <= 3 ? sizes[op] : 0);
}
static void indirect_multi_get_size(hle_call *c) { hle_ret_u64(c, (uint32_t)(user_data_dwords(0) * 2 + 10) * 4); }
static void multi_instanced_get_size(hle_call *c) { hle_ret_u64(c, (uint32_t)(user_data_dwords(0) * 2 + 9) * 4); }
/* (u32 type): type 1 0x24, type 0 0x1c (plus two user data packets), else 0 */
static void wait_on_address_get_size(hle_call *c) {
    uint32_t t = hle_arg_u32(c, 0);
    uint64_t user = (uint32_t)(user_data_dwords(4) + user_data_dwords(0));
    hle_ret_u64(c, t == 1 ? user * 4 + 0x24 : t == 0 ? user * 4 + 0x1c : 0);
}

/* ---- Packet patching: change fields of a packet already written ----
 * Each checks the packet's opcode (byte 1 of the header) and answers 0x8A6C000C
 * (invalid packet) when it is another one, as the library does. */
#define AGC_ERROR_INVALID_PACKET ((int32_t)0x8a6c000c)

static uint32_t *pkt_words(hle_call *c, guest_addr pkt, uint32_t dwords) {
    return (uint32_t *)hle_mem(c, pkt, (uint64_t)dwords * 4);
}
static uint32_t pkt_op(const uint32_t *p) { return (p[0] >> 8) & 0xff; }
static void set_lo_addr(uint32_t *lo, uint32_t keep_mask, uint64_t addr) { *lo = (*lo & keep_mask) | ((uint32_t)addr & ~keep_mask); }

/* Packet length in dwords from its header: a NOP of 0x3fff (count field all ones) is 1 dword */
static uint32_t header_dwords(uint32_t w0) {
    return (w0 & 0x3fffff00) == 0x3fff1000 ? 1 : ((w0 >> 16) & 0x3fff) + 2;
}

/* int (u32 *packet, int field ...): the packet is checked for `op`, then `patch` writes */
static int32_t patch_check(hle_call *c, guest_addr pkt, uint32_t op, uint32_t dwords, uint32_t **out) {
    uint32_t *p = pkt_words(c, pkt, dwords);
    *out = p;
    return p && pkt_op(p) == op ? 0 : AGC_ERROR_INVALID_PACKET;
}

/* Set{Sh,Cx,Uc}RegIndirectPatch*: SET_*_REG_INDIRECT is [hdr, addr lo, addr hi, 0x80000000, count] */
static void reg_indirect_set_address(hle_call *c, uint32_t op) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), op, 5, &p);
    if (!r) {
        uint64_t addr = hle_arg(c, 1);
        set_lo_addr(&p[1], 3, addr);
        p[2] = (uint32_t)(addr >> 32);
    }
    hle_ret_s32(c, r);
}
static void reg_indirect_add_registers(hle_call *c, uint32_t op) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), op, 5, &p);
    if (!r) p[4] = (p[4] & 0xffffc000) | ((p[4] + hle_arg_u32(c, 1)) & 0x3fff);
    hle_ret_s32(c, r);
}
static void reg_indirect_set_num_registers(hle_call *c, uint32_t op) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), op, 5, &p);
    if (!r) p[4] = (p[4] & 0xffffc000) | (hle_arg_u32(c, 1) & 0x3fff);
    hle_ret_s32(c, r);
}
static void sh_indirect_set_address(hle_call *c) { reg_indirect_set_address(c, 0x63); }
static void cx_indirect_set_address(hle_call *c) { reg_indirect_set_address(c, 0x9f); }
static void uc_indirect_set_address(hle_call *c) { reg_indirect_set_address(c, 0x64); }
static void sh_indirect_add_registers(hle_call *c) { reg_indirect_add_registers(c, 0x63); }
static void cx_indirect_add_registers(hle_call *c) { reg_indirect_add_registers(c, 0x9f); }
static void uc_indirect_add_registers(hle_call *c) { reg_indirect_add_registers(c, 0x64); }
static void sh_indirect_set_num_registers(hle_call *c) { reg_indirect_set_num_registers(c, 0x63); }
static void cx_indirect_set_num_registers(hle_call *c) { reg_indirect_set_num_registers(c, 0x9f); }
static void uc_indirect_set_num_registers(hle_call *c) { reg_indirect_set_num_registers(c, 0x64); }

/* WaitRegMemPatch*: the packet given is the one sceAgc*WaitRegMem returned, which starts with the
 * driver's 4-dword user data packet (a SET_UCONFIG_REG holding the address); the WAIT_REG_MEM(64)
 * follows it. Without that user data packet the library refuses the patch. */
static uint32_t *wait_packet(hle_call *c, guest_addr pkt, uint32_t **user_data) {
    uint32_t *p = pkt_words(c, pkt, 1);
    if (!p) return NULL;
    uint32_t skip = header_dwords(p[0]);
    if ((p[0] & 0xff00) != 0x7900 || skip != 4) return NULL;
    *user_data = pkt_words(c, pkt, 4);
    uint32_t *w = pkt_words(c, pkt + 16, 9);
    return *user_data && w ? w : NULL;
}
static void wait_reg_mem_patch_address(hle_call *c) {
    uint32_t *ud, *w = wait_packet(c, hle_arg_ptr(c, 0), &ud);
    uint64_t addr = hle_arg(c, 1);
    if (!w) {
        hle_ret_s32(c, AGC_ERROR_INVALID_PACKET);
        return;
    }
    uint16_t hi = (uint16_t)(addr >> 32);
    memcpy((uint8_t *)ud + 8, &hi, 2);
    ud[3] = (uint32_t)addr;
    uint32_t op = pkt_op(w);
    if (op != 0x3c && op != 0x93) {
        hle_ret_s32(c, AGC_ERROR_INVALID_PACKET);
        return;
    }
    set_lo_addr(&w[2], op == 0x93 ? 7 : 3, addr);
    w[3] = (w[3] & 0xfffc0000) | ((uint32_t)(addr >> 32) & 0x3ffff);
    hle_ret_s32(c, 0);
}
static void wait_reg_mem_patch_compare_function(hle_call *c) {
    uint32_t *ud, *w = wait_packet(c, hle_arg_ptr(c, 0), &ud);
    if (!w || (pkt_op(w) != 0x3c && pkt_op(w) != 0x93)) {
        hle_ret_s32(c, AGC_ERROR_INVALID_PACKET);
        return;
    }
    w[1] = (w[1] & ~7u) | (hle_arg_u32(c, 1) & 7);
    hle_ret_s32(c, 0);
}
static void wait_reg_mem_patch_reference(hle_call *c) {
    uint32_t *ud, *w = wait_packet(c, hle_arg_ptr(c, 0), &ud);
    if (!w || (pkt_op(w) != 0x3c && pkt_op(w) != 0x93)) {
        hle_ret_s32(c, AGC_ERROR_INVALID_PACKET);
        return;
    }
    w[4] = hle_arg_u32(c, 1);
    hle_ret_s32(c, 0);
}
static void wait_reg_mem_patch_mask(hle_call *c) {
    uint32_t *ud, *w = wait_packet(c, hle_arg_ptr(c, 0), &ud);
    if (!w || (pkt_op(w) != 0x3c && pkt_op(w) != 0x93)) {
        hle_ret_s32(c, AGC_ERROR_INVALID_PACKET);
        return;
    }
    w[pkt_op(w) == 0x3c ? 5 : 6] = hle_arg_u32(c, 1);
    hle_ret_s32(c, 0);
}

/* QueueEndOfPipeActionPatch*: RELEASE_MEM [hdr, event/cache, sel/int, addr lo, addr hi, data lo, data hi, ctx] */
static bool eop_no_address(const uint32_t *p) { return ((p[2] >> 24) & 7) == 4; } /* int_sel 4: no write */
static void eop_patch_address(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x49, 8, &p);
    if (!r && !eop_no_address(p)) {
        uint64_t addr = hle_arg(c, 1);
        set_lo_addr(&p[3], 3, addr);
        p[4] = (uint32_t)(addr >> 32);
    }
    hle_ret_s32(c, r);
}
static void eop_patch_data(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x49, 8, &p);
    if (!r && !eop_no_address(p) && (p[2] >> 29) != 5) {
        uint64_t data = hle_arg(c, 1);
        p[5] = (uint32_t)data;
        p[6] = (uint32_t)(data >> 32);
    }
    hle_ret_s32(c, r);
}
static void eop_patch_gcr_cntl(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x49, 8, &p);
    if (!r) p[1] = (p[1] & 0xff000fff) | (hle_arg_u32(c, 1) & 0xfff) << 12;
    hle_ret_s32(c, r);
}
static void eop_patch_type(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x49, 8, &p);
    if (!r) {
        uint32_t ev = hle_arg_u32(c, 1) & 0xff;
        p[1] = (p[1] & 0xfffff0c0) + 0x500 + ((ev & 0x3f) | (ev >= 0x2f ? 0x100u : 0));
    }
    hle_ret_s32(c, r);
}

/* (Async)CondExecPatch*: COND_EXEC [hdr, addr lo, addr hi, 0, dwords] */
static void cond_exec_patch_set_command_address(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x22, 5, &p);
    if (!r) {
        uint64_t addr = hle_arg(c, 1);
        set_lo_addr(&p[1], 3, addr);
        p[2] = (uint32_t)(addr >> 32);
    }
    hle_ret_s32(c, r);
}
/* (u32 *packet, u32 *end): the packets to skip are those between this one and `end` */
static void cond_exec_patch_set_end(hle_call *c) {
    guest_addr pkt = hle_arg_ptr(c, 0);
    uint32_t *p;
    int32_t r = patch_check(c, pkt, 0x22, 5, &p);
    if (!r) {
        uint32_t diff = (uint32_t)hle_arg(c, 1) - (uint32_t)pkt;
        p[4] = (p[4] & 0xffffc000) | ((diff / 4 + 0x3ffb) & 0x3fff);
    }
    hle_ret_s32(c, r);
}

/* (Async)RewindPatchSetRewindState(u32 *packet, u8 valid) */
static void rewind_patch_set_state(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x59, 2, &p);
    if (!r) p[1] = (p[1] & 0x7fffffff) | (hle_arg_u32(c, 1) & 0xff) << 31;
    hle_ret_s32(c, r);
}

/* JumpPatchSetTarget(u32 *packet, u64 address, u32 dwords) and _0300 (u32 *packet, u8 cache_policy,
 * u64 address, u32 dwords): INDIRECT_BUFFER [hdr, addr lo, addr hi, size | policy << 28 | flags] */
static void jump_patch_set_target(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x3f, 4, &p);
    if (!r) {
        uint64_t addr = hle_arg(c, 1);
        set_lo_addr(&p[1], 3, addr);
        p[2] = (uint32_t)(addr >> 32);
        p[3] = (p[3] & 0xfff00000) | (hle_arg_u32(c, 2) & 0xfffff);
    }
    hle_ret_s32(c, r);
}
static void jump_patch_set_target_0300(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x3f, 4, &p);
    if (!r) {
        uint64_t addr = hle_arg(c, 2);
        set_lo_addr(&p[1], 3, addr);
        p[2] = (uint32_t)(addr >> 32);
        p[3] = (hle_arg_u32(c, 1) & 3) << 28 | (p[3] & 0xcff00000) | (hle_arg_u32(c, 3) & 0xfffff);
    }
    hle_ret_s32(c, r);
}

/* BranchPatch*: the 14-dword branch (sceAgcCbBranch): compare address at dwords 2-3, "then" indirect
 * buffer at 8-10, "else" one at 11-13 */
static void branch_patch_set_compare_address(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x3f, 14, &p);
    if (!r) {
        uint64_t addr = hle_arg(c, 1);
        set_lo_addr(&p[2], 7, addr);
        p[3] = (uint32_t)(addr >> 32);
    }
    hle_ret_s32(c, r);
}
static void branch_target(hle_call *c, uint32_t first, bool with_policy) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x3f, 14, &p);
    if (!r) {
        uint32_t k = with_policy ? 2 : 1;
        uint64_t addr = hle_arg(c, k);
        set_lo_addr(&p[first], 3, addr);
        p[first + 1] = (uint32_t)(addr >> 32);
        uint32_t size = hle_arg_u32(c, k + 1) & 0xfffff;
        p[first + 2] = with_policy ? (hle_arg_u32(c, 1) & 3) << 28 | (p[first + 2] & 0xcff00000) | size
                                   : (p[first + 2] & 0xfff00000) | size;
    }
    hle_ret_s32(c, r);
}
static void branch_patch_set_then_target(hle_call *c) { branch_target(c, 8, false); }
static void branch_patch_set_else_target(hle_call *c) { branch_target(c, 11, false); }
static void branch_patch_set_then_target_0300(hle_call *c) { branch_target(c, 8, true); }
static void branch_patch_set_else_target_0300(hle_call *c) { branch_target(c, 11, true); }

/* DmaDataPatch*: DMA_DATA [hdr, control, src lo/hi, dst lo/hi, command] */
static void dma_data_patch_qword(hle_call *c, uint32_t at) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x50, 7, &p);
    if (!r) {
        uint64_t v = hle_arg(c, 1);
        p[at] = (uint32_t)v;
        p[at + 1] = (uint32_t)(v >> 32);
    }
    hle_ret_s32(c, r);
}
static void dma_data_patch_set_dst(hle_call *c) { dma_data_patch_qword(c, 4); }
static void dma_data_patch_set_src(hle_call *c) { dma_data_patch_qword(c, 2); }

/* (Async)WriteDataPatch*: WRITE_DATA [hdr, control, addr lo, addr hi, data...] */
static void write_data_patch_set_address(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x37, 4, &p);
    if (!r) {
        uint64_t v = hle_arg(c, 1);
        p[2] = (uint32_t)v;
        p[3] = (uint32_t)(v >> 32);
    }
    hle_ret_s32(c, r);
}
static void write_data_patch_set_cache_policy(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x37, 2, &p);
    if (!r) p[1] = (p[1] & 0xf9ffffff) | (hle_arg_u32(c, 1) & 3) << 25;
    hle_ret_s32(c, r);
}
static void write_data_patch_set_dst(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x37, 2, &p);
    if (!r) {
        uint32_t sel = hle_arg_u32(c, 1) & 0xff;
        p[1] = (p[1] & 0x3ffff0ff) | ((sel << 30 | sel << 7) & 0x40000f00);
    }
    hle_ret_s32(c, r);
}
static void async_write_data_patch_set_dst(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x37, 2, &p);
    if (!r) p[1] = (p[1] & 0xfffff0ff) | (hle_arg_u32(c, 1) & 0xf) << 8;
    hle_ret_s32(c, r);
}

/* int sceAgcAcquireMemSetEngine(u32 *packet, u8 engine) */
static void acquire_mem_set_engine(hle_call *c) {
    uint32_t *p;
    int32_t r = patch_check(c, hle_arg_ptr(c, 0), 0x58, 2, &p);
    if (!r) p[1] = (p[1] & 0x7fffffff) | (hle_arg_u32(c, 1) & 0xff) << 31;
    hle_ret_s32(c, r);
}

/* int sceAgcSetNop(u32 *packet): turns the packet into a NOP of the same length */
static void set_nop(hle_call *c) {
    uint8_t *p = (uint8_t *)hle_mem(c, hle_arg_ptr(c, 0), 4);
    if (p) p[1] = 0x10;
    hle_ret_s32(c, 0);
}

/* u32 sceAgcGetPacketSize(const u32 *packet): its length in dwords */
static void get_packet_size(hle_call *c) {
    uint32_t *p = pkt_words(c, hle_arg_ptr(c, 0), 1);
    hle_ret_u32(c, p ? header_dwords(p[0]) : 0);
}

/* int sceAgcSetPacketPredication(u32 *packet, u32 predicate): header bit 0 */
static void set_packet_predication(hle_call *c) {
    uint32_t *p = pkt_words(c, hle_arg_ptr(c, 0), 1);
    if (p) p[0] = (p[0] & ~1u) | (hle_arg_u32(c, 1) == 1 ? 1 : 0);
    hle_ret_s32(c, 0);
}

/* int sceAgcSetRangePredication(u32 *begin, u32 *end, u8 predicate): every packet in [begin, end) */
static void set_range_predication(hle_call *c) {
    guest_addr at = hle_arg_ptr(c, 0), end = hle_arg_ptr(c, 1);
    uint32_t bit = (hle_arg_u32(c, 2) & 0xff) == 1 ? 1 : 0;
    while (at < end) {
        uint32_t *p = pkt_words(c, at, 1);
        if (!p) break;
        uint32_t w0 = p[0];
        p[0] = (w0 & ~1u) | bit;
        at += (guest_addr)header_dwords(w0) * 4;
    }
    hle_ret_s32(c, 0);
}

/* int sceAgcGetDataPacketPayloadAddress(void **out, const u32 *packet, int is_user_data): the payload after
 * the header (and the user data tag) */
static void get_data_packet_payload_address(hle_call *c) {
    guest_addr pkt = hle_arg_ptr(c, 1);
    uint64_t *out = (uint64_t *)hle_mem(c, hle_arg_ptr(c, 0), 8);
    if (out) *out = pkt + 4 + (hle_arg_u32(c, 2) ? 4 : 0);
    hle_ret_s32(c, 0);
}
/* _0090: a NOP whose count field is all ones has no payload (null) */
static void get_data_packet_payload_address_0090(hle_call *c) {
    guest_addr pkt = hle_arg_ptr(c, 1);
    uint64_t *out = (uint64_t *)hle_mem(c, hle_arg_ptr(c, 0), 8);
    uint64_t v = pkt + 8;
    if (!hle_arg_u32(c, 2)) {
        uint32_t *p = pkt_words(c, pkt, 1);
        v = p && (~p[0] & 0x3fff0000) ? pkt + 4 : 0;
    }
    if (out) *out = v;
    hle_ret_s32(c, 0);
}
/* int sceAgcGetDataPacketPayloadRange(struct {void *ptr; u64 bytes} *out, const u32 *packet, int is_user_data) */
static void get_data_packet_payload_range(hle_call *c) {
    guest_addr pkt = hle_arg_ptr(c, 1);
    uint64_t *out = (uint64_t *)hle_mem(c, hle_arg_ptr(c, 0), 16);
    uint32_t *p = pkt_words(c, pkt, 1);
    if (out && p) {
        if (hle_arg_u32(c, 2)) {
            out[0] = pkt + 8;
            out[1] = (p[0] >> 14) & 0xfffc;
        } else if (!(~p[0] & 0x3fff0000)) {
            out[0] = out[1] = 0;
        } else {
            out[0] = pkt + 4;
            out[1] = (uint64_t)((p[0] >> 16) & 0x3fff) * 4 + 4;
        }
    }
    hle_ret_s32(c, 0);
}

/* ---- Library state and small queries ---- */

/* Semaphore memory set once by sceAgcSet(Amm)SemaphoreMemory; labels are 32 bytes each */
static guest_addr g_sem_base;
static uint64_t g_sem_size;
static uint32_t g_shader_instrumentation;

#define AGC_ERROR_INVALID_ALIGNMENT ((int32_t)0x8a6c0002)
#define AGC_ERROR_INVALID_SIZE ((int32_t)0x8a6c000b)
#define AGC_ERROR_ALREADY_SET ((int32_t)0x8a6c0048)
#define AGC_ERROR_NOT_SET ((int32_t)0x8a6c0049)

/* Both answer as the library: 16 KiB aligned address and size, set only once; the driver is told
 * (sceAgcDriverPassInfoDownward, a no-op in ours) and the memory is cleared */
static void set_semaphore_memory_common(hle_call *c, bool amm) {
    guest_addr addr = hle_arg_ptr(c, 0);
    uint64_t size = hle_arg(c, 1);
    int32_t r = 0;
    if (g_sem_size) r = AGC_ERROR_ALREADY_SET;
    else if (size & 0x3fff) r = AGC_ERROR_INVALID_ALIGNMENT;
    else if (!amm && size > 0x40000000) r = AGC_ERROR_INVALID_SIZE;
    else if (addr & 0x3fff) r = AGC_ERROR_INVALID_ALIGNMENT;
    if (!r) {
        void *mem = size ? hle_mem(c, addr, size) : NULL;
        g_sem_base = addr;
        g_sem_size = size;
        if (mem) memset(mem, 0, size);
    }
    hle_ret_s32(c, r);
}
/* int sceAgcSetSemaphoreMemory(void *base, u64 size) */
static void set_semaphore_memory(hle_call *c) { set_semaphore_memory_common(c, false); }
/* int sceAgcSetAmmSemaphoreMemory(void *base, u64 size) */
static void set_amm_semaphore_memory(hle_call *c) { set_semaphore_memory_common(c, true); }

/* int sceAgcGetSemaphoreLabel(u32 index, void **label) */
static void get_semaphore_label(hle_call *c) {
    uint64_t off = (uint64_t)hle_arg_u32(c, 0) * 32;
    if (!g_sem_size) {
        hle_ret_s32(c, AGC_ERROR_NOT_SET);
        return;
    }
    if (off + 32 > g_sem_size) {
        hle_ret_s32(c, AGC_ERROR_INVALID_SIZE);
        return;
    }
    uint64_t *out = (uint64_t *)hle_mem(c, hle_arg_ptr(c, 1), 8);
    if (out) *out = g_sem_base + off;
    hle_ret_s32(c, 0);
}

/* int sceAgcSetShaderInstrumentation(u32 flags) / u32 sceAgcGetShaderInstrumentation(void): the
 * registry overrides the getter reads exist only on development consoles */
static void set_shader_instrumentation(hle_call *c) {
    g_shader_instrumentation = hle_arg_u32(c, 0);
    hle_ret_s32(c, 0);
}
static void get_shader_instrumentation(hle_call *c) { hle_ret_u32(c, g_shader_instrumentation); }

/* int sceAgcGetIsTrinityMode(bool *out): sceKernelIsTrinityMode (PS5 Pro mode) */
static void get_is_trinity_mode(hle_call *c) {
    bool trinity = hle_kernel_trinity_mode();
    uint8_t *out = (uint8_t *)hle_mem(c, hle_arg_ptr(c, 0), 1);
    if (out) *out = trinity ? 1 : 0;
    hle_ret_u64(c, trinity ? 1 : 0);
}

/* Shader object (sceAgcCreateShader output): u8 register count at 0x5b, {u32 reg, u32 value} pairs at 0x18 */
enum { SH_REGS = 0x18, SH_NUM_REGS = 0x5b };

/* int sceAgcGetGsPrimPayload(u32 *dwords, const Shader *gs): 8 when the shader sets register 0x1c2
 * (VGT_GS_OUT_PRIM_TYPE-like field) to 2 in its low 4 bits, else 0 */
static void get_gs_prim_payload(hle_call *c) {
    guest_addr sh = hle_arg_ptr(c, 1);
    const uint8_t *s = (const uint8_t *)hle_mem(c, sh, 0x5c);
    uint32_t v = 0;
    if (s && s[SH_NUM_REGS]) {
        uint32_t n = s[SH_NUM_REGS];
        const uint32_t *regs = (const uint32_t *)hle_mem(c, rd64(s, SH_REGS), (uint64_t)n * 8);
        for (uint32_t i = 0; regs && i < n; i++)
            if (regs[i * 2] == 0x1c2 && (regs[i * 2 + 1] & 0xf) == 2) {
                v = 8;
                break;
            }
    }
    uint32_t *out = (uint32_t *)hle_mem(c, hle_arg_ptr(c, 0), 4);
    if (out) *out = v;
    hle_ret_s32(c, 0);
}

/* ---- Register defaults: sceAgcGetRegisterDefaults2 / sceAgcGetRegisterDefaults2Internal ----
 * Descriptor (0x40 bytes): u64 lists[4] at 0x00, each pointing at a list of pointers into a
 * {u32 reg, u32 value} table (list[0] = the table's first pair); u32 pairs[4] at 0x20 (context,
 * shader, uconfig, extra); 12-byte name-hash table at 0x30 with its u64 count at 0x38. */
#include "hle/agc_regdefs_public.h"

enum { RD_LISTS = 0x00, RD_PAIRS = 0x20 };

/* The sets are built from public data (agc_regdefs_public.c) into one guest block per variant: queue
 * types 11 and above get DB_EQAA.HIGH_QUALITY_INTERSECTIONS set in the context defaults, as the
 * console library does (bit 2 of the sceAgcInit flag, title workaround 0x53, off on our kernel, would
 * set it below 11). The console's per-chip families and its PS5 Pro values are not reproduced: one
 * family, every compute unit enabled. */
static struct {
    guest_addr base;
    bool failed; /* tried once and could not be built: not tried again (no mapping per call, one message) */
    agc_pub_image img;
} g_pub[2];
static volatile int g_pub_lock;

/* The image of a variant, built on first use; 0 when it cannot be (the callers then report failure,
 * and a game gets a null RegisterDefaults pointer). The lock also serializes agc_regdefs_public.c's
 * layout functions, which share a work area. */
static guest_addr pub_image(hle_call *c, bool eqaa, const agc_pub_image **img) {
    while (__atomic_exchange_n(&g_pub_lock, 1, __ATOMIC_ACQUIRE)) {
    }
    if (!g_pub[eqaa].base && !g_pub[eqaa].failed) {
        uint64_t need = agc_pub_image_size(), size = (need + 0xfff) & ~(uint64_t)0xfff;
        guest_addr at = 0;
        uint8_t *p = NULL;
        bool mapped = need && gmem_map(c->mem, 0, size, GPROT_RW, 0, "agc register defaults", &at) == PS5C_OK;
        if (mapped) p = (uint8_t *)hle_mem(c, at, size);
        if (p && agc_pub_image_build(p, size, at, eqaa, &g_pub[eqaa].img)) {
            g_pub[eqaa].base = at;
        } else {
            LOG_E(HLE, "agc: cannot build the register default tables (%s)",
                  !need ? "the public tables are inconsistent" : !mapped ? "no guest memory" : "image build failed");
            if (mapped) gmem_unmap(c->mem, at, size);
            g_pub[eqaa].failed = true;
        }
    }
    guest_addr base = g_pub[eqaa].base;
    __atomic_store_n(&g_pub_lock, 0, __ATOMIC_RELEASE);
    if (img) *img = &g_pub[eqaa].img;
    return base;
}

static guest_addr register_defaults(hle_call *c, uint32_t type, bool internal) {
    const agc_pub_image *img;
    guest_addr base = pub_image(c, type >= 11, &img);
    return base ? base + img->desc[internal ? AGC_SET_INTERNAL : AGC_SET_DEFAULTS2] : 0;
}

/* Name hashes the game is known to ask for that the image does not answer: said once, so a run that
 * goes wrong points here. The game copies all ones for each of them. Three kinds: no register known
 * at all; a register the HLE uses by id whose hash link no game shows (marked +); a candidate
 * register still lacking its proof (marked ?, each explained on a line of its own). */
static void log_unmapped_hashes(void) {
    static bool done;
    if (done) return;
    done = true;
    static const agc_pub_game_hash *g[256]; /* static: this runs on a guest stack */
    static char buf[2000];
    size_t all = agc_pub_unmapped(g, PS5C_ARRAY_COUNT(g), false), used = agc_pub_unmapped(NULL, 0, true);
    size_t at = 0, hle_only = 0;
    buf[0] = 0;
    for (size_t i = 0; i < all && i < PS5C_ARRAY_COUNT(g); i++) {
        const char *note = agc_pub_hash_note(g[i]->hash);
        bool hle = note && !strncmp(note, "the HLE has", 11);
        hle_only += hle;
        if (at + 14 < sizeof(buf))
            at += (size_t)snprintf(buf + at, sizeof(buf) - at, " %08x%s%s", g[i]->hash, g[i]->uses ? "*" : "",
                                   hle ? "+" : note ? "?" : "");
    }
    LOG_W(HLE,
          "agc: public register defaults: %zu register name hashes are not answered (%zu of them read by KAGE's "
          "code, marked *; %zu have a register the HLE uses by id but no game-shown hash link, marked +; ? has "
          "an unproven candidate); a game that looks them up gets all ones:%s",
          all, used, hle_only, buf);
    for (size_t i = 0; i < all && i < PS5C_ARRAY_COUNT(g); i++) {
        const char *note = agc_pub_hash_note(g[i]->hash);
        if (note && g[i]->uses && strncmp(note, "the HLE has", 11))
            LOG_W(HLE, "agc: name hash 0x%08x (%u readers, first at eboot 0x%x): %s", g[i]->hash, g[i]->uses,
                  g[i]->use_va, note);
    }
}

/* A shader lacks the register the HLE expects for a role whose register is only an analogy (or is
 * not known): said once per role with the registers the shader does list, so the first shader of
 * that kind becomes the evidence instead of a silent error. */
static void warn_unproven_reg(hle_call *c, agc_named_id id, const char *what, unsigned stage, guest_addr regs,
                              uint32_t n) {
    static uint64_t warned;
    const agc_pub_named *e = agc_pub_named_info(id);
    if (!e || (e->evidence != AGC_EV_SYMMETRY && e->evidence != AGC_EV_NONE)) return;
    if (__atomic_fetch_or(&warned, 1ull << id, __ATOMIC_RELAXED) & (1ull << id)) return;
    static char buf[1400];
    static volatile int lock;
    while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE)) {
    }
    size_t at = 0;
    buf[0] = 0;
    const uint32_t *r = n ? (const uint32_t *)hle_mem(c, regs, (uint64_t)n * 8) : NULL;
    for (uint32_t i = 0; r && i < n && at + 24 < sizeof(buf); i++)
        at += (size_t)snprintf(buf + at, sizeof(buf) - at, " %03x=%08x", r[i * 2], r[i * 2 + 1]);
    LOG_W(HLE,
          "agc: %s, stage %u: register 0x%03x (%s, %s) is not in the shader's %u registers:%s. The register "
          "for this role is %s; this list is the evidence to fix it with (agc_regdefs_public.c)",
          what, stage, e->pairs ? e->reg : 0xfffu, e->id_name, e->reg_name ? e->reg_name : "no register known", n,
          buf, e->evidence == AGC_EV_SYMMETRY ? "an analogy, never seen in a game" : "not known");
    __atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
}

/* const RegisterDefaults *sceAgcGetRegisterDefaults2(u32 type) / ...Internal(u32 type) */
static void get_register_defaults2(hle_call *c) { hle_ret_u64(c, register_defaults(c, hle_arg_u32(c, 0), false)); }
static void get_register_defaults2_internal(hle_call *c) {
    hle_ret_u64(c, register_defaults(c, hle_arg_u32(c, 0), true));
}

/* ---- Named register cache ----
 * sceAgcInit looks up, by name hash, the defaults of the registers the library patches later (shader
 * program addresses, ...) in the two register-default sets of its queue type and keeps copies of
 * them; on a miss the copy is all ones. The rest of this file asks for them by agc_named_id:
 * named_regnum (the register number) and named_pair (the first {reg, value} pair). */
/* The copies, by id. A register with no public evidence (agc_regdefs_public.c says which and why)
 * stays all ones, exactly as a lookup the console library misses; its first use is reported. */
static uint64_t g_named[AGC_N_COUNT][AGC_NAMED_MAX_PAIRS];
_Static_assert(AGC_N_COUNT <= 64, "the once-only warning masks have one bit per named register");

static uint64_t named_pair(agc_named_id id) {
    static uint64_t warned;
    const agc_pub_named *e = agc_pub_named_info(id);
    if (e && !e->pairs && !(__atomic_fetch_or(&warned, 1ull << id, __ATOMIC_RELAXED) & (1ull << id)))
        LOG_W(HLE, "agc: %s (name hash 0x%08x) is needed now and has no evidenced register: %s", e->id_name, e->hash,
              e->origin);
    return g_named[id][0];
}
static uint32_t named_regnum(agc_named_id id) { return (uint32_t)named_pair(id); }

static void named_fill_all(hle_call *c, uint32_t type) {
    const agc_pub_image *img;
    guest_addr base = pub_image(c, type >= 11, &img);
    for (int id = 0; id < AGC_N_COUNT; id++) {
        const agc_pub_named *e = agc_pub_named_info((agc_named_id)id);
        size_t bytes = (size_t)(e->pairs < AGC_NAMED_MAX_PAIRS ? e->pairs : AGC_NAMED_MAX_PAIRS) * 8;
        const void *src = base && bytes && img->named[id] ? hle_mem(c, base + img->named[id], bytes) : NULL;
        /* composed aside and stored once per pair: a second sceAgcInit must not show all ones, even for
         * an instant, to a thread creating a shader */
        uint64_t tmp[AGC_NAMED_MAX_PAIRS];
        memset(tmp, 0xff, sizeof(tmp));
        if (src) memcpy(tmp, src, bytes);
        for (int k = 0; k < AGC_NAMED_MAX_PAIRS; k++) __atomic_store_n(&g_named[id][k], tmp[k], __ATOMIC_RELAXED);
    }
    log_unmapped_hashes();
}

/* ---- Shaders ----
 * Shader header (guest, sceAgcCreateShader input): u32 magic "1234" at 0, u32 version 0x18 at 4,
 * self-relative offsets at 0x08 (a sub-table whose fields 0x00-0x20 are self-relative too), 0x18,
 * 0x20 (register pairs), 0x28, 0x30, 0x38; code address at 0x10 (0 until created); code size at 0x44;
 * type at 0x4c (bit 31: needs a PA debug console); stage at 0x5a; register count at 0x5c. */
enum { SHH_SUB = 0x08, SHH_CODE = 0x10, SHH_REGS = 0x20, SHH_CODE_SIZE = 0x44, SHH_TYPE = 0x4c, SHH_STAGE = 0x5a,
       SHH_NREGS = 0x5c };
#define AGC_ERROR_SHADER_MAGIC ((int32_t)0x8A6C0003)
#define AGC_ERROR_SHADER_VERSION ((int32_t)0x8A6C0004)
#define AGC_ERROR_SHADER_REG ((int32_t)0x8A6C0005)
#define AGC_ERROR_SHADER_CREATED ((int32_t)0x8A6C001F)
#define AGC_ERROR_NOT_INITIALIZED_REG ((int32_t)0x8A6C002F)
#define AGC_ERROR_SHADER_UNSUPPORTED ((int32_t)0x8A6C003D)
#define AGC_ERROR_SHADER_PA_DEBUG ((int32_t)0x8A6C0042)

static void rel_fix(uint8_t *base, guest_addr at, size_t off) {
    uint64_t v = rd64(base, off);
    if (v) {
        v += at + off;
        memcpy(base + off, &v, 8);
    }
}

/* The named register holding the program address for each stage (-1: the stage has none) */
static const int8_t k_stage_pgm_reg[8] = {AGC_N_PGM_STAGE0, AGC_N_PGM_STAGE1, AGC_N_PGM_STAGE2, AGC_N_PGM_STAGE3,
                                          -1,               -1,               AGC_N_PGM_STAGE6, AGC_N_PGM_STAGE7};

static int32_t create_shader(hle_call *c, guest_addr out, guest_addr hdr, guest_addr code) {
    uint8_t *h = (uint8_t *)hle_mem(c, hdr, 0x60);
    if (!h) return AGC_ERROR_SHADER_MAGIC;
    uint32_t magic, version, type;
    memcpy(&magic, h, 4);
    memcpy(&version, h + 4, 4);
    if (magic != 0x34333231) return AGC_ERROR_SHADER_MAGIC;
    if (version != 0x18) return AGC_ERROR_SHADER_VERSION;
    if (rd64(h, SHH_CODE)) return AGC_ERROR_SHADER_CREATED;
    if (named_regnum(AGC_N_PGM_STAGE0) == 0x10000000) return AGC_ERROR_NOT_INITIALIZED_REG;
    memcpy(&type, h + SHH_TYPE, 4);
    uint32_t t = type & 0x7fffffff;
    bool trinity = hle_kernel_trinity_mode();
    bool chip_check = t >= 13; /* types 13 and up are checked against the chip, as 10 and 12 are not */
    switch (t) {
    case 10: if (trinity) return AGC_ERROR_SHADER_UNSUPPORTED; break;
    case 12: if (!trinity) return AGC_ERROR_SHADER_UNSUPPORTED; break;
    case 13: if (trinity) return AGC_ERROR_SHADER_UNSUPPORTED; break;
    case 15: if (!trinity) return AGC_ERROR_SHADER_UNSUPPORTED; break;
    default: break;
    }
    /* ((sceKernelGetMainSocId() & ~0xf) == 0x840fc0; ours is 0) */
    if (chip_check && (0u & ~0xfu) == 0x840fc0) return AGC_ERROR_SHADER_UNSUPPORTED;
    /* sceAgcDriverIsPaDebug: false on our driver (a retail console) */
    if (type & 0x80000000u) return AGC_ERROR_SHADER_PA_DEBUG;
    /* (a debug shader-replacement table is consulted here on development kits; it is never set) */
    rel_fix(h, hdr, SHH_SUB);
    static const size_t k_rel[] = {0x28, 0x18, 0x20, 0x30, 0x38};
    for (size_t i = 0; i < PS5C_ARRAY_COUNT(k_rel); i++) rel_fix(h, hdr, k_rel[i]);
    guest_addr sub = rd64(h, SHH_SUB);
    uint8_t *s = sub ? (uint8_t *)hle_mem(c, sub, 0x28) : NULL;
    if (s)
        for (size_t off = 0; off <= 0x20; off += 8) rel_fix(s, sub, off);
    memcpy(h + SHH_CODE, &code, 8);
    uint8_t stage = h[SHH_STAGE];
    int reg = stage < 8 ? k_stage_pgm_reg[stage] : -1;
    if (reg >= 0) {
        uint32_t n = h[SHH_NREGS];
        if (!n) return AGC_ERROR_SHADER_REG;
        uint32_t want = named_regnum((agc_named_id)reg);
        uint32_t *r = (uint32_t *)hle_mem(c, rd64(h, SHH_REGS), (uint64_t)n * 8 + 8);
        uint32_t i = 0;
        while (r && i < n && r[i * 2] != want) i++;
        if (r && i == n) warn_unproven_reg(c, (agc_named_id)reg, "sceAgcCreateShader", stage, rd64(h, SHH_REGS), n);
        if (!r || i == n) return AGC_ERROR_SHADER_REG;
        uint64_t a = ((uint64_t)r[i * 2 + 1] << 8) + code;
        r[i * 2 + 1] = (uint32_t)(a >> 8);
        uint8_t *hi = (uint8_t *)&r[i * 2 + 3];
        *hi = (uint8_t)(*hi + (uint8_t)(a >> 40));
    }
    uint64_t *o = (uint64_t *)hle_mem(c, out, 8);
    if (o) *o = hdr;
    return 0;
}

#define AGC_ERROR_FAILED ((int32_t)0x8A6C0001)

/* ---- Library state (sceAgcInit) ----
 * The module's load-time setup takes the driver's reserved memory for Agc (sceAgcDriverGetReservedDmemForAgc):
 * its first 0x60 bytes hold six static buffer descriptors (sceAgcSetStaticBuffer; slot 1 doubles as the
 * suspend flags word the GPU copies), the rest is a bump allocator for what sceAgcInit builds and the GPU
 * reads. In compare mode the console library owns that memory, so ours lives in a mapping of its own. */
static guest_addr g_rsv, g_arena, g_arena_end;
static bool g_cmp_mode;

static void agc_module_init(hle_call *c) {
    if (g_rsv) return;
    guest_addr addr = 0;
    uint32_t size = 0;
    if (g_cmp_mode) {
        size = 0x100000;
        if (gmem_map(c->mem, 0, size, GPROT_RW, 0, "agc compare reserved", &addr) != PS5C_OK) addr = 0;
    } else if (hle_agc_driver_reserved_dmem(c, &addr, &size) != 0) {
        addr = 0;
    }
    if (!addr || !size) {
        LOG_E(HLE, "agc: no reserved memory for libSceAgc");
        return;
    }
    guest_addr base = (addr + 3) & ~(guest_addr)3;
    uint8_t *p = (uint8_t *)hle_mem(c, base, 0x60);
    if (p) memset(p, 0, 0x60);
    g_arena = base + 0x60;
    g_arena_end = addr + size;
    g_rsv = base;
}

static guest_addr agc_alloc(uint64_t size, uint64_t align) {
    guest_addr at = (g_arena + align - 1) & ~(align - 1);
    if (!g_arena || g_arena_end - at < size) return 0;
    g_arena = at + size;
    return at;
}

/* Calls one of this file's functions with the given arguments (stack ones after the sixth), as the
 * library calls its own exports. HLE code runs on the guest stack, so locals are guest memory. */
static uint64_t agc_call(hle_call *c, hle_fn fn, unsigned n, const uint64_t *args) {
    hle_args a;
    memset(&a, 0, sizeof(a));
    uint64_t stack[8] = {0};
    for (unsigned i = 0; i < n && i < 6; i++) a.gpr[i] = args[i];
    for (unsigned i = 6; i < n && i < 14; i++) stack[i - 6] = args[i];
    a.stack = (uint64_t)(uintptr_t)stack;
    hle_call sub = *c;
    sub.a = &a;
    fn(&sub);
    return a.ret[0];
}
#define AGC_CALL(c, fn, ...)                                                                                          \
    agc_call((c), (fn), (unsigned)(sizeof((uint64_t[]){__VA_ARGS__}) / 8), (const uint64_t[]){__VA_ARGS__})

/* A CommandBuffer over [buf, buf + bytes) with no grow callback (the library's default one fails) */
typedef struct agc_cb { uint64_t bottom, top, up, down, grow, user; uint32_t reserved, pad; } agc_cb;
static void agc_cb_init(agc_cb *cb, guest_addr buf, uint64_t bytes) {
    memset(cb, 0, sizeof(*cb));
    cb->bottom = cb->up = buf;
    cb->top = cb->down = buf + (bytes & ~(uint64_t)3);
}
static guest_addr cb_of(agc_cb *cb) { return (guest_addr)(uintptr_t)cb; }

/* Per queue type state, 0x50 bytes in the module: {reg, value} pair arrays for context, shader and
 * uconfig defaults (the last uc_tail uconfig pairs are kept apart), the persistent shader register
 * packet, the command buffer every queue starts with, the type and whether an application asked. */
typedef struct agc_slot {
    guest_addr cx, sh, uc;
    uint32_t ncx, nsh, nuc, uc_tail;
    guest_addr sh_pkt;
    uint32_t sh_pkt_bytes;
    guest_addr init_cb;
    uint32_t init_cb_dwords, type;
    bool app;
} agc_slot;
static agc_slot g_slot[2];
static bool g_init_pending = true; /* until the first sceAgcInit from the application */
static int g_cur_slot;
static guest_addr g_cond; /* 8 bytes {0, 1} the context-state packets predicate on */
static const bool g_clear_state_patched = false; /* module 0x460ac: never set */
static bool g_shaders_made;
static volatile int g_init_lock;

/* The current slot (0 before the application's first sceAgcInit) */
static agc_slot *cur_slot(void) { return g_init_pending ? NULL : &g_slot[g_cur_slot]; }

/* Context state operation, the core of sceAgcDcbContextStateOp: predicated on g_cond, a RELEASE_MEM
 * marking the operation, then (when `flag`) an atomic that sets the predicate word */
static guest_addr context_state_op(hle_call *c, guest_addr b, uint32_t op, bool flag) {
    if (!op) return 0;
    bool set = op == 3 || op == 1;
    if (!cb_room(c, b, 0x16)) return 0;
    guest_addr r = AGC_CALL(c, dcb_cond_exec, b, g_cond + (set ? 0 : 4), 8);
    guest_addr rm = AGC_CALL(c, cb_release_mem, b, 0x28, 0, 1, 3, 0, 0, 0, 0, 0, 4, 0);
    uint32_t *w = rm ? cmd_ptr(c, rm + 0x1c, 1) : NULL;
    if (w) *w = (*w & 0xf0000000u) + 0x8100000u + (op & 0xfffff);
    if (flag) AGC_CALL(c, dcb_atomic_mem, b, 1, 0x67, 2, 0, g_cond, set ? 1 : 0x100000000ull, 0, 0x190);
    return r;
}

/* Clears the context state under the g_cond predicate (reset queue operation 0x400) */
static void reset_clear_state(hle_call *c, agc_cb *cb) {
    guest_addr b = cb_of(cb);
    if (!cb_room(c, b, 0x10)) return;
    AGC_CALL(c, dcb_cond_exec, b, g_cond, 0xb);
    AGC_CALL(c, dcb_clear_state, b, 2);
    AGC_CALL(c, dcb_atomic_mem, b, 1, 0x67, 2, 0, g_cond, 0x100000000ull, 0, 0x190);
}

/* The core of sceAgcDcbResetQueue: the operations in `ops` (bit 15: use the current slot) */
static guest_addr reset_queue(hle_call *c, guest_addr b, uint32_t ops, agc_slot *slot, bool from_app) {
    if (ops & 0x8000) slot = cur_slot();
    if (!slot) return 0;
    guest_addr first = AGC_CALL(c, cb_nop, b, 1);
    if (!first) return 0;
    if (!cb_room(c, b, user_data_dwords(4))) return 0;
    /* user data 0xce000000 | !from_app << 22 | !slot->app << 21 | ops: no dwords on our driver */
    (void)from_app;
    static const uint32_t k_two[][2] = {{0xc0004600, 0x407}, {0xc0004600, 0x410}};
    uint32_t *p;
    if (ops & 0x80) {
        guest_addr a = cb_alloc(c, b, 2);
        if (!a || !(p = cmd_ptr(c, a, 2))) return 0;
        memcpy(p, k_two[0], 8);
    }
    if (ops & 0x100) {
        guest_addr a = cb_alloc(c, b, 2);
        if (!a || !(p = cmd_ptr(c, a, 2))) return 0;
        memcpy(p, k_two[1], 8);
    }
    if (ops & 0x400) {
        agc_cb *cb = (agc_cb *)hle_mem(c, b, sizeof(agc_cb));
        if (cb) reset_clear_state(c, cb);
    }
    if (ops & 1) {
        /* LOAD_CONTEXT_REG_INDEX of the context defaults (CLEAR_STATE 0 when the clear state is patched) */
        guest_addr a = cb_alloc(c, b, 5);
        if (!a || !(p = cmd_ptr(c, a, 5))) return 0;
        p[0] = 0xc0039f00;
        p[1] = (uint32_t)slot->cx & ~3u;
        p[2] = (uint32_t)(slot->cx >> 32);
        p[3] = 0x80000000;
        p[4] = slot->ncx & 0x3fff;
    }
    if (ops & 2) {
        guest_addr a = cb_alloc(c, b, 5);
        if (!a || !(p = cmd_ptr(c, a, 5))) return 0;
        p[0] = 0xc0036300;
        p[1] = (uint32_t)slot->sh & ~3u;
        p[2] = (uint32_t)(slot->sh >> 32);
        p[3] = 0x80000000;
        p[4] = slot->nsh & 0x3fff;
    }
    if (ops & 0x804) {
        guest_addr at = slot->uc;
        uint32_t n = slot->nuc;
        if (!(ops & 4)) { /* 0x800 alone: only the pairs kept apart */
            at = slot->uc + (uint64_t)slot->nuc * 8 - (uint64_t)slot->uc_tail * 8;
            n = slot->uc_tail;
        } else if (!(ops & 0x800)) {
            n -= slot->uc_tail;
        }
        if ((ops & 4) || (ops & 0x800)) {
            guest_addr a = cb_alloc(c, b, 5);
            if (!a || !(p = cmd_ptr(c, a, 5))) return 0;
            p[0] = 0xc0036400 + (soc_is(0x840f00) ? 4 : 0);
            p[1] = (uint32_t)at & ~3u;
            p[2] = (uint32_t)(at >> 32);
            p[3] = 0x80000000;
            p[4] = n & 0x3fff;
        }
    }
    if (ops & 8) {
        guest_addr a = cb_alloc(c, b, 2);
        if (!a || !(p = cmd_ptr(c, a, 2))) return 0;
        p[0] = 0xc0002f00;
        p[1] = 1;
    }
    if (ops & 0x10) {
        guest_addr a = cb_alloc(c, b, 3);
        if (!a || !(p = cmd_ptr(c, a, 3))) return 0;
        p[0] = 0xc0017a00;
        p[1] = 0x20000243;
        p[2] = 0x480;
        a = cb_alloc(c, b, 3);
        if (!a || !(p = cmd_ptr(c, a, 3))) return 0;
        p[0] = 0xc0012600;
        p[1] = 0;
        p[2] = 0;
        if (!AGC_CALL(c, dcb_set_index_count, b, 0xffffffffu)) return 0;
    }
    if (ops & 0x20) {
        if (!AGC_CALL(c, dcb_set_base_indirect_args, b, 1, 0)) return 0;
        if (!AGC_CALL(c, dcb_set_base_indirect_args, b, 0, 0)) return 0;
    }
    if (ops & 0x40) {
        if (!AGC_CALL(c, dcb_acquire_mem, b, 1, 0x6007fc0, 0xc3e1, 0, 0xffffffffffffffffull, 0x190)) return 0;
        if (!AGC_CALL(c, dcb_event_write, b, 0x2e, 0)) return 0;
        if (!AGC_CALL(c, dcb_event_write, b, 0x2c, 0)) return 0;
    }
    if (ops & 0x200) {
        if (!AGC_CALL(c, dcb_event_write, b, 0x38, 0x7fffc00)) return 0;
    }
    if (!cb_room(c, b, user_data_dwords(0))) return 0;
    /* closing user data ((header & 0xcf600000) | 0x800000): no dwords on our driver */
    return first;
}

static int cmp_pair(const void *a, const void *b) {
    uint32_t x, y;
    memcpy(&x, a, 4);
    memcpy(&y, b, 4);
    return x < y ? -1 : x > y;
}

/* Copies a set's {reg, value} table k (0 context, 1 shader, 2 uconfig) */
static uint32_t set_pairs(hle_call *c, guest_addr desc, int k, const uint8_t **pairs) {
    const uint8_t *d = (const uint8_t *)hle_mem(c, desc, 0x40);
    *pairs = NULL;
    if (!d) return 0;
    uint32_t n;
    memcpy(&n, d + RD_PAIRS + 4 * k, 4);
    guest_addr list = rd64(d, RD_LISTS + 8 * k);
    const uint8_t *l = list && n ? (const uint8_t *)hle_mem(c, list, 8) : NULL;
    if (!l) return 0;
    *pairs = (const uint8_t *)hle_mem(c, rd64(l, 0), (uint64_t)n * 8);
    return *pairs ? n : 0;
}

/* The persistent shader register packet: the sets' shader pairs from register 0x201 up, sorted, as
 * SET_SH_REG runs in a 0x180-byte buffer padded with NOPs */
static int32_t build_sh_packet(hle_call *c, agc_slot *slot, guest_addr d2, guest_addr di) {
    uint64_t pairs[2 * 0x100];
    uint32_t n = 0;
    for (int s = 0; s < 2; s++) {
        const uint8_t *p;
        uint32_t m = set_pairs(c, s ? di : d2, 1, &p);
        for (uint32_t i = 0; i < m && n < PS5C_ARRAY_COUNT(pairs); i++) {
            uint32_t reg;
            memcpy(&reg, p + i * 8, 4);
            if (reg >= 0x201) memcpy(&pairs[n++], p + i * 8, 8);
        }
    }
    qsort(pairs, n, 8, cmp_pair);
    uint32_t runs = 1;
    for (uint32_t i = 1; i < n; i++)
        if ((uint32_t)pairs[i] != (uint32_t)pairs[i - 1] + 1) runs++;
    uint32_t bytes = (n <= 1 ? 8 : runs * 8) + n * 4;
    slot->sh_pkt_bytes = bytes;
    if (bytes > 0x17f) return AGC_ERROR_FAILED;
    guest_addr buf = agc_alloc(0x180, 4);
    slot->sh_pkt = buf;
    if (!buf) return AGC_ERROR_FAILED;
    agc_cb cb;
    agc_cb_init(&cb, buf, 0x180);
    if (!AGC_CALL(c, cb_set_sh_registers, cb_of(&cb), (uint64_t)(uintptr_t)pairs, n)) return AGC_ERROR_FAILED;
    uint64_t left = cb_available((const uint8_t *)&cb);
    if (left * 4 != 0x180 - (uint64_t)bytes) return AGC_ERROR_FAILED;
    if (left) AGC_CALL(c, cb_nop, cb_of(&cb), left);
    return 0;
}

/* The command buffer each queue starts with: context state op 1, a full reset (0x7ff) and, outside
 * ESVM processes, a copy of the suspend flags word (static buffer 1) to the next qword */
static bool build_init_cb(hle_call *c, agc_slot *slot) {
    guest_addr buf = agc_alloc(0x200, 4);
    if (!buf) return false;
    agc_cb cb;
    agc_cb_init(&cb, buf, 0x200);
    if (!context_state_op(c, cb_of(&cb), 1, false)) return false;
    if (!reset_queue(c, cb_of(&cb), 0x7ff, slot, slot->app)) return false;
    /* sceAgcDriverIsEsvmProcess: false on our driver */
    AGC_CALL(c, dcb_copy_data, cb_of(&cb), 5, 0, g_rsv + 0x18, 5, 2, g_rsv + 0x10, 1, 1);
    slot->init_cb = buf;
    slot->init_cb_dwords = (uint32_t)((cb.up - buf) >> 2);
    return true;
}

/* int sceAgcSetStaticBuffer(u32 index, const Buffer *desc) (unexported here: the library's own use) */
static int32_t set_static_buffer(hle_call *c, uint32_t index, const void *desc) {
    if (index > 5) return AGC_ERROR_INVALID_SIZE;
    if (!g_rsv || (!g_cmp_mode && g_rsv != 0xfe0040000ull)) return AGC_ERROR_NOT_INITIALIZED_REG;
    uint8_t *p = (uint8_t *)hle_mem(c, g_rsv + (uint64_t)index * 16, 16);
    if (p) memcpy(p, desc, 16);
    return 0;
}

/* The library's own shaders, created once: a table of eight {code address, 0} entries the GPU finds
 * through static buffer 0, and one more kept apart (module 0x46100) */
enum { LIB_SHADERS = 7 };
static guest_addr g_lib_shader_extra;

/* Header and code of the library's shader `i` (LIB_SHADERS: the one kept apart) */
/* Ours are placeholders that end at once (agc_pub_shader_note says what each stands for): no
 * function a game calls dispatches the table shaders, and the fill shader is not written yet. */
static bool lib_shader(hle_call *c, size_t i, guest_addr *hdr, guest_addr *code) {
    const agc_pub_image *img;
    guest_addr base = pub_image(c, false, &img);
    if (!base) return false;
    *hdr = base + img->shader_hdr[i];
    *code = base + img->shader_code[i];
    return true;
}

static int32_t make_lib_shaders(hle_call *c) {
    guest_addr sh_hdr, sh_code;
    if (!lib_shader(c, 0, &sh_hdr, &sh_code)) return AGC_ERROR_FAILED;
    guest_addr table = agc_alloc(0x80, 0x10);
    uint64_t *t = table ? (uint64_t *)hle_mem(c, table, 0x80) : NULL;
    if (!t) return AGC_ERROR_FAILED;
    memset(t, 0, 0x80);
    /* (sceAgcDriverIsPaDebug: false, so the debug printf shaders are not made) */
    for (size_t i = 0; i < LIB_SHADERS; i++) {
        uint64_t out = 0;
        lib_shader(c, i, &sh_hdr, &sh_code);
        int32_t r = create_shader(c, (guest_addr)(uintptr_t)&out, sh_hdr, sh_code);
        if (r) return r;
        const uint8_t *h = (const uint8_t *)hle_mem(c, out, 0x18);
        t[2 * (i + 1)] = h ? rd64(h, SHH_CODE) : 0;
    }
    t[0] = t[2]; /* entry 0 is the first shader, as is entry 1 */
    uint32_t desc[4] = {(uint32_t)table, ((uint32_t)(table >> 32) & 0xffff) | 0x100000, 8, 0x5204};
    int32_t r = set_static_buffer(c, 0, desc);
    if (r) return r;
    uint64_t out = 0;
    lib_shader(c, LIB_SHADERS, &sh_hdr, &sh_code);
    r = create_shader(c, (guest_addr)(uintptr_t)&out, sh_hdr, sh_code);
    g_lib_shader_extra = out;
    return r;
}

/* The suspend flags (module 0x8150): bit 0 of the value set with the unnamed setter, 2 when it is
 * negative (development registry overrides are not read on retail); kept in static buffer 1 */
static uint32_t g_suspend_setting;
static uint64_t suspend_flags(hle_call *c) {
    uint64_t f = (g_suspend_setting & 1) + ((int32_t)g_suspend_setting < 0 ? 2 : 0);
    uint64_t *p = g_rsv ? (uint64_t *)hle_mem(c, g_rsv + 0x10, 8) : NULL;
    if (p) *p = f;
    return f;
}

/* The first sceAgcInit from the application: the start command buffer to the suspend point, the
 * persistent shader registers to compute queues 0x20-0x57 */
static int32_t first_app_init(hle_call *c, agc_slot *slot) {
    /* (the flags argument, (f & 2) ? 0x1f : 1 + 4 * (f & 1), is not used by our driver) */
    suspend_flags(c);
    if (g_cmp_mode) return 0; /* the console library submits them */
    int32_t r = hle_agc_driver_suspend_point(c, slot->init_cb, slot->init_cb_dwords, 0);
    if (r) return r;
    for (uint32_t q = 0x20; q < 0x58; q++) {
        r = hle_agc_driver_submit_acb(c, q, slot->sh_pkt, slot->sh_pkt_bytes >> 2);
        if (r) return r;
    }
    return 0;
}

static int32_t new_slot(hle_call *c, agc_slot *slot, uint32_t type, bool app) {
    memset(slot, 0, sizeof(*slot));
    slot->type = type;
    slot->app = app;
    slot->ncx = 0x400;
    slot->cx = agc_alloc(0x2000, 4);
    uint32_t *cx = slot->cx ? (uint32_t *)hle_mem(c, slot->cx, 0x2000) : NULL;
    if (!cx) return AGC_ERROR_FAILED;
    for (uint32_t i = 0; i < slot->ncx; i++) {
        cx[2 * i] = 0xffffffff;
        cx[2 * i + 1] = 0;
    }
    /* (sceAgcDriverTmpInitIdhs: nothing on our driver) */
    guest_addr d2 = register_defaults(c, type, false), di = register_defaults(c, type, true);
    for (int s = 0; s < 2; s++) {
        const uint8_t *p;
        uint32_t m = set_pairs(c, s ? di : d2, 0, &p);
        for (uint32_t i = 0; i < m; i++) {
            uint32_t reg;
            memcpy(&reg, p + i * 8, 4);
            if (reg >= slot->ncx) {
                LOG_E(HLE, "agc: context register 0x%x outside the default table", reg);
                return AGC_ERROR_FAILED;
            }
            memcpy(&cx[2 * reg], p + i * 8, 8);
        }
    }
    qsort(cx, slot->ncx, 8, cmp_pair);
    for (uint32_t i = 0; i < slot->ncx; i++)
        if (cx[2 * i] == 0xffffffff) {
            slot->ncx = i;
            break;
        }
    if (!(type >= 11 && type != 12) && hle_kernel_trinity_mode()) {
        uint32_t i = 0;
        while (i < slot->ncx && cx[2 * i] != 0x212) i++;
        if (i < slot->ncx) cx[2 * i + 1] = 0x2400;
        else LOG_W(HLE, "agc: register 0x212 not in the context defaults");
    }
    const uint8_t *s2, *si, *u2, *ui;
    uint32_t ns2 = set_pairs(c, d2, 1, &s2), nsi = set_pairs(c, di, 1, &si);
    uint32_t nu2 = set_pairs(c, d2, 2, &u2), nui = set_pairs(c, di, 2, &ui);
    slot->sh = agc_alloc((uint64_t)(ns2 + nsi) * 8, 4);
    slot->uc = agc_alloc((uint64_t)(nu2 + nui) * 8, 4);
    uint8_t *sh = slot->sh ? (uint8_t *)hle_mem(c, slot->sh, (uint64_t)(ns2 + nsi) * 8 + 8) : NULL;
    uint8_t *uc = slot->uc ? (uint8_t *)hle_mem(c, slot->uc, (uint64_t)(nu2 + nui) * 8 + 8) : NULL;
    if (!sh || !uc) return AGC_ERROR_FAILED;
    if (s2) memcpy(sh, s2, (size_t)ns2 * 8);
    if (si) memcpy(sh + (size_t)ns2 * 8, si, (size_t)nsi * 8);
    slot->nsh = ns2 + nsi;
    if (u2) memcpy(uc, u2, (size_t)nu2 * 8);
    if (ui) memcpy(uc + (size_t)nu2 * 8, ui, (size_t)nui * 8);
    slot->nuc = nu2 + nui;
    /* the eight uconfig pairs starting at the named register go to the end, last first */
    uint32_t key = named_regnum(AGC_N_UC_TAIL);
    for (uint32_t i = 0; i < slot->nuc; i++) {
        uint32_t reg;
        memcpy(&reg, uc + (size_t)i * 8, 4);
        if (reg != key) continue;
        slot->uc_tail = 8;
        for (uint32_t k = 0; k < 8; k++) {
            uint64_t a, b;
            size_t x = (size_t)(i + k) * 8, y = (size_t)(slot->nuc - 1 - k) * 8;
            memcpy(&a, uc + x, 8);
            memcpy(&b, uc + y, 8);
            memcpy(uc + x, &b, 8);
            memcpy(uc + y, &a, 8);
        }
        break;
    }
    int32_t r = build_sh_packet(c, slot, d2, di);
    if (r) return r;
    qsort(sh, slot->nsh, 8, cmp_pair);
    qsort(uc, slot->nuc - slot->uc_tail, 8, cmp_pair);
    /* (sceAgcDriverNotifyDefaultStates gets the three tables indexed by register: nothing on our driver) */
    return build_init_cb(c, slot) ? 0 : AGC_ERROR_FAILED;
}

/* Writes `n` dwords at the cursor (cb_alloc rules); the packet's address or 0 */
static guest_addr cb_put(hle_call *c, guest_addr b, const uint32_t *w, uint32_t n) {
    guest_addr a = cb_alloc(c, b, n);
    uint32_t *p = a ? cmd_ptr(c, a, n) : NULL;
    if (!p) return 0;
    memcpy(p, w, (size_t)n * 4);
    return a;
}

/* ---- Interpolant mapping ----
 * SPI_PS_INPUT_CNTL values for each pixel shader input: the pixel shader's input table (header 0x30,
 * count at 0x50) matched by semantic (low byte) against the vertex shader's outputs (header 0x38, u16
 * count at 0x56). Each entry is the register {AGC_N_PS_INPUT_CNTL_0 + i, value}. */
/* `v2` (the _10000 exports): an input with interpolation mode 2 (bits 20-21) keeps bit 20 clear, takes
 * bit 5 from bit 21 of the matched output and bits 8-9 from bits 30-31 */
static uint64_t interp_entry(uint32_t in, const uint32_t *vs_out, uint32_t m, uint32_t i, bool v2) {
    uint64_t d = named_pair(AGC_N_PS_INPUT_CNTL_0);
    uint32_t base = (uint32_t)(d >> 32);
    uint32_t j = 0;
    while (j < m && (uint8_t)vs_out[j] != (uint8_t)in) j++;
    bool found = j < m;
    uint32_t v;
    uint32_t sel = (in >> 28) & 3;
    if (v2 && ((in >> 20) & 3) == 2) {
        v = (((in << 4) & 0x3000000) | (base & 0xfcf7ffff) | 0x80000) & 0xffefffdf;
        v |= found ? (~(vs_out[j] & in) >> 16) & 0x20 : 0x20;
        v = (v & 0xff9fffff) | (in >> 30) << 21;
        sel = in >> 30;
    } else if (in & 0x300000) {
        v = ((in << 4) & 0x3000000) | (base & 0xfcf7ffff);
        if (found) {
            uint32_t t = vs_out[j] & in;
            v = ((v & 0xfff7ffdf) | ((t >> 15) & 0x20)) ^ 0x80020;
            v = (v & ~0x100000u) | ((~t >> 1) & 0x100000);
        } else {
            v |= 0x80020 | 0x100000;
        }
        v = (v & 0xff9fffff) | (in >> 30) << 21;
    } else {
        v = (base & ~0x20u) | (found ? (in >> 19) & 0x20 : 0x20);
    }
    v &= ~0x1fu;
    if (found) {
        v |= (vs_out[j] >> 8) & 0x1f;
        v = (v & ~0x400u) | ((in & 0x400000) ? 0x400 : (in >> 14) & 0x400);
    } else {
        v &= ~0x400u;
    }
    v = (v & ~0x300u) | sel << 8;
    return (uint32_t)(d + i) | (uint64_t)v << 32;
}

static void interpolant_mapping(hle_call *c, bool fill, bool v2) {
    guest_addr out = hle_arg_ptr(c, 0), vs = hle_arg_ptr(c, 1), ps = hle_arg_ptr(c, 2);
    const uint8_t *p = ps ? (const uint8_t *)hle_mem(c, ps, 0x54) : NULL;
    uint32_t n = 0;
    if (p) memcpy(&n, p + 0x50, 4);
    if (n) {
        const uint8_t *v = (const uint8_t *)hle_mem(c, vs, 0x58);
        uint16_t m = 0;
        if (v) memcpy(&m, v + 0x56, 2);
        const uint32_t *in = (const uint32_t *)hle_mem(c, rd64(p, 0x30), (uint64_t)n * 4);
        const uint32_t *vo = m && v ? (const uint32_t *)hle_mem(c, rd64(v, 0x38), (uint64_t)m * 4) : NULL;
        uint64_t *o = (uint64_t *)hle_mem(c, out, (uint64_t)n * 8);
        if (!in || !o || (m && !vo)) {
            hle_ret_s32(c, 0);
            return;
        }
        for (uint32_t i = 0; i < n; i++) o[i] = interp_entry(in[i], vo, vo ? m : 0, i, v2);
    }
    if (fill && n < 32) {
        uint64_t d = named_pair(AGC_N_PS_INPUT_CNTL_0);
        uint64_t *o = (uint64_t *)hle_mem(c, out, 32 * 8);
        for (uint32_t k = n; o && k < 32; k++)
            o[k] = (uint32_t)((uint32_t)d + k) | (uint64_t)(((uint32_t)(d >> 32) & ~0x1fu) + k) << 32;
    }
    hle_ret_s32(c, 0);
}
/* int sceAgcCreateInterpolantMapping_0100(u64 out[32], const Shader *vs, const Shader *ps): unmatched
 * and unused inputs get the defaults (all 32 without a pixel shader) */
static void create_interpolant_mapping_0100(hle_call *c) { interpolant_mapping(c, true, false); }
/* int sceAgcUpdateInterpolantMapping_0100(u64 *out, const Shader *vs, const Shader *ps): only the inputs */
static void update_interpolant_mapping_0100(hle_call *c) { interpolant_mapping(c, false, false); }
/* sceAgc{Create,Update}InterpolantMapping_10000: the same, with interpolation mode 2 handled apart */
static void create_interpolant_mapping_10000(hle_call *c) { interpolant_mapping(c, true, true); }
static void update_interpolant_mapping_10000(hle_call *c) { interpolant_mapping(c, false, true); }

/* ---- Fused shaders ----
 * A geometry pipeline's two halves (stage 4 + 6 -> 2, or 5 + 7 -> 3) become one shader: the second
 * half's header and registers, with the first half's program address and the scratch, user data and
 * wave settings of both merged. */
#define AGC_ERROR_FUSE_STAGES ((int32_t)0x8A6C0008)

/* The `nth` (0-based) {reg, value} pair with register `reg`, NULL when there is none */
static uint32_t *find_reg_pair(uint32_t *r, uint32_t n, uint32_t reg, int nth) {
    for (uint32_t i = 0; r && i < n; i++)
        if (r[2 * i] == reg && nth-- == 0) return &r[2 * i];
    return NULL;
}

static bool fuse_stages(const uint8_t *a, const uint8_t *b) {
    return (a[SHH_STAGE] == 4 && b[SHH_STAGE] == 6) || (a[SHH_STAGE] == 5 && b[SHH_STAGE] == 7);
}

/* int sceAgcGetFusedShaderSize_0080(SizeAlign *out, const Shader *first, const Shader *second) */
static void get_fused_shader_size_0080(hle_call *c) {
    const uint8_t *a = (const uint8_t *)hle_mem(c, hle_arg_ptr(c, 1), 0x60);
    const uint8_t *b = (const uint8_t *)hle_mem(c, hle_arg_ptr(c, 2), 0x60);
    uint64_t *o = (uint64_t *)hle_mem(c, hle_arg_ptr(c, 0), 16);
    if (!a || !b || !fuse_stages(a, b)) {
        hle_ret_s32(c, AGC_ERROR_FUSE_STAGES);
        return;
    }
    if (o) {
        o[0] = (uint64_t)b[SHH_NREGS] * 8;
        o[1] = 4;
    }
    hle_ret_s32(c, 0);
}

/* The scratch/wave register pair (`ra`: size in bits 0-5, `rb`: wave fields at bit 28) of both halves:
 * the larger size, and the difference of the two halves' offsets when it does not fit */
static void fuse_rsrc(uint32_t *oa, uint32_t *ob, uint32_t fa, uint32_t fb, unsigned shift) {
    uint32_t A = (fa & 0x3f) * 8 + 8, B = (*oa & 0x3f) * 8 + 8, mx = A > B ? A : B;
    uint32_t pa = A / 2 + 8 * (fb >> 28), pb = B / 2 + 8 * (*ob >> 28);
    uint32_t hi = pa > pb ? pa : pb, lo = pa < pb ? pa : pb, top = 0;
    if (mx / 2 < hi) top = (((hi - lo) << 22) + 0x1c00000) & 0xf0000000u;
    *oa = (*oa & ~0x3fu) | (((mx >> 3) - 1) & 0x3f);
    *ob = (*ob & 0x0fffffff) | top;
    uint32_t x = (fa >> shift) & 3, y = (*oa >> shift) & 3;
    *oa = (*oa & ~(3u << shift)) | (x > y ? x : y) << shift;
}

/* int sceAgcFuseShaderHalves_0200(Shader *out, const Shader *first, const Shader *second, void *regs) */
static void fuse_shader_halves_0200(hle_call *c) {
    guest_addr out = hle_arg_ptr(c, 0), regs = hle_arg_ptr(c, 3);
    uint8_t *a = (uint8_t *)hle_mem(c, hle_arg_ptr(c, 1), 0x60);
    const uint8_t *b = (const uint8_t *)hle_mem(c, hle_arg_ptr(c, 2), 0x60);
    uint8_t *o = (uint8_t *)hle_mem(c, out, 0x60);
    if (!a || !b || !o || !fuse_stages(a, b)) {
        hle_ret_s32(c, AGC_ERROR_FUSE_STAGES);
        return;
    }
    bool gs = a[SHH_STAGE] == 4; /* 4 + 6 -> 2 (bit 54 of the flags must match), else 3 (bit 53) */
    memmove(o, b, 0x60);
    o[SHH_STAGE] = gs ? 2 : 3;
    const uint8_t *fa = (const uint8_t *)hle_mem(c, rd64(a, 0x28), 0x10);
    const uint8_t *fb = (const uint8_t *)hle_mem(c, rd64(o, 0x28), 0x10);
    if (!fa || !fb || ((rd64(fa, 8) ^ rd64(fb, 8)) >> (gs ? 54 : 53) & 1)) {
        hle_ret_s32(c, AGC_ERROR_FUSE_STAGES);
        return;
    }
    uint32_t n = o[SHH_NREGS], na = a[SHH_NREGS];
    if (regs) {
        void *d = hle_mem(c, regs, (uint64_t)n * 8);
        const void *src = hle_mem(c, rd64(b, SHH_REGS), (uint64_t)n * 8);
        if (d && src && n) memmove(d, src, (size_t)n * 8);
        memcpy(o + SHH_REGS, &regs, 8);
    }
    uint32_t *ra = (uint32_t *)hle_mem(c, rd64(a, SHH_REGS), (uint64_t)na * 8 + 8);
    uint32_t *ro = (uint32_t *)hle_mem(c, rd64(o, SHH_REGS), (uint64_t)n * 8 + 8);
    if (!ra || !ro) {
        hle_ret_s32(c, AGC_ERROR_FUSE_STAGES);
        return;
    }
    /* the user data address pair (two registers of the same name) comes from the first half */
    uint32_t key = gs ? 0x80 : named_regnum(AGC_N_FUSE_USERDATA_HS);
    for (int k = 0; k < 2; k++) {
        uint32_t *x = find_reg_pair(ra, na, key, k), *y = find_reg_pair(ro, n, key, k);
        if (x && y) y[1] = x[1];
    }
    uint32_t rsrc1 = named_regnum(gs ? AGC_N_FUSE_RSRC1_GS : AGC_N_FUSE_RSRC1_HS);
    uint32_t rsrc2 = named_regnum(gs ? AGC_N_FUSE_RSRC2_GS : AGC_N_FUSE_RSRC2_HS);
    uint32_t *a1 = find_reg_pair(ra, na, rsrc1, 0);
    uint32_t *a2 = find_reg_pair(ra, na, rsrc2, 0);
    uint32_t *o1 = find_reg_pair(ro, n, rsrc1, 0);
    uint32_t *o2 = find_reg_pair(ro, n, rsrc2, 0);
    if (a1 && a2 && o1 && o2) {
        fuse_rsrc(&o1[1], &o2[1], a1[1], a2[1], gs ? 29 : 28);
        if (gs) {
            uint32_t x = (o2[1] >> 16) & 3, y = (a2[1] >> 16) & 3;
            o2[1] = (o2[1] & 0xfffcffff) | (x > y ? x : y) << 16;
        }
        o2[1] = (o2[1] & 0xf7ffffc1) | (a2[1] & 0x0800003e);
        if (gs) o2[1] = (o2[1] & 0xfffbffff) | (a2[1] & 0x40000);
    }
    /* the program address: the first half's code */
    uint32_t *pg = find_reg_pair(ro, n, named_regnum(gs ? AGC_N_PGM_STAGE2 : AGC_N_PGM_STAGE3), 0);
    if (!gs) { /* the tessellation registers are analogies: a miss is shown with what the shader has */
        if (!pg) warn_unproven_reg(c, AGC_N_PGM_STAGE3, "sceAgcFuseShaderHalves", 3, rd64(o, SHH_REGS), n);
        if (!o1) warn_unproven_reg(c, AGC_N_FUSE_RSRC1_HS, "sceAgcFuseShaderHalves", 3, rd64(o, SHH_REGS), n);
        if (!o2) warn_unproven_reg(c, AGC_N_FUSE_RSRC2_HS, "sceAgcFuseShaderHalves", 3, rd64(o, SHH_REGS), n);
    }
    uint64_t code = rd64(a, SHH_CODE);
    if (pg) {
        pg[1] = (uint32_t)(code >> 8);
        *(uint8_t *)&pg[3] = (uint8_t)(code >> 40);
    }
    memset(o + SHH_SUB, 0, 8);
    hle_ret_s32(c, 0);
}

/* int sceAgcGetDefaultCxStateFlat(u32 *out, u32 first, u32 end, u32 index): the default value of each
 * context register in [first, end) for a queue type (0 for those without one), stopping when the
 * type's defaults run out */
static void get_default_cx_state_flat(hle_call *c) {
    uint32_t first = hle_arg_u32(c, 1), end = hle_arg_u32(c, 2), idx = hle_arg_u32(c, 3);
    const agc_slot *slot = idx < 2 ? &g_slot[idx] : NULL;
    uint32_t *o = first < end ? (uint32_t *)hle_mem(c, hle_arg_ptr(c, 0), (uint64_t)(end - first) * 4) : NULL;
    const uint32_t *cx = slot && slot->cx ? (const uint32_t *)hle_mem(c, slot->cx, 0x2000) : NULL;
    if (o && cx) {
        uint32_t j = 0;
        for (uint32_t r = first; r < end && j < slot->ncx; r++) {
            uint32_t k;
            do k = j++;
            while (k < 0x3ff && r > cx[2 * k]); /* the table ends in 0xffffffff registers */
            o[r - first] = r == cx[2 * k] ? cx[2 * k + 1] : 0;
            j = k;
        }
    }
    hle_ret_s32(c, 0);
}

/* int sceAgcDebugRaiseException(...): forwards to a libkernel debug call (NID yuO+lNrj+Do) that our
 * kernel does not have, so it answers 0 as the console library does here */
static void debug_raise_exception(hle_call *c) {
    LOG_W(HLE, "sceAgcDebugRaiseException(0x%llx, 0x%llx) from the game", (unsigned long long)hle_arg(c, 0),
          (unsigned long long)hle_arg(c, 1));
    hle_ret_s32(c, 0);
}

/* ---- GS oversubscription ----
 * int sceAgcGetGsOversubscription(Register out[2], const Shader *gs, u32 amount, float fraction): the
 * two wave limit registers (AGC_N_GS_WAVE_LIMIT_A/B) for a geometry shader, from its LDS and wave
 * settings (the shader's 0x18 register table): their defaults for amount 0, no limit for ~0, else the
 * limit interpolated between the two occupancy bounds */
static uint32_t *gs_reg(uint32_t *t, uint32_t n, agc_named_id id) { return find_reg_pair(t, n, named_regnum(id), 0); }

static void get_gs_oversubscription(hle_call *c) {
    uint32_t *o = (uint32_t *)hle_mem(c, hle_arg_ptr(c, 0), 16);
    uint32_t amount = hle_arg_u32(c, 2);
    float fraction;
    memcpy(&fraction, &c->a->xmm[0][0], 4);
    hle_ret_s32(c, 0);
    if (!o) return;
    /* without the registers the answer would be two {all ones, all ones} pairs the game then emits:
     * fail instead (named_pair says which register is missing, once) */
    static const agc_named_id k_need[] = {AGC_N_GS_WAVE_LIMIT_A, AGC_N_GS_WAVE_LIMIT_B, AGC_N_GS_REG_SIZE,
                                          AGC_N_GS_REG_COUNT,    AGC_N_GS_REG_MODE,     AGC_N_GS_REG_WAVES,
                                          AGC_N_GS_REG_LDS};
    bool missing = false;
    for (size_t i = 0; i < PS5C_ARRAY_COUNT(k_need); i++)
        if (!agc_pub_named_info(k_need[i])->pairs) {
            (void)named_pair(k_need[i]);
            missing = true;
        }
    if (missing) {
        hle_ret_s32(c, AGC_ERROR_FAILED);
        return;
    }
    uint64_t wl[2] = {named_pair(AGC_N_GS_WAVE_LIMIT_A), named_pair(AGC_N_GS_WAVE_LIMIT_B)};
    memcpy(o, wl, 16);
    if (!amount) return;
    if (amount == 0xffffffffu) {
        o[3] |= 0x7f0000;
        o[1] |= 0x7ff;
        return;
    }
    const uint8_t *h = (const uint8_t *)hle_mem(c, hle_arg_ptr(c, 1), 0x60);
    if (!h) return;
    uint32_t n = h[0x5b];
    uint32_t *t = (uint32_t *)hle_mem(c, rd64(h, 0x18), (uint64_t)n * 8);
    const uint8_t *sub = (const uint8_t *)hle_mem(c, rd64(h, 0x28), 0x10);
    if (!t || !sub) return;
    uint32_t flags;
    memcpy(&flags, sub + 0xc, 4);
    uint32_t *r58 = gs_reg(t, n, AGC_N_GS_REG_SIZE), *r00 = gs_reg(t, n, AGC_N_GS_REG_COUNT);
    uint32_t *r48 = gs_reg(t, n, AGC_N_GS_REG_MODE), *r10 = gs_reg(t, n, AGC_N_GS_REG_WAVES);
    uint32_t *rl = gs_reg(t, n, AGC_N_GS_REG_LDS);
    if (!r58 || !r00 || !r48 || !r10 || !rl) return;
    uint32_t v48 = r48[1], v10 = r10[1];
    uint32_t a = (((r00[1] & 0x1ff) * ((r58[1] >> 11) & 0x7ff)) + 31) >> 5, b = ((rl[1] & 0x3ff) + 31) >> 5;
    if (!b) return;
    uint32_t half = (flags & 0x400000) ? 0 : 1;
    uint32_t w = (a > b ? a : b) >> half;
    if (!w) w = 1;
    uint32_t d = ((v10 >> 21) & 1) + ((v10 & 0x400000) ? 2 : 1) + ((v10 >> 23) & 1);
    uint32_t f = 2 * ((v48 >> 2) & 0xf) + 2;
    uint32_t g1 = (uint16_t)(((v48 & 0x80) ? 0x800 : 0x800 / f) / b) * w;
    uint32_t g2 = (uint16_t)((uint16_t)((0x80 / d) << 2) / b) * w;
    uint32_t h1 = (uint16_t)(((v48 & 0x80) ? 0x800 : 0x1000 / f) / b) * w;
    uint32_t h2 = (uint16_t)((uint16_t)((0x17e / d) << 2) / b) * w;
    uint32_t hi = h2 < h1 ? h2 : h1, lo = g2 < g1 ? g2 : g1;
    uint32_t lim = amount >> ((flags & 0x400000) ? 5 : 6);
    if (hi >= lim) hi = lim;
    uint32_t span = hi < 0x400 ? hi : 0x400;
    span = span >= lo ? span - lo : 0;
    float tf = fmaf((float)(int32_t)span, fraction, (float)(int32_t)lo);
    /* cvttss2si: out of range and NaN give 0x8000000000000000 */
    uint32_t target = tf > -9.2e18f && tf < 9.2e18f ? (uint32_t)(int64_t)tf : 0;
    if (lo >= target) return;
    if (target < g2) {
        uint64_t q = ((uint64_t)(uint32_t)(target - g1) << 10) / (h1 - g1 ? h1 - g1 : 1);
        uint32_t k = q < 0x400 ? (uint32_t)q : 0x400;
        k = k ? k - 1 : 0;
        o[1] = (o[1] & 0xfffff800) + 1 + (k & 0x3ff) * 2;
        o[3] |= 0x7f0000;
    } else {
        uint64_t q = (uint64_t)(uint32_t)(target - g2) * 127 / (h2 - g2 ? h2 - g2 : 1);
        uint32_t k = q < 0x7f ? (uint32_t)q : 0x7f;
        o[3] = (o[3] & 0xff80ffff) | k << 16;
        o[1] |= 0x7ff;
    }
}

/* u32 *sceAgcCbMemsetExclusive(CommandBuffer *, u64 dst, const u32 value[4], u64 bytes): fills memory
 * with the library's own fill shader (the one sceAgcInit keeps apart): its registers, the user data
 * {dst descriptor, bytes / 16, 0x4bfac, value, 64 KiB blocks}, the thread masks and a 16x1x1 dispatch */
static void cb_memset_exclusive(hle_call *c) {
    guest_addr b = hle_arg_ptr(c, 0);
    uint64_t dst = hle_arg(c, 1), bytes = hle_arg(c, 3);
    const uint8_t *h = g_lib_shader_extra ? (const uint8_t *)hle_mem(c, g_lib_shader_extra, 0x60) : NULL;
    const uint8_t *sub = h ? (const uint8_t *)hle_mem(c, rd64(h, SHH_SUB), 0x30) : NULL;
    const uint8_t *ud = sub ? (const uint8_t *)hle_mem(c, rd64(sub, 0), 4) : NULL;
    const uint8_t *st = h ? (const uint8_t *)hle_mem(c, rd64(h, 0x28), 0x14) : NULL;
    const uint32_t *v = (const uint32_t *)hle_mem(c, hle_arg_ptr(c, 2), 16);
    if (!h || !sub || !ud || !st || !v) {
        static bool said;
        if (!said) LOG_W(HLE, "agc: sceAgcCbMemsetExclusive: %s", agc_pub_shader_note(AGC_PUB_SHADER_FILL));
        said = true;
        hle_ret_u64(c, 0);
        return;
    }
    guest_addr first = AGC_CALL(c, cb_set_sh_registers, b, rd64(h, SHH_REGS), h[SHH_NREGS]);
    uint32_t data[16] = {(uint32_t)dst, ((uint32_t)(dst >> 32) & 0xffff) | 0x100000, (uint32_t)(bytes >> 4), 0x4bfac,
                         v[0], v[1], v[2], v[3], (uint32_t)((bytes + 0xffff) >> 16)};
    uint16_t n, start;
    memcpy(&n, sub + 0x2a, 2);
    memcpy(&start, ud + 2, 2);
    if (n > PS5C_ARRAY_COUNT(data)) n = PS5C_ARRAY_COUNT(data);
    guest_addr a = cb_alloc(c, b, (uint64_t)n + 2);
    uint32_t *p = a ? cmd_ptr(c, a, (uint64_t)n + 2) : NULL;
    if (p) {
        p[0] = (((uint32_t)(n + 2) << 16) + 0x3ffe0000u) | 0xc0007600u;
        p[1] = (uint16_t)(start + 0x240);
        memcpy(p + 2, data, (size_t)n * 4);
    }
    uint32_t mask = (0u & ~0x1fu) == 0x840fc0 ? 0xff00ff : 0x3fcff; /* sceKernelGetMainSocId: 0 */
    const uint32_t se0[3] = {0xc0017600, 0x216, mask}, se1[3] = {0xc0017600, 0x217, mask};
    cb_put(c, b, se0, 3);
    cb_put(c, b, se1, 3);
    uint32_t init;
    memcpy(&init, st + 0x10, 4);
    const uint32_t disp[5] = {0xc0031500, 0x10, 1, 1, (init & 0xa038) | trace_initiator(10) | 0x41};
    cb_put(c, b, disp, 5);
    for (int k = 0; k < 2; k++) {
        uint64_t r = named_pair(k ? AGC_N_MEMSET_TAIL_1 : AGC_N_MEMSET_TAIL_0);
        const uint32_t w[3] = {0xc0017600, (uint16_t)r, (uint32_t)(r >> 32)};
        cb_put(c, b, w, 3);
    }
    hle_ret_u64(c, first);
}

/* int sceAgcInit(u32 *index, u32 type, from the application) */
static int32_t agc_init(hle_call *c, guest_addr out_index, uint32_t type, bool app) {
    while (__atomic_exchange_n(&g_init_lock, 1, __ATOMIC_ACQUIRE)) {
    }
    int32_t r = 0;
    agc_module_init(c);
    if (!g_cond) {
        g_cond = agc_alloc(8, 8);
        uint32_t *w = g_cond ? (uint32_t *)hle_mem(c, g_cond, 8) : NULL;
        if (w) {
            w[0] = 0;
            w[1] = 1;
        }
    }
    /* (with `app`, the driver is told whether the type is below 6: nothing on our driver) */
    int idx;
    bool existing = true;
    if (g_slot[0].type == type) idx = 0;
    else if (g_slot[1].type == type) idx = 1;
    else if (!g_slot[0].type) idx = 0, existing = false;
    else if (!g_slot[1].type) idx = 1, existing = false;
    else {
        r = AGC_ERROR_SHADER_VERSION; /* the same 0x8A6C0004: both queue types taken */
        goto out;
    }
    if (existing && app) g_slot[idx].app = true;
    uint32_t *o = out_index ? (uint32_t *)hle_mem(c, out_index, 4) : NULL;
    if (o) *o = (uint32_t)idx;
    named_fill_all(c, type);
    if (!existing && (r = new_slot(c, &g_slot[idx], type, app)) != 0) goto out;
    /* (sceAgcDriverPassInfoDownward gets both types' register sets: nothing on our driver) */
    if (!g_shaders_made) {
        if ((r = make_lib_shaders(c)) != 0) goto out;
        g_shaders_made = true;
    }
    if (app && g_init_pending) {
        r = first_app_init(c, &g_slot[idx]);
        g_cur_slot = idx;
        /* (sceAgcDriverRegisterGpuResetCallbacks: nothing on our driver) */
        g_init_pending = false;
    }
out:
    __atomic_store_n(&g_init_lock, 0, __ATOMIC_RELEASE);
    return r;
}

/* int sceAgcInit_0090(void *, u32 type): from the application */
static void init_0090(hle_call *c) { hle_ret_s32(c, agc_init(c, 0, hle_arg_u32(c, 1), true)); }

/* int sceAgcSuspendPoint(void): the start command buffer of the current type at a suspend point */
static void suspend_point(hle_call *c) {
    agc_slot *slot = cur_slot();
    if (!slot) {
        hle_ret_s32(c, AGC_ERROR_NOT_INITIALIZED_REG);
        return;
    }
    suspend_flags(c);
    hle_ret_s32(c, g_cmp_mode ? 0 : hle_agc_driver_suspend_point(c, slot->init_cb, slot->init_cb_dwords, 0));
}

/* u32 *sceAgcDcbContextStateOp_0100(CommandBuffer *, u32 op): 0 reloads the current type's context
 * defaults; 1 and 3 mark the state op (predicated), CONTEXT_CONTROL and CLEAR_STATE (3 also reloads
 * the defaults); 2 the same with the opposite predicate, CONTEXT_CONTROL first; others only CLEAR_STATE
 * (and answer 0) */
static void dcb_context_state_op_0100(hle_call *c) {
    guest_addr b = hle_arg_ptr(c, 0);
    uint32_t op = hle_arg_u32(c, 1), clear = op;
    guest_addr r = 0;
    bool reload = false;
    if (op == 0) {
        reload = true;
    } else if (op == 2) {
        static const uint32_t k_cc[3] = {0xc0012800, 0, 0x80018003};
        r = cb_put(c, b, k_cc, 3);
        if (!r || !context_state_op(c, b, 2, true)) {
            hle_ret_u64(c, 0);
            return;
        }
    } else if (op == 1 || op == 3) {
        reload = op == 3 && !g_clear_state_patched;
        if (op == 3) clear = 1 + 2 * (g_clear_state_patched ? 1 : 0);
        r = context_state_op(c, b, op, true);
        static const uint32_t k_cc[3] = {0xc0012800, 0, 0x80018001};
        if (!r || !cb_put(c, b, k_cc, 3)) {
            hle_ret_u64(c, 0);
            return;
        }
    }
    if (op != 0) {
        const uint32_t w[2] = {0xc0001200, clear & 0xf};
        if (!cb_put(c, b, w, 2)) {
            hle_ret_u64(c, 0);
            return;
        }
        if (op > 3) r = 0;
    }
    if (reload) {
        agc_slot *slot = cur_slot();
        if (!slot) {
            hle_ret_u64(c, 0);
            return;
        }
        const uint32_t w[5] = {0xc0039f00, (uint32_t)slot->cx & ~3u, (uint32_t)(slot->cx >> 32), 0x80000000,
                               slot->ncx & 0x3fff};
        guest_addr a = cb_put(c, b, w, 5);
        r = a ? (r ? r : a) : 0;
    }
    hle_ret_u64(c, r);
}

/* The core of sceAgcAcbResetQueue: 0x80 the event write 0x407, 2 the persistent shader registers,
 * 0x40/0x100 an ACQUIRE_MEM (0xc1 / 0xc3a1); answers the cursor it started at */
static guest_addr acb_reset_queue_ops(hle_call *c, guest_addr b, uint32_t ops, agc_slot *slot) {
    if (ops & 0x8000) slot = cur_slot();
    if (!slot) return 0;
    guest_addr first = cb_room(c, b, user_data_dwords(4));
    if (!first) return 0;
    /* user data 0xce000000 | !from_app << 22 | !slot->app << 21 | ops: no dwords on our driver */
    if (ops & 0x80) {
        static const uint32_t k_ev[2] = {0xc0004600, 0x407};
        if (!cb_put(c, b, k_ev, 2)) return 0;
    }
    if (ops & 2) {
        uint32_t n = slot->sh_pkt_bytes;
        if (!n) return 0;
        guest_addr a = cb_alloc(c, b, (n + 3) / 4);
        void *d = a ? hle_mem(c, a, n) : NULL;
        const void *src = hle_mem(c, slot->sh_pkt, n);
        if (!d || !src) return 0;
        memcpy(d, src, n);
    }
    if (ops & 0x140) {
        uint32_t gcr = (ops & 0x100) ? 0xc3a1 : (ops & 0x40) ? 0xc1 : 0;
        if (!acquire_mem(c, b, true, 0, 0, gcr, 0, 0, 0)) return 0;
    }
    if (!cb_room(c, b, user_data_dwords(0))) return 0;
    /* closing user data ((header & 0xcf600000) | 0x800000): no dwords on our driver */
    return first;
}
static void acb_reset_queue(hle_call *c) {
    uint32_t i = hle_arg_u32(c, 2);
    hle_ret_u64(c, acb_reset_queue_ops(c, hle_arg_ptr(c, 0), hle_arg_u32(c, 1) & 0xffff, i < 2 ? &g_slot[i] : NULL));
}

/* u32 *sceAgcDcbResetQueue(CommandBuffer *, u16 ops, u32 index) */
static void dcb_reset_queue(hle_call *c) {
    uint32_t i = hle_arg_u32(c, 2);
    hle_ret_u64(c, reset_queue(c, hle_arg_ptr(c, 0), hle_arg_u32(c, 1) & 0xffff, i < 2 ? &g_slot[i] : NULL, true));
}

/* ---- Primitive state ----
 * CxPrimState (16 bytes) and UcPrimState (24 bytes): register pairs started from the named defaults and
 * completed from the shaders' state tables (header 0x28); the primitive type picks a low field. */
static const uint32_t k_prim_out[18] = {0, 1, 1, 2, 2, 2, 3, 2, 2, 1, 1, 2, 2, 2, 2, 2, 4, 1};
static uint32_t prim_out(uint32_t prim) { return prim - 1 <= 0x11 ? k_prim_out[prim - 1] : 2; }

static uint64_t shader_state_u64(hle_call *c, guest_addr shader, uint32_t off) {
    const uint8_t *h = shader ? (const uint8_t *)hle_mem(c, shader, 0x30) : NULL;
    const uint8_t *t = h ? (const uint8_t *)hle_mem(c, rd64(h, 0x28) + off, 8) : NULL;
    return t ? rd64(t, 0) : 0;
}

/* int sceAgcCreatePrimState(CxPrimState *cx, UcPrimState *uc, const Shader *gs, const Shader *vs, u32 prim) */
static void create_prim_state(hle_call *c) {
    guest_addr gs = hle_arg_ptr(c, 2), vs = hle_arg_ptr(c, 3);
    uint32_t prim = hle_arg_u32(c, 4);
    uint8_t *cx = (uint8_t *)hle_mem(c, hle_arg_ptr(c, 0), 16);
    if (cx) {
        uint64_t v = shader_state_u64(c, vs, 8);
        uint64_t n30 = named_pair(AGC_N_PRIM_CX);
        memcpy(cx, &v, 8);
        memcpy(cx + 8, &n30, 8);
        uint32_t hi = (uint32_t)(v >> 32);
        if (!(hi & 0x20)) {
            uint32_t w = ((uint32_t)(n30 >> 32) & ~7u) | prim_out(prim);
            memcpy(cx + 0xc, &w, 4);
        } else {
            uint64_t x = shader_state_u64(c, vs, 0x20);
            memcpy(cx + 8, &x, 8);
        }
        if (gs) {
            hi |= (uint32_t)(shader_state_u64(c, gs, 8) >> 32);
            memcpy(cx + 4, &hi, 4);
            if (!(hi & 0x20)) {
                uint64_t x = shader_state_u64(c, gs, 0x20);
                memcpy(cx + 8, &x, 8);
            }
        }
    }
    uint8_t *uc = (uint8_t *)hle_mem(c, hle_arg_ptr(c, 1), 24);
    if (uc) {
        uint64_t a = shader_state_u64(c, vs, 0), b = shader_state_u64(c, gs ? gs : vs, 0x28);
        uint64_t n58 = named_pair(AGC_N_PRIM_UC);
        memcpy(uc, &a, 8);
        memcpy(uc + 8, &b, 8);
        memcpy(uc + 0x10, &n58, 8);
        uint32_t w = ((uint32_t)(n58 >> 32) & ~0x1fu) | prim;
        memcpy(uc + 0x14, &w, 4);
    }
    hle_ret_s32(c, 0);
}

/* int sceAgcUpdatePrimState(CxPrimState *cx, UcPrimState *uc, u32 prim) */
static void update_prim_state(hle_call *c) {
    uint32_t prim = hle_arg_u32(c, 2);
    uint8_t *cx = (uint8_t *)hle_mem(c, hle_arg_ptr(c, 0), 16);
    if (cx && !(cx[4] & 0x24)) {
        uint32_t w;
        memcpy(&w, cx + 0xc, 4);
        w = (w & ~7u) | prim_out(prim);
        memcpy(cx + 0xc, &w, 4);
    }
    uint8_t *uc = (uint8_t *)hle_mem(c, hle_arg_ptr(c, 1), 24);
    if (uc) {
        uint32_t w;
        memcpy(&w, uc + 0x14, 4);
        w = (w & ~0x1fu) | prim;
        memcpy(uc + 0x14, &w, 4);
    }
    hle_ret_s32(c, 0);
}

/* int sceAgcCreateShader(Shader **out, void *header, const void *code) */
static void create_shader_fn(hle_call *c) {
    hle_ret_s32(c, create_shader(c, hle_arg_ptr(c, 0), hle_arg_ptr(c, 1), hle_arg_ptr(c, 2)));
}

#define L "libSceAgc"
static const hle_export k_exports[] = {
    HLE_FUNC_ENTRY(L, "sceAgcCreateShader", create_shader_fn),
    HLE_FUNC_ENTRY(L, "sceAgcCreatePrimState", create_prim_state),
    HLE_FUNC_ENTRY(L, "sceAgcUpdatePrimState", update_prim_state),
    HLE_FUNC_ENTRY(L, "sceAgcInit_0090", init_0090),
    HLE_FUNC_ENTRY(L, "sceAgcSuspendPoint", suspend_point),
    HLE_FUNC_ENTRY(L, "sceAgcDcbResetQueue", dcb_reset_queue),
    HLE_FUNC_ENTRY(L, "sceAgcAcbResetQueue", acb_reset_queue),
    HLE_FUNC_ENTRY(L, "sceAgcGetDefaultCxStateFlat", get_default_cx_state_flat),
    HLE_FUNC_ENTRY(L, "sceAgcDebugRaiseException", debug_raise_exception),
    HLE_FUNC_ENTRY(L, "sceAgcGetGsOversubscription", get_gs_oversubscription),
    HLE_FUNC_ENTRY(L, "sceAgcCbMemsetExclusive", cb_memset_exclusive),
    HLE_FUNC_ENTRY(L, "sceAgcDcbContextStateOp_0100", dcb_context_state_op_0100),
    HLE_FUNC_ENTRY(L, "sceAgcGetFusedShaderSize_0080", get_fused_shader_size_0080),
    HLE_FUNC_ENTRY(L, "sceAgcFuseShaderHalves_0200", fuse_shader_halves_0200),
    HLE_FUNC_ENTRY(L, "sceAgcCreateInterpolantMapping_0100", create_interpolant_mapping_0100),
    HLE_FUNC_ENTRY(L, "sceAgcUpdateInterpolantMapping_0100", update_interpolant_mapping_0100),
    HLE_FUNC_ENTRY(L, "sceAgcCreateInterpolantMapping_10000", create_interpolant_mapping_10000),
    HLE_FUNC_ENTRY(L, "sceAgcUpdateInterpolantMapping_10000", update_interpolant_mapping_10000),
    HLE_FUNC_ENTRY(L, "sceAgcGetRegisterDefaults2", get_register_defaults2),
    HLE_FUNC_ENTRY(L, "sceAgcGetRegisterDefaults2Internal", get_register_defaults2_internal),
    HLE_FUNC_ENTRY(L, "sceAgcCbNop", cb_nop),
    HLE_FUNC_ENTRY(L, "sceAgcCbNopGetSize", cb_nop_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcCbDispatch", cb_dispatch),
    HLE_FUNC_ENTRY(L, "sceAgcCbDispatchGetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcCbSetShRegisterRangeDirect", cb_set_sh_range),
    HLE_FUNC_ENTRY(L, "sceAgcCbSetUcRegisterRangeDirect", cb_set_uc_range),
    HLE_FUNC_ENTRY(L, "sceAgcCbSetShRegisterRangeDirectGetSize", reg_range_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcCbSetUcRegisterRangeDirectGetSize", reg_range_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcCbSetShRegistersDirect", cb_set_sh_registers),
    HLE_FUNC_ENTRY(L, "sceAgcCbSetUcRegistersDirect", cb_set_uc_registers),
    HLE_FUNC_ENTRY(L, "sceAgcCbSetShRegistersDirectGetSize", registers_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcCbSetUcRegistersDirectGetSize", registers_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcCbCondWrite", cb_cond_write),
    HLE_FUNC_ENTRY(L, "sceAgcCbCondWriteGetSize", ret_36),
    HLE_FUNC_ENTRY(L, "sceAgcCbReleaseMem", cb_release_mem),
    HLE_FUNC_ENTRY(L, "sceAgcCbQueueEndOfPipeActionGetSize", ret_32),
    HLE_FUNC_ENTRY(L, "sceAgcCbBranchGetSize", ret_56),
    HLE_FUNC_ENTRY(L, "sceAgcCbBranch", cb_branch),
    HLE_FUNC_ENTRY(L, "sceAgcCbMemSemaphore", cb_mem_semaphore),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetShRegisterDirect", dcb_set_sh_register),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetCxRegisterDirect", dcb_set_cx_register),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetUcRegisterDirect", dcb_set_uc_register),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetCfRegisterDirect", dcb_set_cf_register),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetShRegistersIndirect", dcb_set_sh_registers_indirect),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetCxRegistersIndirect", dcb_set_cx_registers_indirect),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetUcRegistersIndirect", dcb_set_uc_registers_indirect),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexAuto", dcb_draw_index_auto),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndex", dcb_draw_index),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexOffset", dcb_draw_index_offset),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetIndexBuffer", dcb_set_index_buffer),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetIndexCount", dcb_set_index_count),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetNumInstances", dcb_set_num_instances),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetIndexSize", dcb_set_index_size),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetIndexSize_0600", dcb_set_index_size_0600),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetBaseIndirectArgs", dcb_set_base_indirect_args),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDispatchIndirect", dcb_dispatch_indirect),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetIndexIndirectArgs", dcb_set_index_indirect_args),
    HLE_FUNC_ENTRY(L, "sceAgcDcbStallCommandBufferParser", dcb_stall_parser),
    HLE_FUNC_ENTRY(L, "sceAgcDcbWaitRegMem", dcb_wait_reg_mem),
    HLE_FUNC_ENTRY(L, "sceAgcDcbAcquireMem", dcb_acquire_mem),
    HLE_FUNC_ENTRY(L, "sceAgcDcbEventWrite", dcb_event_write),
    HLE_FUNC_ENTRY(L, "sceAgcDcbWriteData", dcb_write_data),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDmaData", dcb_dma_data),
    HLE_FUNC_ENTRY(L, "sceAgcDcbCopyData", dcb_copy_data),
    HLE_FUNC_ENTRY(L, "sceAgcDcbJump", dcb_jump),
    HLE_FUNC_ENTRY(L, "sceAgcDcbRewind", dcb_rewind),
    HLE_FUNC_ENTRY(L, "sceAgcDcbCondExec", dcb_cond_exec),
    HLE_FUNC_ENTRY(L, "sceAgcDcbClearState", dcb_clear_state),
    HLE_FUNC_ENTRY(L, "sceAgcDcbPrimeUtcl2", dcb_prime_utcl2),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetPredication", dcb_set_predication),
    HLE_FUNC_ENTRY(L, "sceAgcDcbAtomicMem", dcb_atomic_mem),
    HLE_FUNC_ENTRY(L, "sceAgcDcbAtomicGds", dcb_atomic_gds),
    HLE_FUNC_ENTRY(L, "sceAgcDcbAtomicGds_0900", dcb_atomic_gds_0900),
    HLE_FUNC_ENTRY(L, "sceAgcAcbAtomicGds", acb_atomic_gds),
    HLE_FUNC_ENTRY(L, "sceAgcAcbAtomicGds_0900", acb_atomic_gds_0900),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndirectMulti", dcb_draw_indirect_multi),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexIndirectMulti", dcb_draw_index_indirect_multi),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexMultiInstanced", dcb_draw_index_multi_instanced),
    HLE_FUNC_ENTRY(L, "sceAgcDcbGetLodStats", dcb_get_lod_stats),
    HLE_FUNC_ENTRY(L, "sceAgcAcbWaitRegMem", acb_wait_reg_mem),
    HLE_FUNC_ENTRY(L, "sceAgcAcbAcquireMem", acb_acquire_mem),
    HLE_FUNC_ENTRY(L, "sceAgcAcbWriteData", acb_write_data),
    HLE_FUNC_ENTRY(L, "sceAgcAcbDmaData", acb_dma_data),
    HLE_FUNC_ENTRY(L, "sceAgcAcbEventWrite", acb_event_write),
    HLE_FUNC_ENTRY(L, "sceAgcAcbDispatchIndirect", acb_dispatch_indirect),
    HLE_FUNC_ENTRY(L, "sceAgcAcbJump", acb_jump),
    HLE_FUNC_ENTRY(L, "sceAgcAcbCopyData", acb_copy_data),
    HLE_FUNC_ENTRY(L, "sceAgcDcbMemSemaphore", dcb_mem_semaphore),
    HLE_FUNC_ENTRY(L, "sceAgcAcbMemSemaphore", dcb_mem_semaphore),
    HLE_FUNC_ENTRY(L, "sceAgcAcbAtomicMem", acb_atomic_mem),
    HLE_FUNC_ENTRY(L, "sceAgcAcbRewind", acb_rewind),
    HLE_FUNC_ENTRY(L, "sceAgcAcbPrimeUtcl2", acb_prime_utcl2),
    HLE_FUNC_ENTRY(L, "sceAgcAcbCondExec", dcb_cond_exec),
    HLE_FUNC_ENTRY(L, "sceAgcSetSemaphoreMemory", set_semaphore_memory),
    HLE_FUNC_ENTRY(L, "sceAgcSetAmmSemaphoreMemory", set_amm_semaphore_memory),
    HLE_FUNC_ENTRY(L, "sceAgcGetSemaphoreLabel", get_semaphore_label),
    HLE_FUNC_ENTRY(L, "sceAgcSetShaderInstrumentation", set_shader_instrumentation),
    HLE_FUNC_ENTRY(L, "sceAgcGetShaderInstrumentation", get_shader_instrumentation),
    HLE_FUNC_ENTRY(L, "sceAgcGetIsTrinityMode", get_is_trinity_mode),
    HLE_FUNC_ENTRY(L, "sceAgcGetGsPrimPayload", get_gs_prim_payload),
    HLE_FUNC_ENTRY(L, "sceAgcSetShRegIndirectPatchSetAddress", sh_indirect_set_address),
    HLE_FUNC_ENTRY(L, "sceAgcSetCxRegIndirectPatchSetAddress", cx_indirect_set_address),
    HLE_FUNC_ENTRY(L, "sceAgcSetUcRegIndirectPatchSetAddress", uc_indirect_set_address),
    HLE_FUNC_ENTRY(L, "sceAgcSetShRegIndirectPatchAddRegisters", sh_indirect_add_registers),
    HLE_FUNC_ENTRY(L, "sceAgcSetCxRegIndirectPatchAddRegisters", cx_indirect_add_registers),
    HLE_FUNC_ENTRY(L, "sceAgcSetUcRegIndirectPatchAddRegisters", uc_indirect_add_registers),
    HLE_FUNC_ENTRY(L, "sceAgcSetShRegIndirectPatchSetNumRegisters", sh_indirect_set_num_registers),
    HLE_FUNC_ENTRY(L, "sceAgcSetCxRegIndirectPatchSetNumRegisters", cx_indirect_set_num_registers),
    HLE_FUNC_ENTRY(L, "sceAgcSetUcRegIndirectPatchSetNumRegisters", uc_indirect_set_num_registers),
    HLE_FUNC_ENTRY(L, "sceAgcWaitRegMemPatchAddress", wait_reg_mem_patch_address),
    HLE_FUNC_ENTRY(L, "sceAgcWaitRegMemPatchCompareFunction", wait_reg_mem_patch_compare_function),
    HLE_FUNC_ENTRY(L, "sceAgcWaitRegMemPatchReference", wait_reg_mem_patch_reference),
    HLE_FUNC_ENTRY(L, "sceAgcWaitRegMemPatchMask", wait_reg_mem_patch_mask),
    HLE_FUNC_ENTRY(L, "sceAgcQueueEndOfPipeActionPatchAddress", eop_patch_address),
    HLE_FUNC_ENTRY(L, "sceAgcQueueEndOfPipeActionPatchData", eop_patch_data),
    HLE_FUNC_ENTRY(L, "sceAgcQueueEndOfPipeActionPatchGcrCntl", eop_patch_gcr_cntl),
    HLE_FUNC_ENTRY(L, "sceAgcQueueEndOfPipeActionPatchType", eop_patch_type),
    HLE_FUNC_ENTRY(L, "sceAgcCondExecPatchSetCommandAddress", cond_exec_patch_set_command_address),
    HLE_FUNC_ENTRY(L, "sceAgcCondExecPatchSetEnd", cond_exec_patch_set_end),
    HLE_FUNC_ENTRY(L, "sceAgcAsyncCondExecPatchSetCommandAddress", cond_exec_patch_set_command_address),
    HLE_FUNC_ENTRY(L, "sceAgcAsyncCondExecPatchSetEnd", cond_exec_patch_set_end),
    HLE_FUNC_ENTRY(L, "sceAgcRewindPatchSetRewindState", rewind_patch_set_state),
    HLE_FUNC_ENTRY(L, "sceAgcAsyncRewindPatchSetRewindState", rewind_patch_set_state),
    HLE_FUNC_ENTRY(L, "sceAgcJumpPatchSetTarget", jump_patch_set_target),
    HLE_FUNC_ENTRY(L, "sceAgcJumpPatchSetTarget_0300", jump_patch_set_target_0300),
    HLE_FUNC_ENTRY(L, "sceAgcBranchPatchSetCompareAddress", branch_patch_set_compare_address),
    HLE_FUNC_ENTRY(L, "sceAgcBranchPatchSetThenTarget", branch_patch_set_then_target),
    HLE_FUNC_ENTRY(L, "sceAgcBranchPatchSetElseTarget", branch_patch_set_else_target),
    HLE_FUNC_ENTRY(L, "sceAgcBranchPatchSetThenTarget_0300", branch_patch_set_then_target_0300),
    HLE_FUNC_ENTRY(L, "sceAgcBranchPatchSetElseTarget_0300", branch_patch_set_else_target_0300),
    HLE_FUNC_ENTRY(L, "sceAgcDmaDataPatchSetDstAddressOrOffset", dma_data_patch_set_dst),
    HLE_FUNC_ENTRY(L, "sceAgcDmaDataPatchSetSrcAddressOrOffsetOrImmediate", dma_data_patch_set_src),
    HLE_FUNC_ENTRY(L, "sceAgcWriteDataPatchSetAddressOrOffset", write_data_patch_set_address),
    HLE_FUNC_ENTRY(L, "sceAgcWriteDataPatchSetCachePolicy", write_data_patch_set_cache_policy),
    HLE_FUNC_ENTRY(L, "sceAgcWriteDataPatchSetDst", write_data_patch_set_dst),
    HLE_FUNC_ENTRY(L, "sceAgcAsyncWriteDataPatchSetAddressOrOffset", write_data_patch_set_address),
    HLE_FUNC_ENTRY(L, "sceAgcAsyncWriteDataPatchSetCachePolicy", write_data_patch_set_cache_policy),
    HLE_FUNC_ENTRY(L, "sceAgcAsyncWriteDataPatchSetDst", async_write_data_patch_set_dst),
    HLE_FUNC_ENTRY(L, "sceAgcAcquireMemSetEngine", acquire_mem_set_engine),
    HLE_FUNC_ENTRY(L, "sceAgcSetNop", set_nop),
    HLE_FUNC_ENTRY(L, "sceAgcGetPacketSize", get_packet_size),
    HLE_FUNC_ENTRY(L, "sceAgcSetPacketPredication", set_packet_predication),
    HLE_FUNC_ENTRY(L, "sceAgcSetRangePredication", set_range_predication),
    HLE_FUNC_ENTRY(L, "sceAgcGetDataPacketPayloadAddress", get_data_packet_payload_address),
    HLE_FUNC_ENTRY(L, "sceAgcGetDataPacketPayloadAddress_0090", get_data_packet_payload_address_0090),
    HLE_FUNC_ENTRY(L, "sceAgcGetDataPacketPayloadRange", get_data_packet_payload_range),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetWorkloadsActive", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetWorkloadComplete", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetWorkloadStreamInactive", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcAcbSetWorkloadsActive", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcAcbSetWorkloadComplete", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcAcbSetWorkloadStreamInactive", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetFlip", cb_set_flip),
    HLE_FUNC_ENTRY(L, "sceAgcDcbWaitUntilSafeForRendering", cb_wait_until_safe_for_rendering),
    HLE_FUNC_ENTRY(L, "sceAgcDcbPushMarker", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcDcbPopMarker", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetMarker", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcDcbPushMarkerSpan", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetMarkerSpan", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcAcbSetFlip", cb_set_flip),
    HLE_FUNC_ENTRY(L, "sceAgcAcbWaitUntilSafeForRendering", cb_wait_until_safe_for_rendering),
    HLE_FUNC_ENTRY(L, "sceAgcAcbPushMarker", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcAcbPopMarker", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcAcbSetMarker", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcAcbPushMarkerSpan", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcAcbSetMarkerSpan", cb_marker),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndirect", dcb_draw_indirect),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexIndirect", dcb_draw_index_indirect),
    /* sizes in bytes of the packets the functions above and below write */
    HLE_FUNC_ENTRY(L, "sceAgcAcbAcquireMemGetSize", acquire_mem_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcDcbAcquireMemGetSize", acquire_mem_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcAcbAtomicGdsGetSize", ret_44),
    HLE_FUNC_ENTRY(L, "sceAgcDcbAtomicGdsGetSize", ret_44),
    HLE_FUNC_ENTRY(L, "sceAgcAcbAtomicMemGetSize", ret_36),
    HLE_FUNC_ENTRY(L, "sceAgcDcbAtomicMemGetSize", ret_36),
    HLE_FUNC_ENTRY(L, "sceAgcAcbCondExecGetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcDcbCondExecGetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcAcbCopyDataGetSize", ret_24),
    HLE_FUNC_ENTRY(L, "sceAgcDcbCopyDataGetSize", ret_24),
    HLE_FUNC_ENTRY(L, "sceAgcAcbDispatchIndirectGetSize", ret_16),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDispatchIndirectGetSize", ret_12),
    HLE_FUNC_ENTRY(L, "sceAgcAcbDmaDataGetSize", ret_28),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDmaDataGetSize", ret_28),
    HLE_FUNC_ENTRY(L, "sceAgcAcbEventWriteGetSize", ret_8),
    HLE_FUNC_ENTRY(L, "sceAgcDcbEventWriteGetSize", dcb_event_write_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcAcbJumpGetSize", ret_16),
    HLE_FUNC_ENTRY(L, "sceAgcDcbJumpGetSize", ret_16),
    HLE_FUNC_ENTRY(L, "sceAgcAcbPrimeUtcl2GetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcDcbPrimeUtcl2GetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcAcbQueueEndOfShaderActionGetSize", ret_32),
    HLE_FUNC_ENTRY(L, "sceAgcDcbQueueEndOfShaderActionGetSize", ret_32),
    HLE_FUNC_ENTRY(L, "sceAgcAcbRewindGetSize", ret_8),
    HLE_FUNC_ENTRY(L, "sceAgcDcbRewindGetSize", ret_8),
    HLE_FUNC_ENTRY(L, "sceAgcAcbWaitOnAddressGetSize", wait_on_address_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcDcbWaitOnAddressGetSize", wait_on_address_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcDcbBeginOcclusionQueryGetSize", begin_occlusion_query_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcDcbEndOcclusionQueryGetSize", ret_16),
    HLE_FUNC_ENTRY(L, "sceAgcDcbContextStateOpGetSize", context_state_op_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexAutoGetSize", ret_12),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexGetSize", ret_24),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexIndirectGetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexOffsetGetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndirectGetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexIndirectMultiGetSize", indirect_multi_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndirectMultiGetSize", indirect_multi_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcDcbDrawIndexMultiInstancedGetSize", multi_instanced_get_size),
    HLE_FUNC_ENTRY(L, "sceAgcDcbGetLodStatsGetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetBaseDispatchIndirectArgsGetSize", ret_16),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetBaseDrawIndirectArgsGetSize", ret_16),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetBoolPredicationEnableGetSize", ret_16),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetZPassPredicationEnableGetSize", ret_16),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetPredicationDisableGetSize", ret_16),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetCxRegisterDirectGetSize", ret_12),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetShRegisterDirectGetSize", ret_12),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetUcRegisterDirectGetSize", ret_12),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetCxRegistersIndirectGetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetShRegistersIndirectGetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetUcRegistersIndirectGetSize", ret_20),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetIndexBufferGetSize", ret_12),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetIndexCountGetSize", ret_8),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetIndexIndirectArgsGetSize", ret_16),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetIndexSizeGetSize", ret_12),
    HLE_FUNC_ENTRY(L, "sceAgcDcbSetNumInstancesGetSize", ret_8),
    HLE_FUNC_ENTRY(L, "sceAgcDcbStallCommandBufferParserGetSize", ret_8),
    HLE_FUNC_ENTRY(L, "sceAgcDcbWriteDataGetSize", write_data_get_size),
};

/* The compare mode checks tables and pointers as offsets in the console module, so it only exists
 * with the console tables */
static void register_compare(void) {
    LOG_E(HLE, "agc compare: this build has the public register tables; PS5C_AGC_HLE=compare needs a build "
               "configured with -DPS5C_AGC_CONSOLE_TABLES=ON. Running the HLE alone");
    hle_register_table(k_exports, PS5C_ARRAY_COUNT(k_exports));
}

void hle_register_agc(void) {
    const char *mode = getenv("PS5C_AGC_HLE");
    if (mode && strcmp(mode, "compare") == 0) register_compare();
    else hle_register_table(k_exports, PS5C_ARRAY_COUNT(k_exports));
}
