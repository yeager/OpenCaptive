#include "captive_shop.h"
#include <assert.h>
#include <stdlib.h>

int main(void) {
    CaptiveShopRecord r = {0, 100, 10, 0x21};
    assert(captive_shop_quote(r, 3, 2, 4) == 810);
    assert(captive_shop_quote(r, 65535, 0, 0) == 32868);
    r.base = 0;
    assert(captive_shop_quote(r, 3, 2, 4) == 0);
    r = (CaptiveShopRecord){0, 65530, 10, 1};
    assert(captive_shop_quote(r, 0, 0, 1) == 4);
    assert(!captive_shop_record(NULL, 0, 0, &r));
    assert(!captive_shop_record((const uint8_t *)"", 1, 0, &r));
    uint8_t raw[4];
    size_t size = 0x0e3fu * 16u + 0x9e60u + 95u * 8u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    assert(!captive_shop_component(NULL, size, 0, 0, 0, raw));
    assert(!captive_shop_component(module, size, 95, 0, 0, raw));
    assert(captive_shop_component(module, size, 0, 3, 1, raw));
    assert(raw[0] == 0 && raw[1] == 4 && raw[2] == 32 && raw[3] == 255);
    assert(captive_shop_component(module, size, 1, 2, 0, raw));
    assert(raw[0] == 0 && raw[1] == 13 && raw[2] == 0 && raw[3] == 255);
    assert(captive_shop_component(module, size, 8, 0, 1, raw));
    assert(raw[1] == 27 && raw[2] == 0 && raw[3] == 0);
    free(module);
    return 0;
}
