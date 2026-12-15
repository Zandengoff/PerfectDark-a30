/* pd_menuicon.c -- write spruceOS menu artwork from the player's ROM.
 *
 * spruceOS shows a port's picture from ../Imgs/<game folder>.png (or .qoi).
 * Perfect Dark's title wordmark is the front-side model "PpdtwoZ" (file
 * FILE_PPDTWO, USA Rev 1): its embedded textures and vertex normals are read
 * from the ROM, environment-mapped like the title screen does, and rasterised
 * to RGBA at 512x167.  The picture is published as
 *
 *   <game folder>/../Imgs/<game folder>.png
 *   <game folder>/../Imgs/<game folder>.qoi
 *
 * The extraction runs in a child process: allocating, inflating and drawing
 * must not change the game process's heap/mapping layout, which save states
 * depend on.  An already-published PNG is left alone.
 *
 * Port of PaperBoat's src/port/A30MenuIcon.cpp, adapted to Perfect Dark's
 * model format. */
#ifdef PLATFORM_MIYOO

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <zlib.h>

#include "fs.h"
#include "files.h"
#include "romdata.h"

extern s32 rzipInflate(void *src, void *dst, void *scratch);

#define ICON_W 512
#define ICON_H 167
#define ICON_PAD 12
#define ICON_MAX_TEX 16
#define ICON_MAX_LOADED 32

struct icon_tex {
    uint32_t ptr;
    int w, h;
    unsigned char *rgba;
};

struct icon_loaded {
    float x, y;
    float nx, ny, nz;
    int tex;
    float us, vs;
};

