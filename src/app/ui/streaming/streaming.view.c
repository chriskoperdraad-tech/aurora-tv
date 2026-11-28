#include "streaming.controller.h"
#include "app.h"

#include <string.h>

#include "util/i18n.h"
#include "util/font.h"
#include "util/log_overlay.h"
#include "hints.h"

#include "lvgl/ext/lv_child_group.h"
#include "lvgl/theme/lv_theme_moonlight.h"
#include "lvgl/theme/lv_theme_moonlight_colors.h"

/* Nightjar's color.dangerFill is not in our palette: a deep red for Quit game, the one red control. */
#define DOCK_COLOR_DANGER 0xB3261E

static lv_obj_t *stat_label(lv_obj_t *parent, const char *title);

static lv_obj_t *overlay_title(lv_obj_t *parent, const char *title, streaming_controller_t *controller);

static lv_obj_t *stats_header_buttons(lv_obj_t *parent, streaming_controller_t *controller);

static lv_obj_t *stats_header_btn(lv_obj_t *parent, streaming_controller_t *controller, const char *symbol);

static lv_obj_t *gfn_metric_box(lv_obj_t *parent, const char *unit, const char *caption);

static lv_obj_t *gfn_section_title(lv_obj_t *parent, const char *title);

static lv_obj_t *gfn_kv_row(lv_obj_t *parent, const char *key);

static lv_obj_t *dock_card(lv_obj_t *parent, const char *icon, const char *name, lv_obj_t **state_label);

static lv_obj_t *dock_row(lv_obj_t *parent, const char *name, bool danger);

