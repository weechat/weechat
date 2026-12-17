/*
 * SPDX-FileCopyrightText: 2018-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test line functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <regex.h>
#include <sys/time.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hdata.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-filter.h"
#include "src/gui/gui-hotlist.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-nicklist.h"
#include "src/plugins/weechat-plugin.h"
#include "src/gui/gui-window.h"

extern int gui_line_prefix_is_same_nick (struct t_gui_line *line,
                                         int direction);
}

#define WEE_BUILD_STR_PREFIX_MSG(__result, __prefix, __message)         \
    line = gui_line_new (gui_buffers, -1, 0, 0, "tag1,tag2",            \
                         __prefix, __message, -1, NULL);                \
    str = gui_line_build_string_prefix_message (line->data->prefix,     \
                                                line->data->message);   \
    STRCMP_EQUAL(__result, str);                                        \
    free (str);                                                         \
    gui_line_free_data (line);                                          \
    free (line);

#define WEE_BUILD_STR_MSG_TAGS(__tags, __message, __colors)             \
    line = gui_line_new (gui_buffers, -1, 0, 0, __tags,                 \
                         NULL, __message, -1, NULL);                    \
    str = gui_line_build_string_message_tags (line->data->message,      \
                                              line->data->tags_count,   \
                                              line->data->tags_array,   \
                                              __colors);                \
    STRCMP_EQUAL(str_result, str);                                      \
    free (str);                                                         \
    gui_line_free_data (line);                                          \
    free (line);

#define WEE_LINE_MATCH_TAGS(__result, __line_tags, __tags)              \
    gui_line_tags_alloc (&line_data, __line_tags);                      \
    tags_array = string_split_tags (__tags, &tags_count);               \
    LONGS_EQUAL(__result, gui_line_match_tags (&line_data, tags_count,  \
                                               tags_array));            \
    gui_line_tags_free (&line_data);                                    \
    string_free_split_tags (tags_array);

#define WEE_LINE_FREE(__line)                                           \
    gui_line_free_data (__line);                                        \
    free (__line);

#define WEE_HOOK_UPDATE(__key, __value)                                 \
    hashtable_remove_all (hashtable2);                                  \
    hashtable_set (hashtable2, __key, __value);                         \
    gui_line_hook_update (line, hashtable, hashtable2);

#define WEE_LINE_ADD_Y(__y, __msg)                                      \
    gui_line_add_y (gui_line_new (buffer, (__y), 0, 0,                  \
                                  NULL, NULL, (__msg), -1, NULL))

TEST_GROUP(GuiLine)
{
};

/*
 * Test functions:
 *   gui_line_lines_alloc
 *   gui_line_lines_free
 */

TEST(GuiLine, LinesAlloc)
{
    struct t_gui_lines *lines;

    lines = gui_line_lines_alloc ();
    CHECK(lines);
    POINTERS_EQUAL(NULL, lines->first_line);
    POINTERS_EQUAL(NULL, lines->last_line);
    POINTERS_EQUAL(NULL, lines->last_read_line);
    LONGS_EQUAL(0, lines->lines_count);
    LONGS_EQUAL(0, lines->first_line_not_read);
    LONGS_EQUAL(0, lines->lines_hidden);
    LONGS_EQUAL(0, lines->buffer_max_length);
    LONGS_EQUAL(0, lines->buffer_max_length_refresh);
    LONGS_EQUAL(0, lines->prefix_max_length);
    LONGS_EQUAL(0, lines->prefix_max_length_refresh);

    gui_line_lines_free (lines);

    gui_line_lines_free (NULL);
}

/*
 * Test functions:
 *   gui_line_tags_alloc
 *   gui_line_tags_free
 */

TEST(GuiLine, TagsAlloc)
{
    struct t_gui_line_data line_data;

    memset (&line_data, 0, sizeof (line_data));

    gui_line_tags_alloc (NULL, NULL);

    line_data.tags_array = (char **)0x1;
    line_data.tags_count = 1;
    gui_line_tags_alloc (&line_data, NULL);
    POINTERS_EQUAL(NULL, line_data.tags_array);
    LONGS_EQUAL(0, line_data.tags_count);

    line_data.tags_array = (char **)0x1;
    line_data.tags_count = 1;
    gui_line_tags_alloc (&line_data, "");
    POINTERS_EQUAL(NULL, line_data.tags_array);
    LONGS_EQUAL(0, line_data.tags_count);

    line_data.tags_array = NULL;
    line_data.tags_count = 0;
    gui_line_tags_alloc (&line_data, "tag1");
    CHECK(line_data.tags_array);
    STRCMP_EQUAL("tag1", line_data.tags_array[0]);
    STRCMP_EQUAL(NULL, line_data.tags_array[1]);
    LONGS_EQUAL(1, line_data.tags_count);
    gui_line_tags_free (&line_data);

    line_data.tags_array = NULL;
    line_data.tags_count = 0;
    gui_line_tags_alloc (&line_data, "tag1,tag2");
    CHECK(line_data.tags_array);
    STRCMP_EQUAL("tag1", line_data.tags_array[0]);
    STRCMP_EQUAL("tag2", line_data.tags_array[1]);
    STRCMP_EQUAL(NULL, line_data.tags_array[2]);
    LONGS_EQUAL(2, line_data.tags_count);
    gui_line_tags_free (&line_data);

    line_data.tags_array = NULL;
    line_data.tags_count = 0;
    gui_line_tags_alloc (&line_data, "tag1,tag2,tag3");
    CHECK(line_data.tags_array);
    STRCMP_EQUAL("tag1", line_data.tags_array[0]);
    STRCMP_EQUAL("tag2", line_data.tags_array[1]);
    STRCMP_EQUAL("tag3", line_data.tags_array[2]);
    STRCMP_EQUAL(NULL, line_data.tags_array[3]);
    LONGS_EQUAL(3, line_data.tags_count);
    gui_line_tags_free (&line_data);

    gui_line_tags_free (NULL);
}

/*
 * Test functions:
 *   gui_line_prefix_is_same_nick
 */

TEST(GuiLine, PrefixIsSameNick)
{
    struct t_gui_buffer *buffer, *buffer2;
    struct t_gui_line *line1, *line2, *line3, *line4, *line5, *line6;

    buffer = gui_buffer_new_user ("test_same_nick", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    line1 = gui_line_new (buffer, -1, 0, 0,
                          "notify_none,prefix_nick_green,nick_alice",
                          "alice", "msg1", 0, NULL);
    gui_line_add (line1, 1);
    line2 = gui_line_new (buffer, -1, 0, 0,
                          "notify_none,prefix_nick_green,nick_alice",
                          "alice", "msg2", 0, NULL);
    gui_line_add (line2, 1);
    line3 = gui_line_new (buffer, -1, 0, 0,
                          "notify_none,prefix_nick_blue,nick_bob",
                          "bob", "msg3", 0, NULL);
    gui_line_add (line3, 1);
    line4 = gui_line_new (buffer, -1, 0, 0, "notify_none,nick_bob",
                          "bob", "msg4", 0, NULL);
    gui_line_add (line4, 1);
    line5 = gui_line_new (buffer, -1, 0, 0, "notify_none,prefix_nick_blue",
                          "bob", "msg5", 0, NULL);
    gui_line_add (line5, 1);
    line6 = gui_line_new (buffer, -1, 0, 0,
                          "notify_none,prefix_nick_blue,nick_bob",
                          "bob", "msg6", 0, NULL);
    gui_line_add (line6, 1);

    /* No previous line. */
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (line1, -1));

    /* Same nick on previous/next line. */
    LONGS_EQUAL(1, gui_line_prefix_is_same_nick (line1, 1));
    LONGS_EQUAL(1, gui_line_prefix_is_same_nick (line2, -1));

    /* Other nick on previous/next line. */
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (line2, 1));
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (line3, -1));

    /* Line without tag "prefix_nick_xxx" or without nick. */
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (line4, -1));
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (line5, -1));

    /* Other line without tag "prefix_nick_xxx" or without nick. */
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (line3, 1));
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (line6, -1));

    /* Line with highlight or not displayed. */
    line2->data->highlight = 1;
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (line2, -1));
    line2->data->highlight = 0;
    line2->data->displayed = 0;
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (line2, -1));
    line2->data->displayed = 1;

    /* Other line in another buffer (merged buffers). */
    buffer2 = gui_buffer_new_user ("test_same_nick2",
                                   GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer2);
    line1->data->buffer = buffer2;
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (line2, -1));
    line1->data->buffer = buffer;
    gui_buffer_close (buffer2);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_get_prefix_for_display
 */

