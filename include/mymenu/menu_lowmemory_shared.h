#pragma once

// Shared 'low-memory' modulation controls: one "Amounts and range" item and one row per modulation slot,
// created once and added to every page that edits parameters this way. A ParameterMenuItemSelector picks the
// parameter, and the LowMemorySwitcherMenuItem after it points the shared controls at that parameter when the
// page is drawn. Used by the CV output channel pages and the BeatStep page.

#ifdef ENABLE_SCREEN

#include "mymenu_items/ParameterMenuItems_lowmemory.h"

// Ensure shared lowmemory controls (parameter_amount_controls + slot_rows) exist.
// Safe to call multiple times; creates missing controls on first call only.
// Does NOT add them to any menu — the caller does that.
inline void ensure_shared_lowmemory_controls() {
    if (lowmemory_controls.parameter_amount_controls == nullptr)
        lowmemory_controls.parameter_amount_controls = new ParameterMenuItem("Amounts and range", &lowmemory_controls.parameter, false);

    for (uint_fast8_t i = 0; i < MAX_SLOT_CONNECTIONS; i++) {
        if (lowmemory_controls.slot_rows[i] == nullptr) {
            char slot_label[MAX_SLOT_LABEL_LENGTH];
            snprintf(slot_label, sizeof(slot_label), "Modulation Slot %i", (int)(i + 1));
            lowmemory_controls.slot_rows[i] = new ParameterModSlotRow(slot_label, &lowmemory_controls.parameter, i);
        }
        if (i > 0) lowmemory_controls.slot_rows[i - 1]->link_next(lowmemory_controls.slot_rows[i]);
    }
}

// Add a parameter selector and the shared controls for a list of parameters to a page's items.
inline void add_lowmemory_parameter_controls(
    MenuItemList *items,
    const char *selector_label,
    ParameterList *parameters,
    int_fast16_t default_fg = C_WHITE
) {
    ensure_shared_lowmemory_controls();

    ParameterMenuItemSelector *selector = new ParameterMenuItemSelector(selector_label, parameters);
    items->add(selector);
    items->add(new LowMemorySwitcherMenuItem((char *)"", parameters, selector, default_fg));
    items->add(lowmemory_controls.parameter_amount_controls);
    for (uint_fast8_t i = 0; i < MAX_SLOT_CONNECTIONS; i++) {
        items->add(lowmemory_controls.slot_rows[i]);
    }
}

#endif