static uint32_t icon_be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint16_t icon_be16(const unsigned char *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static int16_t icon_be16s(const unsigned char *p)
{
    return (int16_t)icon_be16(p);
}

static void icon_put_be32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

/* The N64 texture data is swizzled: every odd row has 32-bit words swapped
 * in pairs (and in groups of four for 32-bit formats).  The ROM model's
 * embedded textures are unswizzled in place before decoding. */
static void icon_unswizzle(unsigned char *base, int w, int h, int fmt, int dep, size_t avail)
{
    uint32_t words_per_row;
    uint32_t total_words;
    uint32_t y, x;
    int wide = 0;

    if (fmt == 0 && dep == 3) {
        words_per_row = (uint32_t)((w + 3) & ~3);
        wide = 1;
    } else if (fmt == 0 && dep == 2) {
        words_per_row = (uint32_t)(((w + 3) & ~3) >> 1);
    } else if ((fmt == 0 && dep == 1) || (fmt == 4 && dep == 1)) {
        words_per_row = (uint32_t)(((w + 7) & ~7) >> 2);
    } else if ((fmt == 0 && dep == 0) || (fmt == 4 && dep == 0)) {
        words_per_row = (uint32_t)(((w + 15) & ~15) >> 3);
    } else {
        return;
    }

    if (words_per_row == 0 || w <= 0 || h <= 1) {
        return;
    }
    total_words = (uint32_t)(avail / 4);
    for (y = 1; y < (uint32_t)h; y += 2) {
        uint32_t row = y * words_per_row;
        if (row + words_per_row > total_words) {
            break;
        }
        if (wide) {
            for (x = 0; x + 3 < words_per_row; x += 4) {
                unsigned char *a = base + (size_t)(row + x) * 4;
                unsigned char *b = base + (size_t)(row + x + 2) * 4;
                unsigned char t[4];
                memcpy(t, a, 4);
                memcpy(a, b, 4);
                memcpy(b, t, 4);
                a = base + (size_t)(row + x + 1) * 4;
                b = base + (size_t)(row + x + 3) * 4;
                memcpy(t, a, 4);
                memcpy(a, b, 4);
                memcpy(b, t, 4);
            }
        } else {
            for (x = 0; x + 1 < words_per_row; x += 2) {
                unsigned char *a = base + (size_t)(row + x) * 4;
                unsigned char *b = base + (size_t)(row + x + 1) * 4;
                unsigned char t[4];
                memcpy(t, a, 4);
                memcpy(a, b, 4);
                memcpy(b, t, 4);
            }
        }
    }
}

static unsigned char *icon_decode_texture(const unsigned char *model, uint32_t model_size,
                                          uint32_t ptr, const unsigned char *cfg)
{
    int w = cfg[4], h = cfg[5], fmt = cfg[7], dep = cfg[8];
    uint32_t off = ptr & 0x00ffffff;
    size_t raw_bytes;
    unsigned char *rgba;
    int x, y;

    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) {
        return NULL;
    }
    if (fmt == 0 && dep == 2) {
        raw_bytes = (size_t)w * h * 2;
    } else if (fmt == 4 && dep == 0) {
        raw_bytes = (size_t)(w * h + 1) / 2;
    } else if (fmt == 4 && dep == 1) {
        raw_bytes = (size_t)w * h;
    } else {
        return NULL;
    }
    if (off >= model_size || raw_bytes > (size_t)(model_size - off)) {
        return NULL;
    }

    icon_unswizzle((unsigned char *)model + off, w, h, fmt, dep, (size_t)(model_size - off));
    rgba = (unsigned char *)malloc((size_t)w * h * 4);
    if (rgba == NULL) {
        return NULL;
    }

    if (fmt == 0 && dep == 2) {
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                const unsigned char *p = model + off + ((size_t)y * w + x) * 2;
                uint16_t v = (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
                unsigned r = (v >> 11) & 31;
                unsigned g = (v >> 6) & 31;
                unsigned b = (v >> 1) & 31;
                unsigned char *d = rgba + ((size_t)y * w + x) * 4;
                d[0] = (unsigned char)(r * 255 / 31);
                d[1] = (unsigned char)(g * 255 / 31);
                d[2] = (unsigned char)(b * 255 / 31);
                d[3] = (v & 1) ? 255 : 0;
            }
        }
    } else if (fmt == 4 && dep == 0) {
        int row_bytes = (w + 1) / 2;
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                const unsigned char *p = model + off + (size_t)y * row_bytes + x / 2;
                unsigned nib = (x & 1) ? (*p & 15) : ((*p >> 4) & 15);
                unsigned char c = (unsigned char)(nib * 17);
                unsigned char *d = rgba + ((size_t)y * w + x) * 4;
                d[0] = c;
                d[1] = c;
                d[2] = c;
                d[3] = 255;
            }
        }
    } else {
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                unsigned char c = model[off + (size_t)y * w + x];
                unsigned char *d = rgba + ((size_t)y * w + x) * 4;
                d[0] = c;
                d[1] = c;
                d[2] = c;
                d[3] = 255;
            }
        }
    }
    return rgba;
}

static int icon_load_textures(const unsigned char *model, uint32_t model_size, int num_tex,
                              uint32_t texcfg_off, struct icon_tex *texs)
{
    int i;
    if (num_tex <= 0 || num_tex > ICON_MAX_TEX || texcfg_off >= model_size) {
        return 0;
    }
    if ((size_t)texcfg_off + (size_t)num_tex * 12 > model_size) {
        return 0;
    }
    for (i = 0; i < num_tex; i++) {
        const unsigned char *cfg = model + texcfg_off + i * 12;
        texs[i].ptr = icon_be32(cfg);
        texs[i].w = cfg[4];
        texs[i].h = cfg[5];
        texs[i].rgba = NULL;
        if ((texs[i].ptr & 0xff000000) == 0x05000000) {
            texs[i].rgba = icon_decode_texture(model, model_size, texs[i].ptr, cfg);
        }
    }
    return 1;
}

static int icon_find_tex(const struct icon_tex *texs, int ntex, uint32_t ptr)
{
    int i;
    for (i = 0; i < ntex; i++) {
        if (texs[i].ptr == ptr && texs[i].rgba != NULL) {
            return i;
        }
    }
    return -1;
}

