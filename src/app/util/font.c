#include "font.h"
#include "ui/config.h"
#include "i18n.h"
#include "res.h"

#include <fontconfig/fontconfig.h>


static bool fontset_load_fc(app_fontset_t *set, FcPattern *font);

static bool fontset_load_mem(app_fontset_t *set, const char *name, const void *mem, size_t size);

static void fontset_destroy_fonts(app_fontset_t *fontset);

static bool fontset_load_figtree(app_fontset_t *set);

int app_font_init(app_fonts_t *fonts, int dpi) {
    app_fontset_t fontset = {
            .small_size = _LV_DPX_CALC(dpi, 14),
            .normal_size = _LV_DPX_CALC(dpi, 16),
            .large_size = _LV_DPX_CALC(dpi, 19)
    };
    app_fontset_t iconfonts = fontset;
    if (!fontset_load_mem(&iconfonts, "MaterialIcons", res_mat_iconfont_data, res_mat_iconfont_size)) {
        return -1;
    }
    //does not necessarily have to be a specific name.  You could put anything here and Fontconfig WILL find a font for you
    FcPattern *pattern = FcNameParse((const FcChar8 *) FONT_FAMILY);
    if (!pattern) {
        fontset_destroy_fonts(&iconfonts);
        return -1;
    }

    FcConfigSubstitute(NULL, pattern, FcMatchPattern);
    FcDefaultSubstitute(pattern);

    FcResult result;

    FcPattern *font = FcFontMatch(NULL, pattern, &result);
    if (font == NULL) {
        return -1;
    }
    if (!fontset_load_fc(&fontset, font)) {
        return -1;
    }
    if (font) {
        FcPatternDestroy(font);
        font = NULL;
    }
    FcPatternDestroy(pattern);
    pattern = NULL;
#ifdef FONT_FAMILY_FALLBACK
    const i18n_entry_t *loc_entry = i18n_entry(i18n_locale());
    pattern = FcNameParse((const FcChar8 *) ((loc_entry && loc_entry->font) ? loc_entry->font : FONT_FAMILY_FALLBACK));
    if (pattern != NULL) {
        FcLangSet *ls = FcLangSetCreate();
        if (loc_entry) {
            FcLangSetAdd(ls, (const FcChar8 *) loc_entry->locale);
            FcPatternAddLangSet(pattern, FC_LANG, ls);
        }

        FcConfigSubstitute(NULL, pattern, FcMatchPattern);
        FcDefaultSubstitute(pattern);

        font = FcFontMatch(NULL, pattern, &result);
        if (font != NULL) {
            fontset.fallback = calloc(1, sizeof(app_fontset_t));
            fontset.fallback->small_size = fontset.small_size;
            fontset.fallback->normal_size = fontset.normal_size;
            fontset.fallback->large_size = fontset.large_size;
            if (fontset_load_fc(fontset.fallback, font)) {
                fontset.normal->fallback = fontset.fallback->normal;
                fontset.large->fallback = fontset.fallback->large;
                fontset.small->fallback = fontset.fallback->small;
            } else {
                free(fontset.fallback);
                fontset.fallback = NULL;
            }
            FcPatternDestroy(font);
            font = NULL;
        }
        FcLangSetDestroy(ls);
        FcPatternDestroy(pattern);
        pattern = NULL;
    }
#endif
    /* Eigen variant: Figtree first (Nightjar's typeface, 222 Latin glyphs); the system font found above, with
     * its own locale fallback, stays behind it for every glyph Figtree lacks. Without Figtree, as before. */
    app_fontset_t figtree = fontset;
    figtree.fallback = NULL;
    if (fontset_load_figtree(&figtree)) {
        figtree.fallback = calloc(1, sizeof(app_fontset_t));
        if (figtree.fallback != NULL) {
            *figtree.fallback = fontset;
            figtree.normal->fallback = fontset.normal;
            figtree.large->fallback = fontset.large;
            figtree.small->fallback = fontset.small;
            fontset = figtree;
        } else {
            lv_ft_font_destroy(figtree.large);
            lv_ft_font_destroy(figtree.normal);
            lv_ft_font_destroy(figtree.small);
        }
    }
    fonts->fonts = fontset;
    fonts->icons = iconfonts;
    return 0;
}

void app_font_deinit(app_fonts_t *fonts) {
    fontset_destroy_fonts(&fonts->fonts);
    fontset_destroy_fonts(&fonts->icons);
}

