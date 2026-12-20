/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test chat functions (Curses interface) */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "src/core/weechat.h"
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-input.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-nicklist.h"
#include "src/gui/gui-window.h"

extern int gui_chat_marker_for_line (struct t_gui_buffer *buffer,
                                     struct t_gui_line *line);
extern int gui_chat_line_time_is_same_as_previous (struct t_gui_line *line);
extern int gui_chat_display_line (struct t_gui_window *window,
                                  struct t_gui_line *line,
                                  int count, int simulate);
extern char *gui_chat_get_bare_line (struct t_gui_line *line);
}

#define WEE_CHECK_COORDS(__y, __line, __time_x1, __time_x2,             \
                         __prefix_x1, __prefix_x2, __data_x)            \
    POINTERS_EQUAL(__line, gui_current_window->coords[__y].line);       \
    LONGS_EQUAL(__time_x1, gui_current_window->coords[__y].time_x1);    \
    LONGS_EQUAL(__time_x2, gui_current_window->coords[__y].time_x2);    \
    LONGS_EQUAL(__prefix_x1, gui_current_window->coords[__y].prefix_x1); \
    LONGS_EQUAL(__prefix_x2, gui_current_window->coords[__y].prefix_x2); \
    LONGS_EQUAL(__data_x, gui_current_window->coords[__y].data_x);

TEST_GROUP(GuiCursesChat)
{
    struct t_gui_buffer *buffer = NULL;
    struct t_gui_buffer *old_buffer = NULL;

    void setup ()
    {
        buffer = gui_buffer_new_user ("test_curses_chat",
                                      GUI_BUFFER_TYPE_FORMATTED);
        old_buffer = gui_current_window->buffer;
        gui_window_switch_to_buffer (gui_current_window, buffer, 1);
        /* Display without day change and read marker by default. */
        config_file_option_set (config_look_day_change, "off", 1);
        config_file_option_set (config_look_read_marker, "none", 1);
    }

    void teardown ()
    {
        /* Restore state changed by tests, even if a check failed. */
        gui_chat_display_tags = 0;
        if (buffer->text_search != GUI_BUFFER_SEARCH_DISABLED)
            gui_window_search_stop (gui_current_window, 0);
        config_file_option_reset (config_look_color_nick_offline, 1);
        config_file_option_reset (config_look_day_change, 1);
        config_file_option_reset (config_look_read_marker, 1);
        gui_window_switch_to_buffer (gui_current_window, old_buffer, 1);
        gui_buffer_close (buffer);
        buffer = NULL;
    }
};

/*
 * Test functions:
 *   gui_chat_draw
 *   gui_chat_draw_formatted_buffer
 *   gui_chat_display_line
 *   gui_chat_display_time_to_prefix
 */

