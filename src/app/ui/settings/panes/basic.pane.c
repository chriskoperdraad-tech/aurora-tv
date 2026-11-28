#include "app.h"
#include "app_settings.h"
#include "config.h"

#include "pref_obj.h"
#include "pref_fps.h"
#include "pref_res.h"
#include "ui/settings/settings.controller.h"

#include "util/i18n.h"
#include "util/log_overlay.h"
#include "lvgl/util/lv_app_utils.h"
#include "ss4s.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * Main settings page, laid out like Nightjar: Recommended (preset, resolution, frame rate,
 * bitrate, codec), Controls, Audio and App always visible; the rest sits behind the
 * "More ..." rows, which open a pane in a popup.
 */

/* Recommended preset for streaming from the PC to the G5 at home (chosen 28-11-2026). */
#define RECOMMENDED_WIDTH 2560
#define RECOMMENDED_HEIGHT 1440
#define RECOMMENDED_FPS 120
#define RECOMMENDED_BITRATE_KBPS 60000

#define PRESET_RECOMMENDED 0
#define PRESET_CUSTOM 1

/* Codec choice = codec * 10 + depth. */
#define CODEC_H264 0
#define CODEC_HEVC 1
#define CODEC_AV1 2
#define DEPTH_8BIT 0
#define DEPTH_10BIT 1
#define DEPTH_HDR 2
#define CODEC_CHOICE(codec, depth) ((codec) * 10 + (depth))
#define CODEC_CHOICE_RECOMMENDED CODEC_CHOICE(CODEC_HEVC, DEPTH_HDR)

#define CODEC_ENTRIES_MAX 7
#define LANG_ENTRIES_MAX 16

#define BITRATE_STEP 1000

typedef struct {
    lv_fragment_t base;
    settings_controller_t *parent;

    int preset;
    pref_dropdown_int_entry_t preset_entries[2];
    lv_obj_t *preset_dropdown;

    lv_obj_t *res_dropdown;
    lv_obj_t *fps_dropdown;
    lv_obj_t *bitrate_label;
    lv_obj_t *bitrate_slider;

    int codec_choice;
    pref_dropdown_int_entry_t codec_entries[CODEC_ENTRIES_MAX];
    int codec_entries_len;
    lv_obj_t *codec_dropdown;

    lv_obj_t *home_key_checkbox;
    lv_obj_t *virtual_mouse_checkbox;
    lv_obj_t *mute_pc_checkbox;
    lv_obj_t *grid_dropdown;

#if FEATURE_I18N_LANGUAGE_SETTINGS
    pref_dropdown_string_entry_t lang_entries[LANG_ENTRIES_MAX];
    int lang_entries_len;
    lv_obj_t *lang_dropdown;
#endif
} basic_pane_t;

static void pane_ctor(lv_fragment_t *self, void *args);

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container);

static void create_recommended(basic_pane_t *pane, lv_obj_t *view);

static void create_controls(basic_pane_t *pane, lv_obj_t *view);

static void create_app(basic_pane_t *pane, lv_obj_t *view);

static void on_preset_changed(lv_event_t *e);

static void on_stream_value_changed(lv_event_t *e);

static void on_bitrate_changed(lv_event_t *e);

static void on_codec_changed(lv_event_t *e);

static void update_bitrate_label(basic_pane_t *pane);

static void update_preset(basic_pane_t *pane);

static void sync_stream_controls(basic_pane_t *pane);

static void sync_checkbox(lv_obj_t *checkbox, bool checked);

static void select_int_entry(lv_obj_t *dropdown, const pref_dropdown_int_entry_t *entries, int len, int value);

static bool is_recommended(void);

static int codec_choice_from_config(void);

static void codec_choice_to_config(int choice);

#if FEATURE_I18N_LANGUAGE_SETTINGS
static void language_changed_cb(lv_event_t *e);

static void reload_ui_after_locale(void *userdata);
#endif

static void reset_defaults_clicked(lv_event_t *e);

static void reset_defaults_confirm_cb(lv_event_t *e);

const lv_fragment_class_t settings_pane_basic_cls = {
    .constructor_cb = pane_ctor,
    .create_obj_cb = create_obj,
    .instance_size = sizeof(basic_pane_t),
};

/* Home screen layout as columns × rows (columns come from apps_grid_columns()); the
 * label needs no translation. The grid is rebuilt when Settings closes. */
