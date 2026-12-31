/*
 * SPDX-FileCopyrightText: 2019-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test color functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/plugins/weechat-plugin.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/plugins/plugin.h"
#include "src/gui/gui-line.h"

extern int gui_color_use_term_colors;
extern int gui_color_num_pairs;
extern struct t_gui_buffer *gui_color_buffer;
extern int gui_color_term_colors;
extern int gui_color_term_direct_colors;
extern int gui_color_term_direct_indexed;
extern int gui_color_pairs_used;
extern int gui_color_warning_pairs_full;
extern int gui_color_pairs_auto_reset;
extern int gui_color_get_pair (int fg, int bg);
extern int gui_color_get_valid_term_color (int color);
extern int gui_color_alloc_pair (void);
extern void gui_color_pair_direct_key_get_colors (const void *key, int *fg,
                                                  int *bg);
extern void gui_color_direct_color_string (int color, char *buffer, int size);
extern char *gui_color_buffer_rgb_line (const int *colors, int count);
extern char *gui_color_buffer_palette_line (const char *label,
                                            int label_width, int rgb);
extern int gui_color_buffer_sample_rgb;
extern int *gui_color_buffer_get_pairs (int *count, int *count_rgb);
extern int gui_color_buffer_input_cb (const void *pointer, void *data,
                                      struct t_gui_buffer *buffer,
                                      const char *input_data);
extern int gui_color_palette_rgb (int color, int limit);
extern int gui_color_convert_rgb_to_term_range (int rgb, int first,
                                                int limit);
extern int gui_color_rgb_parse (const char *string);
extern int gui_color_rgb_to_number (int rgb);
extern int gui_color_extended_value (const char *string, int *rgb,
                                     int *color);
extern int gui_color_downgrade_rgb_term (int rgb);
extern int gui_color_code_size_number (const char *string, int with_attr,
                                       int *number);
extern void gui_color_info_rgb (char *buffer, int size);
}

/*
 * Check if a line of a buffer contains a string.
 *
 * Return:
 *   1: string found in a line
 *   0: string not found
 */

int
test_gui_color_buffer_contains (struct t_gui_buffer *buffer,
                                const char *string)
{
    struct t_gui_line *ptr_line;

    if (!buffer)
        return 0;

    for (ptr_line = buffer->own_lines->first_line; ptr_line;
         ptr_line = ptr_line->next_line)
    {
        if (ptr_line->data->message
            && strstr (ptr_line->data->message, string))
        {
            return 1;
        }
    }

    return 0;
}

#define WEE_CHECK_DECODE(__result, __string, __replacement)             \
    decoded = gui_color_decode (__string, __replacement);               \
    STRCMP_EQUAL(__result, decoded);                                    \
    free (decoded);

#define WEE_CHECK_EMPHASIZE(__result, __string, __search,               \
                            __case_sensitive, __regex)                  \
    emphasized = gui_color_emphasize (__string, __search,               \
                                      __case_sensitive, __regex);       \
    STRCMP_EQUAL(__result, emphasized);                                 \
    free (emphasized);

TEST_GROUP(GuiColor)
{
};

/*
 * Test functions:
 *   gui_color_from_option
 *   gui_color_search_config
 */

TEST(GuiColor, FromOption)
{
    struct t_config_file *config;
    struct t_config_section *section;
    struct t_config_option *option_int, *option_color, *option_string;
    struct t_config_option *ptr_option;
    char str_color[64];

    config = config_file_new (NULL, "test_color", NULL, NULL, NULL);
    CHECK(config);
    section = config_file_new_section (config, "look", 0, 0,
                                       NULL, NULL, NULL,
                                       NULL, NULL, NULL,
                                       NULL, NULL, NULL,
                                       NULL, NULL, NULL,
                                       NULL, NULL, NULL);
    CHECK(section);
    option_int = config_file_new_option (
        config, section, "int", "integer", "", NULL, 0, 100, "50", NULL, 0,
        NULL, NULL, NULL,
        NULL, NULL, NULL,
        NULL, NULL, NULL);
    CHECK(option_int);
    option_color = config_file_new_option (
        config, section, "color", "color", "", NULL, -1, 0, "red", "red", 1,
        NULL, NULL, NULL,
        NULL, NULL, NULL,
        NULL, NULL, NULL);
    CHECK(option_color);
    option_string = config_file_new_option (
        config, section, "string", "string", "", NULL, 0, 0, "blue", "blue", 1,
        NULL, NULL, NULL,
        NULL, NULL, NULL,
        NULL, NULL, NULL);
    CHECK(option_string);

    POINTERS_EQUAL(NULL, gui_color_from_option (NULL));
    POINTERS_EQUAL(NULL, gui_color_from_option (option_int));

    /* Color and string options with a value. */
    snprintf (str_color, sizeof (str_color), "%s",
              gui_color_get_custom ("red"));
    STRCMP_EQUAL(str_color, gui_color_from_option (option_color));
    STRCMP_EQUAL(str_color, gui_color_search_config ("test_color.look.color"));
    snprintf (str_color, sizeof (str_color), "%s",
              gui_color_get_custom ("blue"));
    STRCMP_EQUAL(str_color, gui_color_from_option (option_string));
    STRCMP_EQUAL(str_color,
                 gui_color_search_config ("test_color.look.string"));

    /* Color and string options with a null value. */
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_CHANGED,
                config_file_option_set_null (option_color, 0));
    POINTERS_EQUAL(NULL, option_color->value);
    POINTERS_EQUAL(NULL, gui_color_from_option (option_color));
    POINTERS_EQUAL(NULL, gui_color_search_config ("test_color.look.color"));
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_CHANGED,
                config_file_option_set_null (option_string, 0));
    POINTERS_EQUAL(NULL, gui_color_from_option (option_string));
    POINTERS_EQUAL(NULL, gui_color_search_config ("test_color.look.string"));

    /* Color option of a plugin with min 0: color by name. */
    ptr_option = config_file_new_option (
        config, section, "color_min0", "color", "", NULL, 0, 0, "red", "red", 0,
        NULL, NULL, NULL,
        NULL, NULL, NULL,
        NULL, NULL, NULL);
    CHECK(ptr_option);
    snprintf (str_color, sizeof (str_color), "%s",
              gui_color_get_custom ("red"));
    STRCMP_EQUAL(str_color, gui_color_from_option (ptr_option));
    STRCMP_EQUAL(str_color,
                 gui_color_search_config ("test_color.look.color_min0"));

    config_file_free (config);

    /* WeeChat color option with a color index: WeeChat color. */
    STRCMP_EQUAL(GUI_COLOR(GUI_COLOR_CHAT_NICK),
                 gui_color_from_option (config_color_chat_nick));
    STRCMP_EQUAL(GUI_COLOR(GUI_COLOR_CHAT_NICK),
                 gui_color_search_config ("chat_nick"));
    STRCMP_EQUAL(GUI_COLOR(GUI_COLOR_CHAT_NICK),
                 gui_color_search_config ("weechat.color.chat_nick"));

    /* WeeChat color option without color index: color by name. */
    snprintf (str_color, sizeof (str_color), "%s",
              gui_color_get_custom (
                  gui_color_get_name (CONFIG_COLOR(config_color_chat_bg))));
    STRCMP_EQUAL(str_color, gui_color_from_option (config_color_chat_bg));

    /* Bar color option (min is 0): color by name. */
    ptr_option = config_file_search_option (
        weechat_config_file, weechat_config_section_bar, "status.color_fg");
    CHECK(ptr_option);
    snprintf (str_color, sizeof (str_color), "%s",
              gui_color_get_custom (
                  gui_color_get_name (CONFIG_COLOR(ptr_option))));
    STRCMP_EQUAL(str_color, gui_color_from_option (ptr_option));
    STRCMP_EQUAL(str_color,
                 gui_color_search_config ("weechat.bar.status.color_fg"));
}

/*
 * Test functions:
 *   gui_color_get_custom
 */

TEST(GuiColor, GetCustom)
{
    char string[32];

    STRCMP_EQUAL("", gui_color_get_custom (NULL));
    STRCMP_EQUAL("", gui_color_get_custom (""));

    /* reset */
    snprintf (string, sizeof (string), "%c", GUI_COLOR_RESET_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("reset"));

    /* resetcolor */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_RESET_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("resetcolor"));

    /* emphasis */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_EMPHASIS_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("emphasis"));

    /* save */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_SAVE_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("save"));

    /* restore */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_RESTORE_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("restore"));

    /* blink */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_SET_ATTR_CHAR,
              GUI_COLOR_ATTR_BLINK_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("blink"));

    /* -blink */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_REMOVE_ATTR_CHAR,
              GUI_COLOR_ATTR_BLINK_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("-blink"));

    /* dim */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_SET_ATTR_CHAR,
              GUI_COLOR_ATTR_DIM_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("dim"));

    /* -dim */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_REMOVE_ATTR_CHAR,
              GUI_COLOR_ATTR_DIM_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("-dim"));

    /* bold */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_SET_ATTR_CHAR,
              GUI_COLOR_ATTR_BOLD_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("bold"));

    /* -bold */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_REMOVE_ATTR_CHAR,
              GUI_COLOR_ATTR_BOLD_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("-bold"));

    /* reverse */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_SET_ATTR_CHAR,
              GUI_COLOR_ATTR_REVERSE_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("reverse"));

    /* -reverse */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_REMOVE_ATTR_CHAR,
              GUI_COLOR_ATTR_REVERSE_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("-reverse"));

    /* italic */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_SET_ATTR_CHAR,
              GUI_COLOR_ATTR_ITALIC_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("italic"));

    /* -italic */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_REMOVE_ATTR_CHAR,
              GUI_COLOR_ATTR_ITALIC_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("-italic"));

    /* underline */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_SET_ATTR_CHAR,
              GUI_COLOR_ATTR_UNDERLINE_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("underline"));

    /* -underline */
    snprintf (string, sizeof (string),
              "%c%c",
              GUI_COLOR_REMOVE_ATTR_CHAR,
              GUI_COLOR_ATTR_UNDERLINE_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("-underline"));

    /* bar_fg */
    snprintf (string, sizeof (string),
              "%c%c%c",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_FG_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("bar_fg"));

    /* bar_delim */
    snprintf (string, sizeof (string),
              "%c%c%c",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_DELIM_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("bar_delim"));

    /* bar_bg */
    snprintf (string, sizeof (string),
              "%c%c%c",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_BG_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("bar_bg"));

    /* Only delimiter (no-op) */
    STRCMP_EQUAL("", gui_color_get_custom (","));
    STRCMP_EQUAL("", gui_color_get_custom (":"));

    /* fg color */
    snprintf (string, sizeof (string),
              "%c%c09",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_FG_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("blue"));

    /* fg color, delimiter and no bg color */
    snprintf (string, sizeof (string),
              "%c%c09",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_FG_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("blue,"));
    STRCMP_EQUAL(string, gui_color_get_custom ("blue:"));

    /* bg color */
    snprintf (string, sizeof (string),
              "%c%c09",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_BG_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom (",blue"));
    STRCMP_EQUAL(string, gui_color_get_custom (":blue"));

    /* fg+bg color */
    snprintf (string, sizeof (string),
              "%c%c08~09",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_FG_BG_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("yellow,blue"));
    STRCMP_EQUAL(string, gui_color_get_custom ("yellow:blue"));

    /* fg terminal color */
    snprintf (string, sizeof (string),
              "%c%c%c00214",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_FG_CHAR,
              GUI_COLOR_EXTENDED_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("214"));

    /* bg terminal color */
    snprintf (string, sizeof (string),
              "%c%c%c00214",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_BG_CHAR,
              GUI_COLOR_EXTENDED_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom (",214"));
    STRCMP_EQUAL(string, gui_color_get_custom (":214"));

    /* fg+bg terminal color */
    snprintf (string, sizeof (string),
              "%c%c%c00227~%c00240",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_FG_BG_CHAR,
              GUI_COLOR_EXTENDED_CHAR,
              GUI_COLOR_EXTENDED_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("227,240"));
    STRCMP_EQUAL(string, gui_color_get_custom ("227:240"));

    /* fg terminal color + bg color */
    snprintf (string, sizeof (string),
              "%c%c%c00227~09",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_FG_BG_CHAR,
              GUI_COLOR_EXTENDED_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("227,blue"));
    STRCMP_EQUAL(string, gui_color_get_custom ("227:blue"));

    /* fg color with attributes + bg terminal color */
    snprintf (string, sizeof (string),
              "%c%c%c_/00227~09",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_FG_BG_CHAR,
              GUI_COLOR_EXTENDED_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("_/227,blue"));
    STRCMP_EQUAL(string, gui_color_get_custom ("_/227:blue"));
}

