/* SPDX-License-Identifier: GPL-2.0-or-later */
/* libSceAgc register defaults from public sources: see agc_regdefs_public.h and
 * docs/agc-registradores-publicos.md. Nothing here comes from the console's libSceAgc.sprx.
 *
 * Register numbers, field layouts and default values of the gfx10.3 (RDNA2) graphics core are from
 * the files below; each copyright line is copied from the file's own header (checked 2026-12-05,
 * see tools/agc_public/SOURCES.txt):
 *  - Linux kernel, amdgpu driver:
 *      drivers/gpu/drm/amd/amdgpu/clearstate_gfx10.h (CLEAR_STATE context defaults)
 *        Copyright 2019 Advanced Micro Devices, Inc.
 *      drivers/gpu/drm/amd/include/asic_reg/gc/gc_10_3_0_offset.h, gc_10_3_0_sh_mask.h (register
 *      numbers and field masks)
 *        Copyright (C) 2019  Advanced Micro Devices, Inc.
 *  - Mesa:
 *      src/amd/common/ac_cmdbuf.c (gfx10 graphics and compute preamble state)
 *        Copyright 2012 Advanced Micro Devices, Inc.
 *        Copyright 2024 Valve Corporation
 *      src/amd/common/ac_shader_util.c (late allocation, read to know what the GS compute unit rows
 *      leave out)
 *        Copyright 2012 Advanced Micro Devices, Inc.
 * all under the MIT/X11 license (the copy shipped with the binaries is dist/licenses/MIT-amdgpu-mesa.txt):
 *
 *   Permission is hereby granted, free of charge, to any person obtaining a
 *   copy of this software and associated documentation files (the "Software"),
 *   to deal in the Software without restriction, including without limitation
 *   the rights to use, copy, modify, merge, publish, distribute, sublicense,
 *   and/or sell copies of the Software, and to permit persons to whom the
 *   Software is furnished to do so, subject to the following conditions:
 *
 *   The above copyright notice and this permission notice shall be included in
 *   all copies or substantial portions of the Software.
 *
 *   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 *   THE COPYRIGHT HOLDER(S) OR AUTHOR(S) BE LIABLE FOR ANY CLAIM, DAMAGES OR
 *   OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
 *   ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 *   OTHER DEALINGS IN THE SOFTWARE.
 *
 * The S_ENDPGM encoding is from AMD's public "RDNA 2 Instruction Set Architecture" reference guide.
 * What games ask for (name hashes, shader header layout, stage numbers) was read in a game binary
 * (KAGE, PPSA20450) by static analysis; each use says where. */
#include "hle/agc_regdefs_public.h"

#include <string.h>

#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))

const char *agc_pub_src_text(agc_pub_src src) {
    switch (src) {
    case AGC_SRC_CLEAR_STATE:
        return "CLEAR_STATE default: Linux amdgpu clearstate_gfx10.h "
               "(https://raw.githubusercontent.com/torvalds/linux/master/drivers/gpu/drm/amd/amdgpu/"
               "clearstate_gfx10.h), MIT/X11, Copyright 2019 Advanced Micro Devices, Inc.";
    case AGC_SRC_MESA_PREAMBLE:
        return "gfx10 preamble state: Mesa src/amd/common/ac_cmdbuf.c "
               "(https://gitlab.freedesktop.org/mesa/mesa/-/raw/main/src/amd/common/ac_cmdbuf.c), MIT, "
               "Copyright 2012 Advanced Micro Devices, Inc., 2024 Valve Corporation";
    case AGC_SRC_MESA_DERIVED:
        return "assumption: the formula of Mesa's gfx10 preamble (src/amd/common/ac_cmdbuf.c, MIT) with inputs "
               "the console does not publish: every compute unit enabled (CU_EN all ones, where Mesa uses the "
               "chip's ac_gfx103_get_cu_mask_ps and spi_cu_en), two shader engines, and for the geometry stage "
               "no late allocation (ac_compute_late_alloc in ac_shader_util.c is not applied)";
    case AGC_SRC_WRITTEN_LATER:
        return "register number: Linux gc_10_3_0_offset.h "
               "(https://raw.githubusercontent.com/torvalds/linux/master/drivers/gpu/drm/amd/include/asic_reg/"
               "gc/gc_10_3_0_offset.h), MIT/X11, Copyright (C) 2019 Advanced Micro Devices, Inc.; value 0 "
               "because the shader, the draw, the dispatch or the library writes it before use";
    case AGC_SRC_MESA_DEFAULT:
        return "Mesa default for a register CLEAR_STATE leaves inert: what radeonsi / radv program at init "
               "(ac_cmdbuf.c gfx10_init_graphics_preamble_state, radv_queue.c radv_emit_graphics) or for a "
               "neutral pipeline (no blending, color on, depth range 0..1, no culling); Mesa "
               "(https://gitlab.freedesktop.org/mesa/mesa), MIT. File, function and line per register in "
               "tools/agc_public/mesa_defaults.csv";
    default: return "?";
    }
}

/* ---- Tables (ascending register order) ---- */
#define CX(reg, value, name) {reg, AGC_SRC_CLEAR_STATE, value, #name},
/* a context register gfx10.3 added, which the (gfx10.1) CLEAR_STATE table does not have */
#define CXL(reg, name) {reg, AGC_SRC_WRITTEN_LATER, 0, #name},
/* a Mesa default in place of the CLEAR_STATE value (tools/agc_public/mesa_defaults.csv) */
#define CXM(reg, value, name) {reg, AGC_SRC_MESA_DEFAULT, value, #name},
static const agc_pub_row k_cx[] = {
#include "hle/agc_regdefs_public_cx.inc"
};
#undef CX
#undef CXL
#undef CXM

#define PRE AGC_SRC_MESA_PREAMBLE
#define DER AGC_SRC_MESA_DERIVED
#define LATER AGC_SRC_WRITTEN_LATER

/* Shader registers of the application-visible set. Program addresses and per-shader resource
 * registers are 0 here: sceAgcCreateShader and the shader's own register list fill them. The
 * others are what Mesa's gfx10 preamble writes (ac_cmdbuf.c, gfx10_init_graphics_preamble_state
 * and gfx10_init_compute_preamble_state). */
