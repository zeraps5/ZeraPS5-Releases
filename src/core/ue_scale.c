/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "core/ue_scale.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/log.h"
#include "base/sha1.h"
#include "core/settings.h"
#include "pal/pal.h"
#include "pal/pal_exfat.h"

#define PAK_MAGIC 0x5A6F12E1u
#define PAK_FOOTER_V10 221u /* key GUID, encrypted flag, magic, version, index offset/size/hash, 5 x 32 names */
#define PAK_ENTRY_HEADER 53u /* offset, sizes, compression, hash, flags, block size (uncompressed) */
#define GEN_DIR "zeraps5-escala"
#define GEN_PAK "zz_zeraps5_escala_P.pak"
/* the IoStore container beside it: Unreal 5 mounts no pak without a .utoc of the same name */
#define GEN_UTOC "zz_zeraps5_escala_P.utoc"
#define GEN_UCAS "zz_zeraps5_escala_P.ucas"

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t rd64(const uint8_t *p) { return rd32(p) | (uint64_t)rd32(p + 4) << 32; }

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static bool ends_with_ci(const char *s, const char *suffix) {
    size_t a = strlen(s), b = strlen(suffix);
    if (b > a) return false;
    for (size_t i = 0; i < b; i++)
        if (lower((unsigned char)s[a - b + i]) != lower((unsigned char)suffix[i])) return false;
    return true;
}
static bool contains_ci(const char *s, size_t n, const char *needle) {
    size_t m = strlen(needle);
    for (size_t i = 0; i + m <= n; i++) {
        size_t k = 0;
        while (k < m && lower((unsigned char)s[i + k]) == lower((unsigned char)needle[k])) k++;
        if (k == m) return true;
    }
    return false;
}

/* ---- Reading the game's pak (versions 10 and 11: path hash and full directory indexes) ---- */

typedef struct cursor {
    const uint8_t *p;
    size_t n, at;
    bool bad;
} cursor;

static uint32_t c32(cursor *c) {
    if (c->bad || c->n - c->at < 4) { c->bad = true; return 0; }
    uint32_t v = rd32(c->p + c->at);
    c->at += 4;
    return v;
}
static uint64_t c64(cursor *c) {
    if (c->bad || c->n - c->at < 8) { c->bad = true; return 0; }
    uint64_t v = rd64(c->p + c->at);
    c->at += 8;
    return v;
}
static void cskip(cursor *c, size_t n) {
    if (c->bad || c->n - c->at < n) c->bad = true;
    else c->at += n;
}
/* FString: a length with its terminator; negative for UTF-16 (kept as ASCII, others '?') */
static void cstr(cursor *c, char *out, size_t cap) {
    int32_t len = (int32_t)c32(c);
    size_t w = 0;
    if (len < 0) {
        size_t chars = (size_t)-(int64_t)len;
        if (c->bad || chars > (c->n - c->at) / 2) { c->bad = true; chars = 0; }
        for (size_t i = 0; i < chars; i++) {
            uint16_t u = (uint16_t)(c->p[c->at + 2 * i] | c->p[c->at + 2 * i + 1] << 8);
            if (u && w + 1 < cap) out[w++] = u < 128 ? (char)u : '?';
        }
        if (!c->bad) c->at += chars * 2;
    } else if (len > 0) {
        if (c->bad || (size_t)len > c->n - c->at) { c->bad = true; len = 0; }
        for (int32_t i = 0; i < len; i++)
            if (c->p[c->at + i] && w + 1 < cap) out[w++] = (char)c->p[c->at + i];
        if (!c->bad) c->at += (size_t)len;
    }
    out[w] = 0;
}

/* A pak on the host or inside a game image (.pkg / exFAT: /app0 is virtual there) */
typedef struct pak_file {
    pal_file *host;
    exfat_file *image;
} pak_file;

static bool pak_open(const char *path, pak_file *f) {
    *f = (pak_file){NULL, NULL};
    if (exfat_path(path)) return exfat_open(path, PAL_FILE_READ, &f->image) == PS5C_OK;
    return pal_file_open(path, PAL_FILE_READ, &f->host) == PS5C_OK;
}
static bool pak_size(pak_file *f, uint64_t *size) {
    if (f->image) { *size = exfat_size(f->image); return true; }
    return pal_file_size(f->host, size) == PS5C_OK;
}
static void pak_close(pak_file *f) {
    if (f->image) exfat_close(f->image);
    if (f->host) pal_file_close(f->host);
}
static ps5c_err list_dir(const char *path, pal_dir_fn fn, void *user) {
    return exfat_path(path) ? exfat_list(path, fn, user) : pal_dir_list(path, fn, user);
}

