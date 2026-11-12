/*
 * SPDX-FileCopyrightText: 2019-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test ANSI color functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-color-ansi.h"

extern int gui_color_convert_ansi_rgb (const char *red, const char *green,
                                       const char *blue);
extern void gui_color_ansi_state_update (struct t_gui_color_ansi_state *state,
                                         const char *string);
extern void gui_color_ansi_state_restore (char **output,
                                          struct t_gui_color_ansi_state *state);
extern int gui_color_ansi_state_attr_flags (struct t_gui_color_ansi_state *state);

extern int gui_color_use_term_colors;
extern int gui_color_num_pairs;
extern int gui_color_term_colors;
extern int gui_color_term_direct_colors;
extern int gui_color_term_direct_indexed;
extern int gui_color_pairs_used_max;
extern int gui_color_term_has_colors;
extern int gui_color_get_pair (int fg, int bg);
extern int gui_color_rgb_to_number (int rgb);
extern int gui_color_ansi_param_value (const char *param);
extern int gui_color_ansi_parse_color (char **items, int num_items, int *index);
extern char *gui_color_ansi_string_ascii (const char *string);
}

#define WEE_CHECK_DECODE_ANSI(__result, __string, __keep_colors)        \
    decoded = gui_color_decode_ansi (__string, __keep_colors);          \
    STRCMP_EQUAL(__result, decoded);                                    \
    free (decoded);

#define WEE_CHECK_ENCODE_ANSI(__result, __string)                       \
    encoded = gui_color_encode_ansi (__string);                         \
    STRCMP_EQUAL(__result, encoded);                                    \
    free (encoded);

TEST_GROUP(GuiColorAnsi)
{
};

/*
 * Test functions:
 *   gui_color_convert_ansi_rgb
 */

TEST(GuiColorAnsi, ConvertAnsiRgb)
{
    /* Invalid components */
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
    LONGS_EQUAL(0x000000, gui_color_convert_ansi_rgb (NULL, NULL, NULL));
    LONGS_EQUAL(0x000000, gui_color_convert_ansi_rgb ("", "", ""));
    LONGS_EQUAL(0xFF00FF, gui_color_convert_ansi_rgb ("255", "", "255"));
    LONGS_EQUAL(0x000000, gui_color_convert_ansi_rgb ("0", "0", "0"));
    LONGS_EQUAL(0x010203, gui_color_convert_ansi_rgb ("1", "2", "3"));
    LONGS_EQUAL(0xFF0000, gui_color_convert_ansi_rgb ("255", "0", "0"));
    LONGS_EQUAL(0x00FF00, gui_color_convert_ansi_rgb ("0", "255", "0"));
    LONGS_EQUAL(0x0000FF, gui_color_convert_ansi_rgb ("0", "0", "255"));
    LONGS_EQUAL(0xFFFFFF, gui_color_convert_ansi_rgb ("255", "255", "255"));
}

/*
 * Test functions:
 *   gui_color_ansi_is_indexed
 */

TEST(GuiColorAnsi, AnsiIsIndexed)
{
    LONGS_EQUAL(0, gui_color_ansi_is_indexed (NULL));
    LONGS_EQUAL(1, gui_color_ansi_is_indexed (""));
    LONGS_EQUAL(1, gui_color_ansi_is_indexed ("\x1B[37m"));
    LONGS_EQUAL(1, gui_color_ansi_is_indexed ("\x1B[97m"));
    LONGS_EQUAL(1, gui_color_ansi_is_indexed ("\x1B[38;5;255m"));
    LONGS_EQUAL(0, gui_color_ansi_is_indexed ("\x1B[38:2::0:0:255m"));
    LONGS_EQUAL(0, gui_color_ansi_is_indexed ("\x1B[38:2:0:0:255m"));
    LONGS_EQUAL(0, gui_color_ansi_is_indexed ("\x1B[38;2;0;0;255m"));
    LONGS_EQUAL(0, gui_color_ansi_is_indexed ("\x1B[48:2::0:0:255m"));
    LONGS_EQUAL(0, gui_color_ansi_is_indexed ("\x1B[48;2;0;0;255m"));
}

/*
 * Test functions:
 *   gui_color_decode_ansi
 */

