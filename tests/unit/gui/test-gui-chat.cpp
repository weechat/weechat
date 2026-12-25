/*
 * SPDX-FileCopyrightText: 2022-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of WeeChat, the extensible chat client.
 *
 * WeeChat is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * WeeChat is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with WeeChat.  If not, see <https://www.gnu.org/licenses/>.
 */

/* Test chat functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <limits.h>
#include <string.h>
#include <time.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-filter.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"

extern char *gui_chat_pipe_build_message (struct t_gui_line *line);
}

#define WEE_GET_WORD_INFO(__result_word_start_offset,                   \
                          __result_word_end_offset,                     \
                          __result_word_length_with_spaces,             \
                          __result_word_length, __string)               \
    word_start_offset = -2;                                             \
    word_end_offset = -2;                                               \
    word_length_with_spaces = -2;                                       \
    word_length = -2;                                                   \
    gui_chat_get_word_info (gui_windows, __string,                      \
                            &word_start_offset, &word_end_offset,       \
                            &word_length_with_spaces, &word_length);    \
    LONGS_EQUAL(__result_word_start_offset, word_start_offset);         \
    LONGS_EQUAL(__result_word_end_offset, word_end_offset);             \
    LONGS_EQUAL(__result_word_length_with_spaces,                       \
                word_length_with_spaces);                               \
    LONGS_EQUAL(__result_word_length, word_length);

TEST_GROUP(GuiChat)
{
};

/*
 * Test functions:
 *   gui_chat_init
 */

TEST(GuiChat, Init)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_prefix_build
 */

TEST(GuiChat, PrefixBuild)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_strlen
 */

TEST(GuiChat, Strlen)
{
    char string[128];

    LONGS_EQUAL(0, gui_chat_strlen (NULL));
    LONGS_EQUAL(0, gui_chat_strlen (""));

    /* soft hyphen */
    LONGS_EQUAL(1, gui_chat_strlen ("\u00ad"));

    /* zero width space */
    LONGS_EQUAL(1, gui_chat_strlen ("\u200b"));

    /* next line (non printable char */
    LONGS_EQUAL(1, gui_chat_strlen ("\u0085"));

    LONGS_EQUAL(3, gui_chat_strlen ("abc"));
    LONGS_EQUAL(4, gui_chat_strlen ("no\xc3\xabl"));
    LONGS_EQUAL(1, gui_chat_strlen ("\xe2\xbb\xa9"));

    /* "é" + color + "à" */
    snprintf (string, sizeof (string),
              "é%sà", gui_color_get_custom ("red"));
    LONGS_EQUAL(2, gui_chat_strlen (string));

    /* "a" + soft hyphen + color + zero width space + "b" */
    snprintf (string, sizeof (string),
              "a" "\u00ad" "%s" "\u200b" "b", gui_color_get_custom ("red"));
    LONGS_EQUAL(4, gui_chat_strlen (string));
}

/*
 * Test functions:
 *   gui_chat_strlen_screen
 */

TEST(GuiChat, StrlenScreen)
{
    char string[128];

    LONGS_EQUAL(0, gui_chat_strlen_screen (NULL));
    LONGS_EQUAL(0, gui_chat_strlen_screen (""));

    /* soft hyphen */
    LONGS_EQUAL(0, gui_chat_strlen_screen ("\u00ad"));

    /* zero width space */
    LONGS_EQUAL(0, gui_chat_strlen_screen ("\u200b"));

    /* next line (non printable char) */
    LONGS_EQUAL(0, gui_chat_strlen_screen ("\u0085"));

    LONGS_EQUAL(3, gui_chat_strlen_screen ("abc"));
    LONGS_EQUAL(4, gui_chat_strlen_screen ("no\xc3\xabl"));
    LONGS_EQUAL(2, gui_chat_strlen_screen ("\xe2\xbb\xa9"));

    /* "é" + color + "à" */
    snprintf (string, sizeof (string),
              "é%sà", gui_color_get_custom ("red"));
    LONGS_EQUAL(2, gui_chat_strlen_screen (string));

    /* "a" + soft hyphen + color + zero width space + "b" */
    snprintf (string, sizeof (string),
              "a" "\u00ad" "%s" "\u200b" "b", gui_color_get_custom ("red"));
    LONGS_EQUAL(2, gui_chat_strlen_screen (string));
}

/*
 * Test functions:
 *   gui_chat_string_add_offset
 */