static const agc_pub_row k_sh[] = {
    {0x008, LATER, 0, "SPI_SHADER_PGM_LO_PS"},
    {0x009, LATER, 0, "SPI_SHADER_PGM_HI_PS"},
    {0x030, PRE, 0x00000007, "SPI_SHADER_REQ_CTRL_PS"}, /* SOFT_GROUPING_EN | NUMBER_OF_REQUESTS_PER_CU(3) */
    {0x032, PRE, 0, "SPI_SHADER_USER_ACCUM_PS_0"},
    {0x033, PRE, 0, "SPI_SHADER_USER_ACCUM_PS_1"},
    {0x034, PRE, 0, "SPI_SHADER_USER_ACCUM_PS_2"},
    {0x035, PRE, 0, "SPI_SHADER_USER_ACCUM_PS_3"},
    {0x070, PRE, 0, "SPI_SHADER_REQ_CTRL_VS"},
    {0x072, PRE, 0, "SPI_SHADER_USER_ACCUM_VS_0"},
    {0x073, PRE, 0, "SPI_SHADER_USER_ACCUM_VS_1"},
    {0x074, PRE, 0, "SPI_SHADER_USER_ACCUM_VS_2"},
    {0x075, PRE, 0, "SPI_SHADER_USER_ACCUM_VS_3"},
    {0x088, LATER, 0, "SPI_SHADER_PGM_LO_GS"},
    {0x089, LATER, 0, "SPI_SHADER_PGM_HI_GS"},
    {0x08a, LATER, 0, "SPI_SHADER_PGM_RSRC1_GS"},
    {0x08b, LATER, 0, "SPI_SHADER_PGM_RSRC2_GS"},
    {0x0b2, PRE, 0, "SPI_SHADER_USER_ACCUM_ESGS_0"},
    {0x0b3, PRE, 0, "SPI_SHADER_USER_ACCUM_ESGS_1"},
    {0x0b4, PRE, 0, "SPI_SHADER_USER_ACCUM_ESGS_2"},
    {0x0b5, PRE, 0, "SPI_SHADER_USER_ACCUM_ESGS_3"},
    {0x0c8, LATER, 0, "SPI_SHADER_PGM_LO_ES"},
    {0x0c9, LATER, 0, "SPI_SHADER_PGM_HI_ES"},
    {0x108, LATER, 0, "SPI_SHADER_PGM_LO_HS"},
    {0x109, LATER, 0, "SPI_SHADER_PGM_HI_HS"},
    {0x10a, LATER, 0, "SPI_SHADER_PGM_RSRC1_HS"},
    {0x10b, LATER, 0, "SPI_SHADER_PGM_RSRC2_HS"},
    {0x132, PRE, 0, "SPI_SHADER_USER_ACCUM_LSHS_0"},
    {0x133, PRE, 0, "SPI_SHADER_USER_ACCUM_LSHS_1"},
    {0x134, PRE, 0, "SPI_SHADER_USER_ACCUM_LSHS_2"},
    {0x135, PRE, 0, "SPI_SHADER_USER_ACCUM_LSHS_3"},
    {0x148, LATER, 0, "SPI_SHADER_PGM_LO_LS"},
    {0x149, LATER, 0, "SPI_SHADER_PGM_HI_LS"},
    {0x20c, LATER, 0, "COMPUTE_PGM_LO"},
    {0x20d, LATER, 0, "COMPUTE_PGM_HI"},
    {0x215, LATER, 0, "COMPUTE_RESOURCE_LIMITS"}, /* the preamble does not write it: set with each dispatch */
    {0x218, LATER, 0, "COMPUTE_TMPRING_SIZE"},  /* scratch ring: the game sets it when a shader needs one */
    {0x224, PRE, 0, "COMPUTE_USER_ACCUM_0"},
    {0x225, PRE, 0, "COMPUTE_USER_ACCUM_1"},
    {0x226, PRE, 0, "COMPUTE_USER_ACCUM_2"},
    {0x227, PRE, 0, "COMPUTE_USER_ACCUM_3"},
    {0x27d, PRE, 0, "COMPUTE_DISPATCH_TUNNEL"},
};

/* Shader registers of the internal set: the compute unit enables. The list is the CU_EN registers
 * Mesa's gfx10 preamble writes (ac_cmdbuf.c: gfx10_init_graphics_preamble_state for RSRC3/RSRC4 of
 * PS, VS, GS and HS; the compute preamble for COMPUTE_STATIC_THREAD_MGMT_SE0..3). The values are
 * its formulas with the wave limit it uses (0x3f) and every unit enabled; Mesa narrows them with
 * the chip's unit and engine counts, which the console does not publish, so the rows that depend
 * on a count are assumptions (DER). Two shader engines are assumed (Mesa writes 0 for an engine at
 * or beyond max_se; tools/agc_public/public_regs.csv records the same choice); whether the console
 * agrees is for the first run on real content to show. */
static const agc_pub_row k_sh_int[] = {
    {0x001, DER, 0x00000000, "SPI_SHADER_PGM_RSRC4_PS"}, /* CU_EN(cu_mask_ps >> 16): 0, assuming <= 16 units */
    {0x007, DER, 0x003fffff, "SPI_SHADER_PGM_RSRC3_PS"}, /* CU_EN(cu_mask_ps = 0xffff) | WAVE_LIMIT(0x3f) */
    {0x041, PRE, 0x0000ffff, "SPI_SHADER_PGM_RSRC4_VS"}, /* CU_EN(0xffff), units 16-31 */
    {0x081, DER, 0x0000ffff, "SPI_SHADER_PGM_RSRC4_GS"}, /* CU_EN(0xffff) | SPI_SHADER_LATE_ALLOC_GS(0) */
    {0x087, DER, 0x003fffff, "SPI_SHADER_PGM_RSRC3_GS"}, /* CU_EN(0xffff) | WAVE_LIMIT(0x3f), no late allocation */
    {0x101, PRE, 0x0000ffff, "SPI_SHADER_PGM_RSRC4_HS"}, /* CU_EN(0xffff), units 16-31 */
    {0x107, PRE, 0xffff003f, "SPI_SHADER_PGM_RSRC3_HS"}, /* CU_EN in bits 31:16 | WAVE_LIMIT(0x3f) */
    {0x216, DER, 0xffffffff, "COMPUTE_STATIC_THREAD_MGMT_SE0"}, /* SH0_CU_EN | SH1_CU_EN, all units */
    {0x217, DER, 0xffffffff, "COMPUTE_STATIC_THREAD_MGMT_SE1"}, /* max_se > 1 */
    {0x219, DER, 0x00000000, "COMPUTE_STATIC_THREAD_MGMT_SE2"}, /* 0: beyond the two engines assumed */
    {0x21a, DER, 0x00000000, "COMPUTE_STATIC_THREAD_MGMT_SE3"},
};

