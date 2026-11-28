//
// Created by Mariotaku on 2021/08/31.
//

#include "app.h"
#include "appitem.view.h"
#include "apps.controller.h"
#include "launcher.controller.h"
#include "ui/streaming/streaming.controller.h"

#include "coverloader.h"
#include "backend/apploader/apploader.h"
#include <errors.h>
#include <assert.h>

#include "lvgl/lv_ext_utils.h"
#include "lvgl/util/lv_app_utils.h"
#include "lv_gridview.h"

#include "util/user_event.h"
#include "util/i18n.h"
#include "pair.dialog.h"
#include "ui/common/progress_dialog.h"

#include "lvgl/theme/lv_theme_moonlight_colors.h"
#include "res.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One shelf: the grid gets this many fixed-width columns inside a container that scrolls
 * sideways (lv_gridview only scrolls vertically). Apps past it start a second row. */
#define SHELF_MAX_COLUMNS 64
/* The ambient is the whole cover squashed and blurred by the cover loader at this size
 * (COVERLOADER_AMBIENT_FLAG), then zoomed about 3x over the screen. */
#define AMBIENT_W 640
#define AMBIENT_H 360

typedef void (*action_cb_t)(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index);

static lv_obj_t *apps_view(lv_fragment_t *self, lv_obj_t *container);

static void on_view_created(lv_fragment_t *self, lv_obj_t *view);

static void obj_will_delete(lv_fragment_t *self, lv_obj_t *obj);

static void on_destroy_view(lv_fragment_t *self, lv_obj_t *view);

static bool on_event(lv_fragment_t *self, int code, void *userdata);

static void host_info_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata);

static void send_wol_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata);

static void on_host_updated(const uuidstr_t *uuid, void *userdata);

static void on_host_removed(const uuidstr_t *uuid, void *userdata);

static void item_click_cb(lv_event_t *event);

static void item_longpress_cb(lv_event_t *event);

static void launcher_launch_game(apps_fragment_t *controller, const apploader_item_t *app);

static void launcher_toggle_fav(apps_fragment_t *controller, const apploader_item_t *app);

static void launcher_toggle_hidden(apps_fragment_t *controller, const apploader_item_t *app);

static void launcher_quit_game(apps_fragment_t *controller);

static void applist_focus_enter(lv_event_t *event);

static void applist_focus_leave(lv_event_t *event);

static void gridview_focus_with_key_state(lv_obj_t *grid, int idx);

static void update_view_state(apps_fragment_t *controller);

static void appitem_bind(apps_fragment_t *controller, lv_obj_t *item, apploader_item_t *app);

static int adapter_item_count(lv_obj_t *, void *data);

static lv_obj_t *adapter_create_view(lv_obj_t *parent);

static void adapter_bind_view(lv_obj_t *, lv_obj_t *, void *data, int position);

static void quitgame_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata);

static void apps_controller_ctor(lv_fragment_t *self, void *args);

static void apps_controller_dtor(lv_fragment_t *self);

static void appload_started(void *userdata);

static void appload_loaded(apploader_list_t *apps, void *userdata);

static void appload_errored(int code, const char *error, void *userdata);

static void quit_dialog_cb(lv_event_t *event);

static void actions_click_cb(lv_event_t *event);

static void action_cb_wol(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index);

static void action_cb_host_reload(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index);

static void action_cb_pair(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index);

static void update_grid_config(apps_fragment_t *controller);

static void applist_item_focused(lv_event_t *event);

static void hero_update(apps_fragment_t *controller, const apploader_item_t *app);

static void hero_refresh_focused(apps_fragment_t *controller);

static void game_page_open(apps_fragment_t *fragment, int app_id);

static void game_page_close(apps_fragment_t *fragment);

static void game_page_action_cb(lv_event_t *event);

static void game_page_key_cb(lv_event_t *event);

static void game_page_cancel_cb(lv_event_t *event);

static void set_actions(apps_fragment_t *controller, const char **labels, const action_cb_t *callbacks);

/**
 *
 * @param old_list
 * @param new_list
 * @param num_changes number of changes. It will be assigned to -1 if the whole dataset has been changed.
 * @return Allocated array of changes. It should be freed by caller.
 */
static lv_gridview_data_change_t *apps_list_detect_change(const apploader_list_t *old_list,
                                                          const apploader_list_t *new_list, int *num_changes);

static void applist_key_preprocess(lv_event_t *event);

static void show_progress(apps_fragment_t *fragment);

static void show_ok(apps_fragment_t *fragment);

static void show_error(apps_fragment_t *fragment, const char *title, const char *hint, const char *detail);

static int apps_raw_visible_count(apps_fragment_t *controller, apploader_list_t *list);

static apps_fragment_t *current_instance = NULL;

const static lv_gridview_adapter_t apps_adapter = {
        .item_count = adapter_item_count,
        .create_view = adapter_create_view,
        .bind_view = adapter_bind_view,
};
const static pcmanager_listener_t pc_listeners = {
        .updated = on_host_updated,
        .removed = on_host_removed,
};

const lv_fragment_class_t apps_controller_class = {
        .constructor_cb = apps_controller_ctor,
        .destructor_cb = apps_controller_dtor,
        .create_obj_cb = apps_view,
        .obj_will_delete_cb = obj_will_delete,
        .obj_created_cb = on_view_created,
        .obj_deleted_cb = on_destroy_view,
        .event_cb = on_event,
        .instance_size = sizeof(apps_fragment_t),
};

static const char *action_labels_offline[] = {translatable("Wake"), translatable("Retry"), ""};
static const action_cb_t action_callbacks_offline[] = {action_cb_wol, action_cb_host_reload};
static const char *action_labels_error[] = {translatable("Retry"), ""};
static const action_cb_t action_callbacks_error[] = {action_cb_host_reload};
static const char *actions_unpaired[] = {translatable("Pair"), ""};
static const action_cb_t action_callbacks_unpaired[] = {action_cb_pair};
static const char *actions_apps_none[] = {""};

static void apps_controller_ctor(lv_fragment_t *self, void *args) {
    apps_fragment_t *controller = (apps_fragment_t *) self;
    controller->apploader_cb.start = appload_started;
    controller->apploader_cb.data = appload_loaded;
    controller->apploader_cb.error = appload_errored;
    apps_fragment_arg_t *arg = args;
    controller->global = arg->global;
    controller->uuid = arg->host;
    controller->def_app = arg->def_app;
    controller->apploader = apploader_create(arg->global, &controller->uuid, &controller->apploader_cb, controller);
    controller->hero_app_id = -1;

    /* Hero title in Figtree 600, much larger than the theme's large font. */
    lv_ft_info_t info = {.name = "Figtree-600", .mem = res_figtree_600_data, .mem_size = res_figtree_600_size,
            .style = FT_FONT_STYLE_NORMAL, .weight = LV_DPX(40)};
    if (lv_ft_font_init(&info)) {
        controller->hero_font = info.font;
        controller->hero_font->fallback = lv_theme_get_font_large(NULL);
    }

    appitem_style_init(&controller->appitem_style);
}