TEST(GuiChat, StringAddOffset)
{
    const char *str_empty = "";
    const char *str_noel = "no\xc3\xabl";
    const char *str_other = "A\xe2\xbb\xa9Z";
    const char *str_soft_hyphen = "A" "\u00ad" "Z";
    const char *str_zero_width_space = "A" "\u200b" "Z";

    STRCMP_EQUAL(NULL, gui_chat_string_add_offset (NULL, -1));
    STRCMP_EQUAL(NULL, gui_chat_string_add_offset (NULL, 0));
    STRCMP_EQUAL(NULL, gui_chat_string_add_offset (NULL, 1));

    STRCMP_EQUAL(str_empty, gui_chat_string_add_offset (str_empty, -1));
    STRCMP_EQUAL(str_empty, gui_chat_string_add_offset (str_empty, 0));
    STRCMP_EQUAL(str_empty, gui_chat_string_add_offset (str_empty, 1));

    STRCMP_EQUAL(str_noel, gui_chat_string_add_offset (str_noel, -1));
    STRCMP_EQUAL(str_noel, gui_chat_string_add_offset (str_noel, 0));
    STRCMP_EQUAL(str_noel + 1, gui_chat_string_add_offset (str_noel, 1));
    STRCMP_EQUAL(str_noel + 2, gui_chat_string_add_offset (str_noel, 2));
    STRCMP_EQUAL(str_noel + 4, gui_chat_string_add_offset (str_noel, 3));
    STRCMP_EQUAL(str_noel + 5, gui_chat_string_add_offset (str_noel, 4));
    STRCMP_EQUAL(str_noel + 5, gui_chat_string_add_offset (str_noel, 5));

    STRCMP_EQUAL(str_other, gui_chat_string_add_offset (str_other, -1));
    STRCMP_EQUAL(str_other, gui_chat_string_add_offset (str_other, 0));
    STRCMP_EQUAL(str_other + 1, gui_chat_string_add_offset (str_other, 1));
    STRCMP_EQUAL(str_other + 4, gui_chat_string_add_offset (str_other, 2));
    STRCMP_EQUAL(str_other + 5, gui_chat_string_add_offset (str_other, 3));
    STRCMP_EQUAL(str_other + 5, gui_chat_string_add_offset (str_other, 4));
    STRCMP_EQUAL(str_other + 5, gui_chat_string_add_offset (str_other, 5));

    STRCMP_EQUAL(str_soft_hyphen, gui_chat_string_add_offset (str_soft_hyphen, -1));
    STRCMP_EQUAL(str_soft_hyphen, gui_chat_string_add_offset (str_soft_hyphen, 0));
    STRCMP_EQUAL(str_soft_hyphen + 1, gui_chat_string_add_offset (str_soft_hyphen, 1));
    STRCMP_EQUAL(str_soft_hyphen + 3, gui_chat_string_add_offset (str_soft_hyphen, 2));
    STRCMP_EQUAL(str_soft_hyphen + 4, gui_chat_string_add_offset (str_soft_hyphen, 3));
    STRCMP_EQUAL(str_soft_hyphen + 4, gui_chat_string_add_offset (str_soft_hyphen, 4));

    STRCMP_EQUAL(str_zero_width_space, gui_chat_string_add_offset (str_zero_width_space, -1));
    STRCMP_EQUAL(str_zero_width_space, gui_chat_string_add_offset (str_zero_width_space, 0));
    STRCMP_EQUAL(str_zero_width_space + 1, gui_chat_string_add_offset (str_zero_width_space, 1));
    STRCMP_EQUAL(str_zero_width_space + 4, gui_chat_string_add_offset (str_zero_width_space, 2));
    STRCMP_EQUAL(str_zero_width_space + 5, gui_chat_string_add_offset (str_zero_width_space, 3));
    STRCMP_EQUAL(str_zero_width_space + 5, gui_chat_string_add_offset (str_zero_width_space, 4));
}

/*
 * Test functions:
 *   gui_chat_string_add_offset_screen
 */

TEST(GuiChat, StringAddOffsetScreen)
{
    const char *str_empty = "";
    const char *str_noel = "no\xc3\xabl";
    const char *str_other = "A\xe2\xbb\xa9Z";
    const char *str_soft_hyphen = "A" "\u00ad" "Z";
    const char *str_zero_width_space = "A" "\u200b" "Z";

    STRCMP_EQUAL(NULL, gui_chat_string_add_offset_screen (NULL, -1));
    STRCMP_EQUAL(NULL, gui_chat_string_add_offset_screen (NULL, 0));
    STRCMP_EQUAL(NULL, gui_chat_string_add_offset_screen (NULL, 1));

    STRCMP_EQUAL(str_empty, gui_chat_string_add_offset_screen (str_empty, -1));
    STRCMP_EQUAL(str_empty, gui_chat_string_add_offset_screen (str_empty, 0));
    STRCMP_EQUAL(str_empty, gui_chat_string_add_offset_screen (str_empty, 1));

    STRCMP_EQUAL(str_noel, gui_chat_string_add_offset_screen (str_noel, -1));
    STRCMP_EQUAL(str_noel, gui_chat_string_add_offset_screen (str_noel, 0));
    STRCMP_EQUAL(str_noel + 1, gui_chat_string_add_offset_screen (str_noel, 1));
    STRCMP_EQUAL(str_noel + 2, gui_chat_string_add_offset_screen (str_noel, 2));
    STRCMP_EQUAL(str_noel + 4, gui_chat_string_add_offset_screen (str_noel, 3));
    STRCMP_EQUAL(str_noel + 5, gui_chat_string_add_offset_screen (str_noel, 4));
    STRCMP_EQUAL(str_noel + 5, gui_chat_string_add_offset_screen (str_noel, 5));

    STRCMP_EQUAL(str_other, gui_chat_string_add_offset_screen (str_other, -1));
    STRCMP_EQUAL(str_other, gui_chat_string_add_offset_screen (str_other, 0));
    STRCMP_EQUAL(str_other + 1, gui_chat_string_add_offset_screen (str_other, 1));
    STRCMP_EQUAL(str_other + 1, gui_chat_string_add_offset_screen (str_other, 2));
    STRCMP_EQUAL(str_other + 4, gui_chat_string_add_offset_screen (str_other, 3));
    STRCMP_EQUAL(str_other + 5, gui_chat_string_add_offset_screen (str_other, 4));
    STRCMP_EQUAL(str_other + 5, gui_chat_string_add_offset_screen (str_other, 5));

    STRCMP_EQUAL(str_soft_hyphen, gui_chat_string_add_offset_screen (str_soft_hyphen, -1));
    STRCMP_EQUAL(str_soft_hyphen, gui_chat_string_add_offset_screen (str_soft_hyphen, 0));
    STRCMP_EQUAL(str_soft_hyphen + 3, gui_chat_string_add_offset_screen (str_soft_hyphen, 1));
    STRCMP_EQUAL(str_soft_hyphen + 4, gui_chat_string_add_offset_screen (str_soft_hyphen, 2));
    STRCMP_EQUAL(str_soft_hyphen + 4, gui_chat_string_add_offset_screen (str_soft_hyphen, 3));

    STRCMP_EQUAL(str_zero_width_space, gui_chat_string_add_offset_screen (str_zero_width_space, -1));
    STRCMP_EQUAL(str_zero_width_space, gui_chat_string_add_offset_screen (str_zero_width_space, 0));
    STRCMP_EQUAL(str_zero_width_space + 4, gui_chat_string_add_offset_screen (str_zero_width_space, 1));
    STRCMP_EQUAL(str_zero_width_space + 5, gui_chat_string_add_offset_screen (str_zero_width_space, 2));
    STRCMP_EQUAL(str_zero_width_space + 5, gui_chat_string_add_offset_screen (str_zero_width_space, 3));
}