static bool read_at(pak_file *f, uint64_t offset, uint64_t size, uint8_t **out) {
    *out = (uint8_t *)malloc(size ? size : 1);
    uint64_t got = 0;
    ps5c_err e = !*out ? PS5C_ERR_NOMEM
               : f->image ? exfat_read(f->image, *out, size, offset, &got) : pal_file_pread(f->host, *out, size, offset, &got);
    if (e == PS5C_OK && got == size) return true;
    free(*out);
    *out = NULL;
    return false;
}

static bool is_profile(const char *path) {
    return strncmp(path, "Engine/", 7) && (ends_with_ci(path, "/Config/PS5/PS5DeviceProfiles.ini") ||
                                           ends_with_ci(path, "/Platforms/PS5/Config/PS5DeviceProfiles.ini"));
}

/* The PS5 device profile of the game's project in one pak: its path and contents. Without
 * one, *project gets the project's folder (a top folder with a Config/ beside Engine/) and
 * *platforms whether the engine keeps its PS5 config in Platforms/PS5/Config. */
static bool pak_profile(const char *pak, char *name, size_t name_cap, uint8_t **data, size_t *size,
                        char *project, size_t project_cap, bool *platforms) {
    pak_file pak_handle, *f = &pak_handle;
    if (!pak_open(pak, f)) return false;
    bool ok = false;
    uint64_t total = 0;
    uint8_t *foot = NULL, *index = NULL, *fdi = NULL;
    if (!pak_size(f, &total) || total < PAK_FOOTER_V10 ||
        !read_at(f, total - PAK_FOOTER_V10, PAK_FOOTER_V10, &foot))
        goto done;
    uint32_t version = rd32(foot + 21);
    uint64_t ioff = rd64(foot + 25), isize = rd64(foot + 33);
    if (rd32(foot + 17) != PAK_MAGIC || version < 10 || version > 12 /* 12: UTF-8 names, same layout */ || foot[16] /* encrypted index */ ||
        isize > (64u << 20) || ioff > total || isize > total - ioff || !read_at(f, ioff, isize, &index))
        goto done;
    cursor c = {index, (size_t)isize, 0, false};
    char text[1024];
    cstr(&c, text, sizeof(text)); /* mount point */
    c32(&c);                      /* entries */
    c64(&c);                      /* path hash seed */
    if (c32(&c)) cskip(&c, 8 + 8 + 20);
    if (!c32(&c)) goto done; /* no full directory index */
    uint64_t foff = c64(&c), fsize = c64(&c);
    cskip(&c, 20);
    uint32_t enc_size = c32(&c);
    if (c.bad || enc_size > c.n - c.at) goto done;
    const uint8_t *enc = index + c.at;
    if (fsize > (64u << 20) || foff > total || fsize > total - foff || !read_at(f, foff, fsize, &fdi)) goto done;
    cursor d = {fdi, (size_t)fsize, 0, false};
    int64_t found = -1;
    char dir[512], file[512];
    for (uint32_t dirs = c32(&d), i = 0; !d.bad && found < 0 && i < dirs; i++) {
        cstr(&d, dir, sizeof(dir));
        size_t top = strcspn(dir, "/");
        if (!project[0] && dir[top] == '/' && top < project_cap && !strncmp(dir + top, "/Config/", 9) &&
            strncmp(dir, "Engine/", 7) && strncmp(dir, "../", 3))
            snprintf(project, project_cap, "%.*s", (int)top, dir);
        if (!strcmp(dir, "Engine/Platforms/PS5/Config/")) *platforms = true;
        for (uint32_t files = c32(&d), k = 0; !d.bad && k < files; k++) {
            cstr(&d, file, sizeof(file));
            int32_t e = (int32_t)c32(&d);
            snprintf(text, sizeof(text), "%s%s", dir, file);
            if (found < 0 && e >= 0 && is_profile(text)) {
                found = e;
                snprintf(name, name_cap, "%.500s", text);
            }
        }
    }
    if (found < 0 || (size_t)found + 4 > enc_size) goto done;
    /* encoded entry: flags word, [block size], offset, uncompressed size (32 or 64 bits) */
    cursor e = {enc, enc_size, (size_t)found, false};
    uint32_t v = c32(&e);
    if ((v & 0x3F) == 0x3F) c32(&e);
    uint64_t offset = (v >> 31) & 1 ? c32(&e) : c64(&e);
    uint64_t usize = (v >> 30) & 1 ? c32(&e) : c64(&e);
    bool compressed = (v >> 23) & 0x3F, encrypted = (v >> 22) & 1;
    if (e.bad || compressed || encrypted || usize > (1u << 20) || offset > total || usize + PAK_ENTRY_HEADER > total - offset)
        goto done;
    ok = read_at(f, offset + PAK_ENTRY_HEADER, usize, data);
    *size = (size_t)usize;
done:
    free(foot);
    free(index);
    free(fdi);
    pak_close(f);
    return ok;
}