/* Uconfig registers: Mesa's gfx10 preamble, plus the primitive type the UcPrimState starts from */
static const agc_pub_row k_uc[] = {
    {0x07b, PRE, 0x00000020, "CP_COHER_START_DELAY"},
    {0x242, LATER, 0, "VGT_PRIMITIVE_TYPE"},
    {0x249, PRE, 0, "GE_MIN_VTX_INDX"},
    {0x24a, PRE, 0, "GE_INDX_OFFSET"},
    {0x259, PRE, 0xffffffff, "GE_MAX_VTX_INDX"},
    {0x25a, PRE, 0, "VGT_INSTANCE_BASE_ID"},
    {0x25f, PRE, 0, "GE_STEREO_CNTL"},
    {0x262, PRE, 0, "GE_USER_VGPR_EN"},
    {0x280, PRE, 0, "PA_SU_LINE_STIPPLE_VALUE"},
    {0x281, PRE, 0, "PA_SC_LINE_STIPPLE_STATE"},
};
#undef PRE
#undef DER
#undef LATER

const agc_pub_row *agc_pub_table(int set, int table, size_t *count) {
    const agc_pub_row *r = NULL;
    size_t n = 0;
    if (set == AGC_SET_DEFAULTS2) {
        if (table == AGC_T_CONTEXT) r = k_cx, n = COUNT_OF(k_cx);
        else if (table == AGC_T_SHADER) r = k_sh, n = COUNT_OF(k_sh);
        else if (table == AGC_T_UCONFIG) r = k_uc, n = COUNT_OF(k_uc);
    } else if (set == AGC_SET_INTERNAL) {
        if (table == AGC_T_SHADER) r = k_sh_int, n = COUNT_OF(k_sh_int);
    }
    if (count) *count = n;
    return n ? r : NULL;
}

/* ---- Named registers ----
 * An entry holds two associations, each with its own origin:
 *  - role -> REGISTER (`evidence`, `origin`): never taken from the console tables. It is evidenced
 *    below, or the entry has no register.
 *  - name HASH -> role (`hash_link`): the hash values are constants of the game (KAGE compares with
 *    them at the eboot addresses in agc_regdefs_public_kage.inc), but which hash names which role
 *    is, for the HLE entries, what lib_agc.c's lookup table already said: lineage of the HLE, which
 *    was written from the study of the console library (AGC_HL_HLE, "HL" below). No game shows it
 *    (KAGE looks these hashes up and never reads the copies). Such a hash is NOT published in the
 *    image; lib_agc.c reaches the register by id, and the diagnostic lists the hash. Only the three
 *    entries whose use KAGE's own code shows are published (AGC_HL_GAME, "GM").
 * AGC_PUB_PUBLISH_HLE_LINKS = 1 would publish the HLE-lineage hashes of evidenced registers too: a
 * decision for the project owner, off by default. It changes no value. */
#ifndef AGC_PUB_PUBLISH_HLE_LINKS
#define AGC_PUB_PUBLISH_HLE_LINKS 0
#endif
#define D2 AGC_SET_DEFAULTS2
#define IN AGC_SET_INTERNAL
#define GM AGC_HL_GAME
#define HL AGC_HL_HLE
#define N(id, set, table, pairs, ev, link, reg, hash, name, origin)                                                   \
    [id] = {#id, set, table, pairs, ev, link, reg, hash,                                                             \
            (pairs) && ((link) == AGC_HL_GAME ||                                                                     \
                        (AGC_PUB_PUBLISH_HLE_LINKS && ((ev) == AGC_EV_GAME || (ev) == AGC_EV_DERIVED))),             \
            name, origin}
/* Color target 0, in the order KAGE reads the block (gc_10_3_0_offset.h, context space): BASE, VIEW,
 * INFO, ATTRIB, DCC_CONTROL, CMASK, FMASK, CLEAR_WORD0/1, DCC_BASE, the four *_BASE_EXT, ATTRIB2,
 * ATTRIB3. The registers of targets 1-7 follow at the public strides (0xf below 0x390, 1 above). */
static const uint16_t k_cb_color0[16] = {0x318, 0x31b, 0x31c, 0x31d, 0x31e, 0x31f, 0x321, 0x323,
                                         0x324, 0x325, 0x390, 0x398, 0x3a0, 0x3a8, 0x3b0, 0x3b8};
#define CB_COLOR0_ORIGIN                                                                                              \
    "KAGE eboot: the render target setter 0x3a6780 copies the 128-byte block (0x3a683d), moves register numbers 0-9 "  \
    "by 15 * slot and 10-15 by slot (0x3a6875..0x3a6900: the CB_COLORn strides of gc_10_3_0_offset.h) and sends the "   \
    "16 pairs with sceAgcDcbSetCxRegistersIndirect (0x3b5fd0). The game's own target builder 0x3b43a0 fills the "     \
    "values field by field with the public layout (gc_10_3_0_sh_mask.h): pair 0 address >> 8 (BASE), 1 SLICE_MAX at "  \
    "bit 13 (VIEW), 2 FORMAT/NUMBER_TYPE/COMP_SWAP/FAST_CLEAR/DCC_ENABLE (INFO), 3 log2 samples at 12 and fragments " \
    "at 15 (ATTRIB), 4 block sizes under mask 0x18026c (DCC_CONTROL), 5/6/9 CMASK, FMASK, DCC addresses >> 8, "        \
    "7/8 the encoded clear color (0x1098da7..0x1098e83: CLEAR_WORD0/1), 10-13 address bits 47:40 (*_BASE_EXT), 14 "     \
    "height-1, width-1 << 14, mips-1 << 28 (ATTRIB2), 15 depth-1, swizzle mode at 14, resource type at 24, pipe "       \
    "aligned bits 26/30 (ATTRIB3). Without the block the game's targets have no resource and its first clear reads " \
    "address 0x18 (eboot 0x149c81c). Values: CLEAR_STATE (0); the game writes every field it needs"
