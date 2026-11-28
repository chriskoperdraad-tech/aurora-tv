#pragma once

#include "lvgl.h"

/**
 * Eigen variant: "Obsidian Cinema" palette from Nightjar (Rubylight client/design/tokens.json, GPL-3.0).
 * Near-black neutral surfaces; amber only for Play, focus and selection.
 */
#define ML_COLOR_BG           0x050608 /* color.canvasTv */
#define ML_COLOR_SURFACE      0x101218 /* color.surface */
#define ML_COLOR_SURFACE_ALT  0x181B24 /* color.surfaceHigh */
#define ML_COLOR_SURFACE_HI   0x222632 /* color.surfaceHighest */
#define ML_COLOR_BORDER       0x2E3341 /* color.surfaceBright, used as hairline */
#define ML_COLOR_PRIMARY      0xF5B041 /* color.moon: the amber accent */
/** Selection container: dark amber (tint.selected.fill without its alpha), text ML_COLOR_ON_SELECTED. */
#define ML_COLOR_PRIMARY_DIM  0x6B4708
/** Focus ring (focus.ringColor): a lighter amber so focus still reads on selected items. */
#define ML_COLOR_FOCUS        0xFFB94D
#define ML_COLOR_TEXT         0xF5F7FA /* color.label */
#define ML_COLOR_TEXT_MUTED   0xC7CDD9 /* color.labelSecondary */
/** Ink on an amber fill (color.onMoon). */
#define ML_COLOR_ON_ACCENT    0x1A1000
/** Text on the selection container (color.onSelected). */
#define ML_COLOR_ON_SELECTED  0xFFD591

static inline lv_color_t ml_color_hex(uint32_t c) {
    return lv_color_hex(c);
}