/*
 * Test functions:
 *   gui_color_convert_rgb_to_term
 *   gui_color_convert_rgb_to_term_display
 *   gui_color_convert_rgb_to_term_range
 */

TEST(GuiColor, ConvertRgbToTerm)
{
    LONGS_EQUAL(0, gui_color_convert_rgb_to_term (0x000000, 256));
    LONGS_EQUAL(8, gui_color_convert_rgb_to_term (0x808080, 256));
    LONGS_EQUAL(154, gui_color_convert_rgb_to_term (0xafff00, 256));
    LONGS_EQUAL(11, gui_color_convert_rgb_to_term (0xafff00, 64));

    /* Terminal with 88 colors: its own palette after the 16 basic colors. */
    LONGS_EQUAL(0x000000, gui_color_palette_rgb (16, 88));
    LONGS_EQUAL(0x8b0000, gui_color_palette_rgb (32, 88));
    LONGS_EQUAL(0xffffff, gui_color_palette_rgb (79, 88));
    LONGS_EQUAL(0x2e2e2e, gui_color_palette_rgb (80, 88));
    LONGS_EQUAL(0xe7e7e7, gui_color_palette_rgb (87, 88));
    LONGS_EQUAL(-1, gui_color_palette_rgb (88, 88));
    LONGS_EQUAL(gui_color_term256[52], gui_color_palette_rgb (52, 256));
    LONGS_EQUAL(81, gui_color_convert_rgb_to_term (0x5f5f5f, 88));
    LONGS_EQUAL(15, gui_color_convert_rgb_to_term (0xffffff, 88));
    LONGS_EQUAL(52, gui_color_convert_rgb_to_term (0xcd8b00, 88));
    LONGS_EQUAL(1, gui_color_convert_rgb_to_term (0x5f0000, 88));

    /* invalid limit */
    LONGS_EQUAL(0, gui_color_convert_rgb_to_term (0x808080, 0));
    LONGS_EQUAL(0, gui_color_convert_rgb_to_term (0x808080, -1));
    LONGS_EQUAL(8, gui_color_convert_rgb_to_term (0x808080, 257));
    LONGS_EQUAL(0, gui_color_convert_rgb_to_term (0x010203, 100000000));

    /* For display: colors 0-15 (theme of terminal) are not used. */
    LONGS_EQUAL(244, gui_color_convert_rgb_to_term_display (0x808080, 256));
    LONGS_EQUAL(196, gui_color_convert_rgb_to_term_display (0xff0000, 256));
    LONGS_EQUAL(79, gui_color_convert_rgb_to_term_display (0xffffff, 88));
    LONGS_EQUAL(8, gui_color_convert_rgb_to_term_display (0x808080, 16));
    LONGS_EQUAL(0, gui_color_convert_rgb_to_term_display (0x808080, 0));
    LONGS_EQUAL(8, gui_color_convert_rgb_to_term_range (0x808080, 300, 256));
}

/*
 * Test functions:
 *   gui_color_convert_term_to_direct
 */

TEST(GuiColor, ConvertTermToDirect)
{
    /* default color and basic ANSI colors: unchanged */
    LONGS_EQUAL(-1, gui_color_convert_term_to_direct (-1, 8));
    LONGS_EQUAL(0, gui_color_convert_term_to_direct (0, 8));
    LONGS_EQUAL(1, gui_color_convert_term_to_direct (1, 8));
    LONGS_EQUAL(7, gui_color_convert_term_to_direct (7, 8));

    /* out of range: unchanged */
    LONGS_EQUAL(-2, gui_color_convert_term_to_direct (-2, 8));
    LONGS_EQUAL(256, gui_color_convert_term_to_direct (256, 8));
    LONGS_EQUAL(0x123456, gui_color_convert_term_to_direct (0x123456, 8));

    /* colors converted to RGB */
    LONGS_EQUAL(0x808080, gui_color_convert_term_to_direct (8, 8));
    LONGS_EQUAL(0xff0000, gui_color_convert_term_to_direct (9, 8));
    LONGS_EQUAL(0xffffff, gui_color_convert_term_to_direct (15, 8));
    LONGS_EQUAL(0x00015f, gui_color_convert_term_to_direct (17, 8));
    LONGS_EQUAL(0xff0000, gui_color_convert_term_to_direct (196, 8));
    LONGS_EQUAL(0xeeeeee, gui_color_convert_term_to_direct (255, 8));

    /*
     * RGB values < 256 (blue only, including black): green set to 1 so that
     * it is not a palette index ("xterm-direct256" uses indexes 0-255)
     */
    LONGS_EQUAL(0x000100, gui_color_convert_term_to_direct (16, 8));

    /* 16 palette colors (like "xterm-direct16") */
    LONGS_EQUAL(8, gui_color_convert_term_to_direct (8, 16));
    LONGS_EQUAL(15, gui_color_convert_term_to_direct (15, 16));
    LONGS_EQUAL(0x000100, gui_color_convert_term_to_direct (16, 16));
    LONGS_EQUAL(0xeeeeee, gui_color_convert_term_to_direct (255, 16));

    /* 256 palette colors (like "xterm-direct256") */
    LONGS_EQUAL(-1, gui_color_convert_term_to_direct (-1, 256));
    LONGS_EQUAL(8, gui_color_convert_term_to_direct (8, 256));
    LONGS_EQUAL(16, gui_color_convert_term_to_direct (16, 256));
    LONGS_EQUAL(255, gui_color_convert_term_to_direct (255, 256));
    LONGS_EQUAL(256, gui_color_convert_term_to_direct (256, 256));
}

/*
 * Test functions:
 *   gui_color_info_term_colors
 */

TEST(GuiColor, InfoTermColors)
{
    char str_info_no_direct[1024], str_info_256[1024], str_info_8[1024];
    int old_direct_colors, old_direct_indexed;

    old_direct_colors = gui_color_term_direct_colors;
    old_direct_indexed = gui_color_term_direct_indexed;

    gui_color_term_direct_colors = 0;
    gui_color_info_term_colors (str_info_no_direct, sizeof (str_info_no_direct));
    gui_color_term_direct_colors = 1;
    gui_color_term_direct_indexed = 256;
    gui_color_info_term_colors (str_info_256, sizeof (str_info_256));
    gui_color_term_direct_indexed = 8;
    gui_color_info_term_colors (str_info_8, sizeof (str_info_8));

    gui_color_term_direct_colors = old_direct_colors;
    gui_color_term_direct_indexed = old_direct_indexed;

    /* note: $TERM is in the string, it can contain "direct" */
    CHECK(strstr (str_info_no_direct, "COLORS: "));
    CHECK(!strstr (str_info_no_direct, " (direct, palette:"));
    CHECK(strstr (str_info_256, " (direct, palette: 256), "));
    CHECK(strstr (str_info_8, " (direct, palette: 8), "));
}

/*
 * Test functions:
 *   gui_color_hue_to_rgb
 */

TEST(GuiColor, HueToRgb)
{
    LONGS_EQUAL(0xff0000, gui_color_hue_to_rgb (0));
    LONGS_EQUAL(0xff7f00, gui_color_hue_to_rgb (30));
    LONGS_EQUAL(0xffff00, gui_color_hue_to_rgb (60));
    LONGS_EQUAL(0x00ff00, gui_color_hue_to_rgb (120));
    LONGS_EQUAL(0x00ffff, gui_color_hue_to_rgb (180));
    LONGS_EQUAL(0x0000ff, gui_color_hue_to_rgb (240));
    LONGS_EQUAL(0xff00ff, gui_color_hue_to_rgb (300));
    LONGS_EQUAL(0xff0000, gui_color_hue_to_rgb (360));
    LONGS_EQUAL(0xff00ff, gui_color_hue_to_rgb (-60));
}

/*
 * Test functions:
 *   gui_color_buffer_rgb_line
 *   gui_color_buffer_display (RGB colors)
 */

TEST(GuiColor, BufferRgb)
{
    int colors[2] = { 0xff0000, 0x000080 };
    char expected[128], *str;

    /* line with 2 RGB colors as background */
    snprintf (expected, sizeof (expected), " %s %s %s",
              "\x19" "B@#ff0000", "\x19" "B@#000080", GUI_NO_COLOR);
    WEE_TEST_STR(expected, gui_color_buffer_rgb_line (colors, 2));
    snprintf (expected, sizeof (expected), " %s", GUI_NO_COLOR);
    WEE_TEST_STR(expected, gui_color_buffer_rgb_line (colors, 0));

    /* color buffer: rainbow (starts with red) and gray ramp (black, white) */
    gui_color_buffer_open ();
    CHECK(gui_color_buffer);
    CHECK(test_gui_color_buffer_contains (gui_color_buffer,
                                          "\x19" "B@#ff0000"));
    CHECK(test_gui_color_buffer_contains (gui_color_buffer,
                                          "\x19" "B@#000000"));
    CHECK(test_gui_color_buffer_contains (gui_color_buffer,
                                          "\x19" "B@#ffffff"));
    gui_buffer_close (gui_color_buffer);
    POINTERS_EQUAL(NULL, gui_color_buffer);
}

/*
 * Test functions:
 *   gui_color_buffer_get_pairs
 *   gui_color_buffer_display (pairs)
 */