static int icon_render_model(unsigned char *model, uint32_t model_size, unsigned char *out)
{
    uint32_t parts_ptr, texcfg_ptr, node_off, ro_off, dl_off, verts_off;
    int numparts, numtex, i;
    int16_t partnum;
    uint32_t node_ptr, rodata_ptr;
    uint32_t opagdl, vertices_ptr;
    int16_t numvertices;
    uint16_t numcolours;
    uint32_t normals_off;
    struct icon_tex texs[ICON_MAX_TEX];
    struct icon_loaded loaded[ICON_MAX_LOADED];
    uint32_t dl, cmd_count = 0;
    int cur_tex = -1;
    uint32_t cur_col_base = 0;
    float cur_us = 0.0f, cur_vs = 0.0f;
    int chosen_node = -1;
    float minx = 0.0f, maxx = 0.0f, miny = 0.0f, maxy = 0.0f;
    float sx = 0.0f, sy = 0.0f;
    int have_bounds = 0;

    if (model_size < 0x20) {
        return 0;
    }
    parts_ptr = icon_be32(model + 8);
    numparts = (int)icon_be16s(model + 12);
    numtex = (int)icon_be16s(model + 22);
    texcfg_ptr = icon_be32(model + 24);
    if ((parts_ptr & 0xff000000) != 0x05000000 || (texcfg_ptr & 0xff000000) != 0x05000000) {
        return 0;
    }
    parts_ptr &= 0x00ffffff;
    texcfg_ptr &= 0x00ffffff;
    if (numparts <= 0 || numparts > 64 ||
        (size_t)parts_ptr + (size_t)numparts * 6 > model_size) {
        return 0;
    }

    for (i = 0; i < numparts; i++) {
        partnum = icon_be16s(model + parts_ptr + (size_t)numparts * 4 + (size_t)i * 2);
        if (partnum == 3) {
            chosen_node = i;
            break;
        }
        if (partnum == 2 && chosen_node < 0) {
            chosen_node = i;
        }
    }
    if (chosen_node < 0) {
        return 0;
    }

    node_ptr = icon_be32(model + parts_ptr + (size_t)chosen_node * 4);
    if ((node_ptr & 0xff000000) != 0x05000000) {
        return 0;
    }
    node_off = node_ptr & 0x00ffffff;
    if (node_off + 24 > model_size || icon_be16(model + node_off) != 0x18) {
        return 0;
    }
    rodata_ptr = icon_be32(model + node_off + 4);
    if ((rodata_ptr & 0xff000000) != 0x05000000) {
        return 0;
    }
    ro_off = rodata_ptr & 0x00ffffff;
    if (ro_off + 24 > model_size) {
        return 0;
    }
    opagdl = icon_be32(model + ro_off + 0);
    vertices_ptr = icon_be32(model + ro_off + 12);
    numvertices = icon_be16s(model + ro_off + 16);
    numcolours = icon_be16(model + ro_off + 22);
    if ((opagdl & 0xff000000) != 0x05000000 || (vertices_ptr & 0xff000000) != 0x05000000) {
        return 0;
    }
    dl_off = opagdl & 0x00ffffff;
    verts_off = vertices_ptr & 0x00ffffff;
    if (numvertices <= 0 || dl_off >= model_size ||
        (size_t)verts_off + (size_t)numvertices * 12 > model_size) {
        return 0;
    }
    normals_off = (verts_off + (uint32_t)numvertices * 12 + 7u) & ~7u;
    if ((size_t)normals_off + (size_t)numcolours * 4 > model_size) {
        return 0;
    }
    if (!icon_load_textures(model, model_size, numtex, texcfg_ptr, texs)) {
        return 0;
    }

    for (i = 0; i < numvertices; i++) {
        const unsigned char *v = model + verts_off + (size_t)i * 12;
        float x = (float)icon_be16s(v + 0);
        float y = (float)icon_be16s(v + 2);
        if (!have_bounds) {
            minx = maxx = x;
            miny = maxy = y;
            have_bounds = 1;
        } else {
            if (x < minx) minx = x;
            if (x > maxx) maxx = x;
            if (y < miny) miny = y;
            if (y > maxy) maxy = y;
        }
    }
    if (!have_bounds || maxx <= minx || maxy <= miny) {
        for (i = 0; i < numtex; i++) {
            free(texs[i].rgba);
        }
        return 0;
    }
    sx = (float)(ICON_W - 2 * ICON_PAD) / (maxx - minx);
    sy = (float)(ICON_H - 2 * ICON_PAD) / (maxy - miny);

    memset(loaded, 0, sizeof(loaded));
    dl = dl_off;
    while (dl + 8 <= model_size && cmd_count++ < 2048) {
        uint32_t w0 = icon_be32(model + dl);
        uint32_t w1 = icon_be32(model + dl + 4);
        unsigned op = w0 >> 24;
        dl += 8;

        if (op == 0xbb) { /* G_TEXTURE */
            if ((w0 & 0xff) != 0) {
                cur_us = (float)((w1 >> 16) & 0xffff) / 128.0f;
                cur_vs = (float)(w1 & 0xffff) / 128.0f;
            }
        } else if (op == 0xfd) { /* G_SETTIMG */
            cur_tex = icon_find_tex(texs, numtex, w1);
        } else if (op == 0x07) { /* G_COL */
            cur_col_base = w1 & 0x00fffffe;
        } else if (op == 0x04) { /* G_VTX */
            int n = (int)(w0 & 0xffff) / 12;
            int dest = (int)((w0 >> 16) & 0x0f);
            uint32_t src = w1 & 0x00fffffe;
            for (i = 0; i < n; i++) {
                const unsigned char *v;
                const unsigned char *np;
                int ni;
                float nx, ny, nz, len;
                if (dest + i >= ICON_MAX_LOADED) {
                    break;
                }
                if ((size_t)src + (size_t)(i + 1) * 12 > (size_t)numvertices * 12) {
                    break;
                }
                v = model + verts_off + src + (size_t)i * 12;
                ni = (int)(cur_col_base / 4) + (int)(v[7] / 4);
                if (ni < 0 || ni >= (int)numcolours) {
                    ni = 0;
                }
                np = model + normals_off + (size_t)ni * 4;
                nx = (float)(int8_t)np[0];
                ny = (float)(int8_t)np[1];
                nz = (float)(int8_t)np[2];
                len = sqrtf(nx * nx + ny * ny + nz * nz);
                if (len < 1e-6f) {
                    nx = 0.0f;
                    ny = 0.0f;
                    nz = -1.0f;
                } else {
                    nx /= len;
                    ny /= len;
                    nz /= len;
                }
                loaded[dest + i].x = (float)icon_be16s(v + 0);
                loaded[dest + i].y = (float)icon_be16s(v + 2);
                loaded[dest + i].nx = nx;
                loaded[dest + i].ny = ny;
                loaded[dest + i].nz = nz;
                loaded[dest + i].tex = cur_tex;
                loaded[dest + i].us = cur_us;
                loaded[dest + i].vs = cur_vs;
            }
        } else if (op == 0xb1) { /* G_TRI4 */
            int t;
            uint8_t idx[4][3];
            idx[0][0] = (uint8_t)((w1 >> 0) & 15);
            idx[0][1] = (uint8_t)((w1 >> 4) & 15);
            idx[0][2] = (uint8_t)((w0 >> 0) & 15);
            idx[1][0] = (uint8_t)((w1 >> 8) & 15);
            idx[1][1] = (uint8_t)((w1 >> 12) & 15);
            idx[1][2] = (uint8_t)((w0 >> 4) & 15);
            idx[2][0] = (uint8_t)((w1 >> 16) & 15);
            idx[2][1] = (uint8_t)((w1 >> 20) & 15);
            idx[2][2] = (uint8_t)((w0 >> 8) & 15);
            idx[3][0] = (uint8_t)((w1 >> 24) & 15);
            idx[3][1] = (uint8_t)((w1 >> 28) & 15);
            idx[3][2] = (uint8_t)((w0 >> 12) & 15);
            for (t = 0; t < 4; t++) {
                int a = idx[t][0], b = idx[t][1], c = idx[t][2];
                const struct icon_loaded *va, *vb, *vc;
                const struct icon_tex *tex;
                float ax, ay, bx, by, cx, cy, den;
                int x0, x1, y0, y1, y, x;
                if (!a && !b && !c) {
                    continue;
                }
                va = &loaded[a];
                vb = &loaded[b];
                vc = &loaded[c];
                if (va->tex < 0 || va->tex != vb->tex || va->tex != vc->tex) {
                    continue;
                }
                tex = &texs[va->tex];
                if (tex->rgba == NULL || tex->w <= 0 || tex->h <= 0) {
                    continue;
                }
                ax = (float)ICON_PAD + (va->x - minx) * sx;
                ay = (float)(ICON_H - ICON_PAD) - (va->y - miny) * sy;
                bx = (float)ICON_PAD + (vb->x - minx) * sx;
                by = (float)(ICON_H - ICON_PAD) - (vb->y - miny) * sy;
                cx = (float)ICON_PAD + (vc->x - minx) * sx;
                cy = (float)(ICON_H - ICON_PAD) - (vc->y - miny) * sy;
                den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
                if (fabsf(den) < 1e-7f) {
                    continue;
                }
                x0 = (int)floorf(fminf(ax, fminf(bx, cx)));
                x1 = (int)ceilf(fmaxf(ax, fmaxf(bx, cx)));
                y0 = (int)floorf(fminf(ay, fminf(by, cy)));
                y1 = (int)ceilf(fmaxf(ay, fmaxf(by, cy)));
                if (x0 < 0) x0 = 0;
                if (y0 < 0) y0 = 0;
                if (x1 > ICON_W - 1) x1 = ICON_W - 1;
                if (y1 > ICON_H - 1) y1 = ICON_H - 1;
                if (x0 > x1 || y0 > y1) {
                    continue;
                }
                for (y = y0; y <= y1; y++) {
                    for (x = x0; x <= x1; x++) {
                        float px = (float)x + 0.5f;
                        float py = (float)y + 0.5f;
                        float wa = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / den;
                        float wb = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / den;
                        float wc = 1.0f - wa - wb;
                        float nx, ny, nz, len, u, v;
                        int iu, iv;
                        const unsigned char *sp;
                        unsigned char *dp;
                        if (wa < -1e-4f || wb < -1e-4f || wc < -1e-4f) {
                            continue;
                        }
                        nx = wa * va->nx + wb * vb->nx + wc * vc->nx;
                        ny = wa * va->ny + wb * vb->ny + wc * vc->ny;
                        nz = wa * va->nz + wb * vb->nz + wc * vc->nz;
                        len = sqrtf(nx * nx + ny * ny + nz * nz);
                        if (len < 1e-6f) {
                            continue;
                        }
                        nx /= len;
                        ny /= len;
                        nz /= len;
                        (void)nz;
                        u = (nx + 1.0f) * va->us;
                        v = (ny + 1.0f) * va->vs;
                        iu = (int)floorf(u) % tex->w;
                        iv = (int)floorf(v) % tex->h;
                        if (iu < 0) iu += tex->w;
                        if (iv < 0) iv += tex->h;
                        sp = tex->rgba + ((size_t)iv * tex->w + iu) * 4;
                        dp = out + ((size_t)y * ICON_W + x) * 4;
                        dp[0] = sp[0];
                        dp[1] = sp[1];
                        dp[2] = sp[2];
                        dp[3] = 255;
                    }
                }
            }
        } else if (op == 0xb8) { /* G_ENDDL */
            break;
        }
    }

    for (i = 0; i < numtex; i++) {
        free(texs[i].rgba);
        texs[i].rgba = NULL;
    }
    return 1;
}

