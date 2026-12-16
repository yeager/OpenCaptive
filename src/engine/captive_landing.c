#include "holamap.h"

bool holamap_landing_handoff_under_cursor(
    const Holamap *hm, uint16_t *point_index,
    CaptiveNavigationSurfaceSelection *selection,
    CaptiveNavigationGmHandoff *handoff) {
    uint16_t index;
    CaptiveNavigationSurfaceSelection selected;
    CaptiveNavigationGmHandoff child;
    if (!hm || !point_index || !selection || !handoff || hm->seed > UINT16_MAX ||
        !holamap_landing_target_under_cursor(hm, &index))
        return false;
    CaptiveNavigationPointMetadata marker = index <= CAPTIVE_NAVIGATION_POINT_A_COUNT
        ? hm->navigation_points.metadata_a[index - 1u]
        : hm->navigation_points.metadata_b[index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u];
    if (!captive_navigation_surface_selection((uint16_t)hm->seed, index, 0u,
                                              marker.type, marker.flags, &selected) ||
        !captive_navigation_gm_handoff(&selected, &child))
        return false;
    *point_index = index;
    *selection = selected;
    *handoff = child;
    return true;
}

