#include "png_loader.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    /* Synthetic 1x1 RGBA image, generated for this test. */
    static const unsigned char png[] = {137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,6,0,0,0,31,21,196,137,0,0,0,13,73,68,65,84,120,156,99,16,84,50,254,15,0,2,20,1,102,4,224,222,127,0,0,0,0,73,69,78,68,174,66,96,130};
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
