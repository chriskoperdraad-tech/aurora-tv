#include "app.h"

#include "pref_obj.h"
#include "ui/settings/settings.controller.h"
#include "util/i18n.h"

#if TARGET_WEBOS
#include "platform/webos/game_mode.h"
#endif

/** More settings → Advanced: picture options that are rarely changed. */
typedef struct advanced_pane_t {
    lv_fragment_t base;
    settings_controller_t *parent;
} advanced_pane_t;

static void pane_ctor(lv_fragment_t *self, void *args);

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container);

static void reconnect_cb(lv_event_t *e);

const lv_fragment_class_t settings_pane_advanced_cls = {
        .constructor_cb = pane_ctor,
        .create_obj_cb = create_obj,
        .instance_size = sizeof(advanced_pane_t),
};

static void pane_ctor(lv_fragment_t *self, void *args) {
    advanced_pane_t *pane = (advanced_pane_t *) self;
    pane->parent = args;
}

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container) {
    advanced_pane_t *pane = (advanced_pane_t *) self;
    lv_obj_t *view = pref_pane_container(container);
    lv_obj_set_layout(view, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(view, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(view, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t *full_range = pref_checkbox(view, locstr("Full range YUV (SDR only)"),
                                         &app_configuration->force_full_color_range, false);
    lv_obj_add_event_cb(full_range, reconnect_cb, LV_EVENT_VALUE_CHANGED, pane);

#if TARGET_WEBOS
    /* Only on a rooted TV: TruMotion off, Instant Game Response and Game Optimiser on while streaming. */
    if (webos_game_mode_is_rooted()) {
        pref_checkbox(view, locstr("Game mode"), &app_configuration->game_mode, false);
    }
#endif
    return view;
}

static void reconnect_cb(lv_event_t *e) {
    advanced_pane_t *pane = lv_event_get_user_data(e);
    if (pane->parent) {
        pane->parent->needs_stream_reconnect = true;
    }
}