static int icon_png_chunk(FILE *f, const char *type, const unsigned char *data, uint32_t len)
{
    unsigned char head[8], crc[4];
    uLong sum;
    icon_put_be32(head, len);
    memcpy(head + 4, type, 4);
    if (fwrite(head, 1, sizeof(head), f) != sizeof(head)) {
        return -1;
    }
    if (len != 0 && fwrite(data, 1, len, f) != len) {
        return -1;
    }
    sum = crc32(0L, (const Bytef *)type, 4);
    if (len != 0) {
        sum = crc32(sum, data, len);
    }
    icon_put_be32(crc, (uint32_t)sum);
    return fwrite(crc, 1, sizeof(crc), f) == sizeof(crc) ? 0 : -1;
}

static int icon_write_png(const char *path, const unsigned char *rgba)
{
    size_t stride = (size_t)ICON_W * 4;
    size_t raw_size = (stride + 1) * ICON_H;
    unsigned char *raw = (unsigned char *)malloc(raw_size);
    uLongf zlen;
    unsigned char *z;
    unsigned char ihdr[13];
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    FILE *f;
    int ok, y;

    if (raw == NULL) {
        return 0;
    }
    for (y = 0; y < ICON_H; y++) {
        unsigned char *row = raw + (stride + 1) * (size_t)y;
        row[0] = 0;
        memcpy(row + 1, rgba + (size_t)y * stride, stride);
    }
    zlen = compressBound((uLong)raw_size);
    z = (unsigned char *)malloc((size_t)zlen);
    if (z == NULL) {
        free(raw);
        return 0;
    }
    if (compress2(z, &zlen, raw, (uLong)raw_size, 6) != Z_OK) {
        free(raw);
        free(z);
        return 0;
    }
    free(raw);
    icon_put_be32(ihdr, ICON_W);
    icon_put_be32(ihdr + 4, ICON_H);
    ihdr[8] = 8;
    ihdr[9] = 6;
    ihdr[10] = ihdr[11] = ihdr[12] = 0;

    f = fopen(path, "wb");
    ok = f != NULL && fwrite(sig, 1, sizeof(sig), f) == sizeof(sig) &&
         icon_png_chunk(f, "IHDR", ihdr, sizeof(ihdr)) == 0 &&
         icon_png_chunk(f, "IDAT", z, (uint32_t)zlen) == 0 &&
         icon_png_chunk(f, "IEND", NULL, 0) == 0;
    if (f != NULL) {
        fflush(f);
        fsync(fileno(f));
        if (fclose(f) != 0) {
            ok = 0;
        }
    }
    free(z);
    return ok;
}