/* Viewport 0 in the order KAGE fills it: X/Y/Z scale, X/Y/Z offset, scissor TL/BR, depth min/max */
static const uint16_t k_viewport0[10] = {0x10f, 0x111, 0x113, 0x110, 0x112, 0x114, 0x094, 0x095, 0x0b4, 0x0b5};
static const agc_pub_named k_named[AGC_N_COUNT] = {
    N(AGC_N_PGM_STAGE0, D2, AGC_T_SHADER, 2, AGC_EV_GAME, HL, 0x20c, 0xc918df3e, "COMPUTE_PGM_LO",
      "KAGE eboot: all 482 stage 0 shader headers (first at file offset 0x1da2320) list registers 0x20c/0x20d "
      "with value 0 beside 0x212/0x213 (COMPUTE_PGM_RSRC1/2) and 0x207-0x209 (COMPUTE_NUM_THREAD_X/Y/Z)"),
    N(AGC_N_PGM_STAGE1, D2, AGC_T_SHADER, 2, AGC_EV_GAME, HL, 0x008, 0xc9e01b31, "SPI_SHADER_PGM_LO_PS",
      "KAGE eboot: all 14 stage 1 shader headers (first at file offset 0x1f30048) list 0x008/0x009 with value "
      "0 beside 0x00a/0x00b (SPI_SHADER_PGM_RSRC1/2_PS)"),
    N(AGC_N_PGM_STAGE2, D2, AGC_T_SHADER, 2, AGC_EV_GAME, HL, 0x0c8, 0xc9751c9c, "SPI_SHADER_PGM_LO_ES",
      "KAGE eboot: the 3 stage 2 shader headers (first at file offset 0x1f32048) list 0x0c8/0x0c9 with value 0 "
      "beside 0x08a/0x08b (SPI_SHADER_PGM_RSRC1/2_GS): a primitive shader, whose code address is the ES one"),
    N(AGC_N_PGM_STAGE3, D2, AGC_T_SHADER, 2, AGC_EV_SYMMETRY, HL, 0x148, 0xc92a1ec5, "SPI_SHADER_PGM_LO_LS",
      "no tessellation shader seen. By analogy with stage 2 (code address in the first hardware stage of the "
      "merged pair, as Mesa does for merged LS+HS on gfx9 and later)"),
    N(AGC_N_PGM_STAGE6, D2, AGC_T_SHADER, 2, AGC_EV_DERIVED, HL, 0x088, 0xc97ef77a, "SPI_SHADER_PGM_LO_GS",
      "KAGE eboot: the stage 6 shader header (file offset 0x1f446c8) lists both 0x0c8/0x0c9 and 0x088/0x089 with "
      "value 0. Fusing 4 + 6 writes the first half's code to the stage 2 register (0x0c8), so the half's own "
      "code address is the other pair"),
    N(AGC_N_PGM_STAGE7, D2, AGC_T_SHADER, 2, AGC_EV_SYMMETRY, HL, 0x108, 0xc927c6b9, "SPI_SHADER_PGM_LO_HS",
      "no tessellation shader seen. By analogy with stage 6"),
    N(AGC_N_PS_INPUT_CNTL_0, D2, AGC_T_CONTEXT, 1, AGC_EV_DERIVED, HL, 0x191, 0x48531062, "SPI_PS_INPUT_CNTL_0",
      "the HLE's interpolant mapping writes 32 consecutive registers from it, one per pixel shader input, with the "
      "matched output's index in bits 0-4, 'use default' in bit 5, the default value in bits 8-9 and flat "
      "shading in bit 10: the public layout of SPI_PS_INPUT_CNTL_0..31 (OFFSET, DEFAULT_VAL, FLAT_SHADE)"),
    N(AGC_N_PRIM_CX, D2, AGC_T_CONTEXT, 1, AGC_EV_DERIVED, HL, 0x29b, 0x5f5a3e7b, "VGT_GS_OUT_PRIM_TYPE",
      "the HLE's CxPrimState keeps this pair with its low 3 bits replaced by the output primitive class of the draw's "
      "primitive type (0 points, 1 lines, 2 triangles, 3 rectangles): the OUTPRIM_TYPE field of "
      "VGT_GS_OUT_PRIM_TYPE, the only gfx10.3 context register with that meaning"),
    N(AGC_N_PRIM_UC, D2, AGC_T_UCONFIG, 1, AGC_EV_DERIVED, GM, 0x242, 0x9ebfab10, "VGT_PRIMITIVE_TYPE",
      "KAGE eboot 0x3a6b72: the game's own inline setter keeps this pair with its low 5 bits replaced by the "
      "primitive type (value & ~0x1f | type) and sends it with sceAgcDcbSetUcRegistersIndirect (through "
      "0x3b6270): the PRIM_TYPE field of VGT_PRIMITIVE_TYPE, the only gfx10.3 uconfig register with that "
      "meaning. The HLE's UcPrimState does the same"),
    N(AGC_N_UC_TAIL, D2, AGC_T_UCONFIG, 0, AGC_EV_NONE, HL, 0, 0x4cc673a0, NULL,
      "eight consecutive uconfig registers a queue reset reloads apart from the others; nothing public or in "
      "the game says which"),
    N(AGC_N_FUSE_RSRC1_GS, D2, AGC_T_SHADER, 1, AGC_EV_DERIVED, HL, 0x08a, 0x5da8bca3, "SPI_SHADER_PGM_RSRC1_GS",
      "the HLE's fuse keeps the larger of both halves' bits 0-5 (VGPRS) and bits 29-30, which is GS_VGPR_COMP_CNT in "
      "SPI_SHADER_PGM_RSRC1_GS (gc_10_3_0_sh_mask.h 0x60000000); KAGE's stage 2/4/6 headers carry 0x08a"),
    N(AGC_N_FUSE_RSRC1_HS, D2, AGC_T_SHADER, 1, AGC_EV_SYMMETRY, HL, 0x10a, 0x5ca726d8, "SPI_SHADER_PGM_RSRC1_HS",
      "no tessellation shader seen. By analogy with RSRC1_GS: the tessellation fuse of the HLE does the same "
      "with bits 28-29, which is LS_VGPR_COMP_CNT in SPI_SHADER_PGM_RSRC1_HS (gc_10_3_0_sh_mask.h 0x30000000); "
      "the match rests on the HLE's logic alone"),
    N(AGC_N_FUSE_RSRC2_GS, D2, AGC_T_SHADER, 1, AGC_EV_DERIVED, HL, 0x08b, 0x57efa0be, "SPI_SHADER_PGM_RSRC2_GS",
      "the HLE's fuse copies bits 1-5 and 27 (USER_SGPR, USER_SGPR_MSB), keeps the larger bits 16-17 "
      "(ES_VGPR_COMP_CNT), copies bit 18 (OC_LDS_EN) and rewrites bits 28-31 (SHARED_VGPR_CNT): the "
      "SPI_SHADER_PGM_RSRC2_GS layout; KAGE's stage 2/4/6 headers carry 0x08b"),
    N(AGC_N_FUSE_RSRC2_HS, D2, AGC_T_SHADER, 1, AGC_EV_SYMMETRY, HL, 0x10b, 0x502363d5, "SPI_SHADER_PGM_RSRC2_HS",
      "no tessellation shader seen. By analogy with RSRC2_GS: the tessellation fuse of the HLE copies bits 1-5 "
      "and 27 (USER_SGPR, USER_SGPR_MSB) and rewrites bits 28-31 (SHARED_VGPR_CNT), the "
      "SPI_SHADER_PGM_RSRC2_HS layout; the match rests on the HLE's logic alone"),
    N(AGC_N_FUSE_USERDATA_HS, IN, AGC_T_SHADER, 0, AGC_EV_NONE, HL, 0, 0x0c4a80ef, NULL,
      "the register a tessellation half lists twice (0x080 for geometry, a literal in the code); no "
      "tessellation shader seen to read it from"),
    N(AGC_N_GS_WAVE_LIMIT_A, IN, AGC_T_SHADER, 0, AGC_EV_NONE, HL, 0, 0x60289246, NULL,
      "sceAgcGetGsOversubscription (not imported by KAGE): no evidence yet"),
    N(AGC_N_GS_WAVE_LIMIT_B, IN, AGC_T_SHADER, 0, AGC_EV_NONE, HL, 0, 0xe27f8fe6, NULL,
      "sceAgcGetGsOversubscription: no evidence yet"),
    N(AGC_N_GS_REG_SIZE, IN, AGC_T_SHADER, 0, AGC_EV_NONE, HL, 0, 0x1b1658df, NULL,
      "sceAgcGetGsOversubscription: no evidence yet"),
    N(AGC_N_GS_REG_COUNT, IN, AGC_T_SHADER, 0, AGC_EV_NONE, HL, 0, 0x700e23c3, NULL,
      "sceAgcGetGsOversubscription: no evidence yet"),
    N(AGC_N_GS_REG_MODE, IN, AGC_T_SHADER, 0, AGC_EV_NONE, HL, 0, 0xa7fbef3f, NULL,
      "sceAgcGetGsOversubscription: no evidence yet"),
    N(AGC_N_GS_REG_WAVES, IN, AGC_T_SHADER, 0, AGC_EV_NONE, HL, 0, 0x51a1d306, NULL,
      "sceAgcGetGsOversubscription: no evidence yet"),
    N(AGC_N_GS_REG_LDS, D2, AGC_T_SHADER, 0, AGC_EV_NONE, HL, 0, 0x6f104b72, NULL,
      "sceAgcGetGsOversubscription: no evidence yet"),
    N(AGC_N_MEMSET_TAIL_0, IN, AGC_T_SHADER, 0, AGC_EV_NONE, HL, 0, 0x6ac156ef, NULL,
      "sceAgcCbMemsetExclusive (not imported by KAGE): no evidence yet"),
    N(AGC_N_MEMSET_TAIL_1, IN, AGC_T_SHADER, 0, AGC_EV_NONE, HL, 0, 0x6ac15610, NULL,
      "sceAgcCbMemsetExclusive: no evidence yet"),
    N(AGC_N_SPI_TMPRING_SIZE, D2, AGC_T_CONTEXT, 1, AGC_EV_DERIVED, GM, 0x1ba, 0x9890d9fa, "SPI_TMPRING_SIZE",
      "KAGE eboot 0x3a6443: the setter keeps value & 0xfe000000, puts a 12-bit field at bit 0 and a 13-bit "
      "field at bit 12 and sends the pair with sceAgcDcbSetCxRegistersIndirect (through 0x3b5fd0): WAVES and "
      "WAVESIZE, which only SPI_TMPRING_SIZE has among the gfx10.3 context registers (gc_10_3_0_sh_mask.h "
      "0x00000FFF / 0x01FFF000)"),
    N(AGC_N_COMPUTE_TMPRING_SIZE, D2, AGC_T_SHADER, 1, AGC_EV_DERIVED, GM, 0x218, 0xdc484f18, "COMPUTE_TMPRING_SIZE",
      "KAGE eboot 0x3a64c3: the same setter for the shader register space (sceAgcDcbSetShRegistersIndirect "
      "through 0x3b6120): WAVES and WAVESIZE, which only COMPUTE_TMPRING_SIZE has among the shader registers"),
    [AGC_N_CB_COLOR0] = {"AGC_N_CB_COLOR0", D2, AGC_T_CONTEXT, 16, AGC_EV_DERIVED, GM, 0x318, 0x38e92c91, true,
                         "CB_COLOR0_BASE..CB_COLOR0_ATTRIB3", CB_COLOR0_ORIGIN, k_cb_color0},
    N(AGC_N_CB_TARGET_MASK, D2, AGC_T_CONTEXT, 1, AGC_EV_DERIVED, GM, 0x08e, 0x9e5ad592, "CB_TARGET_MASK",
      "KAGE eboot 0x3a6510: the game's setter sends {reg, its whole argument} with sceAgcDcbSetCxRegistersIndirect "
      "(0x3b5fd0); the callers pass a 4-bit mask per color target right after binding one: 0xf after target 0 "
      "(0x1496973, 0x149937b), 0xf0000000 | mask after target 7 (0x14d8671), the bound targets' masks & 0xfffffff "
      "(0x14dcb72). Per-target write enables of 4 bits (TARGET0_ENABLE bits 0-3 .. TARGET7_ENABLE bits 28-31, "
      "gc_10_3_0_sh_mask.h) that the application sets with its targets: CB_TARGET_MASK. CB_SHADER_MASK (0x08f) "
      "has the same layout but follows the pixel shader's exports, which the game does not compute here. While "
      "it is missing every draw has its color writes off (KAGE stays black)"),
    [AGC_N_VIEWPORT0] = {"AGC_N_VIEWPORT0", D2, AGC_T_CONTEXT, 10, AGC_EV_DERIVED, GM, 0x10f, 0x7690af6f, true,
                         "PA_CL_VPORT_*SCALE/*OFFSET, PA_SC_VPORT_SCISSOR_0_TL/BR, PA_SC_VPORT_ZMIN/ZMAX_0",
                         "KAGE eboot: the viewport setter 0x3a7e20 sends the 10 pairs with "
                         "sceAgcDcbSetCxRegistersIndirect (0x3b5fd0, 10 pairs), moving pairs 0-5 by 6 * viewport and "
                         "6-9 by 2 * viewport (the PA_CL_VPORT and PA_SC_VPORT strides of gc_10_3_0_offset.h); the "
                         "builder 0x3ba160 writes 0.5 * w, -0.5 * h, 1.0 (scales), x + w/2, y + h/2, 0 (offsets), the "
                         "15-bit TL/BR rectangle (gc_10_3_0_sh_mask.h masks 0x7fff / 0x7fff0000, bit 31 "
                         "WINDOW_OFFSET_DISABLE) and the depth range (0x3ba240)",
                         k_viewport0},
    N(AGC_N_CB_BLEND0, D2, AGC_T_CONTEXT, 1, AGC_EV_DERIVED, GM, 0x1e0, 0xef550356, "CB_BLEND0_CONTROL",
      "KAGE eboot 0x3a65c0: the setter adds the target index (0-7) to the register number and sends the pair with "
      "sceAgcDcbSetCxRegistersIndirect; the values carry the blend factors and functions of CB_BLENDn_CONTROL "
      "(gc_10_3_0_sh_mask.h), registers 0x1e0..0x1e7"),
    N(AGC_N_CB_BLEND0_FIRST, D2, AGC_T_CONTEXT, 1, AGC_EV_DERIVED, GM, 0x1e0, 0xa6d12629, "CB_BLEND0_CONTROL",
      "Little Nightmares (PPSA10737 01.004.000) eboot 0xff23b1..0xff2635: the blend state builder fills eight "
      "consecutive pairs; the first from this hash's copy (0xff2440), targets 1-7 from AGC_N_CB_BLEND0's copy with "
      "the target index added to the register number (0xff2417..0xff2427). Every slot, the first included, gets the "
      "same fields: blend factors in bits 0-4/8-12/16-20/24-28, functions in 5-7/21-23, 0x60000000 "
      "(SEPARATE_ALPHA_BLEND, ENABLE) over the kept 0x8000e000 (gc_10_3_0_sh_mask.h CB_BLEND0_CONTROL). So the "
      "first slot is target 0's register, CB_BLEND0_CONTROL. While it is missing target 0 never blends (the "
      "title screen logo draws as white boxes)"),
    N(AGC_N_CB_COLOR_CONTROL, D2, AGC_T_CONTEXT, 1, AGC_EV_DERIVED, GM, 0x202, 0xe24f806d, "CB_COLOR_CONTROL",
      "Little Nightmares (PPSA10737 01.004.000) eboot 0xff2676..0xff26aa: the blend state builder keeps the value "
      "& 0xff00ff8f, adds 0xcc0000 and 0x10 when a color target is written: ROP3 (bits 16-23) = 0xCC, the copy "
      "operation, and MODE (bits 4-6) = 1, normal, else 0, disabled (gc_10_3_0_sh_mask.h CB_COLOR_CONTROL; the "
      "ROP3 copy code and the MODE values are Mesa's V_028808_ROP3_COPY / V_028808_CB_NORMAL). KAGE eboot "
      "0x3a66db uses the same mask. While it is missing the game writes register all-ones and draws only half "
      "of each full-screen pass"),
    N(AGC_N_SAMPLE_LOCS, D2, AGC_T_CONTEXT, 1, AGC_EV_DERIVED, GM, 0x2fe, 0x569f7444,
      "PA_SC_AA_SAMPLE_LOCS_PIXEL_X0Y0_0",
      "KAGE eboot 0x3a8b00 / 0x3a8bc0: the multisample state builder turns this one pair into 16 consecutive "
      "registers (reg + 0 .. reg + 15) and packs 64 signed 4-bit sample offsets into them, eight per register "
      "(0x3a8ca0 loop; 0x3a8d30 converts a float position to the 4-bit X/Y pair), then 16 4-bit entries into the "
      "next two pairs. Sixteen registers of 4-bit X/Y offsets for the four pixels of a quad: "
      "PA_SC_AA_SAMPLE_LOCS_PIXEL_X0Y0_0 .. X1Y1_3, 0x2fe..0x30d (gc_10_3_0_offset.h / _sh_mask.h). While it is "
      "missing the game writes registers 0x0..0xe (all-ones + 1..15), the depth block (Little Nightmares title "
      "screen stays black)"),
};
#undef N
#undef D2
#undef IN
#undef GM
#undef HL

