#include "app_settings.h"
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

#include <ini.h>

#include "logging.h"
#include "util/ini_ext.h"
#include "util/nullable.h"
#include "util/path.h"
#include "util/i18n.h"

#include "ini_writer.h"

static int find_ch_idx_by_config(int config);

static const char *indexed_setting_serialize(const char *const values[], size_t count, int value, int fallback);

static int indexed_setting_parse(const char *value, const char *const values[], size_t count, int fallback);

static int settings_parse(app_settings_t *config, const char *section, const char *name, const char *value);

static void settings_migrate_legacy_ini(const app_settings_t *config);

static void set_string(char **field, const char *value);

static void set_int(int *field, const char *value);

#define SETTINGS_COUNT(values) (sizeof(values) / sizeof((values)[0]))

static const char *const touchpad_mode_values[] = {"mouse", "native"};

void settings_sync_refresh_rate(app_settings_t *config) {
    settings_reconcile_refresh_rate(config);
}

void settings_reconcile_refresh_rate(app_settings_t *config) {
    if (!config) {
        return;
    }
#if defined(TARGET_WEBOS)
    /* Native webOS plane is 120Hz. 144 is HDMI VRR only — do not stream it. */
    if (config->stream.fps > 120) {
        config->stream.fps = 120;
    }
    int ntsc = settings_ntsc_refresh_rate_x100_for_fps(config->stream.fps);
    if (ntsc > 0) {
        /* Integer presets: clear auto-NTSC; keep a distinct Custom FPS fractional rate. */
        if (config->client_refresh_rate_x100 == 0 ||
            config->client_refresh_rate_x100 == ntsc) {
            config->client_refresh_rate_x100 = 0;
            return;
        }
        int implied = (config->client_refresh_rate_x100 + 50) / 100;
        if (implied != config->stream.fps) {
            config->client_refresh_rate_x100 = 0;
        }
        return;
    }
#endif
    if (config->client_refresh_rate_x100 > 0) {
        int implied = (config->client_refresh_rate_x100 + 50) / 100;
        if (implied != config->stream.fps) {
            config->client_refresh_rate_x100 = 0;
#if !defined(TARGET_WEBOS)
        } else {
            config->stream.fps = implied;
        }
#else
        }
#endif
    }
}

int settings_ntsc_refresh_rate_x100_for_fps(int nominal_fps)
{
    /* 1000/1001 × nominal_fps, rounded to centihertz (Limelight clientRefreshRateX100). */
    switch (nominal_fps) {
    case 30:
        return 2997;
    case 60:
        return 5994;
    case 120:
        return 11988;
    case 240:
        return 23976;
    default:
        return 0;
    }
}

void settings_apply_ntsc_preset_refresh(app_settings_t *config, int nominal_fps)
{
#if defined(TARGET_WEBOS)
    if (!config) {
        return;
    }
    (void) nominal_fps;
    int ntsc = settings_ntsc_refresh_rate_x100_for_fps(config->stream.fps);
    if (ntsc > 0) {
        /* Preset selection: integer rate (clears Custom). */
        config->client_refresh_rate_x100 = 0;
        return;
    }
    settings_reconcile_refresh_rate(config);
#else
    (void) config;
    (void) nominal_fps;
#endif
}


const audio_config_entry_t audio_configs[] = {
        {AUDIO_CONFIGURATION_STEREO,      "stereo", translatable("Stereo")},
        {AUDIO_CONFIGURATION_51_SURROUND, "5.1ch",  translatable("5.1 Surround")},
        {AUDIO_CONFIGURATION_71_SURROUND, "7.1ch",  translatable("7.1 Surround")},
};
const size_t audio_config_len = sizeof(audio_configs) / sizeof(audio_config_entry_t);