TEST(GuiColorAnsi, DecodeAnsi)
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
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[6m" "blink" "\x1B[25m" "_end", 1);

    /* Dim (22 = normal intensity: remove bold and dim) */
    WEE_CHECK_DECODE_ANSI("test_dim_end", "test_" "\x1B[2m" "dim" "\x1B[22m" "_end", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "dim" "%s%s" "_end",
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-bold"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[2m" "dim" "\x1B[22m" "_end", 1);

    /* Bold (21 = remove bold) */
    WEE_CHECK_DECODE_ANSI("test_bold_end", "test_" "\x1B[1m" "bold" "\x1B[21m" "_end", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "bold" "%s" "_end",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("-bold"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[1m" "bold" "\x1B[21m" "_end", 1);

    /* Bold (22 = normal intensity: remove bold and dim) */
    WEE_CHECK_DECODE_ANSI("test_bold_end", "test_" "\x1B[1m" "bold" "\x1B[22m" "_end", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "bold" "%s%s" "_end",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("-bold"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[1m" "bold" "\x1B[22m" "_end", 1);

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
              gui_color_get_custom ("|default"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[39m" "default", 1);
    WEE_CHECK_DECODE_ANSI("test_" "\x19" "F|00" "default",
                          "test_" "\x1B[39m" "default", 1);

    /* Default text color keeps attributes, like other text colors. */
    WEE_CHECK_DECODE_ANSI("A B C",
                          "\x1B[1m" "A " "\x1B[31m" "B" "\x1B[39m" " C", 0);
    WEE_CHECK_DECODE_ANSI("\x1A\x01" "A " "\x19" "F|03" "B" "\x19" "F|00" " C",
                          "\x1B[1m" "A " "\x1B[31m" "B" "\x1B[39m" " C", 1);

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
              gui_color_get_custom ("|#ff00ff"));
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
              gui_color_get_custom ("|,#ff00ff"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[48;2;255;0;255m" "bg_13", 1);

    /* Text RGB + background RGB color */
    WEE_CHECK_DECODE_ANSI(
        "test_fg_13_bg_04",
        "test_" "\x1B[38;2;255;0;255m" "\x1B[48;2;0;0;128m" "fg_13_bg_04",
        0);
    snprintf (string, sizeof (string),
              "test_" "%s" "%s" "fg_13_bg_04",
              gui_color_get_custom ("|#ff00ff"),
              gui_color_get_custom ("|,#000080"));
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

    /* Empty parameters (reset) */
    WEE_CHECK_DECODE_ANSI("AXB", "A" "\x1B[1m" "X" "\x1B[;m" "B", 0);
    snprintf (string, sizeof (string),
              "A" "%s" "X" "%s" "%s" "B",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("reset"));
    WEE_CHECK_DECODE_ANSI(string, "A" "\x1B[1m" "X" "\x1B[;m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[;1m" "B", 0);
    snprintf (string, sizeof (string),
              "A" "%s" "%s" "B",
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("bold"));
    WEE_CHECK_DECODE_ANSI(string, "A" "\x1B[;1m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[1;;4m" "B", 0);
    snprintf (string, sizeof (string),
              "A" "%s" "%s" "%s" "B",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("underline"));
    WEE_CHECK_DECODE_ANSI(string, "A" "\x1B[1;;4m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[1;m" "B", 0);
    snprintf (string, sizeof (string),
              "A" "%s" "%s" "B",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("reset"));
    WEE_CHECK_DECODE_ANSI(string, "A" "\x1B[1;m" "B", 1);

    /* Empty arguments in text/background colors (0) */
    WEE_CHECK_DECODE_ANSI("test_0", "test_" "\x1B[38;5;m" "0", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "0",
              gui_color_get_custom ("|0"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[38;5;m" "0", 1);
    snprintf (string, sizeof (string),
              "test_" "%s" "%s" "0",
              gui_color_get_custom ("|,0"),
              gui_color_get_custom ("bold"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[48;5;;1m" "0", 1);
    WEE_CHECK_DECODE_ANSI("test_13", "test_" "\x1B[38;2;255;;255m" "13", 0);
    snprintf (string, sizeof (string),
              "test_" "%s" "13",
              gui_color_get_custom ("|#ff00ff"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[38;2;255;;255m" "13", 1);
    snprintf (string, sizeof (string),
              "test_" "%s" "%s" "bg_13",
              gui_color_get_custom ("|,#ff00ff"),
              gui_color_get_custom ("underline"));
    WEE_CHECK_DECODE_ANSI(string, "test_" "\x1B[48;2;255;;255;4m" "bg_13", 1);

    /* Underline terminal color (ignored) */
    WEE_CHECK_DECODE_ANSI("test_ul_1", "test_" "\x1B[58;5;1m" "ul_1", 0);
    WEE_CHECK_DECODE_ANSI("test_ul_1", "test_" "\x1B[58;5;1m" "ul_1", 1);

    /* Underline RGB color (ignored) */
    WEE_CHECK_DECODE_ANSI("test_ul_red", "test_" "\x1B[58;2;255;0;0m" "ul_red", 0);
    WEE_CHECK_DECODE_ANSI("test_ul_red", "test_" "\x1B[58;2;255;0;0m" "ul_red", 1);

    /* Default underline color (ignored) */
    WEE_CHECK_DECODE_ANSI("test_ul_default", "test_" "\x1B[59m" "ul_default", 0);
    WEE_CHECK_DECODE_ANSI("test_ul_default", "test_" "\x1B[59m" "ul_default", 1);

    /* Underline + underline color + text color */
    WEE_CHECK_DECODE_ANSI(
        "test_ul_blue",
        "test_" "\x1B[4m" "\x1B[38;5;12m" "\x1B[58;2;255;0;0m" "ul_blue",
        0);
    snprintf (string, sizeof (string),
              "test_" "%s" "%s" "ul_blue",
              gui_color_get_custom ("underline"),
              gui_color_get_custom ("|12"));
    WEE_CHECK_DECODE_ANSI(
        string,
        "test_" "\x1B[4m" "\x1B[38;5;12m" "\x1B[58;2;255;0;0m" "ul_blue",
        1);
    snprintf (string, sizeof (string),
              "test_" "%s" "%s" "%s" "ul_blue",
              gui_color_get_custom ("underline"),
              gui_color_get_custom ("|blue"),
              gui_color_get_custom ("bold"));
    WEE_CHECK_DECODE_ANSI(
        string,
        "test_" "\x1B[4;58;5;1;34;59;1m" "ul_blue",
        1);

    /* Other escape sequences (removed) */
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B(B" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B(B" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B(m" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B(m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B>" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B>" "B", 1);

    /* Control sequences other than SGR (removed) */
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[2 q" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[2 q" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[=5u" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[=5u" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[3~" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[3~" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[@" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[@" "B", 1);

    /* Private control sequences ending with "m" (removed) */
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[>4;2m" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[>4;2m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[?4m" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[?4m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[<m" "B", 1);

    /* Private bytes after the first parameter (removed) */
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[1;>4m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[1<m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[5=m" "B", 1);

    /* Chars SI and SO (removed). */
    WEE_CHECK_DECODE_ANSI("ABC", "A" "\x0F" "B" "\x0E" "C", 0);
    WEE_CHECK_DECODE_ANSI("ABC", "A" "\x0F" "B" "\x0E" "C", 1);

    /* Other escape sequences: OSC, DCS, ESC + char (removed) */
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B]0;title\x07" "B", 1);
    WEE_CHECK_DECODE_ANSI("AlinkB",
                          "A" "\x1B]8;;http://example.com\x1B\\" "link"
                          "\x1B]8;;\x1B\\" "B",
                          1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1BP1$r0m\x1B\\" "B", 1);
    WEE_CHECK_DECODE_ANSI("ABC", "A" "\x1B" "7" "B" "\x1B" "8" "C", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B=" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B" "c" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B#8" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B]0;title\x07" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1BP1$r0m\x1B\\" "B", 0);
    /* Sequences with bytes which are not valid UTF-8 (removed). */
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B]0;t\xE9tle\x07" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B]0;t\xE9tle\x07" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1BP\xE9\x1B\\" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B]0;\xF4\x90\x80\x80\x07" "B", 1);
    /* Chars which are not ASCII in text (kept). */
    WEE_CHECK_DECODE_ANSI("\xC3\xA9" "\xE9" "\xC3\xA9",
                          "\xC3\xA9" "\x1B]0;t\xC3\xAFtle\x07" "\xE9"
                          "\x1B" "7" "\xC3\xA9",
                          1);
    /* Unterminated or cancelled sequences (removed). */
    WEE_CHECK_DECODE_ANSI("a1", "a1" "\x1B[1;2", 1);
    WEE_CHECK_DECODE_ANSI("X", "\x1B[123" "\x1B" "9X", 1);
    WEE_CHECK_DECODE_ANSI("AB", "\x1B[12" "\x18" "AB", 1);
    WEE_CHECK_DECODE_ANSI("AB", "\x1B]12" "\x1A" "AB", 0);
    WEE_CHECK_DECODE_ANSI("X", "\x1BPHello" "\x07" "X", 1);
    WEE_CHECK_DECODE_ANSI("", "\x1B(" "\x1B)Z", 1);
    WEE_CHECK_DECODE_ANSI("A" "\xC3\xA9", "A" "\x1B(" "\xC3\xA9", 1);
    WEE_CHECK_DECODE_ANSI("A\nB", "A" "\x1B(" "\nB", 1);
    /* Unterminated string: only its first two chars are removed. */
    WEE_CHECK_DECODE_ANSI("A0;title", "A" "\x1B]0;title", 1);
    WEE_CHECK_DECODE_ANSI("SomethingX", "\x1B]Something" "\x1B" "9X", 1);
    WEE_CHECK_DECODE_ANSI("A0;title\nB\nC", "A" "\x1B]0;title" "\nB\nC", 1);
    WEE_CHECK_DECODE_ANSI("Aq\nB", "A" "\x1BPq" "\nB", 1);
    WEE_CHECK_DECODE_ANSI(" see you at 10", "\x1B_ see you at 10", 1);
    WEE_CHECK_DECODE_ANSI(" see you at 10", "\x1B^ see you at 10", 0);
    /* A terminated string can contain newlines (and BEL if not OSC). */
    WEE_CHECK_DECODE_ANSI("AB",
                          "A" "\x1B]1337;File=inline=1:QUJD\nREVG\x07" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B]0;a\nb\x1B\\B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1BP" "ab\x07" "cd\nef\x1B\\B", 1);
    WEE_CHECK_DECODE_ANSI("A0;title\nBC", "A" "\x1B]0;title\nB\x1B]0;x\x07" "C", 1);
    WEE_CHECK_DECODE_ANSI("ab", "a" "\x1B(" "\x18" "b", 1);
    WEE_CHECK_DECODE_ANSI("ab", "a" "\x1B" "\x1A" "b", 0);
    /* WeeChat color codes "remove attribute" are kept */
    WEE_CHECK_DECODE_ANSI("\x1A\x01" "bold" "\x1B\x01" "plain",
                          "\x1A\x01" "bold" "\x1B\x01" "plain", 1);
    /* WeeChat color codes "set attribute" are kept after a cut sequence */
    WEE_CHECK_DECODE_ANSI("\x1A\x01" "bold", "\x1B[1" "\x1A\x01" "bold", 1);
    WEE_CHECK_DECODE_ANSI("0;t" "\x1A\x06" "dim",
                          "\x1B]0;t" "\x1A\x06" "dim", 0);
    WEE_CHECK_DECODE_ANSI(" see you at 10 " "\x1A\x01" "bold",
                          "\x1B_ see you at 10 " "\x1A\x01" "bold", 1);
    WEE_CHECK_DECODE_ANSI("t" "\x1A\x01" "bold",
                          "\x1B\x7F\x7FPt" "\x1A\x01" "bold", 1);
    WEE_CHECK_DECODE_ANSI("t" "\x1B\x01" "plain",
                          "\x1B^t" "\x1B\x01" "plain", 1);
    WEE_CHECK_DECODE_ANSI("a" "\x1B\x06" "b" "\x1B\x02",
                          "a" "\x1B\x06" "b" "\x1B[0m" "\x1B\x02", 0);
    WEE_CHECK_DECODE_ANSI("a" "\x07" "b", "a" "\x1B" "\x07" "b", 1);

    /* DEL is ignored inside a control sequence (removed). */
    WEE_CHECK_DECODE_ANSI("X", "\x1B[12" "\x7F" "3mX", 1);
    snprintf (string, sizeof (string),
              "%s" "X", gui_color_get_custom ("bold"));
    WEE_CHECK_DECODE_ANSI(string, "\x1B[1" "\x7F" "mX", 1);
    WEE_CHECK_DECODE_ANSI(string, "\x1B" "\x7F" "[1mX", 1);
    WEE_CHECK_DECODE_ANSI("a1", "a1" "\x1B" "\x7F", 1);

    /* Lone ESC (removed). */
    WEE_CHECK_DECODE_ANSI("a1", "a1" "\x1B", 1);
    snprintf (string, sizeof (string),
              "a1" "%s" "a2", gui_color_get_custom ("bold"));
    WEE_CHECK_DECODE_ANSI(string, "a1" "\x1B" "\x1B[1m" "a2", 1);

    /* Control sequence ending with "m" with intermediate bytes (removed) */
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[1 m" "B", 0);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[1 m" "B", 1);
}

/*
 * Test functions:
 *   gui_color_ansi_string_ascii
 */

TEST(GuiColorAnsi, AnsiStringAscii)
{
    char *str;

    str = gui_color_ansi_string_ascii ("");
    STRCMP_EQUAL("", str);
    free (str);

    str = gui_color_ansi_string_ascii ("abc \x1B[1m\x7F");
    STRCMP_EQUAL("abc \x1B[1m\x7F", str);
    free (str);

    str = gui_color_ansi_string_ascii ("\xC3\xA9" "a" "\xE9");
    STRCMP_EQUAL("\x01\x01" "a" "\x01", str);
    free (str);
}

/*
 * Test functions:
 *   gui_color_ansi_parse_color_sub_params
 *   gui_color_decode_ansi (sub-parameters separated by colons)
 */

TEST(GuiColorAnsi, DecodeAnsiColons)
{
    const char *colons[][2] = {
        { "\x1B[38:2::255:136:0m", "\x1B[38;2;255;136;0m" },
        { "\x1B[38:2:255:136:0m", "\x1B[38;2;255;136;0m" },
        { "\x1B[38:2:1:255:136:0m", "\x1B[38;2;255;136;0m" },
        { "\x1B[48:2::0:0:128m", "\x1B[48;2;0;0;128m" },
        { "\x1B[38:5:214m", "\x1B[38;5;214m" },
        { "\x1B[48:5:17m", "\x1B[48;5;17m" },
        { "\x1B[1;38:2::255:136:0;48:5:17m", "\x1B[1;38;2;255;136;0;48;5;17m" },
        { "\x1B[38:2::255::0m", "\x1B[38;2;255;0;0m" },
        { "\x1B[38:2::255:136:0:m", "\x1B[38;2;255;136;0m" },
        { "\x1B[38:2::255:136:0:1:2:3m", "\x1B[38;2;255;136;0m" },
        { "\x1B[38:5:;1m", "\x1B[38;5;0;1m" },
        { "\x1B[38;5;1:2m", "\x1B[38;5;1m" },
        { "\x1B[38;5;4:0m", "\x1B[38;5;4m" },
        { "\x1B[38:5;1m", "\x1B[1m" },
        { "\x1B[38:3:1:2:3;1m", "\x1B[1m" },
        { "\x1B[1:2m", "\x1B[1m" },
        { "\x1B[58:2::255:0:0;1m", "\x1B[1m" },
        { "\x1B[58:5:1;1m", "\x1B[1m" },
        { "\x1B[4:3m", "\x1B[4m" },
        { "\x1B[4:4294967296m", "\x1B[4m" },
        { "\x1B[4m" "A" "\x1B[4:0m", "\x1B[4m" "A" "\x1B[24m" },
        { "\x1B[4m" "A" "\x1B[4:m", "\x1B[4m" "A" "\x1B[24m" },
        { "\x1B[1m" "A" "\x1B[:3m", "\x1B[1m" "A" "\x1B[0m" },
        { NULL, NULL },
    };
    char string1[128], string2[128], *decoded, *decoded1, *decoded2;
    char *long_string;
    int i;

    for (i = 0; colons[i][0]; i++)
    {
        snprintf (string1, sizeof (string1), "test_%stext", colons[i][0]);
        snprintf (string2, sizeof (string2), "test_%stext", colons[i][1]);
        /* Colors removed: no ANSI code left in string. */
        decoded1 = gui_color_decode_ansi (string1, 0);
        decoded2 = gui_color_decode_ansi (string2, 0);
        STRCMP_EQUAL(decoded2, decoded1);
        CHECK(!strchr (decoded1, '\x1B'));
        free (decoded1);
        free (decoded2);
        /* Colors kept: same as parameters separated by semicolons. */
        decoded1 = gui_color_decode_ansi (string1, 1);
        decoded2 = gui_color_decode_ansi (string2, 1);
        STRCMP_EQUAL(decoded2, decoded1);
        free (decoded1);
        free (decoded2);
    }

    /* Many colons: only the first sub-parameters are used. */
    long_string = (char *)malloc (100000 + 16);
    CHECK(long_string);
    strcpy (long_string, "A\x1B[1");
    memset (long_string + 4, ':', 100000);
    strcpy (long_string + 4 + 100000, "mB");
    snprintf (string2, sizeof (string2),
              "A" "%s" "B", gui_color_get_custom ("bold"));
    WEE_CHECK_DECODE_ANSI(string2, long_string, 1);
    free (long_string);
}

/*
 * Test functions:
 *   gui_color_ansi_state_update
 *   gui_color_ansi_state_restore
 *   gui_color_ansi_state_attr_flags
 */

TEST(GuiColorAnsi, AnsiState)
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

    /* RGB colors. */
    gui_color_ansi_state_update (&state,
                                 "\x1B[38;2;255;136;0m\x1B[48;2;0;0;128m");
    STRCMP_EQUAL("38;2;255;136;0", state.fg);
    STRCMP_EQUAL("48;2;0;0;128", state.bg);
    gui_color_ansi_state_update (&state, "\x1B[38;5;214;105m");

    /* Attribute flags. */
    LONGS_EQUAL(0, gui_color_ansi_state_attr_flags (NULL));
    LONGS_EQUAL(GUI_COLOR_EXTENDED_BOLD_FLAG,
                gui_color_ansi_state_attr_flags (&state));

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
 *   gui_color_normalize_ansi
 */

TEST(GuiColorAnsi, NormalizeAnsi)
{
    char *str;

    POINTERS_EQUAL(NULL, gui_color_normalize_ansi (NULL, 1));
    WEE_TEST_STR("", gui_color_normalize_ansi ("", 1));
    WEE_TEST_STR("test", gui_color_normalize_ansi ("test", 1));

    /* All sequences removed. */
    WEE_TEST_STR("test", gui_color_normalize_ansi ("\x1B[1mtest\x1B[0m", 0));

    /* SGR sequences. */
    WEE_TEST_STR("\x1B[0mtest", gui_color_normalize_ansi ("\x1B[mtest", 1));
    WEE_TEST_STR("\x1B[1;4mtest\x1B[0m",
                 gui_color_normalize_ansi ("\x1B[01;04mtest\x1B[0m", 1));
    WEE_TEST_STR("\x1B[38;5;214mtest",
                 gui_color_normalize_ansi ("\x1B[38;5;214mtest", 1));
    WEE_TEST_STR("\x1B[1;48;2;255;136;0mtest",
                 gui_color_normalize_ansi ("\x1B[1;48;2;255;136;0mtest", 1));
    WEE_TEST_STR("test",
                 gui_color_normalize_ansi ("\x1B[38;2;0;300;0mtest", 1));

    /* Invalid values are ignored. */
    WEE_TEST_STR("\x1B[1;3mtest",
                 gui_color_normalize_ansi (
                     "\x1B[1;99999999999999999999;3mtest", 1));
    WEE_TEST_STR("test",
                 gui_color_normalize_ansi (
                     "\x1B[38;5;99999999999999999999mtest", 1));

    /* Char SI is kept (also without colors), SO is removed. */
    WEE_TEST_STR("\x1B[1m" "test" "\x0F",
                 gui_color_normalize_ansi ("\x0E" "\x1B[1m" "test" "\x0F", 1));
    WEE_TEST_STR("test" "\x0F",
                 gui_color_normalize_ansi ("\x0E" "\x1B[1m" "test" "\x0F", 0));
    WEE_TEST_STR("A" "\x0F" "B",
                 gui_color_normalize_ansi ("A" "\x0F" "B" "\x0E", 1));

    /* Other escape sequences are removed. */
    WEE_TEST_STR("test", gui_color_normalize_ansi ("\x1B[2Jtest", 1));
    WEE_TEST_STR("test", gui_color_normalize_ansi ("\x1B(Btest", 1));

    /* Modifier. */
    WEE_TEST_STR("\x1B[1mtest",
                 hook_modifier_exec (NULL, "color_normalize_ansi", "1",
                                     "\x1B[01mtest"));
    WEE_TEST_STR("test",
                 hook_modifier_exec (NULL, "color_normalize_ansi", "0",
                                     "\x1B[01mtest"));
}

/*
 * Test functions:
 *   gui_color_ansi_param_value
 */

TEST(GuiColorAnsi, AnsiParamValue)
{
    LONGS_EQUAL(0, gui_color_ansi_param_value (NULL));
    LONGS_EQUAL(0, gui_color_ansi_param_value (""));
    LONGS_EQUAL(0, gui_color_ansi_param_value ("0"));
    LONGS_EQUAL(38, gui_color_ansi_param_value ("38"));
    LONGS_EQUAL(65535, gui_color_ansi_param_value ("65535"));
    LONGS_EQUAL(-1, gui_color_ansi_param_value ("65536"));
    LONGS_EQUAL(-1, gui_color_ansi_param_value ("4294967297"));
    LONGS_EQUAL(-1, gui_color_ansi_param_value ("99999999999999999999999"));
    LONGS_EQUAL(-1, gui_color_ansi_param_value ("1x"));
    LONGS_EQUAL(4, gui_color_ansi_param_value ("4:0"));
    LONGS_EQUAL(0, gui_color_ansi_param_value (":3"));
}

/*
 * Test functions:
 *   gui_color_ansi_parse_color
 */

TEST(GuiColorAnsi, AnsiParseColor)
{
    char **items;
    int num_items, index;

    /* Terminal color */
    items = string_split ("38;5;214;1", ";", NULL, 0, 0, &num_items);
    index = 0;
    LONGS_EQUAL(214, gui_color_ansi_parse_color (items, num_items, &index));
    LONGS_EQUAL(2, index);
    string_free_split (items);

    /* RGB color */
    items = string_split ("1;48;2;255;0;0;4", ";", NULL, 0, 0, &num_items);
    index = 1;
    LONGS_EQUAL(GUI_COLOR_ANSI_RGB_FLAG | 0xff0000,
                gui_color_ansi_parse_color (items, num_items, &index));
    LONGS_EQUAL(5, index);
    string_free_split (items);

    /* Invalid RGB color: color is ignored. */
    items = string_split ("38;2;0;256;0;1", ";", NULL, 0, 0, &num_items);
    index = 0;
    LONGS_EQUAL(-1, gui_color_ansi_parse_color (items, num_items, &index));
    LONGS_EQUAL(4, index);
    string_free_split (items);

    /* Invalid terminal color: color is ignored. */
    items = string_split ("38;5;300;1", ";", NULL, 0, 0, &num_items);
    index = 0;
    LONGS_EQUAL(-1, gui_color_ansi_parse_color (items, num_items, &index));
    LONGS_EQUAL(2, index);
    string_free_split (items);

    /* Incomplete colors: the remaining parameters are ignored. */
    items = string_split ("58;2;1;0", ";", NULL, 0, 0, &num_items);
    index = 0;
    LONGS_EQUAL(-1, gui_color_ansi_parse_color (items, num_items, &index));
    LONGS_EQUAL(3, index);
    string_free_split (items);
    items = string_split ("38;5", ";", NULL, 0, 0, &num_items);
    index = 0;
    LONGS_EQUAL(-1, gui_color_ansi_parse_color (items, num_items, &index));
    LONGS_EQUAL(1, index);
    string_free_split (items);
    items = string_split ("38", ";", NULL, 0, 0, &num_items);
    index = 0;
    LONGS_EQUAL(-1, gui_color_ansi_parse_color (items, num_items, &index));
    LONGS_EQUAL(0, index);
    string_free_split (items);

    /* Unknown type of color: the remaining parameters are ignored. */
    items = string_split ("38;3;1;2;3;1", ";", NULL, 0, 0, &num_items);
    index = 0;
    LONGS_EQUAL(-1, gui_color_ansi_parse_color (items, num_items, &index));
    LONGS_EQUAL(5, index);
    string_free_split (items);
    items = string_split ("38;4294967298;0;255;0", ";", NULL, 0, 0,
                          &num_items);
    index = 0;
    LONGS_EQUAL(-1, gui_color_ansi_parse_color (items, num_items, &index));
    LONGS_EQUAL(4, index);
    string_free_split (items);
}

/*
 * Test functions:
 *   gui_color_decode_ansi (invalid parameters)
 */

TEST(GuiColorAnsi, DecodeAnsiInvalid)
{
    char string[256], *decoded;

    /* Incomplete colors: remaining parameters are ignored. */
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[58;2;1;0m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[38;2;255m" "B", 1);
    snprintf (string, sizeof (string),
              "A" "%s" "B", gui_color_get_custom ("bold"));
    WEE_CHECK_DECODE_ANSI(string, "A" "\x1B[1;58;5m" "B", 1);
    WEE_CHECK_DECODE_ANSI(string, "A" "\x1B[1;48;3;1;2;3m" "B", 1);

    /* Invalid terminal color: ignored */
    WEE_CHECK_DECODE_ANSI(string, "A" "\x1B[38;5;300;1m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[48;5;300m" "B", 1);

    /* Numbers out of range: ignored */
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[4294967297m" "B", 1);
    WEE_CHECK_DECODE_ANSI("AB", "A" "\x1B[38;4294967298;0;255;0m" "B", 1);
}

/*
 * Test functions:
 *   gui_color_encode_ansi
 *   gui_color_get_pair_colors
 */

TEST(GuiColorAnsi, EncodeAnsi)
{
    char string[256], expected[256], *encoded;
    int pair, fg, bg, old_pairs_used_max, old_term_colors, old_direct_colors;
    int old_direct_indexed;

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
        "\x1B[24m" "\x1B[38;5;214m" "c"
        "\x1B[0m" "\x1B[4m" "\x1B[31m" "d"
        "\x1B[0m" "\x1B[34m" "e",
        string);

    /* save/restore: "-dim" (ANSI 22 removes bold too: it is set again) */
    snprintf (string, sizeof (string),
              "%s%s%s" "a" "%s" "%s" "b" "%s" "c",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"),
              gui_color_get_custom ("save"),
              gui_color_get_custom ("red"),
              gui_color_get_custom ("restore"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[1m" "\x1B[2m" "\x1B[22m" "\x1B[1m" "a"
        "\x1B[22m" "\x1B[31m" "b"
        "\x1B[0m" "\x1B[1m" "c",
        string);

    /* save/restore: bold and dim restored, then "-dim" keeps bold */
    snprintf (string, sizeof (string),
              "%s%s" "a" "%s" "%s" "b" "%s" "c" "%s" "d",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("save"),
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("restore"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[1m" "\x1B[2m" "a"
        "\x1B[0m" "b"
        "\x1B[0m" "\x1B[1m" "\x1B[2m" "c"
        "\x1B[22m" "\x1B[1m" "d",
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
        "\x1B[1m" "\x1B[3m" "\x1B[22m" "a"
        "\x1B[23m" "\x1B[38;5;214m" "\x1B[41m" "\x1B[7m" "b"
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

    /* save/restore: attributes restored are removed by a color */
    snprintf (string, sizeof (string),
              "%s%s" "a" "%s" "%s" "b" "%s" "c" "%s" "d",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("underline"),
              gui_color_get_custom ("save"),
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("restore"),
              gui_color_get_custom ("red"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[1m" "\x1B[4m" "a"
        "\x1B[0m" "b"
        "\x1B[0m" "\x1B[1m" "\x1B[4m" "c"
        "\x1B[22m" "\x1B[24m" "\x1B[31m" "d",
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
        "\x1B[22m" "\x1B[31m" "c"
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
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[1m" "bold" "\x1B[22m" "_end", string);

    /* Bold + dim, remove bold: dim is set again. */
    snprintf (string, sizeof (string),
              "test_" "%s%s" "bold_dim" "%s" "dim" "%s" "_end",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-bold"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_ENCODE_ANSI(
        "test_" "\x1B[1m" "\x1B[2m" "bold_dim" "\x1B[22m" "\x1B[2m" "dim"
        "\x1B[22m" "_end",
        string);

    /* Bold + dim, remove dim: bold is set again. */
    snprintf (string, sizeof (string),
              "test_" "%s%s" "bold_dim" "%s" "bold" "%s" "_end",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"),
              gui_color_get_custom ("-bold"));
    WEE_CHECK_ENCODE_ANSI(
        "test_" "\x1B[1m" "\x1B[2m" "bold_dim" "\x1B[22m" "\x1B[1m" "bold"
        "\x1B[22m" "_end",
        string);

    /* Bold, reset, dim, remove dim: bold is not set again. */
    snprintf (string, sizeof (string),
              "test_" "%s" "bold" "%s" "reset" "%s" "dim" "%s" "_end",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_ENCODE_ANSI(
        "test_" "\x1B[1m" "bold" "\x1B[0m" "reset" "\x1B[2m" "dim"
        "\x1B[22m" "_end",
        string);

    /* Bold in text color, dim, remove dim: bold is set again. */
    snprintf (string, sizeof (string),
              "test_" "%s" "bold_red" "%s" "dim" "%s" "_end",
              gui_color_get_custom ("*red"),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_ENCODE_ANSI(
        "test_" "\x1B[1m" "\x1B[31m" "bold_red" "\x1B[2m" "dim"
        "\x1B[22m" "\x1B[1m" "_end",
        string);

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
    config_file_option_set (config_color_chat_delimiters, "red", 1);
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[31m" "bar_delim", string);
    config_file_option_set (config_color_chat_delimiters, "*green", 1);
    WEE_CHECK_ENCODE_ANSI("test_" "\x1B[1m" "\x1B[32m" "bar_delim", string);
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

    /* WeeChat color with bold, dim, remove dim: bold is set again. */
    config_file_option_set (config_color_chat_host, "*green", 1);
    snprintf (string, sizeof (string),
              "test_" "%s" "bold_green" "%s" "dim" "%s" "_end",
              GUI_COLOR(GUI_COLOR_CHAT_HOST),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_ENCODE_ANSI(
        "test_\x1B[0m" "\x1B[1m" "\x1B[38;5;2m" "\x1B[49m" "bold_green"
        "\x1B[2m" "dim" "\x1B[22m" "\x1B[1m" "_end",
        string);
    config_file_option_reset (config_color_chat_host, 1);

    /*
     * WeeChat light color displayed with bold (terminal with less than 16
     * colors): light color, removing bold attribute keeps it.
     */
    config_file_option_set (config_look_color_basic_force_bold, "on", 1);
    config_file_option_set (config_color_chat_host, "lightred", 1);
    snprintf (string, sizeof (string),
              "test_" "%s" "light" "%s" "b" "%s" "_end",
              GUI_COLOR(GUI_COLOR_CHAT_HOST),
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("-bold"));
    WEE_CHECK_ENCODE_ANSI(
        "test_\x1B[0m" "\x1B[38;5;9m" "\x1B[49m" "light"
        "\x1B[1m" "b" "\x1B[22m" "_end",
        string);
    config_file_option_set (config_color_chat_host, "*lightred", 1);
    WEE_CHECK_ENCODE_ANSI(
        "test_\x1B[0m" "\x1B[1m" "\x1B[38;5;9m" "\x1B[49m" "light"
        "\x1B[1m" "b" "\x1B[22m" "_end",
        string);
    config_file_option_reset (config_color_chat_host, 1);
    config_file_option_reset (config_look_color_basic_force_bold, 1);

    /*
     * Color pair: colors of the pair (not the pair number), like on screen:
     * pair 0 is the default colors, a pair never used and any pair with
     * terminal colors is the terminal color N, no color for an invalid pair
     * or a pair used before a reset of pairs.
     */
    pair = gui_color_get_pair (3, 5);
    CHECK(pair > 0);
    LONGS_EQUAL(1, gui_color_get_pair_colors (pair, &fg, &bg));
    LONGS_EQUAL(3, fg);
    LONGS_EQUAL(5, bg);
    LONGS_EQUAL(1, gui_color_get_pair_colors (0, &fg, &bg));
    LONGS_EQUAL(-1, fg);
    LONGS_EQUAL(-1, bg);
    LONGS_EQUAL(-1, gui_color_get_pair_colors (-1, &fg, &bg));
    LONGS_EQUAL(-1, gui_color_get_pair_colors (32000, &fg, &bg));
    if ((gui_color_pairs_used_max < gui_color_num_pairs)
        && (gui_color_pairs_used_max + 1 < gui_color_term_colors))
    {
        /* Pair never used: pair number on default background. */
        LONGS_EQUAL(1, gui_color_get_pair_colors (gui_color_pairs_used_max + 1,
                                                  &fg, &bg));
        LONGS_EQUAL(gui_color_pairs_used_max + 1, fg);
        LONGS_EQUAL(-1, bg);
        /* Pair used before a reset of pairs: colors unknown. */
        old_pairs_used_max = gui_color_pairs_used_max;
        gui_color_pairs_used_max = gui_color_num_pairs;
        LONGS_EQUAL(0, gui_color_get_pair_colors (old_pairs_used_max + 1,
                                                  &fg, &bg));
        gui_color_pairs_used_max = old_pairs_used_max;
    }
    /* Pair never used, greater than the terminal colors: colors unknown. */
    old_term_colors = gui_color_term_colors;
    gui_color_term_colors = 16;
    old_pairs_used_max = gui_color_pairs_used_max;
    gui_color_pairs_used_max = 0;
    LONGS_EQUAL(0, gui_color_get_pair_colors (
                    (old_pairs_used_max < 20) ? 20 : old_pairs_used_max + 1,
                    &fg, &bg));
    gui_color_pairs_used_max = old_pairs_used_max;
    gui_color_term_colors = old_term_colors;
    /* Terminal without colors: colors unknown. */
    gui_color_term_has_colors = 0;
    LONGS_EQUAL(0, gui_color_get_pair_colors (pair, &fg, &bg));
    gui_color_term_has_colors = 1;
    snprintf (string, sizeof (string), "a" "\x19" "@%05d" "b", pair);
    WEE_CHECK_ENCODE_ANSI("a" "\x1B[38;5;3m" "\x1B[48;5;5m" "b", string);
    pair = gui_color_get_pair (-1, 2);
    snprintf (string, sizeof (string), "a" "\x19" "@%05d" "b", pair);
    WEE_CHECK_ENCODE_ANSI("a" "\x1B[39m" "\x1B[48;5;2m" "b", string);
    WEE_CHECK_ENCODE_ANSI("a" "\x1B[39m" "\x1B[49m" "b",
                          "a" "\x19" "@00000" "b");
    WEE_CHECK_ENCODE_ANSI("a" "b", "a" "\x19" "@32000" "b");
    gui_color_use_term_colors = 1;
    LONGS_EQUAL(1, gui_color_get_pair_colors (pair, &fg, &bg));
    LONGS_EQUAL(pair, fg);
    LONGS_EQUAL(-1, bg);
    snprintf (string, sizeof (string), "a" "\x19" "@%05d" "b", pair);
    snprintf (expected, sizeof (expected), "a" "\x1B[38;5;%dm" "\x1B[49m" "b",
              pair);
    WEE_CHECK_ENCODE_ANSI(expected, string);
    gui_color_use_term_colors = 0;

    /* Color pair with a RGB color (terminal with direct colors). */
    old_direct_colors = gui_color_term_direct_colors;
    gui_color_term_direct_colors = 1;
    pair = gui_color_get_pair (gui_color_rgb_to_number (0x123456), 5);
    CHECK(pair > 0);
    LONGS_EQUAL(1, gui_color_get_pair_colors (pair, &fg, &bg));
    LONGS_EQUAL(0x123456 | GUI_COLOR_PAIR_RGB_FLAG, fg);
    LONGS_EQUAL(5, bg);
    snprintf (string, sizeof (string), "a" "\x19" "@%05d" "b", pair);
    WEE_CHECK_ENCODE_ANSI("a" "\x1B[38;2;18;52;86m" "\x1B[48;5;5m" "b",
                          string);
    encoded = gui_color_encode_ansi_rgb (string, 0);
    snprintf (expected, sizeof (expected),
              "a" "\x1B[38;5;%dm" "\x1B[48;5;5m" "b",
              gui_color_convert_rgb_to_term_display (0x123456, 256));
    STRCMP_EQUAL(expected, encoded);
    free (encoded);
    /*
     * A palette color displayed as a RGB color (color 9 with 8 palette
     * colors) and this RGB color use the same pair: the RGB color is saved.
     */
    old_direct_indexed = gui_color_term_direct_indexed;
    gui_color_term_direct_indexed = 8;
    pair = gui_color_get_pair (gui_color_rgb_to_number (0x123456), 9);
    CHECK(pair > 0);
    LONGS_EQUAL(1, gui_color_get_pair_colors (pair, &fg, &bg));
    LONGS_EQUAL(0x123456 | GUI_COLOR_PAIR_RGB_FLAG, fg);
    LONGS_EQUAL(gui_color_term256[9] | GUI_COLOR_PAIR_RGB_FLAG, bg);
    LONGS_EQUAL(pair,
                gui_color_get_pair (
                    gui_color_rgb_to_number (0x123456),
                    gui_color_rgb_to_number (gui_color_term256[9])));
    LONGS_EQUAL(1, gui_color_get_pair_colors (pair, &fg, &bg));
    LONGS_EQUAL(gui_color_term256[9] | GUI_COLOR_PAIR_RGB_FLAG, bg);
    gui_color_term_direct_indexed = old_direct_indexed;
    gui_color_term_direct_colors = old_direct_colors;
    /* Pair used before a reset of pairs: colors unknown. */
    gui_color_reset_pairs ();
    LONGS_EQUAL(0, gui_color_get_pair_colors (pair, &fg, &bg));

    /*
     * Terminal with 88 colors: a color after the 16 basic colors is not the
     * same color in the 256-color palette, its RGB value is used.
     */
    old_term_colors = gui_color_term_colors;
    gui_color_term_colors = 88;
    pair = gui_color_get_pair (72, 5);
    CHECK(pair > 0);
    LONGS_EQUAL(1, gui_color_get_pair_colors (pair, &fg, &bg));
    LONGS_EQUAL(0xffcd00 | GUI_COLOR_PAIR_RGB_FLAG, fg);
    LONGS_EQUAL(5, bg);
    snprintf (string, sizeof (string), "a" "\x19" "@%05d" "b", pair);
    WEE_CHECK_ENCODE_ANSI("a" "\x1B[38;2;255;205;0m" "\x1B[48;5;5m" "b",
                          string);
    gui_color_reset_pairs ();
    gui_color_term_colors = old_term_colors;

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
        "\x1B[44m" "hello, \x1B[1m" "this is" "\x1B[22m \x1B[5m" "blink"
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
    /* text and background: ignored if the background is missing */
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x19" "*@00214~ :end");
    WEE_CHECK_ENCODE_ANSI("test_ab :end", "test_" "\x19" "@123ab :end");
    WEE_CHECK_ENCODE_ANSI("test_x :end", "test_" "\x19" "1x :end");
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x1A" " :end");
    WEE_CHECK_ENCODE_ANSI("test_ :end", "test_" "\x1B" " :end");

    /* RGB colors (incomplete: only the valid prefix is a color code) */
    WEE_CHECK_ENCODE_ANSI("test_#12ab :end", "test_" "\x19" "F@#12ab :end");
    WEE_CHECK_ENCODE_ANSI("test_#123456", "test_" "\x19" "@#123456");

    /* Invalid colors are ignored with their attributes, like on screen. */
    WEE_CHECK_ENCODE_ANSI("a" "-1b", "a" "\x19" "F-1" "b");
    WEE_CHECK_ENCODE_ANSI("a" "b", "a" "\x19" "F*99" "b");
    WEE_CHECK_ENCODE_ANSI("a" "-1b", "a" "\x19" "B-1" "b");
    /* Terminal color greater than 255: default color, like on screen. */
    WEE_CHECK_ENCODE_ANSI("\x1B[31m" "a" "\x1B[39m" "b",
                          "\x19" "F03" "a" "\x19" "F@00300" "b");
    WEE_CHECK_ENCODE_ANSI("\x1B[41m" "a" "\x1B[49m" "b",
                          "\x19" "B03" "a" "\x19" "B@00300" "b");
    WEE_CHECK_ENCODE_ANSI("\x1B[39m" "\x1B[49m" "a",
                          "\x19" "*@00300~@00300" "a");
    /*
     * Text and background: ignored with the attributes if one of them is
     * missing or invalid, like on screen.
     */
    snprintf (string, sizeof (string),
              "%s" "A" "\x19" "*09~-1" "B" "\x19" "*09" "C"
              "\x19" "*@abcde~05" "D" "\x19" "*09~ab" "E",
              gui_color_get_custom ("bold"));
    WEE_CHECK_ENCODE_ANSI("\x1B[1m" "A" "-1B" "C" "abcde~05D" "abE", string);
    WEE_CHECK_ENCODE_ANSI("a" "\x1B[34m" "\x1B[40m" "b",
                          "a" "\x19" "*09~01" "b");
    /* Truncated extended background: ignored with its valid prefix. */
    WEE_CHECK_ENCODE_ANSI("a" "b", "a" "\x19" "*01~@12b");
    WEE_CHECK_ENCODE_ANSI("a" "b", "a" "\x19" "B@12b");

    /* Invalid basic text color: only the background is set, like on screen. */
    snprintf (string, sizeof (string), "%s" "A" "\x19" "**99~01" "B",
              gui_color_get_custom ("bold"));
    WEE_CHECK_ENCODE_ANSI("\x1B[1m" "A" "\x1B[40m" "B", string);

    /* Text color of bar: attributes are removed, like on screen. */
    snprintf (string, sizeof (string), "%s" "A" "%c%c%c" "B",
              gui_color_get_custom ("bold"),
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR, GUI_COLOR_BAR_FG_CHAR);
    WEE_CHECK_ENCODE_ANSI("\x1B[1m" "A" "\x1B[22m" "\x1B[39m" "B", string);

    /* Invalid color pair: attributes are kept. */
    snprintf (string, sizeof (string),
              "%s" "a" "\x19" "@" "b", gui_color_get_custom ("bold"));
    WEE_CHECK_ENCODE_ANSI("\x1B[1m" "a" "b", string);
    snprintf (string, sizeof (string),
              "%s" "a" "\x19" "@32000" "b", gui_color_get_custom ("bold"));
    WEE_CHECK_ENCODE_ANSI("\x1B[1m" "a" "b", string);

    /* Color pair 0: attributes are removed, default colors. */
    snprintf (string, sizeof (string),
              "%s" "a" "\x19" "@00000" "b", gui_color_get_custom ("bold"));
    WEE_CHECK_ENCODE_ANSI("\x1B[1m" "a" "\x1B[22m" "\x1B[39m" "\x1B[49m" "b",
                          string);

    /* RGB colors */
    snprintf (string, sizeof (string),
              "test_%sfg%sbg%sfg_bg_end",
              "\x19" "F@*#ff8800",
              "\x19" "B@#000080",
              "\x19" "*@#ff8800~@#000080");
    WEE_CHECK_ENCODE_ANSI("test_"
                          "\x1B[1m" "\x1B[38;2;255;136;0m" "fg"
                          "\x1B[48;2;0;0;128m" "bg"
                          "\x1B[22m"
                          "\x1B[38;2;255;136;0m" "\x1B[48;2;0;0;128m"
                          "fg_bg_end",
                          string);

    /* RGB colors replaced by colors of the 256-color palette */
    snprintf (expected, sizeof (expected),
              "test_" "\x1B[1m" "\x1B[38;5;%dm" "fg" "\x1B[48;5;%dm" "bg"
              "\x1B[22m" "\x1B[38;5;%dm" "\x1B[48;5;%dm" "fg_bg_end",
              gui_color_convert_rgb_to_term_display (0xff8800, 256),
              gui_color_convert_rgb_to_term_display (0x000080, 256),
              gui_color_convert_rgb_to_term_display (0xff8800, 256),
              gui_color_convert_rgb_to_term_display (0x000080, 256));
    encoded = gui_color_encode_ansi_rgb (string, 0);
    STRCMP_EQUAL(expected, encoded);
    free (encoded);
    encoded = hook_modifier_exec (NULL, "color_encode_ansi", "256", string);
    STRCMP_EQUAL(expected, encoded);
    free (encoded);
    encoded = hook_modifier_exec (NULL, "color_encode_ansi", NULL, string);
    CHECK(strstr (encoded, "\x1B[38;2;255;136;0m"));
    free (encoded);

    /* RGB colors: save/restore */
    snprintf (string, sizeof (string),
              "%s" "a" "%s" "%s" "b" "%s" "c",
              "\x19" "*@#ff8800~@#000080",
              gui_color_get_custom ("save"),
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("restore"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[38;2;255;136;0m" "\x1B[48;2;0;0;128m" "a"
        "\x1B[0m" "b"
        "\x1B[0m" "\x1B[38;2;255;136;0m" "\x1B[48;2;0;0;128m" "c",
        string);

    /* option color and bar delimiter with RGB colors */
    config_file_option_set (config_color_chat_nick_self, "#ff8800", 1);
    config_file_option_set (config_color_chat_delimiters, "#00ff80", 1);
    snprintf (string, sizeof (string), "%s" "nick" "%c%c%c" "delim",
              GUI_COLOR(GUI_COLOR_CHAT_NICK_SELF),
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR, GUI_COLOR_BAR_DELIM_CHAR);
    encoded = gui_color_encode_ansi (string);
    CHECK(strstr (encoded, "\x1B[38;2;255;136;0m"));
    CHECK(strstr (encoded, "\x1B[38;2;0;255;128m" "delim"));
    CHECK(!strstr (encoded, ";5;1000"));
    free (encoded);
    encoded = gui_color_encode_ansi_rgb (string, 0);
    snprintf (expected, sizeof (expected), "\x1B[38;5;%dm",
              gui_color_convert_rgb_to_term_display (0xff8800, 256));
    CHECK(strstr (encoded, expected));
    snprintf (expected, sizeof (expected), "\x1B[38;5;%dm" "delim",
              gui_color_convert_rgb_to_term_display (0x00ff80, 256));
    CHECK(strstr (encoded, expected));
    CHECK(!strstr (encoded, ";2;"));
    free (encoded);
    config_file_option_reset (config_color_chat_nick_self, 1);
    config_file_option_reset (config_color_chat_delimiters, 1);

    /*
     * Text color without "keep attributes": bold is removed (like on screen),
     * so it is not enabled again after the end of dim
     */
    snprintf (string, sizeof (string),
              "%s" "A" "%s" "B" "%s" "C" "%s" "D",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("red"),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[1m" "A" "\x1B[22m\x1B[31m" "B" "\x1B[2m" "C" "\x1B[22m" "D",
        string);

    /* Text color without "keep attributes": all attributes are removed. */
    snprintf (string, sizeof (string),
              "%s%s%s%s" "a1" "%s" "b2",
              gui_color_get_custom ("italic"),
              gui_color_get_custom ("underline"),
              gui_color_get_custom ("blink"),
              gui_color_get_custom ("!brown"),
              gui_color_get_custom ("/cyan"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[3m\x1B[4m\x1B[5m" "\x1B[23m\x1B[24m\x1B[25m\x1B[7m\x1B[33m"
        "a1" "\x1B[27m\x1B[3m\x1B[36m" "b2",
        string);
    snprintf (string, sizeof (string),
              "%s" "a1" "%s" "b2",
              gui_color_get_custom ("!brown"),
              gui_color_get_custom ("|/cyan"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[7m\x1B[33m" "a1" "\x1B[3m\x1B[36m" "b2",
        string);

    /* Text color with "keep attributes": bold is enabled again. */
    snprintf (string, sizeof (string),
              "%s" "A" "%s" "B" "%s" "C" "%s" "D",
              gui_color_get_custom ("bold"),
              gui_color_get_custom ("|red"),
              gui_color_get_custom ("dim"),
              gui_color_get_custom ("-dim"));
    WEE_CHECK_ENCODE_ANSI(
        "\x1B[1m" "A" "\x1B[31m" "B" "\x1B[2m" "C" "\x1B[22m\x1B[1m" "D",
        string);
}
