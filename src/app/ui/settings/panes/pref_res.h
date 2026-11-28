#pragma once

#include "pref_obj.h"

lv_obj_t *pref_dropdown_res(lv_obj_t *parent, int native_w, int native_h, int max_w, int max_h,
                            int *w_value, int *h_value);

/** Show the width and height the dropdown points at again, after they were changed elsewhere. */
void pref_dropdown_res_sync(lv_obj_t *dropdown);
