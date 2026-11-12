/*
 * SPDX-FileCopyrightText: 2019-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test color functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <string.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/gui/gui-color.h"
#include "src/plugins/plugin.h"

extern int gui_color_palette_rgb (int color, int limit);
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
}

/*
 * Test functions:
 *   gui_color_convert_term_to_direct
 */

TEST(GuiColor, ConvertTermToDirect)
{
    /* default color and basic ANSI colors: unchanged */
    LONGS_EQUAL(-1, gui_color_convert_term_to_direct (-1));
    LONGS_EQUAL(0, gui_color_convert_term_to_direct (0));
    LONGS_EQUAL(1, gui_color_convert_term_to_direct (1));
    LONGS_EQUAL(7, gui_color_convert_term_to_direct (7));

    /* out of range: unchanged */
    LONGS_EQUAL(-2, gui_color_convert_term_to_direct (-2));
    LONGS_EQUAL(256, gui_color_convert_term_to_direct (256));
    LONGS_EQUAL(0x123456, gui_color_convert_term_to_direct (0x123456));

    /* colors converted to RGB */
    LONGS_EQUAL(0x808080, gui_color_convert_term_to_direct (8));
    LONGS_EQUAL(0xff0000, gui_color_convert_term_to_direct (9));
    LONGS_EQUAL(0xffffff, gui_color_convert_term_to_direct (15));
    LONGS_EQUAL(0x00005f, gui_color_convert_term_to_direct (17));
    LONGS_EQUAL(0xff0000, gui_color_convert_term_to_direct (196));
    LONGS_EQUAL(0xeeeeee, gui_color_convert_term_to_direct (255));

    /* black: forced to 8 so that it is not a basic ANSI color */
    LONGS_EQUAL(8, gui_color_convert_term_to_direct (16));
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
