#include "captive_shop.h"
#include <assert.h>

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
    return 0;
}