void settings_initialize(app_settings_t *config, char *conf_dir) {
    memset(config, 0, sizeof(CONFIGURATION));
    LiInitializeStreamConfiguration(&config->stream);

    config->stream.width = 1280;
    config->stream.height = 720;
    config->stream.fps = 60;
    config->stream.bitrate = settings_optimal_bitrate(NULL, 1280, 720, 60);
    config->stream.packetSize = 1392;
    config->stream.streamingRemotely = STREAM_CFG_AUTO;
    config->stream.audioConfiguration = AUDIO_CONFIGURATION_STEREO;

    config->debug_level = 0;
    set_string(&config->language, "auto");
    config->audio_device = NULL;
    config->sops = true;
    config->localaudio = false;
    config->fullscreen = true;
    if (!config->fullscreen) {
        config->window_state.w = 1280;
        config->window_state.h = 720;
    }
    // TODO make this automatic
    config->unsupported = true;
    config->quitappafter = false;
    config->autoresume = false;
    config->rotate = 0;
    config->virtual_mouse = false;
    config->touchpad_mode = TOUCHPAD_MODE_NATIVE;
    config->touchpad_speed = TOUCHPAD_SPEED_DEFAULT;
    config->touchpad_multitouch = true;
    config->touchpad_natural_scroll = true;
    config->hdr = false;
    config->force_10bit = false;
    config->force_full_color_range = false;
    config->hevc = true;
    config->av1 = false;
    config->render_queue_frames = 0;
    config->show_stats_on_start = false;
    config->show_stats_compact = false;
    config->show_logs = false;
    config->stick_deadzone = 7;
    config->client_refresh_rate_x100 = 0;
    config->auto_adjust_bitrate = false;
    config->abr_mode = 0;
    config->game_mode = true;
    config->launcher_grid_rows = LAUNCHER_GRID_ROWS_DEFAULT;
#if defined(TARGET_WEBOS)
    config->home_key_to_host = false;
    settings_apply_ntsc_preset_refresh(config, config->stream.fps);
#endif

    config->conf_dir = conf_dir;
    config->ini_path = path_join(conf_dir, CONF_NAME_SETTINGS);
    config->condb_path = path_join(conf_dir, "gamecontrollerdb.txt");
    config->key_dir = path_join(conf_dir, "key");
}

void settings_restore_defaults(app_settings_t *config) {
    char *conf_dir = config->conf_dir;
    /* settings_initialize memset()s the struct; conf_dir is a parameter so it
     * survives. Pairing keys live under key_dir on disk and are not wiped. */
    settings_initialize(config, conf_dir);
    settings_save(config);
}

bool settings_read(app_settings_t *config) {
    settings_migrate_legacy_ini(config);
    int ret = ini_parse(config->ini_path, (ini_handler) settings_parse, config);
    if (ret == 0) {
        settings_reconcile_refresh_rate(config);
    }
    return ret == 0;
}