const agc_pub_named *agc_pub_named_info(agc_named_id id) {
    return (unsigned)id < AGC_N_COUNT ? &k_named[id] : NULL;
}

/* ---- Image ---- */
enum { MAX_ROWS = 1024, SHADER_REGS = 2, CODE_ALIGN = 0x100, ORDER_FAILED = MAX_ROWS + 1 };

static const agc_pub_row *find_row(const agc_pub_row *rows, size_t n, uint32_t reg) {
    for (size_t i = 0; i < n; i++)
        if (rows[i].reg == reg) return &rows[i];
    return NULL;
}

/* The order a table is written in: the pairs of its named registers first (so their pointer index
 * fits 8 bits), then the others by register. `first[id]` gets the index of each named register.
 * ORDER_FAILED when the table cannot be laid out: too many rows, a named register without its row,
 * or a published one whose index does not fit the 8 bits games read. */
static size_t table_order(int set, int table, const agc_pub_row **order, uint16_t first[AGC_N_COUNT]) {
    size_t n = 0, count = 0;
    const agc_pub_row *rows = agc_pub_table(set, table, &count);
    if (count > MAX_ROWS) return ORDER_FAILED;
    for (int id = 0; id < AGC_N_COUNT; id++) {
        const agc_pub_named *e = &k_named[id];
        if (e->set != set || e->table != table || !e->pairs) continue;
        /* an entry whose registers another entry already placed shares them when it starts there */
        size_t at = 0;
        while (at < n && order[at]->reg != e->reg) at++;
        first[id] = (uint16_t)at;
        if (e->hash_in_image && at > 0xff) return ORDER_FAILED;
        if (at < n) continue;
        for (uint32_t k = 0; k < e->pairs; k++) {
            const agc_pub_row *r = find_row(rows, count, agc_pub_named_reg(e, k));
            if (!r) return ORDER_FAILED; /* a named register must be in its table */
            order[n++] = r;
        }
    }
    size_t named = n;
    for (size_t i = 0; i < count; i++) {
        size_t k = 0;
        while (k < named && order[k] != &rows[i]) k++;
        if (k == named) order[n++] = &rows[i];
    }
    return n;
}