/* ---- The replacement profile ---- */

size_t ue_scale_profile(const char *in, size_t n, int percent, int back_height, char *out, size_t cap) {
    /* the scene's own percentages only: r.RayTracing.Reflections.ScreenPercentage and the like stay
     * (Commandos Origins) */
    static const char *const dropped[] = {"=r.screenpercentage=", "secondaryscreenpercentage", "dynamicres.operationmode",
                                          "fsr.quality", "qualitymode"};
    size_t w = 0;
    bool profile = false;
    for (size_t at = 0; at < n;) {
        size_t end = at;
        while (end < n && in[end] != '\n') end++;
        size_t len = end - at, line_end = end < n ? end + 1 : end;
        const char *line = in + at;
        size_t s = 0;
        if (at == 0 && len >= 3 && !memcmp(line, "\xEF\xBB\xBF", 3)) s = 3; /* UTF-8 BOM before the first header */
        while (s < len && (line[s] == ' ' || line[s] == '\t')) s++;
        bool keep = true;
        bool setres = false;
        if (s < len && line[s] == '[') {
            profile = contains_ci(line, len, " DeviceProfile]");
        } else if (profile && back_height) {
            keep = !contains_ci(line, len, "ps5.defaultbackbufferwidth") && !contains_ci(line, len, "ps5.defaultbackbufferheight");
            /* a fixed r.SetRes (Adorable Adventures: 3840x2160f) resizes the viewport over it */
            if (keep && contains_ci(line, len, "r.setres=")) keep = false, setres = true;
        }
        if (s < len && line[s] != '[' && profile && percent > 0) {
            for (size_t i = 0; i < sizeof(dropped) / sizeof(dropped[0]) && keep; i++)
                keep = !contains_ci(line, len, dropped[i]);
        }
        if (keep) {
            if (w + (line_end - at) >= cap) return 0;
            memcpy(out + w, line, line_end - at);
            w += line_end - at;
        }
        if (setres) {
            int k = snprintf(out + w, cap - w, "+CVars=r.SetRes=%dx%df\r\n", back_height * 16 / 9, back_height);
            if (k < 0 || (size_t)k >= cap - w) return 0;
            w += (size_t)k;
        }
        if (s < len && line[s] == '[' && profile) {
            if (end == n) { /* a header on the last line */
                if (w + 2 >= cap) return 0;
                out[w++] = '\r', out[w++] = '\n';
            }
            int k = 0;
            if (percent > 0)
                k = snprintf(out + w, cap - w, "+CVars=r.DynamicRes.OperationMode=0\r\n+CVars=r.ScreenPercentage=%d\r\n", percent);
            if (k < 0 || (size_t)k >= cap - w) return 0;
            w += (size_t)k;
            if (back_height) {
                k = snprintf(out + w, cap - w, "+CVars=PS5.DefaultBackBufferWidth=%d\r\n+CVars=PS5.DefaultBackBufferHeight=%d\r\n",
                             back_height * 16 / 9, back_height);
                if (k < 0 || (size_t)k >= cap - w) return 0;
                w += (size_t)k;
            }
        }
        at = line_end;
    }
    if (w >= cap) return 0;
    out[w] = 0;
    return w;
}

/* ---- The resolution the game saved ---- */