/*
 * Test functions:
 *   gui_chat_string_real_pos
 */

TEST(GuiChat, StringRealPos)
{
    LONGS_EQUAL(0, gui_chat_string_real_pos (NULL, -1, 0));
    LONGS_EQUAL(0, gui_chat_string_real_pos (NULL, 0, 0));
    LONGS_EQUAL(0, gui_chat_string_real_pos (NULL, 1, 0));

    LONGS_EQUAL(0, gui_chat_string_real_pos ("", -1, 0));
    LONGS_EQUAL(0, gui_chat_string_real_pos ("", 0, 0));
    LONGS_EQUAL(0, gui_chat_string_real_pos ("", 1, 0));

    LONGS_EQUAL(0, gui_chat_string_real_pos ("abc", 0, 0));
    LONGS_EQUAL(1, gui_chat_string_real_pos ("abc", 1, 0));
    LONGS_EQUAL(2, gui_chat_string_real_pos ("abc", 2, 0));

    LONGS_EQUAL(0, gui_chat_string_real_pos ("no\xc3\xabl", 0, 0));
    LONGS_EQUAL(1, gui_chat_string_real_pos ("no\xc3\xabl", 1, 0));
    LONGS_EQUAL(2, gui_chat_string_real_pos ("no\xc3\xabl", 2, 0));

    LONGS_EQUAL(0, gui_chat_string_real_pos ("\xe2\xbb\xa9", 0, 0));
    LONGS_EQUAL(3, gui_chat_string_real_pos ("\xe2\xbb\xa9", 1, 0));
    LONGS_EQUAL(3, gui_chat_string_real_pos ("\xe2\xbb\xa9", 2, 0));

    LONGS_EQUAL(0, gui_chat_string_real_pos ("\xe2\xbb\xa9", 0, 1));
    LONGS_EQUAL(0, gui_chat_string_real_pos ("\xe2\xbb\xa9", 1, 1));
    LONGS_EQUAL(3, gui_chat_string_real_pos ("\xe2\xbb\xa9", 2, 1));

    /* soft hyphen */
    LONGS_EQUAL(0, gui_chat_string_real_pos ("A" "\u00ad" "Z", 0, 0));
    LONGS_EQUAL(3, gui_chat_string_real_pos ("A" "\u00ad" "Z", 1, 0));
    LONGS_EQUAL(4, gui_chat_string_real_pos ("A" "\u00ad" "Z", 2, 0));

    /* zero width space */
    LONGS_EQUAL(0, gui_chat_string_real_pos ("A" "\u200b" "Z", 0, 1));
    LONGS_EQUAL(4, gui_chat_string_real_pos ("A" "\u200b" "Z", 1, 1));
    LONGS_EQUAL(5, gui_chat_string_real_pos ("A" "\u200b" "Z", 2, 1));
}

/*
 * Test functions:
 *   gui_chat_string_pos
 */

TEST(GuiChat, StringPos)
{
    LONGS_EQUAL(0, gui_chat_string_pos (NULL, -1));
    LONGS_EQUAL(0, gui_chat_string_pos (NULL, 0));
    LONGS_EQUAL(0, gui_chat_string_pos (NULL, 1));

    LONGS_EQUAL(0, gui_chat_string_pos ("", -1));
    LONGS_EQUAL(0, gui_chat_string_pos ("", 0));
    LONGS_EQUAL(0, gui_chat_string_pos ("", 1));

    LONGS_EQUAL(0, gui_chat_string_pos ("abc", 0));
    LONGS_EQUAL(1, gui_chat_string_pos ("abc", 1));
    LONGS_EQUAL(2, gui_chat_string_pos ("abc", 2));

    LONGS_EQUAL(0, gui_chat_string_pos ("no\xc3\xabl", 0));
    LONGS_EQUAL(1, gui_chat_string_pos ("no\xc3\xabl", 1));
    LONGS_EQUAL(2, gui_chat_string_pos ("no\xc3\xabl", 2));

    LONGS_EQUAL(0, gui_chat_string_pos ("\xe2\xbb\xa9", 0));
    LONGS_EQUAL(1, gui_chat_string_pos ("\xe2\xbb\xa9", 1));
    LONGS_EQUAL(1, gui_chat_string_pos ("\xe2\xbb\xa9", 2));

    /* soft hyphen */
    LONGS_EQUAL(0, gui_chat_string_pos ("A" "\u00ad" "Z", 0));
    LONGS_EQUAL(1, gui_chat_string_pos ("A" "\u00ad" "Z", 1));
    LONGS_EQUAL(2, gui_chat_string_pos ("A" "\u00ad" "Z", 2));

    /* zero width space */
    LONGS_EQUAL(0, gui_chat_string_pos ("A" "\u200b" "Z", 0));
    LONGS_EQUAL(1, gui_chat_string_pos ("A" "\u200b" "Z", 1));
    LONGS_EQUAL(2, gui_chat_string_pos ("A" "\u200b" "Z", 2));
}

/*
 * Test functions:
 *   gui_chat_get_word_info
 */