TEST(GuiColor, BufferPairs)
{
    char str_pair[64];
    int old_direct_colors, old_use_term_colors, pair_term, pair_rgb1;
    int pair_rgb2, *pairs, count, count_rgb;

    old_direct_colors = gui_color_term_direct_colors;
    old_use_term_colors = gui_color_use_term_colors;
    gui_color_use_term_colors = 0;

    /* one pair of terminal colors and two pairs of RGB colors */
    gui_color_reset_pairs ();
    gui_color_term_direct_colors = 1;
    pair_term = gui_color_get_pair (214, -1);
    pair_rgb1 = gui_color_get_pair (gui_color_rgb_to_number (0x123456), -1);
    pair_rgb2 = gui_color_get_pair (gui_color_rgb_to_number (0x654321), -1);
    CHECK((pair_term > 0) && (pair_rgb1 > 0) && (pair_rgb2 > 0));
    LONGS_EQUAL(3, gui_color_pairs_used);

    /* pairs of RGB colors are not in the array */
    pairs = gui_color_buffer_get_pairs (&count, &count_rgb);
    CHECK(pairs);
    LONGS_EQUAL(1, count);
    LONGS_EQUAL(2, count_rgb);
    LONGS_EQUAL(pair_term, pairs[1]);
    free (pairs);

    /* color buffer: pair of terminal colors displayed, RGB pairs counted */
    gui_color_buffer_open ();
    CHECK(gui_color_buffer);
    snprintf (str_pair, sizeof (str_pair), "\x19@%05d", pair_term);
    CHECK(test_gui_color_buffer_contains (gui_color_buffer, str_pair));
    snprintf (str_pair, sizeof (str_pair), "\x19@%05d", pair_rgb1);
    CHECK(!test_gui_color_buffer_contains (gui_color_buffer, str_pair));
    CHECK(test_gui_color_buffer_contains (
              gui_color_buffer, " ... and 2 pairs with RGB colors"));

    /* terminal colors (alt-c): no count of RGB pairs */
    gui_color_use_term_colors = 1;
    gui_color_buffer_display ();
    CHECK(!test_gui_color_buffer_contains (gui_color_buffer,
                                           "pairs with RGB colors"));
    gui_color_use_term_colors = 0;

    /* no RGB pairs: no count */
    gui_color_reset_pairs ();
    CHECK(gui_color_get_pair (214, -1) > 0);
    gui_color_buffer_display ();
    CHECK(!test_gui_color_buffer_contains (gui_color_buffer,
                                           "pairs with RGB colors"));

    gui_buffer_close (gui_color_buffer);
    POINTERS_EQUAL(NULL, gui_color_buffer);
    gui_color_term_direct_colors = old_direct_colors;
    gui_color_use_term_colors = old_use_term_colors;
    gui_color_reset_pairs ();
}

/*
 * Test functions:
 *   gui_color_buffer_palette_line
 *   gui_color_buffer_display_palette_rgb
 */

TEST(GuiColor, BufferPaletteRgb)
{
    char *str;
    int old_direct_colors;

    /* palette indexes, label padded */
    str = gui_color_buffer_palette_line ("ab", 4, 0);
    CHECK(strncmp (str, " ab   ", 6) == 0);
    CHECK(strstr (str, "\x19" "B@00000   "));
    CHECK(strstr (str, "\x19" "B@00015   "));
    CHECK(!strstr (str, "#"));
    free (str);

    /* standard RGB values */
    str = gui_color_buffer_palette_line ("ab", 2, 1);
    CHECK(strncmp (str, " ab ", 4) == 0);
    CHECK(strstr (str, "\x19" "B@#000000   "));
    CHECK(strstr (str, "\x19" "B@#800000   "));
    CHECK(strstr (str, "\x19" "B@#ffffff   "));
    free (str);

    /* displayed in color buffer only with direct colors */
    old_direct_colors = gui_color_term_direct_colors;
    gui_color_buffer_open ();
    CHECK(gui_color_buffer);
    gui_color_term_direct_colors = 0;
    gui_color_buffer_display ();
    CHECK(!test_gui_color_buffer_contains (gui_color_buffer, "\x19" "B@#800000"));
    gui_color_term_direct_colors = 1;
    gui_color_buffer_display ();
    CHECK(test_gui_color_buffer_contains (gui_color_buffer, "\x19" "B@#800000"));
    gui_color_term_direct_colors = old_direct_colors;
    gui_buffer_close (gui_color_buffer);
}

/*
 * Test functions:
 *   gui_color_buffer_input_cb (RGB color)
 *   gui_color_buffer_display_sample
 */

TEST(GuiColor, BufferSample)
{
    char str_nearest[64];

    gui_color_buffer_open ();
    CHECK(gui_color_buffer);
    LONGS_EQUAL(-1, gui_color_buffer_sample_rgb);

    /* invalid RGB colors: ignored */
    gui_color_buffer_input_cb (NULL, NULL, gui_color_buffer, "#ff88");
    gui_color_buffer_input_cb (NULL, NULL, gui_color_buffer, "#ff880000");
    gui_color_buffer_input_cb (NULL, NULL, gui_color_buffer, "ff8800");
    LONGS_EQUAL(-1, gui_color_buffer_sample_rgb);
    CHECK(!test_gui_color_buffer_contains (gui_color_buffer, "Color #ff8800"));

    /* valid RGB color: displayed with nearest terminal color */
    gui_color_buffer_input_cb (NULL, NULL, gui_color_buffer, "#FF8800");
    LONGS_EQUAL(0xff8800, gui_color_buffer_sample_rgb);
    CHECK(test_gui_color_buffer_contains (gui_color_buffer, "Color #ff8800"));
    CHECK(test_gui_color_buffer_contains (gui_color_buffer,
                                          "\x19" "B@#ff8800      "));
    snprintf (str_nearest, sizeof (str_nearest),
              "nearest terminal color: %d ",
              gui_color_convert_rgb_to_term_display (0xff8800,
                                                    gui_color_term_colors));
    CHECK(test_gui_color_buffer_contains (gui_color_buffer, str_nearest));

    /* closing the buffer resets the color */
    gui_buffer_close (gui_color_buffer);
    LONGS_EQUAL(-1, gui_color_buffer_sample_rgb);
}

/*
 * Test functions:
 *   gui_color_suggest_term_direct
 */

TEST(GuiColor, SuggestTermDirect)
{
    STRCMP_EQUAL("xterm-direct256", gui_color_suggest_term_direct (NULL, 0));
    STRCMP_EQUAL("xterm-direct256", gui_color_suggest_term_direct ("", 0));
    STRCMP_EQUAL("xterm-direct256", gui_color_suggest_term_direct ("xterm", 0));
    STRCMP_EQUAL("xterm-direct256",
                 gui_color_suggest_term_direct ("xterm-256color", 0));
    STRCMP_EQUAL("xterm-direct256",
                 gui_color_suggest_term_direct ("xterm-ghostty", 0));
    STRCMP_EQUAL("xterm-direct256",
                 gui_color_suggest_term_direct ("unknown-term", 0));
    STRCMP_EQUAL("tmux-direct", gui_color_suggest_term_direct ("tmux", 0));
    STRCMP_EQUAL("tmux-direct",
                 gui_color_suggest_term_direct ("tmux-256color", 0));
    STRCMP_EQUAL("kitty-direct", gui_color_suggest_term_direct ("kitty", 0));
    STRCMP_EQUAL("foot-direct", gui_color_suggest_term_direct ("foot", 0));
    STRCMP_EQUAL("st-direct",
                 gui_color_suggest_term_direct ("st-256color", 0));
    STRCMP_EQUAL("xterm-direct256",
                 gui_color_suggest_term_direct ("stterm-256color", 0));

    /* GNU screen and Linux console: no TERM with direct colors */
    POINTERS_EQUAL(NULL, gui_color_suggest_term_direct ("screen", 0));
    POINTERS_EQUAL(NULL,
                   gui_color_suggest_term_direct ("screen-256color", 0));
    POINTERS_EQUAL(NULL,
                   gui_color_suggest_term_direct ("screen.xterm-256color", 0));
    POINTERS_EQUAL(NULL, gui_color_suggest_term_direct ("linux", 0));

    /* running under tmux: always "tmux-direct" */
    STRCMP_EQUAL("tmux-direct",
                 gui_color_suggest_term_direct ("screen-256color", 1));
    STRCMP_EQUAL("tmux-direct",
                 gui_color_suggest_term_direct ("xterm-256color", 1));
}

/*
 * Test functions:
 *   gui_color_info_rgb
 */

TEST(GuiColor, InfoRgb)
{
    char str_info[1024], *old_term, *old_tmux;
    const char *ptr_term;
    int old_direct_colors;

    old_direct_colors = gui_color_term_direct_colors;

    gui_color_term_direct_colors = 1;
    gui_color_info_rgb (str_info, sizeof (str_info));
    CHECK(strstr (str_info, "displayed as-is"));

    gui_color_term_direct_colors = 0;
    gui_color_info_rgb (str_info, sizeof (str_info));
    CHECK(strstr (str_info, "nearest terminal color"));

    /* No value of TERM with direct colors for this terminal (not in tmux). */
    ptr_term = getenv ("TERM");
    old_term = (ptr_term) ? strdup (ptr_term) : NULL;
    ptr_term = getenv ("TMUX");
    old_tmux = (ptr_term) ? strdup (ptr_term) : NULL;
    setenv ("TERM", "linux", 1);
    unsetenv ("TMUX");
    gui_color_info_rgb (str_info, sizeof (str_info));
    CHECK(strstr (str_info, "use a terminal with direct colors"));
    if (old_term)
        setenv ("TERM", old_term, 1);
    else
        unsetenv ("TERM");
    if (old_tmux)
        setenv ("TMUX", old_tmux, 1);
    free (old_term);
    free (old_tmux);

    gui_color_term_direct_colors = old_direct_colors;
}

/*
 * Test functions:
 *   gui_color_rgb_parse
 *   gui_color_rgb_to_direct
 *   gui_color_rgb_to_number
 *   gui_color_rgb_from_number
 *   gui_color_rgb_to_term_cached
 *   gui_color_extended_string
 */