TEST(GuiLine, GetPrefixForDisplay)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line1, *line2, *line3;
    char *prefix, *color;
    int length, prefix_is_nick;

    buffer = gui_buffer_new_user ("test_prefix_display",
                                  GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    line1 = gui_line_new (buffer, -1, 0, 0,
                          "notify_none,prefix_nick_green,nick_alice",
                          "alice", "msg1", 0, NULL);
    gui_line_add (line1, 1);
    line2 = gui_line_new (buffer, -1, 0, 0,
                          "notify_none,prefix_nick_green,nick_alice",
                          "alice", "msg2", 0, NULL);
    gui_line_add (line2, 1);
    line3 = gui_line_new (buffer, -1, 0, 0,
                          "notify_none,prefix_nick_green,nick_alice",
                          "alice", "msg3", 0, NULL);
    gui_line_add (line3, 1);

    /* Option disabled (default): prefix of line. */
    gui_line_get_prefix_for_display (line2, &prefix, &length, &color,
                                     &prefix_is_nick);
    STRCMP_EQUAL("alice", prefix);
    LONGS_EQUAL(5, length);
    POINTERS_EQUAL(NULL, color);
    LONGS_EQUAL(1, prefix_is_nick);
    gui_line_get_prefix_for_display (line2, NULL, NULL, NULL, NULL);

    /* Same nick: prefix replaced by the option. */
    config_file_option_set (config_look_prefix_same_nick, "+", 1);
    gui_line_get_prefix_for_display (line3, &prefix, &length, &color,
                                     &prefix_is_nick);
    STRCMP_EQUAL("+", prefix);
    LONGS_EQUAL(1, length);
    STRCMP_EQUAL("green", color);
    LONGS_EQUAL(0, prefix_is_nick);
    gui_line_get_prefix_for_display (line3, NULL, NULL, NULL, NULL);

    /* Not same nick (first line): prefix of line. */
    gui_line_get_prefix_for_display (line1, &prefix, &length, &color,
                                     &prefix_is_nick);
    STRCMP_EQUAL("alice", prefix);

    /* Same nick, option set to a space: empty prefix. */
    config_file_option_set (config_look_prefix_same_nick, " ", 1);
    gui_line_get_prefix_for_display (line3, &prefix, &length, &color,
                                     &prefix_is_nick);
    STRCMP_EQUAL("", prefix);
    LONGS_EQUAL(0, length);
    POINTERS_EQUAL(NULL, color);
    LONGS_EQUAL(0, prefix_is_nick);
    gui_line_get_prefix_for_display (line3, NULL, NULL, NULL, NULL);

    /* Same nick on previous and next lines: option for middle lines. */
    config_file_option_set (config_look_prefix_same_nick, "+", 1);
    config_file_option_set (config_look_prefix_same_nick_middle, "|", 1);
    gui_line_get_prefix_for_display (line2, &prefix, &length, &color,
                                     &prefix_is_nick);
    STRCMP_EQUAL("|", prefix);
    LONGS_EQUAL(1, length);
    STRCMP_EQUAL("green", color);
    LONGS_EQUAL(0, prefix_is_nick);
    gui_line_get_prefix_for_display (line2, NULL, NULL, NULL, NULL);
    /* Last line: option for last line. */
    gui_line_get_prefix_for_display (line3, &prefix, &length, &color,
                                     &prefix_is_nick);
    STRCMP_EQUAL("+", prefix);

    /* Middle line, option set to a space: empty prefix. */
    config_file_option_set (config_look_prefix_same_nick_middle, " ", 1);
    gui_line_get_prefix_for_display (line2, &prefix, &length, &color,
                                     &prefix_is_nick);
    STRCMP_EQUAL("", prefix);
    LONGS_EQUAL(0, length);
    POINTERS_EQUAL(NULL, color);
    LONGS_EQUAL(0, prefix_is_nick);
    gui_line_get_prefix_for_display (line2, NULL, NULL, NULL, NULL);

    config_file_option_reset (config_look_prefix_same_nick, 1);
    config_file_option_reset (config_look_prefix_same_nick_middle, 1);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_get_align
 */

TEST(GuiLine, GetAlign)
{
    struct t_gui_buffer *buffer, *buffer_free, *buffer2;
    struct t_gui_line *line, *line_no_date, *line_no_prefix, *line_nick;
    struct t_gui_line *line_free;
    struct timeval date;

    gettimeofday (&date, NULL);

    /* The time displayed is "HH:MM:SS": 8 chars on screen. */
    config_file_option_set (config_look_buffer_time_format, "%H:%M:%S", 1);
    LONGS_EQUAL(8, gui_chat_time_length);

    buffer = gui_buffer_new_user ("test_align", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    line = gui_line_new (buffer, -1, date.tv_sec, date.tv_usec,
                         "notify_none", "prefix", "message", 0, NULL);
    CHECK(line);
    gui_line_add (line, 1);
    LONGS_EQUAL(6, buffer->lines->prefix_max_length);

    /*
     * With default options: time (8) + space + prefix (6) + space
     * + prefix suffix (1) + space; the first line and the end of lines are
     * aligned the same way (option weechat.look.align_end_of_lines is
     * "message" by default).
     */
    LONGS_EQUAL(18, gui_line_get_align (buffer, line, 1, 1));
    LONGS_EQUAL(18, gui_line_get_align (buffer, line, 1, 0));

    /* Same alignment, without the prefix suffix. */
    LONGS_EQUAL(16, gui_line_get_align (buffer, line, 0, 1));
    LONGS_EQUAL(16, gui_line_get_align (buffer, line, 0, 0));

    /* No alignment at all in a buffer with free content. */
    buffer_free = gui_buffer_new_user ("test_align_free", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer_free);
    line_free = gui_line_new (buffer_free, 0, date.tv_sec, date.tv_usec,
                              NULL, NULL, "message", 0, NULL);
    CHECK(line_free);
    gui_line_add_y (line_free);
    LONGS_EQUAL(0, gui_line_get_align (buffer_free, line_free, 1, 1));
    LONGS_EQUAL(0, gui_line_get_align (buffer_free, line_free, 1, 0));

    /* No alignment on a line without date. */
    line_no_date = gui_line_new (buffer, -1, 0, 0,
                                 "notify_none", "prefix", "message", 0, NULL);
    CHECK(line_no_date);
    gui_line_add (line_no_date, 1);
    LONGS_EQUAL(0, gui_line_get_align (buffer, line_no_date, 1, 1));
    LONGS_EQUAL(0, gui_line_get_align (buffer, line_no_date, 1, 0));

    /* Alignment "time": the end of lines is not aligned. */
    config_file_option_set (config_look_align_end_of_lines, "time", 1);
    LONGS_EQUAL(18, gui_line_get_align (buffer, line, 1, 1));
    LONGS_EQUAL(0, gui_line_get_align (buffer, line, 1, 0));

    /* Alignment "buffer": the end of lines is aligned on the time only. */
    config_file_option_set (config_look_align_end_of_lines, "buffer", 1);
    LONGS_EQUAL(18, gui_line_get_align (buffer, line, 1, 1));
    LONGS_EQUAL(9, gui_line_get_align (buffer, line, 1, 0));

    /*
     * Alignment "prefix": the end of lines is aligned on the time and the
     * buffer name (the buffer is not merged, so there's no buffer name).
     */
    config_file_option_set (config_look_align_end_of_lines, "prefix", 1);
    LONGS_EQUAL(18, gui_line_get_align (buffer, line, 1, 1));
    LONGS_EQUAL(9, gui_line_get_align (buffer, line, 1, 0));

    config_file_option_reset (config_look_align_end_of_lines, 1);

    /* The time is not displayed in the buffer. */
    gui_buffer_set_time_for_each_line (buffer, 0);
    LONGS_EQUAL(9, gui_line_get_align (buffer, line, 1, 1));
    gui_buffer_set_time_for_each_line (buffer, 1);

    /* Empty time format: the time takes no place on screen. */
    config_file_option_set (config_look_buffer_time_format, "", 1);
    LONGS_EQUAL(0, gui_chat_time_length);
    LONGS_EQUAL(9, gui_line_get_align (buffer, line, 1, 1));
    config_file_option_set (config_look_buffer_time_format, "%H:%M:%S", 1);

    /* The prefix is not displayed in the buffer: alignment on the time. */
    gui_buffer_set_prefix_for_each_line (buffer, 0);
    LONGS_EQUAL(9, gui_line_get_align (buffer, line, 1, 1));
    LONGS_EQUAL(9, gui_line_get_align (buffer, line, 0, 1));

    /* Neither the time nor the prefix are displayed: no alignment. */
    gui_buffer_set_time_for_each_line (buffer, 0);
    LONGS_EQUAL(0, gui_line_get_align (buffer, line, 1, 1));
    gui_buffer_set_time_for_each_line (buffer, 1);
    gui_buffer_set_prefix_for_each_line (buffer, 1);

    /* No prefix suffix. */
    config_file_option_set (config_look_prefix_suffix, "", 1);
    LONGS_EQUAL(16, gui_line_get_align (buffer, line, 1, 1));
    config_file_option_reset (config_look_prefix_suffix, 1);

    /* Max size for the prefix. */
    config_file_option_set (config_look_prefix_align_max, "3", 1);
    LONGS_EQUAL(15, gui_line_get_align (buffer, line, 1, 1));
    config_file_option_set (config_look_prefix_align_max, "10", 1);
    LONGS_EQUAL(18, gui_line_get_align (buffer, line, 1, 1));
    config_file_option_reset (config_look_prefix_align_max, 1);

    /*
     * Prefix alignment "none": the length of the prefix in the line is used
     * instead of the max length of prefixes in the buffer, and the prefix
     * suffix is not displayed.
     */
    config_file_option_set (config_look_prefix_align, "none", 1);
    LONGS_EQUAL(16, gui_line_get_align (buffer, line, 1, 1));

    /* A line with an empty prefix is then aligned on the time only. */
    line_no_prefix = gui_line_new (buffer, -1, date.tv_sec, date.tv_usec,
                                   "notify_none", NULL, "message", 0, NULL);
    CHECK(line_no_prefix);
    gui_line_add (line_no_prefix, 1);
    LONGS_EQUAL(9, gui_line_get_align (buffer, line_no_prefix, 1, 1));

    /* The nick prefix/suffix are counted in the length of the prefix. */
    line_nick = gui_line_new (buffer, -1, date.tv_sec, date.tv_usec,
                              "notify_none,prefix_nick_red", "alice",
                              "message", 0, NULL);
    CHECK(line_nick);
    gui_line_add (line_nick, 1);
    LONGS_EQUAL(15, gui_line_get_align (buffer, line_nick, 1, 1));
    config_file_option_set (config_look_nick_prefix, "<", 1);
    config_file_option_set (config_look_nick_suffix, ">", 1);
    LONGS_EQUAL(17, gui_line_get_align (buffer, line_nick, 1, 1));
    config_file_option_reset (config_look_nick_prefix, 1);
    config_file_option_reset (config_look_nick_suffix, 1);

    config_file_option_reset (config_look_prefix_align, 1);

    /* Merged buffers: the buffer name is displayed before the prefix. */
    buffer2 = gui_buffer_new_user ("test_align_2", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer2);
    gui_buffer_merge (buffer2, buffer);
    CHECK(buffer->mixed_lines);
    gui_buffer_set_active_buffer (buffer);
    gui_line_compute_prefix_max_length (buffer->mixed_lines);
    gui_line_compute_buffer_max_length (buffer, buffer->mixed_lines);
    LONGS_EQUAL(6, buffer->mixed_lines->prefix_max_length);
    LONGS_EQUAL(12, buffer->mixed_lines->buffer_max_length);

    /* Buffer name (12) + space, added to the alignment. */
    LONGS_EQUAL(31, gui_line_get_align (buffer, line, 1, 1));

    /* Max size for the buffer name. */
    config_file_option_set (config_look_prefix_buffer_align_max, "4", 1);
    LONGS_EQUAL(23, gui_line_get_align (buffer, line, 1, 1));
    config_file_option_set (config_look_prefix_buffer_align_max, "20", 1);
    LONGS_EQUAL(31, gui_line_get_align (buffer, line, 1, 1));
    config_file_option_reset (config_look_prefix_buffer_align_max, 1);

    /*
     * Buffer name alignment "none": the max length of buffer names is still
     * used, as long as the prefix is aligned.
     */
    config_file_option_set (config_look_prefix_buffer_align, "none", 1);
    LONGS_EQUAL(31, gui_line_get_align (buffer, line, 1, 1));

    /*
     * Neither the buffer name nor the prefix are aligned: the length of the
     * buffer name in the line is used ("test_align": 10 chars).
     */
    config_file_option_set (config_look_prefix_align, "none", 1);
    LONGS_EQUAL(27, gui_line_get_align (buffer, line, 1, 1));
    config_file_option_reset (config_look_prefix_align, 1);
    config_file_option_reset (config_look_prefix_buffer_align, 1);

    /* Alignment "buffer": the end of lines is aligned on the time only. */
    config_file_option_set (config_look_align_end_of_lines, "buffer", 1);
    LONGS_EQUAL(9, gui_line_get_align (buffer, line, 1, 0));

    /*
     * Alignment "prefix": the end of lines is aligned on the time and the
     * buffer name.
     */
    config_file_option_set (config_look_align_end_of_lines, "prefix", 1);
    LONGS_EQUAL(22, gui_line_get_align (buffer, line, 1, 0));
    config_file_option_reset (config_look_align_end_of_lines, 1);

    /* The prefix is not displayed: alignment on the time and buffer name. */
    gui_buffer_set_prefix_for_each_line (buffer, 0);
    LONGS_EQUAL(22, gui_line_get_align (buffer, line, 1, 1));
    gui_buffer_set_prefix_for_each_line (buffer, 1);

    /* The buffer is zoomed: the buffer name is not displayed any more. */
    buffer->active = 2;
    LONGS_EQUAL(18, gui_line_get_align (buffer, line, 1, 1));
    buffer->active = 1;

    gui_buffer_unmerge (buffer2, -1);
    gui_buffer_close (buffer2);
    gui_buffer_close (buffer_free);
    gui_buffer_close (buffer);

    config_file_option_reset (config_look_buffer_time_format, 1);
}

/*
 * Test functions:
 *   gui_line_build_string_prefix_message
 */

TEST(GuiLine, BuildStringPrefixMessage)
{
    struct t_gui_line *line;
    char *str, str_prefix[256], str_message[256];

    WEE_BUILD_STR_PREFIX_MSG("\tmessage", NULL, "message");
    WEE_BUILD_STR_PREFIX_MSG("\tmessage", "", "message");
    WEE_BUILD_STR_PREFIX_MSG("prefix\tmessage", "prefix", "message");

    snprintf (str_prefix, sizeof (str_prefix),
              "%sblue prefix",
              gui_color_get_custom ("blue"));
    snprintf (str_message, sizeof (str_message),
              "%sred message",
              gui_color_get_custom ("red"));
    WEE_BUILD_STR_PREFIX_MSG("blue prefix\tred message", str_prefix, str_message);
}

/*
 * Test functions:
 *   gui_line_build_string_message_nick_offline
 */

TEST(GuiLine, BuildStringMessageNickOffline)
{
    char *str, str_msg_expected[256], str_msg[256];

    STRCMP_EQUAL(NULL, gui_line_build_string_message_nick_offline (NULL));
    WEE_TEST_STR("", gui_line_build_string_message_nick_offline (""));

    snprintf (str_msg_expected, sizeof (str_msg_expected),
              "%stest",
              GUI_COLOR(GUI_COLOR_CHAT_NICK_OFFLINE));
    WEE_TEST_STR(str_msg_expected, gui_line_build_string_message_nick_offline ("test"));

    snprintf (str_msg, sizeof (str_msg),
              "%stest",
              gui_color_get_custom ("blue"));
    WEE_TEST_STR(str_msg_expected, gui_line_build_string_message_nick_offline (str_msg));
}

/*
 * Test functions:
 *   gui_line_build_string_message_tags
 */

TEST(GuiLine, BuildStringMessageTags)
{
    struct t_gui_line *line;
    char *str, str_message[256], str_result[256];

    line = gui_line_new (gui_buffers, -1, 0, 0, "tag1,tag2", NULL, "test", -1, NULL);
    STRCMP_EQUAL(NULL,
                 gui_line_build_string_message_tags (line->data->message,
                                                     -1,
                                                     line->data->tags_array,
                                                     1));
    STRCMP_EQUAL(NULL,
                 gui_line_build_string_message_tags (line->data->message,
                                                     1,
                                                     NULL,
                                                     1));
    gui_line_free_data (line);
    free (line);

    snprintf (str_result, sizeof (str_result),
              "message%s [%s%s]",
              GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS),
              GUI_COLOR(GUI_COLOR_CHAT_TAGS),
              GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS));
    WEE_BUILD_STR_MSG_TAGS(NULL, "message", 1);

    snprintf (str_result, sizeof (str_result),
              "message%s [%s%s]",
              GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS),
              GUI_COLOR(GUI_COLOR_CHAT_TAGS),
              GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS));
    WEE_BUILD_STR_MSG_TAGS("", "message", 1);

    snprintf (str_result, sizeof (str_result),
              "message%s [%stag1%s]",
              GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS),
              GUI_COLOR(GUI_COLOR_CHAT_TAGS),
              GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS));
    WEE_BUILD_STR_MSG_TAGS("tag1", "message", 1);

    snprintf (str_result, sizeof (str_result),
              "message%s [%stag1,tag2,tag3%s]",
              GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS),
              GUI_COLOR(GUI_COLOR_CHAT_TAGS),
              GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS));
    WEE_BUILD_STR_MSG_TAGS("tag1,tag2,tag3", "message", 1);

    snprintf (str_message, sizeof (str_message),
              "message %sin red",
              gui_color_get_custom ("red"));
    snprintf (str_result, sizeof (str_result),
              "message %sin red%s [%stag1,tag2,tag3%s]",
              gui_color_get_custom ("red"),
              GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS),
              GUI_COLOR(GUI_COLOR_CHAT_TAGS),
              GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS));
    WEE_BUILD_STR_MSG_TAGS("tag1,tag2,tag3", str_message, 1);

    snprintf (str_message, sizeof (str_message),
              "message %sin red",
              gui_color_get_custom ("red"));
    snprintf (str_result, sizeof (str_result),
              "message in red [tag1,tag2,tag3]");
    WEE_BUILD_STR_MSG_TAGS("tag1,tag2,tag3", str_message, 0);
}

/*
 * Test functions:
 *   gui_line_is_displayed
 */

TEST(GuiLine, IsDisplayed)
{
    struct t_gui_line line;
    int old_gui_filters_enabled;

    memset (&line, 0, sizeof (line));
    line.data = (struct t_gui_line_data *)calloc (1, sizeof (struct t_gui_line_data));

    LONGS_EQUAL(0, gui_line_is_displayed (NULL));

    old_gui_filters_enabled = gui_filters_enabled;

    /* Filters NOT enabled: line is always displayed */
    gui_filters_enabled = 0;
    line.data->displayed = 0;
    LONGS_EQUAL(1, gui_line_is_displayed (&line));
    line.data->displayed = 1;
    LONGS_EQUAL(1, gui_line_is_displayed (&line));

    /* Filters enabled: line is displayed only if displayed == 1 */
    gui_filters_enabled = 1;
    line.data->displayed = 0;
    LONGS_EQUAL(0, gui_line_is_displayed (&line));
    line.data->displayed = 1;
    LONGS_EQUAL(1, gui_line_is_displayed (&line));

    gui_filters_enabled = old_gui_filters_enabled;

    free (line.data);
}

/*
 * Test functions:
 *   gui_line_get_first_displayed
 */