static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void put64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }

/* Lays the image out; writes it when `dst` is not NULL. 0 when a table cannot be laid out: nothing
 * is handed to a game then (a list of an empty table would be NULL under a hash entry pointing at
 * it). The work area is static, not 8 KiB of the caller's stack, which is a guest stack that may be
 * small: the callers serialize (lib_agc.c under its lock). */
static size_t image_layout(uint8_t *dst, uint64_t base, bool eqaa, agc_pub_image *out) {
    static const agc_pub_row *local[MAX_ROWS];
    size_t at = 0;
    agc_pub_image img;
    memset(&img, 0, sizeof(img));
    for (int s = 0; s < AGC_SET_COUNT; s++) {
        img.desc[s] = (uint32_t)at;
        at += 0x40;
    }
    for (int s = 0; s < AGC_SET_COUNT; s++) {
        uint8_t *d = dst ? dst + img.desc[s] : NULL;
        uint32_t hashes = 0;
        uint16_t first[AGC_T_COUNT][AGC_N_COUNT];
        memset(first, 0, sizeof(first));
        for (int t = 0; t < AGC_T_COUNT; t++) {
            size_t n = table_order(s, t, local, first[t]);
            if (n == ORDER_FAILED) return 0;
            size_t list = at, pairs = at + n * 8;
            if (d) {
                put64(d + 8 * t, n ? base + list : 0);
                put32(d + 0x20 + 4 * t, (uint32_t)n);
            }
            for (size_t i = 0; i < n; i++) {
                if (!dst) break;
                uint32_t v = local[i]->value;
                /* DB_EQAA.HIGH_QUALITY_INTERSECTIONS (gc_10_3_0_sh_mask.h 0x00010000) */
                if (eqaa && t == AGC_T_CONTEXT && local[i]->reg == 0x201) v |= 1u << 16;
                put64(dst + list + i * 8, base + pairs + i * 8);
                put32(dst + pairs + i * 8, local[i]->reg);
                put32(dst + pairs + i * 8 + 4, v);
            }
            for (int id = 0; id < AGC_N_COUNT; id++)
                if (k_named[id].set == s && k_named[id].table == t && k_named[id].pairs)
                    img.named[id] = (uint32_t)(pairs + (size_t)first[t][id] * 8);
            at = pairs + n * 8;
        }
        size_t table = at;
        for (int id = 0; id < AGC_N_COUNT; id++) {
            const agc_pub_named *e = &k_named[id];
            if (e->set != s || !e->pairs || !e->hash_in_image) continue;
            if (dst) {
                put32(dst + at, e->hash);
                put32(dst + at + 4, (uint32_t)e->table | (uint32_t)first[e->table][id] << 2);
                put32(dst + at + 8, 0); /* not read by games; the console's value is unknown */
            }
            at += 12;
            hashes++;
        }
        if (d) {
            put64(d + 0x30, hashes ? base + table : 0);
            put64(d + 0x38, hashes);
        }
        at = (at + 7) & ~(size_t)7;
    }
    /* internal shaders: header + register list each, then the code on 256-byte boundaries (the low
     * 8 bits of a code address are not kept by the program address registers) */
    for (unsigned i = 0; i < AGC_PUB_SHADERS; i++) {
        img.shader_hdr[i] = (uint32_t)at;
        at += AGC_SHH_SIZE + SHADER_REGS * 8;
    }
    at = (at + CODE_ALIGN - 1) & ~(size_t)(CODE_ALIGN - 1);
    for (unsigned i = 0; i < AGC_PUB_SHADERS; i++) {
        img.shader_code[i] = (uint32_t)at;
        at += CODE_ALIGN;
    }
    if (dst) {
        for (unsigned i = 0; i < AGC_PUB_SHADERS; i++) {
            uint8_t *h = dst + img.shader_hdr[i];
            memset(h, 0, AGC_SHH_SIZE + SHADER_REGS * 8);
            put32(h + AGC_SHH_MAGIC, AGC_SHADER_MAGIC);
            put32(h + AGC_SHH_VERSION, AGC_SHADER_VERSION);
            put64(h + AGC_SHH_REGS, AGC_SHH_SIZE - AGC_SHH_REGS); /* self-relative */
            put32(h + AGC_SHH_CODE_SIZE, 4);
            h[AGC_SHH_STAGE] = 0; /* compute: KAGE's stage 0 headers hold the COMPUTE_* registers */
            h[AGC_SHH_NREGS] = SHADER_REGS;
            put32(h + AGC_SHH_SIZE, k_named[AGC_N_PGM_STAGE0].reg);
            put32(h + AGC_SHH_SIZE + 8, k_named[AGC_N_PGM_STAGE0].reg + 1u);
            uint8_t *code = dst + img.shader_code[i];
            memset(code, 0, CODE_ALIGN);
            put32(code, AGC_RDNA2_S_ENDPGM);
        }
    }
    img.size = (uint32_t)at;
    if (out) *out = img;
    return at;
}

