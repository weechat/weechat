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

extern int gui_color_convert_ansi_rgb (const char *red, const char *green,
                                       const char *blue);
extern void gui_color_ansi_state_update (struct t_gui_color_ansi_state *state,
                                         const char *string);
extern void gui_color_ansi_state_restore (char **output,
                                          struct t_gui_color_ansi_state *state);
}

#define WEE_CHECK_DECODE(__result, __string, __replacement)             \
    decoded = gui_color_decode (__string, __replacement);               \
    STRCMP_EQUAL(__result, decoded);                                    \
    free (decoded);

#define WEE_CHECK_DECODE_ANSI(__result, __string, __keep_colors)        \
    decoded = gui_color_decode_ansi (__string, __keep_colors);          \
    STRCMP_EQUAL(__result, decoded);                                    \
    free (decoded);

#define WEE_CHECK_ENCODE_ANSI(__result, __string)                       \
    encoded = gui_color_encode_ansi (__string);                         \
    STRCMP_EQUAL(__result, encoded);                                    \
    free (encoded);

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
 *   gui_color_convert_ansi_rgb
 */

TEST(GuiColor, ConvertAnsiRgb)
{
    /* Invalid components */
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb (NULL, "0", "0"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("0", NULL, "0"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("0", "0", NULL));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("", "0", "0"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("abc", "0", "0"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("-1", "0", "0"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("0", "-1", "0"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("0", "0", "-1"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("256", "0", "0"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("0", "256", "0"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("0", "0", "256"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("99999", "0", "0"));
    LONGS_EQUAL(-1, gui_color_convert_ansi_rgb ("4294967295", "0", "0"));

    /* Valid components */
    LONGS_EQUAL(0x000000, gui_color_convert_ansi_rgb ("0", "0", "0"));
    LONGS_EQUAL(0x010203, gui_color_convert_ansi_rgb ("1", "2", "3"));
    LONGS_EQUAL(0xFF0000, gui_color_convert_ansi_rgb ("255", "0", "0"));
    LONGS_EQUAL(0x00FF00, gui_color_convert_ansi_rgb ("0", "255", "0"));
    LONGS_EQUAL(0x0000FF, gui_color_convert_ansi_rgb ("0", "0", "255"));
    LONGS_EQUAL(0xFFFFFF, gui_color_convert_ansi_rgb ("255", "255", "255"));
}

/*
 * Test functions:
 *   gui_color_decode_ansi
 */

TEST(GuiColor, DecodeAnsi)
{
    char string[256], *decoded;

    /* NULL/empty string */
    STRCMP_EQUAL(NULL, gui_color_decode_ansi (NULL, 0));
    STRCMP_EQUAL(NULL, gui_color_decode_ansi (NULL, 1));
    WEE_CHECK_DECODE_ANSI("", "", 0);
    WEE_CHECK_DECODE_ANSI("", "", 1);

    /* No color codes */
    WEE_CHECK_DECODE_ANSI("test string", "test string", 0);
    WEE_CHECK_DECODE_ANSI("test string", "test string", 1);

    /* Invalid ANSI color */
    WEE_CHECK_DECODE_ANSI("test_invalid", "test_" "\x1B[12z" "invalid", 0);
    WEE_CHECK_DECODE_ANSI("test_invalid", "test_\x1B[12z" "invalid", 1);

    /* reset */
    WEE_CHECK_DECODE_ANSI("test_reset", "test_" "\x1B[m" "reset", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "reset", gui_color_get_custom ("reset"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[m" "reset", 1);

    /* reset with 0 */
    WEE_CHECK_DECODE_ANSI("test_reset", "test_" "\x1B[0m" "reset", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "reset", gui_color_get_custom ("reset"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[0m" "reset", 1);

    /* blink */
    WEE_CHECK_DECODE_ANSI("test_blink_end", "test_" "\x1B[5m" "blink" "\x1B[25m" "_end", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "blink" "%s" "_end",
              gui_color_get_custom ("blink"),
              gui_color_get_custom ("-blink"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[5m" "blink" "\x1B[25m" "_end", 1);

    /* dim */
    WEE_CHECK_DECODE_ANSI("test_dim_end", "test_" "\x1B[2m" "dim" "\x1B[22m" "_end", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "dim" "%s" "_end",
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[2m" "dim" "\x1B[22m" "_end", 1);

    /* bold */
    WEE_CHECK_DECODE_ANSI("test_bold_end", "test_" "\x1B[1m" "bold" "\x1B[21m" "_end", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "bold" "%s" "_end",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("-bold"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[1m" "bold" "\x1B[21m" "_end", 1);

    /* reverse */
    WEE_CHECK_DECODE_ANSI("test_reverse_end",
                          "test_" "\x1B[7m" "reverse" "\x1B[27m" "_end", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "reverse" "%s" "_end",
              gui_color_get_custom ("reverse"),
              gui_color_get_custom ("-reverse"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[7m" "reverse" "\x1B[27m" "_end", 1);

    /* italic */
    WEE_CHECK_DECODE_ANSI("test_italic_end",
                          "test_" "\x1B[3m" "italic" "\x1B[23m" "_end", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "italic" "%s" "_end",
              gui_color_get_custom ("italic"),
              gui_color_get_custom ("-italic"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[3m" "italic" "\x1B[23m" "_end", 1);

    /* underline */
    WEE_CHECK_DECODE_ANSI("test_underline_end",
                          "test_" "\x1B[4m" "underline" "\x1B[24m" "_end", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "underline" "%s" "_end",
              gui_color_get_custom ("underline"),
              gui_color_get_custom ("-underline"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[4m" "underline" "\x1B[24m" "_end", 1);

    /* Default text color */
    WEE_CHECK_DECODE_ANSI("test_default", "test_" "\x1B[39m" "default", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "default",
              gui_color_get_custom ("default"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[39m" "default", 1);

    /* Default text color */
    WEE_CHECK_DECODE_ANSI("test_bg_default", "test_" "\x1B[49m" "bg_default", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "bg_default",
              gui_color_get_custom (",default"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[49m" "bg_default", 1);

    /* Text color */
    WEE_CHECK_DECODE_ANSI("test_blue", "test_" "\x1B[34m" "blue", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "blue",
              gui_color_get_custom ("|blue"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[34m" "blue", 1);

    /* Bright text color */
    WEE_CHECK_DECODE_ANSI("test_lightgreen", "test_" "\x1B[92m" "lightgreen", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "lightgreen",
              gui_color_get_custom ("|lightgreen"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[92m" "lightgreen", 1);

    /* Text terminal color */
    WEE_CHECK_DECODE_ANSI("test_214", "test_" "\x1B[38;5;214m" "214", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "214",
              gui_color_get_custom ("|214"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[38;5;214m" "214", 1);

    /* Text RGB color */
    WEE_CHECK_DECODE_ANSI("test_13", "test_" "\x1B[38;2;255;0;255m" "13", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "13",
              gui_color_get_custom ("|13"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[38;2;255;0;255m" "13", 1);

    /* Background color */
    WEE_CHECK_DECODE_ANSI("test_bg_red", "test_" "\x1B[41m" "bg_red", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "bg_red",
              gui_color_get_custom ("|,red"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[41m" "bg_red", 1);

    /* Bright background color */
    WEE_CHECK_DECODE_ANSI("test_bg_lightgreen",
                          "test_" "\x1B[102m" "bg_lightgreen", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "bg_lightgreen",
              gui_color_get_custom ("|,lightgreen"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[102m" "bg_lightgreen", 1);

    /* Background terminal color */
    WEE_CHECK_DECODE_ANSI("test_bg_240", "test_" "\x1B[48;5;214m" "bg_240", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "bg_240",
              gui_color_get_custom ("|,240"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[48;5;240m" "bg_240", 1);

    /* Background RGB color */
    WEE_CHECK_DECODE_ANSI("test_bg_13", "test_" "\x1B[48;2;255;0;255m" "bg_13", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "bg_13",
              gui_color_get_custom ("|,13"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[48;2;255;0;255m" "bg_13", 1);

    /* Text RGB + background RGB color */
    WEE_CHECK_DECODE_ANSI(
        "test_fg_13_bg_04",
        "test_" "\x1B[38;2;255;0;255m" "\x1B[48;2;0;0;128m" "fg_13_bg_04",
        0);
    snprintf (string, sizeof (string),
              "test_" "%s" "%s" "fg_13_bg_04",
              gui_color_get_custom ("|13"),
              gui_color_get_custom ("|,04"));
    WEE_CHECK_DECODE_ANSI(
        string,
        "test_\x1B[38;2;255;0;255m" "\x1B[48;2;0;0;128m" "fg_13_bg_04",
        1);

    /* Invalid RGB color: ignored */
    WEE_CHECK_DECODE_ANSI("test_rgb", "test_" "\x1B[38;2;256;0;0m" "rgb", 1);
    WEE_CHECK_DECODE_ANSI("test_rgb", "test_" "\x1B[38;2;0;256;0m" "rgb", 1);
    WEE_CHECK_DECODE_ANSI("test_rgb", "test_" "\x1B[38;2;0;0;256m" "rgb", 1);
    WEE_CHECK_DECODE_ANSI("test_rgb", "test_" "\x1B[38;2;99999;0;0m" "rgb", 1);
    WEE_CHECK_DECODE_ANSI("test_rgb",
                          "test_" "\x1B[38;2;4294967295;0;0m" "rgb", 1);
    WEE_CHECK_DECODE_ANSI("test_rgb", "test_" "\x1B[48;2;256;0;0m" "rgb", 1);
    WEE_CHECK_DECODE_ANSI("test_rgb", "test_" "\x1B[48;2;99999;0;0m" "rgb", 1);

    /* Invalid RGB color: next attributes are kept */
    snprintf (string, sizeof (string),
              "test_%sbold", gui_color_get_custom ("bold"));
    WEE_CHECK_DECODE_ANSI(string,
                          "test_" "\x1B[38;2;99999;0;0;1m" "bold", 1);
    WEE_CHECK_DECODE_ANSI(string,
                          "test_" "\x1B[48;2;99999;0;0;1m" "bold", 1);
}

/*
 * Test functions:
 *   gui_color_ansi_state_update
 *   gui_color_ansi_state_restore
 */

TEST(GuiColor, AnsiState)
{
    struct t_gui_color_ansi_state state;
    char **output;

    memset (&state, 0, sizeof (state));

    /* NULL/empty/no ANSI codes */
    gui_color_ansi_state_update (NULL, "\x1B[1m");
    gui_color_ansi_state_update (&state, NULL);
    gui_color_ansi_state_update (&state, "");
    gui_color_ansi_state_update (&state, "test");
    STRCMP_EQUAL("", state.fg);
    STRCMP_EQUAL("", state.bg);
    LONGS_EQUAL(0, state.attrs);

    /* Invalid or incomplete sequences are ignored. */
    gui_color_ansi_state_update (&state, "\x1B[1x \x1B[31");
    STRCMP_EQUAL("", state.fg);
    LONGS_EQUAL(0, state.attrs);

    /* Attributes, colors, several parameters in one sequence. */
    gui_color_ansi_state_update (&state, "\x1B[1;4m\x1B[92m\x1B[48;5;240m");
    STRCMP_EQUAL("92", state.fg);
    STRCMP_EQUAL("48;5;240", state.bg);
    LONGS_EQUAL((1 << 1) | (1 << 4), state.attrs);
    gui_color_ansi_state_update (&state, "\x1B[24m\x1B[38;5;214;105m");
    STRCMP_EQUAL("38;5;214", state.fg);
    STRCMP_EQUAL("105", state.bg);
    LONGS_EQUAL(1 << 1, state.attrs);

    /* Restore. */
    output = string_dyn_alloc (64);
    gui_color_ansi_state_restore (NULL, &state);
    gui_color_ansi_state_restore (output, NULL);
    STRCMP_EQUAL("", *output);
    gui_color_ansi_state_restore (output, &state);
    STRCMP_EQUAL("\x1B[0m\x1B[1m\x1B[38;5;214m\x1B[105m", *output);
    string_dyn_free (output, 1);

    /* Normal intensity (22) removes bold and dim. */
    gui_color_ansi_state_update (&state, "\x1B[1m\x1B[2m\x1B[22m");
    LONGS_EQUAL(0, state.attrs);
    gui_color_ansi_state_update (&state, "\x1B[1m");

    /* Default colors, then full reset. */
    gui_color_ansi_state_update (&state, "\x1B[39m\x1B[49m");
    STRCMP_EQUAL("", state.fg);
    STRCMP_EQUAL("", state.bg);
    LONGS_EQUAL(1 << 1, state.attrs);
    gui_color_ansi_state_update (&state, "\x1B[31m\x1B[0m");
    STRCMP_EQUAL("", state.fg);
    LONGS_EQUAL(0, state.attrs);
}

/*
 * Test functions:
 *   gui_color_encode_ansi
 */

TEST(GuiColor, EncodeAnsi)
{
    char string[256], *encoded;

    /* NULL/empty string */
    STRCMP_EQUAL(NULL, gui_color_encode_ansi (NULL));
    WEE_CHECK_ENCODE_ANSI("", "");

    /* reset */
    snprintf (string, sizeof (string),
              "test_" "%s" "reset", gui_color_get_custom ("reset"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[0m" "reset", string);

    /* save/restore: nothing saved (default colors) */
    snprintf (string, sizeof (string),
              "test_" "%s" "save" "%s" "_end",
              gui_color_get_custom ("save"),
              gui_color_get_custom ("restore"));
    WEE_CHECK_ENCODE_ANSI("test_save" "\x1B[0m" "_end", string);

    /* save/restore: restore color and attributes */
    snprintf (string, sizeof (string),
              "%s" "a" "%s" "%s" "b" "%s" "%s" "c" "%s" "d" "%s" "e",
              gui_color_get_custom ("blue"),
              gui_color_get_custom ("save"),
              gui_color_get_custom ("_red"),
              gui_color_get_custom ("save"),
              gui_color_get_custom ("214"),
              gui_color_get_custom ("restore"),
              gui_color_get_custom ("restore"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[34m" "a"
        "\x1B[4m" "\x1B[31m" "b"
        "\x1B[38;5;214m" "c"
        "\x1B[0m" "\x1B[4m" "\x1B[31m" "d"
        "\x1B[0m" "\x1B[34m" "e",
        string);

    /* save/restore: "-dim" (ANSI 22) removes bold too */
    snprintf (string, sizeof (string),
              "%s%s%s" "a" "%s" "%s" "b" "%s" "c",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"),
              gui_color_get_custom ("save"),
              gui_color_get_custom ("red"),
              gui_color_get_custom ("restore"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[1m" "\x1B[2m" "\x1B[22m" "a"
        "\x1B[31m" "b"
        "\x1B[0m" "c",
        string);

    /* save/restore: attributes removed, background, extended colors */
    snprintf (string, sizeof (string),
              "%s%s%s" "a" "%s" "%s%s" "b" "%s" "c",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("italic"),
              gui_color_get_custom ("-bold"),
              gui_color_get_custom ("save"),
              gui_color_get_custom ("214,red"),
              gui_color_get_custom ("reverse"),
              gui_color_get_custom ("restore"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[1m" "\x1B[3m" "\x1B[21m" "a"
        "\x1B[38;5;214m" "\x1B[41m" "\x1B[7m" "b"
        "\x1B[0m" "\x1B[3m" "c",
        string);
    snprintf (string, sizeof (string),
              "%s" "a" "%s" "%s" "b" "%s" "c",
              gui_color_get_custom ("214,240"),
              gui_color_get_custom ("save"),
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("restore"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[38;5;214m" "\x1B[48;5;240m" "a"
        "\x1B[0m" "b"
        "\x1B[0m" "\x1B[38;5;214m" "\x1B[48;5;240m" "c",
        string);

    /* save/restore: codes before a full reset are not restored */
    snprintf (string, sizeof (string),
              "%s" "a" "%s" "%s" "%s" "b" "%s" "c" "%s" "d" "%s",
              gui_color_get_custom ("blue"),
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("save"),
              gui_color_get_custom ("red"),
              gui_color_get_custom ("restore"),
              gui_color_get_custom ("restore"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[34m" "a"
        "\x1B[0m" "\x1B[1m" "b"
        "\x1B[31m" "c"
        "\x1B[0m" "\x1B[1m" "d",
        string);

    /* blink */
    snprintf (string, sizeof (string),
              "test_" "%s" "blink" "%s" "_end",
              gui_color_get_custom ("blink"),
              gui_color_get_custom ("-blink"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[5m" "blink" "\x1B[25m" "_end", string);

    /* dim */
    snprintf (string, sizeof (string),
              "test_" "%s" "dim" "%s" "_end",
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[2m" "dim" "\x1B[22m" "_end", string);

    /* bold */
    snprintf (string, sizeof (string),
              "test_" "%s" "bold" "%s" "_end",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("-bold"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[1m" "bold" "\x1B[21m" "_end", string);

    /* reverse */
    snprintf (string, sizeof (string),
              "test_" "%s" "reverse" "%s" "_end",
              gui_color_get_custom ("reverse"),
              gui_color_get_custom ("-reverse"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[7m" "reverse" "\x1B[27m" "_end", string);

    /* italic */
    snprintf (string, sizeof (string),
              "test_" "%s" "italic" "%s" "_end",
              gui_color_get_custom ("italic"),
              gui_color_get_custom ("-italic"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[3m" "italic" "\x1B[23m" "_end", string);

    /* underline */
    snprintf (string, sizeof (string),
              "test_" "%s" "underline" "%s" "_end",
              gui_color_get_custom ("underline"),
              gui_color_get_custom ("-underline"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[4m" "underline" "\x1B[24m" "_end", string);

    /* Text color: WeeChat: "default" -> ANSI: 39 (default fg color) */
    snprintf (string, sizeof (string),
              "test_" "%s" "default",
              gui_color_get_custom ("default"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[39m" "default", string);

    /* Text color: bar foreground -> ANSI: 39 (default fg color) */
    snprintf (string, sizeof (string),
              "test_" "%s" "bar_fg",
              gui_color_get_custom ("bar_fg"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[39m" "bar_fg", string);

    /* Text color: bar background -> ANSI: 49 (default bg color) */
    snprintf (string, sizeof (string),
              "test_" "%s" "bar_bg",
              gui_color_get_custom ("bar_bg"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[49m" "bar_bg", string);

    /* Text color: bar delimiter -> color in option weechat.color.chat_delimiters */
    snprintf (string, sizeof (string),
              "test_" "%s" "bar_delim",
              gui_color_get_custom ("bar_delim"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[38;5;22m" "bar_delim", string);
    config_file_option_set (config_color_chat_delimiters, "lightred", 1);
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[91m" "bar_delim", string);
    config_file_option_set (config_color_chat_delimiters, "default", 1);
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[39m" "bar_delim", string);
    config_file_option_reset (config_color_chat_delimiters, 1);

    /* Text color */
    snprintf (string, sizeof (string),
              "test_" "%s" "blue",
              gui_color_get_custom ("blue"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[34m" "blue", string);

    /* Bright text color */
    snprintf (string, sizeof (string),
              "test_" "%s" "lightgreen",
              gui_color_get_custom ("lightgreen"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[92m" "lightgreen", string);

    /* Text terminal color */
    snprintf (string, sizeof (string),
              "test_" "%s" "214",
              gui_color_get_custom ("214"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[38;5;214m" "214", string);

    /* Background color: WeeChat: "default" -> ANSI: 49 (default bg color) */
    snprintf (string, sizeof (string),
              "test_" "%s" "bg_default",
              gui_color_get_custom (",default"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[49m" "bg_default", string);

    /* Background color */
    snprintf (string, sizeof (string),
              "test_" "%s" "bg_red",
              gui_color_get_custom (",red"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[41m" "bg_red", string);

    /* Bright background color */
    snprintf (string, sizeof (string),
              "test_" "%s" "bg_lightgreen",
              gui_color_get_custom (",lightgreen"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[102m" "bg_lightgreen", string);

    /* Background terminal color */
    snprintf (string, sizeof (string),
              "test_" "%s" "bg_240",
              gui_color_get_custom (",240"));
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[48;5;240m" "bg_240", string);

    /* WeeChat color */
    snprintf (string, sizeof (string),
              "test_" "%s" "option_weechat.color.chat_host",
              GUI_COLOR(GUI_COLOR_CHAT_HOST));
    WEE_CHECK_ENCODE_ANSI(
        "test_\x1B[0m" "\x1B[38;5;6m" "\x1B[49m"
        "option_weechat.color.chat_host",
        string);

    /* WeeChat bright color */
    snprintf (string, sizeof (string),
              "test_" "%s" "option_weechat.color.chat_nick",
              GUI_COLOR(GUI_COLOR_CHAT_NICK));
    WEE_CHECK_ENCODE_ANSI(
        "test_\x1B[0m" "\x1B[38;5;14m" "\x1B[49m"
        "option_weechat.color.chat_nick",
        string);

    /* WeeChat color with attributes */
    config_file_option_set (config_color_chat_host, "_green", 1);
    snprintf (string, sizeof (string),
              "test_" "%s" "option_weechat.color.chat_host",
              GUI_COLOR(GUI_COLOR_CHAT_HOST));
    WEE_CHECK_ENCODE_ANSI(
        "test_\x1B[0m" "\x1B[4m" "\x1B[38;5;2m" "\x1B[49m"
        "option_weechat.color.chat_host",
        string);
    config_file_option_reset (config_color_chat_host, 1);

    /* Multiple colors/attributes */
    snprintf (string, sizeof (string),
              "%s" "hello, " "%s" "this is" "%s %s" "blink" "%s %s" "dim"
              "%s a test %s" "blue %s" "reset %s" "yellow,red here!",
              gui_color_get_custom (",blue"),
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("-bold"),
              gui_color_get_custom ("blink"),
              gui_color_get_custom ("-blink"),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"),
              gui_color_get_custom ("blue"),
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("yellow,red"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[44m" "hello, \x1B[1m" "this is" "\x1B[21m \x1B[5m" "blink"
        "\x1B[25m \x1B[2m" "dim" "\x1B[22m a test \x1B[34m" "blue \x1B[0m"
        "reset \x1B[93m" "\x1B[41m" "yellow,red here!",
        string);

    /* Incomplete/invalid color codes: chars after the valid prefix are kept */
    WEE_CHECK_ENCODE_ANSI("test_", "test_" "\x19" "F");
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x19" "F :end");
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x19" "F0 :end");
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x19" "F*0 :end");
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x19" "F@0001 :end");
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x19" "B :end");
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x19" "B@12 :end");
    WEE_CHECK_ENCODE_ANSI("test_~05 :end", "test_" "\x19" "*0~05 :end");
    WEE_CHECK_ENCODE_ANSI("test_\x1B[38;5;214m :end",
                          "test_" "\x19" "*@00214~ :end");
    WEE_CHECK_ENCODE_ANSI("test_ab :end", "test_" "\x19" "@123ab :end");
    WEE_CHECK_ENCODE_ANSI("test_x :end", "test_" "\x19" "1x :end");
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x1A" " :end");
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x1B" " :end");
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
