#include "lvgl/lv_sdl_drv_input.h"

#include <SDL.h>

#include "app.h"
#include "stream/session.h"
#include "stream/session_events.h"
#include "ui/root.h"
#include "ui/ui_input.h"
#include "lv_gridview.h"

static void sdl_input_read(lv_indev_drv_t *drv, lv_indev_data_t *data);

static bool wheel_handle_gridview(app_ui_input_t *input, const SDL_MouseWheelEvent *wheel) {
    if (wheel->y == 0) {
        return false;
    }
    lv_group_t *group = app_input_get_group(input);
    if (group == NULL) {
        return false;
    }
    lv_obj_t *focused = lv_group_get_focused(group);
    if (focused == NULL || !lv_obj_check_type(focused, &lv_gridview_class)) {
        return false;
    }
    lv_obj_t *parent = lv_obj_get_parent(focused);
    if (parent != NULL && (lv_obj_get_scroll_dir(parent) & LV_DIR_HOR)) {
        /* The home shelf: one row that scrolls sideways. Paging a row would jump to the last
         * cover, so step one cover, the same way round as paging below (y > 0: back).
         * Give the cover its ring: the wheel is key-like, and lv_gridview_focus() only sets
         * FOCUS_KEY for a real keypress. */
        int index = lv_gridview_get_focused_index(focused);
        index = index < 0 ? 0 : index + (wheel->y > 0 ? -1 : 1);
        if (lv_gridview_focus(focused, index)) {
            lv_obj_t *item = lv_gridview_get_item_view(focused, index);
            if (item != NULL) {
                lv_obj_add_state(item, LV_STATE_FOCUS_KEY);
            }
        }
        return true;
    }
    /* Wheel up (y > 0 on webOS Magic Remote) pages toward earlier items. */
    lv_gridview_page(focused, wheel->y < 0);
    return true;
}

/* Scroll the nearest vertical scrollable ancestor (with room to scroll) of obj. */
static bool wheel_scroll_ancestor(lv_obj_t *obj, const SDL_MouseWheelEvent *wheel) {
    for (lv_obj_t *scrollable = obj; scrollable != NULL; scrollable = lv_obj_get_parent(scrollable)) {
        if (!lv_obj_has_flag(scrollable, LV_OBJ_FLAG_SCROLLABLE) ||
            !(lv_obj_get_scroll_dir(scrollable) & LV_DIR_VER)) {
            continue;
        }
        const lv_coord_t overflow = lv_obj_get_scroll_top(scrollable) + lv_obj_get_scroll_bottom(scrollable);
        if (overflow <= 0) {
            continue;
        }
        /* Confirmed inverted on-device with the original mapping. Match
         * wheel_handle_gridview's convention: wheel down (y > 0) reveals
         * further/later content, same direction as paging forward. */
        const lv_coord_t step = LV_MAX(lv_dpx(48), lv_obj_get_height(scrollable) / 6);
        const lv_coord_t dy = (wheel->y > 0) ? step : -step;
        /* LV_ANIM_OFF: track wheel input directly instead of queuing a
         * ~200-400ms animated hop per tick, which felt sluggish/laggy
         * when scrolling quickly (browser/native scrolling doesn't
         * animate each discrete wheel tick either). */
        lv_obj_scroll_by_bounded(scrollable, 0, dy, LV_ANIM_OFF);
        return true;
    }
    return false;
}

/**
 * Scroll what the Magic Remote points at, else the nearest vertical scrollable ancestor of the
 * focused object. Prevents the wheel from driving LVGL encoder focus navigation on settings
 * panes and host lists. Pointer first: in Settings the focus could sit outside the list
 * (wheel did nothing until a popup had been opened and closed).
 */
static bool wheel_handle_scrollable(app_ui_input_t *input, const SDL_MouseWheelEvent *wheel) {
    if (wheel->y == 0) {
        return false;
    }
    if ((app_ui_get_input_mode(input) & UI_INPUT_MODE_POINTER_FLAG) && input->pointer.indev != NULL) {
        lv_point_t point;
        lv_indev_get_point(input->pointer.indev, &point);
        lv_obj_t *under = lv_indev_search_obj(lv_layer_top(), &point);
        if (under == NULL) {
            under = lv_indev_search_obj(lv_scr_act(), &point);
        }
        if (under != NULL && wheel_scroll_ancestor(under, wheel)) {
            return true;
        }
    }
    lv_group_t *group = app_input_get_group(input);
    if (group == NULL) {
        return false;
    }
    lv_obj_t *focused = lv_group_get_focused(group);
    return focused != NULL && wheel_scroll_ancestor(focused, wheel);
}

int lv_sdl_init_wheel(lv_indev_drv_t *drv, app_ui_input_t *input) {
    lv_indev_drv_init(drv);
    drv->user_data = input;
    drv->type = LV_INDEV_TYPE_ENCODER;
    drv->read_cb = sdl_input_read;

    return 0;
}

static void sdl_input_read(lv_indev_drv_t *drv, lv_indev_data_t *data) {
    app_ui_input_t *input = drv->user_data;
    SDL_Event e;
    data->state = LV_INDEV_STATE_RELEASED;
    data->enc_diff = 0;
    if (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_MOUSEWHEEL, SDL_MOUSEWHEEL)) {
        app_t *app = input->ui->app;
        if (app->session != NULL && !ui_should_block_input()) {
            session_handle_input_event(app->session, &e);
        } else if (wheel_handle_gridview(input, &e.wheel)) {
            /* Page the game grid; do not move group focus or scroll parents. */
        } else if (wheel_handle_scrollable(input, &e.wheel)) {
            /* Scroll settings / host lists instead of changing focus. */
        } else if (e.wheel.y != 0) {
            /* Encoder scroll only: never set PRESSED — that triggers LVGL "encoder button" clicks. */
            /* Fallback for lists that fit without overflow (wheel_handle_scrollable above only
             * fires when there's actual scroll room). Match wheel_handle_gridview's convention:
             * wheel down (y > 0) should move focus forward/down (positive enc_diff). */
            data->enc_diff = (e.wheel.y > 0) ? 1 : -1;
        }
    }
    data->continue_reading = false;
}