TEST(GuiChat, GetWordInfo)
{
    int word_start_offset, word_end_offset, word_length_with_spaces;
    int word_length;
    char string[32];

    WEE_GET_WORD_INFO (0, 0, 0, -1, NULL);
    WEE_GET_WORD_INFO (0, 0, 0, -1, "");
    WEE_GET_WORD_INFO (0, 1, 1, 1, "a");
    WEE_GET_WORD_INFO (0, 3, 3, 3, "abc");
    WEE_GET_WORD_INFO (2, 5, 5, 3, "  abc");
    WEE_GET_WORD_INFO (2, 5, 5, 3, "  abc  ");
    WEE_GET_WORD_INFO (0, 5, 5, 5, "first second");
    WEE_GET_WORD_INFO (1, 6, 6, 5, " first second");

    WEE_GET_WORD_INFO (0, 0, 0, 0, "\nabc");
    WEE_GET_WORD_INFO (0, 1, 1, 0, " \nabc");
    WEE_GET_WORD_INFO (0, 2, 2, 0, "  \nabc");
    WEE_GET_WORD_INFO (0, 5, 5, 5, "first\nsecond");

    snprintf (string, sizeof (string), "%c%c01abc", GUI_COLOR_COLOR_CHAR, GUI_COLOR_FG_CHAR);
    WEE_GET_WORD_INFO (4, 7, 3, 3, string);
    snprintf (string, sizeof (string), "abc%c%c01", GUI_COLOR_COLOR_CHAR, GUI_COLOR_FG_CHAR);
    WEE_GET_WORD_INFO (0, 7, 3, 3, string);
    snprintf (string, sizeof (string), " %c%c01 abc", GUI_COLOR_COLOR_CHAR, GUI_COLOR_FG_CHAR);
    WEE_GET_WORD_INFO (6, 9, 5, 3, string);

    snprintf (string, sizeof (string), "\n%c%c01abc", GUI_COLOR_COLOR_CHAR, GUI_COLOR_FG_CHAR);
    WEE_GET_WORD_INFO (0, 0, 0, 0, string);
    snprintf (string, sizeof (string), "%c%c01\nabc", GUI_COLOR_COLOR_CHAR, GUI_COLOR_FG_CHAR);
    WEE_GET_WORD_INFO (0, 4, 0, 0, string);
    snprintf (string, sizeof (string), " %c%c01 \nabc", GUI_COLOR_COLOR_CHAR, GUI_COLOR_FG_CHAR);
    WEE_GET_WORD_INFO (0, 6, 2, 0, string);
}

/*
 * Test functions:
 *   gui_chat_get_time_string
 */

TEST(GuiChat, GetTimeString)
{
    char *str, format_alt[128];
    int i;

    /* empty format => NULL */
    config_file_option_set (config_look_buffer_time_format, "", 1);
    POINTERS_EQUAL(NULL, gui_chat_get_time_string (1645288340, 0, 0));

    /* date == 0 => NULL */
    config_file_option_set (config_look_buffer_time_format, "%H:%M:%S", 1);
    POINTERS_EQUAL(NULL, gui_chat_get_time_string (0, 0, 0));

    str = gui_chat_get_time_string (1645288340, 0, 0);
    CHECK(str != NULL);
    free (str);

    /*
     * a format alternating digits and non-digits makes the color switch on
     * every char, so each char emits a color code (3 bytes) plus itself; with
     * a near-full text_time buffer this overflows an undersized text_time2
     */
    for (i = 0; i < 126; i++)
        format_alt[i] = (i % 2 == 0) ? '1' : 'a';
    format_alt[126] = '\0';
    config_file_option_set (config_look_buffer_time_format, format_alt, 1);
    str = gui_chat_get_time_string (1645288340, 0, 0);
    CHECK(str != NULL);
    free (str);

    config_file_option_reset (config_look_buffer_time_format, 1);
}

/*
 * Test functions:
 *   gui_chat_get_time_length
 */

TEST(GuiChat, GetTimeLength)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_change_time_format
 */

TEST(GuiChat, ChangeTimeFormat)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_buffer_valid
 */

TEST(GuiChat, BufferValid)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_pipe_build_message
 */

TEST(GuiChat, PipeBuildMessage)
{
    struct t_gui_line *line;
    char *str;

    WEE_TEST_STR(NULL, gui_chat_pipe_build_message (NULL));

    line = gui_line_new (gui_buffers, -1, 0, 0, 0, 0, NULL, NULL, NULL, -1, NULL);
    WEE_TEST_STR("", gui_chat_pipe_build_message (line));
    gui_line_free_data (line);
    free (line);

    line = gui_line_new (gui_buffers, -1, 0, 0, 0, 0, NULL, "nick", NULL, -1, NULL);
    WEE_TEST_STR("nick", gui_chat_pipe_build_message (line));
    gui_line_free_data (line);
    free (line);

    line = gui_line_new (gui_buffers, -1, 0, 0, 0, 0, NULL, NULL, "the message", -1, NULL);
    WEE_TEST_STR("the message", gui_chat_pipe_build_message (line));
    gui_line_free_data (line);
    free (line);

    line = gui_line_new (gui_buffers, -1, 0, 0, 0, 0, NULL, "prefix", "", -1, NULL);
    WEE_TEST_STR("prefix", gui_chat_pipe_build_message (line));
    gui_line_free_data (line);
    free (line);

    line = gui_line_new (gui_buffers, -1, 0, 0, 0, 0, NULL, "", "the message", -1, NULL);
    WEE_TEST_STR("the message", gui_chat_pipe_build_message (line));
    gui_line_free_data (line);
    free (line);

    line = gui_line_new (gui_buffers, -1, 0, 0, 0, 0, NULL, "prefix", "the message", -1, NULL);
    WEE_TEST_STR("prefix the message", gui_chat_pipe_build_message (line));
    gui_line_free_data (line);
    free (line);
}

/*
 * Test functions:
 *   gui_chat_pipe_send_buffer_input
 */

TEST(GuiChat, PipeSendBufferInput)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_pipe_handle_line
 */

TEST(GuiChat, PipeHandleLine)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_pipe_end
 */