size_t ue_scale_settings(const char *in, size_t n, int width, int height, char *out, size_t cap) {
    static const char *const keys[] = {"ResolutionSizeX", "LastUserConfirmedResolutionSizeX", "DesiredScreenWidth",
                                       "LastUserConfirmedDesiredScreenWidth", "ResolutionSizeY",
                                       "LastUserConfirmedResolutionSizeY", "DesiredScreenHeight",
                                       "LastUserConfirmedDesiredScreenHeight"};
    size_t w = 0;
    bool section = false;
    for (size_t at = 0; at < n;) {
        size_t end = at;
        while (end < n && in[end] != '\n') end++;
        size_t len = end - at, line_end = end < n ? end + 1 : end;
        const char *line = in + at;
        if (len && line[0] == '[') section = contains_ci(line, len, "GameUserSettings]");
        int value = -1, is_x = 0;
        size_t key_len = 0;
        for (size_t k = 0; section && k < sizeof(keys) / sizeof(keys[0]) && value < 0; k++) {
            size_t kl = strlen(keys[k]);
            if (len <= kl || strncmp(line, keys[k], kl) || line[kl] != '=') continue;
            size_t d = kl + 1;
            int v = 0;
            while (d < len && line[d] >= '0' && line[d] <= '9' && v < 100000) v = v * 10 + (line[d++] - '0');
            if (d == kl + 1 || (d < len && !(d + 1 == len && line[d] == '\r'))) continue; /* not a plain number */
            value = v, key_len = kl, is_x = k < 4;
        }
        /* only the two sizes the engine writes on its own: a size the player picked elsewhere stays */
        bool ours = is_x ? value == 3840 || value == 1920 : value == 2160 || value == 1080;
        if (value >= 0 && ours) {
            bool cr = line[len - 1] == '\r';
            int k = snprintf(out + w, cap - w, "%.*s=%d%s%s", (int)key_len, line, is_x ? width : height, cr ? "\r" : "",
                             end < n ? "\n" : "");
            if (k < 0 || (size_t)k >= cap - w) return 0;
            w += (size_t)k;
        } else {
            if (w + (line_end - at) >= cap) return 0;
            memcpy(out + w, line, line_end - at);
            w += line_end - at;
        }
        at = line_end;
    }
    if (w >= cap) return 0;
    out[w] = 0;
    return w;
}

/* ---- Writing the mod pak (version 7: legacy index, no compression names) ---- */

typedef struct out_buf {
    uint8_t *p;
    size_t n, cap;
    bool bad;
} out_buf;

