/* SPDX-License-Identifier: GPL-2.0-or-later */
/* libSceAgc register defaults built from public sources only (no console library data).
 *
 * The default build of lib_agc.c takes everything it used to take from the console's libSceAgc.sprx
 * from here: the {register, value} default tables, the registers the library patches later (by a
 * symbolic id, not by a module address), the in-guest image games walk by name hash, and the
 * library's internal shaders. Every value and every name hash -> register association carries its
 * origin; a hash with no evidenced register is NOT given one, and a hash whose use is not shown in
 * a game binary is not published in the image: both are listed by the diagnostic functions below.
 * See docs/agc-registradores-publicos.md.
 *
 * This file depends on nothing of the emulator, so a unit test links it alone. */
#ifndef PS5C_HLE_AGC_REGDEFS_PUBLIC_H
#define PS5C_HLE_AGC_REGDEFS_PUBLIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Where a default value comes from */
typedef enum agc_pub_src {
    AGC_SRC_CLEAR_STATE,   /* Linux amdgpu clearstate_gfx10.h: what CLEAR_STATE loads (MIT/X11, AMD) */
    AGC_SRC_MESA_PREAMBLE, /* Mesa src/amd/common/ac_cmdbuf.c gfx10 preamble state (MIT): a constant there */
    AGC_SRC_MESA_DERIVED,  /* Mesa's formula with inputs the console does not publish (compute unit and
                              shader engine counts, late allocation): an assumption, said on the row */
    AGC_SRC_WRITTEN_LATER, /* register number from gc_10_3_0_offset.h (MIT/X11, AMD); value 0, because the
                              shader, the draw or the library itself writes it before it is used */
    AGC_SRC_MESA_DEFAULT,  /* a context register CLEAR_STATE leaves inert (0: color off, no viewport
                              transform...): what Mesa (radeonsi / radv, MIT) programs at init or for a
                              neutral pipeline; tools/agc_public/mesa_defaults.csv cites file and line */
    AGC_SRC_COUNT
} agc_pub_src;

/* Short description, URL and license of a source */
const char *agc_pub_src_text(agc_pub_src src);

typedef struct agc_pub_row {
    uint16_t reg; /* dword offset in its register space (context 0xA000, shader 0x2C00, uconfig 0xC000) */
    uint8_t src;  /* agc_pub_src */
    uint32_t value;
    const char *name; /* public register name (gc_10_3_0_offset.h) */
} agc_pub_row;

/* The two sets sceAgcGetRegisterDefaults2 and sceAgcGetRegisterDefaults2Internal hand out */
enum { AGC_SET_DEFAULTS2, AGC_SET_INTERNAL, AGC_SET_COUNT };
/* The four pair tables of a set */
enum { AGC_T_CONTEXT, AGC_T_SHADER, AGC_T_UCONFIG, AGC_T_EXTRA, AGC_T_COUNT };

/* The rows of a table, in ascending register order (the image may order them otherwise) */
const agc_pub_row *agc_pub_table(int set, int table, size_t *count);

/* Registers the library looks up by name. The ids replace the console module addresses lib_agc.c
 * used to index its cache with. */
