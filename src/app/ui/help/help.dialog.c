#include "app.h"
#include "help.dialog.h"

#include "util/i18n.h"
#include "os_info.h"
#include "ui/settings/panes/pref_obj.h"
#include "lvgl/theme/lv_theme_moonlight_colors.h"

#include <stdlib.h>
#include <stdio.h>

#if TARGET_WEBOS
#include <SDL.h>
#include <stdbool.h>
extern bool SDL_webOSGetPanelResolution(int *width, int *height);
extern bool SDL_webOSGetRefreshRate(int *rate);
#endif

static void menu_cancel_cb(lv_event_t *e);

static void help_dialog_resize_cb(lv_event_t *e);

static void help_open_url_cb(lv_event_t *e);

static void add_url_button(lv_obj_t *list, const char *title, const char *url);

static void add_about_line(lv_obj_t *list, const char *title, const char *value);

static void add_key_line(lv_obj_t *list, const char *key, const char *action);

static const char *module_id(const SS4S_ModuleInfo *info);

lv_obj_t *help_dialog_create(app_t *app) {
    lv_obj_t *msgbox = lv_msgbox_create(NULL, locstr("Help"), NULL, NULL, true);
    lv_obj_clear_flag(msgbox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(lv_obj_get_parent(msgbox), LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(msgbox, help_dialog_resize_cb, LV_EVENT_SIZE_CHANGED, NULL);
    lv_obj_set_size(msgbox, LV_PCT(80), LV_PCT(90));

    lv_obj_t *close = lv_msgbox_get_close_btn(msgbox);
    lv_group_remove_obj(close);

    lv_obj_t *content = lv_msgbox_get_content(msgbox);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(content, LV_OBJ_FLAG_EVENT_BUBBLE);
    /* Built from the same parts as Settings (headers, muted lines, full-width buttons with
     * room for the focus ring) instead of an lv_list, whose headers, lines and buttons ran
     * into each other. */
    lv_obj_t *list = lv_obj_create(content);
    lv_obj_remove_style_all(list);
    lv_obj_add_event_cb(list, menu_cancel_cb, LV_EVENT_CANCEL, msgbox);
    lv_obj_set_size(list, LV_PCT(100), LV_PCT(100));
    lv_obj_add_flag(list, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_style_pad_all(list, LV_DPX(8), 0);
    lv_obj_set_style_pad_row(list, LV_DPX(10), 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(list, LV_DPX(6), LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(list, LV_RADIUS_CIRCLE, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(list, ml_color_hex(ML_COLOR_TEXT_MUTED), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(list, LV_OPA_50, LV_PART_SCROLLBAR);

    pref_header(list, locstr("Remote control"));
    add_key_line(list, locstr("LG Channels"), locstr("Disconnect; the game keeps running on the PC"));
    add_key_line(list, locstr("Rakuten TV"), locstr("Windows key"));
    add_key_line(list, locstr("Hold BACK"), locstr("Menu while streaming"));
    if (app_configuration != NULL && app_configuration->keyboard_follows_focus) {
        add_key_line(list, locstr("Text field on the PC"), locstr("The keyboard opens by itself"));
    }
    add_url_button(list, locstr("Gamepad hotkeys"),
                   "https://github.com/mariotaku/moonlight-tv/wiki/Input-Shortcuts#gamepad");
    add_url_button(list, locstr("Remote controller keys"),
                   "https://github.com/mariotaku/moonlight-tv/wiki/Input-Shortcuts#webos-remote-controller");

    pref_header(list, locstr("About"));
    if (app != NULL) {
        add_about_line(list, locstr("App"), "Spark");
        add_about_line(list, locstr("Version"), APP_VERSION);
        add_about_line(list, locstr("Video decoder"), module_id(app->ss4s.selection.video_module));
        add_about_line(list, locstr("Audio backend"), module_id(app->ss4s.selection.audio_module));
        char *os_str = os_info_str(&app->os_info);
        if (os_str != NULL) {
            add_about_line(list, locstr("System"), os_str);
            free(os_str);
        }
#if TARGET_WEBOS
        int panel_w = 0, panel_h = 0;
        if (SDL_webOSGetPanelResolution(&panel_w, &panel_h) && panel_w > 0 && panel_h > 0) {
            char resolution_text[32];
            snprintf(resolution_text, sizeof(resolution_text), "%d × %d", panel_w, panel_h);
            add_about_line(list, locstr("Screen resolution"), resolution_text);
        }
        int panel_fps = 0;
        if (SDL_webOSGetRefreshRate(&panel_fps) && panel_fps > 0) {
            char fps_text[32];
            if (panel_fps > 120) {
                snprintf(fps_text, sizeof(fps_text), "120 Hz (VRR max %d)", panel_fps);
            } else {
                snprintf(fps_text, sizeof(fps_text), "%d FPS", panel_fps);
            }
            add_about_line(list, locstr("Refresh rate"), fps_text);
        }
#endif
    }

    pref_header(list, locstr("More help"));
    add_url_button(list, locstr("Open moonlight-tv Wiki"),
                   "https://github.com/mariotaku/moonlight-tv/wiki");
    add_url_button(list, locstr("Open moonlight-stream Wiki"),
                   "https://github.com/moonlight-stream/moonlight-docs/wiki");

    lv_obj_center(msgbox);
    return msgbox;
}

static void menu_cancel_cb(lv_event_t *e) {
    lv_obj_t *target = lv_event_get_target(e);
    if (target->parent != lv_event_get_current_target(e)) return;
    lv_msgbox_close(lv_event_get_user_data(e));
}

static void help_dialog_resize_cb(lv_event_t *e) {
    lv_obj_t *msgbox = lv_event_get_current_target(e);
    lv_obj_t *title = lv_msgbox_get_title(msgbox);
    lv_obj_t *close_btn = lv_msgbox_get_close_btn(msgbox);
    lv_coord_t title_height = LV_MAX(lv_obj_get_height(title), lv_obj_get_height(close_btn));
    lv_obj_t *content = lv_msgbox_get_content(msgbox);
    lv_coord_t height = lv_obj_get_content_height(msgbox);
    lv_obj_set_height(content, height - title_height);
}

static void help_open_url_cb(lv_event_t *e) {
    app_open_url(lv_event_get_user_data(e));
}

static void add_url_button(lv_obj_t *list, const char *title, const char *url) {
    lv_obj_t *item = lv_btn_create(list);
    pref_style_full_button(item);
    lv_obj_add_flag(item, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_t *label = lv_label_create(item);
    lv_label_set_text(label, locstr(title));
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_add_event_cb(item, help_open_url_cb, LV_EVENT_CLICKED, (void *) url);
}

static void add_about_line(lv_obj_t *list, const char *title, const char *value) {
    char line[192];
    snprintf(line, sizeof(line), "%s: %s", title, value != NULL ? value : "(null)");
    pref_desc_label(list, line, false);
}

/* "Key: what it does" for the remote buttons of the own variant. */
static void add_key_line(lv_obj_t *list, const char *key, const char *action) {
    char line[192];
    snprintf(line, sizeof(line), "%s:  %s", key, action);
    lv_obj_t *label = pref_desc_label(list, line, false);
    lv_obj_set_style_text_color(label, ml_color_hex(ML_COLOR_TEXT), 0);
    lv_obj_set_style_text_font(label, lv_theme_get_font_normal(list), 0);
}

static const char *module_id(const SS4S_ModuleInfo *info) {
    const char *id = SS4S_ModuleInfoGetId(info);
    return id != NULL ? id : locstr("Not available");
}
