#ifndef CAPTIVE_SHOP_H
#define CAPTIVE_SHOP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* CAPPO's shop price routine reads an eight-byte catalogue record.
 * The catalogue is supplied by the locally authenticated game module. */
typedef struct {
    uint16_t identity, base, increment, flags;
} CaptiveShopRecord;

bool captive_shop_record(const uint8_t *module, size_t size, unsigned index,
                         CaptiveShopRecord *record);
uint16_t captive_shop_quote(CaptiveShopRecord record, uint16_t mission,
                            uint16_t selection, uint16_t variant);
bool captive_shop_available(CaptiveShopRecord record, uint16_t mission, unsigned shop);
/* Resolve the catalogue text through CAPPO's B414 record walk. */
bool captive_shop_label(const uint8_t *module, size_t size, unsigned index,
                        char *label, size_t capacity);
/* Build the four-byte held inventory record produced by CAPPO ACFC. */
bool captive_shop_component(const uint8_t *module, size_t size, unsigned index,
                            uint16_t selection, uint16_t variant, uint8_t raw[4]);
/* CAPPO's available selection range and variant bitset for the Buy pages. */
unsigned captive_shop_selection_limit(uint16_t mission, unsigned shop);
uint8_t captive_shop_variant_mask(const uint8_t *module, size_t size,
                                 unsigned index, uint16_t selection, uint16_t mission, unsigned shop);
/* Decode a held inventory record using CAPPO 6239. */
bool captive_shop_decode(const uint8_t raw[4], unsigned *index,
                         uint16_t *selection, uint16_t *variant);
/* CAPPO's condition-dependent offer for an inventory record. */
uint16_t captive_shop_sell_quote(const uint8_t *module, size_t size, const uint8_t raw[4],
                                 uint16_t mission, unsigned shop);
/* CAPPO's condition-dependent repair cost. Zero means no repair is offered. */
uint16_t captive_shop_repair_quote(const uint8_t *module, size_t size, const uint8_t raw[4],
                                   uint16_t mission, unsigned shop);
bool captive_shop_repair(const uint8_t *module, size_t size, uint8_t raw[4]);

#endif