TEST(GuiLine, GetFirstDisplayed)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line1, *line2, *line3;

    buffer = gui_buffer_new_user ("test_displayed",
                                  GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    POINTERS_EQUAL(NULL, gui_line_get_first_displayed (buffer));
    POINTERS_EQUAL(NULL, gui_line_get_last_displayed (buffer));
    POINTERS_EQUAL(NULL, gui_line_get_prev_displayed (NULL));
    POINTERS_EQUAL(NULL, gui_line_get_next_displayed (NULL));

    line1 = gui_line_new (buffer, -1, 0, 0, "notify_none", NULL, "line1",
                          0, NULL);
    gui_line_add (line1, 1);
    line2 = gui_line_new (buffer, -1, 0, 0, "notify_none", NULL, "line2",
                          0, NULL);
    gui_line_add (line2, 1);
    line3 = gui_line_new (buffer, -1, 0, 0, "notify_none", NULL, "line3",
                          0, NULL);
    gui_line_add (line3, 1);

    POINTERS_EQUAL(line1, gui_line_get_first_displayed (buffer));
    POINTERS_EQUAL(line3, gui_line_get_last_displayed (buffer));
    POINTERS_EQUAL(line1, gui_line_get_prev_displayed (line2));
    POINTERS_EQUAL(line3, gui_line_get_next_displayed (line2));
    POINTERS_EQUAL(NULL, gui_line_get_prev_displayed (line1));
    POINTERS_EQUAL(NULL, gui_line_get_next_displayed (line3));

    /* Lines hidden (filtered). */
    line1->data->displayed = 0;
    line3->data->displayed = 0;
    POINTERS_EQUAL(line2, gui_line_get_first_displayed (buffer));
    POINTERS_EQUAL(line2, gui_line_get_last_displayed (buffer));
    POINTERS_EQUAL(NULL, gui_line_get_prev_displayed (line2));
    POINTERS_EQUAL(NULL, gui_line_get_next_displayed (line2));

    /* Filters disabled: all lines are displayed. */
    gui_filters_enabled = 0;
    POINTERS_EQUAL(line1, gui_line_get_first_displayed (buffer));
    POINTERS_EQUAL(line3, gui_line_get_last_displayed (buffer));
    gui_filters_enabled = 1;

    line2->data->displayed = 0;
    POINTERS_EQUAL(NULL, gui_line_get_first_displayed (buffer));
    POINTERS_EQUAL(NULL, gui_line_get_last_displayed (buffer));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_get_last_displayed
 */

TEST(GuiLine, GetLastDisplayed)
{
    /* Tested in GetFirstDisplayed. */
}

/*
 * Test functions:
 *   gui_line_get_prev_displayed
 */

TEST(GuiLine, GetPrevDisplayed)
{
    /* Tested in GetFirstDisplayed. */
}

/*
 * Test functions:
 *   gui_line_get_next_displayed
 */

TEST(GuiLine, GetNextDisplayed)
{
    /* Tested in GetFirstDisplayed. */
}

/*
 * Test functions:
 *   gui_line_valid
 */

TEST(GuiLine, Valid)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line1, *line2, *line3, *ptr_first, *ptr_last;
    long long id1, id2;

    ptr_first = gui_buffers->own_lines->first_line;
    ptr_last = gui_buffers->own_lines->last_line;

    LONGS_EQUAL(0, gui_line_valid (NULL, NULL, 0));
    LONGS_EQUAL(0, gui_line_valid (gui_buffers, NULL, 0));
    LONGS_EQUAL(0, gui_line_valid (NULL, ptr_last, ptr_last->data->id));
    LONGS_EQUAL(0, gui_line_valid ((struct t_gui_buffer *)0x1,
                                   ptr_last, ptr_last->data->id));
    LONGS_EQUAL(0, gui_line_valid (gui_buffers, (struct t_gui_line *)0x1, 0));
    LONGS_EQUAL(1, gui_line_valid (gui_buffers,
                                   ptr_first, ptr_first->data->id));
    LONGS_EQUAL(1, gui_line_valid (gui_buffers,
                                   ptr_last, ptr_last->data->id));

    /* Wrong identifier */
    LONGS_EQUAL(0, gui_line_valid (gui_buffers,
                                   ptr_last, ptr_last->data->id + 1));

    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    line1 = gui_line_new (buffer, -1, 0, 0, NULL, NULL, "line1", -1, NULL);
    CHECK(line1);
    id1 = line1->data->id;
    LONGS_EQUAL(1, gui_line_add (line1, 0));
    line2 = gui_line_new (buffer, -1, 0, 0, NULL, NULL, "line2", -1, NULL);
    CHECK(line2);
    id2 = line2->data->id;
    LONGS_EQUAL(1, gui_line_add (line2, 0));

    /* Line not added in buffer */
    line3 = gui_line_new (buffer, -1, 0, 0, NULL, NULL, "line3", -1, NULL);
    CHECK(line3);

    LONGS_EQUAL(1, gui_line_valid (buffer, line1, id1));
    LONGS_EQUAL(1, gui_line_valid (buffer, line2, id2));
    LONGS_EQUAL(0, gui_line_valid (buffer, line1, id2));
    LONGS_EQUAL(0, gui_line_valid (buffer, line3, line3->data->id));

    /* Line of another buffer */
    LONGS_EQUAL(0, gui_line_valid (gui_buffers, line1, id1));
    LONGS_EQUAL(0, gui_line_valid (buffer, ptr_last, ptr_last->data->id));

    WEE_LINE_FREE(line3);

    /* Lines removed from buffer */
    gui_buffer_clear (buffer);
    LONGS_EQUAL(0, gui_line_valid (buffer, line1, id1));
    LONGS_EQUAL(0, gui_line_valid (buffer, line2, id2));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_data_valid
 */

TEST(GuiLine, DataValid)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line1, *line2, *line3;
    struct t_gui_line_data *line_data1, *line_data2;
    long long id1, id2;

    LONGS_EQUAL(0, gui_line_data_valid (NULL, NULL, 0));
    LONGS_EQUAL(0, gui_line_data_valid (gui_buffers, NULL, 0));
    LONGS_EQUAL(0, gui_line_data_valid (
                       NULL, gui_buffers->own_lines->last_line->data,
                       gui_buffers->own_lines->last_line->data->id));
    LONGS_EQUAL(0, gui_line_data_valid (
                       (struct t_gui_buffer *)0x1,
                       gui_buffers->own_lines->last_line->data,
                       gui_buffers->own_lines->last_line->data->id));
    LONGS_EQUAL(0, gui_line_data_valid (gui_buffers,
                                        (struct t_gui_line_data *)0x1, 0));

    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    line1 = gui_line_new (buffer, -1, 0, 0, NULL, NULL, "line1", -1, NULL);
    CHECK(line1);
    line_data1 = line1->data;
    id1 = line_data1->id;
    LONGS_EQUAL(1, gui_line_add (line1, 0));
    line2 = gui_line_new (buffer, -1, 0, 0, NULL, NULL, "line2", -1, NULL);
    CHECK(line2);
    line_data2 = line2->data;
    id2 = line_data2->id;
    LONGS_EQUAL(1, gui_line_add (line2, 0));

    /* Line not added in buffer. */
    line3 = gui_line_new (buffer, -1, 0, 0, NULL, NULL, "line3", -1, NULL);
    CHECK(line3);

    LONGS_EQUAL(1, gui_line_data_valid (buffer, line_data1, id1));
    LONGS_EQUAL(1, gui_line_data_valid (buffer, line_data2, id2));
    LONGS_EQUAL(0, gui_line_data_valid (buffer, line3->data,
                                        line3->data->id));

    /* Wrong identifier. */
    LONGS_EQUAL(0, gui_line_data_valid (buffer, line_data1, id2));

    /* Line of another buffer. */
    LONGS_EQUAL(0, gui_line_data_valid (gui_buffers, line_data1, id1));

    WEE_LINE_FREE(line3);

    /* Lines removed from buffer. */
    gui_buffer_clear (buffer);
    LONGS_EQUAL(0, gui_line_data_valid (buffer, line_data1, id1));
    LONGS_EQUAL(0, gui_line_data_valid (buffer, line_data2, id2));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_search_by_id
 */

TEST(GuiLine, SearchById)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line1, *line2;

    POINTERS_EQUAL(NULL, gui_line_search_by_id (NULL, -1));
    POINTERS_EQUAL(NULL, gui_line_search_by_id (gui_buffers, -1));
    POINTERS_EQUAL(NULL, gui_line_search_by_id (gui_buffers, LLONG_MAX));

    POINTERS_EQUAL(
        gui_buffers->own_lines->last_line,
        gui_line_search_by_id (gui_buffers,
                               gui_buffers->own_lines->last_line->data->id));

    /* Buffer without any line */
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    POINTERS_EQUAL(NULL, gui_line_search_by_id (buffer, 0));
    POINTERS_EQUAL(NULL, gui_line_search_by_id (buffer, 100));

    /* Buffer with two lines, with a gap between the two identifiers */
    line1 = gui_line_new_with_id (buffer, 100, -1, 0, 0,
                                  NULL, NULL, "line1", -1, NULL);
    CHECK(line1);
    gui_line_add (line1, 0);
    line2 = gui_line_new_with_id (buffer, 200, -1, 0, 0,
                                  NULL, NULL, "line2", -1, NULL);
    CHECK(line2);
    gui_line_add (line2, 0);

    POINTERS_EQUAL(line1, gui_line_search_by_id (buffer, 100));
    POINTERS_EQUAL(line2, gui_line_search_by_id (buffer, 200));

    /* The search is stopped as soon as a lower identifier is found. */
    POINTERS_EQUAL(NULL, gui_line_search_by_id (buffer, 150));
    POINTERS_EQUAL(NULL, gui_line_search_by_id (buffer, 50));
    POINTERS_EQUAL(NULL, gui_line_search_by_id (buffer, 300));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_search_text
 */

TEST(GuiLine, SearchText)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line, *line2;
    regex_t regex;

    buffer = gui_buffer_new_user ("test_search_text",
                                  GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    line = gui_line_new (buffer, -1, 0, 0, "tag1", "Alice",
                         "Hello \x19" "01World", 0, NULL);
    CHECK(line);

    /* No text searched. */
    LONGS_EQUAL(0, gui_line_search_text (buffer, NULL));
    LONGS_EQUAL(0, gui_line_search_text (buffer, line));

    /* Search in message (default), case-insensitive. */
    gui_buffer_set (buffer, "input", "world");
    buffer->text_search_where = GUI_BUFFER_SEARCH_IN_MESSAGE;
    buffer->text_search_exact = 0;
    buffer->text_search_regex = 0;
    LONGS_EQUAL(1, gui_line_search_text (buffer, line));
    buffer->text_search_exact = 1;
    LONGS_EQUAL(0, gui_line_search_text (buffer, line));
    gui_buffer_set (buffer, "input", "World");
    LONGS_EQUAL(1, gui_line_search_text (buffer, line));

    /* Text in prefix only. */
    gui_buffer_set (buffer, "input", "Alice");
    LONGS_EQUAL(0, gui_line_search_text (buffer, line));
    buffer->text_search_where = GUI_BUFFER_SEARCH_IN_PREFIX;
    LONGS_EQUAL(1, gui_line_search_text (buffer, line));
    buffer->text_search_exact = 0;
    gui_buffer_set (buffer, "input", "alice");
    LONGS_EQUAL(1, gui_line_search_text (buffer, line));
    gui_buffer_set (buffer, "input", "bob");
    LONGS_EQUAL(0, gui_line_search_text (buffer, line));

    /* Line without prefix. */
    line2 = gui_line_new (buffer, -1, 0, 0, NULL, NULL, "test", 0, NULL);
    CHECK(line2);
    gui_buffer_set (buffer, "input", "test");
    LONGS_EQUAL(0, gui_line_search_text (buffer, line2));
    buffer->text_search_where = GUI_BUFFER_SEARCH_IN_PREFIX
        | GUI_BUFFER_SEARCH_IN_MESSAGE;
    LONGS_EQUAL(1, gui_line_search_text (buffer, line2));
    WEE_LINE_FREE(line2);

    /* Search in tags displayed with the message. */
    buffer->text_search_where = GUI_BUFFER_SEARCH_IN_MESSAGE;
    gui_buffer_set (buffer, "input", "tag1");
    LONGS_EQUAL(0, gui_line_search_text (buffer, line));
    gui_chat_display_tags = 1;
    LONGS_EQUAL(1, gui_line_search_text (buffer, line));
    gui_chat_display_tags = 0;

    /* Search with a regex. */
    LONGS_EQUAL(0, regcomp (&regex, "^Hel+o W", REG_EXTENDED | REG_NOSUB));
    gui_buffer_set (buffer, "input", "^Hel+o W");
    buffer->text_search_regex = 1;
    buffer->text_search_regex_compiled = NULL;
    LONGS_EQUAL(0, gui_line_search_text (buffer, line));
    buffer->text_search_regex_compiled = &regex;
    LONGS_EQUAL(1, gui_line_search_text (buffer, line));
    buffer->text_search_where = GUI_BUFFER_SEARCH_IN_PREFIX;
    LONGS_EQUAL(0, gui_line_search_text (buffer, line));
    regfree (&regex);
    LONGS_EQUAL(0, regcomp (&regex, "^Al", REG_EXTENDED | REG_NOSUB));
    LONGS_EQUAL(1, gui_line_search_text (buffer, line));
    regfree (&regex);
    buffer->text_search_regex_compiled = NULL;
    buffer->text_search_regex = 0;

    WEE_LINE_FREE(line);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_match_regex
 */

TEST(GuiLine, MatchRegex)
{
    struct t_gui_line_data line_data;
    regex_t regex_prefix, regex_message;

    memset (&line_data, 0, sizeof (line_data));
    LONGS_EQUAL(0, regcomp (&regex_prefix, "^al", REG_EXTENDED | REG_NOSUB));
    LONGS_EQUAL(0, regcomp (&regex_message, "o w", REG_EXTENDED | REG_NOSUB));

    LONGS_EQUAL(0, gui_line_match_regex (NULL, &regex_prefix,
                                         &regex_message));
    LONGS_EQUAL(0, gui_line_match_regex (&line_data, NULL, NULL));

    /* Line without prefix and message. */
    LONGS_EQUAL(0, gui_line_match_regex (&line_data, &regex_prefix, NULL));
    LONGS_EQUAL(0, gui_line_match_regex (&line_data, NULL, &regex_message));

    /* Line with prefix and message (with colors). */
    line_data.prefix = (char *)"alice";
    line_data.message = (char *)"hello \x19" "01world";
    LONGS_EQUAL(1, gui_line_match_regex (&line_data, &regex_prefix, NULL));
    LONGS_EQUAL(1, gui_line_match_regex (&line_data, NULL, &regex_message));
    LONGS_EQUAL(1, gui_line_match_regex (&line_data, &regex_prefix,
                                         &regex_message));

    /* Prefix or message not matching. */
    line_data.prefix = (char *)"bob";
    LONGS_EQUAL(0, gui_line_match_regex (&line_data, &regex_prefix,
                                         &regex_message));
    LONGS_EQUAL(1, gui_line_match_regex (&line_data, NULL, &regex_message));
    line_data.prefix = (char *)"alice";
    line_data.message = (char *)"test";
    LONGS_EQUAL(0, gui_line_match_regex (&line_data, &regex_prefix,
                                         &regex_message));
    LONGS_EQUAL(1, gui_line_match_regex (&line_data, &regex_prefix, NULL));

    regfree (&regex_prefix);
    regfree (&regex_message);
}

/*
 * Test functions:
 *   gui_line_has_tag_no_filter
 */

TEST(GuiLine, HasTagNoFilter)
{
    struct t_gui_line_data line_data;

    memset (&line_data, 0, sizeof (line_data));

    LONGS_EQUAL(0, gui_line_has_tag_no_filter (NULL));
    LONGS_EQUAL(0, gui_line_has_tag_no_filter (&line_data));

    gui_line_tags_alloc (&line_data, "tag1,tag2");
    LONGS_EQUAL(0, gui_line_has_tag_no_filter (&line_data));
    gui_line_tags_free (&line_data);

    gui_line_tags_alloc (&line_data, "tag1,no_filter");
    LONGS_EQUAL(1, gui_line_has_tag_no_filter (&line_data));
    gui_line_tags_free (&line_data);

    gui_line_tags_alloc (&line_data, "tag1,no_filter,tag2");
    LONGS_EQUAL(1, gui_line_has_tag_no_filter (&line_data));
    gui_line_tags_free (&line_data);
}

/*
 * Test functions:
 *   gui_line_match_tags
 */

TEST(GuiLine, MatchTags)
{
    struct t_gui_line_data line_data;
    char ***tags_array;
    int tags_count;

    /* Line without tags */
    WEE_LINE_MATCH_TAGS(0, NULL, NULL);
    WEE_LINE_MATCH_TAGS(0, NULL, "irc_join");
    WEE_LINE_MATCH_TAGS(0, NULL, "!*");
    WEE_LINE_MATCH_TAGS(1, NULL, "!irc_join");
    WEE_LINE_MATCH_TAGS(1, NULL, "*");

    /* Line with one tag */
    WEE_LINE_MATCH_TAGS(0, "irc_join", NULL);
    WEE_LINE_MATCH_TAGS(0, "irc_join", "irc_quit");
    WEE_LINE_MATCH_TAGS(0, "irc_join", "!*");
    WEE_LINE_MATCH_TAGS(1, "irc_join", "irc_join,irc_quit");
    WEE_LINE_MATCH_TAGS(1, "irc_join", "*");
    WEE_LINE_MATCH_TAGS(1, "irc_join", "irc_quit,*");

    /* Line with two tags */
    WEE_LINE_MATCH_TAGS(0, "irc_join,nick_test", NULL);
    WEE_LINE_MATCH_TAGS(0, "irc_join,nick_test", "irc_quit");
    WEE_LINE_MATCH_TAGS(0, "irc_join,nick_test", "irc_part,irc_quit");
    WEE_LINE_MATCH_TAGS(0, "irc_join,nick_test", "irc_join+nick_xxx,irc_quit");
    WEE_LINE_MATCH_TAGS(0, "irc_join,nick_test", "!irc_join,!irc_quit");
    WEE_LINE_MATCH_TAGS(1, "irc_join,nick_test", "*");
    WEE_LINE_MATCH_TAGS(1, "irc_join,nick_test", "irc_quit,*");
    WEE_LINE_MATCH_TAGS(1, "irc_join,nick_test", "!irc_quit");
    WEE_LINE_MATCH_TAGS(1, "irc_join,nick_test", "irc_join+nick_test,irc_quit");
    WEE_LINE_MATCH_TAGS(1, "irc_join,nick_test", "nick_test,irc_quit");
    WEE_LINE_MATCH_TAGS(1, "irc_join,nick_test", "!irc_quit,!irc_302,!irc_notice");
    WEE_LINE_MATCH_TAGS(1, "irc_join,nick_test", "!irc_quit+!irc_302+!irc_notice");
}

/*
 * Test functions:
 *   gui_line_search_tag_starting_with
 */

TEST(GuiLine, SearchTagStartingWith)
{
    struct t_gui_line line;

    memset (&line, 0, sizeof (line));
    line.data = (struct t_gui_line_data *)calloc (1, sizeof (struct t_gui_line_data));
    gui_line_tags_alloc (line.data, NULL);

    STRCMP_EQUAL(NULL, gui_line_search_tag_starting_with (NULL, NULL));
    STRCMP_EQUAL(NULL, gui_line_search_tag_starting_with (NULL, "abc"));
    STRCMP_EQUAL(NULL, gui_line_search_tag_starting_with (&line, NULL));

    STRCMP_EQUAL(NULL, gui_line_search_tag_starting_with (&line, "abc"));

    gui_line_tags_alloc (line.data, "tag1,word2,last3");

    STRCMP_EQUAL(NULL, gui_line_search_tag_starting_with (&line, "abc"));
    STRCMP_EQUAL("tag1", gui_line_search_tag_starting_with (&line, "t"));
    STRCMP_EQUAL("tag1", gui_line_search_tag_starting_with (&line, "tag"));
    STRCMP_EQUAL("word2", gui_line_search_tag_starting_with (&line, "w"));
    STRCMP_EQUAL("word2", gui_line_search_tag_starting_with (&line, "word"));
    STRCMP_EQUAL("last3", gui_line_search_tag_starting_with (&line, "l"));
    STRCMP_EQUAL("last3", gui_line_search_tag_starting_with (&line, "last"));

    gui_line_tags_free (line.data);

    free (line.data);
}

/*
 * Test functions:
 *   gui_line_get_nick_tag
 */

TEST(GuiLine, GetNickTag)
{
    struct t_gui_line line;

    memset (&line, 0, sizeof (line));
    line.data = (struct t_gui_line_data *)calloc (1, sizeof (struct t_gui_line_data));
    gui_line_tags_alloc (line.data, NULL);

    STRCMP_EQUAL(NULL, gui_line_get_nick_tag (NULL));

    STRCMP_EQUAL(NULL, gui_line_get_nick_tag (&line));

    gui_line_tags_alloc (line.data, "tag1,tag2,tag3");
    STRCMP_EQUAL(NULL, gui_line_get_nick_tag (&line));
    gui_line_tags_free (line.data);

    gui_line_tags_alloc (line.data, "tag1,tag2,nick_jdoe,tag3");
    STRCMP_EQUAL("jdoe", gui_line_get_nick_tag (&line));
    gui_line_tags_free (line.data);

    free (line.data);
}

/*
 * Test functions:
 *   gui_line_has_highlight
 */

TEST(GuiLine, HasHighlight)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line;

    buffer = gui_buffer_new_user ("test_highlight", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    gui_buffer_set (buffer, "highlight_words", "alice,example");

    /* No highlight */
    line = gui_line_new (buffer, -1, 0, 0, "nick_bob", "bob", "test", 0, NULL);
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);

    /* Highlight on a word in message */
    line = gui_line_new (buffer, -1, 0, 0, "nick_bob", "bob", "hi alice",
                         0, NULL);
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);

    /* Highlight disabled with tag "no_highlight" */
    line = gui_line_new (buffer, -1, 0, 0, "nick_bob,no_highlight", "bob",
                         "hi alice", 0, NULL);
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);

    /* Action: nick at beginning of message is skipped */
    line = gui_line_new (buffer, -1, 0, 0, "irc_action,nick_alice", " *",
                         "alice is testing", 0, NULL);
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);
    line = gui_line_new (buffer, -1, 0, 0, "irc_action,nick_alice", " *",
                         "@alice is testing", 0, NULL);
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);
    line = gui_line_new (buffer, -1, 0, 0, "irc_action,nick_bob", " *",
                         "bob says hi to alice", 0, NULL);
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);

    /* Host between parentheses at beginning of message is skipped */
    line = gui_line_new (buffer, -1, 0, 0,
                         "irc_notice,nick_bob,host_user@example.com", "-bob-",
                         "(user@example.com) test", 0, NULL);
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);
    line = gui_line_new (buffer, -1, 0, 0,
                         "irc_notice,nick_bob,host_user@example.com", "-bob-",
                         "(user@example.com) hi alice", 0, NULL);
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);

    /* Host not skipped if not at beginning or without parentheses */
    line = gui_line_new (buffer, -1, 0, 0,
                         "irc_notice,nick_bob,host_user@example.com", "-bob-",
                         "test (user@example.com)", 0, NULL);
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);
    line = gui_line_new (buffer, -1, 0, 0,
                         "irc_notice,nick_bob,host_user@example.com", "-bob-",
                         "user@example.com test", 0, NULL);
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);

    /* Host skipped once only */
    line = gui_line_new (buffer, -1, 0, 0,
                         "irc_notice,nick_bob,host_user@example.com", "-bob-",
                         "(user@example.com) (user@example.com) test",
                         0, NULL);
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    gui_line_free_data (line);
    free (line);

    /* Highlight disabled by a regex (global option, buffer property). */
    line = gui_line_new (buffer, -1, 0, 0, "nick_bob", "bob",
                         "hi alice, no hl", 0, NULL);
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    config_file_option_set (config_look_highlight_disable_regex, "no hl", 1);
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    config_file_option_reset (config_look_highlight_disable_regex, 1);
    gui_buffer_set (buffer, "highlight_disable_regex", "no hl");
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    gui_buffer_set (buffer, "highlight_disable_regex", "");
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    WEE_LINE_FREE(line);

    /* Highlight forced by a tag (global option, buffer property). */
    line = gui_line_new (buffer, -1, 0, 0, "nick_bob,tag_hl", "bob",
                         "test", 0, NULL);
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    config_file_option_set (config_look_highlight_tags, "tag_hl", 1);
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    config_file_option_reset (config_look_highlight_tags, 1);
    gui_buffer_set (buffer, "highlight_tags", "tag_hl");
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    gui_buffer_set (buffer, "highlight_tags", "");
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    WEE_LINE_FREE(line);

    /* Highlight restricted to some tags. */
    line = gui_line_new (buffer, -1, 0, 0, "nick_bob", "bob", "hi alice",
                         0, NULL);
    gui_buffer_set (buffer, "highlight_tags_restrict", "irc_privmsg");
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    gui_buffer_set (buffer, "highlight_tags_restrict", "nick_bob");
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    gui_buffer_set (buffer, "highlight_tags_restrict", "");
    WEE_LINE_FREE(line);

    /* Highlight with a regex (global option, buffer property). */
    line = gui_line_new (buffer, -1, 0, 0, "nick_bob", "bob",
                         "hi carol", 0, NULL);
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    config_file_option_set (config_look_highlight_regex, "car[o]l", 1);
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    config_file_option_reset (config_look_highlight_regex, 1);
    gui_buffer_set (buffer, "highlight_regex", "car[o]l");
    LONGS_EQUAL(1, gui_line_has_highlight (line));
    gui_buffer_set (buffer, "highlight_regex", "");
    LONGS_EQUAL(0, gui_line_has_highlight (line));
    WEE_LINE_FREE(line);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_has_offline_nick
 */