TEST(GuiChat, PipeEnd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_add_line_waiting_buffer
 */

TEST(GuiChat, AddLineWaitingBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_print_lines_waiting_buffer
 */

TEST(GuiChat, PrintLinesWaitingBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_printf_datetime_tags_internal
 *   gui_chat_printf_datetime_tags
 */

TEST(GuiChat, PrintDatetimeTags)
{
    struct t_gui_line *ptr_last_line;
    struct t_gui_line_data *ptr_data;

    /* invalid buffer */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags ((struct t_gui_buffer *)0x1, 0, 0, NULL, "test");
    POINTERS_EQUAL(ptr_last_line, gui_buffers->own_lines->last_line);

    /* NULL message */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags (gui_buffers, 0, 0, NULL, NULL);
    POINTERS_EQUAL(ptr_last_line, gui_buffers->own_lines->last_line);

    /* empty message */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags (gui_buffers, 0, 0, NULL, "");
    CHECK(ptr_last_line != gui_buffers->own_lines->last_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(gui_buffers, ptr_data->buffer);
    LONGS_EQUAL(-1, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    CHECK(ptr_data->str_time && ptr_data->str_time[0]);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(0, ptr_data->refresh_needed);
    STRCMP_EQUAL("", ptr_data->prefix);
    LONGS_EQUAL(0, ptr_data->prefix_length);
    STRCMP_EQUAL("", ptr_data->message);

    /* message (no prefix) */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags (gui_buffers, 0, 0, NULL, "this is a test");
    CHECK(ptr_last_line != gui_buffers->own_lines->last_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(gui_buffers, ptr_data->buffer);
    LONGS_EQUAL(-1, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    CHECK(ptr_data->str_time && ptr_data->str_time[0]);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(0, ptr_data->refresh_needed);
    STRCMP_EQUAL("", ptr_data->prefix);
    LONGS_EQUAL(0, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test", ptr_data->message);

    /* message with prefix */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags (gui_buffers, 0, 0, NULL, "nick\tthis is a test");
    CHECK(ptr_last_line != gui_buffers->own_lines->last_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(gui_buffers, ptr_data->buffer);
    LONGS_EQUAL(-1, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    CHECK(ptr_data->str_time && ptr_data->str_time[0]);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(0, ptr_data->refresh_needed);
    STRCMP_EQUAL("nick", ptr_data->prefix);
    LONGS_EQUAL(4, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test", ptr_data->message);

    /* message with prefix */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags (gui_buffers, 0, 0, NULL, "nick\tthis is a test");
    CHECK(ptr_last_line != gui_buffers->own_lines->last_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(gui_buffers, ptr_data->buffer);
    LONGS_EQUAL(-1, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    CHECK(ptr_data->str_time && ptr_data->str_time[0]);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(0, ptr_data->refresh_needed);
    STRCMP_EQUAL("nick", ptr_data->prefix);
    LONGS_EQUAL(4, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test", ptr_data->message);

    /* message with ignored prefix (space + tab) */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags (gui_buffers, 0, 0, NULL, " \tthis is a test");
    CHECK(ptr_last_line != gui_buffers->own_lines->last_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(gui_buffers, ptr_data->buffer);
    LONGS_EQUAL(-1, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    CHECK(ptr_data->str_time && ptr_data->str_time[0]);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(0, ptr_data->refresh_needed);
    STRCMP_EQUAL("", ptr_data->prefix);
    LONGS_EQUAL(0, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test", ptr_data->message);

    /* message with no time displayed (two tabs) */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags (gui_buffers, 0, 0, NULL, "\t\tthis is a test");
    CHECK(ptr_last_line != gui_buffers->own_lines->last_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(gui_buffers, ptr_data->buffer);
    LONGS_EQUAL(-1, ptr_data->y);
    LONGS_EQUAL(0, ptr_data->date);
    LONGS_EQUAL(0, ptr_data->date_usec);
    CHECK(ptr_data->date_printed > 0);
    CHECK((ptr_data->date_usec_printed >= 0) && (ptr_data->date_usec_printed <= 999999));
    STRCMP_EQUAL(NULL, ptr_data->str_time);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(0, ptr_data->refresh_needed);
    STRCMP_EQUAL(NULL, ptr_data->prefix);
    LONGS_EQUAL(0, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test", ptr_data->message);

    /* message with past date */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags (gui_buffers, 946681200, 123456, NULL,
                                   "nick\tthis is a test");
    CHECK(ptr_last_line != gui_buffers->own_lines->last_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(gui_buffers, ptr_data->buffer);
    LONGS_EQUAL(-1, ptr_data->y);
    LONGS_EQUAL(946681200, ptr_data->date);
    LONGS_EQUAL(123456, ptr_data->date_usec);
    CHECK(ptr_data->date < ptr_data->date_printed);
    CHECK(ptr_data->str_time && ptr_data->str_time[0]);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(0, ptr_data->refresh_needed);
    STRCMP_EQUAL("nick", ptr_data->prefix);
    LONGS_EQUAL(4, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test", ptr_data->message);

    /* message with empty tags */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags (gui_buffers, 0, 0, "",
                                   "nick\tthis is a test");
    CHECK(ptr_last_line != gui_buffers->own_lines->last_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(gui_buffers, ptr_data->buffer);
    LONGS_EQUAL(-1, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    CHECK(ptr_data->str_time && ptr_data->str_time[0]);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(0, ptr_data->refresh_needed);
    STRCMP_EQUAL("nick", ptr_data->prefix);
    LONGS_EQUAL(4, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test", ptr_data->message);

    /* message with 3 tags */
    ptr_last_line = gui_buffers->own_lines->last_line;
    gui_chat_printf_datetime_tags (gui_buffers, 0, 0, "tag1,tag2,tag3",
                                   "nick\tthis is a test");
    CHECK(ptr_last_line != gui_buffers->own_lines->last_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(gui_buffers, ptr_data->buffer);
    LONGS_EQUAL(-1, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    CHECK(ptr_data->str_time && ptr_data->str_time[0]);
    LONGS_EQUAL(3, ptr_data->tags_count);
    CHECK(ptr_data->tags_array);
    STRCMP_EQUAL("tag1", ptr_data->tags_array[0]);
    STRCMP_EQUAL("tag2", ptr_data->tags_array[1]);
    STRCMP_EQUAL("tag3", ptr_data->tags_array[2]);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(0, ptr_data->refresh_needed);
    STRCMP_EQUAL("nick", ptr_data->prefix);
    LONGS_EQUAL(4, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test", ptr_data->message);
}

/* Buffer closed by the modifier "weechat_print" and number of calls. */
struct t_gui_buffer *test_chat_modifier_buffer = NULL;
int test_chat_modifier_count = 0;

/*
 * Callback for modifier "weechat_print": close the buffer
 * test_chat_modifier_buffer (if set) and return a new message if pointer is
 * not NULL.
 */

char *
test_chat_modifier_close_cb (const void *pointer, void *data,
                             const char *modifier, const char *modifier_data,
                             const char *string)
{
    (void) data;
    (void) modifier;
    (void) modifier_data;
    (void) string;

    test_chat_modifier_count++;

    if (test_chat_modifier_buffer)
    {
        gui_buffer_close (test_chat_modifier_buffer);
        test_chat_modifier_buffer = NULL;
    }

    return (pointer) ? strdup ("new message") : NULL;
}

/*
 * Test functions:
 *   gui_chat_printf_datetime_tags_internal (buffer closed by modifier)
 *   gui_chat_printf_datetime_tags (buffer closed by modifier)
 */

TEST(GuiChat, PrintDatetimeTagsModifierCloseBuffer)
{
    struct t_gui_buffer *buffer;
    struct t_hook *hook;
    int i;

    for (i = 0; i < 2; i++)
    {
        /* message unchanged (i == 0) or changed (i == 1) by the modifier */
        hook = hook_modifier (NULL, "weechat_print",
                              &test_chat_modifier_close_cb,
                              (i == 0) ? NULL : (void *)1, NULL);
        CHECK(hook);

        /* one line */
        buffer = gui_buffer_new_user ("test_modifier",
                                      GUI_BUFFER_TYPE_FORMATTED);
        CHECK(buffer);
        test_chat_modifier_buffer = buffer;
        test_chat_modifier_count = 0;
        gui_chat_printf_datetime_tags (buffer, 0, 0, NULL, "test");
        LONGS_EQUAL(1, test_chat_modifier_count);
        LONGS_EQUAL(0, gui_buffer_valid (buffer));

        /* multiple lines: the next lines are not displayed */
        buffer = gui_buffer_new_user ("test_modifier",
                                      GUI_BUFFER_TYPE_FORMATTED);
        CHECK(buffer);
        test_chat_modifier_buffer = buffer;
        test_chat_modifier_count = 0;
        gui_chat_printf_datetime_tags (buffer, 0, 0, NULL,
                                       "line1\nline2\nline3");
        LONGS_EQUAL(1, test_chat_modifier_count);
        LONGS_EQUAL(0, gui_buffer_valid (buffer));

        unhook (hook);
    }

    test_chat_modifier_buffer = NULL;
}


/*
 * Buffer cleared or closed by a signal callback, action (0 = clear,
 * 1 = close, 2 = change the identifier of the line) and number of calls to
 * the signal and print callbacks.
 */
struct t_gui_buffer *test_chat_signal_buffer = NULL;
int test_chat_signal_action = 0;
int test_chat_signal_count = 0;
int test_chat_signal_print_count = 0;

/*
 * Callback for signals sent when a line is added: clear or close the buffer
 * test_chat_signal_buffer (if set), or change the identifier of the line
 * (signal "buffer_line_added" only).
 */

int
test_chat_signal_cb (const void *pointer, void *data,
                     const char *signal, const char *type_data,
                     void *signal_data)
{
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    test_chat_signal_count++;

    if (test_chat_signal_buffer)
    {
        if (test_chat_signal_action == 0)
        {
            gui_buffer_clear (test_chat_signal_buffer);
        }
        else if (test_chat_signal_action == 1)
        {
            gui_buffer_close (test_chat_signal_buffer);
            test_chat_signal_buffer = NULL;
        }
        else
        {
            /*
             * same as a line freed and a new line allocated at the same
             * address: the line has another identifier
             */
            ((struct t_gui_line *)signal_data)->data->id += 1000000000LL;
        }
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback for print hook: count the calls.
 */

int
test_chat_signal_print_cb (const void *pointer, void *data,
                           struct t_gui_buffer *buffer,
                           time_t date, int date_usec,
                           int tags_count, const char **tags,
                           int displayed, int highlight,
                           const char *prefix, const char *message)
{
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
    (void) message;

    test_chat_signal_print_count++;

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_chat_printf_datetime_tags_internal (buffer cleared or closed by signal)
 *   gui_line_add (buffer cleared or closed by signal)
 */

TEST(GuiChat, PrintDatetimeTagsSignalClearCloseBuffer)
{
    const char *signals[] = {
        "weechat_pv", "weechat_highlight", "hotlist_changed",
        "buffer_lines_hidden", "buffer_line_added",
    };
    const char *tags[] = {
        "notify_private", "notify_highlight", "notify_message",
        "test_hidden", "notify_none",
    };
    struct t_gui_buffer *buffer;
    struct t_gui_filter *filter;
    struct t_hook *hook_sig, *hook_prt;
    int i, action;

    /* lines with tag "test_hidden" are hidden */
    filter = gui_filter_new (1, "test_signal", "core.test_signal",
                             "test_hidden", "*");
    CHECK(filter);

    for (i = 0; i < 5; i++)
    {
        for (action = 0; action < 2; action++)
        {
            buffer = gui_buffer_new_user ("test_signal",
                                          GUI_BUFFER_TYPE_FORMATTED);
            CHECK(buffer);
            hook_sig = hook_signal (NULL, signals[i],
                                    &test_chat_signal_cb, NULL, NULL);
            CHECK(hook_sig);
            hook_prt = hook_print (NULL, buffer, NULL, NULL, 0,
                                   &test_chat_signal_print_cb, NULL, NULL);
            CHECK(hook_prt);

            test_chat_signal_buffer = buffer;
            test_chat_signal_action = action;
            test_chat_signal_count = 0;
            test_chat_signal_print_count = 0;
            gui_chat_printf_datetime_tags (buffer, 0, 0, tags[i],
                                           "line1\nline2");

            if (action == 0)
            {
                /* buffer cleared: the print hook is not called */
                LONGS_EQUAL(2, test_chat_signal_count);
                LONGS_EQUAL(0, test_chat_signal_print_count);
                LONGS_EQUAL(1, gui_buffer_valid (buffer));
                POINTERS_EQUAL(NULL, buffer->own_lines->first_line);
                gui_buffer_close (buffer);
            }
            else
            {
                /* buffer closed: the next line is not displayed */
                LONGS_EQUAL(1, test_chat_signal_count);
                LONGS_EQUAL(0, test_chat_signal_print_count);
                LONGS_EQUAL(0, gui_buffer_valid (buffer));
            }

            unhook (hook_prt);
            unhook (hook_sig);
        }
    }

    gui_filter_free (filter);
    test_chat_signal_buffer = NULL;
}

/*
 * Test functions:
 *   gui_chat_printf_datetime_tags_internal (identifier of line changed by
 *                                           signal)
 *   gui_line_add (identifier of line changed by signal)
 */

TEST(GuiChat, PrintDatetimeTagsSignalLineIdChanged)
{
    struct t_gui_buffer *buffer;
    struct t_hook *hook_sig, *hook_prt;

    buffer = gui_buffer_new_user ("test_signal", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    hook_sig = hook_signal (NULL, "buffer_line_added",
                            &test_chat_signal_cb, NULL, NULL);
    CHECK(hook_sig);
    hook_prt = hook_print (NULL, buffer, NULL, NULL, 0,
                           &test_chat_signal_print_cb, NULL, NULL);
    CHECK(hook_prt);

    test_chat_signal_buffer = buffer;
    test_chat_signal_action = 2;
    test_chat_signal_count = 0;
    test_chat_signal_print_count = 0;
    gui_chat_printf_datetime_tags (buffer, 0, 0, NULL, "test");

    /* the line is not valid any more: the print hook is not called */
    LONGS_EQUAL(1, test_chat_signal_count);
    LONGS_EQUAL(0, test_chat_signal_print_count);
    LONGS_EQUAL(1, gui_buffer_valid (buffer));

    unhook (hook_prt);
    unhook (hook_sig);
    gui_buffer_close (buffer);
    test_chat_signal_buffer = NULL;
    test_chat_signal_action = 0;
}

/*
 * Test functions:
 *   gui_chat_printf_y_datetime_tags (negative y)
 */

TEST(GuiChat, PrintYDatetimeTagsNegativeY)
{
    struct t_gui_buffer *buffer;

    buffer = gui_buffer_new (NULL, "test", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer);
    gui_buffer_set (buffer, "type", "free");

    /* empty buffer: line -y - 1 */
    gui_chat_printf_y_datetime_tags (buffer, -1, 0, 0, NULL, "line 0");
    LONGS_EQUAL(1, buffer->own_lines->lines_count);
    LONGS_EQUAL(0, buffer->own_lines->last_line->data->y);
    STRCMP_EQUAL("line 0", buffer->own_lines->last_line->data->message);

    /* line -y lines after the last line */
    gui_chat_printf_y_datetime_tags (buffer, -2, 0, 0, NULL, "line 2");
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    LONGS_EQUAL(2, buffer->own_lines->last_line->data->y);
    STRCMP_EQUAL("line 2", buffer->own_lines->last_line->data->message);

    /* line number greater than INT_MAX: message ignored */
    gui_chat_printf_y_datetime_tags (buffer, INT_MIN, 0, 0, NULL, "test");
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    LONGS_EQUAL(2, buffer->own_lines->last_line->data->y);
    gui_chat_printf_y_datetime_tags (buffer, -INT_MAX, 0, 0, NULL, "test");
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    LONGS_EQUAL(2, buffer->own_lines->last_line->data->y);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_chat_printf_y_datetime_tags
 */

TEST(GuiChat, PrintYDatetimeTags)
{
    struct t_hook *hook;
    struct t_gui_buffer *buffer;
    struct t_gui_line_data *ptr_data;

    buffer = gui_buffer_new (NULL, "test", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer);
    gui_buffer_set (buffer, "type", "free");

    /* invalid buffer pointer */
    gui_chat_printf_y_datetime_tags ((struct t_gui_buffer *)0x1, 0, 0, 0, NULL,
                                     "test");
    POINTERS_EQUAL(NULL, buffer->own_lines->last_line);

    /* invalid buffer: not with free content */
    gui_chat_printf_y_datetime_tags (gui_buffers, 0, 0, 0, NULL, "test");
    POINTERS_EQUAL(NULL, buffer->own_lines->last_line);

    /* NULL message */
    gui_chat_printf_y_datetime_tags (buffer, 0, 0, 0, NULL, NULL);
    POINTERS_EQUAL(NULL, buffer->own_lines->last_line);

    /* empty message */
    gui_chat_printf_y_datetime_tags (buffer, 0, 0, 0, NULL, "");
    POINTERS_EQUAL(NULL, buffer->own_lines->last_line);

    /* message on first line */
    gui_chat_printf_y_datetime_tags (buffer, 0, 0, 0, NULL,
                                     "this is a test on line 1");
    CHECK(buffer->own_lines->last_line);
    ptr_data = buffer->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(buffer, ptr_data->buffer);
    LONGS_EQUAL(0, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    STRCMP_EQUAL(NULL, ptr_data->str_time);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(1, ptr_data->refresh_needed);
    STRCMP_EQUAL(NULL, ptr_data->prefix);
    LONGS_EQUAL(0, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test on line 1", ptr_data->message);

    /* message on first line with past date */
    gui_chat_printf_y_datetime_tags (buffer, 0, 946681200, 123456, NULL,
                                     "this is a test on line 1");
    CHECK(buffer->own_lines->last_line);
    ptr_data = buffer->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(buffer, ptr_data->buffer);
    LONGS_EQUAL(0, ptr_data->y);
    LONGS_EQUAL(946681200, ptr_data->date);
    LONGS_EQUAL(123456, ptr_data->date_usec);
    CHECK(ptr_data->date < ptr_data->date_printed);
    CHECK((ptr_data->date_usec_printed >= 0) && (ptr_data->date_usec_printed <= 999999));
    STRCMP_EQUAL(NULL, ptr_data->str_time);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(1, ptr_data->refresh_needed);
    STRCMP_EQUAL(NULL, ptr_data->prefix);
    LONGS_EQUAL(0, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test on line 1", ptr_data->message);

    /* message on first line with empty tags */
    gui_chat_printf_y_datetime_tags (buffer, 0, 0, 0, "",
                                     "this is a test on line 1");
    CHECK(buffer->own_lines->last_line);
    ptr_data = buffer->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(buffer, ptr_data->buffer);
    LONGS_EQUAL(0, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    STRCMP_EQUAL(NULL, ptr_data->str_time);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(1, ptr_data->refresh_needed);
    STRCMP_EQUAL(NULL, ptr_data->prefix);
    LONGS_EQUAL(0, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test on line 1", ptr_data->message);

    /* message on first line with 3 tags */
    gui_chat_printf_y_datetime_tags (buffer, 0, 0, 0, "tag1,tag2,tag3",
                                     "this is a test on line 1");
    CHECK(buffer->own_lines->last_line);
    ptr_data = buffer->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(buffer, ptr_data->buffer);
    LONGS_EQUAL(0, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    STRCMP_EQUAL(NULL, ptr_data->str_time);
    LONGS_EQUAL(3, ptr_data->tags_count);
    CHECK(ptr_data->tags_array);
    STRCMP_EQUAL("tag1", ptr_data->tags_array[0]);
    STRCMP_EQUAL("tag2", ptr_data->tags_array[1]);
    STRCMP_EQUAL("tag3", ptr_data->tags_array[2]);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(1, ptr_data->refresh_needed);
    STRCMP_EQUAL(NULL, ptr_data->prefix);
    LONGS_EQUAL(0, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test on line 1", ptr_data->message);

    /* message on third line */
    gui_chat_printf_y_datetime_tags (buffer, 2, 0, 0, NULL,
                                     "this is a test on line 3");
    CHECK(buffer->own_lines->last_line);
    ptr_data = buffer->own_lines->last_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(buffer, ptr_data->buffer);
    LONGS_EQUAL(2, ptr_data->y);
    CHECK(ptr_data->date > 0);
    CHECK((ptr_data->date_usec >= 0) && (ptr_data->date_usec <= 999999));
    CHECK(ptr_data->date == ptr_data->date_printed);
    CHECK(ptr_data->date_usec == ptr_data->date_usec_printed);
    STRCMP_EQUAL(NULL, ptr_data->str_time);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(1, ptr_data->refresh_needed);
    STRCMP_EQUAL(NULL, ptr_data->prefix);
    LONGS_EQUAL(0, ptr_data->prefix_length);
    STRCMP_EQUAL("this is a test on line 3", ptr_data->message);

    /* delete first line */
    gui_chat_printf_y_datetime_tags (buffer, 0, 0, 0, NULL, "");
    ptr_data = buffer->own_lines->first_line->data;
    CHECK(ptr_data);
    POINTERS_EQUAL(buffer, ptr_data->buffer);
    LONGS_EQUAL(0, ptr_data->y);
    LONGS_EQUAL(0, ptr_data->date);
    LONGS_EQUAL(0, ptr_data->date_usec);
    LONGS_EQUAL(0, ptr_data->date_printed);
    LONGS_EQUAL(0, ptr_data->date_usec_printed);
    STRCMP_EQUAL(NULL, ptr_data->str_time);
    LONGS_EQUAL(0, ptr_data->tags_count);
    POINTERS_EQUAL(NULL, ptr_data->tags_array);
    LONGS_EQUAL(1, ptr_data->displayed);
    LONGS_EQUAL(0, ptr_data->notify_level);
    LONGS_EQUAL(0, ptr_data->highlight);
    LONGS_EQUAL(1, ptr_data->refresh_needed);
    STRCMP_EQUAL(NULL, ptr_data->prefix);
    LONGS_EQUAL(0, ptr_data->prefix_length);
    STRCMP_EQUAL("", ptr_data->message);

    /* delete third line */
    gui_chat_printf_y_datetime_tags (buffer, 2, 0, 0, NULL, "");
    CHECK(buffer->own_lines->first_line);
    CHECK(buffer->own_lines->first_line->next_line);
    POINTERS_EQUAL(NULL, buffer->own_lines->first_line->next_line->next_line);

    /* delete second line */
    gui_chat_printf_y_datetime_tags (buffer, 1, 0, 0, NULL, "");
    CHECK(buffer->own_lines->first_line);
    POINTERS_EQUAL(NULL, buffer->own_lines->first_line->next_line);

    gui_buffer_close (buffer);

    /*
     * buffer closed by a callback of signal "buffer_line_added" sent for the
     * first empty line added before the line: the next empty lines and the
     * line are not added
     */
    buffer = gui_buffer_new_user ("test_signal", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);
    hook = hook_signal (NULL, "buffer_line_added",
                        &test_chat_signal_cb, NULL, NULL);
    CHECK(hook);
    test_chat_signal_buffer = buffer;
    test_chat_signal_action = 1;
    test_chat_signal_count = 0;
    gui_chat_printf_y (buffer, 3, "line 3");
    LONGS_EQUAL(1, test_chat_signal_count);
    CHECK(!gui_buffer_valid (buffer));
    unhook (hook);
    test_chat_signal_buffer = NULL;
    test_chat_signal_action = 0;
}

/*
 * Test functions:
 *   gui_chat_hsignal_quote_line_cb
 */

TEST(GuiChat, HsignalQuoteLineCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_chat_end
 */

TEST(GuiChat, ChatEnd)
{
    /* TODO: write tests */
}