TEST(GuiColor, Rgb)
{
    int number1, number2;

    /* parse */
    LONGS_EQUAL(-1, gui_color_rgb_parse (NULL));
    LONGS_EQUAL(-1, gui_color_rgb_parse (""));
    LONGS_EQUAL(-1, gui_color_rgb_parse ("#"));
    LONGS_EQUAL(-1, gui_color_rgb_parse ("#12345"));
    LONGS_EQUAL(-1, gui_color_rgb_parse ("#12345g"));
    LONGS_EQUAL(-1, gui_color_rgb_parse ("123456"));
    LONGS_EQUAL(0x000000, gui_color_rgb_parse ("#000000"));
    LONGS_EQUAL(0xff8800, gui_color_rgb_parse ("#ff8800"));
    LONGS_EQUAL(0xff8800, gui_color_rgb_parse ("#FF8800"));
    LONGS_EQUAL(0xabcdef, gui_color_rgb_parse ("#abcdef_text"));

    /* RGB to direct color */
    LONGS_EQUAL(-1, gui_color_rgb_to_direct (-1));
    LONGS_EQUAL(0x000100, gui_color_rgb_to_direct (0x000000));
    LONGS_EQUAL(0x0001ff, gui_color_rgb_to_direct (0x0000ff));
    LONGS_EQUAL(0x000100, gui_color_rgb_to_direct (0x000100));
    LONGS_EQUAL(0xff8800, gui_color_rgb_to_direct (0xff8800));

    /* RGB to color number (interned) */
    number1 = gui_color_rgb_to_number (0x123456);
    CHECK(number1 >= GUI_COLOR_RGB_FIRST);
    CHECK(number1 <= GUI_COLOR_RGB_LAST);
    LONGS_EQUAL(number1, gui_color_rgb_to_number (0x123456));
    number2 = gui_color_rgb_to_number (0x654321);
    CHECK(number2 >= GUI_COLOR_RGB_FIRST);
    CHECK(number1 != number2);

    /* color number to RGB */
    LONGS_EQUAL(0x123456, gui_color_rgb_from_number (number1));
    LONGS_EQUAL(0x654321, gui_color_rgb_from_number (number2));
    LONGS_EQUAL(-1, gui_color_rgb_from_number (-1));
    LONGS_EQUAL(-1, gui_color_rgb_from_number (214));
    LONGS_EQUAL(-1, gui_color_rgb_from_number (GUI_COLOR_EXTENDED_MAX));
    LONGS_EQUAL(-1, gui_color_rgb_from_number (GUI_COLOR_RGB_LAST));

    /* nearest terminal color */
    LONGS_EQUAL(-1, gui_color_rgb_to_term_cached (214, 256));
    LONGS_EQUAL(gui_color_convert_rgb_to_term (0x123456, 256),
                gui_color_rgb_to_term_cached (number1, 256));
    LONGS_EQUAL(gui_color_convert_rgb_to_term (0x123456, 16),
                gui_color_rgb_to_term_cached (number1, 16));
    LONGS_EQUAL(gui_color_convert_rgb_to_term (0x123456, 256),
                gui_color_rgb_to_term_cached (number1, 256));

    /* string for an extended color */
    STRCMP_EQUAL("00000", gui_color_extended_string (0));
    STRCMP_EQUAL("00214", gui_color_extended_string (214));
    STRCMP_EQUAL("#123456", gui_color_extended_string (number1));
    STRCMP_EQUAL("#654321", gui_color_extended_string (number2));
}

/*
 * Test functions:
 *   gui_color_rgb_to_number
 *   gui_color_rgb_to_number_option
 *   gui_color_rgb_display_reset
 *   gui_color_hash_key_cb
 */

TEST(GuiColor, RgbTables)
{
    struct t_hashtable *hashtable;
    long long key_ll1, key_ll2;
    int number_option, number_display, i, number, key1, key2, old_term_colors;

    /* RGB color in option: number never changes, reused for display */
    number_option = gui_color_rgb_to_number_option (0x111111);
    CHECK(number_option >= GUI_COLOR_RGB_OPTIONS_FIRST);
    CHECK(number_option < GUI_COLOR_RGB_DISPLAY_FIRST);
    LONGS_EQUAL(number_option, gui_color_rgb_to_number_option (0x111111));
    LONGS_EQUAL(number_option, gui_color_rgb_to_number (0x111111));

    /* RGB color for display */
    number_display = gui_color_rgb_to_number (0x222222);
    CHECK(number_display >= GUI_COLOR_RGB_DISPLAY_FIRST);
    CHECK(number_display <= GUI_COLOR_RGB_LAST);
    LONGS_EQUAL(0x222222, gui_color_rgb_from_number (number_display));

    /* reset of RGB colors for display (options are kept) */
    gui_color_rgb_display_reset ();
    LONGS_EQUAL(-1, gui_color_rgb_from_number (number_display));
    LONGS_EQUAL(0x111111, gui_color_rgb_from_number (number_option));
    LONGS_EQUAL(0, gui_color_rgb_display.count);

    /*
     * table for display full (with a small max, so that the test is fast):
     * nearest terminal color and reset requested
     */
    LONGS_EQUAL(GUI_COLOR_RGB_DISPLAY_MAX, gui_color_rgb_display.max);
    gui_color_rgb_display.max = 100;
    gui_color_rgb_display_reset_last = 0;
    number = -1;
    for (i = 0; i < gui_color_rgb_display.max; i++)
    {
        number = gui_color_rgb_to_number (0x300000 + i);
    }
    LONGS_EQUAL(GUI_COLOR_RGB_DISPLAY_FIRST + 99, number);
    LONGS_EQUAL(100, gui_color_rgb_display.count);
    LONGS_EQUAL(0, gui_color_rgb_display_reset_needed);
    LONGS_EQUAL(gui_color_convert_rgb_to_term_display (0xabc123,
                                                       gui_color_term_colors),
                gui_color_rgb_to_number (0xabc123));
    LONGS_EQUAL(1, gui_color_rgb_display_reset_needed);
    /*
     * terminal with 88 colors: nearest color of the 88-color palette, colors
     * 0-15 (theme of terminal) are not used
     */
    old_term_colors = gui_color_term_colors;
    gui_color_term_colors = 88;
    LONGS_EQUAL(32, gui_color_rgb_to_number (0x5f0000));
    LONGS_EQUAL(19, gui_color_rgb_to_number (0x0000ff));
    gui_color_term_colors = old_term_colors;
    gui_color_rgb_display_reset ();
    LONGS_EQUAL(0, gui_color_rgb_display_reset_needed);

    /* table for display full, automatic reset disabled: no reset */
    gui_color_rgb_display_reset_last = 0;
    for (i = 0; i < gui_color_rgb_display.max; i++)
    {
        gui_color_rgb_to_number (0x300000 + i);
    }
    config_file_option_set (config_look_color_pairs_auto_reset, "-1", 1);
    LONGS_EQUAL(gui_color_convert_rgb_to_term_display (0xabc123, 256),
                gui_color_rgb_to_number (0xabc123));
    LONGS_EQUAL(0, gui_color_rgb_display_reset_needed);
    config_file_option_reset (config_look_color_pairs_auto_reset, 1);
    gui_color_rgb_display_reset ();
    gui_color_rgb_display.max = GUI_COLOR_RGB_DISPLAY_MAX;

    /* hash of keys (type integer) */
    hashtable = hashtable_new (8,
                               WEECHAT_HASHTABLE_INTEGER,
                               WEECHAT_HASHTABLE_INTEGER,
                               &gui_color_hash_key_cb, NULL);
    CHECK(hashtable);
    key1 = 0x000abc;
    key2 = 0x100abc;
    CHECK(gui_color_hash_key_cb (hashtable, NULL) == 0ULL);
    CHECK(gui_color_hash_key_cb (hashtable, &key1)
          == hashtable_hash_key_data (&key1, sizeof (key1)));
    CHECK(gui_color_hash_key_cb (hashtable, &key1)
          != gui_color_hash_key_cb (hashtable, &key2));
    hashtable_free (hashtable);

    /* hash of keys (type long long): all bytes of the key are used */
    hashtable = hashtable_new (8,
                               WEECHAT_HASHTABLE_LONGLONG,
                               WEECHAT_HASHTABLE_INTEGER,
                               &gui_color_hash_key_cb, NULL);
    CHECK(hashtable);
    key_ll1 = 0xabcLL;
    key_ll2 = 0xabcLL | (1LL << 40);
    CHECK(gui_color_hash_key_cb (hashtable, &key_ll1)
          == hashtable_hash_key_data (&key_ll1, sizeof (key_ll1)));
    CHECK(gui_color_hash_key_cb (hashtable, &key_ll1)
          != gui_color_hash_key_cb (hashtable, &key_ll2));
    hashtable_free (hashtable);
}

/*
 * Test functions:
 *   gui_color_get_valid_term_color
 *   gui_color_alloc_pair
 *   gui_color_get_pair (RGB colors, no more pairs available)
 */

TEST(GuiColor, PairsRgb)
{
    int old_term_colors, old_pairs_used, number, pair;

    /* Valid terminal color: nearest color or default color. */
    old_term_colors = gui_color_term_colors;
    gui_color_term_colors = 16;
    LONGS_EQUAL(5, gui_color_get_valid_term_color (5));
    LONGS_EQUAL(gui_color_convert_rgb_to_term_display (gui_color_term256[196],
                                                       16),
                gui_color_get_valid_term_color (196));
    LONGS_EQUAL(-1, gui_color_get_valid_term_color (300));
    gui_color_term_colors = old_term_colors;

    /* RGB background without direct colors: nearest terminal color. */
    number = gui_color_rgb_to_number (0x123456);
    pair = gui_color_get_pair (5, number);
    CHECK(pair > 0);
    LONGS_EQUAL(pair,
                gui_color_get_pair (
                    5, gui_color_convert_rgb_to_term_display (0x123456,
                                                              gui_color_term_colors)));

    old_pairs_used = gui_color_pairs_used;

    /* Few pairs left: automatic reset of pairs requested. */
    gui_color_pairs_used = gui_color_num_pairs - 1;
    LONGS_EQUAL(gui_color_num_pairs, gui_color_alloc_pair ());
    LONGS_EQUAL(1, gui_color_pairs_auto_reset);
    gui_color_pairs_auto_reset = 0;

    /* No more pairs: warning (if no automatic reset), pair 1 is used. */
    config_file_option_set (config_look_color_pairs_auto_reset, "-1", 1);
    gui_color_warning_pairs_full = 0;
    LONGS_EQUAL(0, gui_color_alloc_pair ());
    LONGS_EQUAL(1, gui_color_warning_pairs_full);
    LONGS_EQUAL(1, gui_color_get_pair (201, 202));
    gui_color_term_direct_colors = 1;
    LONGS_EQUAL(1, gui_color_get_pair (gui_color_rgb_to_number (0x654321),
                                       -1));
    gui_color_term_direct_colors = 0;
    config_file_option_reset (config_look_color_pairs_auto_reset, 1);
    gui_color_warning_pairs_full = 0;

    gui_color_pairs_used = old_pairs_used;
}

/*
 * Test functions:
 *   gui_color_extended_value
 */