TEST(GuiLine, HasOfflineNick)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line;

    LONGS_EQUAL(0, gui_line_has_offline_nick (NULL));

    buffer = gui_buffer_new_user ("test_offline_nick",
                                  GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    /* Empty nicklist: nick is never offline. */
    line = gui_line_new (buffer, -1, 0, 0, "nick_bob", "bob", "test",
                         0, NULL);
    LONGS_EQUAL(0, gui_line_has_offline_nick (line));

    CHECK(gui_nicklist_add_nick (buffer, NULL, "alice", NULL, NULL, NULL,
                                 1));

    /* Nick not in nicklist. */
    LONGS_EQUAL(1, gui_line_has_offline_nick (line));
    WEE_LINE_FREE(line);

    /* Nick in nicklist. */
    line = gui_line_new (buffer, -1, 0, 0, "nick_alice", "alice", "test",
                         0, NULL);
    LONGS_EQUAL(0, gui_line_has_offline_nick (line));
    WEE_LINE_FREE(line);

    /* No nick in line. */
    line = gui_line_new (buffer, -1, 0, 0, "tag1", "alice", "test",
                         0, NULL);
    LONGS_EQUAL(0, gui_line_has_offline_nick (line));
    WEE_LINE_FREE(line);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_is_action
 */

TEST(GuiLine, IsAction)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line;

    buffer = gui_buffer_new_user ("test_is_action",
                                  GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    line = gui_line_new (buffer, -1, 0, 0, NULL, " *", "test", 0, NULL);
    LONGS_EQUAL(0, gui_line_is_action (line));
    WEE_LINE_FREE(line);

    line = gui_line_new (buffer, -1, 0, 0, "tag1,action,actionx,x_actionx",
                         " *", "test", 0, NULL);
    LONGS_EQUAL(0, gui_line_is_action (line));
    WEE_LINE_FREE(line);

    line = gui_line_new (buffer, -1, 0, 0, "_action", " *", "test", 0, NULL);
    LONGS_EQUAL(1, gui_line_is_action (line));
    WEE_LINE_FREE(line);

    line = gui_line_new (buffer, -1, 0, 0, "tag1,irc_action,nick_alice",
                         " *", "alice is testing", 0, NULL);
    LONGS_EQUAL(1, gui_line_is_action (line));
    WEE_LINE_FREE(line);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_compute_buffer_max_length
 */

TEST(GuiLine, ComputeBufferMaxLength)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_compute_prefix_max_length
 */

TEST(GuiLine, ComputePrefixMaxLength)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_add_to_list
 */

TEST(GuiLine, AddToList)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_data_free
 *   gui_line_free_data
 */

TEST(GuiLine, FreeData)
{
    struct t_gui_line *line;

    gui_line_data_free (NULL);

    line = gui_line_new (gui_buffers, -1, 0, 0, "tag1,tag2",
                         "prefix", "message", -1, NULL);
    CHECK(line);
    CHECK(line->data);
    gui_line_data_free (line->data);
    free (line);

    line = gui_line_new (gui_buffers, -1, 0, 0, "tag1,tag2",
                         "prefix", "message", -1, NULL);
    CHECK(line);
    gui_line_free_data (line);
    POINTERS_EQUAL(NULL, line->data);
    free (line);
}

/*
 * Test functions:
 *   gui_line_remove_from_list
 */

TEST(GuiLine, RemoveFromList)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_mixed_add
 */

TEST(GuiLine, MixedAdd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_mixed_free_buffer
 */

TEST(GuiLine, MixedFreeBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_mixed_free_all
 */

TEST(GuiLine, MixedFreeAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_remove
 *   gui_line_free
 */

TEST(GuiLine, Free)
{
    struct t_gui_buffer *buffer1, *buffer2;
    struct t_gui_line *ptr_line;
    struct t_gui_line_data *ptr_line_data;

    POINTERS_EQUAL(NULL, gui_line_remove (NULL, NULL));
    POINTERS_EQUAL(NULL, gui_line_remove (gui_buffers, NULL));
    gui_line_free (NULL, NULL);
    gui_line_free (gui_buffers, NULL);

    buffer1 = gui_buffer_new_user ("test_free_1", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer1);
    buffer2 = gui_buffer_new_user ("test_free_2", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer2);
    gui_chat_printf (buffer1, "line 1");
    gui_chat_printf (buffer1, "line 2");
    gui_chat_printf (buffer1, "line 3");
    gui_chat_printf (buffer2, "line 4");
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(3, buffer1->own_lines->lines_count);
    LONGS_EQUAL(4, buffer1->mixed_lines->lines_count);

    /* Remove last line: data is not freed. */
    ptr_line = buffer1->own_lines->last_line;
    ptr_line_data = gui_line_remove (buffer1, ptr_line);
    CHECK(ptr_line_data);
    STRCMP_EQUAL("line 3", ptr_line_data->message);
    LONGS_EQUAL(2, buffer1->own_lines->lines_count);
    LONGS_EQUAL(3, buffer1->mixed_lines->lines_count);
    STRCMP_EQUAL("line 2", buffer1->own_lines->last_line->data->message);
    for (ptr_line = buffer1->mixed_lines->first_line; ptr_line;
         ptr_line = ptr_line->next_line)
    {
        CHECK(ptr_line->data != ptr_line_data);
    }
    gui_line_data_free (ptr_line_data);

    /* Free first line. */
    gui_line_free (buffer1, buffer1->own_lines->first_line);
    LONGS_EQUAL(1, buffer1->own_lines->lines_count);
    LONGS_EQUAL(2, buffer1->mixed_lines->lines_count);
    STRCMP_EQUAL("line 2", buffer1->own_lines->first_line->data->message);

    gui_buffer_close (buffer2);
    gui_buffer_close (buffer1);
}

/*
 * Test functions:
 *   gui_line_free_all
 */

TEST(GuiLine, FreeAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_free_older
 */

TEST(GuiLine, FreeOlder)
{
    struct t_gui_buffer *buffer;

    LONGS_EQUAL(0, gui_line_free_older (NULL, 0));

    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    /* Lines are not sorted by date. */
    gui_chat_printf_datetime_tags (buffer, 3000, 0, NULL, "line 1");
    gui_chat_printf_datetime_tags (buffer, 1000, 0, NULL, "line 2");
    gui_chat_printf_datetime_tags (buffer, 2000, 500000, NULL, "line 3");
    gui_chat_printf_datetime_tags (buffer, 2000, 0, NULL, "line 4");
    gui_chat_printf_datetime_tags (buffer, 4000, 0, NULL, "line 5");
    LONGS_EQUAL(5, buffer->own_lines->lines_count);

    /* No line older than this date. */
    LONGS_EQUAL(0, gui_line_free_older (buffer, 0));
    LONGS_EQUAL(0, gui_line_free_older (buffer, 1000000000LL));
    LONGS_EQUAL(5, buffer->own_lines->lines_count);

    /* Lines with a date strictly lower than 2000.5 are deleted. */
    LONGS_EQUAL(2, gui_line_free_older (buffer, 2000500000LL));
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    STRCMP_EQUAL("line 1", buffer->own_lines->first_line->data->message);
    STRCMP_EQUAL("line 3",
                 buffer->own_lines->first_line->next_line->data->message);
    STRCMP_EQUAL("line 5", buffer->own_lines->last_line->data->message);

    /* All lines are deleted. */
    LONGS_EQUAL(3, gui_line_free_older (buffer, 5000000000LL));
    LONGS_EQUAL(0, buffer->own_lines->lines_count);
    POINTERS_EQUAL(NULL, buffer->own_lines->first_line);
    POINTERS_EQUAL(NULL, buffer->own_lines->last_line);

    gui_buffer_close (buffer);

    /* Buffer with free content: nothing is deleted. */
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);
    gui_chat_printf_y (buffer, 0, "line 1");
    LONGS_EQUAL(1, buffer->own_lines->lines_count);
    LONGS_EQUAL(0, gui_line_free_older (buffer, 5000000000LL));
    LONGS_EQUAL(1, buffer->own_lines->lines_count);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_get_max_notify_level
 */

TEST(GuiLine, GetMaxNotifyLevel)
{
    struct t_gui_line line;

    memset (&line, 0, sizeof (line));
    line.data = (struct t_gui_line_data *)calloc (1, sizeof (struct t_gui_line_data));
    line.data->buffer = gui_buffers;
    gui_line_tags_alloc (line.data, NULL);

    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, gui_line_get_max_notify_level (&line));

    gui_line_tags_alloc (line.data, "nick_alice");
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, gui_line_get_max_notify_level (&line));
    gui_line_tags_free (line.data);

    gui_buffer_set_hotlist_max_level_nicks (gui_buffers, "alice:3");
    gui_line_tags_alloc (line.data, "nick_alice");
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, gui_line_get_max_notify_level (&line));
    gui_line_tags_free (line.data);

    gui_buffer_set_hotlist_max_level_nicks (gui_buffers, "alice:2");
    gui_line_tags_alloc (line.data, "nick_alice");
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, gui_line_get_max_notify_level (&line));
    gui_line_tags_free (line.data);

    gui_buffer_set_hotlist_max_level_nicks (gui_buffers, "alice:1");
    gui_line_tags_alloc (line.data, "nick_alice");
    LONGS_EQUAL(GUI_HOTLIST_MESSAGE, gui_line_get_max_notify_level (&line));
    gui_line_tags_free (line.data);

    gui_buffer_set_hotlist_max_level_nicks (gui_buffers, "alice:0");
    gui_line_tags_alloc (line.data, "nick_alice");
    LONGS_EQUAL(GUI_HOTLIST_LOW, gui_line_get_max_notify_level (&line));
    gui_line_tags_free (line.data);

    gui_buffer_set_hotlist_max_level_nicks (gui_buffers, "alice:-1");
    gui_line_tags_alloc (line.data, "nick_alice");
    LONGS_EQUAL(-1, gui_line_get_max_notify_level (&line));
    gui_line_tags_free (line.data);

    gui_buffer_set_hotlist_max_level_nicks (gui_buffers, NULL);

    free (line.data);
}

/*
 * Test functions:
 *   gui_line_set_notify_level
 */

TEST(GuiLine, SetNotifyLevel)
{
    struct t_gui_line line;

    memset (&line, 0, sizeof (line));
    line.data = (struct t_gui_line_data *)calloc (1, sizeof (struct t_gui_line_data));
    line.data->buffer = gui_buffers;
    gui_line_tags_alloc (line.data, NULL);

    line.data->notify_level = 99;
    gui_line_set_notify_level (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(GUI_HOTLIST_LOW, line.data->notify_level);

    /* Notify: none */
    line.data->notify_level = 99;
    gui_line_tags_alloc (line.data, "notify_none");
    gui_line_set_notify_level (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(-1, line.data->notify_level);
    gui_line_tags_free (line.data);

    /* Notify: message */
    line.data->notify_level = 99;
    gui_line_tags_alloc (line.data, "notify_message");
    gui_line_set_notify_level (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(GUI_HOTLIST_MESSAGE, line.data->notify_level);
    gui_line_tags_free (line.data);

    /* Notify: private */
    line.data->notify_level = 99;
    gui_line_tags_alloc (line.data, "notify_private");
    gui_line_set_notify_level (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, line.data->notify_level);
    gui_line_tags_free (line.data);

    /* Notify: highlight */
    line.data->notify_level = 99;
    gui_line_tags_alloc (line.data, "notify_highlight");
    gui_line_set_notify_level (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, line.data->notify_level);
    gui_line_tags_free (line.data);

    /* Notify: highlight, max: private */
    line.data->notify_level = 99;
    gui_line_tags_alloc (line.data, "notify_highlight");
    gui_line_set_notify_level (&line, GUI_HOTLIST_PRIVATE);
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, line.data->notify_level);
    gui_line_tags_free (line.data);

    /* Notify: highlight, max: message */
    line.data->notify_level = 99;
    gui_line_tags_alloc (line.data, "notify_highlight");
    gui_line_set_notify_level (&line, GUI_HOTLIST_MESSAGE);
    LONGS_EQUAL(GUI_HOTLIST_MESSAGE, line.data->notify_level);
    gui_line_tags_free (line.data);

    /* Notify: highlight, max: low */
    line.data->notify_level = 99;
    gui_line_tags_alloc (line.data, "notify_highlight");
    gui_line_set_notify_level (&line, GUI_HOTLIST_LOW);
    LONGS_EQUAL(GUI_HOTLIST_LOW, line.data->notify_level);
    gui_line_tags_free (line.data);

    /* Notify: highlight, max: -1 */
    line.data->notify_level = 99;
    gui_line_tags_alloc (line.data, "notify_highlight");
    gui_line_set_notify_level (&line, -1);
    LONGS_EQUAL(-1, line.data->notify_level);
    gui_line_tags_free (line.data);

    free (line.data);
}

/*
 * Test functions:
 *   gui_line_set_highlight
 */

TEST(GuiLine, SetHighlight)
{
    struct t_gui_line line;

    memset (&line, 0, sizeof (line));
    line.data = (struct t_gui_line_data *)calloc (1, sizeof (struct t_gui_line_data));
    line.data->buffer = gui_buffers;
    //line.data->message = strdup ("test");
    gui_line_tags_alloc (line.data, NULL);

    /* Notify: none */
    line.data->notify_level = -1;
    line.data->highlight = -1;
    gui_line_set_highlight (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(0, line.data->highlight);

    /* Notify: low */
    line.data->notify_level = 0;
    line.data->highlight = -1;
    gui_line_set_highlight (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(0, line.data->highlight);

    /* Notify: message */
    line.data->notify_level = 1;
    line.data->highlight = -1;
    gui_line_set_highlight (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(0, line.data->highlight);

    /* Notify: private */
    line.data->notify_level = 2;
    line.data->highlight = -1;
    gui_line_set_highlight (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(0, line.data->highlight);

    /* Notify: highlight */
    line.data->notify_level = 3;
    line.data->highlight = -1;
    gui_line_set_highlight (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(1, line.data->highlight);

    /* Notify: message, max: private */
    line.data->notify_level = 2;
    line.data->highlight = -1;
    gui_line_set_highlight (&line, GUI_HOTLIST_PRIVATE);
    LONGS_EQUAL(0, line.data->highlight);

    /* Notify: message, max: message */
    line.data->notify_level = 1;
    line.data->highlight = -1;
    gui_line_set_highlight (&line, GUI_HOTLIST_MESSAGE);
    LONGS_EQUAL(0, line.data->highlight);

    /* Notify: low, max: low */
    line.data->notify_level = 0;
    line.data->highlight = -1;
    gui_line_set_highlight (&line, GUI_HOTLIST_LOW);
    LONGS_EQUAL(0, line.data->highlight);

    /* Notify: none, max: -1 */
    line.data->notify_level = -1;
    line.data->highlight = -1;
    gui_line_set_highlight (&line, -1);
    LONGS_EQUAL(0, line.data->highlight);

    config_file_option_set (config_look_highlight, "test", 1);

    /* Notify: message, line with highlight */
    line.data->message = strdup ("this is a test");
    line.data->notify_level = 1;
    line.data->highlight = -1;
    gui_line_set_highlight (&line, GUI_HOTLIST_HIGHLIGHT);
    LONGS_EQUAL(1, line.data->highlight);
    free (line.data->message);
    line.data->message = NULL;

    config_file_option_reset (config_look_highlight, 1);

    free (line.data);
}

/*
 * Test functions:
 *   gui_line_generate_id
 */

TEST(GuiLine, GenerateId)
{
    struct t_gui_buffer *buffer;
    long long id;

    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    CHECK(buffer->lines_last_id_assigned == -1LL);

    /* The id is the current date/time, with microseconds precision. */
    id = gui_line_generate_id (buffer);
    CHECK(id > ((long long)(time (NULL) - 1) * 1000000LL));

    /* The generated id does not change the last id assigned in the buffer. */
    CHECK(buffer->lines_last_id_assigned == -1LL);

    /* The id is forced when the last id assigned is in the future. */
    buffer->lines_last_id_assigned = id + 1000000;
    CHECK(gui_line_generate_id (buffer) == id + 1000001);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_get_date_printed
 */

TEST(GuiLine, GetDatePrinted)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line;
    time_t date_printed;
    int date_usec_printed;

    /* No line data: both values are set to 0. */
    date_printed = 123;
    date_usec_printed = 456;
    gui_line_get_date_printed (NULL, &date_printed, &date_usec_printed);
    LONGS_EQUAL(0, date_printed);
    LONGS_EQUAL(0, date_usec_printed);

    /* Buffer with formatted content: the date of print is the identifier. */
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    line = gui_line_new_with_id (buffer, 1786886000123456LL, -1, 0, 0,
                                 NULL, NULL, "message", -1, NULL);
    CHECK(line);
    gui_line_add (line, 0);

    /* Null pointers are allowed. */
    gui_line_get_date_printed (line->data, NULL, NULL);

    gui_line_get_date_printed (line->data, &date_printed, &date_usec_printed);
    LONGS_EQUAL(1786886000, date_printed);
    LONGS_EQUAL(123456, date_usec_printed);

    gui_buffer_close (buffer);

    /* Buffer with free content: there is no date of print. */
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);

    line = gui_line_new (buffer, 5, 0, 0, NULL, NULL, "message", -1, NULL);
    CHECK(line);
    gui_line_add_y (line);

    date_printed = 123;
    date_usec_printed = 456;
    gui_line_get_date_printed (line->data, &date_printed, &date_usec_printed);
    LONGS_EQUAL(0, date_printed);
    LONGS_EQUAL(0, date_usec_printed);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_new_with_id
 */

TEST(GuiLine, NewWithId)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line;

    POINTERS_EQUAL(NULL,
                   gui_line_new_with_id (NULL, 123, 0, 0, 0,
                                         NULL, NULL, NULL, -1, NULL));

    /* Buffer with formatted content: the id received is used. */
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    line = gui_line_new_with_id (buffer, 123, -1, 0, 0,
                                 NULL, NULL, "message", -1, NULL);
    CHECK(line);
    CHECK(line->data->id == 123LL);
    CHECK(buffer->lines_last_id_assigned == 123LL);
    gui_line_add (line, 0);

    /*
     * An id lower than or equal to the last one assigned is increased, so that
     * the ids stay unique and sorted in the buffer.
     */
    line = gui_line_new_with_id (buffer, 12, -1, 0, 0,
                                 NULL, NULL, "message", -1, NULL);
    CHECK(line);
    CHECK(line->data->id == 124LL);
    CHECK(buffer->lines_last_id_assigned == 124LL);
    gui_line_add (line, 0);

    line = gui_line_new_with_id (buffer, 124, -1, 0, 0,
                                 NULL, NULL, "message", -1, NULL);
    CHECK(line);
    CHECK(line->data->id == 125LL);
    CHECK(buffer->lines_last_id_assigned == 125LL);
    gui_line_add (line, 0);

    gui_buffer_close (buffer);

    /* Buffer with free content: the id received is ignored, "y" is used. */
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);

    line = gui_line_new_with_id (buffer, 123, 5, 0, 0,
                                 NULL, NULL, "message", -1, NULL);
    CHECK(line);
    CHECK(line->data->id == 5LL);
    CHECK(line->data->y == 5);
    CHECK(buffer->lines_last_id_assigned == -1LL);
    gui_line_add_y (line);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_new
 */

TEST(GuiLine, New)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line1, *line2, *line3, *line4;
    struct timeval date_printed, date;
    long long last_id;
    char *str_time;

    gettimeofday (&date_printed, NULL);
    date.tv_sec = date_printed.tv_sec - 1;
    date.tv_usec = date_printed.tv_usec;
    str_time = gui_chat_get_time_string (date.tv_sec, date.tv_usec, 0);

    POINTERS_EQUAL(NULL,
                   gui_line_new (
                       NULL, 0,
                       date.tv_sec, date.tv_usec,
                       NULL, NULL, NULL, -1, NULL));

    /* Create a new test buffer (formatted content). */
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    line1 = gui_line_new (buffer,
                          0,
                          date.tv_sec, date.tv_usec,
                          NULL, NULL, NULL, -1, NULL);
    CHECK(line1);
    CHECK(line1->data);
    POINTERS_EQUAL(NULL, line1->prev_line);
    POINTERS_EQUAL(NULL, line1->next_line);
    POINTERS_EQUAL(buffer, line1->data->buffer);
    CHECK(line1->data->id > 0LL);
    CHECK(line1->data->id == buffer->lines_last_id_assigned);
    LONGS_EQUAL(-1, line1->data->y);
    LONGS_EQUAL(date.tv_sec, line1->data->date);
    LONGS_EQUAL(date.tv_usec, line1->data->date_usec);
    STRCMP_EQUAL(str_time, line1->data->str_time);
    LONGS_EQUAL(0, line1->data->tags_count);
    POINTERS_EQUAL(NULL, line1->data->tags_array);
    LONGS_EQUAL(1, line1->data->displayed);
    LONGS_EQUAL(GUI_HOTLIST_LOW, line1->data->notify_level);
    LONGS_EQUAL(0, line1->data->highlight);
    LONGS_EQUAL(0, line1->data->refresh_needed);
    STRCMP_EQUAL("", line1->data->prefix);
    LONGS_EQUAL(0, line1->data->prefix_length);
    STRCMP_EQUAL("", line1->data->message);
    gui_line_add (line1, 1);
    POINTERS_EQUAL(NULL, line1->prev_line);
    POINTERS_EQUAL(NULL, line1->next_line);

    line2 = gui_line_new (buffer,
                          0,
                          date.tv_sec, date.tv_usec,
                          "tag1,tag2,tag3",
                          "prefix", "message", -1, NULL);
    CHECK(line2);
    CHECK(line2->data);
    POINTERS_EQUAL(NULL, line2->prev_line);
    POINTERS_EQUAL(NULL, line2->next_line);
    POINTERS_EQUAL(buffer, line2->data->buffer);
    CHECK(line2->data->id > line1->data->id);
    CHECK(line2->data->id == buffer->lines_last_id_assigned);
    LONGS_EQUAL(-1, line2->data->y);
    LONGS_EQUAL(date.tv_sec, line2->data->date);
    LONGS_EQUAL(date.tv_usec, line2->data->date_usec);
    STRCMP_EQUAL(str_time, line2->data->str_time);
    LONGS_EQUAL(3, line2->data->tags_count);
    CHECK(line2->data->tags_array);
    STRCMP_EQUAL("tag1", line2->data->tags_array[0]);
    STRCMP_EQUAL("tag2", line2->data->tags_array[1]);
    STRCMP_EQUAL("tag3", line2->data->tags_array[2]);
    LONGS_EQUAL(1, line2->data->displayed);
    LONGS_EQUAL(GUI_HOTLIST_LOW, line2->data->notify_level);
    LONGS_EQUAL(0, line2->data->highlight);
    LONGS_EQUAL(0, line2->data->refresh_needed);
    STRCMP_EQUAL("prefix", line2->data->prefix);
    LONGS_EQUAL(6, line2->data->prefix_length);
    STRCMP_EQUAL("message", line2->data->message);
    gui_line_add (line2, 1);
    POINTERS_EQUAL(line1, line2->prev_line);
    POINTERS_EQUAL(NULL, line2->next_line);

    /*
     * Simulate a last assigned id in the future and display 2 lines: the ids
     * must be forced to the next values, so that they stay unique and
     * strictly increasing in the buffer.
     */
    last_id = buffer->lines_last_id_assigned + 1000000;
    buffer->lines_last_id_assigned = last_id;
    line3 = gui_line_new (buffer,
                          0,
                          date.tv_sec, date.tv_usec,
                          NULL, NULL, "test", -1, NULL);
    CHECK(line3);
    CHECK(line3->data->id == last_id + 1);
    line4 = gui_line_new (buffer,
                          0,
                          date.tv_sec, date.tv_usec,
                          NULL, NULL, "test", -1, NULL);
    CHECK(line4);
    CHECK(line4->data->id == last_id + 2);
    CHECK(buffer->lines_last_id_assigned == last_id + 2);

    gui_buffer_close (buffer);

    /* Create a new test buffer (free content). */
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);

    line1 = gui_line_new (buffer,
                          0,
                          date.tv_sec, date.tv_usec,
                          NULL, NULL, NULL, -1, NULL);
    CHECK(line1);
    CHECK(line1->data);
    POINTERS_EQUAL(NULL, line1->prev_line);
    POINTERS_EQUAL(NULL, line1->next_line);
    POINTERS_EQUAL(buffer, line1->data->buffer);
    /* On buffers with free content, the id of a line is its number ("y"). */
    LONGS_EQUAL(0, line1->data->id);
    LONGS_EQUAL(0, line1->data->y);
    CHECK(buffer->lines_last_id_assigned == -1LL);
    LONGS_EQUAL(date.tv_sec, line1->data->date);
    LONGS_EQUAL(date.tv_usec, line1->data->date_usec);
    STRCMP_EQUAL(NULL, line1->data->str_time);
    LONGS_EQUAL(0, line1->data->tags_count);
    POINTERS_EQUAL(NULL, line1->data->tags_array);
    LONGS_EQUAL(1, line1->data->displayed);
    LONGS_EQUAL(GUI_HOTLIST_LOW, line1->data->notify_level);
    LONGS_EQUAL(0, line1->data->highlight);
    LONGS_EQUAL(1, line1->data->refresh_needed);
    STRCMP_EQUAL(NULL, line1->data->prefix);
    LONGS_EQUAL(0, line1->data->prefix_length);
    STRCMP_EQUAL("", line1->data->message);
    gui_line_add (line1, 1);
    POINTERS_EQUAL(NULL, line1->prev_line);
    POINTERS_EQUAL(NULL, line1->next_line);

    line2 = gui_line_new (buffer,
                          3,
                          date.tv_sec, date.tv_usec,
                          "tag1,tag2,tag3",
                          NULL, "message", -1, NULL);
    CHECK(line2);
    CHECK(line2->data);
    POINTERS_EQUAL(NULL, line2->prev_line);
    POINTERS_EQUAL(NULL, line2->next_line);
    POINTERS_EQUAL(buffer, line2->data->buffer);
    LONGS_EQUAL(3, line2->data->id);
    LONGS_EQUAL(3, line2->data->y);
    CHECK(buffer->lines_last_id_assigned == -1LL);
    LONGS_EQUAL(date.tv_sec, line2->data->date);
    LONGS_EQUAL(date.tv_usec, line2->data->date_usec);
    STRCMP_EQUAL(NULL, line2->data->str_time);
    LONGS_EQUAL(3, line2->data->tags_count);
    CHECK(line2->data->tags_array);
    STRCMP_EQUAL("tag1", line2->data->tags_array[0]);
    STRCMP_EQUAL("tag2", line2->data->tags_array[1]);
    STRCMP_EQUAL("tag3", line2->data->tags_array[2]);
    LONGS_EQUAL(1, line2->data->displayed);
    LONGS_EQUAL(GUI_HOTLIST_LOW, line2->data->notify_level);
    LONGS_EQUAL(0, line2->data->highlight);
    LONGS_EQUAL(1, line2->data->refresh_needed);
    STRCMP_EQUAL(NULL, line2->data->prefix);
    LONGS_EQUAL(0, line2->data->prefix_length);
    STRCMP_EQUAL("message", line2->data->message);
    gui_line_add (line2, 1);
    CHECK(line2->prev_line);
    POINTERS_EQUAL(NULL, line2->next_line);

    gui_buffer_close (buffer);

    free (str_time);
}

/*
 * Test functions:
 *   gui_line_hook_update
 */

TEST(GuiLine, HookUpdate)
{
    struct t_gui_buffer *buffer, *buffer2, *buffer_free;
    struct t_gui_line *line;
    struct t_hashtable *hashtable, *hashtable2;
    char str_pointer[64];

    buffer = gui_buffer_new_user ("test_hook_update",
                                  GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    buffer2 = gui_buffer_new_user ("test_hook_update2",
                                   GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer2);
    buffer_free = gui_buffer_new_user ("test_hook_update_free",
                                       GUI_BUFFER_TYPE_FREE);
    CHECK(buffer_free);
    gui_buffer_set (buffer, "highlight_words", "alice");

    hashtable = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(hashtable);
    hashtable2 = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                                WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(hashtable2);
    hashtable_set (hashtable, "str_time", "00:00:01");
    hashtable_set (hashtable, "tags", "tag1");
    hashtable_set (hashtable, "prefix", "bob");
    hashtable_set (hashtable, "message", "test");

    line = gui_line_new (buffer, -1, 1, 0, "tag1", "bob", "test", 0, NULL);
    CHECK(line);
    LONGS_EQUAL(GUI_HOTLIST_LOW, line->data->notify_level);
    LONGS_EQUAL(0, line->data->highlight);

    /* Nothing changed. */
    gui_line_hook_update (line, hashtable, hashtable2);
    POINTERS_EQUAL(buffer, line->data->buffer);
    STRCMP_EQUAL("bob", line->data->prefix);
    STRCMP_EQUAL("test", line->data->message);

    /* Values identical to the current ones: not changed. */
    WEE_HOOK_UPDATE("message", "test");
    STRCMP_EQUAL("test", line->data->message);
    WEE_HOOK_UPDATE("tags", "tag1");
    LONGS_EQUAL(GUI_HOTLIST_LOW, line->data->notify_level);

    /* Buffer by name. */
    WEE_HOOK_UPDATE("buffer_name", "core.test_hook_update2");
    POINTERS_EQUAL(buffer2, line->data->buffer);
    WEE_HOOK_UPDATE("buffer_name", "core.test_hook_update");
    POINTERS_EQUAL(buffer, line->data->buffer);
    WEE_HOOK_UPDATE("buffer_name", "core.xxx");
    POINTERS_EQUAL(buffer, line->data->buffer);
    WEE_HOOK_UPDATE("buffer_name", "core.test_hook_update_free");
    POINTERS_EQUAL(buffer, line->data->buffer);

    /* Buffer by pointer. */
    snprintf (str_pointer, sizeof (str_pointer), "0x%lx",
              (unsigned long)buffer2);
    WEE_HOOK_UPDATE("buffer", str_pointer);
    POINTERS_EQUAL(buffer2, line->data->buffer);
    line->data->buffer = buffer;
    snprintf (str_pointer, sizeof (str_pointer), "0x%lx",
              (unsigned long)buffer_free);
    WEE_HOOK_UPDATE("buffer", str_pointer);
    POINTERS_EQUAL(buffer, line->data->buffer);
    WEE_HOOK_UPDATE("buffer", "0x1");
    POINTERS_EQUAL(buffer, line->data->buffer);
    WEE_HOOK_UPDATE("buffer", "0xzzz");
    POINTERS_EQUAL(buffer, line->data->buffer);
    WEE_HOOK_UPDATE("buffer", "abc");
    POINTERS_EQUAL(buffer, line->data->buffer);

    /* Empty buffer name or pointer: line is deleted (buffer set to NULL). */
    WEE_HOOK_UPDATE("buffer_name", "");
    POINTERS_EQUAL(NULL, line->data->buffer);
    line->data->buffer = buffer;
    WEE_HOOK_UPDATE("buffer", "");
    POINTERS_EQUAL(NULL, line->data->buffer);
    line->data->buffer = buffer;

    /* Field "y": ignored on a buffer with formatted content. */
    WEE_HOOK_UPDATE("y", "5");
    LONGS_EQUAL(-1, line->data->y);

    /* Notify level. */
    WEE_HOOK_UPDATE("notify_level", "2");
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, line->data->notify_level);
    LONGS_EQUAL(0, line->data->highlight);
    WEE_HOOK_UPDATE("notify_level", "4");
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, line->data->notify_level);
    WEE_HOOK_UPDATE("notify_level", "-2");
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, line->data->notify_level);
    WEE_HOOK_UPDATE("notify_level", "abc");
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, line->data->notify_level);
    WEE_HOOK_UPDATE("notify_level", "-1");
    LONGS_EQUAL(-1, line->data->notify_level);
    WEE_HOOK_UPDATE("notify_level", "3");
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, line->data->notify_level);
    LONGS_EQUAL(1, line->data->highlight);

    /* Highlight. */
    WEE_HOOK_UPDATE("highlight", "0");
    LONGS_EQUAL(0, line->data->highlight);
    WEE_HOOK_UPDATE("notify_level", "1");
    WEE_HOOK_UPDATE("highlight", "abc");
    LONGS_EQUAL(0, line->data->highlight);
    WEE_HOOK_UPDATE("highlight", "1");
    LONGS_EQUAL(1, line->data->highlight);
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, line->data->notify_level);
    WEE_HOOK_UPDATE("highlight", "0");
    WEE_HOOK_UPDATE("notify_level", "-1");
    WEE_HOOK_UPDATE("highlight", "1");
    LONGS_EQUAL(1, line->data->highlight);
    LONGS_EQUAL(-1, line->data->notify_level);
    WEE_HOOK_UPDATE("highlight", "0");

    /* Date: time string is updated. */
    WEE_HOOK_UPDATE("date", "1700000000");
    LONGS_EQUAL(1700000000, line->data->date);
    CHECK(line->data->str_time);
    WEE_HOOK_UPDATE("date", "-1");
    LONGS_EQUAL(1700000000, line->data->date);
    WEE_HOOK_UPDATE("date", "abc");
    LONGS_EQUAL(1700000000, line->data->date);
    WEE_HOOK_UPDATE("date_usec", "123456");
    LONGS_EQUAL(123456, line->data->date_usec);
    CHECK(line->data->str_time);
    WEE_HOOK_UPDATE("date_usec", "1000000");
    LONGS_EQUAL(123456, line->data->date_usec);
    WEE_HOOK_UPDATE("date_usec", "-1");
    LONGS_EQUAL(123456, line->data->date_usec);

    /* Time string. */
    WEE_HOOK_UPDATE("str_time", "12:34");
    STRCMP_EQUAL("12:34", line->data->str_time);
    WEE_HOOK_UPDATE("str_time", "00:00:01");
    STRCMP_EQUAL("12:34", line->data->str_time);

    /* Tags: notify level and highlight are updated. */
    WEE_HOOK_UPDATE("tags", "notify_private,nick_bob");
    LONGS_EQUAL(2, line->data->tags_count);
    STRCMP_EQUAL("notify_private", line->data->tags_array[0]);
    STRCMP_EQUAL("nick_bob", line->data->tags_array[1]);
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, line->data->notify_level);
    LONGS_EQUAL(0, line->data->highlight);
    LONGS_EQUAL(1, line->data->displayed);
    WEE_HOOK_UPDATE("tags", "notify_highlight");
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, line->data->notify_level);
    LONGS_EQUAL(1, line->data->highlight);
    WEE_HOOK_UPDATE("tags", "");
    LONGS_EQUAL(0, line->data->tags_count);
    LONGS_EQUAL(GUI_HOTLIST_LOW, line->data->notify_level);
    LONGS_EQUAL(0, line->data->highlight);

    /* Tags and notify level updated: notify level is kept. */
    hashtable_remove_all (hashtable2);
    hashtable_set (hashtable2, "tags", "notify_private");
    hashtable_set (hashtable2, "notify_level", "1");
    gui_line_hook_update (line, hashtable, hashtable2);
    LONGS_EQUAL(GUI_HOTLIST_MESSAGE, line->data->notify_level);

    /* Prefix. */
    WEE_HOOK_UPDATE("prefix", "\x19" "01alice");
    STRCMP_EQUAL("\x19" "01alice", line->data->prefix);
    LONGS_EQUAL(5, line->data->prefix_length);
    WEE_HOOK_UPDATE("prefix", "");
    STRCMP_EQUAL("", line->data->prefix);
    LONGS_EQUAL(0, line->data->prefix_length);

    /* Message: only the first line is kept if input is not multiline. */
    WEE_HOOK_UPDATE("message", "line1\nline2");
    STRCMP_EQUAL("line1", line->data->message);
    gui_buffer_set (buffer, "input_multiline", "1");
    WEE_HOOK_UPDATE("message", "line1\nline2");
    STRCMP_EQUAL("line1\nline2", line->data->message);
    gui_buffer_set (buffer, "input_multiline", "0");

    /* Highlight computed with the new tags and message. */
    hashtable_remove_all (hashtable2);
    hashtable_set (hashtable2, "tags", "notify_message");
    hashtable_set (hashtable2, "message", "hello alice");
    gui_line_hook_update (line, hashtable, hashtable2);
    LONGS_EQUAL(1, line->data->highlight);
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, line->data->notify_level);

    WEE_LINE_FREE(line);

    /* Field "y" on a buffer with free content. */
    line = gui_line_new (buffer_free, 3, 0, 0, NULL, NULL, "test", 0, NULL);
    CHECK(line);
    LONGS_EQUAL(3, line->data->y);
    WEE_HOOK_UPDATE("y", "5");
    LONGS_EQUAL(5, line->data->y);
    WEE_HOOK_UPDATE("y", "-1");
    LONGS_EQUAL(5, line->data->y);
    WEE_HOOK_UPDATE("y", "abc");
    LONGS_EQUAL(5, line->data->y);
    WEE_LINE_FREE(line);

    hashtable_free (hashtable);
    hashtable_free (hashtable2);
    gui_buffer_close (buffer_free);
    gui_buffer_close (buffer2);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_add
 */