static void apps_controller_dtor(lv_fragment_t *self) {
    apps_fragment_t *fragment = (apps_fragment_t *) self;
    appitem_style_deinit(&fragment->appitem_style);
    if (fragment->hero_font != NULL) {
        lv_ft_font_destroy(fragment->hero_font);
        fragment->hero_font = NULL;
    }
    apploader_destroy(fragment->apploader);
    if (fragment->apploader_apps != NULL) {
        apploader_list_free(fragment->apploader_apps);
    }
}

static lv_obj_t *apps_view(lv_fragment_t *self, lv_obj_t *container) {
    apps_fragment_t *controller = (apps_fragment_t *) self;
    lv_obj_t *view = lv_obj_create(container);
    lv_obj_remove_style_all(view);
    lv_obj_add_flag(view, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(view, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scroll_dir(view, LV_DIR_NONE);
    lv_obj_set_style_bg_color(view, ml_color_hex(ML_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(view, LV_OPA_COVER, 0);

    /* Ambient: filled by coverloader_display(); zoomed to cover the view in update_grid_config(). */
    lv_obj_t *ambient = controller->ambient = lv_img_create(view);
    lv_obj_add_flag(ambient, COVERLOADER_AMBIENT_FLAG);
    lv_obj_clear_flag(ambient, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_img_set_antialias(ambient, true);
    lv_obj_center(ambient);

    /* Holds the ambient down to a dark backdrop that white text and the covers read over. */
    lv_obj_t *scrim = controller->scrim = lv_obj_create(view);
    lv_obj_remove_style_all(scrim);
    lv_obj_clear_flag(scrim, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, ml_color_hex(ML_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);

    lv_obj_t *hero = controller->hero = lv_obj_create(view);
    lv_obj_remove_style_all(hero);
    lv_obj_clear_flag(hero, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(hero, LV_PCT(80));
    lv_obj_set_height(hero, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(hero, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(hero, LV_DPX(6), 0);
    lv_obj_align(hero, LV_ALIGN_TOP_LEFT, LV_DPX(40), LV_DPX(32));

    lv_obj_t *hero_title = controller->hero_title = lv_label_create(hero);
    lv_obj_set_width(hero_title, LV_PCT(100));
    lv_label_set_long_mode(hero_title, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(hero_title, controller->hero_font != NULL ? controller->hero_font
                                                                          : lv_theme_get_font_large(hero), 0);
    lv_obj_set_style_text_color(hero_title, ml_color_hex(ML_COLOR_TEXT), 0);
    lv_label_set_text(hero_title, "");

    lv_obj_t *hero_facts = controller->hero_facts = lv_label_create(hero);
    lv_obj_set_style_text_font(hero_facts, lv_theme_get_font_normal(hero), 0);
    lv_obj_set_style_text_color(hero_facts, ml_color_hex(ML_COLOR_PRIMARY), 0);
    lv_label_set_text(hero_facts, "");

    lv_obj_t *hero_hint = controller->hero_hint = lv_label_create(hero);
    lv_obj_set_style_text_font(hero_hint, lv_theme_get_font_normal(hero), 0);
    lv_obj_set_style_text_color(hero_hint, ml_color_hex(ML_COLOR_TEXT_MUTED), 0);
    lv_label_set_text(hero_hint, "");

    /* The shelf scrolls sideways; the grid inside is as wide as all its columns. */
    lv_obj_t *shelf = controller->shelf = lv_obj_create(view);
    lv_obj_remove_style_all(shelf);
    lv_obj_add_flag(shelf, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(shelf, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLL_WITH_ARROW | LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(shelf, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(shelf, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_width(shelf, LV_PCT(100));
    lv_obj_align(shelf, LV_ALIGN_BOTTOM_LEFT, 0, -LV_DPX(24));

    lv_obj_t *applist = controller->applist = lv_gridview_create(shelf);
    lv_obj_add_flag(applist, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_scroll_dir(applist, LV_DIR_VER);
    lv_obj_clear_flag(applist, LV_OBJ_FLAG_SCROLL_WITH_ARROW);
    lv_obj_set_scrollbar_mode(applist, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_pad_hor(applist, LV_DPX(40), 0);
    lv_obj_set_style_pad_ver(applist, LV_DPX(12), 0);
    lv_obj_set_style_pad_gap(applist, LV_DPX(16), 0);
    lv_obj_set_style_radius(applist, 0, 0);
    lv_obj_set_style_border_side(applist, LV_BORDER_SIDE_NONE, 0);
    lv_obj_set_style_bg_opa(applist, LV_OPA_TRANSP, 0);
    lv_obj_set_style_anim_time(applist, 220, 0);
    lv_obj_align(applist, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_gridview_set_key_focus_clamp(applist, true);
    lv_obj_update_layout(applist);

    lv_gridview_set_adapter(applist, &apps_adapter);
    launcher_fragment_t *parent_controller = (launcher_fragment_t *) lv_fragment_get_parent(&controller->base);
    /* The launcher only collects group objects that are direct children of this view. */
    if (lv_obj_get_group(applist) != NULL) {
        lv_group_remove_obj(applist);
    }
    lv_group_add_obj(parent_controller->detail_group, applist);
    lv_obj_t *appload = controller->appload = lv_spinner_create(view, 1000, 60);
    lv_group_add_obj(parent_controller->detail_group, appload);
    lv_obj_add_flag(appload, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(appload, lv_dpx(60), lv_dpx(60));
    lv_obj_center(appload);

    lv_obj_t *apperror = controller->apperror = lv_obj_create(view);
    lv_obj_add_flag(apperror, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(apperror, LV_PCT(80), LV_PCT(60));
    lv_obj_center(apperror);
    lv_obj_set_flex_flow(apperror, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(apperror, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *errortitle = controller->errortitle = lv_label_create(apperror);
    lv_obj_set_width(errortitle, LV_PCT(100));
    lv_obj_set_style_text_font(errortitle, lv_theme_get_font_large(apperror), 0);
    lv_obj_t *errorlabel = controller->errorhint = lv_label_create(apperror);
    lv_obj_set_width(errorlabel, LV_PCT(100));
    lv_obj_t *errordetail = controller->errordetail = lv_label_create(apperror);
    lv_obj_set_style_border_width(errordetail, LV_DPX(2), 0);
    lv_obj_set_style_border_opa(errordetail, LV_OPA_50, 0);
    lv_obj_set_style_border_color(errordetail, lv_palette_main(LV_PALETTE_BLUE_GREY), 0);
    lv_obj_set_style_pad_all(errordetail, LV_DPX(10), 0);
    lv_obj_set_style_radius(errordetail, LV_DPX(20), 0);
    lv_obj_set_width(errordetail, LV_PCT(100));
    lv_obj_set_flex_grow(errordetail, 1);

    lv_obj_t *actions = controller->actions = lv_btnmatrix_create(apperror);
    lv_obj_set_style_outline_width(actions, 0, 0);
    lv_obj_set_style_outline_width(actions, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_pad_all(actions, LV_DPX(5), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_side(actions, LV_BORDER_SIDE_NONE, 0);
    const lv_font_t *font = lv_obj_get_style_text_font(actions, LV_PART_ITEMS);
    lv_obj_set_height(actions, lv_font_get_line_height(font) + LV_DPI_DEF / 10 + LV_DPX(5) * 2);
    lv_obj_set_style_max_width(actions, LV_PCT(100), 0);
    lv_obj_add_flag(actions, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_btnmatrix_set_btn_ctrl_all(actions, LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT);

    set_actions(controller, actions_apps_none, NULL);

    return view;
}

static void on_view_created(lv_fragment_t *self, lv_obj_t *view) {
    LV_UNUSED(view);
    apps_fragment_t *controller = (apps_fragment_t *) self;
    controller->coverloader = coverloader_new(controller->global);
    pcmanager_register_listener(pcmanager, &pc_listeners, controller);
    lv_obj_t *applist = controller->applist;
    lv_obj_add_event_cb(applist, item_click_cb, LV_EVENT_SHORT_CLICKED, controller);
    lv_obj_add_event_cb(applist, item_longpress_cb, LV_EVENT_LONG_PRESSED, controller);
    lv_obj_add_event_cb(applist, applist_focus_enter, LV_EVENT_FOCUSED, controller);
    lv_obj_add_event_cb(applist, applist_focus_leave, LV_EVENT_DEFOCUSED, controller);
    lv_obj_add_event_cb(applist, applist_focus_leave, LV_EVENT_LEAVE, controller);
    lv_obj_add_event_cb(applist, applist_item_focused, LV_EVENT_FOCUSED, controller);
    lv_obj_add_event_cb(applist, applist_key_preprocess, LV_EVENT_KEY | LV_EVENT_PREPROCESS, controller);
    lv_obj_add_event_cb(controller->actions, actions_click_cb, LV_EVENT_VALUE_CHANGED, controller);

    update_grid_config(controller);
    lv_obj_set_user_data(controller->applist, controller);

    const SERVER_STATE *state = pcmanager_state(pcmanager, &controller->uuid);
    if (state != NULL && state->code != SERVER_STATE_QUERYING) {
        pcmanager_request_update(pcmanager, &controller->uuid, host_info_cb, NULL);
        if (state->code == SERVER_STATE_AVAILABLE) {
            apploader_load(controller->apploader);
        }
    }
    current_instance = controller;
    if (controller->apploader_apps != NULL) {
        /* View recreated while the fragment kept its list: show it
         * while the reload runs. update_view_state() leaves LOADING-with-a-list alone,
         * which would otherwise keep an empty grid under the spinner and error panel. */
        lv_gridview_set_data(controller->applist, controller->apploader_apps);
        show_ok(controller);
    }
    update_view_state(controller);
}

static void obj_will_delete(lv_fragment_t *self, lv_obj_t *obj) {
    LV_UNUSED(obj);
    apps_fragment_t *fragment = (apps_fragment_t *) self;
    game_page_close(fragment);
    apploader_cancel(fragment->apploader);
    fragment->def_app = 0;
}

static void update_grid_config(apps_fragment_t *controller) {
    lv_obj_t *applist = controller->applist;
    if (!applist) {
        return;
    }
    lv_obj_t *view = lv_obj_get_parent(controller->shelf);
    lv_obj_update_layout(view);
    lv_coord_t view_w = lv_obj_get_width(view);
    lv_coord_t view_h = lv_obj_get_height(view);
    if (view_w <= 0) {
        view_w = lv_disp_get_hor_res(NULL);
    }
    if (view_h <= 0) {
        view_h = lv_disp_get_ver_res(NULL);
    }
    lv_coord_t pad_l = lv_obj_get_style_pad_left(applist, 0);
    lv_coord_t pad_r = lv_obj_get_style_pad_right(applist, 0);
    lv_coord_t pad_t = lv_obj_get_style_pad_top(applist, 0);
    lv_coord_t pad_b = lv_obj_get_style_pad_bottom(applist, 0);
    lv_coord_t gap_col = lv_obj_get_style_pad_column(applist, 0);

    /* Covers take a bit under half the height, at the 3:4 shape of the cover art (600 × 800). */
    lv_coord_t item_height = view_h * 44 / 100;
    lv_coord_t col_width = item_height * 600 / 800;
    if (col_width < LV_DPX(40)) {
        col_width = LV_DPX(40);
        item_height = col_width * 800 / 600;
    }
    /* lv_coord_t is 16-bit: keep the grid's total width well inside it. */
    int col_count = SHELF_MAX_COLUMNS;
    while (col_count > 8 && (int32_t) pad_l + pad_r + (int32_t) col_count * (col_width + gap_col) > 30000) {
        col_count--;
    }
    controller->col_count = col_count;
    controller->col_width = col_width;
    controller->col_height = item_height;

    lv_coord_t grid_w = (lv_coord_t) (pad_l + pad_r + col_count * col_width + (col_count - 1) * gap_col);
    lv_coord_t grid_h = (lv_coord_t) (pad_t + pad_b + item_height);
    lv_obj_set_size(applist, grid_w, grid_h);
    lv_obj_set_height(controller->shelf, grid_h);
    lv_gridview_set_config(applist, col_count, item_height, LV_GRID_ALIGN_CENTER, LV_GRID_ALIGN_CENTER);

    /* Zoom the ambient (AMBIENT_W × AMBIENT_H) until it covers the whole view. */
    uint32_t zoom_w = (uint32_t) view_w * LV_IMG_ZOOM_NONE / AMBIENT_W + 1;
    uint32_t zoom_h = (uint32_t) view_h * LV_IMG_ZOOM_NONE / AMBIENT_H + 1;
    uint32_t zoom = LV_MAX(zoom_w, zoom_h);
    lv_img_set_zoom(controller->ambient, (uint16_t) LV_MIN(zoom, 65535));

    controller->appitem_style.defcover_src.header.w = col_width;
    controller->appitem_style.defcover_src.header.h = item_height;
}

static void on_destroy_view(lv_fragment_t *self, lv_obj_t *view) {
    LV_UNUSED(view);
    current_instance = NULL;
    apps_fragment_t *controller = (apps_fragment_t *) self;
    controller->show_hidden_apps = false;
    pcmanager_unregister_listener(pcmanager, &pc_listeners);
    coverloader_unref(controller->coverloader);
}

static bool on_event(lv_fragment_t *self, int code, void *userdata) {
    LV_UNUSED(userdata);
    apps_fragment_t *controller = (apps_fragment_t *) self;
    switch (code) {
        case USER_SIZE_CHANGED: {
            update_grid_config(controller);
            lv_gridview_rebind(controller->applist);
            break;
        }
        case USER_SHOW_HIDDEN_APPS: {
            ui_userevent_t *event = userdata;
            if (uuidstr_t_equals_t(&controller->uuid, event->data1)) {
                controller->show_hidden_apps = true;
                apploader_load(controller->apploader);
            }
            free(event->data1);
            return true;
        }
        default:
            break;
    }
    return false;
}

static void on_host_updated(const uuidstr_t *uuid, void *userdata) {
    apps_fragment_t *controller = (apps_fragment_t *) userdata;
    if (controller != current_instance) { return; }
    if (!uuidstr_t_equals_t(&controller->uuid, uuid)) { return; }
    const SERVER_STATE *state = pcmanager_state(pcmanager, uuid);
    if (state == NULL) { return; }
    if (state->code == SERVER_STATE_AVAILABLE) {
        apploader_load(controller->apploader);
    }
    update_view_state(controller);
}

static void on_host_removed(const uuidstr_t *uuid, void *userdata) {
    apps_fragment_t *controller = (apps_fragment_t *) userdata;
    if (!uuidstr_t_equals_t(&controller->uuid, uuid)) { return; }
    lv_fragment_del((lv_fragment_t *) controller);
}

static void host_info_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata) {
    LV_UNUSED(userdata);
    apps_fragment_t *controller = current_instance;
    if (controller == NULL) { return; }
    if (!uuidstr_t_equals_t(&controller->uuid, uuid)) { return; }
    if (!controller->base.managed->obj_created) { return; }
    lv_btnmatrix_clear_btn_ctrl_all(controller->actions, LV_BTNMATRIX_CTRL_DISABLED);
}

static void send_wol_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata) {
    LV_UNUSED(userdata);
    apps_fragment_t *controller = current_instance;
    if (controller == NULL) { return; }
    if (!uuidstr_t_equals_t(&controller->uuid, uuid)) { return; }
    if (!controller->base.managed->obj_created) { return; }
    lv_btnmatrix_clear_btn_ctrl_all(controller->actions, LV_BTNMATRIX_CTRL_DISABLED);
    const SERVER_STATE *state = pcmanager_state(pcmanager, &controller->uuid);
    if (state == NULL) { return; }
    if (state->code & SERVER_STATE_ONLINE || result != GS_OK) { return; }
    pcmanager_request_update(pcmanager, &controller->uuid, host_info_cb, NULL);
}

static void update_view_state(apps_fragment_t *controller) {
    if (controller != current_instance) { return; }
    if (!controller->base.managed->obj_created || controller->base.managed->destroying_obj) { return; }
    launcher_fragment_t *parent_controller = (launcher_fragment_t *) lv_fragment_get_parent(&controller->base);
    parent_controller->detail_changing = true;
    const SERVER_STATE *state = pcmanager_state(pcmanager, &controller->uuid);
    if (state == NULL) {
        parent_controller->detail_changing = false;
        return;
    }
    switch (state->code) {
        case SERVER_STATE_NONE:
        case SERVER_STATE_QUERYING: {
            // waiting to load server info
            show_progress(controller);
            break;
        }
        case SERVER_STATE_AVAILABLE: {
            switch (apploader_state(controller->apploader)) {
                case APPLOADER_STATE_LOADING: {
                    // is loading apps
                    if (controller->apploader_apps) {
                        break;
                    }
                    show_progress(controller);
                    break;
                }
                case APPLOADER_STATE_ERROR: {
                    // apploader has error
                    show_error(controller, locstr("Failed to load apps"),
                               locstr("Press \"Retry\" to load again.\n\nRestart your computer if error persists."),
                               controller->apploader_error);

                    set_actions(controller, action_labels_error, action_callbacks_error);
                    lv_group_focus_obj(controller->actions);
                    lv_obj_add_state(controller->actions, LV_STATE_FOCUS_KEY);
                    break;
                }
                case APPLOADER_STATE_IDLE: {
                    // has apps
                    show_ok(controller);
                    break;
                }
            }
            break;
        }
        case SERVER_STATE_NOT_PAIRED: {
            show_error(controller, locstr("Not paired"),
                       locstr("Press \"Pair\" to pair this host with your account."),
                       NULL);

            set_actions(controller, actions_unpaired, action_callbacks_unpaired);
            lv_group_focus_obj(controller->actions);
            lv_obj_add_state(controller->actions, LV_STATE_FOCUS_KEY);
            break;
        }
        case SERVER_STATE_ERROR: {
            // server has error
            show_error(controller, locstr("Host error"),
                       locstr("Press \"Retry\" to load again.\n\nRestart your computer if error persists."),
                       state->error.errmsg);

            set_actions(controller, action_labels_error, action_callbacks_error);
            lv_group_focus_obj(controller->actions);
            lv_obj_add_state(controller->actions, LV_STATE_FOCUS_KEY);
            break;
        }
        case SERVER_STATE_OFFLINE: {
            // server has error
            show_error(controller, locstr("Offline"),
                       locstr("Press \"Wake\" to send Wake-on-LAN packet to turn the computer on if it supports this feature, "
                              "press \"Retry\" to connect again.\n\n"
                              "Try restart your computer if these doesn't work."),
                       NULL);

            set_actions(controller, action_labels_offline, action_callbacks_offline);
            lv_btnmatrix_clear_btn_ctrl(controller->actions, 0, LV_BTNMATRIX_CTRL_DISABLED);
            lv_group_focus_obj(controller->actions);
            lv_obj_add_state(controller->actions, LV_STATE_FOCUS_KEY);
            break;
        }
        default: {
            break;
        }
    }
    parent_controller->detail_changing = false;
}

static void show_progress(apps_fragment_t *fragment) {
    lv_obj_add_flag(fragment->applist, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->apperror, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(fragment->appload, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->actions, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_state(fragment->actions, LV_STATE_DISABLED);

    lv_group_focus_obj(fragment->appload);
    lv_obj_add_state(fragment->appload, LV_STATE_FOCUS_KEY);
}

static void show_ok(apps_fragment_t *fragment) {
    lv_obj_clear_flag(fragment->applist, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->apperror, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->appload, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->actions, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_state(fragment->actions, LV_STATE_DISABLED);

    if (lv_group_get_focused(lv_obj_get_group(fragment->applist)) != fragment->applist) {
        lv_group_focus_obj(fragment->applist);
    }
    /* show_ok() runs on every successful poll via update_view_state(), not
     * just on a genuine transition into this state. Only apply an explicit
     * item-level focus if the grid doesn't already have one -- unconditionally
     * re-focusing using focus_backup (which is only updated on blur, never
     * while the user is actively navigating inside the grid) was snapping
     * focus back to a stale position every ~10s regardless of where the user
     * had actually navigated to. This was the actual cause of the reported
     * "loses focus every ~10s" bug: a regression introduced in commit
     * 683e2404 ("Add fractional refresh support and input improvements"),
     * which added this unconditional refocus call -- upstream's show_ok()
     * has no such call at all. */
    if (lv_gridview_get_focused_index(fragment->applist) < 0) {
        int idx = fragment->focus_backup >= 0 ? fragment->focus_backup : 0;
        gridview_focus_with_key_state(fragment->applist, idx);
    }
}

static void show_error(apps_fragment_t *fragment, const char *title, const char *hint, const char *detail) {
    lv_obj_add_flag(fragment->appload, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(fragment->apperror, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fragment->applist, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(fragment->actions, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_state(fragment->actions, LV_STATE_DISABLED);

    lv_obj_set_style_opa(fragment->errordetail, detail ? LV_OPA_100 : LV_OPA_0, 0);
    lv_label_set_text_static(fragment->errortitle, title);
    lv_label_set_text_static(fragment->errorhint, hint);
}

static void appload_started(void *userdata) {
    apps_fragment_t *fragment = userdata;
    update_view_state(fragment);
}

static void appload_loaded(apploader_list_t *apps, void *userdata) {
    apps_fragment_t *fragment = userdata;
    if (!fragment->base.managed->obj_created || fragment->base.managed->destroying_obj) {
        return;
    }
    int num_changes = -1;
    lv_gridview_data_change_t *changes = apps_list_detect_change(fragment->apploader_apps, apps, &num_changes);

    /* Every poll that isn't a byte-for-byte identical list (e.g. the backend
     * returning apps in a new order) forces a full grid rebuild via
     * lv_gridview_set_data_advanced() below. lv_gridview itself already
     * refuses to recycle the currently-focused item's view during that
     * rebuild (see grid_recycle_item() in lv_gridview.c), so if the grid
     * currently owns input focus, that focus already survives on its own --
     * no action needed here.
     *
     * What still breaks is fragment->focus_backup, which is only updated when
     * focus *leaves* the grid (applist_focus_leave). If the grid doesn't
     * currently own focus (e.g. the user is on the top bar), that backup is a
     * raw index into the *old* list, which apps_list_detect_change() may have
     * just reordered -- so re-resolve it by app id before it's used to
     * restore focus later (show_ok / applist_focus_enter / apps_focus_rail).
     * We deliberately do NOT call lv_gridview_focus() here: doing so while
     * the grid already owns focus would fight the preservation above using
     * this same possibly-stale backup value, which is what caused focus to
     * visibly jump during normal browsing after the first pass at this fix. */
    if (num_changes != 0) {
        int live_focus = lv_gridview_get_focused_index(fragment->applist);
        if (live_focus < 0) {
            int prev_index = fragment->focus_backup;
            int focused_app_id = -1;
            if (fragment->apploader_apps != NULL && prev_index >= 0
                    && (size_t) prev_index < fragment->apploader_apps->count) {
                focused_app_id = fragment->apploader_apps->items[prev_index].base.id;
            }
            int new_index = 0;
            if (focused_app_id >= 0) {
                const apploader_item_t *found = apploader_list_item_by_id(apps, focused_app_id);
                if (found != NULL) {
                    new_index = (int) (found - apps->items);
                }
            }
            fragment->focus_backup = new_index;
        }
    }

    apploader_list_free(fragment->apploader_apps);
    fragment->apploader_apps = apps;

    lv_gridview_set_data_advanced(fragment->applist, apps, changes, num_changes);
    if (changes != NULL) {
        free(changes);
    }
    update_view_state(fragment);
    hero_refresh_focused(fragment);

    if (fragment->def_app > 0 && !fragment->def_app_launched) {
        fragment->def_app_launched = true;
        const apploader_item_t *app = NULL;
        for (int i = 0; i < apps->count; ++i) {
            if (apps->items[i].base.id == fragment->def_app) {
                app = &apps->items[i];
                break;
            }
        }
        if (app != NULL) {
            launcher_launch_game(fragment, app);
        }
    }
}

static void appload_errored(int code, const char *error, void *userdata) {
    LV_UNUSED(code);
    apps_fragment_t *fragment = userdata;
    fragment->apploader_error = error;
    update_view_state(fragment);
}

static void appitem_bind(apps_fragment_t *controller, lv_obj_t *item, apploader_item_t *app) {
    appitem_viewholder_t *holder = lv_obj_get_user_data(item);

    /* lv_gridview's fill_rows() rebinds every visible tile on every single
     * lv_gridview_set_data_advanced() call, including when the view wasn't
     * recycled and is already showing this exact app (e.g. every ~10s poll
     * that finds nothing changed). coverloader_display() unconditionally
     * cancels any in-flight load and kicks off a new one, which redraws the
     * cover art even when it's already correct -- that's what caused the
     * cover art to visibly flicker on every poll. Skip it when this view is
     * already displaying the right app's cover. */
    if (holder->app_id != app->base.id) {
        coverloader_display(controller->coverloader, &controller->uuid, app->base.id, item,
                            controller->col_width, controller->col_height);
    }
    lv_label_set_text(holder->title, app->base.name);

    int current_id = pcmanager_server_current_app(pcmanager, &controller->uuid);
    if (current_id == app->base.id) {
        lv_obj_clear_flag(holder->play_indicator, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(holder->play_indicator, LV_OBJ_FLAG_HIDDEN);
    }
    /* Neighbours recede, the focused cover is lit (Nightjar on TV). */
    lv_obj_set_style_opa(item, app->hidden ? LV_OPA_30 : LV_OPA_60, 0);
    lv_obj_set_style_opa(item, app->hidden ? LV_OPA_50 : LV_OPA_COVER, LV_STATE_FOCUS_KEY);
    holder->app_id = app->base.id;
}

static void item_click_cb(lv_event_t *event) {
    apps_fragment_t *controller = lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_target(event);
    lv_obj_t *target_parent = lv_obj_get_parent(target);
    if (target_parent != controller->applist) {
        return;
    }
    appitem_viewholder_t *holder = (appitem_viewholder_t *) lv_obj_get_user_data(target);
    int current_app = pcmanager_server_current_app(pcmanager, &controller->uuid);
    if (current_app != 0) {
        if (holder->app_id == current_app) {
            game_page_open(controller, holder->app_id);
        }
        return;
    }
    const apploader_item_t *item = apploader_list_item_by_id(controller->apploader_apps, holder->app_id);
    assert(item != NULL);
    launcher_launch_game(holder->controller, item);
}

static void item_longpress_cb(lv_event_t *event) {
    apps_fragment_t *controller = lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_target(event);
    lv_obj_t *target_parent = lv_obj_get_parent(target);
    if (target_parent != controller->applist) {
        return;
    }
    lv_event_send(target, LV_EVENT_RELEASED, lv_event_get_indev(event));
    game_page_open(controller, ((appitem_viewholder_t *) lv_obj_get_user_data(target))->app_id);
}

static void launcher_launch_game(apps_fragment_t *controller, const apploader_item_t *app) {
    LV_ASSERT(app->base.id != 0);
    streaming_scene_arg_t args = {
            .global = controller->global,
            .uuid = controller->uuid,
            .app = app->base,
    };
    app_ui_t *ui = &controller->global->ui;
    lv_fragment_t *fragment = lv_fragment_create(&streaming_controller_class, &args);
    lv_obj_t *const *container = lv_fragment_get_container(lv_fragment_manager_get_top(ui->fm));
    lv_fragment_manager_push(ui->fm, fragment, container);
}

static void launcher_toggle_fav(apps_fragment_t *controller, const apploader_item_t *app) {
    pcmanager_favorite_app(pcmanager, &controller->uuid, app->base.id, !app->fav);
    apploader_load(controller->apploader);
}

static void launcher_toggle_hidden(apps_fragment_t *controller, const apploader_item_t *app) {
    pcmanager_set_app_hidden(pcmanager, &controller->uuid, app->base.id, !app->hidden);
    controller->show_hidden_apps = true;
    apploader_load(controller->apploader);
}

static void launcher_quit_game(apps_fragment_t *controller) {
    controller->quit_progress = progress_dialog_create(locstr("Quitting game..."));
    pcmanager_quitapp(pcmanager, &controller->uuid, quitgame_cb, NULL);
}

static int adapter_item_count(lv_obj_t *grid, void *data) {
    apps_fragment_t *controller = lv_obj_get_user_data(grid);
    controller->item_count = data == NULL ? 0 : apps_raw_visible_count(controller, data);
    return controller->item_count;
}

static lv_obj_t *adapter_create_view(lv_obj_t *parent) {
    apps_fragment_t *controller = lv_obj_get_user_data(parent);
    return appitem_view(controller, parent);
}

static void adapter_bind_view(lv_obj_t *grid, lv_obj_t *item_view, void *data, int position) {
    apps_fragment_t *controller = lv_obj_get_user_data(grid);
    apploader_list_t *list = data;
    if (list == NULL || position < 0 || position >= apps_raw_visible_count(controller, list)) {
        return;
    }
    appitem_bind(controller, item_view, &list->items[position]);
}


/* lv_gridview_focus() reports its FOCUSED event using lv_indev_get_act(),
 * which is NULL whenever focus is routed into the grid programmatically
 * (group-focus mechanics, fragment lifecycle, etc.) rather than from a live
 * keypress. LVGL's default LV_EVENT_FOCUSED handler only applies
 * LV_STATE_FOCUS_KEY for a genuine keypad/encoder indev, so in the
 * programmatic case the tile ends up focused internally
 * (grid->focused_index is correct) but shows no selection outline at all.
 * Force the state directly after focusing, same as upstream's
 * set_detail_opened() already does for non-gridview objects. */
static void gridview_focus_with_key_state(lv_obj_t *grid, int idx) {
    lv_gridview_focus(grid, idx);
    lv_obj_t *focused_item = lv_gridview_get_item_view(grid, idx);
    if (focused_item) {
        lv_obj_add_state(focused_item, LV_STATE_FOCUS_KEY);
    }
}

static void applist_focus_enter(lv_event_t *event) {
    if (event->target != event->current_target) { return; }
    apps_fragment_t *controller = lv_event_get_user_data(event);
    int idx = controller->focus_backup >= 0 ? controller->focus_backup : 0;
    gridview_focus_with_key_state(controller->applist, idx);
}

static void applist_focus_leave(lv_event_t *event) {
    if (event->target != event->current_target) { return; }
    apps_fragment_t *controller = lv_event_get_user_data(event);
    controller->focus_backup = lv_gridview_get_focused_index(controller->applist);
    lv_gridview_focus(controller->applist, -1);
}

static void quitgame_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata) {
    LV_UNUSED(userdata);
    apps_fragment_t *controller = current_instance;
    if (controller == NULL) { return; }
    if (!uuidstr_t_equals_t(&controller->uuid, uuid)) { return; }
    if (controller->quit_progress) {
        lv_msgbox_close(controller->quit_progress);
        controller->quit_progress = NULL;
    }
    lv_gridview_rebind(controller->applist);
    if (result == GS_OK) {
        return;
    }
    static const char *btn_texts[] = {translatable("OK"), ""};
    lv_obj_t *dialog = lv_msgbox_create_i18n(NULL, locstr("Unable to quit game"),
                                             locstr("Please make sure you are quitting with the same client."),
                                             btn_texts, false);
    lv_obj_add_event_cb(dialog, quit_dialog_cb, LV_EVENT_VALUE_CHANGED, controller);
    lv_obj_center(dialog);
}

static void quit_dialog_cb(lv_event_t *event) {
    lv_obj_t *dialog = lv_event_get_current_target(event);
    lv_msgbox_close_async(dialog);
}

static void actions_click_cb(lv_event_t *event) {
    apps_fragment_t *controller = lv_event_get_user_data(event);
    uint16_t index = lv_btnmatrix_get_selected_btn(controller->actions);
    const action_cb_t *actions = lv_obj_get_user_data(controller->actions);
    actions[index](controller, controller->actions, index);
}

static void action_cb_wol(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index) {
    LV_UNUSED(index);
    lv_btnmatrix_set_btn_ctrl_all(buttons, LV_BTNMATRIX_CTRL_DISABLED);
    pcmanager_send_wol(pcmanager, &controller->uuid, send_wol_cb, NULL);
}

static void action_cb_host_reload(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index) {
    LV_UNUSED(index);
    lv_btnmatrix_set_btn_ctrl_all(buttons, LV_BTNMATRIX_CTRL_DISABLED);
    pcmanager_request_update(pcmanager, &controller->uuid, host_info_cb, NULL);
}

static void action_cb_pair(apps_fragment_t *controller, lv_obj_t *buttons, uint16_t index) {
    LV_UNUSED(buttons);
    LV_UNUSED(index);
    pair_dialog_open(&controller->uuid);
}

#define GAME_PAGE_PLAY 1
#define GAME_PAGE_QUIT 2
#define GAME_PAGE_FAV 3
#define GAME_PAGE_HIDE 4

static lv_obj_t *game_page_button(apps_fragment_t *fragment, lv_obj_t *row, const char *text, int action,
                                  bool primary) {
    lv_obj_t *btn = lv_btn_create(row);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_height(btn, LV_DPX(48));
    lv_obj_set_style_pad_hor(btn, LV_DPX(24), 0);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    if (primary) {
        /* The one amber control on the page; its focus ring is white (Nightjar). */
        lv_obj_set_style_bg_color(btn, ml_color_hex(ML_COLOR_PRIMARY), 0);
        lv_obj_set_style_bg_color(btn, ml_color_hex(ML_COLOR_PRIMARY), LV_STATE_FOCUSED);
        lv_obj_set_style_text_color(btn, ml_color_hex(ML_COLOR_ON_ACCENT), 0);
        lv_obj_set_style_outline_color(btn, lv_color_white(), LV_STATE_FOCUS_KEY);
    }
    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text(label, text);
    if (primary) {
        lv_obj_set_style_text_color(label, ml_color_hex(ML_COLOR_ON_ACCENT), 0);
    }
    lv_obj_center(label);
    lv_obj_set_user_data(btn, (void *) (intptr_t) action);
    /* SHORT_CLICKED, not CLICKED: the release of the long press that opened this page
     * lands on the first button, and must not start the game. */
    lv_obj_add_event_cb(btn, game_page_action_cb, LV_EVENT_SHORT_CLICKED, fragment);
    if (lv_obj_get_group(btn) != NULL) {
        lv_group_remove_obj(btn);
    }
    lv_group_add_obj(fragment->game_page_group, btn);
    return btn;
}

/* Nightjar's game page on TV: the cover large on the left, title and facts beside it, then
 * Play or Resume in amber and the quieter actions. Back returns to the same cover. */
static void game_page_open(apps_fragment_t *fragment, int app_id) {
    const apploader_item_t *app = fragment->apploader_apps != NULL
                                  ? apploader_list_item_by_id(fragment->apploader_apps, app_id) : NULL;
    if (app == NULL) {
        return;
    }
    game_page_close(fragment);
    fragment->game_page_app_id = app_id;

    const lv_coord_t hor = lv_disp_get_hor_res(NULL), ver = lv_disp_get_ver_res(NULL);
    lv_obj_t *page = fragment->game_page = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
    lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(page, ml_color_hex(ML_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(page, game_page_key_cb, LV_EVENT_KEY, fragment);
    lv_obj_add_event_cb(page, game_page_cancel_cb, LV_EVENT_CANCEL, fragment);

    lv_obj_t *ambient = lv_img_create(page);
    lv_obj_add_flag(ambient, COVERLOADER_AMBIENT_FLAG);
    lv_obj_clear_flag(ambient, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_img_set_antialias(ambient, true);
    uint32_t zoom = LV_MAX((uint32_t) hor * LV_IMG_ZOOM_NONE / AMBIENT_W,
                           (uint32_t) ver * LV_IMG_ZOOM_NONE / AMBIENT_H) + 1;
    lv_img_set_zoom(ambient, (uint16_t) LV_MIN(zoom, 65535));
    lv_obj_center(ambient);
    coverloader_display(fragment->coverloader, &fragment->uuid, app_id, ambient, AMBIENT_W, AMBIENT_H);

    lv_obj_t *scrim = lv_obj_create(page);
    lv_obj_remove_style_all(scrim);
    lv_obj_clear_flag(scrim, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, ml_color_hex(ML_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_60, 0);

    const lv_coord_t cover_h = ver * 56 / 100, cover_w = cover_h * 600 / 800;
    const lv_coord_t cover_x = hor * 7 / 100;
    lv_obj_t *cover = lv_img_create(page);
    lv_obj_clear_flag(cover, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(cover, cover_w, cover_h);
    lv_obj_set_style_bg_color(cover, ml_color_hex(ML_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
    lv_obj_align(cover, LV_ALIGN_LEFT_MID, cover_x, 0);
    coverloader_display(fragment->coverloader, &fragment->uuid, app_id, cover, cover_w, cover_h);

    const lv_coord_t info_x = cover_x + cover_w + hor * 4 / 100;
    lv_obj_t *info = lv_obj_create(page);
    lv_obj_remove_style_all(info);
    lv_obj_add_flag(info, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(info, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(info, hor - info_x - hor * 6 / 100, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(info, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(info, LV_DPX(10), 0);
    lv_obj_align(info, LV_ALIGN_LEFT_MID, info_x, 0);

    int current_id = pcmanager_server_current_app(pcmanager, &fragment->uuid);
    const bool running = current_id == app_id;
    char facts[128] = "";
    int used = 0;
    if (running) {
        used += snprintf(facts + used, sizeof(facts) - used, "%s", locstr("Running"));
    } else if (current_id != 0) {
        used += snprintf(facts + used, sizeof(facts) - used, "%s", locstr("Another game is running"));
    }
    if (app->fav && used < (int) sizeof(facts)) {
        used += snprintf(facts + used, sizeof(facts) - used, "%s%s", used ? "  ·  " : "", locstr("Favourite"));
    }
    if (app->base.hdr && used < (int) sizeof(facts)) {
        snprintf(facts + used, sizeof(facts) - used, "%s%s", used ? "  ·  " : "", "HDR");
    }
    lv_obj_t *facts_label = lv_label_create(info);
    lv_obj_set_style_text_font(facts_label, lv_theme_get_font_normal(info), 0);
    lv_obj_set_style_text_color(facts_label, ml_color_hex(ML_COLOR_PRIMARY), 0);
    lv_label_set_text(facts_label, facts);

    lv_obj_t *title = lv_label_create(info);
    lv_obj_set_width(title, LV_PCT(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(title, fragment->hero_font != NULL ? fragment->hero_font
                                                                   : lv_theme_get_font_large(info), 0);
    lv_obj_set_style_text_color(title, ml_color_hex(ML_COLOR_TEXT), 0);
    lv_label_set_text(title, app->base.name);

    lv_obj_t *row = lv_obj_create(info);
    lv_obj_remove_style_all(row);
    lv_obj_add_flag(row, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_gap(row, LV_DPX(14), 0);
    /* Room for the focus ring of the buttons. */
    lv_obj_set_style_pad_all(row, LV_DPX(8), 0);
    lv_obj_set_style_pad_top(row, LV_DPX(20), 0);

    fragment->game_page_group = lv_group_create();
    lv_group_set_wrap(fragment->game_page_group, false);
    lv_obj_t *first = NULL;
    if (current_id == 0 || running) {
        first = game_page_button(fragment, row, running ? locstr("Resume") : locstr("Play"), GAME_PAGE_PLAY, true);
    }
    if (current_id != 0) {
        lv_obj_t *quit = game_page_button(fragment, row, locstr("Quit game"), GAME_PAGE_QUIT, false);
        if (first == NULL) {
            first = quit;
        }
    }
    game_page_button(fragment, row, app->fav ? locstr("Remove favourite") : locstr("Favourite"), GAME_PAGE_FAV,
                     false);
    game_page_button(fragment, row, app->hidden ? locstr("Show") : locstr("Hide"), GAME_PAGE_HIDE, false);

    app_input_push_modal_group(&fragment->global->ui.input, fragment->game_page_group);
    if (first != NULL) {
        lv_group_focus_obj(first);
        lv_obj_add_state(first, LV_STATE_FOCUS_KEY);
    }
}

static void game_page_close(apps_fragment_t *fragment) {
    if (fragment->game_page == NULL) {
        return;
    }
    lv_obj_t *page = fragment->game_page;
    fragment->game_page = NULL;
    if (fragment->game_page_group != NULL) {
        app_input_remove_modal_group(&fragment->global->ui.input, fragment->game_page_group);
        lv_group_del(fragment->game_page_group);
        fragment->game_page_group = NULL;
    }
    /* Often called from one of its own buttons' events. */
    lv_obj_del_async(page);
}

static void game_page_action_cb(lv_event_t *event) {
    apps_fragment_t *fragment = lv_event_get_user_data(event);
    lv_obj_t *btn = lv_event_get_current_target(event);
    const int action = (int) (intptr_t) lv_obj_get_user_data(btn);
    const int app_id = fragment->game_page_app_id;
    game_page_close(fragment);
    const apploader_item_t *app = fragment->apploader_apps != NULL
                                  ? apploader_list_item_by_id(fragment->apploader_apps, app_id) : NULL;
    if (app == NULL) {
        return;
    }
    switch (action) {
        case GAME_PAGE_PLAY:
            launcher_launch_game(fragment, app);
            break;
        case GAME_PAGE_QUIT:
            launcher_quit_game(fragment);
            break;
        case GAME_PAGE_FAV:
            launcher_toggle_fav(fragment, app);
            break;
        case GAME_PAGE_HIDE:
            launcher_toggle_hidden(fragment, app);
            break;
        default:
            break;
    }
}

static void game_page_key_cb(lv_event_t *event) {
    apps_fragment_t *fragment = lv_event_get_user_data(event);
    if (fragment->game_page_group == NULL) {
        return;
    }
    switch (lv_event_get_key(event)) {
        case LV_KEY_LEFT:
        case LV_KEY_UP:
            lv_group_focus_prev(fragment->game_page_group);
            break;
        case LV_KEY_RIGHT:
        case LV_KEY_DOWN:
            lv_group_focus_next(fragment->game_page_group);
            break;
        default:
            break;
    }
}

static void game_page_cancel_cb(lv_event_t *event) {
    game_page_close(lv_event_get_user_data(event));
}

static void set_actions(apps_fragment_t *controller, const char **labels, const action_cb_t *callbacks) {
    lv_btnmatrix_set_map(controller->actions, labels);
    int num_actions = 0;
    for (int i = 0; labels[i][0] != '\0'; i++) {
        num_actions++;
    }
    lv_obj_set_style_min_width(controller->actions, LV_PCT(20 * num_actions), 0);
    lv_obj_set_user_data(controller->actions, (void *) callbacks);
}


static lv_gridview_data_change_t *apps_list_detect_change(const apploader_list_t *old_list,
                                                          const apploader_list_t *new_list, int *num_changes) {
    if (old_list == NULL && new_list == NULL) {
        *num_changes = 0;
        /* Must be non-NULL: lv_gridview_set_data_advanced() treats a NULL
         * changes pointer as "invalidate everything" regardless of
         * num_changes (see its `changes == NULL || num_changes < 0` check),
         * so a genuinely-empty change set still needs a real (if unused)
         * pointer to avoid a full, unnecessary grid rebuild. Freed by the
         * caller. */
        return calloc(1, sizeof(lv_gridview_data_change_t));
    } else if ((old_list != NULL) != (new_list != NULL)) {
        *num_changes = -1;
        return NULL;
    } else if (old_list->count != new_list->count) {
        *num_changes = -1;
        return NULL;
    }
    for (int i = 0; i < old_list->count; i++) {
        if (old_list->items[i].base.id != new_list->items[i].base.id) {
            *num_changes = -1;
            return NULL;
        }
    }
    *num_changes = 0;
    /* Non-NULL sentinel -- see comment above. num_changes=0 means the widget
     * never iterates this array, but it must not be NULL or the widget will
     * still fully recycle and rebuild every visible tile on every poll (the
     * cause of the cover art flickering on every ~10s refresh), even when
     * nothing actually changed. */
    return calloc(1, sizeof(lv_gridview_data_change_t));
}

static int apps_raw_visible_count(apps_fragment_t *controller, apploader_list_t *list) {
    int count = LV_MIN(list->count, 255 * controller->col_count);
    if (!controller->show_hidden_apps) {
        for (int i = 0; i < count; i++) {
            if (list->items[i].hidden) {
                count = i;
                break;
            }
        }
    }
    return count;
}

void apps_focus_rail(apps_fragment_t *controller) {
    if (!controller || !controller->applist) {
        return;
    }
    if (lv_obj_has_flag(controller->applist, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }
    lv_group_focus_obj(controller->applist);
    int idx = controller->focus_backup >= 0 ? controller->focus_backup : 0;
    gridview_focus_with_key_state(controller->applist, idx);
}

static void applist_key_preprocess(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_KEY) {
        return;
    }
    apps_fragment_t *controller = lv_event_get_user_data(event);
    int idx = lv_gridview_get_focused_index(controller->applist);
    switch (lv_event_get_key(event)) {
        case LV_KEY_UP: {
            if (idx < 0 || idx >= controller->col_count) {
                return;
            }
            launcher_fragment_t *launcher = (launcher_fragment_t *) lv_fragment_get_parent(&controller->base);
            launcher_restore_nav_focus(launcher);
            lv_event_stop_processing(event);
            break;
        }
        case LV_KEY_DOWN: {
            /* One shelf: the grid would clamp Down to the last cover. Stay put instead. */
            if (idx >= 0 && idx + controller->col_count >= controller->item_count) {
                lv_event_stop_processing(event);
            }
            break;
        }
        default:
            break;
    }
}

static void applist_item_focused(lv_event_t *event) {
    apps_fragment_t *controller = lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_target(event);
    if (target == controller->applist || lv_obj_get_parent(target) != controller->applist) {
        return;
    }
    appitem_viewholder_t *holder = lv_obj_get_user_data(target);
    if (holder == NULL || controller->apploader_apps == NULL) {
        return;
    }
    hero_update(controller, apploader_list_item_by_id(controller->apploader_apps, holder->app_id));
}

static void hero_refresh_focused(apps_fragment_t *controller) {
    if (controller->apploader_apps == NULL || controller->item_count <= 0) {
        hero_update(controller, NULL);
        return;
    }
    int idx = lv_gridview_get_focused_index(controller->applist);
    if (idx < 0) {
        idx = controller->focus_backup >= 0 ? controller->focus_backup : 0;
    }
    if (idx >= controller->item_count) {
        idx = 0;
    }
    hero_update(controller, &controller->apploader_apps->items[idx]);
}

/* Title, one line of facts and what OK does, for the focused game; the ambient follows it. */
static void hero_update(apps_fragment_t *controller, const apploader_item_t *app) {
    if (controller->hero_title == NULL) {
        return;
    }
    if (app == NULL) {
        lv_label_set_text(controller->hero_title, "");
        lv_label_set_text(controller->hero_facts, "");
        lv_label_set_text(controller->hero_hint, "");
        return;
    }
    lv_label_set_text(controller->hero_title, app->base.name);

    int current_id = pcmanager_server_current_app(pcmanager, &controller->uuid);
    const bool running = current_id == app->base.id;
    char facts[128] = "";
    int used = 0;
    if (running) {
        used += snprintf(facts + used, sizeof(facts) - used, "%s", locstr("Running"));
    }
    if (app->fav && used < (int) sizeof(facts)) {
        used += snprintf(facts + used, sizeof(facts) - used, "%s%s", used ? "  ·  " : "", locstr("Favourite"));
    }
    if (app->base.hdr && used < (int) sizeof(facts)) {
        snprintf(facts + used, sizeof(facts) - used, "%s%s", used ? "  ·  " : "", "HDR");
    }
    lv_label_set_text(controller->hero_facts, facts);

    char hint[160];
    const char *ok = running ? locstr("OK: Resume")
                             : current_id != 0 ? locstr("Another game is running") : locstr("OK: Play");
    snprintf(hint, sizeof(hint), "%s      %s", ok, locstr("Hold OK: More"));
    lv_label_set_text(controller->hero_hint, hint);

    if (controller->hero_app_id != app->base.id) {
        controller->hero_app_id = app->base.id;
        coverloader_display(controller->coverloader, &controller->uuid, app->base.id, controller->ambient,
                            AMBIENT_W, AMBIENT_H);
    }
}
