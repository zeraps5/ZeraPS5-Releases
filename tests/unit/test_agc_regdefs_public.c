/* SPDX-License-Identifier: GPL-2.0-or-later */
/* libSceAgc register defaults from public sources (hle/agc_regdefs_public.h): the image built at a
 * fake guest base is walked the way games and lib_agc.c walk it (name hash -> info -> pointer list
 * -> pairs), every evidenced name resolves to its register, the tables respect the limits
 * lib_agc.c relies on, the internal shader headers pass sceAgcCreateShader's checks, and the list
 * of game hashes with no evidenced register is consistent with the image. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hle/agc_regdefs_public.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static const uint64_t k_base = 0x7f1234560000ull; /* a multiple of 0x100, above 4 GiB */
static uint8_t *g_img;
static size_t g_size;

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }

/* A guest pointer into the image, NULL when it is outside */
static const uint8_t *at(uint64_t guest, size_t bytes) {
    if (guest < k_base || guest - k_base > g_size || bytes > g_size - (guest - k_base)) return NULL;
    return g_img + (guest - k_base);
}

/* The lookup of KAGE's routine at eboot 0x3aa010 (and of lib_agc.c's named_fill): linear scan of the
 * 12-byte entries for the hash, list = info & 3, pointer index = bits 2-9 */
static const uint8_t *lookup(const uint8_t *desc, uint32_t hash, size_t bytes) {
    uint32_t n = rd32(desc + 0x38);
    const uint8_t *h = n ? at(rd64(desc + 0x30), (size_t)n * 12) : NULL;
    for (uint32_t i = 0; h && i < n; i++) {
        if (rd32(h + i * 12) != hash) continue;
        uint32_t info = rd32(h + i * 12 + 4);
        uint64_t list = rd64(desc + 8 * (info & 3));
        const uint8_t *l = list ? at(list + (uint64_t)((info >> 2) & 0xff) * 8, 8) : NULL;
        return l && rd64(l) ? at(rd64(l), bytes) : NULL;
    }
    return NULL;
}

static int cmp_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

