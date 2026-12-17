#include "png_loader.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef OPENCAPTIVE_LCMS2
#include <lcms2.h>
#include <zlib.h>
#include "sha256.h"

static void write_be32(unsigned char *p, unsigned long value) {
    p[0] = (unsigned char)(value >> 24);
    p[1] = (unsigned char)(value >> 16);
    p[2] = (unsigned char)(value >> 8);
    p[3] = (unsigned char)value;
}

static void test_reference_profile(const unsigned char *png, size_t size) {
    cmsCIExyY white = {0.3127, 0.3290, 1.0};
    cmsCIExyYTRIPLE primaries = {{0.64, 0.33, 1.0}, {0.30, 0.60, 1.0},
                                  {0.15, 0.06, 1.0}};
    cmsToneCurve *gamma = cmsBuildGamma(NULL, 1.8);
    cmsToneCurve *curves[] = {gamma, gamma, gamma};
    cmsHPROFILE profile = cmsCreateRGBProfile(&white, &primaries, curves);
    cmsUInt32Number profile_size = 0;
    assert(profile && cmsSaveProfileToMem(profile, NULL, &profile_size));
    unsigned char *profile_bytes = malloc(profile_size);
    assert(profile_bytes && cmsSaveProfileToMem(profile, profile_bytes, &profile_size));
    unsigned long compressed_size = compressBound(profile_size);
    unsigned char *chunk = malloc(compressed_size + 18);
    assert(chunk);
    memcpy(chunk + 4, "iCCPtest\0\0", 10);
    assert(compress(chunk + 14, &compressed_size, profile_bytes, profile_size) == Z_OK);
    size_t data_size = (size_t)compressed_size + 6;
    write_be32(chunk, data_size);
    write_be32(chunk + 8 + data_size, crc32(0, chunk + 4, (unsigned int)data_size + 4));
    size_t chunk_size = data_size + 12;
    unsigned char *file = malloc(size + chunk_size);
    assert(file);
    memcpy(file, png, 33);
    memcpy(file + 33, chunk, chunk_size);
    memcpy(file + 33 + chunk_size, png + 33, size - 33);
    uint8_t digest[32];
    char hex[65];
    sha256_digest(file, size + chunk_size, digest);
    for (int i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
    const char *path = "test-png-profile-fixture.png";
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(file, 1, size + chunk_size, f) == size + chunk_size);
    assert(fclose(f) == 0);
    int w, h;
    unsigned char *raw = load_verified_png_file(path, hex, &w, &h);
    unsigned char *converted = load_verified_reference_png(path, hex, &w, &h);
    assert(raw && converted && w == 1 && h == 1);
    assert(memcmp(raw, converted, 3) != 0 && raw[3] == converted[3]);
    free(raw);
    free(converted);
    assert(remove(path) == 0);
    free(file);
    free(chunk);
    free(profile_bytes);
    cmsCloseProfile(profile);
    cmsFreeToneCurve(gamma);
}
#endif

int main(void) {
    /* Synthetic 1x1 RGBA image, generated for this test. */
    static const unsigned char png[] = {137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,6,0,0,0,31,21,196,137,0,0,0,13,73,68,65,84,120,156,99,16,84,50,254,15,0,2,20,1,102,4,224,222,127,0,0,0,0,73,69,78,68,174,66,96,130};
#ifdef OPENCAPTIVE_LCMS2
    test_reference_profile(png, sizeof(png));
#endif
    const char *path = "test-png-loader-fixture.png";
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fwrite(png, 1, sizeof(png), f) == sizeof(png));
    assert(fclose(f) == 0);
    int w = 0, h = 0;
    unsigned char *pixels = load_verified_png_file(path, "ed7a400fdfc370c4ff8f9bffe2a13a5072655d0966a0c891aa5e930c090a9837", &w, &h);
    assert(pixels && w == 1 && h == 1);
    assert(pixels[0] == 17 && pixels[1] == 34 && pixels[2] == 51 && pixels[3] == 255);
    free(pixels);
    assert(!load_verified_png_file(path, "0000000000000000000000000000000000000000000000000000000000000000", &w, &h));
    assert(!load_verified_png_file(path, NULL, &w, &h));
    assert(!load_verified_png_file(path, "invalid", &w, &h));
    assert(remove(path) == 0);
    return 0;
}