static int icon_qoi_put(FILE *f, const unsigned char *buf, size_t len)
{
    return fwrite(buf, 1, len, f) == len;
}

static int icon_write_qoi(const char *path, const unsigned char *rgba)
{
    FILE *f;
    unsigned char header[14] = { 'q', 'o', 'i', 'f', 0, 0, 0, 0, 0, 0, 0, 0, 4, 0 };
    static const unsigned char end[8] = { 0, 0, 0, 0, 0, 0, 0, 1 };
    unsigned char index[64][4];
    unsigned char prev[4] = { 0, 0, 0, 255 };
    unsigned char out[64];
    size_t nout = 0, i, n = (size_t)ICON_W * ICON_H;
    int run = 0, ok;

    memset(index, 0, sizeof(index));
    f = fopen(path, "wb");
    if (f == NULL) {
        return 0;
    }
    icon_put_be32(header + 4, ICON_W);
    icon_put_be32(header + 8, ICON_H);
    ok = icon_qoi_put(f, header, sizeof(header));

    for (i = 0; ok && i < n; i++) {
        const unsigned char *px = rgba + i * 4;
        if (memcmp(px, prev, 4) == 0) {
            run++;
            if (run == 62) {
                out[nout++] = (unsigned char)(0xc0 | (run - 1));
                run = 0;
            }
        } else {
            int hash;
            if (run > 0) {
                out[nout++] = (unsigned char)(0xc0 | (run - 1));
                run = 0;
            }
            hash = (px[0] * 3 + px[1] * 5 + px[2] * 7 + px[3] * 11) % 64;
            if (memcmp(index[hash], px, 4) == 0) {
                out[nout++] = (unsigned char)hash;
            } else {
                memcpy(index[hash], px, 4);
                if (px[3] == prev[3]) {
                    int dr = (int)px[0] - (int)prev[0];
                    int dg = (int)px[1] - (int)prev[1];
                    int db = (int)px[2] - (int)prev[2];
                    if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 &&
                        db >= -2 && db <= 1) {
                        out[nout++] = (unsigned char)(0x40 | ((dr + 2) << 4) |
                                                      ((dg + 2) << 2) | (db + 2));
                    } else if (dg >= -32 && dg <= 31 &&
                               dr - dg >= -8 && dr - dg <= 7 &&
                               db - dg >= -8 && db - dg <= 7) {
                        out[nout++] = (unsigned char)(0x80 | (dg + 32));
                        out[nout++] = (unsigned char)(((dr - dg + 8) << 4) |
                                                      (db - dg + 8));
                    } else {
                        out[nout++] = 0xff;
                        out[nout++] = px[0];
                        out[nout++] = px[1];
                        out[nout++] = px[2];
                        out[nout++] = px[3];
                    }
                } else {
                    out[nout++] = 0xff;
                    out[nout++] = px[0];
                    out[nout++] = px[1];
                    out[nout++] = px[2];
                    out[nout++] = px[3];
                }
            }
            memcpy(prev, px, 4);
        }
        if (nout >= sizeof(out) - 5) {
            ok = icon_qoi_put(f, out, nout);
            nout = 0;
        }
    }
    if (ok && run > 0) {
        out[nout++] = (unsigned char)(0xc0 | (run - 1));
    }
    if (ok && nout > 0) {
        ok = icon_qoi_put(f, out, nout);
    }
    if (ok && !icon_qoi_put(f, end, sizeof(end))) {
        ok = 0;
    }
    fflush(f);
    fsync(fileno(f));
    if (fclose(f) != 0) {
        ok = 0;
    }
    return ok;
}

