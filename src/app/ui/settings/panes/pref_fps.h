#pragma once

#include "pref_obj.h"

lv_obj_t *pref_dropdown_fps(lv_obj_t *parent, const int *options, int max, int *value, int *refresh_rate_x100);

/** Show the frame rate the dropdown points at again, after it was changed elsewhere. */
void pref_dropdown_fps_sync(lv_obj_t *dropdown);
