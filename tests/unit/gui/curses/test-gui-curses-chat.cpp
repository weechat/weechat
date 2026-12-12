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
#include "src/gui/gui-line.h"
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