static bool fontset_load_fc(app_fontset_t *set, FcPattern *font) {
    //The pointer stored in 'file' is tied to 'font'; therefore, when 'font' is freed, this pointer is freed automatically.
    //If you want to return the filename of the selected font, pass a buffer and copy the file name into that buffer
    FcChar8 *file = NULL;

    if (FcPatternGetString(font, FC_FILE, 0, &file) == FcResultMatch) {
        lv_ft_info_t ft_info = {.name=(char *) file, .style = FT_FONT_STYLE_NORMAL, .weight = set->normal_size};
        if (lv_ft_font_init(&ft_info)) {
            set->normal = ft_info.font;
        }
        lv_ft_info_t ft_info_lg = {.name=(char *) file, .style = FT_FONT_STYLE_NORMAL, .weight = set->large_size};
        if (lv_ft_font_init(&ft_info_lg)) {
            set->large = ft_info_lg.font;
        }
        lv_ft_info_t ft_info_sm = {.name=(char *) file, .style = FT_FONT_STYLE_NORMAL, .weight = set->small_size};
        if (lv_ft_font_init(&ft_info_sm)) {
            set->small = ft_info_sm.font;
        }
        return true;
    }
    return false;
}

static bool fontset_load_mem(app_fontset_t *set, const char *name, const void *mem, size_t size) {
    lv_ft_info_t ft_info = {.name = name, .mem=mem, .mem_size = size, .style = FT_FONT_STYLE_NORMAL,
            .weight = set->normal_size};
    if (lv_ft_font_init(&ft_info)) {
        set->normal = ft_info.font;
    }
    lv_ft_info_t ft_info_lg = {.name = name, .mem=mem, .mem_size = size, .style = FT_FONT_STYLE_NORMAL,
            .weight = set->large_size};
    if (lv_ft_font_init(&ft_info_lg)) {
        set->large = ft_info_lg.font;
    }
    lv_ft_info_t ft_info_sm = {.name = name, .mem=mem, .mem_size = size, .style = FT_FONT_STYLE_NORMAL,
            .weight = set->small_size};
    if (lv_ft_font_init(&ft_info_sm)) {
        set->small = ft_info_sm.font;
    }
    if (!set->small || !set->normal || !set->large) {
        if (set->small) {
            lv_ft_font_destroy(set->small);
            set->small = NULL;
        }
        if (set->normal) {
            lv_ft_font_destroy(set->normal);
            set->normal = NULL;
        }
        if (set->large) {
            lv_ft_font_destroy(set->large);
            set->large = NULL;
        }
        return false;
    }
    return true;
}

static void fontset_destroy_fonts(app_fontset_t *fontset) {
    lv_ft_font_destroy(fontset->large);
    lv_ft_font_destroy(fontset->normal);
    lv_ft_font_destroy(fontset->small);
    /* Figtree -> system font -> locale fallback: each level owns the next. */
    app_fontset_t *fallback = fontset->fallback;
    while (fallback) {
        app_fontset_t *next = fallback->fallback;
        lv_ft_font_destroy(fallback->large);
        lv_ft_font_destroy(fallback->normal);
        lv_ft_font_destroy(fallback->small);
        free(fallback);
        fallback = next;
    }
}

/* Body and small text in Figtree 400, large text (titles) in Figtree 600. */
static bool fontset_load_figtree(app_fontset_t *set) {
    lv_ft_info_t sm = {.name = "Figtree-400", .mem = res_figtree_400_data, .mem_size = res_figtree_400_size,
            .style = FT_FONT_STYLE_NORMAL, .weight = set->small_size};
    lv_ft_info_t nm = {.name = "Figtree-400", .mem = res_figtree_400_data, .mem_size = res_figtree_400_size,
            .style = FT_FONT_STYLE_NORMAL, .weight = set->normal_size};
    lv_ft_info_t lg = {.name = "Figtree-600", .mem = res_figtree_600_data, .mem_size = res_figtree_600_size,
            .style = FT_FONT_STYLE_NORMAL, .weight = set->large_size};
    set->small = lv_ft_font_init(&sm) ? sm.font : NULL;
    set->normal = lv_ft_font_init(&nm) ? nm.font : NULL;
    set->large = lv_ft_font_init(&lg) ? lg.font : NULL;
    if (set->small && set->normal && set->large) {
        return true;
    }
    lv_ft_font_destroy(set->small);
    lv_ft_font_destroy(set->normal);
    lv_ft_font_destroy(set->large);
    set->small = set->normal = set->large = NULL;
    return false;
}