lv_obj_t *streaming_scene_create(lv_fragment_t *self, lv_obj_t *parent) {
    streaming_controller_t *controller = (streaming_controller_t *) self;
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(obj, LV_PCT(100), LV_PCT(100));
    controller->detached_root = obj;

    lv_obj_t *hint = lv_label_create(obj);
    lv_obj_set_style_pad_all(hint, LV_DPX(20), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_label_set_text_fmt(hint, locstr("Hint: %s"), hints_obtain());
    controller->hint = hint;

    lv_obj_t *overlay = lv_obj_create(obj);
    lv_obj_remove_style_all(overlay);
    controller->overlay = overlay;

    controller->group = lv_group_create();
    lv_obj_add_event_cb(overlay, cb_child_group_add, LV_EVENT_CHILD_CREATED, controller->group);

    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));

    /* GFN-style panel sits over the video (left). Don't shrink the video pane. */
    int stats_w = 0;
    lv_disp_t *disp = lv_disp_get_default();
    int video_w = lv_disp_get_hor_res(disp) - LV_DPX(20) * 2 - (stats_w ? LV_DPX(30) + stats_w : 0);
    int video_h_pct = video_w * 100 / lv_disp_get_hor_res(disp);

    lv_obj_t *video = lv_obj_create(overlay);
    lv_obj_remove_style_all(video);
    lv_obj_set_size(video, video_w, LV_PCT(video_h_pct));
    lv_obj_clear_flag(video, LV_OBJ_FLAG_CLICKABLE);
    controller->video = video;

    /* Control Center (Nightjar on TV): a dock at the right edge over the game. Cards on top,
     * then Return to stream, Disconnect and Quit game, which is the one red control. */
    lv_obj_t *dock = lv_obj_create(overlay);
    lv_obj_remove_style_all(dock);
    lv_obj_add_flag(dock, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(dock, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(dock, lv_disp_get_hor_res(disp) * 28 / 100, lv_disp_get_ver_res(disp) - LV_DPX(24) * 2);
    lv_obj_align(dock, LV_ALIGN_RIGHT_MID, -LV_DPX(24), 0);
    lv_obj_set_style_bg_color(dock, ml_color_hex(ML_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(dock, LV_OPA_90, 0);
    lv_obj_set_style_border_color(dock, ml_color_hex(ML_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(dock, LV_DPX(1), 0);
    lv_obj_set_style_radius(dock, LV_DPX(20), 0);
    lv_obj_set_style_pad_all(dock, LV_DPX(20), 0);
    lv_obj_set_style_pad_row(dock, LV_DPX(12), 0);
    lv_obj_set_flex_flow(dock, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_event_cb(dock, cb_child_group_add, LV_EVENT_CHILD_CREATED, controller->group);

    lv_obj_t *title = lv_label_create(dock);
    lv_obj_set_width(title, LV_PCT(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(title, lv_theme_get_font_large(dock), 0);
    lv_obj_set_style_text_color(title, ml_color_hex(ML_COLOR_TEXT), 0);
    lv_label_set_text(title, controller->app_name);

    lv_obj_t *hint_line = lv_label_create(dock);
    lv_obj_set_width(hint_line, LV_PCT(100));
    lv_label_set_long_mode(hint_line, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(hint_line, lv_theme_get_font_small(dock), 0);
    lv_obj_set_style_text_color(hint_line, ml_color_hex(ML_COLOR_TEXT_MUTED), 0);
    lv_label_set_text(hint_line, locstr("BACK: return to the game"));

    lv_obj_t *cards = lv_obj_create(dock);
    lv_obj_remove_style_all(cards);
    lv_obj_add_flag(cards, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(cards, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(cards, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(cards, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_gap(cards, LV_DPX(12), 0);
    /* Room for the focus ring. */
    lv_obj_set_style_pad_all(cards, LV_DPX(6), 0);
    lv_obj_add_event_cb(cards, cb_child_group_add, LV_EVENT_CHILD_CREATED, controller->group);

    lv_obj_t *kbd_btn = dock_card(cards, MAT_SYMBOL_KEYBOARD, locstr("Keyboard"), NULL);
    lv_obj_t *vmouse_btn = dock_card(cards, MAT_SYMBOL_MOUSE, locstr("Virtual mouse"), &controller->vmouse_state);
    controller->stats_card = dock_card(cards, MAT_SYMBOL_BAR_CHART, locstr("Stats"), &controller->stats_state);

    lv_obj_t *spacer = lv_obj_create(dock);
    lv_obj_remove_style_all(spacer);
    lv_obj_clear_flag(spacer, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(spacer, LV_PCT(100));
    lv_obj_set_flex_grow(spacer, 1);

    lv_obj_t *rows = lv_obj_create(dock);
    lv_obj_remove_style_all(rows);
    lv_obj_add_flag(rows, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(rows, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(rows, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(rows, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(rows, LV_DPX(10), 0);
    lv_obj_set_style_pad_all(rows, LV_DPX(6), 0);
    lv_obj_add_event_cb(rows, cb_child_group_add, LV_EVENT_CHILD_CREATED, controller->group);

    controller->return_btn = dock_row(rows, locstr("Return to stream"), false);
    lv_obj_t *suspend_btn = dock_row(rows, locstr("Disconnect"), false);
    lv_obj_t *exit_btn = dock_row(rows, locstr("Quit game"), true);

    streaming_stats_create(controller, overlay);

    lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);

    controller->actions = dock;
    controller->kbd_btn = kbd_btn;
    controller->vmouse_btn = vmouse_btn;
    controller->quit_btn = exit_btn;
    controller->suspend_btn = suspend_btn;

    streaming_overlay_resized(controller);

    /* Settings → Show logs ON: force Live when the stream UI mounts. */
    log_overlay_reassert();

    // We return overlay instead of obj, and will delete the obj manually
    return overlay;
}

void streaming_stats_create(streaming_controller_t *controller, lv_obj_t *parent) {
    /* The compact bar runs across the top, so the overlay video starts below it. */
    int video_top = app_configuration->show_stats_compact ? LV_DPX(36) : LV_DPX(20);
    lv_obj_align(controller->video, LV_ALIGN_TOP_LEFT, LV_DPX(20), video_top);

    lv_obj_t *stats = lv_obj_create(parent);
    lv_obj_remove_style_all(stats);
    lv_obj_set_style_text_color(stats, lv_color_white(), 0);
    lv_obj_set_style_pad_gap(stats, LV_DPX(5), 0);
    lv_obj_set_style_bg_color(stats, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(stats, LV_OPA_40, 0);
    lv_obj_set_style_bg_opa(stats, LV_OPA_30, LV_STATE_USER_1);
    lv_obj_set_user_data(stats, controller);

    if (app_configuration->show_stats_compact) {
        /* Artemis lite mode: slim horizontal bar at top, full width, single line */
        lv_obj_set_size(stats, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(stats, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(stats, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_hor(stats, LV_DPX(12), 0);
        lv_obj_set_style_pad_ver(stats, LV_DPX(6), 0);
        lv_obj_set_style_pad_bottom(stats, LV_DPX(6), 0);
        lv_obj_align(stats, LV_ALIGN_TOP_LEFT, 0, 0);

        /* Quality indicator as colored label (●): green/yellow/red by latency */
        lv_obj_t *quality_dot = lv_label_create(stats);
        lv_label_set_text(quality_dot, "\u25CF");  /* ● U+25CF BLACK CIRCLE */
        lv_obj_set_style_text_color(quality_dot, lv_palette_main(LV_PALETTE_GREEN), 0);
        lv_obj_set_style_text_font(quality_dot, lv_theme_get_font_small(stats), 0);
        controller->stats_quality_indicator = quality_dot;

        controller->stats_compact_label = lv_label_create(stats);
        lv_label_set_text(controller->stats_compact_label, "-");
        lv_obj_set_style_text_font(controller->stats_compact_label, lv_theme_get_font_small(stats), 0);
        lv_obj_set_flex_grow(controller->stats_compact_label, 1);

        stats_header_buttons(stats, controller);

        memset(&controller->stats_items, 0, sizeof(controller->stats_items));
    } else {
        lv_obj_set_width(stats, LV_DPX(280));
        lv_obj_set_height(stats, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(stats, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_bottom(stats, LV_DPX(6), 0);
        lv_obj_set_style_pad_gap(stats, LV_DPX(2), 0);
        lv_obj_set_style_radius(stats, LV_DPX(6), 0);
        /* Top left: the Control Center dock takes the right edge. */
        lv_obj_align(stats, LV_ALIGN_TOP_LEFT, LV_DPX(12), LV_DPX(12));
        controller->stats_items.header = overlay_title(stats, locstr("Performance"), controller);
        lv_obj_set_flex_grow(controller->stats_items.header, 0);
        controller->stats_compact_label = NULL;
        controller->stats_quality_indicator = NULL;

        lv_obj_t *metrics = lv_obj_create(stats);
        lv_obj_remove_style_all(metrics);
        lv_obj_set_width(metrics, LV_PCT(100));
        lv_obj_set_height(metrics, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(metrics, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_hor(metrics, LV_DPX(6), 0);
        lv_obj_set_style_pad_gap(metrics, LV_DPX(4), 0);
        controller->stats_items.game_fps = gfn_metric_box(metrics, locstr("FPS"), locstr("Game"));
        controller->stats_items.total_ms = gfn_metric_box(metrics, "ms", locstr("Latency"));
        controller->stats_items.ping = gfn_metric_box(metrics, "ms", locstr("Ping"));

        gfn_section_title(stats, locstr("Network"));
        controller->stats_items.frame_loss = gfn_kv_row(stats, locstr("Frame loss"));
        controller->stats_items.bandwidth = gfn_kv_row(stats, locstr("Bandwidth"));

        lv_obj_t *divider = lv_obj_create(stats);
        lv_obj_remove_style_all(divider);
        lv_obj_set_size(divider, LV_PCT(100), LV_DPX(1));
        lv_obj_set_style_bg_color(divider, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(divider, LV_OPA_20, 0);
        lv_obj_set_style_pad_ver(divider, LV_DPX(4), 0);

        gfn_section_title(stats, locstr("Stream"));
        controller->stats_items.resolution = gfn_kv_row(stats, locstr("Resolution"));
        controller->stats_items.codec = gfn_kv_row(stats, locstr("Video"));
        controller->stats_items.decoder = gfn_kv_row(stats, locstr("Video backend"));
        controller->stats_items.host_latency = gfn_kv_row(stats, locstr("Host processing latency"));
        controller->stats_items.vdec_latency = gfn_kv_row(stats, locstr("Decoder latency"));
        controller->stats_items.cpu_ram = gfn_kv_row(stats, locstr("CPU / RAM"));
        controller->stats_items.audio = gfn_kv_row(stats, locstr("Audio"));
    }

    controller->stats = stats;
}

void streaming_styles_init(streaming_controller_t *controller) {
    lv_theme_t *theme = lv_disp_get_default()->theme;

    lv_style_init(&controller->overlay_button_style);
    lv_style_set_shadow_ofs_y(&controller->overlay_button_style, LV_DPX(3));
    lv_style_set_shadow_width(&controller->overlay_button_style, LV_DPX(4));
    lv_style_set_shadow_color(&controller->overlay_button_style, lv_color_black());
    lv_style_set_shadow_opa(&controller->overlay_button_style, LV_OPA_30);
    lv_style_set_radius(&controller->overlay_button_style, LV_DPX(8));
    lv_style_set_pad_hor(&controller->overlay_button_style, LV_DPX(15));
    lv_style_set_pad_ver(&controller->overlay_button_style, LV_DPX(10));
    lv_style_init(&controller->overlay_button_style_focused);
    lv_style_set_outline_color(&controller->overlay_button_style_focused, lv_color_hex(0xFFB94D)); /* focus.ringColor */

    lv_style_init(&controller->overlay_button_label_style);
    lv_style_set_text_font(&controller->overlay_button_label_style, theme->font_small);
}

void streaming_styles_reset(streaming_controller_t *controller) {
    lv_style_reset(&controller->overlay_button_style);
    lv_style_reset(&controller->overlay_button_style_focused);
    lv_style_reset(&controller->overlay_button_label_style);
}

void streaming_overlay_resized(streaming_controller_t *controller) {
    lv_obj_update_layout(controller->actions);
    lv_obj_update_layout(controller->overlay);
}

static void dock_focus_style(lv_obj_t *btn) {
    lv_obj_set_style_outline_color(btn, ml_color_hex(ML_COLOR_FOCUS), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(btn, LV_DPX(3), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_pad(btn, LV_DPX(3), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_opa(btn, LV_OPA_COVER, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_shadow_width(btn, 0, 0);
}

/* A card: icon, short name and, for a switch, its state, centred in a column; the three
 * cards share one row. On, it wears the amber container (LV_STATE_CHECKED, set by
 * streaming_dock_refresh()); the icon and text follow the card's text colour. */
static lv_obj_t *dock_card(lv_obj_t *parent, const char *icon, const char *name, lv_obj_t **state_label) {
    lv_obj_t *card = lv_btn_create(parent);
    lv_obj_add_flag(card, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(card, LV_PCT(30), LV_DPX(124));
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, LV_DPX(4), 0);
    lv_obj_set_style_radius(card, LV_DPX(14), 0);
    lv_obj_set_style_pad_all(card, LV_DPX(8), 0);
    lv_obj_set_style_bg_color(card, ml_color_hex(ML_COLOR_SURFACE_ALT), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, ml_color_hex(ML_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(card, LV_DPX(1), 0);
    lv_obj_set_style_bg_color(card, ml_color_hex(ML_COLOR_PRIMARY_DIM), LV_STATE_CHECKED);
    lv_obj_set_style_border_color(card, ml_color_hex(ML_COLOR_PRIMARY), LV_STATE_CHECKED);
    lv_obj_set_style_text_color(card, ml_color_hex(ML_COLOR_TEXT), 0);
    lv_obj_set_style_text_color(card, ml_color_hex(ML_COLOR_ON_SELECTED), LV_STATE_CHECKED);
    dock_focus_style(card);

    lv_obj_t *icon_label = lv_label_create(card);
    lv_obj_set_style_text_font(icon_label, lv_theme_moonlight_get_iconfont_large(card), 0);
    lv_label_set_text_static(icon_label, icon);

    lv_obj_t *label = lv_label_create(card);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(label, lv_theme_get_font_small(card), 0);
    lv_label_set_text(label, name);

    if (state_label != NULL) {
        lv_obj_t *state = lv_label_create(card);
        lv_obj_set_style_text_font(state, lv_theme_get_font_small(card), 0);
        lv_obj_set_style_text_opa(state, LV_OPA_70, 0);
        lv_label_set_text(state, "");
        *state_label = state;
    }
    return card;
}

/* A full-width row at the bottom of the dock. */
static lv_obj_t *dock_row(lv_obj_t *parent, const char *name, bool danger) {
    lv_obj_t *row = lv_btn_create(parent);
    lv_obj_add_flag(row, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(row, LV_PCT(100), LV_DPX(52));
    lv_obj_set_style_radius(row, LV_DPX(14), 0);
    lv_obj_set_style_pad_hor(row, LV_DPX(18), 0);
    lv_obj_set_style_bg_color(row, danger ? lv_color_hex(DOCK_COLOR_DANGER) : ml_color_hex(ML_COLOR_SURFACE_ALT), 0);
    lv_obj_set_style_bg_color(row, danger ? lv_color_hex(DOCK_COLOR_DANGER) : ml_color_hex(ML_COLOR_SURFACE_HI),
                              LV_STATE_FOCUSED);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(row, lv_color_white(), 0);
    dock_focus_style(row);
    lv_obj_t *label = lv_label_create(row);
    lv_obj_set_style_text_font(label, lv_theme_get_font_normal(row), 0);
    lv_label_set_text(label, name);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
    return row;
}

void streaming_dock_refresh(streaming_controller_t *controller, bool vmouse_on, bool stats_on) {
    struct {
        lv_obj_t *card, *state;
        bool on;
    } cards[] = {
            {controller->vmouse_btn, controller->vmouse_state, vmouse_on},
            {controller->stats_card, controller->stats_state, stats_on},
    };
    for (size_t i = 0; i < sizeof(cards) / sizeof(cards[0]); i++) {
        if (cards[i].card == NULL || cards[i].state == NULL) {
            continue;
        }
        if (cards[i].on) {
            lv_obj_add_state(cards[i].card, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(cards[i].card, LV_STATE_CHECKED);
        }
        lv_label_set_text(cards[i].state, cards[i].on ? locstr("On") : locstr("Off"));
    }
}

static lv_obj_t *gfn_metric_box(lv_obj_t *parent, const char *unit, const char *caption) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_flex_grow(box, 1);
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_color(box, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_10, 0);
    lv_obj_set_style_radius(box, LV_DPX(4), 0);
    lv_obj_set_style_pad_ver(box, LV_DPX(4), 0);
    lv_obj_set_style_pad_hor(box, LV_DPX(2), 0);
    lv_obj_set_style_pad_gap(box, LV_DPX(0), 0);

    lv_obj_t *value = lv_label_create(box);
    lv_label_set_text(value, "-");
    lv_obj_set_style_text_font(value, lv_theme_get_font_normal(box), 0);
    lv_obj_set_style_text_color(value, lv_color_white(), 0);

    lv_obj_t *unit_lbl = lv_label_create(box);
    lv_label_set_text_fmt(unit_lbl, "(%s)", unit);
    lv_obj_set_style_text_font(unit_lbl, lv_theme_get_font_small(box), 0);
    lv_obj_set_style_text_opa(unit_lbl, LV_OPA_70, 0);

    lv_obj_t *cap = lv_label_create(box);
    lv_label_set_text(cap, caption);
    lv_obj_set_style_text_font(cap, lv_theme_get_font_small(box), 0);
    lv_obj_set_style_text_opa(cap, LV_OPA_80, 0);
    return value;
}

static lv_obj_t *gfn_section_title(lv_obj_t *parent, const char *title) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, title);
    lv_obj_set_width(label, LV_PCT(100));
    lv_obj_set_style_pad_hor(label, LV_DPX(8), 0);
    lv_obj_set_style_pad_top(label, LV_DPX(2), 0);
    lv_obj_set_style_text_font(label, lv_theme_get_font_small(label), 0);
    return label;
}

static lv_obj_t *gfn_kv_row(lv_obj_t *parent, const char *key) {
    return stat_label(parent, key);
}

static lv_obj_t *stat_label(lv_obj_t *parent, const char *title) {
    lv_obj_t *container = lv_obj_create(parent);
    lv_obj_remove_style_all(container);
    lv_obj_set_size(container, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(container, LV_DPX(8), 0);
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_flex_main_place(container, LV_FLEX_ALIGN_SPACE_BETWEEN, 0);
    lv_obj_t *label = lv_label_create(container);
    lv_label_set_text(label, title);
    lv_obj_set_style_text_font(label, lv_theme_get_font_small(container), 0);
    lv_obj_t *value = lv_label_create(container);
    lv_obj_set_style_text_font(value, lv_theme_get_font_small(container), 0);
    return value;
}

static lv_obj_t *overlay_title(lv_obj_t *parent, const char *title, streaming_controller_t *controller) {
    lv_obj_t *stats_title = lv_label_create(parent);
    lv_label_set_text_static(stats_title, title);
    lv_obj_set_width(stats_title, LV_PCT(100));
    lv_obj_set_flex_grow(stats_title, 0);
    lv_obj_set_style_bg_opa(stats_title, LV_OPA_20, 0);
    lv_obj_set_style_bg_color(stats_title, lv_color_black(), 0);
    lv_obj_set_style_pad_hor(stats_title, LV_DPX(8), 0);
    lv_obj_set_style_pad_ver(stats_title, LV_DPX(4), 0);
    lv_obj_t *buttons = stats_header_buttons(stats_title, controller);
    lv_obj_align(buttons, LV_ALIGN_RIGHT_MID, 0, 0);
    return stats_title;
}

/* Layout toggle then pin, left to right — also their order in the focus group. */
static lv_obj_t *stats_header_buttons(lv_obj_t *parent, streaming_controller_t *controller) {
    bool compact = app_configuration->show_stats_compact;
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    // Full-mode buttons draw 5 DPX past their box, and the focus outline 4: space them out, don't clip either
    lv_obj_set_style_pad_gap(row, compact ? LV_DPX(5) : LV_DPX(16), 0);
    lv_obj_add_flag(row, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    controller->stats_compact_btn = stats_header_btn(row, controller, compact ? MAT_SYMBOL_OPEN_IN_FULL
                                                                              : MAT_SYMBOL_CLOSE_FULLSCREEN);
    controller->stats_pin = stats_header_btn(row, controller, MAT_SYMBOL_PUSH_PIN);
    return row;
}

static lv_obj_t *stats_header_btn(lv_obj_t *parent, streaming_controller_t *controller, const char *symbol) {
    lv_obj_t *btn = lv_btn_create(parent);
    lv_group_remove_obj(btn);
    lv_group_add_obj(controller->group, btn);
    lv_obj_add_style(btn, &controller->overlay_button_style_focused, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_radius(btn, LV_DPX(4), 0);
    lv_obj_set_style_text_opa(btn, LV_OPA_50, 0);
    lv_obj_set_style_text_opa(btn, LV_OPA_COVER, LV_STATE_CHECKED);
    if (app_configuration->show_stats_compact) {
        lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_opa(btn, LV_OPA_TRANSP, 0);
        lv_obj_set_style_pad_all(btn, LV_DPX(4), 0);
    } else {
        lv_obj_set_style_bg_color(btn, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_20, 0);
        lv_obj_set_style_pad_all(btn, 0, 0);
        lv_obj_set_style_transform_width(btn, LV_DPX(5), 0);
        lv_obj_set_style_transform_height(btn, LV_DPX(5), 0);

        lv_obj_set_style_transform_width(btn, LV_DPX(5), LV_STATE_PRESSED);
        lv_obj_set_style_transform_height(btn, LV_DPX(5), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(btn, LV_OPA_40, LV_STATE_PRESSED);

        lv_obj_set_style_bg_color(btn, lv_color_black(), LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(btn, LV_OPA_10, LV_STATE_CHECKED);

        // The focus outline takes the enlarged background's place, so it fits the title's padding
        lv_obj_set_style_transform_width(btn, 0, LV_STATE_FOCUS_KEY);
        lv_obj_set_style_transform_height(btn, 0, LV_STATE_FOCUS_KEY);
    }
    lv_obj_set_ext_click_area(btn, LV_DPX(5));

    lv_obj_t *content = lv_img_create(btn);
    lv_obj_set_style_text_font(content, lv_theme_moonlight_get_iconfont_small(content), 0);
    lv_img_set_src(content, symbol);
    return btn;
}