static int icon_parent_name(const char *game_dir, char *parent, size_t parent_len,
                            char *name, size_t name_len)
{
    const char *slash;
    size_t glen;
    char tmp[PATH_MAX];

    if (game_dir == NULL || !game_dir[0]) {
        return 0;
    }
    snprintf(tmp, sizeof(tmp), "%s", game_dir);
    glen = strlen(tmp);
    while (glen > 1 && tmp[glen - 1] == '/') {
        tmp[--glen] = 0;
    }
    slash = strrchr(tmp, '/');
    if (slash == NULL) {
        snprintf(parent, parent_len, ".");
        snprintf(name, name_len, "%s", tmp);
        return name[0] != 0;
    }
    if (slash == tmp) {
        snprintf(parent, parent_len, "/");
    } else {
        size_t plen = (size_t)(slash - tmp);
        if (plen >= parent_len) {
            plen = parent_len - 1;
        }
        memcpy(parent, tmp, plen);
        parent[plen] = 0;
    }
    snprintf(name, name_len, "%s", slash + 1);
    return name[0] != 0;
}

static int icon_already_published(const char *png_path)
{
    unsigned char head[24];
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    int fd = open(png_path, O_RDONLY);
    ssize_t n;

    if (fd < 0) {
        return 0;
    }
    n = read(fd, head, sizeof(head));
    close(fd);
    if (n != (ssize_t)sizeof(head) || memcmp(head, sig, 8) != 0 ||
        memcmp(head + 12, "IHDR", 4) != 0) {
        return 0;
    }
    return icon_be32(head + 16) == ICON_W && icon_be32(head + 20) == ICON_H;
}

