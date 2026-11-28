#include "app.h"

#include "pref_obj.h"
#include "ui/settings/settings.controller.h"

#include "util/i18n.h"

/** More settings → Streaming: bitrate adaptation and what happens with the game on the PC. */
typedef struct streaming_pane_t {
    lv_fragment_t base;
    settings_controller_t *parent;
    lv_obj_t *abr_dropdown;
    pref_dropdown_int_entry_t abr_entries[3];
} streaming_pane_t;

static void pane_ctor(lv_fragment_t *self, void *args);

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container);

static void reconnect_cb(lv_event_t *e);

static void abr_state_update(streaming_pane_t *pane);

static void abr_checkbox_cb(lv_event_t *e);

const lv_fragment_class_t settings_pane_streaming_cls = {
        .constructor_cb = pane_ctor,
        .create_obj_cb = create_obj,
        .instance_size = sizeof(streaming_pane_t),
};

static void pane_ctor(lv_fragment_t *self, void *args) {
    streaming_pane_t *pane = (streaming_pane_t *) self;
    pane->parent = args;
    pane->abr_entries[0] = (pref_dropdown_int_entry_t) {locstr("Balanced"), 0, true};
    pane->abr_entries[1] = (pref_dropdown_int_entry_t) {locstr("Quality"), 1, false};
    pane->abr_entries[2] = (pref_dropdown_int_entry_t) {locstr("Low latency"), 2, false};
}

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container) {
    streaming_pane_t *pane = (streaming_pane_t *) self;
    lv_obj_t *view = pref_pane_container(container);
    lv_obj_set_layout(view, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(view, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(view, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t *abr_checkbox = pref_checkbox(view, locstr("Adaptive bitrate"),
                                           &app_configuration->auto_adjust_bitrate, false);
    lv_obj_t *abr_row = pref_focus_row(view, locstr("Profile"));
    pane->abr_dropdown = pref_dropdown_int(abr_row, pane->abr_entries,
                                           sizeof(pane->abr_entries) / sizeof(pane->abr_entries[0]),
                                           &app_configuration->abr_mode, NULL);
    pref_style_inline_control(pane->abr_dropdown);
    pref_row_bind_control(abr_row, pane->abr_dropdown);
    lv_obj_add_event_cb(abr_checkbox, abr_checkbox_cb, LV_EVENT_VALUE_CHANGED, pane);
    lv_obj_add_event_cb(pane->abr_dropdown, reconnect_cb, LV_EVENT_VALUE_CHANGED, pane);
    abr_state_update(pane);

    pref_header(view, locstr("Game"));
    pref_checkbox(view, locstr("Quit the game when the stream ends"), &app_configuration->quitappafter, false);
    pref_checkbox(view, locstr("Resume a running game automatically"), &app_configuration->autoresume, false);
    pref_checkbox(view, locstr("Optimize for streaming (SOPS)"), &app_configuration->sops, false);
    return view;
}

static void reconnect_cb(lv_event_t *e) {
    streaming_pane_t *pane = lv_event_get_user_data(e);
    if (pane->parent) {
        pane->parent->needs_stream_reconnect = true;
    }
}

static void abr_state_update(streaming_pane_t *pane) {
    if (app_configuration->auto_adjust_bitrate) {
        lv_obj_clear_state(pane->abr_dropdown, LV_STATE_DISABLED);
    } else {
        lv_obj_add_state(pane->abr_dropdown, LV_STATE_DISABLED);
    }
}

static void abr_checkbox_cb(lv_event_t *e) {
    streaming_pane_t *pane = lv_event_get_user_data(e);
    reconnect_cb(e);
    abr_state_update(pane);
}