typedef enum agc_named_id {
    /* program address (LO, HI) of a shader stage, the pair sceAgcCreateShader relocates */
    AGC_N_PGM_STAGE0, /* compute */
    AGC_N_PGM_STAGE1, /* pixel */
    AGC_N_PGM_STAGE2, /* vertex / fused geometry (primitive shader) */
    AGC_N_PGM_STAGE3, /* fused hull */
    AGC_N_PGM_STAGE6, /* second half of a geometry pipeline */
    AGC_N_PGM_STAGE7, /* second half of a tessellation pipeline */
    AGC_N_PS_INPUT_CNTL_0, /* first of the 32 pixel shader input controls */
    AGC_N_PRIM_CX,         /* CxPrimState: geometry output primitive type */
    AGC_N_PRIM_UC,         /* UcPrimState: primitive type */
    AGC_N_UC_TAIL,         /* first of the eight uconfig pairs a queue reset keeps apart */
    AGC_N_FUSE_RSRC1_GS,   /* sceAgcFuseShaderHalves: the resource registers merged from both halves */
    AGC_N_FUSE_RSRC1_HS,
    AGC_N_FUSE_RSRC2_GS,
    AGC_N_FUSE_RSRC2_HS,
    AGC_N_FUSE_USERDATA_HS, /* the twice-listed register of a tessellation half */
    AGC_N_GS_WAVE_LIMIT_A,  /* sceAgcGetGsOversubscription: the two registers it answers ... */
    AGC_N_GS_WAVE_LIMIT_B,
    AGC_N_GS_REG_SIZE, /* ... and the shader registers it reads */
    AGC_N_GS_REG_COUNT,
    AGC_N_GS_REG_MODE,
    AGC_N_GS_REG_WAVES,
    AGC_N_GS_REG_LDS,
    AGC_N_MEMSET_TAIL_0, /* sceAgcCbMemsetExclusive: the two registers written after its dispatch */
    AGC_N_MEMSET_TAIL_1,
    AGC_N_HLE_COUNT, /* ids below this one are the registers lib_agc.c itself asks for */
    /* not used by the HLE: registers only games look up, kept here so the image answers them */
    AGC_N_SPI_TMPRING_SIZE = AGC_N_HLE_COUNT,
    AGC_N_COMPUTE_TMPRING_SIZE,
    AGC_N_CB_COLOR0, /* the 16 registers of color target 0 */
    AGC_N_CB_TARGET_MASK,
    AGC_N_VIEWPORT0,     /* the 10 registers of viewport 0 */
    AGC_N_CB_BLEND0,
    AGC_N_CB_BLEND0_FIRST, /* CB_BLEND0_CONTROL again: target 0 of a game's eight-target block */
    AGC_N_CB_COLOR_CONTROL,
    AGC_N_SAMPLE_LOCS,     /* the first of the 16 sample location registers */
    AGC_N_COUNT
} agc_named_id;

/* pairs the HLE keeps a copy of per id; an image entry may hold up to AGC_NAMED_MAX_LIST pairs */
enum { AGC_NAMED_MAX_PAIRS = 2, AGC_NAMED_MAX_LIST = 16 };

/* How sure the role -> register association is (which register the HLE uses for the id) */
typedef enum agc_pub_evidence {
    AGC_EV_NONE,    /* no evidence: the entry has no register */
    AGC_EV_GAME,    /* read in a game binary (shader headers) */
    AGC_EV_DERIVED, /* follows from what is done with the pair and the public field layout */
    AGC_EV_SYMMETRY /* by analogy with an evidenced sibling only: the HLE uses it and says so the
                       first time it fails to find the register in a shader */
} agc_pub_evidence;

/* Where the name hash -> role association comes from (which hash names the id). Only a link shown
 * in a game binary is published in the image games walk. */
typedef enum agc_pub_hash_link {
    AGC_HL_GAME, /* game code looks the hash up and uses the copy for this purpose (address in `origin`) */
    AGC_HL_HLE   /* inherited from lib_agc.c's earlier lookup table, i.e. from the study of the console
                    library, and not shown by any game: the HLE keeps using the id, the image does not
                    carry the hash, and the diagnostic lists it */
} agc_pub_hash_link;

typedef struct agc_pub_named {
    const char *id_name;  /* "AGC_N_..." */
    uint8_t set, table;   /* where the pair lives (AGC_SET_*, AGC_T_*) */
    uint8_t pairs;        /* registers (consecutive unless `list`), 0 when there is no evidenced register */
    uint8_t evidence;     /* agc_pub_evidence */
    uint8_t hash_link;    /* agc_pub_hash_link */
    uint16_t reg;         /* first register */
    uint32_t hash;        /* the name hash games look it up by, as lib_agc.c's lookup used it */
    bool hash_in_image;   /* the hash table of the image carries it: a register and an AGC_HL_GAME link */
    const char *reg_name; /* public name, NULL when none */
    const char *origin;   /* why this register */
    const uint16_t *list; /* the `pairs` registers in order when they are not consecutive, else NULL */
} agc_pub_named;

/* register k of a named entry */
static inline uint32_t agc_pub_named_reg(const agc_pub_named *e, uint32_t k) {
    return e->list ? e->list[k] : e->reg + k;
}

const agc_pub_named *agc_pub_named_info(agc_named_id id);