static void icon_work(const char *game_dir)
{
    char parent[PATH_MAX], name[256], imgs_dir[PATH_MAX + 32];
    char png_path[PATH_MAX + 400], qoi_path[PATH_MAX + 400];
    char png_tmp[PATH_MAX + 420], qoi_tmp[PATH_MAX + 420];
    const unsigned char *rom;
    unsigned char *model, *out;
    uint32_t size;
    unsigned char scratch[5 * 1024];
    int32_t got;

    if (!icon_parent_name(game_dir, parent, sizeof(parent), name, sizeof(name))) {
        return;
    }
    snprintf(imgs_dir, sizeof(imgs_dir), "%s/Imgs", parent);
    snprintf(png_path, sizeof(png_path), "%s/%s.png", imgs_dir, name);
    snprintf(qoi_path, sizeof(qoi_path), "%s/%s.qoi", imgs_dir, name);
    if (icon_already_published(png_path)) {
        return;
    }

    rom = romdataFileGetData(FILE_PPDTWO);
    if (rom == NULL || rom[0] != 0x11 || rom[1] != 0x73) {
        printf("[menuicon] PpdtwoZ not found in ROM\n");
        return;
    }
    size = ((uint32_t)rom[2] << 16) | ((uint32_t)rom[3] << 8) | (uint32_t)rom[4];
    if (size < 0x30 || size > 4u * 1024u * 1024u) {
        printf("[menuicon] PpdtwoZ has an unexpected size\n");
        return;
    }
    model = (unsigned char *)malloc(size);
    out = (unsigned char *)calloc((size_t)ICON_W * ICON_H, 4);
    if (model == NULL || out == NULL) {
        free(model);
        free(out);
        return;
    }
    got = rzipInflate((void *)rom, model, scratch);
    if (got <= 0 || (uint32_t)got != size) {
        printf("[menuicon] could not inflate PpdtwoZ (%d)\n", (int)got);
        free(model);
        free(out);
        return;
    }
    if (!icon_render_model(model, size, out)) {
        printf("[menuicon] could not decode PpdtwoZ\n");
        free(model);
        free(out);
        return;
    }
    free(model);

    if (mkdir(imgs_dir, 0755) != 0 && errno != EEXIST) {
        printf("[menuicon] cannot create %s: %s\n", imgs_dir, strerror(errno));
        free(out);
        return;
    }
    snprintf(png_tmp, sizeof(png_tmp), "%s.tmp", png_path);
    snprintf(qoi_tmp, sizeof(qoi_tmp), "%s.tmp", qoi_path);
    if (icon_write_png(png_tmp, out) && icon_write_qoi(qoi_tmp, out)) {
        if (rename(png_tmp, png_path) == 0 && rename(qoi_tmp, qoi_path) == 0) {
            printf("[menuicon] wrote %s and %s\n", png_path, qoi_path);
        } else {
            remove(png_tmp);
            remove(qoi_tmp);
            printf("[menuicon] cannot publish artwork: %s\n", strerror(errno));
        }
    } else {
        remove(png_tmp);
        remove(qoi_tmp);
        printf("[menuicon] cannot write artwork\n");
    }
    free(out);
}

void pd_menuicon_ensure(void)
{
    char game_dir[PATH_MAX];
    const char *base;
    char parent[PATH_MAX], name[256], png_path[PATH_MAX + 400];
    pid_t pid;
    int status = 0;

    base = fsFullPath("$B");
    if (base != NULL && base[0] == '/' && strlen(base) < sizeof(game_dir)) {
        snprintf(game_dir, sizeof(game_dir), "%s", base);
    } else if (getcwd(game_dir, sizeof(game_dir)) == NULL) {
        return;
    }

    if (!icon_parent_name(game_dir, parent, sizeof(parent), name, sizeof(name))) {
        return;
    }
    snprintf(png_path, sizeof(png_path), "%s/Imgs/%s.png", parent, name);
    if (icon_already_published(png_path)) {
        return;
    }

    fflush(stdout);
    fflush(stderr);
    pid = fork();
    if (pid < 0) {
        printf("[menuicon] fork: %s\n", strerror(errno));
        return;
    }
    if (pid == 0) {
        signal(SIGTERM, SIG_DFL);
        icon_work(game_dir);
        fflush(stdout);
        fflush(stderr);
        _exit(0);
    }
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
}

#endif /* PLATFORM_MIYOO */