bool settings_save(app_settings_t *config) {
    if (config->ini_path == NULL) {
        return false;
    }
    settings_reconcile_refresh_rate(config);
    FILE *fp = fopen(config->ini_path, "w");
    if (!fp) {
        return false;
    }
    ini_write_string(fp, "language", config->language);
    ini_write_bool(fp, "fullscreen", config->fullscreen);
    ini_write_int(fp, "debug_level", config->debug_level);
    ini_write_int(fp, "launcher_grid_rows", config->launcher_grid_rows);

    ini_write_section(fp, "streaming");
    ini_write_int(fp, "width", config->stream.width);
    ini_write_int(fp, "height", config->stream.height);
    ini_write_int(fp, "net_fps", config->stream.fps);
    ini_write_int(fp, "bitrate", config->stream.bitrate);
    ini_write_int(fp, "packetsize", config->stream.packetSize);
    ini_write_int(fp, "rotate", config->rotate);
    ini_write_bool(fp, "auto_adjust_bitrate", config->auto_adjust_bitrate);
    ini_write_int(fp, "abr_mode", config->abr_mode);

    ini_write_section(fp, "host");
    ini_write_bool(fp, "sops", config->sops);
    ini_write_bool(fp, "localaudio", config->localaudio);
    ini_write_bool(fp, "quitappafter", config->quitappafter);
    ini_write_bool(fp, "autoresume", config->autoresume);

    ini_write_section(fp, "input");
    ini_write_bool(fp, "virtual_mouse", config->virtual_mouse);
    ini_write_string(fp, "touchpad_mode",
                     indexed_setting_serialize(touchpad_mode_values,
                                               SETTINGS_COUNT(touchpad_mode_values),
                                               config->touchpad_mode, TOUCHPAD_MODE_NATIVE));
    ini_write_int(fp, "touchpad_speed", config->touchpad_speed);
    ini_write_bool(fp, "touchpad_multitouch", config->touchpad_multitouch);
    ini_write_bool(fp, "touchpad_natural_scroll", config->touchpad_natural_scroll);
    ini_write_int(fp, "stick_deadzone", config->stick_deadzone);
    ini_write_bool(fp, "home_key_to_host", config->home_key_to_host);

    ini_write_section(fp, "video");
    ini_write_bool(fp, "hdr", config->hdr);
    ini_write_bool(fp, "force_10bit", config->force_10bit);
    ini_write_bool(fp, "force_full_color_range", config->force_full_color_range);
    ini_write_bool(fp, "hevc", config->hevc);
    ini_write_bool(fp, "av1", config->av1);
    ini_write_int(fp, "render_queue_frames", config->render_queue_frames);
    ini_write_bool(fp, "show_stats_on_start", config->show_stats_on_start);
    ini_write_bool(fp, "show_stats_compact", config->show_stats_compact);
    ini_write_bool(fp, "show_logs", config->show_logs);
    ini_write_int(fp, "client_refresh_rate_x100", config->client_refresh_rate_x100);
    ini_write_bool(fp, "game_mode", config->game_mode);

    ini_write_section(fp, "audio");
    if (config->audio_device && config->audio_device[0]) {
        ini_write_string(fp, "device", config->audio_device);
    }

    if (!config->fullscreen) {
        ini_write_section(fp, "window");
        ini_write_int(fp, "x", config->window_state.x);
        ini_write_int(fp, "y", config->window_state.y);
        ini_write_int(fp, "width", config->window_state.w);
        ini_write_int(fp, "height", config->window_state.h);
    }

    return fclose(fp) == 0;
}

void settings_clear(app_settings_t *config) {
    free_nullable(config->audio_device);
    free_nullable(config->language);
    free_nullable(config->ini_path);
    free_nullable(config->condb_path);
    free_nullable(config->key_dir);
}

#define BITRATE_300_MBPS 300000

int settings_optimal_bitrate(const SS4S_VideoCapabilities *capabilities, int w, int h, int fps) {
    (void) capabilities;
    (void) w;
    (void) h;
    (void) fps;
    return BITRATE_300_MBPS;
}

int settings_bitrate_for_link(double link_mbps) {
    double kbps = link_mbps * 800.0;
    if (!(kbps >= SETTINGS_BITRATE_MIN_KBPS)) {
        return SETTINGS_BITRATE_MIN_KBPS;
    }
    if (kbps >= SETTINGS_BITRATE_MAX_KBPS) {
        return SETTINGS_BITRATE_MAX_KBPS;
    }
    return (int) kbps / 1000 * 1000;
}


bool audio_config_valid(int config) {
    return find_ch_idx_by_config(config) >= 0;
}

int find_ch_idx_by_config(int config) {
    for (int i = 0; i < audio_config_len; i++) {
        if (audio_configs[i].configuration == config) {
            return i;
        }
    }
    return -1;
}

static const char *indexed_setting_serialize(const char *const values[], size_t count,
                                             int value, int fallback) {
    if ((unsigned int) value >= count) {
        value = fallback;
    }
    return values[value];
}

static int indexed_setting_parse(const char *value, const char *const values[],
                                 size_t count, int fallback) {
    if (value != NULL) {
        for (size_t i = 0; i < count; ++i) {
            if (strcmp(value, values[i]) == 0) {
                return (int) i;
            }
        }
    }
    return fallback;
}