TEST(GuiColor, ExtendedValue)
{
    int rgb, color;

#define WEE_CHECK_EXTENDED(__size, __rgb, __color, __string)            \
    rgb = -2;                                                           \
    color = -2;                                                         \
    LONGS_EQUAL(__size, gui_color_extended_value (__string, &rgb,       \
                                                  &color));             \
    LONGS_EQUAL(__rgb, rgb);                                            \
    LONGS_EQUAL(__color, color);

    WEE_CHECK_EXTENDED(0, -1, -1, "");
    WEE_CHECK_EXTENDED(0, -1, -1, "abcde");
    WEE_CHECK_EXTENDED(0, -1, -1, "#12");
    WEE_CHECK_EXTENDED(0, -1, -1, "#1234");
    WEE_CHECK_EXTENDED(0, -1, -1, "#12345x");
    WEE_CHECK_EXTENDED(4, -1, -1, "0021");
    WEE_CHECK_EXTENDED(2, -1, -1, "00x14");
    WEE_CHECK_EXTENDED(5, -1, 214, "00214");
    WEE_CHECK_EXTENDED(5, -1, 214, "002145");
    WEE_CHECK_EXTENDED(5, -1, 214, "00214_text");
    WEE_CHECK_EXTENDED(7, 0x123456, -1, "#123456");
    WEE_CHECK_EXTENDED(7, 0x123456, -1, "#123456_text");

#undef WEE_CHECK_EXTENDED
}

/*
 * Test functions:
 *   gui_color_code_size_number_rgb
 *   gui_color_code_size_number (RGB colors)
 */

TEST(GuiColor, CodeSizeNumberRgb)
{
    int number, rgb;

    /* RGB color: RGB value and flags only */
    number = -1;
    rgb = -1;
    LONGS_EQUAL(9, gui_color_code_size_number_rgb ("@*#ff8800 :", 1,
                                                   &number, &rgb));
    LONGS_EQUAL(GUI_COLOR_EXTENDED_FLAG | GUI_COLOR_EXTENDED_BOLD_FLAG,
                number);
    LONGS_EQUAL(0xff8800, rgb);

    /* not a RGB color */
    number = -1;
    rgb = 0;
    LONGS_EQUAL(6, gui_color_code_size_number_rgb ("@00214 :", 0,
                                                   &number, &rgb));
    LONGS_EQUAL(214 | GUI_COLOR_EXTENDED_FLAG, number);
    LONGS_EQUAL(-1, rgb);

    /* incomplete RGB color: only the extended char is counted */
    number = 0;
    rgb = 0;
    LONGS_EQUAL(1, gui_color_code_size_number_rgb ("@#ff88 :", 0,
                                                   &number, &rgb));
    LONGS_EQUAL(-1, number);
    LONGS_EQUAL(-1, rgb);

    /* RGB color without "@": not a RGB color */
    number = 0;
    LONGS_EQUAL(0, gui_color_code_size_number_rgb ("#ff8800", 0,
                                                   &number, &rgb));
    LONGS_EQUAL(-1, number);

    /* RGB color converted to a color number */
    number = -1;
    LONGS_EQUAL(8, gui_color_code_size_number ("@#123456 :", 0, &number));
    LONGS_EQUAL(gui_color_rgb_to_number (0x123456) | GUI_COLOR_EXTENDED_FLAG,
                number);
    LONGS_EQUAL(8, gui_color_code_size_number ("@#123456", 0, NULL));
}

/*
 * Test functions:
 *   gui_color_get_custom (RGB colors)
 *   gui_color_assign (RGB colors)
 *   gui_color_get_name (RGB colors)
 */

TEST(GuiColor, GetCustomAssignRgb)
{
    char string[64];
    int color, count, old_max;

    /* foreground */
    snprintf (string, sizeof (string), "%c%c%c#ff8800",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_FG_CHAR,
              GUI_COLOR_EXTENDED_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("#ff8800"));
    STRCMP_EQUAL(string, gui_color_get_custom ("#FF8800"));

    /* foreground with attributes */
    snprintf (string, sizeof (string), "%c%c%c*_#ff8800",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_FG_CHAR,
              GUI_COLOR_EXTENDED_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("*_#ff8800"));

    /* too many attributes (the color code would be truncated): no color */
    STRCMP_EQUAL("",
                 gui_color_get_custom ("*_/!%.|*_/!%.|*_/!%.|*_/#ff8800"));
    STRCMP_EQUAL("",
                 gui_color_get_custom ("*_/!%.|*_/!%.|*_/!%.|*_/!%.|*_214"));

    /* background */
    snprintf (string, sizeof (string), "%c%c%c#000080",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BG_CHAR,
              GUI_COLOR_EXTENDED_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom (",#000080"));

    /* foreground + background (RGB and mixed) */
    snprintf (string, sizeof (string), "%c%c%c#ff8800~%c#000080",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_FG_BG_CHAR,
              GUI_COLOR_EXTENDED_CHAR, GUI_COLOR_EXTENDED_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("#ff8800,#000080"));
    snprintf (string, sizeof (string), "%c%c%c00214~%c#000080",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_FG_BG_CHAR,
              GUI_COLOR_EXTENDED_CHAR, GUI_COLOR_EXTENDED_CHAR);
    STRCMP_EQUAL(string, gui_color_get_custom ("214,#000080"));

    /* invalid RGB colors */
    STRCMP_EQUAL("", gui_color_get_custom ("#ff88"));
    STRCMP_EQUAL("", gui_color_get_custom ("#ff880000"));

    /* assign / get name */
    color = 0;
    LONGS_EQUAL(1, gui_color_assign (&color, "#ff8800"));
    CHECK(color & GUI_COLOR_EXTENDED_FLAG);
    LONGS_EQUAL(0xff8800,
                gui_color_rgb_from_number (color & GUI_COLOR_EXTENDED_MASK));
    STRCMP_EQUAL("#ff8800", gui_color_get_name (color));
    LONGS_EQUAL(1, gui_color_assign (&color, "*_#FF8800"));
    CHECK(color & GUI_COLOR_EXTENDED_BOLD_FLAG);
    CHECK(color & GUI_COLOR_EXTENDED_UNDERLINE_FLAG);
    STRCMP_EQUAL("*_#ff8800", gui_color_get_name (color));
    LONGS_EQUAL(0, gui_color_assign (&color, "#ff88"));
    LONGS_EQUAL(0, gui_color_assign (&color, "#ff880000"));

    /* RGB colors in strings are not added to the table of RGB colors */
    count = gui_color_rgb_display.count;
    gui_color_get_custom ("#abcdef,#fedcba");
    LONGS_EQUAL(count, gui_color_rgb_display.count);

    /* RGB colors in options: table of options */
    LONGS_EQUAL(1, gui_color_assign (&color, "#123abc"));
    CHECK((color & GUI_COLOR_EXTENDED_MASK) >= GUI_COLOR_RGB_OPTIONS_FIRST);
    CHECK((color & GUI_COLOR_EXTENDED_MASK) < GUI_COLOR_RGB_DISPLAY_FIRST);

    /* table of options full: error */
    old_max = gui_color_rgb_options.max;
    gui_color_rgb_options.max = gui_color_rgb_options.count;
    LONGS_EQUAL(1, gui_color_assign (&color, "#123abc"));
    LONGS_EQUAL(0, gui_color_assign (&color, "#cba321"));
    gui_color_rgb_options.max = old_max;
}

/*
 * Test functions:
 *   gui_color_get_pair (RGB colors)
 */

TEST(GuiColor, GetPairRgb)
{
    int old_direct_colors, number1, number2, pairs_used;
    int pair1, pair2, pair3;

    old_direct_colors = gui_color_term_direct_colors;

    /* terminal with direct colors: one pair by fg/bg */
    gui_color_reset_pairs ();
    number1 = gui_color_rgb_to_number (0x123456);
    number2 = gui_color_rgb_to_number (0x654321);
    gui_color_term_direct_colors = 1;
    pairs_used = gui_color_pairs_used;
    pair1 = gui_color_get_pair (number1, -1);
    CHECK(pair1 > 0);
    LONGS_EQUAL(pairs_used + 1, gui_color_pairs_used);
    LONGS_EQUAL(pair1, gui_color_get_pair (number1, -1));
    LONGS_EQUAL(pairs_used + 1, gui_color_pairs_used);
    pair2 = gui_color_get_pair (number1, number2);
    CHECK((pair2 > 0) && (pair2 != pair1));
    pair3 = gui_color_get_pair (214, number2);
    CHECK((pair3 > 0) && (pair3 != pair1) && (pair3 != pair2));
    LONGS_EQUAL(pairs_used + 3, gui_color_pairs_used);

    /* terminal without direct colors: nearest terminal color */
    gui_color_reset_pairs ();
    number1 = gui_color_rgb_to_number (0x123456);
    gui_color_term_direct_colors = 0;
    LONGS_EQUAL(
        gui_color_get_pair (
            gui_color_convert_rgb_to_term_display (0x123456,
                                                   gui_color_term_colors),
            -1),
        gui_color_get_pair (number1, -1));

    gui_color_term_direct_colors = old_direct_colors;
    gui_color_reset_pairs ();
}

int test_gui_color_dump_lines_direct = 0;
int test_gui_color_dump_last_line_empty = 0;

/*
 * Callback of print hook used in test GuiColor.DumpPairsDirect: reset color
 * pairs while pairs are displayed.
 */

int
test_gui_color_dump_print_cb (const void *pointer, void *data,
                              struct t_gui_buffer *buffer,
                              time_t date, int date_usec,
                              int tags_count, const char **tags,
                              int displayed, int highlight,
                              const char *prefix, const char *message)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) buffer;
    (void) date;
    (void) date_usec;
    (void) tags_count;
    (void) tags;
    (void) displayed;
    (void) highlight;
    (void) prefix;

    test_gui_color_dump_last_line_empty = (message && !message[0]) ? 1 : 0;

    if (message && strstr (message, "direct fg:"))
    {
        test_gui_color_dump_lines_direct++;
        gui_color_reset_pairs ();
    }

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_color_dump
 */

TEST(GuiColor, DumpPairsDirect)
{
    struct t_hook *hook;
    int old_direct_colors;

    old_direct_colors = gui_color_term_direct_colors;

    gui_color_reset_pairs ();
    gui_color_term_direct_colors = 1;
    CHECK(gui_color_get_pair (gui_color_rgb_to_number (0x123456), -1) > 0);
    CHECK(gui_color_get_pair (gui_color_rgb_to_number (0x654321), -1) > 0);
    CHECK(gui_color_get_pair (gui_color_rgb_to_number (0xabcdef), -1) > 0);

    /* A print hook resetting pairs does not change the pairs displayed. */
    hook = hook_print (NULL, NULL, NULL, NULL, 1,
                       &test_gui_color_dump_print_cb, NULL, NULL);
    CHECK(hook);
    test_gui_color_dump_lines_direct = 0;
    gui_color_dump ();
    LONGS_EQUAL(3, test_gui_color_dump_lines_direct);
    /* No empty line after the pairs. */
    LONGS_EQUAL(0, test_gui_color_dump_last_line_empty);
    unhook (hook);

    gui_color_term_direct_colors = old_direct_colors;
    gui_color_reset_pairs ();
}

/*
 * Test functions:
 *   gui_color_pair_direct_key_get_colors
 */