TEST(GuiCursesChat, DrawFormatted)
{
    struct t_gui_line *line1, *line2, *line3;

    /* Empty buffer: nothing displayed. */
    gui_chat_draw (buffer, 1);
    LONGS_EQUAL(0, gui_current_window->win_chat_cursor_y);
    POINTERS_EQUAL(NULL, gui_current_window->coords[0].line);

    gui_chat_printf_date_tags (buffer, 1700000000, NULL, "nick\tmessage 1");
    line1 = buffer->lines->last_line;
    gui_chat_printf_date_tags (buffer, 1700000000, NULL,
                               "longer_nick\tmessage 2");
    line2 = buffer->lines->last_line;
    gui_chat_printf_date_tags (buffer, 1700000001, NULL, "\tmessage 3");
    line3 = buffer->lines->last_line;

    /*
     * Time on 8 chars (0-7), prefix aligned on the right (12-19, size of
     * "longer_nick"), then prefix suffix and message (23).
     */
    gui_chat_draw (buffer, 1);
    LONGS_EQUAL(3, gui_current_window->win_chat_cursor_y);
    LONGS_EQUAL(0, gui_current_window->scroll->scrolling);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 19, 23);
    WEE_CHECK_COORDS(2, line3, 0, 7, 20, 19, 23);
    POINTERS_EQUAL(line1, gui_current_window->coords[0].line);
    LONGS_EQUAL(23, gui_current_window->coords[0].data_x);
    POINTERS_EQUAL(NULL, gui_current_window->coords[3].line);

    /* Prefix truncated to 5 chars. */
    config_file_option_set (config_look_prefix_align_max, "5", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 13, 17);
    WEE_CHECK_COORDS(2, line3, 0, 7, 14, 13, 17);
    config_file_option_reset (config_look_prefix_align_max, 1);

    /* Prefix not aligned: message displayed after each prefix. */
    config_file_option_set (config_look_prefix_align, "none", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 19, 21);
    WEE_CHECK_COORDS(2, line3, 0, 7, -1, -1, 9);
    LONGS_EQUAL(14, gui_current_window->coords[0].data_x);
    config_file_option_reset (config_look_prefix_align, 1);

    /* Long message displayed on 2 lines. */
    gui_chat_printf_date_tags (buffer, 1700000002, NULL, "nick\t%0100d", 0);
    LONGS_EQUAL(1, gui_chat_display_line (gui_current_window, line1, 0, 1));
    LONGS_EQUAL(2, gui_chat_display_line (gui_current_window,
                                          buffer->lines->last_line, 0, 1));
    gui_chat_draw (buffer, 1);
    LONGS_EQUAL(5, gui_current_window->win_chat_cursor_y);
    WEE_CHECK_COORDS(3, buffer->lines->last_line, 0, 7, 16, 19, 23);
    WEE_CHECK_COORDS(4, buffer->lines->last_line, -1, -1, -1, -1, 23);
}

/*
 * Test functions:
 *   gui_chat_display_line (copy of message displayed)
 *   gui_chat_coords_data_to_message
 */

