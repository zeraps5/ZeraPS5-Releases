/* SPDX-License-Identifier: GPL-2.0-or-later */
/* image_gather4_lz picks its channel after the T#'s DST_SEL: on a Z,Y,X,W (BGRA)
 * image dmask X gathers the host view's channel Z. Checks the translated
 * OpImageGather component (c448575); no GPU needed. */
#include "gpu/shader/shader.h"
#include "gpu/shader/shader_ops.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static uint32_t program(uint32_t code[16], uint32_t dmask) {
    uint32_t n = 0;
    code[n++] = 0x7e0002f0;                    /* v_mov_b32 v0, 0.5 */
    code[n++] = 0x7e0202f0;                    /* v_mov_b32 v1, 0.5 */
    code[n++] = 0xf11c0008 | (dmask << 8);     /* image_gather4_lz v[4:7], v[0:1], s[0:7], s[8:11] 2D */
    code[n++] = 0x00400400;
    code[n++] = 0xbf8c3f70;                    /* s_waitcnt */
    code[n++] = 0xe0780000;                    /* buffer_store_dwordx4 v[4:7], off, s[12:15] */
    code[n++] = 0x80030400;
    code[n++] = 0xbf810000;                    /* s_endpgm */
    return n;
}

/* the component operand of the first OpImageGather, -1 without one, -2 if not a constant */
static int gather_component(const uint32_t *spv, size_t words) {
    for (size_t i = 5; i < words;) {
        uint32_t wc = spv[i] >> 16, op = spv[i] & 0xffff;
        if (!wc) return -2;
        if (op == 96 /* OpImageGather */ && wc >= 6) {
            uint32_t id = spv[i + 5];
            for (size_t j = 5; j < words;) {
                uint32_t wj = spv[j] >> 16;
                if ((spv[j] & 0xffff) == 43 /* OpConstant */ && wj >= 4 && spv[j + 2] == id) return (int)spv[j + 3];
                if (!wj) break;
                j += wj;
            }
            return -2;
        }
        i += wc;
    }
    return -1;
}

static int run(sh_program *p, uint32_t dmask, const uint8_t sel[4], int expected) {
    sh_stage_info info = {.stage = SH_STAGE_CS, .cs_tgid_sgpr = 16, .local_size = {1, 1, 1}};
    sh_site_shape shapes[2] = {{.img_type = 9}};
    memcpy(shapes[0].dst_sel, sel, 4);
    uint32_t code[16], n = program(code, dmask), *spv = NULL;
    size_t words = 0;
    CHECK(sh_analyze(code, n, 0x100000, p));
    CHECK(p->site_count >= 1 && p->ops[p->sites[0].inst] == SH_OP_IMAGE_GATHER4);
    CHECK(sh_translate(p, &info, shapes, 0, &spv, &words));
    int got = gather_component(spv, words);
    free(spv);
    if (got != expected) fprintf(stderr, "dmask %u selects %u%u%u%u: component %d, expected %d\n", dmask,
                                 sel[0], sel[1], sel[2], sel[3], got, expected);
    CHECK(got == expected);
    return 0;
}

int main(void) {
    sh_program *p = calloc(1, sizeof(*p));
    CHECK(p);
    static const uint8_t bgra[4] = {6, 5, 4, 7}, rgba[4] = {4, 5, 6, 7}, none[4] = {0, 0, 0, 0},
                         lum[4] = {4, 0, 0, 1}, dyn[4] = {SH_DST_SEL_DYNAMIC, SH_DST_SEL_DYNAMIC, SH_DST_SEL_DYNAMIC, SH_DST_SEL_DYNAMIC};
    CHECK(run(p, 1, bgra, 2) == 0); /* red of a BGRA image: memory channel Z */
    CHECK(run(p, 2, bgra, 1) == 0);
    CHECK(run(p, 4, bgra, 0) == 0); /* blue: memory channel X */
    CHECK(run(p, 8, bgra, 3) == 0);
    CHECK(run(p, 1, rgba, 0) == 0);
    CHECK(run(p, 4, rgba, 2) == 0);
    CHECK(run(p, 1, lum, 0) == 0);
    CHECK(run(p, 2, lum, -1) == 0); /* constant select: no gather, constant texels */
    CHECK(run(p, 4, none, -1) == 0); /* selects 0,0,0,0: constant zero texels */
    CHECK(run(p, 4, dyn, 2) == 0);  /* selects per draw: the dmask channel */
    free(p);
    puts("gather select translation: ok");
    return 0;
}