size_t agc_pub_image_size(void) { return image_layout(NULL, 0, false, NULL); }

bool agc_pub_image_build(uint8_t *dst, size_t size, uint64_t base, bool eqaa_high_quality, agc_pub_image *out) {
    size_t need = agc_pub_image_size();
    if (!dst || !need || (base & (CODE_ALIGN - 1)) || size < need) return false;
    memset(dst, 0, need);
    return image_layout(dst, base, eqaa_high_quality, out) == need;
}

const char *agc_pub_shader_note(unsigned i) {
    if (i < AGC_PUB_SHADER_FILL)
        return "table shader: the console library publishes the code addresses of seven shaders of its own in "
               "static buffer 0 for the GPU; no function a game calls dispatches them and their purpose is not "
               "known, so each is a compute shader that ends at once (S_ENDPGM). A consumer would need the real "
               "kernel written for it.";
    if (i == AGC_PUB_SHADER_FILL)
        return "fill shader of sceAgcCbMemsetExclusive: would store a 16-byte value over a buffer, one 64 KiB "
               "block per thread group (user data: destination buffer descriptor, record count, value, block "
               "count). Not written: the header has no user data table, so the function reports failure.";
    return "?";
}

/* ---- Diagnostics ---- */
#define GH(hash, set, bytes, lookup, uses, use) {hash, lookup, use, set, bytes, uses},
static const agc_pub_game_hash k_game_hashes[] = {
#include "hle/agc_regdefs_public_kage.inc"
};
#undef GH