static void put(out_buf *b, const void *d, size_t n) {
    if (b->bad) return;
    if (b->n + n > b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 1024;
        while (cap < b->n + n) cap *= 2;
        uint8_t *p = (uint8_t *)realloc(b->p, cap);
        if (!p) { b->bad = true; return; }
        b->p = p, b->cap = cap;
    }
    memcpy(b->p + b->n, d, n);
    b->n += n;
}
static void put32(out_buf *b, uint32_t v) {
    uint8_t x[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    put(b, x, 4);
}
static void put64(out_buf *b, uint64_t v) { put32(b, (uint32_t)v), put32(b, (uint32_t)(v >> 32)); }
static void put_str(out_buf *b, const char *s) {
    put32(b, (uint32_t)strlen(s) + 1);
    put(b, s, strlen(s) + 1);
}
static void put_entry(out_buf *b, uint64_t offset, const void *data, size_t n) {
    uint8_t hash[20];
    sha1(data, n, hash);
    put64(b, offset), put64(b, n), put64(b, n);
    put32(b, 0); /* no compression */
    put(b, hash, 20);
    uint8_t flags = 0;
    put(b, &flags, 1);
    put32(b, 0); /* compression block size */
}

uint8_t *ue_scale_pak(const char *name, const void *data, size_t n, size_t *size) {
    out_buf b = {0};
    put_entry(&b, 0, data, n); /* the header before the data carries offset 0, as UnrealPak writes it */
    put(&b, data, n);
    size_t index_at = b.n;
    put_str(&b, "../../../");
    put32(&b, 1);
    put_str(&b, name);
    put_entry(&b, 0, data, n);
    size_t index_size = b.n - index_at;
    uint8_t hash[20], zero[17] = {0};
    if (!b.bad) sha1(b.p + index_at, index_size, hash);
    put(&b, zero, 17); /* encryption key GUID, index not encrypted */
    put32(&b, PAK_MAGIC), put32(&b, 7), put64(&b, index_at), put64(&b, index_size);
    put(&b, hash, 20);
    if (b.bad) {
        free(b.p);
        return NULL;
    }
    *size = b.n;
    return b.p;
}

/* ---- Setting it up ---- */

typedef struct scan {
    const char *base;
    char found[64][160];
    uint32_t count;
} scan;

static bool scan_entry(void *user, const char *name, bool is_dir) {
    scan *s = (scan *)user;
    bool want = s->base ? !is_dir && ends_with_ci(name, ".pak") : is_dir && name[0] != '.';
    if (want && s->count < 64 && strlen(name) < sizeof(s->found[0])) snprintf(s->found[s->count++], sizeof(s->found[0]), "%s", name);
    return true;
}

static int cmp_names(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

/* Removes this module's pak and the folders it made, and nothing else */
static void remove_generated(const char *gen) {
    scan projects = {NULL, {{0}}, 0};
    if (pal_dir_list(gen, scan_entry, &projects) != PS5C_OK) return;
    char path[700];
    for (uint32_t i = 0; i < projects.count; i++) {
        snprintf(path, sizeof(path), "%s/%s/Saved/Paks/" GEN_PAK, gen, projects.found[i]);
        if (pal_file_remove(path) == PS5C_OK) LOG_I(CORE, "Unreal: internal resolution back to the game's own");
        snprintf(path, sizeof(path), "%s/%s/Saved/Paks/" GEN_UTOC, gen, projects.found[i]);
        pal_file_remove(path);
        snprintf(path, sizeof(path), "%s/%s/Saved/Paks/" GEN_UCAS, gen, projects.found[i]);
        pal_file_remove(path);
        snprintf(path, sizeof(path), "%s/%s/Saved/Paks", gen, projects.found[i]);
        pal_rmdir(path);
        snprintf(path, sizeof(path), "%s/%s/Saved", gen, projects.found[i]);
        pal_rmdir(path);
        snprintf(path, sizeof(path), "%s/%s", gen, projects.found[i]);
        pal_rmdir(path);
    }
    pal_rmdir(gen);
}

/* Unreal writes the resolution it applied to <project>/saved/ps5/gameusersettings.ini in
 * /download0 and applies it again once the game loads its settings: a game first run with a
 * 4K back buffer goes back to 4K a few seconds in (Nightmare Reaper, Stray, Little Nightmares
 * II). Its size lines follow the back buffer chosen now. */
static void fix_saved_settings(const char *user_dir, int width, int height) {
    char path[700];
    snprintf(path, sizeof(path), "%s/download0", user_dir);
    scan projects = {NULL, {{0}}, 0};
    if (pal_dir_list(path, scan_entry, &projects) != PS5C_OK) return;
    static const char *const names[] = {"saved/ps5/gameusersettings.ini", "Saved/PS5/GameUserSettings.ini"};
    for (uint32_t i = 0; i < projects.count; i++) {
        for (size_t k = 0; k < sizeof(names) / sizeof(names[0]); k++) {
            snprintf(path, sizeof(path), "%s/download0/%s/%s", user_dir, projects.found[i], names[k]);
            pal_file *f = NULL;
            uint64_t size = 0, got = 0;
            if (pal_file_open(path, PAL_FILE_READ, &f) != PS5C_OK) continue;
            char *in = NULL, *out = NULL;
            bool read = pal_file_size(f, &size) == PS5C_OK && size && size < (1u << 20) && (in = (char *)malloc(size)) &&
                        pal_file_pread(f, in, size, 0, &got) == PS5C_OK && got == size;
            pal_file_close(f);
            size_t cap = (size_t)size + 256, n = 0;
            if (read && (out = (char *)malloc(cap))) n = ue_scale_settings(in, (size_t)size, width, height, out, cap);
            if (n && (n != size || memcmp(in, out, n))) {
                f = NULL;
                bool ok = pal_file_open(path, PAL_FILE_WRITE | PAL_FILE_TRUNCATE, &f) == PS5C_OK &&
                          pal_file_write(f, out, n, NULL) == PS5C_OK;
                if (f) pal_file_close(f);
                if (ok) LOG_I(CORE, "Unreal: saved resolution set to %dx%d (%s)", width, height, path);
                else LOG_W(CORE, "Unreal: cannot write %s", path);
            }
            free(in);
            free(out);
            break; /* one file per project (the second name is the same file where case does not matter) */
        }
    }
}

/* A save game (GVAS) holding the settings object's tagged properties: name, type, size 4,
 * array index, no GUID, then the value. */
static const char *const save_x[] = {"ResolutionSizeX", "DesiredScreenWidth"};
static const char *const save_y[] = {"ResolutionSizeY", "DesiredScreenHeight"};

static int save_fix(uint8_t *d, size_t n, const char *name, uint32_t from_a, uint32_t from_b, uint32_t to) {
    static const char *const types[] = {"UInt32Property", "IntProperty"};
    size_t len = strlen(name) + 1;
    int changed = 0;
    for (size_t i = 0; i + len <= n; i++) {
        if (memcmp(d + i, name, len)) continue;
        for (size_t t = 0; t < 2; t++) {
            size_t tl = strlen(types[t]) + 1, p = i + len;
            if (p + 4 + tl + 13 > n || rd32(d + p) != tl || memcmp(d + p + 4, types[t], tl)) continue;
            p += 4 + tl;
            if (rd32(d + p) != 4 || d[p + 8] != 0) continue;
            uint32_t v = rd32(d + p + 9);
            if ((v == from_a || v == from_b) && v != to) {
                d[p + 9] = (uint8_t)to, d[p + 10] = (uint8_t)(to >> 8), d[p + 11] = (uint8_t)(to >> 16), d[p + 12] = (uint8_t)(to >> 24);
                changed++;
            }
        }
    }
    return changed;
}

int ue_scale_save(uint8_t *d, size_t n, int width, int height) {
    if (n < 4 || memcmp(d, "GVAS", 4)) return 0;
    int changed = 0;
    for (size_t k = 0; k < 2; k++) {
        changed += save_fix(d, n, save_x[k], 3840, 1920, (uint32_t)width);
        changed += save_fix(d, n, save_y[k], 2160, 1080, (uint32_t)height);
    }
    /* a cvar map of the game's own (Silent Hill Townfall: DisplaySettings holds
     * "r.setres" = "3840x2160"): FString key, FString value of the same length */
    char want[16];
    int wl = snprintf(want, sizeof(want), "%dx%d", width, height);
    for (size_t i = 0; wl == 9 && i + 4 + 9 + 4 + 10 <= n; i++) {
        if (rd32(d + i) != 9 || !contains_ci((const char *)d + i + 4, 8, "r.setres") || d[i + 12] || rd32(d + i + 13) != 10)
            continue;
        char *v = (char *)d + i + 17;
        if (v[9] || (memcmp(v, "3840x2160", 9) && memcmp(v, "1920x1080", 9)) || !memcmp(v, want, 9)) continue;
        memcpy(v, want, 9);
        changed++;
    }
    return changed;
}

void ue_scale_utoc(uint8_t toc[144]) {
    /* FIoStoreTocHeader, version 8 as the games ship it, with no chunks: nothing follows the
     * header, the .ucas is empty and the mount accepts a container without a header chunk */
    memset(toc, 0, 144);
    memcpy(toc, "-==--==--==--==-", 16);
    toc[16] = 8;                                                            /* version */
    toc[20] = 144;                                                          /* header size */
    toc[32] = 12;                                                           /* compressed block entry size */
    toc[40] = 32;                                                           /* compression method name length */
    toc[46] = 1;                                                            /* block size 64 KiB */
    toc[52] = 1;                                                            /* partitions */
    static const uint8_t id[8] = {0x7a, 0x65, 0x72, 0x61, 0x70, 0x73, 0x35, 0x01}; /* container id: our own */
    memcpy(toc + 56, id, 8);
    memset(toc + 88, 0xff, 8);                                              /* partition size: unlimited */
}

typedef struct file_scan {
    char found[32][160];
    uint32_t count;
} file_scan;

static bool file_entry(void *user, const char *name, bool is_dir) {
    file_scan *s = (file_scan *)user;
    if (!is_dir && ends_with_ci(name, ".sav") && s->count < 32 && strlen(name) < sizeof(s->found[0]))
        snprintf(s->found[s->count++], sizeof(s->found[0]), "%s", name);
    return true;
}

static bool write_file(const char *path, const void *d, size_t n) {
    pal_file *f = NULL;
    bool ok = pal_file_open(path, PAL_FILE_WRITE | PAL_FILE_CREATE | PAL_FILE_TRUNCATE, &f) == PS5C_OK && pal_file_write(f, d, n, NULL) == PS5C_OK;
    if (f) pal_file_close(f);
    return ok;
}

/* Some games keep the settings object in a save game of their own and apply it after the
 * engine's ini (Stray: HKGlobalSaveGame.GameUserSettingsData in savedata/Global). Its sizes
 * follow the back buffer the same way; the first time a save changes, the original goes to
 * <user>/zeraps5_backup/savedata/<folder>/. */
static void fix_saved_games(const char *user_dir, int width, int height) {
    char path[700], backup[700];
    snprintf(path, sizeof(path), "%s/savedata", user_dir);
    scan folders = {NULL, {{0}}, 0};
    if (pal_dir_list(path, scan_entry, &folders) != PS5C_OK) return;
    for (uint32_t i = 0; i < folders.count; i++) {
        snprintf(path, sizeof(path), "%s/savedata/%s", user_dir, folders.found[i]);
        file_scan files = {{{0}}, 0};
        if (pal_dir_list(path, file_entry, &files) != PS5C_OK) continue;
        for (uint32_t k = 0; k < files.count; k++) {
            snprintf(path, sizeof(path), "%s/savedata/%s/%s", user_dir, folders.found[i], files.found[k]);
            pal_file *f = NULL;
            uint64_t size = 0, got = 0;
            if (pal_file_open(path, PAL_FILE_READ, &f) != PS5C_OK) continue;
            uint8_t *d = NULL;
            bool read = pal_file_size(f, &size) == PS5C_OK && size >= 4 && size < (4u << 20) && (d = (uint8_t *)malloc(size)) &&
                        pal_file_pread(f, d, size, 0, &got) == PS5C_OK && got == size;
            pal_file_close(f);
            if (!read || memcmp(d, "GVAS", 4)) {
                free(d);
                continue;
            }
            uint8_t *orig = (uint8_t *)malloc(size);
            if (orig) memcpy(orig, d, size);
            if (orig && ue_scale_save(d, (size_t)size, width, height)) {
                snprintf(backup, sizeof(backup), "%s/zeraps5_backup", user_dir);
                pal_mkdir(backup);
                snprintf(backup, sizeof(backup), "%s/zeraps5_backup/savedata", user_dir);
                pal_mkdir(backup);
                snprintf(backup, sizeof(backup), "%s/zeraps5_backup/savedata/%s", user_dir, folders.found[i]);
                pal_mkdir(backup);
                snprintf(backup, sizeof(backup), "%s/zeraps5_backup/savedata/%s/%s", user_dir, folders.found[i], files.found[k]);
                f = NULL;
                bool have = pal_file_open(backup, PAL_FILE_READ, &f) == PS5C_OK;
                if (f) pal_file_close(f);
                if (have || write_file(backup, orig, (size_t)size)) {
                    if (write_file(path, d, (size_t)size)) LOG_I(CORE, "Unreal: saved resolution set to %dx%d (%s)", width, height, path);
                    else LOG_W(CORE, "Unreal: cannot write %s", path);
                } else {
                    LOG_W(CORE, "Unreal: no backup of %s, left as is", path);
                }
            }
            free(orig);
            free(d);
        }
    }
}

void ue_scale_prepare(const char *app_dir, const char *title_id, const char *user_dir) {
    int64_t percent = settings_get_int("geral", "escala_unreal", 0);
    const char *env = getenv("PS5C_UE_SCALE");
    if (env && *env) percent = strtol(env, NULL, 10);
    /* no Unreal scale chosen: the internal resolution, as a share of the 4K output the
     * scale applies to (1080p -> 50%, 720p -> 33%) */
    if (percent == 0 && settings_internal_height()) percent = (settings_internal_height() * 100 + 1080) / 2160;
    if (percent >= 100) percent = 0;
    /* A 1080p TV: the back buffer at 1080p too. The engine's PS5.DefaultBackBufferWidth/Height
     * default to 3840x2160 whatever the TV (a 1080p console scales that 4K image down), and
     * the game's own scene percentages then apply to 1080p. A chosen scale (a share of 4K)
     * keeps its pixels: 50 % of 4K is 100 % of 1080p. PS5C_UE_BACKBUFFER=0 keeps 4K. */
    const char *bb = getenv("PS5C_UE_BACKBUFFER");
    int back_height = settings_output_4k() || (bb && !strcmp(bb, "0")) ? 0 : 1080;
    if (back_height && percent > 0) {
        percent = percent * 2160 / back_height;
        if (percent > 100) percent = 100;
    }
    char gen[200];
    snprintf(gen, sizeof(gen), "user/mods/%s/" GEN_DIR, title_id);
    remove_generated(gen);
    if (user_dir) {
        int w = back_height ? back_height * 16 / 9 : 3840, h = back_height ? back_height : 2160;
        fix_saved_settings(user_dir, w, h);
        fix_saved_games(user_dir, w, h);
    }
    if (percent <= 0 && !back_height) return;

    /* the project folders beside engine/, with their paks in <project>/content/paks */
    scan projects = {NULL, {{0}}, 0};
    if (list_dir(app_dir, scan_entry, &projects) != PS5C_OK) return;
    qsort(projects.found, projects.count, sizeof(projects.found[0]), cmp_names);
    char profile_name[512] = {0}, path[900], project_dir[128] = {0};
    bool platforms = false;
    uint8_t *profile = NULL;
    size_t profile_size = 0;
    for (uint32_t i = 0; i < projects.count && !profile; i++) {
        if (!strcmp(projects.found[i], "engine") || !strcmp(projects.found[i], "Engine") || !strncmp(projects.found[i], "sce_", 4))
            continue;
        char paks_dir[600];
        snprintf(paks_dir, sizeof(paks_dir), "%s/%s/content/paks", app_dir, projects.found[i]);
        scan paks = {paks_dir, {{0}}, 0};
        if (list_dir(paks_dir, scan_entry, &paks) != PS5C_OK) continue;
        qsort(paks.found, paks.count, sizeof(paks.found[0]), cmp_names);
        for (uint32_t k = 0; k < paks.count && !profile; k++) {
            snprintf(path, sizeof(path), "%s/%s", paks_dir, paks.found[k]);
            if (!pak_profile(path, profile_name, sizeof(profile_name), &profile, &profile_size, project_dir,
                             sizeof(project_dir), &platforms))
                profile = NULL;
        }
    }
    /* No PS5 profile of the project (Octopath Traveler II, Propagation, Enchanted Portals: the
     * engine's BasePS5DeviceProfiles.ini only): a new one holding just its section, which the
     * config layering adds on top of the engine's */
    if (!profile && project_dir[0]) {
        static const char k_section[] = "[PS5 DeviceProfile]\r\n";
        profile = (uint8_t *)malloc(sizeof(k_section));
        if (profile) {
            memcpy(profile, k_section, sizeof(k_section));
            profile_size = sizeof(k_section) - 1;
            snprintf(profile_name, sizeof(profile_name), platforms ? "%s/Platforms/PS5/Config/PS5DeviceProfiles.ini"
                                                                   : "%s/Config/PS5/PS5DeviceProfiles.ini", project_dir);
        }
    }
    if (!profile) {
        if (percent > 0) LOG_W(CORE, "Unreal: [geral] escala_unreal=%lld, but no readable PS5 device profile in the game's paks "
                    "(not an Unreal game, or its paks are encrypted)", (long long)percent);
        return;
    }
    size_t cap = profile_size * 2 + 4096;
    char *ini = (char *)malloc(cap);
    size_t ini_size = ini ? ue_scale_profile((const char *)profile, profile_size, (int)percent, back_height, ini, cap) : 0;
    free(profile);
    size_t pak_size = 0;
    uint8_t *pak = ini_size ? ue_scale_pak(profile_name, ini, ini_size, &pak_size) : NULL;
    free(ini);
    if (!pak) return;
    char project[128];
    snprintf(project, sizeof(project), "%.*s", (int)strcspn(profile_name, "/"), profile_name);
    pal_mkdir("user");
    pal_mkdir("user/mods");
    snprintf(path, sizeof(path), "user/mods/%s", title_id);
    pal_mkdir(path);
    pal_mkdir(gen);
    snprintf(path, sizeof(path), "%s/%s", gen, project);
    pal_mkdir(path);
    snprintf(path, sizeof(path), "%s/%s/Saved", gen, project);
    pal_mkdir(path);
    snprintf(path, sizeof(path), "%s/%s/Saved/Paks", gen, project);
    pal_mkdir(path);
    snprintf(path, sizeof(path), "%s/%s/Saved/Paks/" GEN_PAK, gen, project);
    pal_file *f = NULL;
    bool ok = pal_file_open(path, PAL_FILE_WRITE | PAL_FILE_CREATE | PAL_FILE_TRUNCATE, &f) == PS5C_OK &&
              pal_file_write(f, pak, pak_size, NULL) == PS5C_OK;
    if (f) pal_file_close(f);
    free(pak);
    if (ok) {
        uint8_t toc[144];
        ue_scale_utoc(toc);
        snprintf(path, sizeof(path), "%s/%s/Saved/Paks/" GEN_UTOC, gen, project);
        ok = write_file(path, toc, sizeof(toc));
        snprintf(path, sizeof(path), "%s/%s/Saved/Paks/" GEN_UCAS, gen, project);
        ok = ok && write_file(path, toc, 0);
        snprintf(path, sizeof(path), "%s/%s/Saved/Paks/" GEN_PAK, gen, project);
    }
    if (ok && percent > 0) settings_internal_height_native();
    if (ok && percent > 0) LOG_I(CORE, "Unreal: internal resolution %lld%% (%s, %s)", (long long)percent, profile_name, path);
    if (ok && back_height) LOG_I(CORE, "Unreal: back buffer %dx%d (%s, %s)", back_height * 16 / 9, back_height, profile_name, path);
    if (!ok) LOG_W(CORE, "Unreal: cannot write %s", path);
}