TEST(GuiLine, Add)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *line1, *line2, *line3;
    struct timeval date_printed, date;

    gettimeofday (&date_printed, NULL);
    date.tv_sec = date_printed.tv_sec;
    date.tv_usec = date_printed.tv_usec;

    /* Make the hotlist "add conditions" always true for this test. */
    config_file_option_set (config_look_hotlist_add_conditions, "1", 1);

    buffer = gui_buffer_new_user ("test_add", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
    POINTERS_EQUAL(NULL, gui_hotlist);

    /* The buffer has no line yet. */
    POINTERS_EQUAL(NULL, buffer->own_lines->first_line);
    POINTERS_EQUAL(NULL, buffer->own_lines->last_line);
    LONGS_EQUAL(0, buffer->own_lines->lines_count);

    /*
     * Add a first line with notify level "none" (not added to the hotlist):
     * it becomes both the first and the last line of the buffer.
     */
    line1 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "notify_none", "prefix", "message1", 0, NULL);
    CHECK(line1);
    LONGS_EQUAL(-1, line1->data->notify_level);
    gui_line_add (line1, 1);
    POINTERS_EQUAL(line1, buffer->own_lines->first_line);
    POINTERS_EQUAL(line1, buffer->own_lines->last_line);
    LONGS_EQUAL(1, buffer->own_lines->lines_count);
    POINTERS_EQUAL(NULL, line1->prev_line);
    POINTERS_EQUAL(NULL, line1->next_line);
    POINTERS_EQUAL(NULL, gui_hotlist);

    /* Add a second line: it is appended after the first one. */
    line2 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "notify_none", "prefix", "message2", 0, NULL);
    CHECK(line2);
    gui_line_add (line2, 1);
    POINTERS_EQUAL(line1, buffer->own_lines->first_line);
    POINTERS_EQUAL(line2, buffer->own_lines->last_line);
    LONGS_EQUAL(2, buffer->own_lines->lines_count);
    POINTERS_EQUAL(line2, line1->next_line);
    POINTERS_EQUAL(line1, line2->prev_line);
    POINTERS_EQUAL(NULL, line2->next_line);
    POINTERS_EQUAL(NULL, gui_hotlist);

    /*
     * A line with notify level "message" is added to the hotlist with
     * priority "message" (add_to_hotlist == 1).
     */
    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
    line3 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "notify_message", "prefix", "message3", 0, NULL);
    CHECK(line3);
    LONGS_EQUAL(0, line3->data->highlight);
    LONGS_EQUAL(GUI_HOTLIST_MESSAGE, line3->data->notify_level);
    gui_line_add (line3, 1);
    CHECK(gui_hotlist);
    LONGS_EQUAL(GUI_HOTLIST_MESSAGE, gui_hotlist->priority);
    POINTERS_EQUAL(buffer, gui_hotlist->buffer);

    /*
     * The same "message" line added with add_to_hotlist == 0 must NOT be
     * added to the hotlist (non-highlighted counterpart of the highlight
     * check below).
     */
    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
    POINTERS_EQUAL(NULL, gui_hotlist);
    line3 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "notify_message", "prefix", "message4", 0, NULL);
    CHECK(line3);
    gui_line_add (line3, 0);
    POINTERS_EQUAL(NULL, gui_hotlist);

    /*
     * A line with notify level "private" is added to the hotlist with
     * priority "private".
     */
    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
    line3 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "notify_private", "prefix", "message5", 0, NULL);
    CHECK(line3);
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, line3->data->notify_level);
    gui_line_add (line3, 1);
    CHECK(gui_hotlist);
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, gui_hotlist->priority);
    POINTERS_EQUAL(buffer, gui_hotlist->buffer);

    /*
     * A highlighted line added normally (add_to_hotlist == 1) is added to the
     * hotlist with priority "highlight".
     */
    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
    line3 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "tag1,tag2", "prefix", "message6",
                          1, NULL);  /* known_highlight */
    CHECK(line3);
    LONGS_EQUAL(1, line3->data->highlight);
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, line3->data->notify_level);
    gui_line_add (line3, 1);
    CHECK(gui_hotlist);
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, gui_hotlist->priority);
    POINTERS_EQUAL(buffer, gui_hotlist->buffer);

    /*
     * A highlighted line replayed from an upgrade file (add_to_hotlist == 0)
     * must NOT be added to the hotlist (it is restored separately, see
     * upgrade_weechat_read_buffer_line()); the saved time string, passed as
     * known_str_time, is reused verbatim instead of being recomputed: here
     * "12:34" (hours and minutes only), which the default time format
     * "%H:%M:%S" would never produce, so it can only come from known_str_time.
     */
    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
    POINTERS_EQUAL(NULL, gui_hotlist);
    line3 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "tag1,tag2", "prefix", "message7",
                          1,          /* known_highlight */
                          "12:34");   /* known_str_time */
    CHECK(line3);
    LONGS_EQUAL(1, line3->data->highlight);
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, line3->data->notify_level);
    STRCMP_EQUAL("12:34", line3->data->str_time);
    gui_line_add (line3, 0);  /* Do not add to hotlist */
    POINTERS_EQUAL(NULL, gui_hotlist);

    /*
     * A line that is not displayed must NOT be added to the hotlist, even
     * when it is a highlight.
     */
    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
    line3 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "notify_highlight", "prefix", "message8", 1, NULL);
    CHECK(line3);
    LONGS_EQUAL(1, line3->data->highlight);
    line3->data->displayed = 0;
    gui_line_add (line3, 1);
    POINTERS_EQUAL(NULL, gui_hotlist);

    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
    config_file_option_reset (config_look_hotlist_add_conditions, 1);
    gui_buffer_close (buffer);

    /*
     * Check that the oldest lines are removed when the max number of lines in
     * buffer is reached (option weechat.history.max_buffer_lines_number).
     */
    config_file_option_set (config_history_max_buffer_lines_number, "2", 1);
    buffer = gui_buffer_new_user ("test_add_max_lines",
                                  GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    line1 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "notify_none", NULL, "line1", 0, NULL);
    gui_line_add (line1, 1);
    LONGS_EQUAL(1, buffer->own_lines->lines_count);

    line2 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "notify_none", NULL, "line2", 0, NULL);
    gui_line_add (line2, 1);
    LONGS_EQUAL(2, buffer->own_lines->lines_count);

    /* Adding a third line removes the oldest one (line1). */
    line3 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "notify_none", NULL, "line3", 0, NULL);
    gui_line_add (line3, 1);
    LONGS_EQUAL(2, buffer->own_lines->lines_count);
    POINTERS_EQUAL(line2, buffer->own_lines->first_line);
    POINTERS_EQUAL(line3, buffer->own_lines->last_line);

    config_file_option_reset (config_history_max_buffer_lines_number, 1);
    gui_buffer_close (buffer);

    /*
     * Check that the lines older than the max number of minutes are removed
     * (option weechat.history.max_buffer_lines_minutes); the age of a line is
     * given by its identifier, which is the date of print.
     */
    config_file_option_set (config_history_max_buffer_lines_minutes, "1", 1);
    buffer = gui_buffer_new_user ("test_add_max_minutes",
                                  GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    /* Line displayed one hour ago */
    line1 = gui_line_new_with_id (buffer,
                                  ((long long)(time (NULL) - 3600)) * 1000000LL,
                                  -1,
                                  date.tv_sec, date.tv_usec,
                                  "notify_none", NULL, "line1", 0, NULL);
    gui_line_add (line1, 1);
    LONGS_EQUAL(1, buffer->own_lines->lines_count);

    /* Line displayed 10 seconds ago */
    line2 = gui_line_new_with_id (buffer,
                                  ((long long)(time (NULL) - 10)) * 1000000LL,
                                  -1,
                                  date.tv_sec, date.tv_usec,
                                  "notify_none", NULL, "line2", 0, NULL);
    gui_line_add (line2, 1);

    /* The line displayed one hour ago has been removed. */
    LONGS_EQUAL(1, buffer->own_lines->lines_count);
    POINTERS_EQUAL(line2, buffer->own_lines->first_line);
    POINTERS_EQUAL(line2, buffer->own_lines->last_line);

    /* Line displayed now: the line displayed 10 seconds ago is kept. */
    line3 = gui_line_new (buffer, -1,
                          date.tv_sec, date.tv_usec,
                          "notify_none", NULL, "line3", 0, NULL);
    gui_line_add (line3, 1);
    LONGS_EQUAL(2, buffer->own_lines->lines_count);
    POINTERS_EQUAL(line2, buffer->own_lines->first_line);
    POINTERS_EQUAL(line3, buffer->own_lines->last_line);

    config_file_option_reset (config_history_max_buffer_lines_minutes, 1);
    gui_buffer_close (buffer);
}

