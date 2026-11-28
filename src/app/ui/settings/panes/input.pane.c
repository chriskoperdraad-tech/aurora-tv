#include "app.h"
#include "config.h"

#include "pref_obj.h"

#include "input/input_gamepad.h"
#include "util/i18n.h"

#include <stdio.h>
#include <stdlib.h>

/** Controls → More controls: the gamepad stick and touchpad. */
typedef struct input_pane_t {
    lv_fragment_t base;

    lv_obj_t *deadzone_label;
    lv_obj_t *deadzone_slider;

    pref_dropdown_int_entry_t touchpad_mode_entries[2];
    lv_obj_t *touchpad_speed_label;
} input_pane_t;

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *view);

static void pane_ctor(lv_fragment_t *self, void *args);

static void on_touchpad_speed_changed(lv_event_t *e);

static void update_touchpad_speed_label(input_pane_t *pane);

static void update_deadzone_label(input_pane_t *pane);

static void on_deadzone_changed(lv_event_t *e);

const lv_fragment_class_t settings_pane_input_cls = {
        .constructor_cb = pane_ctor,
        .create_obj_cb = create_obj,
        .instance_size = sizeof(input_pane_t),
};

static void pane_ctor(lv_fragment_t *self, void *args) {
    (void) self;
    (void) args;
}

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container) {
    input_pane_t *pane = (input_pane_t *) self;
    lv_obj_t *view = pref_pane_container(container);
    lv_obj_set_layout(view, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(view, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(view, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    pane->touchpad_mode_entries[0] = (pref_dropdown_int_entry_t) {
            locstr("Send as touchpad"), TOUCHPAD_MODE_NATIVE, true};
    pane->touchpad_mode_entries[1] = (pref_dropdown_int_entry_t) {
            locstr("Send as mouse"), TOUCHPAD_MODE_MOUSE, false};

    pref_header(view, locstr("Gamepad"));

    lv_obj_t *dz_row = pref_focus_row(view, locstr("Analog stick deadzone"));
    pane->deadzone_label = lv_obj_get_child(dz_row, 0);
    pane->deadzone_slider = pref_slider(dz_row, &app_configuration->stick_deadzone, 0, 20, 1);
    pref_style_inline_control(pane->deadzone_slider);
    pref_row_bind_control(dz_row, pane->deadzone_slider);
    lv_obj_add_event_cb(pane->deadzone_slider, on_deadzone_changed, LV_EVENT_VALUE_CHANGED, pane);

    pref_header(view, locstr("Gamepad touchpad"));

    lv_obj_t *mode_row = pref_focus_row(view, locstr("Mode"));
    lv_obj_t *mode_dropdown = pref_dropdown_int(mode_row, pane->touchpad_mode_entries,
                                                sizeof(pane->touchpad_mode_entries) /
                                                        sizeof(*pane->touchpad_mode_entries),
                                                &app_configuration->touchpad_mode, NULL);
    pref_style_inline_control(mode_dropdown);
    pref_row_bind_control(mode_row, mode_dropdown);

    lv_obj_t *speed_row = pref_focus_row(view, locstr("Pointer speed"));
    pane->touchpad_speed_label = lv_obj_get_child(speed_row, 0);
    lv_obj_t *sensitivity_slider = pref_slider(speed_row, &app_configuration->touchpad_speed,
                                               TOUCHPAD_SPEED_MIN,
                                               TOUCHPAD_SPEED_MAX, 5);
    pref_style_inline_control(sensitivity_slider);
    pref_row_bind_control(speed_row, sensitivity_slider);
    lv_obj_add_event_cb(sensitivity_slider, on_touchpad_speed_changed,
                        LV_EVENT_VALUE_CHANGED, pane);

    pref_checkbox(view, locstr("Multi-touch gestures"),
                  &app_configuration->touchpad_multitouch, false);
    pref_checkbox(view, locstr("Natural scrolling"),
                  &app_configuration->touchpad_natural_scroll, false);

    update_deadzone_label(pane);
    update_touchpad_speed_label(pane);
    return view;
}

static void on_touchpad_speed_changed(lv_event_t *e) {
    input_pane_t *pane = lv_event_get_user_data(e);
    update_touchpad_speed_label(pane);
}

static void update_touchpad_speed_label(input_pane_t *pane) {
    lv_label_set_text_fmt(pane->touchpad_speed_label, "%s - %d%%",
                          locstr("Pointer speed"), app_configuration->touchpad_speed);
}

static void update_deadzone_label(input_pane_t *pane) {
    lv_label_set_text_fmt(pane->deadzone_label, "%s - %d", locstr("Analog stick deadzone"),
                          app_configuration->stick_deadzone);
}

static void on_deadzone_changed(lv_event_t *e) {
    input_pane_t *pane = (input_pane_t *) lv_event_get_user_data(e);
    update_deadzone_label(pane);
}
