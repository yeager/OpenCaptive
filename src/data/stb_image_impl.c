#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include "stb_image.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include "png_loader.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <string.h>
#ifdef OPENCAPTIVE_LCMS2
#include <lcms2.h>
#include <zlib.h>
#endif

#ifdef OPENCAPTIVE_LCMS2
static uint32_t png_read_be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

/* Reference captures can contain a non-sRGB ICC profile. Limit decompression
 * and leave pixels unchanged when a profile is absent or unsupported. */
static void reference_png_to_srgb(const unsigned char *png, size_t size,
                                  unsigned char *pixels, size_t count) {
    if (size < 8 || memcmp(png, "\x89PNG\r\n\x1a\n", 8) != 0) return;
    size_t pos = 8;
    while (size - pos >= 12) {
        size_t len = png_read_be32(png + pos);
        if (len > size - pos - 12) return;
        const unsigned char *type = png + pos + 4;
        const unsigned char *data = png + pos + 8;
        if (memcmp(type, "IDAT", 4) == 0) return;
        if (memcmp(type, "iCCP", 4) == 0) {
            const unsigned char *end = data + len;
            const unsigned char *nul = memchr(data, 0, len);
            if (!nul || end - nul < 3 || nul[1] != 0) return;
            unsigned long capacity = 4 * 1024 * 1024;
            unsigned char *profile = malloc(capacity);
            if (!profile) return;
            if (uncompress(profile, &capacity, nul + 2,
                           (unsigned long)(end - nul - 2)) == Z_OK) {
                cmsHPROFILE src = cmsOpenProfileFromMem(profile, (cmsUInt32Number)capacity);
                cmsHPROFILE dst = cmsCreate_sRGBProfile();
                if (src && dst && cmsGetColorSpace(src) == cmsSigRgbData) {
                    cmsHTRANSFORM transform = cmsCreateTransform(src, TYPE_RGBA_8,
                        dst, TYPE_RGBA_8, INTENT_PERCEPTUAL, cmsFLAGS_COPY_ALPHA);
                    if (transform) {
                        while (count) {
                            cmsUInt32Number n = count > 65536 ? 65536 : (cmsUInt32Number)count;
                            cmsDoTransform(transform, pixels, pixels, n);
                            pixels += (size_t)n * 4;
                            count -= n;
                        }
                        cmsDeleteTransform(transform);
                    }
                }
                if (dst) cmsCloseProfile(dst);
                if (src) cmsCloseProfile(src);
            }
            free(profile);
            return;
        }
        pos += len + 12;
    }
}
#endif

static unsigned char *load_png_checked(const char *path, const char *sha256,
                                       int *w, int *h, int reference) {
    if (!path || !w || !h) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long len = ftell(f);
    if (len <= 0 || len > INT_MAX || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f); return NULL;
    }
    unsigned char *buf = malloc(len);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf); fclose(f); return NULL;
    }
    fclose(f);
    if (sha256) {
        uint8_t digest[32];
        sha256_digest(buf, (size_t)len, digest);
        if (!sha256_matches_hex(digest, sha256)) {
            free(buf);
            return NULL;
        }
    }
    int comp;
    unsigned char *pixels = stbi_load_from_memory(buf, (int)len, w, h, &comp, 4);
#ifdef OPENCAPTIVE_LCMS2
    if (pixels && reference)
        reference_png_to_srgb(buf, (size_t)len, pixels, (size_t)*w * (size_t)*h);
#else
    (void)reference;
#endif
    free(buf);
    return pixels;
}

unsigned char *load_png_file(const char *path, int *w, int *h) {
    return load_png_checked(path, NULL, w, h, 0);
}

unsigned char *load_verified_png_file(const char *path, const char *sha256,
                                      int *w, int *h) {
    if (!sha256) return NULL;
    return load_png_checked(path, sha256, w, h, 0);
}

unsigned char *load_verified_reference_png(const char *path, const char *sha256,
                                           int *w, int *h) {
    if (!sha256) return NULL;
    return load_png_checked(path, sha256, w, h, 1);
}