/* Buffer used by the callback of signals sent when a line is added. */
struct t_gui_buffer *test_line_add_signal_buffer = NULL;

/* Target buffer for the merge done by the callback. */
struct t_gui_buffer *test_line_add_signal_buffer2 = NULL;

/*
 * Action done once by the callback on the buffer:
 *   0: nothing
 *   1: close the buffer
 *   2: clear the buffer
 *   3: print a line in the buffer
 *   4: merge the buffer into buffer2
 */
int test_line_add_signal_action = 0;

/* Number of signals received by the callback. */
int test_line_add_signal_count = 0;

/*
 * Callback for signals sent when a line is added: do the action on the
 * buffer, if set.
 */

int
test_line_add_signal_cb (const void *pointer, void *data,
                         const char *signal, const char *type_data,
                         void *signal_data)
{
    int action;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    test_line_add_signal_count++;

    action = test_line_add_signal_action;
    test_line_add_signal_action = 0;

    switch (action)
    {
        case 1:
            gui_buffer_close (test_line_add_signal_buffer);
            break;
        case 2:
            gui_buffer_clear (test_line_add_signal_buffer);
            break;
        case 3:
            gui_chat_printf (test_line_add_signal_buffer, "nested line");
            break;
        case 4:
            gui_buffer_merge (test_line_add_signal_buffer,
                              test_line_add_signal_buffer2);
            break;
    }

    return WEECHAT_RC_OK;
}

