#include "captive_computer.h"
#include "captive_shop.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc == 2 && (strcmp(argv[1], "--sell") == 0 || strcmp(argv[1], "--repair") == 0)) {
        bool repair = strcmp(argv[1], "--repair") == 0;
        size_t capacity = 2u * 1024u * 1024u;
        uint8_t *module = malloc(capacity);
        if (!module) return 1;
        size_t size = fread(module, 1, capacity, stdin);
        if (ferror(stdin)) { free(module); return 1; }
        static const uint16_t selections[] = {0, 1, 7, 9}, variants[] = {0, 1, 4, 7};
        static const uint16_t missions[] = {0, 9, 100};
        static const uint8_t conditions[] = {0, 63, 127, 255};
        static const unsigned shops[] = {1, 5, 9};
        for (unsigned i = 0; i < 95u; ++i)
            for (unsigned s = 0; s < 4u; ++s)
                for (unsigned v = 0; v < 4u; ++v)
                    for (unsigned c = 0; c < 4u; ++c)
                        for (unsigned m = 0; m < 3u; ++m)
                            for (unsigned h = 0; h < 3u; ++h) {
                                uint8_t raw[4];
                                if (!captive_shop_component(module, size, i, selections[s], variants[v], raw)) {
                                    free(module); return 1;
                                }
                                raw[3] = conditions[c];
                                unsigned quote = repair
                                    ? captive_shop_repair_quote(module, size, raw, missions[m], shops[h])
                                    : captive_shop_sell_quote(module, size, raw, missions[m], shops[h]);
                                printf("%02x%02x%02x%02x %u", raw[0], raw[1], raw[2], raw[3], quote);
                                if (repair) {
                                    uint8_t restored[4];
                                    memcpy(restored, raw, 4u);
                                    (void)captive_shop_repair(module, size, restored);
                                    printf(" %02x%02x%02x%02x", restored[0], restored[1], restored[2], restored[3]);
                                }
                                putchar('\n');
                            }
        free(module);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--decode") == 0) {
        for (unsigned id = 0; id < 256u; ++id)
            for (unsigned detail = 0; detail < 256u; ++detail) {
                uint8_t raw[4] = {0, (uint8_t)id, (uint8_t)detail, 0};
                unsigned index;
                uint16_t selection, variant;
                if (captive_shop_decode(raw, &index, &selection, &variant))
                    printf("%u %u %u\n", index, selection, variant);
                else puts("-");
            }
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--options") == 0) {
        size_t capacity = 2u * 1024u * 1024u;
        uint8_t *module = malloc(capacity);
        if (!module) return 1;
        size_t size = fread(module, 1, capacity, stdin);
        if (ferror(stdin)) { free(module); return 1; }
        static const uint16_t missions[] = {0, 1, 2, 9, 18, 99, 100, 65535};
        for (unsigned i = 0; i < 95u; ++i) {
            CaptiveShopRecord r;
            if (!captive_shop_record(module, size, i, &r)) { free(module); return 1; }
            for (unsigned m = 0; m < sizeof(missions) / sizeof(missions[0]); ++m)
                for (unsigned shop = 1; shop <= 9u; ++shop)
                    for (unsigned selection = 0; selection < 10u; ++selection)
                        printf("%u %u\n", captive_shop_selection_limit(missions[m], shop),
                            (unsigned)captive_shop_variant_mask(module, size, i, (uint16_t)selection, missions[m], shop));
        }
        free(module);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--components") == 0) {
        size_t capacity = 2u * 1024u * 1024u;
        uint8_t *module = malloc(capacity);
        if (!module) return 1;
        size_t size = fread(module, 1, capacity, stdin);
        if (ferror(stdin)) { free(module); return 1; }
        static const uint16_t selections[] = {0, 1, 7, 31};
        static const uint16_t variants[] = {0, 1, 7, 255};
        for (unsigned i = 0; i < 95u; ++i)
            for (unsigned c = 0; c < 4u; ++c)
                for (unsigned v = 0; v < 4u; ++v) {
                    uint8_t raw[4];
                    if (!captive_shop_component(module, size, i, selections[c], variants[v], raw)) {
                        free(module);
                        return 1;
                    }
                    printf("%02x%02x%02x%02x\n", raw[0], raw[1], raw[2], raw[3]);
                }
        free(module);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--labels") == 0) {
        size_t capacity = 2u * 1024u * 1024u;
        uint8_t *module = malloc(capacity);
        if (!module) return 1;
        size_t size = fread(module, 1, capacity, stdin);
        if (ferror(stdin)) { free(module); return 1; }
        for (unsigned i = 0; i < 0x2f8u / 8u; ++i) {
            char label[128] = {0};
            (void)captive_shop_label(module, size, i, label, sizeof(label));
            puts(label);
        }
        free(module);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--available") == 0) {
        unsigned base, mission, shop;
        while (scanf("%u %u %u", &base, &mission, &shop) == 3) {
            if (base > 65535u || mission > 65535u || shop > 9u) return 1;
            CaptiveShopRecord r = {.base = (uint16_t)base};
            printf("%u\n", (unsigned)captive_shop_available(r, (uint16_t)mission, shop));
        }
        return ferror(stdin) ? 1 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--quote") == 0) {
        unsigned base, increment, flags, mission, selection, variant;
        while (scanf("%u %u %u %u %u %u", &base, &increment, &flags,
                     &mission, &selection, &variant) == 6) {
            if ((base | increment | flags | mission | selection | variant) > 65535u) return 1;
            CaptiveShopRecord record = {0u, (uint16_t)base, (uint16_t)increment, (uint16_t)flags};
            printf("%u\n", (unsigned)captive_shop_quote(record, (uint16_t)mission,
                                                         (uint16_t)selection, (uint16_t)variant));
        }
        return ferror(stdin) ? 1 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--activate") == 0) {
        unsigned selected;
        while (scanf("%u", &selected) == 1) {
            if (selected > 4u) return 1;
            CaptiveComputer computer = {.panel = 1u, .page = 4u, .selected_entry = (uint8_t)selected};
            (void)captive_computer_activate_entry(&computer);
            printf("%u %u %u\n", (unsigned)computer.page, (unsigned)computer.droid_entry,
                   (unsigned)computer.selected_entry);
        }
        return ferror(stdin) ? 1 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--selection") == 0) {
        unsigned selected;
        int x, y;
        while (scanf("%u %d %d", &selected, &x, &y) == 3) {
            if (selected > 4u) return 1;
            CaptiveComputer computer = {.panel = 1u, .page = 4u, .selected_entry = (uint8_t)selected};
            (void)captive_computer_pointer(&computer, x, y);
            printf("%u %u %u\n", (unsigned)computer.panel, (unsigned)computer.page,
                   (unsigned)computer.selected_entry);
        }
        return ferror(stdin) ? 1 : 0;
    }
    if (argc != 1) return 1;
    unsigned page;
    int x, y;
    while (scanf("%u %d %d", &page, &x, &y) == 3) {
        if (page > 9u) return 1;
        CaptiveComputer computer = {1u, (uint8_t)page};
        (void)captive_computer_pointer(&computer, x, y);
        printf("%u %u\n", (unsigned)computer.panel, (unsigned)computer.page);
    }
    return ferror(stdin) ? 1 : 0;
}