const agc_pub_game_hash *agc_pub_game_hashes(size_t *count) {
    if (count) *count = COUNT_OF(k_game_hashes);
    return k_game_hashes;
}

bool agc_pub_hash_mapped(uint32_t hash) {
    for (int id = 0; id < AGC_N_COUNT; id++)
        if (k_named[id].hash == hash && k_named[id].pairs && k_named[id].hash_in_image) return true;
    return false;
}

/* Candidate registers of hashes game code reads, from the consumer study of KAGE. They are NOT
 * applied: each lacks the proof named here. Offsets are from gc_10_3_0_offset.h, masks from
 * gc_10_3_0_sh_mask.h (Linux amdgpu, MIT/X11). */
static const struct {
    uint32_t hash;
    const char *note;
} k_candidates[] = {
    {0xb2609506,
     "priority 1 (168 readers; while it is missing the game writes shader register all-ones + 3 = 0x002). The "
     "game emits {reg + 3, value & ~0x7f | 7 bits} with sceAgcCbSetShRegistersDirect (eboot 0x437271, 0x43bacb, "
     "0x43d3e6). Candidate: shader 0x210 COMPUTE_DISPATCH_SCRATCH_BASE_LO, so that +3 is 0x213 COMPUTE_PGM_RSRC2 "
     "(the path sets COMPUTE_USER_DATA_0 through the helper at 0x3ae230 and goes on to "
     "sceAgcDcbDispatchIndirect at 0x43d466). An earlier reading (PGM_LO of a graphics stage) is superseded. "
     "Not applied: the compute reading is not confirmed on the game yet"},
    {0x367d63cf,
     "candidate context 0x2f8 PA_SC_AA_CONFIG: the game's mask 0xff8e1ff8 clears MSAA_NUM_SAMPLES, "
     "MAX_SAMPLE_DIST and MSAA_EXPOSED_SAMPLES. Not applied: uniqueness of the mask match not shown"},
    {0x918106bb,
     "a top-left/bottom-right scissor pair: three candidates (PA_SC_WINDOW_SCISSOR 0x081, PA_SC_GENERIC_SCISSOR "
     "0x090, PA_SC_VPORT_SCISSOR_0 0x094) share the default value, the register is not singled out"},
    {0x15051fa3,
     "candidate context 0x201 DB_EQAA (the game clears bit 16), but 20 context registers have a field at bit 16"},
};

const char *agc_pub_hash_note(uint32_t hash) {
    if (agc_pub_hash_mapped(hash)) return NULL;
    for (size_t i = 0; i < COUNT_OF(k_candidates); i++)
        if (k_candidates[i].hash == hash) return k_candidates[i].note;
    for (int id = 0; id < AGC_N_COUNT; id++)
        if (k_named[id].hash == hash && k_named[id].pairs)
            return k_named[id].hash_link == AGC_HL_HLE
                       ? "the HLE has a register for this role and uses it by id, but which hash names the role is "
                         "HLE lineage (study of the console library), not shown by a game: not published"
                       : NULL;
    return NULL;
}

size_t agc_pub_unmapped(const agc_pub_game_hash **out, size_t max, bool used_only) {
    size_t n = 0;
    for (size_t i = 0; i < COUNT_OF(k_game_hashes); i++) {
        const agc_pub_game_hash *g = &k_game_hashes[i];
        if (agc_pub_hash_mapped(g->hash) || (used_only && !g->uses)) continue;
        if (out && n < max) out[n] = g;
        n++;
    }
    return n;
}