#define WEE_LINE_ADD_SIGNAL(__result, __signal, __action, __tags,       \
                            __highlight, __displayed)                   \
    test_line_add_signal_buffer = gui_buffer_new_user (                 \
        "test_add_signal", GUI_BUFFER_TYPE_FORMATTED);                  \
    CHECK(test_line_add_signal_buffer);                                 \
    test_line_add_signal_action = __action;                             \
    test_line_add_signal_count = 0;                                     \
    hook = hook_signal (NULL, __signal, &test_line_add_signal_cb,       \
                        NULL, NULL);                                    \
    CHECK(hook);                                                        \
    line = gui_line_new (test_line_add_signal_buffer, -1, 0, 0,         \
                         __tags, "prefix", "message", __highlight,      \
                         NULL);                                         \
    CHECK(line);                                                        \
    line->data->displayed = __displayed;                                \
    LONGS_EQUAL(__result, gui_line_add (line, 1));                      \
    unhook (hook);                                                      \
    CHECK(test_line_add_signal_count > 0);                              \
    LONGS_EQUAL(0, test_line_add_signal_action);

/*
 * Test functions:
 *   gui_line_add (buffer closed or line removed by a signal callback)
 */

TEST(GuiLine, AddSignalCallback)
{
    struct t_gui_line *line;
    struct t_hook *hook;

    config_file_option_set (config_look_hotlist_add_conditions, "1", 1);
    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);

    /* Callback doing nothing: the line is in buffer. */
    WEE_LINE_ADD_SIGNAL(1, "buffer_line_added", 0, "notify_message", 0, 1);
    POINTERS_EQUAL(line, test_line_add_signal_buffer->own_lines->last_line);
    gui_buffer_close (test_line_add_signal_buffer);

    /* Callback printing another line: the line is still in buffer. */
    WEE_LINE_ADD_SIGNAL(1, "weechat_highlight", 3, "notify_message", 1, 1);
    POINTERS_EQUAL(line,
                   test_line_add_signal_buffer->own_lines->first_line);
    LONGS_EQUAL(2, test_line_add_signal_buffer->own_lines->lines_count);
    gui_buffer_close (test_line_add_signal_buffer);

    /* Buffer closed by a callback of each signal. */
    WEE_LINE_ADD_SIGNAL(0, "weechat_highlight", 1, "notify_message", 1, 1);
    CHECK(!gui_buffer_valid (test_line_add_signal_buffer));
    WEE_LINE_ADD_SIGNAL(0, "weechat_pv", 1, "notify_private", 0, 1);
    CHECK(!gui_buffer_valid (test_line_add_signal_buffer));
    WEE_LINE_ADD_SIGNAL(0, "hotlist_changed", 1, "notify_message", 0, 1);
    CHECK(!gui_buffer_valid (test_line_add_signal_buffer));
    WEE_LINE_ADD_SIGNAL(0, "hotlist_changed", 1, "notify_message", 1, 1);
    CHECK(!gui_buffer_valid (test_line_add_signal_buffer));
    WEE_LINE_ADD_SIGNAL(0, "buffer_lines_hidden", 1, "notify_message", 0, 0);
    CHECK(!gui_buffer_valid (test_line_add_signal_buffer));
    WEE_LINE_ADD_SIGNAL(0, "buffer_line_added", 1, "notify_message", 0, 1);
    CHECK(!gui_buffer_valid (test_line_add_signal_buffer));

    /* Line removed by a callback (buffer cleared). */
    WEE_LINE_ADD_SIGNAL(0, "weechat_highlight", 2, "notify_message", 1, 1);
    CHECK(gui_buffer_valid (test_line_add_signal_buffer));
    POINTERS_EQUAL(NULL, test_line_add_signal_buffer->own_lines->first_line);
    gui_buffer_close (test_line_add_signal_buffer);
    WEE_LINE_ADD_SIGNAL(0, "buffer_line_added", 2, "notify_message", 0, 1);
    CHECK(gui_buffer_valid (test_line_add_signal_buffer));
    POINTERS_EQUAL(NULL, test_line_add_signal_buffer->own_lines->first_line);
    gui_buffer_close (test_line_add_signal_buffer);

    /*
     * Buffer merged by a callback: the line is added only once in the mixed
     * lines, and clearing then closing the buffer removes it.
     */
    test_line_add_signal_buffer2 = gui_buffer_new_user (
        "test_add_signal2", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(test_line_add_signal_buffer2);
    WEE_LINE_ADD_SIGNAL(1, "weechat_pv", 4, "notify_private", 0, 1);
    CHECK(test_line_add_signal_buffer->mixed_lines);
    POINTERS_EQUAL(test_line_add_signal_buffer2->mixed_lines,
                   test_line_add_signal_buffer->mixed_lines);
    LONGS_EQUAL(test_line_add_signal_buffer2->own_lines->lines_count + 1,
                test_line_add_signal_buffer->mixed_lines->lines_count);
    POINTERS_EQUAL(line->data,
                   test_line_add_signal_buffer->mixed_lines->last_line->data);
    gui_buffer_clear (test_line_add_signal_buffer);
    LONGS_EQUAL(test_line_add_signal_buffer2->own_lines->lines_count,
                test_line_add_signal_buffer->mixed_lines->lines_count);
    gui_buffer_close (test_line_add_signal_buffer);
    gui_buffer_close (test_line_add_signal_buffer2);

    /* Buffer merged by a callback, hidden line. */
    test_line_add_signal_buffer2 = gui_buffer_new_user (
        "test_add_signal2", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(test_line_add_signal_buffer2);
    WEE_LINE_ADD_SIGNAL(1, "buffer_lines_hidden", 4, "notify_message", 0, 0);
    CHECK(test_line_add_signal_buffer->mixed_lines);
    LONGS_EQUAL(test_line_add_signal_buffer2->own_lines->lines_count + 1,
                test_line_add_signal_buffer->mixed_lines->lines_count);
    LONGS_EQUAL(1, test_line_add_signal_buffer->mixed_lines->lines_hidden);
    gui_buffer_close (test_line_add_signal_buffer);
    gui_buffer_close (test_line_add_signal_buffer2);

    test_line_add_signal_buffer = NULL;
    test_line_add_signal_buffer2 = NULL;
    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
    config_file_option_reset (config_look_hotlist_add_conditions, 1);
}

/*
 * Test functions:
 *   gui_line_add_y (buffer closed or line removed by a signal callback)
 */

TEST(GuiLine, AddYSignalCallback)
{
    struct t_gui_line *line;
    struct t_hook *hook;
    int replace, action;

    /*
     * Hidden line, new (replace == 0) or replacing a displayed line
     * (replace == 1), buffer closed (1) or cleared (2) by a callback.
     */
    for (replace = 0; replace <= 1; replace++)
    {
        for (action = 1; action <= 2; action++)
        {
            test_line_add_signal_buffer = gui_buffer_new_user (
                "test_add_y_signal", GUI_BUFFER_TYPE_FREE);
            CHECK(test_line_add_signal_buffer);
            if (replace)
            {
                line = gui_line_new (test_line_add_signal_buffer, 0, 0, 0,
                                     NULL, NULL, "old message", -1, NULL);
                CHECK(line);
                gui_line_add_y (line);
                LONGS_EQUAL(1,
                            test_line_add_signal_buffer->own_lines->lines_count);
            }
            test_line_add_signal_action = action;
            test_line_add_signal_count = 0;
            hook = hook_signal (NULL, "buffer_lines_hidden",
                                &test_line_add_signal_cb, NULL, NULL);
            CHECK(hook);
            line = gui_line_new (test_line_add_signal_buffer, 0, 0, 0, NULL,
                                 NULL, "message", -1, NULL);
            CHECK(line);
            line->data->displayed = 0;
            gui_line_add_y (line);
            unhook (hook);
            LONGS_EQUAL(1, test_line_add_signal_count);
            LONGS_EQUAL(0, test_line_add_signal_action);
            if (action == 1)
            {
                CHECK(!gui_buffer_valid (test_line_add_signal_buffer));
            }
            else
            {
                CHECK(gui_buffer_valid (test_line_add_signal_buffer));
                POINTERS_EQUAL(
                    NULL, test_line_add_signal_buffer->own_lines->first_line);
                gui_buffer_close (test_line_add_signal_buffer);
            }
        }
    }

    test_line_add_signal_buffer = NULL;
}

/*
 * Test functions:
 *   gui_line_add_y
 */

TEST(GuiLine, AddY)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *ptr_line;

    buffer = gui_buffer_new_user ("test_add_y", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);

    /* A free-content buffer starts with no line. */
    POINTERS_EQUAL(NULL, buffer->own_lines->first_line);
    POINTERS_EQUAL(NULL, buffer->own_lines->last_line);
    LONGS_EQUAL(0, buffer->own_lines->lines_count);

    /*
     * First line at y == 0: the buffer is empty (last_line == NULL), so the
     * fast path is not taken and the (empty) scan appends the line.
     */
    WEE_LINE_ADD_Y(0, "line0");
    LONGS_EQUAL(1, buffer->own_lines->lines_count);
    ptr_line = buffer->own_lines->first_line;
    CHECK(ptr_line);
    POINTERS_EQUAL(ptr_line, buffer->own_lines->last_line);
    LONGS_EQUAL(0, ptr_line->data->y);
    STRCMP_EQUAL("line0", ptr_line->data->message);

    /*
     * Append y == 2 leaving a gap: last_line->y (0) < 2, so the fast path
     * appends directly (gui_line_add_y does not fill gaps by itself).
     */
    WEE_LINE_ADD_Y(2, "line2");
    LONGS_EQUAL(2, buffer->own_lines->lines_count);
    LONGS_EQUAL(2, buffer->own_lines->last_line->data->y);
    STRCMP_EQUAL("line2", buffer->own_lines->last_line->data->message);

    /*
     * Insert y == 1 in the middle: last_line->y (2) is not < 1, so the full
     * scan runs and inserts the line before y == 2.
     */
    WEE_LINE_ADD_Y(1, "line1");
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    ptr_line = buffer->own_lines->first_line;
    LONGS_EQUAL(0, ptr_line->data->y);
    STRCMP_EQUAL("line0", ptr_line->data->message);
    ptr_line = ptr_line->next_line;
    LONGS_EQUAL(1, ptr_line->data->y);
    STRCMP_EQUAL("line1", ptr_line->data->message);
    ptr_line = ptr_line->next_line;
    LONGS_EQUAL(2, ptr_line->data->y);
    STRCMP_EQUAL("line2", ptr_line->data->message);
    POINTERS_EQUAL(NULL, ptr_line->next_line);
    POINTERS_EQUAL(ptr_line, buffer->own_lines->last_line);

    /*
     * Replace a middle line (y == 1): the scan finds the existing line and
     * replaces its data, the line count is unchanged.
     */
    WEE_LINE_ADD_Y(1, "line1-new");
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    ptr_line = buffer->own_lines->first_line->next_line;
    LONGS_EQUAL(1, ptr_line->data->y);
    STRCMP_EQUAL("line1-new", ptr_line->data->message);

    /*
     * Replace the LAST line (y == 2): the fast path must NOT trigger here
     * (last_line->y (2) is not < 2); if it used "<=" the line would be
     * wrongly appended as a duplicate instead of replaced.
     */
    WEE_LINE_ADD_Y(2, "line2-new");
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    LONGS_EQUAL(2, buffer->own_lines->last_line->data->y);
    STRCMP_EQUAL("line2-new", buffer->own_lines->last_line->data->message);

    /* append y == 10 far past the end: fast path (last_line->y (2) < 10) */
    WEE_LINE_ADD_Y(10, "line10");
    LONGS_EQUAL(4, buffer->own_lines->lines_count);
    LONGS_EQUAL(10, buffer->own_lines->last_line->data->y);
    STRCMP_EQUAL("line10", buffer->own_lines->last_line->data->message);

    /* Final list must stay ordered by y: 0, 1, 2, 10. */
    ptr_line = buffer->own_lines->first_line;
    LONGS_EQUAL(0, ptr_line->data->y);
    ptr_line = ptr_line->next_line;
    LONGS_EQUAL(1, ptr_line->data->y);
    ptr_line = ptr_line->next_line;
    LONGS_EQUAL(2, ptr_line->data->y);
    ptr_line = ptr_line->next_line;
    LONGS_EQUAL(10, ptr_line->data->y);
    POINTERS_EQUAL(NULL, ptr_line->next_line);
    POINTERS_EQUAL(ptr_line, buffer->own_lines->last_line);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_clear
 */

TEST(GuiLine, Clear)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line *ptr_line;
    struct t_gui_window_coords coords[2], *old_coords;
    int old_coords_size;

    buffer = gui_buffer_new_user ("test_clear", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);

    gui_chat_printf_y_datetime_tags (buffer, 0, 1700000000, 0,
                                     "tag1,tag2", "prefix\tline 0");
    gui_chat_printf_y_datetime_tags (buffer, 1, 1700000000, 0,
                                     "tag1,tag2", "line 1");
    LONGS_EQUAL(2, buffer->own_lines->lines_count);

    ptr_line = buffer->own_lines->first_line;

    /* the cleared line must be removed from window coordinates */
    memset (coords, 0, sizeof (coords));
    coords[0].line = ptr_line;
    coords[0].data = ptr_line->data->message;
    coords[1].line = ptr_line->next_line;
    coords[1].data = ptr_line->next_line->data->message;
    old_coords = gui_windows->coords;
    old_coords_size = gui_windows->coords_size;
    gui_windows->coords = coords;
    gui_windows->coords_size = 2;

    gui_line_clear (ptr_line);

    gui_windows->coords = old_coords;
    gui_windows->coords_size = old_coords_size;
    POINTERS_EQUAL(NULL, coords[0].line);
    POINTERS_EQUAL(NULL, coords[0].data);
    POINTERS_EQUAL(ptr_line->next_line, coords[1].line);
    POINTERS_EQUAL(ptr_line->next_line->data->message, coords[1].data);

    LONGS_EQUAL(2, buffer->own_lines->lines_count);
    POINTERS_EQUAL(ptr_line, buffer->own_lines->first_line);
    LONGS_EQUAL(0, ptr_line->data->y);
    LONGS_EQUAL(0, ptr_line->data->date);
    LONGS_EQUAL(0, ptr_line->data->date_usec);
    POINTERS_EQUAL(NULL, ptr_line->data->str_time);
    LONGS_EQUAL(0, ptr_line->data->tags_count);
    POINTERS_EQUAL(NULL, ptr_line->data->tags_array);
    POINTERS_EQUAL(NULL, ptr_line->data->prefix);
    LONGS_EQUAL(0, ptr_line->data->prefix_length);
    LONGS_EQUAL(0, ptr_line->data->notify_level);
    LONGS_EQUAL(0, ptr_line->data->highlight);
    STRCMP_EQUAL("", ptr_line->data->message);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_line_mix_buffers
 */

TEST(GuiLine, MixBuffers)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_hdata_lines_cb
 */

TEST(GuiLine, HdataLinesCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_hdata_line_cb
 */

TEST(GuiLine, HdataLineCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_hdata_line_data_update_cb
 */

TEST(GuiLine, HdataLineDataUpdateCb)
{
    struct t_hdata *hdata;
    struct t_hashtable *hashtable;
    struct t_gui_filter *filter;
    struct t_gui_line_data *line_data;
    struct t_hook *hook;
    int action;

    hdata = hook_hdata_get (NULL, "line_data");
    CHECK(hdata);
    hashtable = hashtable_new (8,
                               WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING,
                               NULL, NULL);
    CHECK(hashtable);

    filter = gui_filter_new (1, "test_hdata_update", "core.test_hdata_update",
                             "tag_hide", "*");
    CHECK(filter);

    /* Update of message and tags (line hidden by the filter). */
    test_line_add_signal_buffer = gui_buffer_new_user (
        "test_hdata_update", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(test_line_add_signal_buffer);
    gui_chat_printf (test_line_add_signal_buffer, "message");
    line_data = test_line_add_signal_buffer->own_lines->last_line->data;
    hashtable_set (hashtable, "message", "new message");
    LONGS_EQUAL(1, hdata_update (hdata, line_data, hashtable));
    STRCMP_EQUAL("new message", line_data->message);
    LONGS_EQUAL(1, line_data->displayed);
    hashtable_remove_all (hashtable);
    hashtable_set (hashtable, "tags_array", "tag_hide");
    LONGS_EQUAL(1, hdata_update (hdata, line_data, hashtable));
    LONGS_EQUAL(0, line_data->displayed);
    LONGS_EQUAL(1, test_line_add_signal_buffer->own_lines->lines_hidden);
    gui_buffer_close (test_line_add_signal_buffer);

    /*
     * Line hidden by the filter, buffer closed (1) or cleared (2) by a
     * callback of signal "buffer_lines_hidden".
     */
    for (action = 1; action <= 2; action++)
    {
        test_line_add_signal_buffer = gui_buffer_new_user (
            "test_hdata_update", GUI_BUFFER_TYPE_FORMATTED);
        CHECK(test_line_add_signal_buffer);
        gui_chat_printf (test_line_add_signal_buffer, "message");
        line_data = test_line_add_signal_buffer->own_lines->last_line->data;
        test_line_add_signal_action = action;
        test_line_add_signal_count = 0;
        hook = hook_signal (NULL, "buffer_lines_hidden",
                            &test_line_add_signal_cb, NULL, NULL);
        CHECK(hook);
        LONGS_EQUAL(1, hdata_update (hdata, line_data, hashtable));
        unhook (hook);
        LONGS_EQUAL(1, test_line_add_signal_count);
        LONGS_EQUAL(0, test_line_add_signal_action);
        if (action == 1)
        {
            CHECK(!gui_buffer_valid (test_line_add_signal_buffer));
        }
        else
        {
            CHECK(gui_buffer_valid (test_line_add_signal_buffer));
            POINTERS_EQUAL(NULL,
                           test_line_add_signal_buffer->own_lines->first_line);
            gui_buffer_close (test_line_add_signal_buffer);
        }
    }

    test_line_add_signal_buffer = NULL;
    gui_filter_free (filter);
    hashtable_free (hashtable);
}

/*
 * Test functions:
 *   gui_line_hdata_line_data_cb
 */

TEST(GuiLine, HdataLineDataCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_line_add_to_infolist
 */

TEST(GuiLine, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_lines_print_log
 */

TEST(GuiLine, HdataPrintLog)
{
    /* TODO: write tests */
}