static int settings_parse(app_settings_t *config, const char *section, const char *name, const char *value) {
    if (INI_FULL_MATCH("streaming", "width")) {
        set_int(&config->stream.width, value);
    } else if (INI_FULL_MATCH("streaming", "height")) {
        set_int(&config->stream.height, value);
    } else if (INI_FULL_MATCH("streaming", "net_fps")) {
        set_int(&config->stream.fps, value);
    } else if (INI_FULL_MATCH("streaming", "bitrate")) {
        set_int(&config->stream.bitrate, value);
    } else if (INI_FULL_MATCH("streaming", "packetsize")) {
        set_int(&config->stream.packetSize, value);
    } else if (INI_FULL_MATCH("streaming", "rotate")) {
        set_int(&config->rotate, value);
    } else if (INI_FULL_MATCH("streaming", "auto_adjust_bitrate")) {
        config->auto_adjust_bitrate = INI_IS_TRUE(value);
    } else if (INI_FULL_MATCH("streaming", "abr_mode")) {
        set_int(&config->abr_mode, value);
        if (config->abr_mode < 0 || config->abr_mode > 2) {
            config->abr_mode = 0;
        }
    } else if (INI_NAME_MATCH("hevc")) {
        config->hevc = INI_IS_TRUE(value);
    } else if (INI_FULL_MATCH("video", "av1") || INI_NAME_MATCH("av1")) {
        config->av1 = INI_IS_TRUE(value);
    } else if (INI_FULL_MATCH("video", "video_simple_sdp")) {
        /* Legacy: ignored; RFI always on for HEVC. */
    } else if (INI_FULL_MATCH("video", "presentation_offset_ms")) {
        /* Legacy: ignored; tight sync uses a fixed presentation offset in the decoder. */
    } else if (INI_NAME_MATCH("show_stats_on_start")) {
        config->show_stats_on_start = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("show_stats_compact")) {
        config->show_stats_compact = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("show_logs")) {
        config->show_logs = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("hdr")) {
        config->hdr = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("force_10bit")) {
        config->force_10bit = INI_IS_TRUE(value);
    } else if (INI_FULL_MATCH("video", "client_refresh_rate_x100")) {
        set_int(&config->client_refresh_rate_x100, value);
        if (config->client_refresh_rate_x100 < 0) {
            config->client_refresh_rate_x100 = 0;
        } else if (config->client_refresh_rate_x100 > 24000) {
            config->client_refresh_rate_x100 = 24000;
        }
    } else if (INI_NAME_MATCH("game_mode")) {
        config->game_mode = INI_IS_TRUE(value);
    } else if (INI_FULL_MATCH("video", "stream_pacing") ||
               INI_FULL_MATCH("video", "pause_at_decode_time") ||
               INI_FULL_MATCH("video", "smooth_presentation") ||
               INI_FULL_MATCH("video", "smooth_frame_pacing") ||
               INI_FULL_MATCH("video", "soft_recovery") ||
               INI_FULL_MATCH("video", "experimental_frame_pacer") ||
               INI_FULL_MATCH("video", "vsync_pacing") ||
               INI_NAME_MATCH("stream_hud") ||
               INI_NAME_MATCH("high_priority_stream")) {
        /* Legacy keys ignored (removed from settings). */
    } else if (INI_FULL_MATCH("video", "force_full_color_range")) {
        config->force_full_color_range = INI_IS_TRUE(value);
    } else if (INI_FULL_MATCH("video", "cadence_pacing")) {
        /* Retired: C5 NDL HEVC ignores future PTS, so host-clock pacing changed nothing. */
    } else if (INI_FULL_MATCH("video", "frame_drop_threshold")) {
        /* Retired (#101): the C5 render queue never reaches the threshold, 4K120 delay unchanged. */
    } else if (INI_FULL_MATCH("video", "render_queue_frames")) {
        /* Retired V-Sync queue: keep 0 so old ini files cannot re-enable it. */
        config->render_queue_frames = 0;
    } else if (INI_NAME_MATCH("sops")) {
        config->sops = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("localaudio")) {
        config->localaudio = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("quitappafter")) {
        config->quitappafter = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("autoresume")) {
        config->autoresume = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("virtual_mouse")) {
        config->virtual_mouse = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("touchpad_mode")) {
        config->touchpad_mode = indexed_setting_parse(
                value, touchpad_mode_values, SETTINGS_COUNT(touchpad_mode_values),
                TOUCHPAD_MODE_NATIVE);
    } else if (INI_NAME_MATCH("touchpad_speed")) {
        set_int(&config->touchpad_speed, value);
        if (config->touchpad_speed < TOUCHPAD_SPEED_MIN) {
            config->touchpad_speed = TOUCHPAD_SPEED_MIN;
        } else if (config->touchpad_speed > TOUCHPAD_SPEED_MAX) {
            config->touchpad_speed = TOUCHPAD_SPEED_MAX;
        }
    } else if (INI_NAME_MATCH("touchpad_multitouch")) {
        config->touchpad_multitouch = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("touchpad_natural_scroll")) {
        config->touchpad_natural_scroll = INI_IS_TRUE(value);
    } else if (INI_NAME_MATCH("stick_deadzone")) {
        set_int(&config->stick_deadzone, value);
        if (config->stick_deadzone < 0) {
            config->stick_deadzone = 0;
        } else if (config->stick_deadzone > 100) {
            config->stick_deadzone = 100;
        }
    } else if (INI_NAME_MATCH("home_key_to_host")) {
        config->home_key_to_host = INI_IS_TRUE(value);
    } else if (INI_FULL_MATCH("audio", "device")) {
        set_string(&config->audio_device, value);
    } else if (INI_NAME_MATCH("language")) {
        set_string(&config->language, value);
    } else if (INI_NAME_MATCH("fullscreen")) {
#if FEATURE_FORCE_FULLSCREEN
        config->fullscreen = true;
#else
        config->fullscreen = INI_IS_TRUE(value);
#endif
    } else if (INI_NAME_MATCH("debug_level")) {
        set_int(&config->debug_level, value);
    } else if (INI_NAME_MATCH("launcher_grid_rows")) {
        set_int(&config->launcher_grid_rows, value);
        if (config->launcher_grid_rows < LAUNCHER_GRID_ROWS_MIN ||
            config->launcher_grid_rows > LAUNCHER_GRID_ROWS_MAX) {
            config->launcher_grid_rows = LAUNCHER_GRID_ROWS_DEFAULT;
        }
    } else if (INI_FULL_MATCH("window", "x")) {
        set_int(&config->window_state.x, value);
    } else if (INI_FULL_MATCH("window", "y")) {
        set_int(&config->window_state.y, value);
    } else if (INI_FULL_MATCH("window", "width")) {
        set_int(&config->window_state.w, value);
    } else if (INI_FULL_MATCH("window", "height")) {
        set_int(&config->window_state.h, value);
    }
    return 1;
}