TEST(GuiCursesChat, CoordsDataToMessage)
{
    struct t_gui_line *line, *ptr_line;
    struct t_gui_window_coords *coords;
    char message[512], tags[512], str_word[64], *data[16], *word, *word_found;
    char *focused_line, *focused_line_beginning, *focused_line_end;
    char *beginning, *end;
    int i, rows, chat, line_x;

    /* Message of 285 chars: "nick\t" + 40 words of 7 chars. */
    strcpy (message, "nick\t");
    for (i = 0; i < 40; i++)
    {
        snprintf (str_word, sizeof (str_word), "word%02d ", i);
        strcat (message, str_word);
    }
    /* Tags of 300 chars, displayed on many rows with /debug tags. */
    tags[0] = '\0';
    for (i = 0; i < 10; i++)
    {
        snprintf (str_word, sizeof (str_word),
                  "%stag%02d_aaaaaaaaaaaaaaaaaaaaaaa", (i > 0) ? "," : "", i);
        strcat (tags, str_word);
    }
    gui_chat_printf_date_tags (buffer, 1700000000, tags, "%s", message);
    line = buffer->lines->last_line;

    /* Message displayed on many rows. */
    gui_chat_draw (buffer, 1);
    coords = gui_current_window->coords;
    rows = 0;
    while ((rows < 16) && (rows < gui_current_window->coords_size)
           && (coords[rows].line == line))
    {
        data[rows] = coords[rows].data;
        rows++;
    }
    CHECK(rows >= 2);
    for (i = 0; i < rows; i++)
    {
        CHECK(data[i] >= line->data->message);
        CHECK(data[i] < line->data->message + strlen (line->data->message));
    }
    gui_window_get_context_at_xy (gui_current_window,
                                  gui_current_window->win_chat_x
                                  + coords[1].data_x,
                                  gui_current_window->win_chat_y + 1,
                                  &chat, &ptr_line, &line_x, &word,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    POINTERS_EQUAL(line, ptr_line);
    CHECK(word);
    free (focused_line);
    free (focused_line_beginning);
    free (focused_line_end);
    free (beginning);
    free (end);

    /* Search in message: copy of message with emphasis displayed. */
    gui_window_search_start (gui_current_window, GUI_BUFFER_SEARCH_LINES, NULL);
    gui_input_insert_string (buffer, "word");
    gui_window_search_restart (gui_current_window);
    gui_chat_draw (buffer, 1);
    for (i = 0; i < rows; i++)
    {
        POINTERS_EQUAL(line, coords[i].line);
        POINTERS_EQUAL(data[i], coords[i].data);
    }
    gui_window_get_context_at_xy (gui_current_window,
                                  gui_current_window->win_chat_x
                                  + coords[1].data_x,
                                  gui_current_window->win_chat_y + 1,
                                  &chat, &ptr_line, &line_x, &word_found,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    POINTERS_EQUAL(line, ptr_line);
    STRCMP_EQUAL(word, word_found);
    free (word_found);
    free (focused_line);
    free (focused_line_beginning);
    free (focused_line_end);
    free (beginning);
    free (end);
    gui_window_search_stop (gui_current_window, 0);

    /*
     * Copy of message with tags displayed: rows with only tags point to the
     * end of message.
     */
    gui_chat_display_tags = 1;
    gui_chat_draw (buffer, 1);
    for (i = 1; i < rows; i++)
    {
        POINTERS_EQUAL(line, coords[i].line);
        POINTERS_EQUAL(data[i], coords[i].data);
    }
    CHECK(rows < gui_current_window->coords_size);
    POINTERS_EQUAL(line, coords[rows].line);
    for (i = rows; (i < gui_current_window->coords_size)
             && (coords[i].line == line); i++)
    {
        POINTERS_EQUAL(line->data->message + strlen (line->data->message),
                       coords[i].data);
    }
    gui_window_get_context_at_xy (gui_current_window,
                                  gui_current_window->win_chat_x
                                  + coords[1].data_x,
                                  gui_current_window->win_chat_y + 1,
                                  &chat, &ptr_line, &line_x, &word_found,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    POINTERS_EQUAL(line, ptr_line);
    STRCMP_EQUAL(word, word_found);
    free (word_found);
    free (focused_line);
    free (focused_line_beginning);
    free (focused_line_end);
    free (beginning);
    free (end);
    gui_chat_display_tags = 0;

    free (word);
}

/*
 * Test functions:
 *   gui_chat_display_line (copy of action message with nick offline color)
 *   gui_chat_coords_data_to_message
 */

TEST(GuiCursesChat, CoordsDataToMessageNickOffline)
{
    struct t_gui_line *line;
    struct t_gui_window_coords *coords;
    char message[512], str_word[16], *data[16];
    int i, rows;

    /* Nicklist without nick "bob": nick of the action is offline. */
    CHECK(gui_nicklist_add_nick (buffer, NULL, "alice", NULL, NULL, NULL, 1));

    /* Action message starting with a color code, displayed on many rows. */
    snprintf (message, sizeof (message), " *\t%sbob",
              gui_color_get_custom ("red"));
    for (i = 0; i < 40; i++)
    {
        snprintf (str_word, sizeof (str_word), " word%02d", i);
        strcat (message, str_word);
    }
    gui_chat_printf_date_tags (buffer, 1700000000, "irc_action,nick_bob",
                               "%s", message);
    line = buffer->lines->last_line;
    CHECK(gui_line_is_action (line));
    LONGS_EQUAL(1, gui_line_has_offline_nick (line));

    /* Pointers in line message without nick offline color. */
    gui_chat_draw (buffer, 1);
    coords = gui_current_window->coords;
    rows = 0;
    while ((rows < 16) && (rows < gui_current_window->coords_size)
           && (coords[rows].line == line))
    {
        data[rows] = coords[rows].data;
        rows++;
    }
    CHECK(rows >= 2);

    /* Copy of message with nick offline color: same pointers. */
    config_file_option_set (config_look_color_nick_offline, "on", 1);
    gui_chat_draw (buffer, 1);
    for (i = 1; i < rows; i++)
    {
        POINTERS_EQUAL(line, coords[i].line);
        POINTERS_EQUAL(data[i], coords[i].data);
    }
}

/*
 * Test functions:
 *   gui_chat_display_day_changed
 */

TEST(GuiCursesChat, DayChanged)
{
    gui_chat_printf_date_tags (buffer, 1700000000, NULL, "nick\tmessage 1");
    gui_chat_printf_date_tags (buffer, 1700000000 + (3 * 86400), NULL,
                               "nick\tmessage 2");

    /* Day change displayed before each line (dates in the past). */
    config_file_option_set (config_look_day_change, "on", 1);
    gui_chat_draw (buffer, 1);
    LONGS_EQUAL(5, gui_current_window->win_chat_cursor_y);
    POINTERS_EQUAL(NULL, gui_current_window->coords[0].line);
    POINTERS_EQUAL(buffer->lines->first_line,
                   gui_current_window->coords[1].line);
    POINTERS_EQUAL(NULL, gui_current_window->coords[2].line);
    POINTERS_EQUAL(buffer->lines->last_line,
                   gui_current_window->coords[3].line);
    /* First line: day change, line, day change (before next line). */
    LONGS_EQUAL(3, gui_chat_display_line (gui_current_window,
                                          buffer->lines->first_line, 0, 1));
}

/*
 * Test functions:
 *   gui_chat_marker_for_line
 *   gui_chat_display_horizontal_line
 */

TEST(GuiCursesChat, ReadMarker)
{
    gui_chat_printf (buffer, "message 1");
    gui_chat_printf (buffer, "message 2");

    /* No marker. */
    LONGS_EQUAL(0, gui_chat_marker_for_line (buffer,
                                             buffer->lines->first_line));
    buffer->lines->last_read_line = buffer->lines->first_line;
    LONGS_EQUAL(0, gui_chat_marker_for_line (buffer,
                                             buffer->lines->first_line));

    /* Marker displayed as a line after the first line. */
    config_file_option_set (config_look_read_marker, "line", 1);
    LONGS_EQUAL(1, gui_chat_marker_for_line (buffer,
                                             buffer->lines->first_line));
    LONGS_EQUAL(0, gui_chat_marker_for_line (buffer,
                                             buffer->lines->last_line));
    gui_chat_draw (buffer, 1);
    LONGS_EQUAL(3, gui_current_window->win_chat_cursor_y);
    POINTERS_EQUAL(buffer->lines->first_line,
                   gui_current_window->coords[0].line);
    POINTERS_EQUAL(NULL, gui_current_window->coords[1].line);
    POINTERS_EQUAL(buffer->lines->last_line,
                   gui_current_window->coords[2].line);

    /* Marker after the last line: displayed only if always shown. */
    buffer->lines->last_read_line = buffer->lines->last_line;
    LONGS_EQUAL(0, gui_chat_marker_for_line (buffer,
                                             buffer->lines->last_line));
    config_file_option_set (config_look_read_marker_always_show, "on", 1);
    LONGS_EQUAL(1, gui_chat_marker_for_line (buffer,
                                             buffer->lines->last_line));
    config_file_option_reset (config_look_read_marker_always_show, 1);
    buffer->lines->last_read_line = NULL;
}

/*
 * Test functions:
 *   gui_chat_line_time_is_same_as_previous
 */

TEST(GuiCursesChat, LineTimeIsSameAsPrevious)
{
    struct t_gui_line *line1, *line2, *line3;

    gui_chat_printf_date_tags (buffer, 1700000000, NULL, "message 1");
    line1 = buffer->lines->last_line;
    gui_chat_printf_date_tags (buffer, 1700000000, NULL, "message 2");
    line2 = buffer->lines->last_line;
    gui_chat_printf_date_tags (buffer, 1700000001, NULL, "message 3");
    line3 = buffer->lines->last_line;

    LONGS_EQUAL(0, gui_chat_line_time_is_same_as_previous (line1));
    LONGS_EQUAL(1, gui_chat_line_time_is_same_as_previous (line2));
    LONGS_EQUAL(0, gui_chat_line_time_is_same_as_previous (line3));

    /* Same time replaced by another string. */
    config_file_option_set (config_look_buffer_time_same, "-", 1);
    gui_chat_draw (buffer, 1);
    LONGS_EQUAL(3, gui_current_window->win_chat_cursor_y);
    LONGS_EQUAL(0, gui_current_window->coords[1].time_x1);
    LONGS_EQUAL(7, gui_current_window->coords[1].time_x2);
    config_file_option_reset (config_look_buffer_time_same, 1);
}

/*
 * Test functions:
 *   gui_chat_draw_formatted_buffer (with scroll)
 *   gui_chat_calculate_line_diff
 */

TEST(GuiCursesChat, Scroll)
{
    struct t_gui_line *ptr_line;
    int i, height;

    height = gui_current_window->win_chat_height;
    for (i = 0; i < height + 8; i++)
    {
        gui_chat_printf (buffer, "message %d", i + 1);
    }

    /* Last lines displayed. */
    gui_chat_draw (buffer, 1);
    LONGS_EQUAL(0, gui_current_window->scroll->scrolling);
    LONGS_EQUAL(height - 1, gui_current_window->win_chat_cursor_y);
    ptr_line = buffer->lines->first_line;
    for (i = 0; i < 8; i++)
    {
        ptr_line = ptr_line->next_line;
    }
    POINTERS_EQUAL(ptr_line, gui_current_window->coords[0].line);
    POINTERS_EQUAL(buffer->lines->last_line,
                   gui_current_window->coords[height - 1].line);

    /* Scroll to the first line. */
    gui_current_window->scroll->start_line = buffer->lines->first_line;
    gui_current_window->scroll->start_line_pos = 0;
    gui_chat_draw (buffer, 1);
    LONGS_EQUAL(1, gui_current_window->scroll->scrolling);
    LONGS_EQUAL(8, gui_current_window->scroll->lines_after);
    LONGS_EQUAL(1, gui_current_window->scroll->first_line_displayed);
    POINTERS_EQUAL(buffer->lines->first_line,
                   gui_current_window->coords[0].line);

    /*
     * Scroll position before the start line and enough lines after it:
     * back to the last lines.
     */
    gui_current_window->scroll->start_line_pos = -1;
    gui_chat_draw (buffer, 1);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    POINTERS_EQUAL(ptr_line, gui_current_window->coords[0].line);

    gui_current_window->scroll->start_line = NULL;
    gui_current_window->scroll->start_line_pos = 0;
    gui_chat_draw (buffer, 1);
    LONGS_EQUAL(0, gui_current_window->scroll->scrolling);
    LONGS_EQUAL(0, gui_current_window->scroll->lines_after);
}

/*
 * Test functions:
 *   gui_chat_display_time_to_prefix (merged buffers)
 */

TEST(GuiCursesChat, Merged)
{
    struct t_gui_buffer *buffer2;

    buffer2 = gui_buffer_new_user ("test_curses_chat2",
                                   GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer2);
    gui_chat_printf (buffer, "nick\tmessage 1");
    gui_chat_printf (buffer2, "nick\tmessage 2");
    gui_buffer_merge (buffer2, buffer);
    gui_window_switch_to_buffer (gui_current_window, buffer, 1);

    /* Buffer name displayed before prefix (size computed by main loop). */
    gui_line_compute_buffer_max_length (buffer, buffer->mixed_lines);
    LONGS_EQUAL(17, buffer->mixed_lines->buffer_max_length);
    gui_chat_draw (buffer, 1);
    LONGS_EQUAL(2, gui_current_window->win_chat_cursor_y);
    CHECK(gui_current_window->coords[1].buffer_x1 > 7);
    CHECK(gui_current_window->coords[1].buffer_x2
          >= gui_current_window->coords[1].buffer_x1);
    CHECK(gui_current_window->coords[1].prefix_x1
          > gui_current_window->coords[1].buffer_x2);

    gui_buffer_unmerge (buffer2, -1);
    gui_buffer_close (buffer2);
    gui_window_switch_to_buffer (gui_current_window, buffer, 1);
}

/*
 * Test functions:
 *   gui_chat_display_time_to_prefix (buffer name of merged buffers)
 */

#define WEE_CHECK_BUFFER_COORDS(__y, __line, __buffer_x1, __buffer_x2,  \
                                __prefix_x1)                            \
    POINTERS_EQUAL(__line, gui_current_window->coords[__y].line);       \
    LONGS_EQUAL(__buffer_x1, gui_current_window->coords[__y].buffer_x1); \
    LONGS_EQUAL(__buffer_x2, gui_current_window->coords[__y].buffer_x2); \
    LONGS_EQUAL(__prefix_x1, gui_current_window->coords[__y].prefix_x1);

TEST(GuiCursesChat, MergedBufferName)
{
    struct t_gui_buffer *buffer2;
    struct t_gui_line *line1, *line2, *line3, *line4;

    buffer2 = gui_buffer_new_user ("test_curses_chat2",
                                   GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer2);
    gui_chat_printf_date_tags (buffer, 1700000000, NULL, "nick\tmessage 1");
    gui_chat_printf_date_tags (buffer2, 1700000001, NULL, "nick\tmessage 2");
    gui_chat_printf_date_tags (buffer, 1700000002, NULL, "nick\tmessage 3");
    gui_buffer_merge (buffer2, buffer);
    gui_window_switch_to_buffer (gui_current_window, buffer, 1);
    line1 = buffer->mixed_lines->first_line;
    line2 = buffer->mixed_lines->first_line->next_line;
    line3 = buffer->mixed_lines->last_line;
    POINTERS_EQUAL(buffer2, line2->data->buffer);
    POINTERS_EQUAL(buffer, line3->data->buffer);
    gui_line_compute_buffer_max_length (buffer, buffer->mixed_lines);
    LONGS_EQUAL(17, buffer->mixed_lines->buffer_max_length);

    /*
     * Default: buffer names aligned on the right, on 17 chars:
     * "test_curses_chat2" (17 chars), " test_curses_chat" (16 chars).
     */
    gui_chat_draw (buffer, 1);
    WEE_CHECK_BUFFER_COORDS(0, line1, 10, 25, 27);
    WEE_CHECK_BUFFER_COORDS(1, line2, 9, 25, 27);
    WEE_CHECK_BUFFER_COORDS(2, line3, 10, 25, 27);

    /* Buffer names aligned on the left. */
    config_file_option_set (config_look_prefix_buffer_align, "left", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_BUFFER_COORDS(1, line2, 9, 25, 27);
    WEE_CHECK_BUFFER_COORDS(2, line3, 9, 24, 27);

    /* Buffer names not aligned, prefix aligned: same as left. */
    config_file_option_set (config_look_prefix_buffer_align, "none", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_BUFFER_COORDS(1, line2, 9, 25, 27);
    WEE_CHECK_BUFFER_COORDS(2, line3, 9, 24, 27);

    /* Buffer names and prefix not aligned. */
    config_file_option_set (config_look_prefix_align, "none", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_BUFFER_COORDS(1, line2, 9, 25, 27);
    WEE_CHECK_BUFFER_COORDS(2, line3, 9, 24, 26);
    config_file_option_reset (config_look_prefix_align, 1);

    /* Max length ignored if buffer names are not aligned. */
    config_file_option_set (config_look_prefix_buffer_align_max, "8", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_BUFFER_COORDS(1, line2, 9, 25, 27);
    WEE_CHECK_BUFFER_COORDS(2, line3, 9, 24, 27);
    config_file_option_reset (config_look_prefix_buffer_align, 1);

    /* Buffer names truncated to 8 chars, "+" displayed after. */
    gui_chat_draw (buffer, 1);
    WEE_CHECK_BUFFER_COORDS(1, line2, 9, 16, 18);
    WEE_CHECK_BUFFER_COORDS(2, line3, 9, 16, 18);

    /* Buffer names truncated to 7 chars, "+" displayed before space. */
    config_file_option_set (config_look_prefix_buffer_align_more_after,
                            "off", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_BUFFER_COORDS(1, line2, 9, 15, 18);
    WEE_CHECK_BUFFER_COORDS(2, line3, 9, 15, 18);
    config_file_option_reset (config_look_prefix_buffer_align_more_after, 1);
    config_file_option_reset (config_look_prefix_buffer_align_max, 1);

    /* Same time displayed with a string longer than time: truncated. */
    gui_chat_printf_date_tags (buffer, 1700000002, NULL, "nick\tmessage 4");
    line4 = buffer->mixed_lines->last_line;
    config_file_option_set (config_look_buffer_time_same, "0123456789", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(2, line3, 0, 7, 27, 30, 34);
    WEE_CHECK_COORDS(3, line4, 0, 7, 27, 30, 34);
    WEE_CHECK_BUFFER_COORDS(3, line4, 10, 25, 27);
    config_file_option_reset (config_look_buffer_time_same, 1);

    gui_buffer_unmerge (buffer2, -1);
    gui_buffer_close (buffer2);
    gui_window_switch_to_buffer (gui_current_window, buffer, 1);
}

/*
 * Test functions:
 *   gui_chat_display_time_to_prefix (prefix)
 */

TEST(GuiCursesChat, Prefix)
{
    struct t_gui_line *line1, *line2, *line3;

    gui_chat_printf_date_tags (buffer, 1700000000,
                               "prefix_nick_red,nick_bob",
                               "bob\tmessage 1");
    line1 = buffer->lines->last_line;
    gui_chat_printf_date_tags (buffer, 1700000001,
                               "prefix_nick_red,nick_alice",
                               "alice\tmessage 2");
    line2 = buffer->lines->last_line;
    gui_chat_printf_date_tags (buffer, 1700000002,
                               "prefix_nick_red,nick_alice",
                               "alice\tmessage 3");
    line3 = buffer->lines->last_line;

    /*
     * Default: prefix "bob" (3 chars) aligned on the right, prefix "alice"
     * (5 chars) after time and a space.
     */
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(0, line1, 0, 7, 11, 13, 17);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 13, 17);
    WEE_CHECK_COORDS(2, line3, 0, 7, 9, 13, 17);

    /* Same nick: prefix replaced by a string (with the nick color). */
    config_file_option_set (config_look_prefix_same_nick, "↪", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(0, line1, 0, 7, 11, 13, 17);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 13, 17);
    WEE_CHECK_COORDS(2, line3, 0, 7, 13, 13, 17);
    config_file_option_reset (config_look_prefix_same_nick, 1);

    /* Nick prefix and suffix: "<alice>". */
    config_file_option_set (config_look_nick_prefix, "<", 1);
    config_file_option_set (config_look_nick_suffix, ">", 1);
    gui_line_compute_prefix_max_length (buffer->lines);
    LONGS_EQUAL(7, buffer->lines->prefix_max_length);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(1, line2, 0, 7, 10, 14, 19);

    /* Nick prefix and suffix not displayed if not enough space. */
    config_file_option_set (config_look_prefix_align_max, "2", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 10, 14);
    config_file_option_reset (config_look_prefix_align_max, 1);
    config_file_option_reset (config_look_nick_prefix, 1);
    config_file_option_reset (config_look_nick_suffix, 1);
    gui_line_compute_prefix_max_length (buffer->lines);
    LONGS_EQUAL(5, buffer->lines->prefix_max_length);

    /* Prefix truncated to 3 chars, "+" displayed after. */
    config_file_option_set (config_look_prefix_align_max, "3", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 11, 15);

    /* Prefix truncated to 2 chars, "+" displayed before space. */
    config_file_option_set (config_look_prefix_align_more_after, "off", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 10, 15);
    config_file_option_reset (config_look_prefix_align_more_after, 1);
    config_file_option_reset (config_look_prefix_align_max, 1);

    /* Prefix aligned on the left: "bob" followed by spaces. */
    config_file_option_set (config_look_prefix_align, "left", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 13, 17);
    config_file_option_reset (config_look_prefix_align, 1);

    /* Highlighted prefix (same position). */
    line2->data->highlight = 1;
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 13, 17);
    config_file_option_set (config_look_prefix_align_max, "3", 1);
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(1, line2, 0, 7, 9, 11, 15);
    config_file_option_reset (config_look_prefix_align_max, 1);
    line2->data->highlight = 0;

    /* No prefix displayed. */
    buffer->prefix_for_each_line = 0;
    gui_chat_draw (buffer, 1);
    WEE_CHECK_COORDS(1, line2, 0, 7, -1, -1, 9);
    buffer->prefix_for_each_line = 1;
}

/*
 * Test functions:
 *   gui_chat_draw_free_buffer
 *   gui_chat_display_line_y
 */

TEST(GuiCursesChat, DrawFree)
{
    struct t_gui_buffer *buffer_free;

    buffer_free = gui_buffer_new_user ("test_curses_chat_free",
                                       GUI_BUFFER_TYPE_FREE);
    CHECK(buffer_free);
    gui_window_switch_to_buffer (gui_current_window, buffer_free, 1);

    gui_chat_printf_y (buffer_free, 0, "line 0");
    gui_chat_printf_y (buffer_free, 2, "line 2");
    LONGS_EQUAL(1, buffer_free->lines->first_line->data->refresh_needed);

    gui_chat_draw (buffer_free, 1);
    POINTERS_EQUAL(buffer_free->lines->first_line,
                   gui_current_window->coords[0].line);
    LONGS_EQUAL(0, gui_current_window->coords[0].data_x);
    POINTERS_EQUAL(buffer_free->lines->last_line,
                   gui_current_window->coords[2].line);
    LONGS_EQUAL(0, buffer_free->lines->first_line->data->refresh_needed);
    LONGS_EQUAL(0, buffer_free->lines->last_line->data->refresh_needed);
    LONGS_EQUAL(0, buffer_free->chat_refresh_needed);

    /* Only lines with refresh needed (without clear). */
    gui_chat_printf_y (buffer_free, 2, "line 2 updated");
    gui_chat_draw (buffer_free, 0);
    LONGS_EQUAL(0, buffer_free->lines->last_line->data->refresh_needed);

    /*
     * Line with a negative y is not displayed (an out-of-bounds write of
     * window coordinates is detected only with valgrind or a sanitizer).
     */
    buffer_free->lines->first_line->data->y = -1;
    gui_chat_draw (buffer_free, 1);
    POINTERS_EQUAL(NULL, gui_current_window->coords[0].line);
    POINTERS_EQUAL(buffer_free->lines->last_line,
                   gui_current_window->coords[2].line);

    gui_window_switch_to_buffer (gui_current_window, buffer, 1);
    gui_buffer_close (buffer_free);
}

/*
 * Test functions:
 *   gui_chat_get_bare_line
 *   gui_chat_draw_bare
 */

TEST(GuiCursesChat, Bare)
{
    char *str;
    const char *pos;
    int old_stdout, fd_null;

    gui_chat_printf (buffer, "nick\tmessage 1");
    gui_chat_printf (buffer, "message 2");

    /* Bare line: time, prefix and message. */
    str = gui_chat_get_bare_line (buffer->lines->first_line);
    CHECK(str);
    pos = strchr (str, ' ');
    CHECK(pos);
    STRCMP_EQUAL(" nick message 1", pos);
    free (str);
    str = gui_chat_get_bare_line (buffer->lines->last_line);
    CHECK(str);
    pos = strchr (str, ' ');
    CHECK(pos);
    STRCMP_EQUAL(" message 2", pos);
    free (str);

    /* Bare display (output to terminal discarded). */
    fflush (stdout);
    old_stdout = dup (STDOUT_FILENO);
    CHECK(old_stdout >= 0);
    fd_null = open ("/dev/null", O_WRONLY);
    CHECK(fd_null >= 0);
    dup2 (fd_null, STDOUT_FILENO);
    close (fd_null);
    buffer->chat_refresh_needed = 1;
    gui_window_bare_display = 1;
    gui_chat_draw (buffer, 1);
    gui_window_bare_display = 0;
    fflush (stdout);
    dup2 (old_stdout, STDOUT_FILENO);
    close (old_stdout);
    LONGS_EQUAL(0, buffer->chat_refresh_needed);
}
