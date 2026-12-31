#ifndef CAPTIVE_CAPPO_DESCRIPTORS_H
#define CAPTIVE_CAPPO_DESCRIPTORS_H

#include "captive_dos_descriptor.h"
#include "captive_dos_map.h"

/* Runtime records decoded from the authenticated local CAPPO load module.
 * No original descriptor records are included in the repository. */
#define CAPTIVE_CAPPO_DESCRIPTOR_COUNT 959

extern CaptiveDosDescriptor captive_cappo_descriptors[
    CAPTIVE_CAPPO_DESCRIPTOR_COUNT];

/* The caller must authenticate the executable before passing its load module.
 * Failure clears the previous table. */
bool captive_cappo_descriptors_load(const uint8_t *module, size_t size);
bool captive_cappo_descriptors_ready(void);
/* Original CAPPO 2D09 draw records, decoded from the local load module. */
bool captive_cappo_dispatch_record(size_t ordinal, CaptiveDosDispatchRecord *out);

#endif