static const pref_dropdown_int_entry_t launcher_grid_entries[] = {
    {"8 × 3", 3, true},
    {"5 × 2", 2, false},
    {"3 × 1", 1, false},
};
static const int launcher_grid_entries_len = sizeof(launcher_grid_entries) / sizeof(launcher_grid_entries[0]);

static void pane_ctor(lv_fragment_t *self, void *args) {
    basic_pane_t *pane = (basic_pane_t *) self;
    pane->parent = args;
    pane->preset_entries[0] = (pref_dropdown_int_entry_t) {locstr("Recommended"), PRESET_RECOMMENDED, false};
    pane->preset_entries[1] = (pref_dropdown_int_entry_t) {locstr("Custom"), PRESET_CUSTOM, true};
#if FEATURE_I18N_LANGUAGE_SETTINGS
    pane->lang_entries_len = 0;
    for (int i = 0; i18n_entry_at(i)->locale && pane->lang_entries_len < LANG_ENTRIES_MAX; i++) {
        const i18n_entry_t *e = i18n_entry_at(i);
        pane->lang_entries[pane->lang_entries_len].name = locstr(e->name);
        pane->lang_entries[pane->lang_entries_len].value = e->locale;
        pane->lang_entries[pane->lang_entries_len].fallback = strcmp(e->locale, "auto") == 0;
        pane->lang_entries_len++;
    }
#endif
}

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container) {
    basic_pane_t *pane = (basic_pane_t *) self;
    lv_obj_t *view = pref_pane_container(container);
    lv_obj_set_layout(view, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(view, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(view, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    create_recommended(pane, view);
    create_controls(pane, view);

    pref_header(view, locstr("Audio"));
    pane->mute_pc_checkbox = pref_checkbox(view, locstr("Mute PC while streaming"),
                                           &app_configuration->localaudio, true);

    create_app(pane, view);

    pref_header(view, locstr("More settings"));
    settings_add_submenu_row(pane->parent, view, &settings_pane_streaming_cls);
    settings_add_submenu_row(pane->parent, view, &settings_pane_advanced_cls);
    settings_add_submenu_row(pane->parent, view, &settings_pane_debug_cls);

    return view;
}

static void create_recommended(basic_pane_t *pane, lv_obj_t *view) {
    settings_controller_t *parent = pane->parent;
    app_t *app = parent->app;

    pref_header(view, locstr("Recommended"));

    pane->preset = is_recommended() ? PRESET_RECOMMENDED : PRESET_CUSTOM;
    lv_obj_t *preset_row = pref_focus_row(view, locstr("Preset"));
    pane->preset_dropdown = pref_dropdown_int(preset_row, pane->preset_entries,
                                              sizeof(pane->preset_entries) / sizeof(pane->preset_entries[0]),
                                              &pane->preset, NULL);
    pref_style_inline_control(pane->preset_dropdown);
    pref_row_bind_control(preset_row, pane->preset_dropdown);
    lv_obj_add_event_cb(pane->preset_dropdown, on_preset_changed, LV_EVENT_VALUE_CHANGED, pane);

    int max_width = (int) app->ss4s.video_cap.maxWidth, max_height = (int) app->ss4s.video_cap.maxHeight;
    int native_width = app->ui.width, native_height = app->ui.height;
#if TARGET_WEBOS
    if (parent->panel_width > 0 && parent->panel_height > 0) {
        native_width = parent->panel_width;
        native_height = parent->panel_height;
    }
#endif
    if (max_width == 0 || max_height == 0) {
        max_width = native_width;
        max_height = native_height;
    }

    lv_obj_t *res_row = pref_focus_row(view, locstr("Resolution"));
    pane->res_dropdown = pref_dropdown_res(res_row, native_width, native_height, max_width, max_height,
                                           &app_configuration->stream.width, &app_configuration->stream.height);
    pref_style_inline_control(pane->res_dropdown);
    pref_row_bind_control(res_row, pane->res_dropdown);
    lv_obj_add_event_cb(pane->res_dropdown, on_stream_value_changed, LV_EVENT_VALUE_CHANGED, pane);

    unsigned int max_fps = app->ss4s.video_cap.maxFps;
#if TARGET_WEBOS
    if (parent->panel_fps > 0 && (max_fps == 0 || parent->panel_fps < max_fps)) {
        max_fps = parent->panel_fps;
    }
#endif
    const static int fps_options[] = {30, 60, 90, 120, 144, 240, 0};
    lv_obj_t *fps_row = pref_focus_row(view, locstr("Frame rate"));
    pane->fps_dropdown = pref_dropdown_fps(fps_row, fps_options, (int) max_fps, &app_configuration->stream.fps,
                                           &app_configuration->client_refresh_rate_x100);
    pref_style_inline_control(pane->fps_dropdown);
    pref_row_bind_control(fps_row, pane->fps_dropdown);
    lv_obj_add_event_cb(pane->fps_dropdown, on_stream_value_changed, LV_EVENT_VALUE_CHANGED, pane);

    lv_obj_t *br_row = pref_focus_row(view, locstr("Bitrate"));
    pane->bitrate_label = lv_label_create(br_row);
    lv_obj_set_width(pane->bitrate_label, LV_DPX(96));
    lv_obj_set_style_text_align(pane->bitrate_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_clear_flag(pane->bitrate_label, LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);
    pane->bitrate_slider = pref_slider(br_row, &app_configuration->stream.bitrate, SETTINGS_BITRATE_MIN_KBPS,
                                       SETTINGS_BITRATE_MAX_KBPS, BITRATE_STEP);
    lv_obj_set_width(pane->bitrate_slider, LV_DPX(188));
    lv_obj_clear_flag(pane->bitrate_slider, LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);
    lv_obj_add_event_cb(pane->bitrate_slider, on_bitrate_changed, LV_EVENT_VALUE_CHANGED, pane);
    pref_row_bind_control(br_row, pane->bitrate_slider);
    update_bitrate_label(pane);

    /* One choice for codec and bit depth; only what the TV can decode is offered. */
    const uint32_t codecs = app->ss4s.video_cap.codecs;
    const bool hdr = app->ss4s.video_cap.hdr;
    int n = 0;
    pane->codec_entries[n++] = (pref_dropdown_int_entry_t) {"H.264", CODEC_CHOICE(CODEC_H264, DEPTH_8BIT), true};
    if (codecs & SS4S_VIDEO_H265) {
        pane->codec_entries[n++] = (pref_dropdown_int_entry_t) {
                "HEVC", CODEC_CHOICE(CODEC_HEVC, DEPTH_8BIT), false};
        pane->codec_entries[n++] = (pref_dropdown_int_entry_t) {
                "HEVC 10-bit", CODEC_CHOICE(CODEC_HEVC, DEPTH_10BIT), false};
        if (hdr) {
            pane->codec_entries[n++] = (pref_dropdown_int_entry_t) {
                    "HEVC HDR", CODEC_CHOICE(CODEC_HEVC, DEPTH_HDR), false};
        }
    }
    if (codecs & SS4S_VIDEO_AV1) {
        pane->codec_entries[n++] = (pref_dropdown_int_entry_t) {
                "AV1", CODEC_CHOICE(CODEC_AV1, DEPTH_8BIT), false};
        pane->codec_entries[n++] = (pref_dropdown_int_entry_t) {
                "AV1 10-bit", CODEC_CHOICE(CODEC_AV1, DEPTH_10BIT), false};
        if (hdr) {
            pane->codec_entries[n++] = (pref_dropdown_int_entry_t) {
                    "AV1 HDR", CODEC_CHOICE(CODEC_AV1, DEPTH_HDR), false};
        }
    }
    pane->codec_entries_len = n;
    pane->codec_choice = codec_choice_from_config();
    lv_obj_t *codec_row = pref_focus_row(view, locstr("Codec"));
    pane->codec_dropdown = pref_dropdown_int(codec_row, pane->codec_entries, (size_t) pane->codec_entries_len,
                                             &pane->codec_choice, NULL);
    pref_style_inline_control(pane->codec_dropdown);
    pref_row_bind_control(codec_row, pane->codec_dropdown);
    lv_obj_add_event_cb(pane->codec_dropdown, on_codec_changed, LV_EVENT_VALUE_CHANGED, pane);
}

static void create_controls(basic_pane_t *pane, lv_obj_t *view) {
    pref_header(view, locstr("Controls"));
#if TARGET_WEBOS
    pane->home_key_checkbox = pref_checkbox(view, locstr("Send Home button to the computer"),
                                            &app_configuration->home_key_to_host, false);
    pref_desc_label(view, locstr("On: the remote's Home button works as the Windows Home key during a stream. "
                                 "Off: it opens the TV home screen."), false);
#endif
    pane->virtual_mouse_checkbox = pref_checkbox(view, locstr("Virtual mouse"),
                                                 &app_configuration->virtual_mouse, false);
    settings_add_submenu_row(pane->parent, view, &settings_pane_input_cls);
}

static void create_app(basic_pane_t *pane, lv_obj_t *view) {
    pref_header(view, locstr("App"));

#if FEATURE_I18N_LANGUAGE_SETTINGS
    lv_obj_t *lang_row = pref_focus_row(view, locstr("Language"));
    pane->lang_dropdown = pref_dropdown_string(lang_row, pane->lang_entries, (size_t) pane->lang_entries_len,
                                               &app_configuration->language);
    pref_style_inline_control(pane->lang_dropdown);
    pref_row_bind_control(lang_row, pane->lang_dropdown);
    lv_obj_add_event_cb(pane->lang_dropdown, language_changed_cb, LV_EVENT_VALUE_CHANGED, pane);
#endif

    lv_obj_t *grid_row = pref_focus_row(view, locstr("Game grid"));
    pane->grid_dropdown = pref_dropdown_int(grid_row, launcher_grid_entries, launcher_grid_entries_len,
                                            &app_configuration->launcher_grid_rows, NULL);
    pref_style_inline_control(pane->grid_dropdown);
    pref_row_bind_control(grid_row, pane->grid_dropdown);

    lv_obj_t *reset_btn = lv_btn_create(view);
    pref_style_full_button(reset_btn);
    lv_obj_t *reset_lbl = lv_label_create(reset_btn);
    lv_label_set_text(reset_lbl, locstr("Reset all settings to defaults"));
    lv_obj_center(reset_lbl);
    lv_obj_add_event_cb(reset_btn, reset_defaults_clicked, LV_EVENT_CLICKED, pane);
}

static bool is_recommended(void) {
    return app_configuration->stream.width == RECOMMENDED_WIDTH &&
           app_configuration->stream.height == RECOMMENDED_HEIGHT &&
           app_configuration->stream.fps == RECOMMENDED_FPS &&
           app_configuration->client_refresh_rate_x100 == 0 &&
           app_configuration->stream.bitrate == RECOMMENDED_BITRATE_KBPS &&
           codec_choice_from_config() == CODEC_CHOICE_RECOMMENDED;
}

static int codec_choice_from_config(void) {
    if (!app_configuration->hevc && !app_configuration->av1) {
        return CODEC_CHOICE(CODEC_H264, DEPTH_8BIT);
    }
    const int codec = app_configuration->av1 ? CODEC_AV1 : CODEC_HEVC;
    const int depth = app_configuration->hdr ? DEPTH_HDR : app_configuration->force_10bit ? DEPTH_10BIT : DEPTH_8BIT;
    return CODEC_CHOICE(codec, depth);
}

static void codec_choice_to_config(int choice) {
    const int codec = choice / 10, depth = choice % 10;
    /* Advertise one codec only: with both, the host picks HEVC over AV1. */
    app_configuration->hevc = codec == CODEC_HEVC;
    app_configuration->av1 = codec == CODEC_AV1;
    app_configuration->hdr = codec != CODEC_H264 && depth == DEPTH_HDR;
    app_configuration->force_10bit = codec != CODEC_H264 && depth == DEPTH_10BIT;
}

static void select_int_entry(lv_obj_t *dropdown, const pref_dropdown_int_entry_t *entries, int len, int value) {
    for (int i = 0; i < len; i++) {
        if (entries[i].value == value) {
            lv_dropdown_set_selected(dropdown, i);
            return;
        }
    }
}

static void sync_checkbox(lv_obj_t *checkbox, bool checked) {
    if (checkbox == NULL) {
        return;
    }
    if (checked) {
        lv_obj_add_state(checkbox, LV_STATE_CHECKED);
    } else {
        lv_obj_clear_state(checkbox, LV_STATE_CHECKED);
    }
}

static void update_preset(basic_pane_t *pane) {
    /* Picking "Custom" by hand keeps it, until a stream value changes. */
    pane->preset = is_recommended() ? PRESET_RECOMMENDED : PRESET_CUSTOM;
    select_int_entry(pane->preset_dropdown, pane->preset_entries, 2, pane->preset);
}

/* Shows the stream values from the configuration again, after the preset or a reset changed them. */
static void sync_stream_controls(basic_pane_t *pane) {
    pref_dropdown_res_sync(pane->res_dropdown);
    pref_dropdown_fps_sync(pane->fps_dropdown);
    lv_slider_set_value(pane->bitrate_slider, app_configuration->stream.bitrate / BITRATE_STEP, LV_ANIM_OFF);
    update_bitrate_label(pane);
    pane->codec_choice = codec_choice_from_config();
    select_int_entry(pane->codec_dropdown, pane->codec_entries, pane->codec_entries_len, pane->codec_choice);
    update_preset(pane);
}

static void on_preset_changed(lv_event_t *e) {
    basic_pane_t *pane = lv_event_get_user_data(e);
    if (pane->preset != PRESET_RECOMMENDED) {
        return;
    }
    app_configuration->stream.width = RECOMMENDED_WIDTH;
    app_configuration->stream.height = RECOMMENDED_HEIGHT;
    app_configuration->stream.fps = RECOMMENDED_FPS;
    app_configuration->client_refresh_rate_x100 = 0;
    app_configuration->stream.bitrate = RECOMMENDED_BITRATE_KBPS;
    codec_choice_to_config(CODEC_CHOICE_RECOMMENDED);
    sync_stream_controls(pane);
}

static void on_stream_value_changed(lv_event_t *e) {
    update_preset(lv_event_get_user_data(e));
}

static void on_bitrate_changed(lv_event_t *e) {
    basic_pane_t *pane = lv_event_get_user_data(e);
    update_bitrate_label(pane);
    update_preset(pane);
}

static void on_codec_changed(lv_event_t *e) {
    basic_pane_t *pane = lv_event_get_user_data(e);
    codec_choice_to_config(pane->codec_choice);
    update_preset(pane);
}

static void update_bitrate_label(basic_pane_t *pane) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d Mbps", app_configuration->stream.bitrate / 1000);
    lv_label_set_text(pane->bitrate_label, buf);
}

#if FEATURE_I18N_LANGUAGE_SETTINGS
static void language_changed_cb(lv_event_t *e) {
    basic_pane_t *pane = lv_event_get_user_data(e);
    if (pane->parent) {
        pane->parent->needs_locale_reapply = true;
    }
    settings_save(app_configuration);
    if (app_configuration->language == NULL || app_configuration->language[0] == '\0' ||
        strcmp(app_configuration->language, "auto") == 0) {
        app_init_locale();
    } else {
        i18n_setlocale(app_configuration->language);
    }
    lv_async_call(reload_ui_after_locale, NULL);
}

static void reload_ui_after_locale(void *userdata) {
    (void) userdata;
    if (global == NULL) {
        return;
    }
    app_ui_close(&global->ui);
    app_ui_open(&global->ui, true, NULL);
}
#endif

static void reset_defaults_clicked(lv_event_t *e) {
    static const char *btns[] = {translatable("Cancel"), translatable("Reset"), ""};
    lv_obj_t *mbox = lv_msgbox_create_i18n(NULL, locstr("Reset settings"),
                                           locstr("Restore all settings to defaults? Pairing is kept. "
                                                  "You must reconnect the stream."),
                                           btns, false);
    lv_obj_center(mbox);
    lv_obj_add_event_cb(mbox, reset_defaults_confirm_cb, LV_EVENT_VALUE_CHANGED,
                        lv_event_get_user_data(e));
}

static void reset_defaults_confirm_cb(lv_event_t *e) {
    basic_pane_t *pane = lv_event_get_user_data(e);
    lv_obj_t *mbox = lv_event_get_current_target(e);
    if (lv_msgbox_get_active_btn(mbox) == 1 && app_configuration != NULL) {
        settings_restore_defaults(app_configuration);
        if (pane->parent) {
            pane->parent->needs_stream_reconnect = true;
        }
        log_overlay_set_enabled(app_configuration->show_logs);
        /* This page stays open: show the default values. */
        sync_stream_controls(pane);
        sync_checkbox(pane->home_key_checkbox, app_configuration->home_key_to_host);
        sync_checkbox(pane->virtual_mouse_checkbox, app_configuration->virtual_mouse);
        sync_checkbox(pane->mute_pc_checkbox, !app_configuration->localaudio);
        select_int_entry(pane->grid_dropdown, launcher_grid_entries, launcher_grid_entries_len,
                         app_configuration->launcher_grid_rows);
    }
    lv_msgbox_close_async(mbox);
}