/* ---- The in-guest image ----
 * One block holding both sets and the internal shaders, written for a guest base address:
 *   descriptor (0x40 bytes): u64 lists[4] at 0x00, u32 pair counts[4] at 0x20, u64 hash table at
 *     0x30, u64 hash count at 0x38;
 *   lists[k]: one pointer per pair of table k, lists[k][0] being the table start (0 when empty);
 *   tables: {u32 reg, u32 value};
 *   hash entries (12 bytes): {u32 hash, u32 info = table | pointer index << 2, u32 0}. Games read
 *     hash and info only (KAGE's lookup at eboot 0x3aa010); what the console keeps in the third
 *     dword is not known, so it is 0.
 * The pairs of named registers come first in their table, so their pointer index fits the 8 bits
 * games extract. */
enum { AGC_PUB_SHADERS = 8, AGC_PUB_SHADER_FILL = 7 /* the one sceAgcCbMemsetExclusive would run */ };

typedef struct agc_pub_image {
    uint32_t size;                        /* bytes used */
    uint32_t desc[AGC_SET_COUNT];         /* offsets of the two descriptors */
    uint32_t named[AGC_N_COUNT];          /* offset of each named register's first pair, 0 when absent */
    uint32_t shader_hdr[AGC_PUB_SHADERS]; /* offsets of the shader headers ... */
    uint32_t shader_code[AGC_PUB_SHADERS]; /* ... and of their code (base + offset is 256-byte aligned) */
} agc_pub_image;

/* Bytes agc_pub_image_build needs; 0 when the tables are inconsistent (a named register without its
 * row, or one whose pointer index does not fit the 8 bits games read).
 * Neither function is reentrant (they share a work area): callers serialize them. */
size_t agc_pub_image_size(void);
/* `eqaa_high_quality`: queue types 11 and above get DB_EQAA.HIGH_QUALITY_INTERSECTIONS set.
 * `base` must be a multiple of 0x100. False when `size` is too small or the tables are inconsistent. */
bool agc_pub_image_build(uint8_t *dst, size_t size, uint64_t base, bool eqaa_high_quality, agc_pub_image *out);

/* ---- Internal shaders ----
 * Shader header fields sceAgcCreateShader checks (lib_agc.c): */
enum {
    AGC_SHH_MAGIC = 0x00, AGC_SHH_VERSION = 0x04, AGC_SHH_CODE = 0x10, AGC_SHH_REGS = 0x20,
    AGC_SHH_CODE_SIZE = 0x44, AGC_SHH_TYPE = 0x4c, AGC_SHH_STAGE = 0x5a, AGC_SHH_NREGS = 0x5c,
    AGC_SHH_SIZE = 0x60
};
#define AGC_SHADER_MAGIC 0x34333231u
#define AGC_SHADER_VERSION 0x18u
/* S_ENDPGM: SOPP format, bits 31:23 = 0b101111111, opcode 1 in bits 22:16, SIMM16 0
 * (AMD "RDNA 2 Instruction Set Architecture" reference guide, section 13.1.5 "SOPP", tables 71/72) */
#define AGC_RDNA2_S_ENDPGM 0xbf810000u

/* What slot `i` (0..7) is for and what it would have to do if a consumer appeared */
const char *agc_pub_shader_note(unsigned i);

/* ---- Diagnostics: name hashes games use ----
 * The 160 hashes KAGE (PPSA20450, eboot.bin) looks up in the two sets at start. */
typedef struct agc_pub_game_hash {
    uint32_t hash;
    uint32_t lookup_va; /* eboot address of the lookup */
    uint32_t use_va;    /* one place game code reads the copy, 0 when only the lookup touches it */
    uint8_t set;        /* AGC_SET_* it is asked from */
    uint8_t bytes;      /* bytes copied (pairs * 8) */
    uint8_t uses;       /* places game code reads the copy (capped at 255) */
} agc_pub_game_hash;

const agc_pub_game_hash *agc_pub_game_hashes(size_t *count);
/* True when the image answers this hash */
bool agc_pub_hash_mapped(uint32_t hash);
/* Why the image does not answer a hash, when more is known than "nothing": the HLE has a register
 * for its role but the hash link is not shown by a game, or there is a candidate register that still
 * lacks its proof. NULL otherwise (and for answered hashes). Candidates are notes, never values. */
const char *agc_pub_hash_note(uint32_t hash);
/* The game hashes the image does not answer; `used_only`: only those game code reads. Returns how
 * many there are and stores up to `max` of them. */
size_t agc_pub_unmapped(const agc_pub_game_hash **out, size_t max, bool used_only);

#endif