/* Builds before the Aurora rename kept settings in moonlight.ini. Move that file to
 * aurora.ini the first time, so an upgrade keeps them. Once aurora.ini exists a
 * leftover moonlight.ini is never read again. */
static void settings_migrate_legacy_ini(const app_settings_t *config) {
    /* Only when aurora.ini is known to be missing: rename() would overwrite it. */
    if (access(config->ini_path, F_OK) == 0 || errno != ENOENT) {
        return;
    }
    char *legacy_path = path_join(config->conf_dir, CONF_NAME_LEGACY_SETTINGS);
    if (rename(legacy_path, config->ini_path) == 0) {
        commons_log_info("Settings", "Moved %s to %s", legacy_path, config->ini_path);
    } else if (errno != ENOENT) {
        commons_log_warn("Settings", "Failed to move %s to %s: %s", legacy_path, config->ini_path,
                         strerror(errno));
    }
    free(legacy_path);
}

static void set_string(char **field, const char *value) {
    free_nullable(*field);
    *field = value != NULL ? strdup(value) : NULL;
}

static void set_int(int *field, const char *value) {
    if (value == NULL) {
        *field = 0;
        return;
    }
    errno = 0;
    int val = (int) strtol(value, NULL, 10);
    if (errno != 0) {
        *field = 0;
        return;
    }
    *field = val;
}