TEST(GuiColor, PairDirectKey)
{
    long long key;
    int fg, bg;

    key = (((long long)(0xff8800 + 1)) << 32) | (long long)(-1 + 1);
    gui_color_pair_direct_key_get_colors (&key, &fg, &bg);
    LONGS_EQUAL(0xff8800, fg);
    LONGS_EQUAL(-1, bg);

    key = (((long long)(-1 + 1)) << 32) | (long long)(0xffffff + 1);
    gui_color_pair_direct_key_get_colors (&key, &fg, &bg);
    LONGS_EQUAL(-1, fg);
    LONGS_EQUAL(0xffffff, bg);
}

/*
 * Test functions:
 *   gui_color_direct_color_string
 */

TEST(GuiColor, DirectColorString)
{
    char str_color[16];
    int old_direct_indexed;

    old_direct_indexed = gui_color_term_direct_indexed;
    gui_color_term_direct_indexed = 16;

    gui_color_direct_color_string (-1, str_color, sizeof (str_color));
    STRCMP_EQUAL("default", str_color);
    gui_color_direct_color_string (0, str_color, sizeof (str_color));
    STRCMP_EQUAL("0", str_color);
    gui_color_direct_color_string (15, str_color, sizeof (str_color));
    STRCMP_EQUAL("15", str_color);
    gui_color_direct_color_string (0x000110, str_color, sizeof (str_color));
    STRCMP_EQUAL("#000110", str_color);
    gui_color_direct_color_string (0xff8800, str_color, sizeof (str_color));
    STRCMP_EQUAL("#ff8800", str_color);

    gui_color_term_direct_indexed = old_direct_indexed;
}

/*
 * Test functions:
 *   config_weechat_palette_create_option_cb (number of palette color)
 */

TEST(GuiColor, PaletteNumber)
{
    struct t_config_option *ptr_option;

    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_ERROR,
                config_file_option_set_with_string ("weechat.palette.100000",
                                                    "orange"));
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_ERROR,
                config_file_option_set_with_string ("weechat.palette.-1",
                                                    "orange"));
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                config_file_option_set_with_string ("weechat.palette.99999",
                                                    "test_palette_max"));
    LONGS_EQUAL(99999, gui_color_palette_get_alias ("test_palette_max"));
    config_file_search_with_string ("weechat.palette.99999", NULL, NULL,
                                    &ptr_option, NULL);
    CHECK(ptr_option);
    config_file_option_unset (ptr_option);
    LONGS_EQUAL(-1, gui_color_palette_get_alias ("test_palette_max"));
}

/*
 * Test functions:
 *   gui_color_parse_digits
 */

TEST(GuiColor, ParseDigits)
{
    int number;

    number = 0;
    LONGS_EQUAL(0, gui_color_parse_digits ("", 2, &number));
    LONGS_EQUAL(-1, number);

    number = 0;
    LONGS_EQUAL(0, gui_color_parse_digits ("x", 2, &number));
    LONGS_EQUAL(-1, number);

    number = 0;
    LONGS_EQUAL(1, gui_color_parse_digits ("1", 2, &number));
    LONGS_EQUAL(-1, number);

    number = 0;
    LONGS_EQUAL(1, gui_color_parse_digits ("1 :", 2, &number));
    LONGS_EQUAL(-1, number);

    number = -1;
    LONGS_EQUAL(2, gui_color_parse_digits ("05", 2, &number));
    LONGS_EQUAL(5, number);

    number = -1;
    LONGS_EQUAL(2, gui_color_parse_digits ("123", 2, &number));
    LONGS_EQUAL(12, number);

    number = 0;
    LONGS_EQUAL(4, gui_color_parse_digits ("0021x", 5, &number));
    LONGS_EQUAL(-1, number);

    number = -1;
    LONGS_EQUAL(5, gui_color_parse_digits ("00214", 5, &number));
    LONGS_EQUAL(214, number);

    LONGS_EQUAL(5, gui_color_parse_digits ("99999", 5, NULL));
}

/*
 * Test functions:
 *   gui_color_code_size_number
 */

TEST(GuiColor, CodeSizeNumber)
{
    int number;

    number = 0;
    LONGS_EQUAL(0, gui_color_code_size_number ("", 1, &number));
    LONGS_EQUAL(-1, number);

    number = 0;
    LONGS_EQUAL(0, gui_color_code_size_number (" :", 1, &number));
    LONGS_EQUAL(-1, number);

    number = 0;
    LONGS_EQUAL(1, gui_color_code_size_number ("0 :", 1, &number));
    LONGS_EQUAL(-1, number);

    number = -1;
    LONGS_EQUAL(2, gui_color_code_size_number ("05 :", 1, &number));
    LONGS_EQUAL(5, number);

    number = -1;
    LONGS_EQUAL(3, gui_color_code_size_number ("*05", 1, &number));
    LONGS_EQUAL(5 | GUI_COLOR_EXTENDED_BOLD_FLAG, number);

    /* attributes are not allowed */
    number = 0;
    LONGS_EQUAL(0, gui_color_code_size_number ("*05", 0, &number));
    LONGS_EQUAL(-1, number);

    number = 0;
    LONGS_EQUAL(1, gui_color_code_size_number ("@ :", 1, &number));
    LONGS_EQUAL(-1, number);

    number = 0;
    LONGS_EQUAL(4, gui_color_code_size_number ("@002 :", 1, &number));
    LONGS_EQUAL(-1, number);

    number = -1;
    LONGS_EQUAL(6, gui_color_code_size_number ("@00214 :", 0, &number));
    LONGS_EQUAL(214 | GUI_COLOR_EXTENDED_FLAG, number);

    number = -1;
    LONGS_EQUAL(8, gui_color_code_size_number ("@*_00214 :", 1, &number));
    LONGS_EQUAL(214 | GUI_COLOR_EXTENDED_FLAG | GUI_COLOR_EXTENDED_BOLD_FLAG
                | GUI_COLOR_EXTENDED_UNDERLINE_FLAG,
                number);

    LONGS_EQUAL(6, gui_color_code_size_number ("@00214", 0, NULL));
}

/*
 * Test functions:
 *   gui_color_code_size
 */

TEST(GuiColor, CodeSize)
{
    char string[256];

    /* NULL/empty string */
    LONGS_EQUAL(0, gui_color_code_size (NULL));
    LONGS_EQUAL(0, gui_color_code_size (""));

    /* No color code */
    LONGS_EQUAL(0, gui_color_code_size ("test"));

    /* reset */
    LONGS_EQUAL(1, gui_color_code_size (gui_color_get_custom ("reset")));

    /* reset (×2) */
    snprintf (string, sizeof (string),
              "%s%s",
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("reset"));
    LONGS_EQUAL(1, gui_color_code_size (string));

    /* resetcolor */
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("resetcolor")));

    /* emphasis */
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("emphasis")));

    /* save/restore */
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("save")));
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("restore")));

    /* blink */
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("blink")));
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("-blink")));

    /* dim */
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("dim")));
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("-dim")));

    /* bold */
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("bold")));
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("-bold")));

    /* reverse */
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("reverse")));
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("-reverse")));

    /* italic */
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("italic")));
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("-italic")));

    /* underline */
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("underline")));
    LONGS_EQUAL(2, gui_color_code_size (gui_color_get_custom ("-underline")));

    /* bar_fg */
    LONGS_EQUAL(3, gui_color_code_size (gui_color_get_custom ("bar_fg")));

    /* bar_delim */
    LONGS_EQUAL(3, gui_color_code_size (gui_color_get_custom ("bar_delim")));

    /* bar_bg */
    LONGS_EQUAL(3, gui_color_code_size (gui_color_get_custom ("bar_bg")));

    /* fg color */
    LONGS_EQUAL(4, gui_color_code_size (gui_color_get_custom ("blue")));

    /* bg color */
    LONGS_EQUAL(4, gui_color_code_size (gui_color_get_custom (",blue")));

    /* fg+bg color */
    LONGS_EQUAL(7, gui_color_code_size (gui_color_get_custom ("yellow,blue")));

    /* fg+bg color (×2) */
    snprintf (string, sizeof (string),
              "%s%s",
              gui_color_get_custom ("yellow,blue"),
              gui_color_get_custom ("yellow,blue"));
    LONGS_EQUAL(7, gui_color_code_size (string));

    /* fg terminal color */
    LONGS_EQUAL(8, gui_color_code_size (gui_color_get_custom ("214")));

    /* bg terminal color */
    LONGS_EQUAL(8, gui_color_code_size (gui_color_get_custom (",214")));

    /* fg+bg terminal color */
    LONGS_EQUAL(15, gui_color_code_size (gui_color_get_custom ("227,240")));

    /* fg terminal color + bg color */
    LONGS_EQUAL(11, gui_color_code_size (gui_color_get_custom ("227,blue")));

    /* WeeChat color */
    LONGS_EQUAL(3, gui_color_code_size (GUI_COLOR(GUI_COLOR_CHAT_HOST)));

    /* Incomplete/invalid color codes: only the valid prefix is counted */
    LONGS_EQUAL(1, gui_color_code_size ("\x19"));
    LONGS_EQUAL(1, gui_color_code_size ("\x19" "x"));
    LONGS_EQUAL(2, gui_color_code_size ("\x19" "1x"));
    LONGS_EQUAL(3, gui_color_code_size ("\x19" "12x"));
    LONGS_EQUAL(2, gui_color_code_size ("\x19" "F"));
    LONGS_EQUAL(2, gui_color_code_size ("\x19" "F :"));
    LONGS_EQUAL(3, gui_color_code_size ("\x19" "F0 :"));
    LONGS_EQUAL(4, gui_color_code_size ("\x19" "F05 :"));
    LONGS_EQUAL(3, gui_color_code_size ("\x19" "F* :"));
    LONGS_EQUAL(5, gui_color_code_size ("\x19" "F*05 :"));
    LONGS_EQUAL(3, gui_color_code_size ("\x19" "F@ :"));
    LONGS_EQUAL(7, gui_color_code_size ("\x19" "F@0001 :"));
    LONGS_EQUAL(9, gui_color_code_size ("\x19" "F@*00001 :"));
    LONGS_EQUAL(2, gui_color_code_size ("\x19" "B :"));
    LONGS_EQUAL(2, gui_color_code_size ("\x19" "B* :"));
    LONGS_EQUAL(5, gui_color_code_size ("\x19" "B@12x"));
    LONGS_EQUAL(3, gui_color_code_size ("\x19" "*0~05"));
    LONGS_EQUAL(5, gui_color_code_size ("\x19" "*05~ :"));
    LONGS_EQUAL(6, gui_color_code_size ("\x19" "*05~0 :"));
    LONGS_EQUAL(11, gui_color_code_size ("\x19" "*05~@00001 :"));
    LONGS_EQUAL(5, gui_color_code_size ("\x19" "@123ab"));
    LONGS_EQUAL(7, gui_color_code_size ("\x19" "@123456"));
    LONGS_EQUAL(2, gui_color_code_size ("\x19" "bx"));
    LONGS_EQUAL(1, gui_color_code_size ("\x1A"));
    LONGS_EQUAL(1, gui_color_code_size ("\x1A" " :"));
    LONGS_EQUAL(2, gui_color_code_size ("\x1A" "\x01" " :"));
    LONGS_EQUAL(1, gui_color_code_size ("\x1B" "x"));
    LONGS_EQUAL(2, gui_color_code_size ("\x1B" "\x06" "x"));

    /* RGB colors (incomplete: only the valid prefix is a color code) */
    LONGS_EQUAL(3, gui_color_code_size ("\x19" "F@#12ab :"));
    LONGS_EQUAL(4, gui_color_code_size ("\x19" "F@*#12ab :"));
    LONGS_EQUAL(2, gui_color_code_size ("\x19" "@#123456"));
    LONGS_EQUAL(10, gui_color_code_size ("\x19" "F@#ff8800"));
    LONGS_EQUAL(11, gui_color_code_size ("\x19" "F@*#ff8800"));
    LONGS_EQUAL(10, gui_color_code_size ("\x19" "B@#000080"));
    LONGS_EQUAL(19,
                gui_color_code_size ("\x19" "*@#ff8800~@#000080"));
}