int main(void) {
    g_size = agc_pub_image_size();
    CHECK(g_size > 0x80 && g_size < 0x10000);
    g_img = (uint8_t *)malloc(g_size);
    CHECK(g_img);
    agc_pub_image img;
    CHECK(!agc_pub_image_build(g_img, g_size - 1, k_base, false, &img));  /* too small */
    CHECK(!agc_pub_image_build(g_img, g_size, k_base + 4, false, &img));  /* code would be misaligned */
    CHECK(agc_pub_image_build(g_img, g_size, k_base, false, &img));
    CHECK(img.size == g_size);

    /* ---- descriptors, lists and tables ---- */
    uint32_t sh_regs[512], nsh = 0;
    size_t hashes_total = 0;
    for (int s = 0; s < AGC_SET_COUNT; s++) {
        const uint8_t *d = g_img + img.desc[s];
        for (int t = 0; t < AGC_T_COUNT; t++) {
            size_t rows = 0;
            const agc_pub_row *r = agc_pub_table(s, t, &rows);
            uint32_t n = rd32(d + 0x20 + 4 * t);
            uint64_t list = rd64(d + 8 * t);
            CHECK(n == rows && (n != 0) == (list != 0) && (r != NULL) == (rows != 0));
            for (size_t i = 1; i < rows; i++) CHECK(r[i].reg > r[i - 1].reg); /* ascending, no duplicates */
            for (size_t i = 0; i < rows; i++) CHECK(r[i].src < AGC_SRC_COUNT && r[i].name && r[i].name[0]);
            if (!n) continue;
            const uint8_t *l = at(list, (size_t)n * 8);
            CHECK(l);
            const uint8_t *table = at(rd64(l), (size_t)n * 8); /* list[0] is the table start (set_pairs) */
            CHECK(table);
            size_t seen = 0;
            for (uint32_t i = 0; i < n; i++) {
                CHECK(rd64(l + i * 8) == rd64(l) + (uint64_t)i * 8); /* one pointer per pair */
                uint32_t reg = rd32(table + i * 8), value = rd32(table + i * 8 + 4);
                size_t k = 0;
                while (k < rows && r[k].reg != reg) k++;
                CHECK(k < rows && r[k].value == value); /* every pair is a row, value untouched */
                seen++;
                if (t == AGC_T_CONTEXT) CHECK(reg < 0x400); /* new_slot's 0x400-entry table */
                if (t == AGC_T_SHADER) {
                    CHECK(nsh < 512);
                    sh_regs[nsh++] = reg;
                }
            }
            CHECK(seen == rows);
            for (uint32_t i = 0; i < n; i++) /* each row once */
                for (uint32_t j = i + 1; j < n; j++) CHECK(rd32(table + i * 8) != rd32(table + j * 8));
        }
        uint32_t nh = rd32(d + 0x38);
        CHECK(rd64(d + 0x38) == nh);
        const uint8_t *h = nh ? at(rd64(d + 0x30), (size_t)nh * 12) : NULL;
        CHECK((nh != 0) == (h != NULL));
        for (uint32_t i = 0; i < nh; i++) {
            CHECK(rd32(h + i * 12 + 8) == 0);
            CHECK((rd32(h + i * 12 + 4) >> 10) == 0); /* table in bits 0-1, pointer index in bits 2-9 */
            for (uint32_t j = i + 1; j < nh; j++) CHECK(rd32(h + i * 12) != rd32(h + j * 12)); /* no duplicate hash */
        }
        hashes_total += nh;
    }
    /* the empty tables of the design: no internal context/uconfig, no fourth table */
    CHECK(rd32(g_img + img.desc[AGC_SET_DEFAULTS2] + 0x2c) == 0 && rd32(g_img + img.desc[AGC_SET_INTERNAL] + 0x2c) == 0);
    CHECK(rd32(g_img + img.desc[AGC_SET_INTERNAL] + 0x20) == 0);

    /* a register belongs to one set only (new_slot concatenates both) */
    qsort(sh_regs, nsh, 4, cmp_u32);
    for (uint32_t i = 1; i < nsh; i++) CHECK(sh_regs[i] != sh_regs[i - 1]);

    /* build_sh_packet: the shader pairs from register 0x201 up, as SET_SH_REG runs, in 0x17f bytes */
    uint32_t n201 = 0, runs = 0, prev = 0;
    for (uint32_t i = 0; i < nsh; i++) {
        if (sh_regs[i] < 0x201) continue;
        if (!n201 || sh_regs[i] != prev + 1) runs++;
        prev = sh_regs[i];
        n201++;
    }
    uint32_t bytes = (n201 <= 1 ? 8 : runs * 8) + n201 * 4;
    CHECK(n201 > 0 && bytes <= 0x17f && (bytes & 3) == 0);

    /* ---- named registers ---- */
    size_t in_image = 0;
    for (int id = 0; id < AGC_N_COUNT; id++) {
        const agc_pub_named *e = agc_pub_named_info((agc_named_id)id);
        CHECK(e && e->id_name && e->origin && e->origin[0] && e->hash);
        CHECK(e->set < AGC_SET_COUNT && e->table < AGC_T_COUNT && e->pairs <= AGC_NAMED_MAX_LIST);
        for (int j = id + 1; j < AGC_N_COUNT; j++) CHECK(agc_pub_named_info((agc_named_id)j)->hash != e->hash);
        if (!e->pairs) { /* no evidence: no register, not in the image, reported as unmapped */
            CHECK(e->evidence == AGC_EV_NONE && !e->hash_in_image && !e->reg_name && img.named[id] == 0);
            CHECK(!agc_pub_hash_mapped(e->hash));
            CHECK(!lookup(g_img + img.desc[e->set], e->hash, 8));
            continue;
        }
        CHECK(e->evidence != AGC_EV_NONE && e->reg_name);
        /* published only when a game shows which hash names the role; an analogy is never published */
        CHECK(e->hash_link == AGC_HL_GAME || e->hash_link == AGC_HL_HLE);
        CHECK(e->hash_in_image == (e->hash_link == AGC_HL_GAME));
        if (e->hash_in_image) CHECK(e->evidence == AGC_EV_GAME || e->evidence == AGC_EV_DERIVED);
        if (!e->hash_in_image) CHECK(agc_pub_hash_note(e->hash)); /* the diagnostic says why */
        /* the copy lib_agc.c keeps: `pairs` consecutive registers starting at the named one */
        CHECK(img.named[id] && img.named[id] + (size_t)e->pairs * 8 <= g_size);
        size_t rows = 0;
        const agc_pub_row *r = agc_pub_table(e->set, e->table, &rows);
        for (uint32_t k = 0; k < e->pairs; k++) {
            CHECK(rd32(g_img + img.named[id] + k * 8) == agc_pub_named_reg(e, k));
            size_t x = 0;
            while (x < rows && r[x].reg != agc_pub_named_reg(e, k)) x++;
            CHECK(x < rows);
            if (k == 0 && !e->list) CHECK(!strcmp(r[x].name, e->reg_name));
        }
        const uint8_t *p = lookup(g_img + img.desc[e->set], e->hash, (size_t)e->pairs * 8);
        if (e->hash_in_image) { /* what a game gets by hash is the same pair */
            CHECK(p == g_img + img.named[id]);
            CHECK(agc_pub_hash_mapped(e->hash));
            CHECK(!lookup(g_img + img.desc[!e->set], e->hash, 8)); /* and only in its own set */
            in_image++;
        } else { /* hash link not shown by a game: the HLE uses the register by id, games do not get it */
            CHECK(!p && !agc_pub_hash_mapped(e->hash));
        }
    }
    CHECK(in_image == hashes_total);

    /* the associations this build stands on (see agc_regdefs_public.c for the evidence of each) */
    static const struct { agc_named_id id; uint32_t hash, reg, pairs; int table, ev; bool published; } k_expect[] = {
        {AGC_N_PGM_STAGE0, 0xc918df3e, 0x20c, 2, AGC_T_SHADER, AGC_EV_GAME, false},
        {AGC_N_PGM_STAGE1, 0xc9e01b31, 0x008, 2, AGC_T_SHADER, AGC_EV_GAME, false},
        {AGC_N_PGM_STAGE2, 0xc9751c9c, 0x0c8, 2, AGC_T_SHADER, AGC_EV_GAME, false},
        {AGC_N_PGM_STAGE3, 0xc92a1ec5, 0x148, 2, AGC_T_SHADER, AGC_EV_SYMMETRY, false},
        {AGC_N_PGM_STAGE6, 0xc97ef77a, 0x088, 2, AGC_T_SHADER, AGC_EV_DERIVED, false},
        {AGC_N_PGM_STAGE7, 0xc927c6b9, 0x108, 2, AGC_T_SHADER, AGC_EV_SYMMETRY, false},
        {AGC_N_PS_INPUT_CNTL_0, 0x48531062, 0x191, 1, AGC_T_CONTEXT, AGC_EV_DERIVED, false},
        {AGC_N_PRIM_CX, 0x5f5a3e7b, 0x29b, 1, AGC_T_CONTEXT, AGC_EV_DERIVED, false},
        {AGC_N_PRIM_UC, 0x9ebfab10, 0x242, 1, AGC_T_UCONFIG, AGC_EV_DERIVED, true},
        {AGC_N_FUSE_RSRC1_GS, 0x5da8bca3, 0x08a, 1, AGC_T_SHADER, AGC_EV_DERIVED, false},
        {AGC_N_FUSE_RSRC1_HS, 0x5ca726d8, 0x10a, 1, AGC_T_SHADER, AGC_EV_SYMMETRY, false},
        {AGC_N_FUSE_RSRC2_GS, 0x57efa0be, 0x08b, 1, AGC_T_SHADER, AGC_EV_DERIVED, false},
        {AGC_N_FUSE_RSRC2_HS, 0x502363d5, 0x10b, 1, AGC_T_SHADER, AGC_EV_SYMMETRY, false},
        {AGC_N_SPI_TMPRING_SIZE, 0x9890d9fa, 0x1ba, 1, AGC_T_CONTEXT, AGC_EV_DERIVED, true},
        {AGC_N_COMPUTE_TMPRING_SIZE, 0xdc484f18, 0x218, 1, AGC_T_SHADER, AGC_EV_DERIVED, true},
        {AGC_N_CB_COLOR0, 0x38e92c91, 0x318, 16, AGC_T_CONTEXT, AGC_EV_DERIVED, true},
        {AGC_N_CB_TARGET_MASK, 0x9e5ad592, 0x08e, 1, AGC_T_CONTEXT, AGC_EV_DERIVED, true},
        {AGC_N_VIEWPORT0, 0x7690af6f, 0x10f, 10, AGC_T_CONTEXT, AGC_EV_DERIVED, true},
        {AGC_N_CB_BLEND0, 0xef550356, 0x1e0, 1, AGC_T_CONTEXT, AGC_EV_DERIVED, true},
        {AGC_N_CB_BLEND0_FIRST, 0xa6d12629, 0x1e0, 1, AGC_T_CONTEXT, AGC_EV_DERIVED, true},
        {AGC_N_CB_COLOR_CONTROL, 0xe24f806d, 0x202, 1, AGC_T_CONTEXT, AGC_EV_DERIVED, true},
        {AGC_N_SAMPLE_LOCS, 0x569f7444, 0x2fe, 1, AGC_T_CONTEXT, AGC_EV_DERIVED, true},
    };
    size_t published = 0;
    for (size_t i = 0; i < sizeof(k_expect) / sizeof(k_expect[0]); i++) {
        const agc_pub_named *e = agc_pub_named_info(k_expect[i].id);
        CHECK(e->hash == k_expect[i].hash && e->reg == k_expect[i].reg && e->pairs == k_expect[i].pairs);
        CHECK(e->table == k_expect[i].table && e->set == AGC_SET_DEFAULTS2 && e->evidence == k_expect[i].ev);
        CHECK(e->hash_in_image == k_expect[i].published);
        /* the HLE's copy, by id, whether or not the hash is published */
        CHECK(rd32(g_img + img.named[k_expect[i].id]) == k_expect[i].reg);
        if (e->pairs == 2) CHECK(rd32(g_img + img.named[k_expect[i].id] + 8) == k_expect[i].reg + 1); /* LO then HI */
        const uint8_t *p = lookup(g_img + img.desc[AGC_SET_DEFAULTS2], e->hash, (size_t)e->pairs * 8);
        CHECK((p != NULL) == k_expect[i].published);
        if (p) CHECK(rd32(p) == k_expect[i].reg);
        published += k_expect[i].published;
    }
    CHECK(in_image == published && published == 10);
    /* the ids lib_agc.c indexes its own table with come first */
    CHECK(AGC_N_SPI_TMPRING_SIZE == AGC_N_HLE_COUNT && AGC_N_COMPUTE_TMPRING_SIZE < AGC_N_COUNT && AGC_N_COUNT <= 64);
    /* PA_CL_VRS_CNTL, which new_slot writes in PS5 Pro mode: a gfx10.3-only register with no CLEAR_STATE value */
    {
        size_t rows = 0;
        const agc_pub_row *r = agc_pub_table(AGC_SET_DEFAULTS2, AGC_T_CONTEXT, &rows);
        size_t x = 0;
        while (x < rows && r[x].reg != 0x212) x++;
        CHECK(x < rows && r[x].src == AGC_SRC_WRITTEN_LATER && r[x].value == 0 && !strcmp(r[x].name, "PA_CL_VRS_CNTL"));
    }
    /* a row is a Mesa preamble constant only when it does not depend on the chip: the compute unit
     * enables of the pixel and geometry stages and the per-engine masks are assumptions */
    {
        size_t rows = 0;
        const agc_pub_row *r = agc_pub_table(AGC_SET_INTERNAL, AGC_T_SHADER, &rows);
        static const uint16_t k_assumed[] = {0x001, 0x007, 0x081, 0x087, 0x216, 0x217, 0x219, 0x21a};
        for (size_t i = 0; i < sizeof(k_assumed) / sizeof(k_assumed[0]); i++) {
            size_t x = 0;
            while (x < rows && r[x].reg != k_assumed[i]) x++;
            CHECK(x < rows && r[x].src == AGC_SRC_MESA_DERIVED);
        }
    }
    /* the interpolant mapping writes 32 registers from the first input control: all are defaults */
    {
        size_t rows = 0;
        const agc_pub_row *r = agc_pub_table(AGC_SET_DEFAULTS2, AGC_T_CONTEXT, &rows);
        uint32_t found = 0;
        for (size_t i = 0; i < rows; i++)
            if (r[i].reg >= 0x191 && r[i].reg < 0x191 + 32) found++;
        CHECK(found == 32);
    }

    /* ---- DB_EQAA variant: only that value differs ---- */
    {
        uint8_t *b = (uint8_t *)malloc(g_size);
        agc_pub_image img2;
        CHECK(b && agc_pub_image_build(b, g_size, k_base, true, &img2));
        CHECK(!memcmp(&img, &img2, sizeof(img)));
        size_t diff = 0, where = 0;
        for (size_t i = 0; i < g_size; i++)
            if (b[i] != g_img[i]) diff++, where = i;
        CHECK(diff == 1);
        size_t pair = where & ~(size_t)7;
        CHECK(rd32(b + pair) == 0x201 && rd32(b + pair + 4) == (rd32(g_img + pair + 4) | 0x10000));
        free(b);
    }

    /* ---- internal shaders: what sceAgcCreateShader checks ---- */
    for (unsigned i = 0; i < AGC_PUB_SHADERS; i++) {
        const uint8_t *h = g_img + img.shader_hdr[i];
        CHECK(img.shader_hdr[i] + AGC_SHH_SIZE <= g_size);
        CHECK(rd32(h + AGC_SHH_MAGIC) == 0x34333231 && rd32(h + AGC_SHH_VERSION) == 0x18);
        CHECK(rd64(h + AGC_SHH_CODE) == 0);                  /* not created yet */
        CHECK(!(rd32(h + AGC_SHH_TYPE) & 0x80000000u));      /* no PA debug console needed */
        uint32_t type = rd32(h + AGC_SHH_TYPE);
        CHECK(type != 10 && type != 12 && type != 13 && type != 15); /* never refused for the chip */
        CHECK(h[AGC_SHH_STAGE] == 0 && h[AGC_SHH_NREGS] == 2);
        /* the other self-relative offsets are empty; the register list follows the header */
        static const size_t k_rel[] = {0x08, 0x18, 0x28, 0x30, 0x38};
        for (size_t k = 0; k < sizeof(k_rel) / sizeof(k_rel[0]); k++) CHECK(rd64(h + k_rel[k]) == 0);
        uint64_t regs = k_base + img.shader_hdr[i] + AGC_SHH_REGS + rd64(h + AGC_SHH_REGS);
        const uint8_t *r = at(regs, 16);
        CHECK(r);
        /* the stage's program address pair, found by the register sceAgcInit cached */
        const agc_pub_named *pgm = agc_pub_named_info(AGC_N_PGM_STAGE0);
        CHECK(rd32(r) == pgm->reg && rd32(r + 4) == 0 && rd32(r + 8) == pgm->reg + 1u && rd32(r + 12) == 0);
        /* code: 256-byte aligned guest address, one S_ENDPGM */
        CHECK(((k_base + img.shader_code[i]) & 0xff) == 0 && img.shader_code[i] + 0x100 <= g_size);
        CHECK(rd32(h + AGC_SHH_CODE_SIZE) == 4 && rd32(g_img + img.shader_code[i]) == 0xbf810000u);
        for (unsigned j = 0; j < i; j++) CHECK(img.shader_code[j] != img.shader_code[i]);
        CHECK(agc_pub_shader_note(i) && agc_pub_shader_note(i)[0] != '?');
    }
    /* SOPP (ISA 13.1.5): bits 31:23 = 0b101111111, opcode in 22:16, S_ENDPGM = 1 */
    CHECK((AGC_RDNA2_S_ENDPGM >> 23) == 0x17f && ((AGC_RDNA2_S_ENDPGM >> 16) & 0x7f) == 1 &&
          (AGC_RDNA2_S_ENDPGM & 0xffff) == 0);

    /* ---- diagnostics: the hashes KAGE asks for ---- */
    size_t ng = 0;
    const agc_pub_game_hash *g = agc_pub_game_hashes(&ng);
    CHECK(g && ng == 160);
    size_t d2 = 0, used = 0, mapped = 0, mapped_used = 0;
    for (size_t i = 0; i < ng; i++) {
        CHECK(g[i].hash && g[i].bytes >= 8 && (g[i].bytes & 7) == 0 && g[i].set < AGC_SET_COUNT && g[i].lookup_va);
        CHECK((g[i].uses != 0) == (g[i].use_va != 0));
        for (size_t j = i + 1; j < ng; j++) CHECK(g[j].hash != g[i].hash);
        d2 += g[i].set == AGC_SET_DEFAULTS2;
        used += g[i].uses != 0;
        const uint8_t *p = lookup(g_img + img.desc[g[i].set], g[i].hash, g[i].bytes);
        CHECK((p != NULL) == agc_pub_hash_mapped(g[i].hash)); /* the diagnostic says what the image does */
        if (p) CHECK(!agc_pub_hash_note(g[i].hash));
        if (!p) continue;
        mapped++;
        mapped_used += g[i].uses != 0;
        /* published = game code is seen using the copy: KAGE's (counted here), or for 0xa6d12629 Little
         * Nightmares' (the entry's origin gives the addresses) */
        CHECK(g[i].uses != 0 || g[i].hash == 0xa6d12629);
        /* the game copies exactly the pairs the entry has */
        int id = 0;
        while (id < AGC_N_COUNT && agc_pub_named_info((agc_named_id)id)->hash != g[i].hash) id++;
        CHECK(id < AGC_N_COUNT && agc_pub_named_info((agc_named_id)id)->pairs * 8u == g[i].bytes);
        CHECK(agc_pub_named_info((agc_named_id)id)->set == g[i].set);
    }
    CHECK(d2 == 135 && used == 45);
    const agc_pub_game_hash *un[160];
    size_t n_un = agc_pub_unmapped(un, 160, false), n_un_used = agc_pub_unmapped(NULL, 0, true);
    CHECK(n_un == ng - mapped && n_un_used == used - mapped_used);
    for (size_t i = 0; i < n_un; i++) CHECK(!agc_pub_hash_mapped(un[i]->hash));
    CHECK(mapped == 10 && n_un == 150 && n_un_used == 36);
    /* candidates are notes only: the hash with the most readers stays unanswered until its proof */
    CHECK(!agc_pub_hash_mapped(0xb2609506) && agc_pub_hash_note(0xb2609506));
    CHECK(!agc_pub_hash_mapped(0x367d63cf) && agc_pub_hash_note(0x367d63cf));
    CHECK(agc_pub_hash_mapped(0xe24f806d) && !agc_pub_hash_note(0xe24f806d)); /* proven by Little Nightmares */
    CHECK(!agc_pub_hash_note(0x12345678));
    /* every hash the HLE's own named registers use is one the game asks for too */
    for (int id = 0; id < AGC_N_COUNT; id++) {
        size_t k = 0;
        while (k < ng && g[k].hash != agc_pub_named_info((agc_named_id)id)->hash) k++;
        CHECK(k < ng);
    }
    for (int s = 0; s < AGC_SRC_COUNT; s++) CHECK(agc_pub_src_text((agc_pub_src)s)[0] != '?');

    printf("agc public register defaults: ok (%zu bytes; %zu of %zu game hashes answered, %zu unanswered of which "
           "%zu are read by game code)\n",
           g_size, mapped, ng, n_un, n_un_used);
    free(g_img);
    return 0;
}