/*
 * Test functions:
 *   gui_color_decode
 */

TEST(GuiColor, Decode)
{
    char string[256], *decoded;

    /* NULL/empty string */
    STRCMP_EQUAL(NULL, gui_color_decode (NULL, NULL));
    STRCMP_EQUAL(NULL, gui_color_decode (NULL, ""));
    STRCMP_EQUAL(NULL, gui_color_decode (NULL, "?"));
    WEE_CHECK_DECODE("", "", NULL);
    WEE_CHECK_DECODE("", "", "");
    WEE_CHECK_DECODE("", "", "?");

    /* No color codes */
    WEE_CHECK_DECODE("test string", "test string", NULL);
    WEE_CHECK_DECODE("test string", "test string", "");
    WEE_CHECK_DECODE("test string", "test string", "?");

    /* reset */
    snprintf (string, sizeof (string),
              "test_" "%s" "reset",
              gui_color_get_custom ("reset"));
    WEE_CHECK_DECODE("test_reset", string, NULL);
    WEE_CHECK_DECODE("test_reset", string, "");
    WEE_CHECK_DECODE("test_[color]reset", string, "[color]");

    /* resetcolor */
    snprintf (string, sizeof (string),
              "test_" "%s" "resetcolor",
              gui_color_get_custom ("resetcolor"));
    WEE_CHECK_DECODE("test_resetcolor", string, NULL);
    WEE_CHECK_DECODE("test_resetcolor", string, "");
    WEE_CHECK_DECODE("test_[color]resetcolor", string, "[color]");

    /* emphasis */
    snprintf (string, sizeof (string),
              "test_" "%s" "emphasis",
              gui_color_get_custom ("emphasis"));
    WEE_CHECK_DECODE("test_emphasis", string, NULL);
    WEE_CHECK_DECODE("test_emphasis", string, "");
    WEE_CHECK_DECODE("test_[color]emphasis", string, "[color]");

    /* save/restore */
    snprintf (string, sizeof (string),
              "test_" "%s" "save" "%s" "_end",
              gui_color_get_custom ("save"),
              gui_color_get_custom ("restore"));
    WEE_CHECK_DECODE("test_save_end", string, NULL);
    WEE_CHECK_DECODE("test_save_end", string, "");
    WEE_CHECK_DECODE("test_[color]save[color]_end", string, "[color]");

    /* blink */
    snprintf (string, sizeof (string),
              "test_" "%s" "blink%s_end",
              gui_color_get_custom ("blink"),
              gui_color_get_custom ("-blink"));
    WEE_CHECK_DECODE("test_blink_end", string, NULL);
    WEE_CHECK_DECODE("test_blink_end", string, "");
    WEE_CHECK_DECODE("test_[color]blink[color]_end", string, "[color]");

    /* dim */
    snprintf (string, sizeof (string),
              "test_" "%s" "dim" "%s" "_end",
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_DECODE("test_dim_end", string, NULL);
    WEE_CHECK_DECODE("test_dim_end", string, "");
    WEE_CHECK_DECODE("test_[color]dim[color]_end", string, "[color]");

    /* bold */
    snprintf (string, sizeof (string),
              "test_" "%s" "bold" "%s" "_end",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("-bold"));
    WEE_CHECK_DECODE("test_bold_end", string, NULL);
    WEE_CHECK_DECODE("test_bold_end", string, "");
    WEE_CHECK_DECODE("test_[color]bold[color]_end", string, "[color]");

    /* reverse */
    snprintf (string, sizeof (string),
              "test_" "%s" "reverse" "%s" "_end",
              gui_color_get_custom ("reverse"),
              gui_color_get_custom ("-reverse"));
    WEE_CHECK_DECODE("test_reverse_end", string, NULL);
    WEE_CHECK_DECODE("test_reverse_end", string, "");
    WEE_CHECK_DECODE("test_[color]reverse[color]_end", string, "[color]");

    /* italic */
    snprintf (string, sizeof (string),
              "test_" "%s" "italic" "%s" "_end",
              gui_color_get_custom ("italic"),
              gui_color_get_custom ("-italic"));
    WEE_CHECK_DECODE("test_italic_end", string, NULL);
    WEE_CHECK_DECODE("test_italic_end", string, "");
    WEE_CHECK_DECODE("test_[color]italic[color]_end", string, "[color]");

    /* underline */
    snprintf (string, sizeof (string),
              "test_" "%s" "underline" "%s" "_end",
              gui_color_get_custom ("underline"),
              gui_color_get_custom ("-underline"));
    WEE_CHECK_DECODE("test_underline_end", string, NULL);
    WEE_CHECK_DECODE("test_underline_end", string, "");
    WEE_CHECK_DECODE("test_[color]underline[color]_end", string, "[color]");

    /* bar_fg */
    snprintf (string, sizeof (string),
              "test_" "%s" "bar_fg",
              gui_color_get_custom ("bar_fg"));
    WEE_CHECK_DECODE("test_bar_fg", string, NULL);
    WEE_CHECK_DECODE("test_bar_fg", string, "");
    WEE_CHECK_DECODE("test_[color]bar_fg", string, "[color]");

    /* bar_delim */
    snprintf (string, sizeof (string),
              "test_" "%s" "bar_delim",
              gui_color_get_custom ("bar_delim"));
    WEE_CHECK_DECODE("test_bar_delim", string, NULL);
    WEE_CHECK_DECODE("test_bar_delim", string, "");
    WEE_CHECK_DECODE("test_[color]bar_delim", string, "[color]");

    /* bar_bg */
    snprintf (string, sizeof (string),
              "test_" "%s" "bar_bg",
              gui_color_get_custom ("bar_bg"));
    WEE_CHECK_DECODE("test_bar_bg", string, NULL);
    WEE_CHECK_DECODE("test_bar_bg", string, "");
    WEE_CHECK_DECODE("test_[color]bar_bg", string, "[color]");

    /* fg color */
    snprintf (string, sizeof (string),
              "test_" "%s" "blue",
              gui_color_get_custom ("blue"));
    WEE_CHECK_DECODE("test_blue", string, NULL);
    WEE_CHECK_DECODE("test_blue", string, "");
    WEE_CHECK_DECODE("test_[color]blue", string, "[color]");

    /* bg color */
    snprintf (string, sizeof (string),
              "test_" "%s" "blue",
              gui_color_get_custom (",blue"));
    WEE_CHECK_DECODE("test_blue", string, NULL);
    WEE_CHECK_DECODE("test_blue", string, "");
    WEE_CHECK_DECODE("test_[color]blue", string, "[color]");

    /* fg+bg color */
    snprintf (string, sizeof (string),
              "test_" "%s" "yellow_blue",
              gui_color_get_custom ("yellow,blue"));
    WEE_CHECK_DECODE("test_yellow_blue", string, NULL);
    WEE_CHECK_DECODE("test_yellow_blue", string, "");
    WEE_CHECK_DECODE("test_[color]yellow_blue", string, "[color]");

    /* fg terminal color */
    snprintf (string, sizeof (string),
              "test_" "%s" "214",
              gui_color_get_custom ("214"));
    WEE_CHECK_DECODE("test_214", string, NULL);
    WEE_CHECK_DECODE("test_214", string, "");
    WEE_CHECK_DECODE("test_[color]214", string, "[color]");

    /* bg terminal color */
    snprintf (string, sizeof (string),
              "test_" "%s" ",214",
              gui_color_get_custom (",214"));
    WEE_CHECK_DECODE("test_,214", string, NULL);
    WEE_CHECK_DECODE("test_,214", string, "");
    WEE_CHECK_DECODE("test_[color],214", string, "[color]");

    /* fg+bg terminal color */
    snprintf (string, sizeof (string),
              "test_" "%s" "227,240",
              gui_color_get_custom ("227,240"));
    WEE_CHECK_DECODE("test_227,240", string, NULL);
    WEE_CHECK_DECODE("test_227,240", string, "");
    WEE_CHECK_DECODE("test_[color]227,240", string, "[color]");

    /* fg terminal color + bg color */
    snprintf (string, sizeof (string),
              "test_" "%s" "227,blue",
              gui_color_get_custom ("227,blue"));
    WEE_CHECK_DECODE("test_227,blue", string, NULL);
    WEE_CHECK_DECODE("test_227,blue", string, "");
    WEE_CHECK_DECODE("test_[color]227,blue", string, "[color]");

    /* WeeChat color */
    snprintf (string, sizeof (string),
              "test_" "%s" "option_weechat.color.chat_host",
              GUI_COLOR(GUI_COLOR_CHAT_HOST));
    WEE_CHECK_DECODE("test_option_weechat.color.chat_host", string, NULL);
    WEE_CHECK_DECODE("test_option_weechat.color.chat_host", string, "");
    WEE_CHECK_DECODE("test_[color]option_weechat.color.chat_host", string, "[color]");

    /* Incomplete/invalid color codes: chars after the valid prefix are kept */
    WEE_CHECK_DECODE("test_?", "test_" "\x19" "F", "?");
    WEE_CHECK_DECODE("test_? :end", "test_" "\x19" "F :end", "?");
    WEE_CHECK_DECODE("test_ :end", "test_" "\x19" "F :end", NULL);
    WEE_CHECK_DECODE("test_? :end", "test_" "\x19" "F0 :end", "?");
    WEE_CHECK_DECODE("test_? :end", "test_" "\x19" "F@0001 :end", "?");
    WEE_CHECK_DECODE("test_? :end", "test_" "\x19" "B :end", "?");
    WEE_CHECK_DECODE("test_?~05 :end", "test_" "\x19" "*0~05 :end", "?");
    WEE_CHECK_DECODE("test_? :end", "test_" "\x19" "*05~ :end", "?");
    WEE_CHECK_DECODE("test_?ab :end", "test_" "\x19" "@123ab :end", "?");
    WEE_CHECK_DECODE("test_?x :end", "test_" "\x19" "1x :end", "?");
    WEE_CHECK_DECODE("test_? :end", "test_" "\x1A" " :end", "?");
    WEE_CHECK_DECODE("test_? :end", "test_" "\x1B" " :end", "?");
    WEE_CHECK_DECODE(
        "@+example.com/x=? :nick!user@host NOTICE alice :test",
        "@+example.com/x=" "\x19" "F :nick!user@host NOTICE alice :test",
        "?");

    /* RGB colors (incomplete: only the valid prefix is a color code) */
    WEE_CHECK_DECODE("test_?#12ab :end", "test_" "\x19" "F@#12ab :end", "?");
    WEE_CHECK_DECODE("test_?#123456", "test_" "\x19" "@#123456", "?");
    snprintf (string, sizeof (string),
              "test_%sfg%sbg%sfg_bg_end",
              "\x19" "F@*#ff8800",
              "\x19" "B@#000080",
              "\x19" "*@#ff8800~@#000080");
    WEE_CHECK_DECODE("test_fgbgfg_bg_end", string, NULL);
    WEE_CHECK_DECODE("test_[C]fg[C]bg[C]fg_bg_end", string, "[C]");
}

/*
 * Test functions:
 *   gui_color_downgrade_rgb_term
 *   gui_color_downgrade_rgb
 */

TEST(GuiColor, DowngradeRgb)
{
    char string[256], expected[256], str_fg[32], str_fg_bg[32], str_bg[32];
    char *str, *result;
    int fg, bg, i, rgb;

    /* Like on screen, colors 0-15 (theme of terminal) are not used. */
    LONGS_EQUAL(196, gui_color_downgrade_rgb_term (0xff0000));
    LONGS_EQUAL(244, gui_color_downgrade_rgb_term (0x808080));

    /* Cached conversion: same result, also for colors in the same slot. */
    for (i = 0; i < 300; i++)
    {
        rgb = (i * 0x10305) & 0xFFFFFF;
        LONGS_EQUAL(gui_color_convert_rgb_to_term_display (rgb, 256),
                    gui_color_downgrade_rgb_term (rgb));
        LONGS_EQUAL(gui_color_convert_rgb_to_term_display (rgb, 256),
                    gui_color_downgrade_rgb_term (rgb));
    }

    POINTERS_EQUAL(NULL, gui_color_downgrade_rgb (NULL));
    WEE_TEST_STR("", gui_color_downgrade_rgb (""));
    WEE_TEST_STR("test", gui_color_downgrade_rgb ("test"));

    /* RGB color in text (not in a color code): unchanged */
    WEE_TEST_STR("text @#ff8800", gui_color_downgrade_rgb ("text @#ff8800"));

    /* colors without RGB: unchanged */
    snprintf (string, sizeof (string), "%sa%sb%sc",
              gui_color_get_custom ("*214"),
              gui_color_get_custom ("214,blue"),
              gui_color_get_custom ("bold"));
    WEE_TEST_STR(string, gui_color_downgrade_rgb (string));

    /* RGB colors replaced by nearest terminal colors */
    fg = gui_color_convert_rgb_to_term_display (0xff8800, 256);
    bg = gui_color_convert_rgb_to_term_display (0x000080, 256);
    snprintf (string, sizeof (string), "%sa%sb%sc @#ff8800",
              "\x19" "F@*#ff8800",
              "\x19" "*@#ff8800~@#000080",
              "\x19" "B@#000080");
    snprintf (str_fg, sizeof (str_fg), "*%d", fg);
    snprintf (str_fg_bg, sizeof (str_fg_bg), "%d,%d", fg, bg);
    snprintf (str_bg, sizeof (str_bg), ",%d", bg);
    snprintf (expected, sizeof (expected), "%sa%sb%sc @#ff8800",
              gui_color_get_custom (str_fg),
              gui_color_get_custom (str_fg_bg),
              gui_color_get_custom (str_bg));
    WEE_TEST_STR(expected, gui_color_downgrade_rgb (string));

    /*
     * RGB color after an attribute code: the next char is part of the
     * attribute code only if it is an attribute.
     */
    snprintf (string, sizeof (string), "%s%sa%s%sb",
              "\x1B", "\x19" "F@#ff8800", "\x1A\x01", "\x19" "F@#ff8800");
    snprintf (expected, sizeof (expected), "%s%s%05da%s%s%05db",
              "\x1B", "\x19" "F@", fg, "\x1A\x01", "\x19" "F@", fg);
    WEE_TEST_STR(expected, gui_color_downgrade_rgb (string));

    /* Many color codes after a RGB color (linear time). */
    str = (char *)malloc (10 + (8 * 20000) + 1);
    CHECK(str);
    memcpy (str, "\x19" "F@#ff8800", 10);
    for (i = 0; i < 20000; i++)
        memcpy (str + 10 + (8 * i), "\x19" "F@00214", 8);
    str[10 + (8 * 20000)] = '\0';
    result = gui_color_downgrade_rgb (str);
    CHECK(result);
    LONGS_EQUAL(8 + (8 * 20000), strlen (result));
    free (result);
    free (str);
}

/*
 * Test functions:
 *   gui_color_downgrade_rgb_name
 */

TEST(GuiColor, DowngradeRgbName)
{
    char *str, expected[64];
    int fg, bg;

    fg = gui_color_convert_rgb_to_term_display (0xff8800, 256);
    bg = gui_color_convert_rgb_to_term_display (0x000080, 256);

    POINTERS_EQUAL(NULL, gui_color_downgrade_rgb_name (NULL));
    WEE_TEST_STR("", gui_color_downgrade_rgb_name (""));
    WEE_TEST_STR("red", gui_color_downgrade_rgb_name ("red"));
    WEE_TEST_STR("*214,blue", gui_color_downgrade_rgb_name ("*214,blue"));
    WEE_TEST_STR("#ff88", gui_color_downgrade_rgb_name ("#ff88"));
    /* not a valid color: kept as-is */
    WEE_TEST_STR("#ff88001", gui_color_downgrade_rgb_name ("#ff88001"));
    WEE_TEST_STR("#ff8800x", gui_color_downgrade_rgb_name ("#ff8800x"));
    snprintf (expected, sizeof (expected), "%d", fg);
    WEE_TEST_STR(expected, gui_color_downgrade_rgb_name ("#ff8800"));
    snprintf (expected, sizeof (expected), "*_%d:%d", fg, bg);
    WEE_TEST_STR(expected, gui_color_downgrade_rgb_name ("*_#FF8800:#000080"));
    snprintf (expected, sizeof (expected), "%d,red", fg);
    WEE_TEST_STR(expected, gui_color_downgrade_rgb_name ("#ff8800,red"));
}

/*
 * Test functions:
 *   modifier "color_downgrade_rgb"
 */

TEST(GuiColor, ModifierDowngradeRgb)
{
    char *str, string[64], expected[64];
    int fg;

    fg = gui_color_convert_rgb_to_term_display (0xff8800, 256);

    /* WeeChat color codes */
    snprintf (string, sizeof (string), "%s" "test #ff8800", "\x19" "F@|#ff8800");
    snprintf (expected, sizeof (expected), "%s%05d" "test #ff8800",
              "\x19" "F@|", fg);
    WEE_TEST_STR(expected,
                 hook_modifier_exec (NULL, "color_downgrade_rgb", NULL, string));
    WEE_TEST_STR(expected,
                 hook_modifier_exec (NULL, "color_downgrade_rgb", "", string));

    /* color name */
    snprintf (expected, sizeof (expected), "*%d", fg);
    WEE_TEST_STR(expected,
                 hook_modifier_exec (NULL, "color_downgrade_rgb", "name",
                                     "*#ff8800"));
}

/*
 * Test functions:
 *   gui_color_emphasize
 */

TEST(GuiColor, Emphasize)
{
    char string1[256], string2[256], string3[256], *emphasized;
    regex_t regex;

    /* NULL/empty string, search or regex */
    STRCMP_EQUAL(NULL, gui_color_emphasize (NULL, NULL, 0, NULL));
    STRCMP_EQUAL(NULL, gui_color_emphasize ("test", NULL, 0, NULL));
    STRCMP_EQUAL(NULL, gui_color_emphasize (NULL, "test", 0, NULL));

    /* Build strings for tests. */
    snprintf (string1, sizeof (string1),
              "%s" "hello, %s" "this is" "%s a test here!",
              gui_color_get_custom (",blue"),
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("bold"));
    snprintf (string2, sizeof (string2),
              "%s" "hello, %s%s" "this is" "%s a test" "%s here!",
              gui_color_get_custom (",blue"),
              gui_color_get_custom ("emphasis"),
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("emphasis"));

    /* Search string (found). */
    WEE_CHECK_EMPHASIZE(string2, string1, "this is a test", 0, NULL);
    WEE_CHECK_EMPHASIZE(string2, string1, "this IS A TesT", 0, NULL);

    /* Search string (not found). */
    WEE_CHECK_EMPHASIZE(string1, string1, "this IS A TesT", 1, NULL);

    /* Upper and lower case chars with a different size in bytes. */
    snprintf (string3, sizeof (string3),
              "%s" "\u00df" "%s",
              gui_color_get_custom ("emphasis"),
              gui_color_get_custom ("emphasis"));
    WEE_CHECK_EMPHASIZE(string3, "\u00df", "\u1e9e", 0, NULL);
    snprintf (string3, sizeof (string3),
              "%s" "\u1e9e" "%s",
              gui_color_get_custom ("emphasis"),
              gui_color_get_custom ("emphasis"));
    WEE_CHECK_EMPHASIZE(string3, "\u1e9e", "\u00df", 0, NULL);
    snprintf (string3, sizeof (string3),
              "a " "%s" "\u00df" "%s" " bc",
              gui_color_get_custom ("emphasis"),
              gui_color_get_custom ("emphasis"));
    WEE_CHECK_EMPHASIZE(string3, "a \u00df bc", "\u1e9e", 0, NULL);
    snprintf (string3, sizeof (string3),
              "a " "%s" "\u1e9e" "%s" " bc",
              gui_color_get_custom ("emphasis"),
              gui_color_get_custom ("emphasis"));
    WEE_CHECK_EMPHASIZE(string3, "a \u1e9e bc", "\u00df", 0, NULL);

    /* Search regex (found). */
    string_regcomp (&regex, "this.*test", 0);
    WEE_CHECK_EMPHASIZE(string2, string1, NULL, 0, &regex);
    regfree (&regex);

    /* Search regex (not found). */
    string_regcomp (&regex, "this.*failed", 0);
    WEE_CHECK_EMPHASIZE(string1, string1, NULL, 0, &regex);
    regfree (&regex);

    /* Search regex with "^" (found only at beginning of string). */
    snprintf (string1, sizeof (string1), "ab");
    snprintf (string2, sizeof (string2),
              "%s" "a" "%s" "b",
              gui_color_get_custom ("emphasis"),
              gui_color_get_custom ("emphasis"));
    string_regcomp (&regex, "^(a|b)", REG_EXTENDED);
    WEE_CHECK_EMPHASIZE(string2, string1, NULL, 0, &regex);
    regfree (&regex);
}
